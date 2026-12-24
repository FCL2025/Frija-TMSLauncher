#include "pch.h"
#include "ErrorLog.h"
#include <cstdarg>
#include <cstdio>

// Nothing here may use the heap: it can be broken or locked when the client crashes
namespace {
	const wchar_t* const kFileName = L"Error.log";
	const wchar_t* const kOldFileName = L"Error.old.log";
	const DWORD kMaxFileSize = 1024 * 1024;
	const int kMaxEntries = 10; // In one run of the client

	const DWORD kCppException = 0xE06D7363;
	const DWORD kCodeBegin = 0x00401000;
	const DWORD kCodeEnd = 0x00B15000;
	const DWORD kWinMain = 0x00A0DB4D;
	const DWORD kWinMainEnd = 0x00A0E533;

	// CTerminateException: WinMain leaves without a message for this code
	const DWORD kSilentTermination = 0x2200000A;

	// All error messages of WinMain, each with its own window. The arguments are ZXString<char>, the callee frees them
	const DWORD kShowError = 0x006BF5B8;
	const DWORD kShowLinkError = 0x006BFCF4;
	static auto ShowError = reinterpret_cast<void(__thiscall*)(void* ecx, const char* sText, const char* sText2, const char* sText3)>(kShowError);
	static auto ShowLinkError = reinterpret_cast<void(__thiscall*)(void* ecx, const char* sText, const char* sLink)>(kShowLinkError);

	// The path is a Ztl_bstr_t, whose only member points to the text pointer. The callee frees it
	const DWORD kGetObject = 0x00404A75;
	const DWORD kGetItem = 0x0040481D;
	static auto IWzResMan__GetObject = reinterpret_cast<VARIANT*(__thiscall*)(void* ecx, VARIANT* pResult, const wchar_t** psPath, VARIANT* pParam, VARIANT* pAux)>(kGetObject);
	static auto IWzProperty__GetItem = reinterpret_cast<VARIANT*(__thiscall*)(void* ecx, VARIANT* pResult, const wchar_t** psPath)>(kGetItem);

	enum ReadState { kReading, kFound, kEmpty };
	struct ResourceRead {
		wchar_t sPath[96];
		ReadState state;
	};
	const LONG kMaxReads = 8; // Power of 2
	static ResourceRead reads[kMaxReads] = {};
	static volatile LONG nReads = 0;

	static int nPacket = -1;

	// CClientSocket. OnError and OnClose throw the same code, so the reason is lost behind them
	const DWORD kOnConnect = 0x0049BE7E;
	const DWORD kOnError = 0x0049D123;
	const DWORD kOnClose = 0x0049D1BF;
	const DWORD kSendPacket = 0x0049D24F;
	static auto CClientSocket__OnConnect = reinterpret_cast<int(__thiscall*)(void* ecx, int bSuccess)>(kOnConnect);
	static auto CClientSocket__OnError = reinterpret_cast<void(__thiscall*)(void* ecx, int nError)>(kOnError);
	static auto CClientSocket__OnClose = reinterpret_cast<void(__thiscall*)(void* ecx)>(kOnClose);
	static auto CClientSocket__SendPacket = reinterpret_cast<void(__thiscall*)(void* ecx, const BYTE* pPacket)>(kSendPacket);

	enum ConnectionState { kConnecting, kConnected, kFailed, kLost };
	struct Connection {
		char sAddress[64];
		unsigned short uPort;
		SYSTEMTIME time;
		DWORD dwStart;
		DWORD dwConnected;
		DWORD dwEnd;
		ConnectionState state;
		int nError; // Of Winsock. 0 if the server closed the connection
	};
	const int kMaxConnections = 4;
	static Connection connections[kMaxConnections] = {};
	static int nConnections = 0;
	static DWORD dwMainThreadId = 0;

	// Only the opcode and the size: the content can be a password
	struct Packet {
		int nOpcode;
		DWORD dwSize;
		DWORD dwTick;
		int nCount; // The same opcode several times in a row
	};
	const int kMaxPackets = 12;
	struct PacketList {
		Packet packets[kMaxPackets];
		int nPackets;
	};
	static PacketList received = {};
	static PacketList sent = {};
	const int kMaxDisconnects = 5; // In one run of the client, so that a crash still has its entry
	static int nDisconnects = 0;
	static bool bDisconnectWritten = false; // The client throws it a second time in its main loop

	struct Record {
		SYSTEMTIME time;
		DWORD dwTick;
		DWORD dwThreadId;
		char sType[64]; // Empty for a crash
		DWORD dwCode;
		int nOpcode;
		ResourceRead reads[kMaxReads];
		LONG nReads;
		DWORD stack[1536];
		int nStack;
	};
	const int kMaxRecords = 8;
	static Record records[kMaxRecords] = {};
	static int nRecords = 0;
	// The last access violation at the moment it happened. The registers of the unhandled exception filter are wrong
	static CONTEXT faultContext = {};
	static DWORD dwFaultAddress = 0;
	static DWORD dwFaultThreadId = 0;
	static DWORD faultStack[1536];
	static int nFaultStack = 0;
	static int nEntries = 0;
	// At the start of the client, because the functions of Windows for it may use the heap
	static DEVMODEW desktop = {};
	static DISPLAY_DEVICEW graphicsCard = {};
	static CRITICAL_SECTION lock; // The same thread may enter it again

	static wchar_t text[24 * 1024];
	static size_t nText = 0;
	static char utf8[3 * _countof(text)];

	void Add(const wchar_t* sFormat, ...) {
		va_list args;
		va_start(args, sFormat);
		const int nLength = _vsnwprintf_s(text + nText, _countof(text) - nText, _TRUNCATE, sFormat, args);
		va_end(args);
		nText = nLength < 0 ? wcslen(text) : nText + nLength;
	}

#pragma region Capture
	void CopyStack(Record& record, DWORD dwEsp) {
		const DWORD dwBase = (DWORD)((const NT_TIB*)NtCurrentTeb())->StackBase;
		record.nStack = dwEsp < dwBase ? (int)min((dwBase - dwEsp) / sizeof(DWORD), _countof(record.stack)) : 0;
		memcpy(record.stack, (const void*)dwEsp, record.nStack * sizeof(DWORD));
	}

	Record& AddRecord(const CONTEXT* pContext) {
		Record& record = records[nRecords++ % kMaxRecords];
		GetLocalTime(&record.time);
		record.dwTick = GetTickCount();
		record.dwThreadId = GetCurrentThreadId();
		record.sType[0] = 0;
		record.dwCode = 0;
		record.nOpcode = nPacket;
		memcpy(record.reads, reads, sizeof(reads));
		record.nReads = nReads;
		CopyStack(record, pContext->Esp);
		return record;
	}

	// _ThrowInfo -> list of catchable types -> the first one -> name in its type_info
	const char* GetTypeName(const EXCEPTION_RECORD* pRecord) {
		const DWORD* pThrowInfo = (const DWORD*)pRecord->ExceptionInformation[2];
		const DWORD* pTypes = (const DWORD*)pThrowInfo[3];
		const DWORD* pType = (const DWORD*)pTypes[1];
		return (const char*)(pType[1] + 8);
	}

	bool IsType(const Record& record, const char* sName) {
		return strcmp(record.sType, sName) == 0;
	}

	void AddPacket(PacketList& list, int nOpcode, DWORD dwSize) {
		Packet* pLast = list.nPackets > 0 ? &list.packets[(list.nPackets - 1) % kMaxPackets] : nullptr;
		if (pLast != nullptr && pLast->nOpcode == nOpcode) {
			pLast->dwSize = dwSize;
			pLast->dwTick = GetTickCount();
			pLast->nCount++;
			return;
		}
		list.packets[list.nPackets++ % kMaxPackets] = { nOpcode, dwSize, GetTickCount(), 1 };
	}

	Connection* GetConnection() {
		return nConnections > 0 ? &connections[(nConnections - 1) % kMaxConnections] : nullptr;
	}

	void EndConnection(ConnectionState state, int nError) {
		Connection* pConnection = GetConnection();
		if (pConnection != nullptr && pConnection->state <= kConnected) {
			pConnection->state = state;
			pConnection->nError = nError;
			pConnection->dwEnd = GetTickCount();
		}
	}
#pragma endregion

#pragma region Write
	bool IsAfterCall(DWORD dwAddress) {
		const BYTE* p = (const BYTE*)dwAddress;
		return p[-5] == 0xE8 || p[-6] == 0xFF && p[-5] == 0x15 || p[-2] == 0xFF && (p[-1] & 0x38) == 0x10 ||
			p[-3] == 0xFF && (p[-2] & 0x38) == 0x10 || p[-6] == 0xFF && (p[-5] & 0x38) == 0x10;
	}

	// The client as an address, its DLLs as name+offset. False for the DLLs of Windows
	bool GetLocation(DWORD dwAddress, wchar_t (&sResult)[MAX_PATH]) {
		MEMORY_BASIC_INFORMATION info;
		if (VirtualQuery((const void*)dwAddress, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT || info.Type != MEM_IMAGE ||
			(info.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) == 0 ||
			dwAddress < (DWORD)info.BaseAddress + 6) {
			return false;
		}
		wchar_t sPath[MAX_PATH];
		wchar_t sWindows[MAX_PATH];
		const DWORD dwLength = GetModuleFileNameW((HMODULE)info.AllocationBase, sPath, MAX_PATH);
		const UINT nWindows = GetWindowsDirectoryW(sWindows, MAX_PATH);
		if (dwLength == 0 || dwLength >= MAX_PATH || nWindows != 0 && nWindows < MAX_PATH && _wcsnicmp(sPath, sWindows, nWindows) == 0) {
			return false;
		}
		const wchar_t* pName = wcsrchr(sPath, L'\\');
		_snwprintf_s(sResult, _TRUNCATE, L"%s+%X", pName ? pName + 1 : sPath, dwAddress - (DWORD)info.AllocationBase);
		return true;
	}

	void AddStack(const Record& record) {
		Add(L"呼叫路徑：");
		int nFound = 0;
		for (int i = 0; i < record.nStack && nFound < 40; i++) {
			const DWORD dwAddress = record.stack[i];
			wchar_t sLocation[MAX_PATH];
			if (dwAddress >= kCodeBegin + 6 && dwAddress < kCodeEnd) {
				if (!IsAfterCall(dwAddress)) {
					continue;
				}
				_snwprintf_s(sLocation, _TRUNCATE, L"%08X", dwAddress);
			}
			else if (dwAddress < 0x10000 || !GetLocation(dwAddress, sLocation) || !IsAfterCall(dwAddress)) {
				continue;
			}
			Add(nFound == 0 ? L"%s" : nFound % 8 == 0 ? L"\r\n  ← %s" : L" ← %s", sLocation);
			nFound++;
			if (dwAddress >= kWinMain && dwAddress < kWinMainEnd) {
				break; // Everything behind it is left over
			}
		}
		Add(nFound == 0 ? L"無\r\n" : L"\r\n");
	}

	void AddSystemMessage(DWORD dwCode) {
		wchar_t sSystem[256];
		DWORD dwLength = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, dwCode, 0, sSystem, _countof(sSystem), nullptr);
		while (dwLength > 0 && (sSystem[dwLength - 1] <= L' ' || sSystem[dwLength - 1] == L'。')) {
			sSystem[--dwLength] = 0;
		}
		Add(L"%s", dwLength > 0 ? sSystem : L"不明的錯誤");
	}

	void AddMeaning(const Record& record) {
		const bool bZException = IsType(record, ".?AVZException@@");
		const wchar_t* sMeaning = nullptr;
		switch (record.dwCode) {
		case 0x80004003: sMeaning = L"無效的指標：要使用的資料不存在，通常是前面讀取的資源缺少或內容不符"; break;
		case 0x80030002: sMeaning = L"找不到檔案或資源"; break;
		case 0x80004002: sMeaning = L"資料的類型和客戶端預期的不同"; break;
		case 0x8007000E: sMeaning = L"記憶體不足"; break;
		case 5: if (bZException) sMeaning = L"數值檢查不通過：記憶體裡的數值和它的檢查碼不一致"; break;
		case 0x26: if (bZException) sMeaning = L"資料比預期短：通常是伺服器送出的封包格式和客戶端讀取的不一致"; break;
		case 0xC0000005: sMeaning = L"存取違規：讀寫了不存在的記憶體"; break;
		case 0xC00000FD: sMeaning = L"堆疊溢位"; break;
		case 0xC0000094: sMeaning = L"整數除以 0"; break;
		case 0xC000001D: sMeaning = L"無效的指令"; break;
		case 0x21000001: sMeaning = L"無法連上頻道伺服器"; break;
		case 0x21000002: sMeaning = L"與伺服器的連線中斷"; break;
		case 0x22000001: sMeaning = L"無法連上登入伺服器"; break;
		case 0x22000002: sMeaning = L"與登入伺服器的連線中斷"; break;
		}
		if (sMeaning != nullptr) {
			Add(L"%s", sMeaning);
			return;
		}
		if (IsType(record, ".?AVCTerminateException@@")) {
			Add(L"客戶端檢查後自行結束");
			return;
		}
		AddSystemMessage(record.dwCode);
	}

	// The type without the decoration, such as _com_error
	void AddType(const Record& record) {
		if (record.sType[0] == 0) {
			return;
		}
		const char* sName = strncmp(record.sType, ".?AV", 4) == 0 ? record.sType + 4 : record.sType;
		const char* pEnd = strstr(sName, "@@");
		Add(L"，%.*hs", pEnd ? (int)(pEnd - sName) : (int)strlen(sName), sName);
	}

	void AddCode(const Record& record) {
		if (record.dwCode == 0) {
			Add(L"沒有代碼"); // An exception of another kind, such as std::bad_alloc
		}
		else {
			Add(L"0x%08X（%d）", record.dwCode, (int)record.dwCode);
			AddMeaning(record);
		}
		AddType(record);
		Add(L"\r\n");
	}

	void AddReads(const Record& record) {
		if (record.nReads == 0) {
			return;
		}
		const ResourceRead& last = record.reads[(record.nReads - 1) & (kMaxReads - 1)];
		if (last.state != kFound && (record.dwCode == 0x80004003 || record.dwCode == 0x80030002 || record.dwCode == 0x80004002)) {
			Add(L"可能原因：讀取「%s」時沒有得到資料\r\n", last.sPath);
		}
		Add(L"最後讀取的資源（由舊到新）：\r\n");
		for (LONG i = max(record.nReads - kMaxReads, 0); i < record.nReads; i++) {
			const ResourceRead& read = record.reads[i & (kMaxReads - 1)];
			Add(L"  %s%s\r\n", read.sPath, read.state == kFound ? L"" : read.state == kEmpty ? L"  ← 沒有資料" : L"  ← 讀取時出錯");
		}
	}

	void AddDetails(const Record& record) {
		Add(L"錯誤代碼：");
		AddCode(record);
		if (record.nOpcode >= 0) {
			Add(L"正在處理的封包：0x%X（send.ini）\r\n", record.nOpcode);
		}
		AddReads(record);
		AddStack(record);
	}

	void AddNetworkError(int nError) {
		switch (nError) {
		case 0: Add(L"伺服器關閉了連線"); return;
		case WSAECONNRESET: Add(L"連線被伺服器強制關閉，例如伺服器結束或當掉"); break;
		case WSAECONNABORTED: Add(L"連線被這台電腦中止，例如網路中斷、防火牆或防毒軟體"); break;
		case WSAECONNREFUSED: Add(L"伺服器沒有開啟，或位址和埠不正確"); break;
		case WSAETIMEDOUT: Add(L"伺服器沒有回應"); break;
		default: AddSystemMessage(nError);
		}
		Add(L"（%d）", nError);
	}

	void AddSeconds(DWORD dwTime) {
		Add(L"%u.%u 秒", dwTime / 1000, dwTime % 1000 / 100);
	}

	void AddPackets(const wchar_t* sTitle, const PacketList& list) {
		if (list.nPackets == 0) {
			return;
		}
		Add(L"%s", sTitle);
		const DWORD dwTick = GetTickCount();
		for (int i = max(list.nPackets - kMaxPackets, 0); i < list.nPackets; i++) {
			const Packet& packet = list.packets[i % kMaxPackets];
			Add(L"  0x%X，%u 位元組，", packet.nOpcode, packet.dwSize);
			AddSeconds(dwTick - packet.dwTick);
			Add(packet.nCount > 1 ? L"前，連續 %d 個\r\n" : L"前\r\n", packet.nCount);
		}
	}

	void AddConnections() {
		if (nConnections == 0) {
			return;
		}
		Add(L"連線（由舊到新）：\r\n");
		for (int i = max(nConnections - kMaxConnections, 0); i < nConnections; i++) {
			const Connection& connection = connections[i % kMaxConnections];
			Add(L"  %02d:%02d:%02d  %hs 埠 %d  ", connection.time.wHour, connection.time.wMinute, connection.time.wSecond, connection.sAddress, connection.uPort);
			switch (connection.state) {
			case kConnecting:
				Add(L"還沒有連上");
				break;
			case kConnected:
				Add(i == nConnections - 1 ? L"連線中" : L"由客戶端結束，例如切換頻道");
				break;
			case kFailed:
				Add(L"連線失敗，經過 ");
				AddSeconds(connection.dwEnd - connection.dwStart);
				if (connection.nError != 0) {
					Add(L"，");
					AddNetworkError(connection.nError);
				}
				break;
			case kLost:
				Add(L"連上 ");
				AddSeconds(connection.dwEnd - connection.dwConnected);
				Add(L"後中斷，");
				AddNetworkError(connection.nError);
				break;
			}
			Add(L"\r\n");
		}
		AddPackets(L"最後收到的封包（由舊到新，send.ini）：\r\n", received);
		AddPackets(L"最後送出的封包（由舊到新，recv.ini）：\r\n", sent);
	}

	void Begin() {
		SYSTEMTIME time;
		GetLocalTime(&time);
		nText = 0;
		Add(L"==================== %04d-%02d-%02d %02d:%02d:%02d ====================\r\n",
			time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
	}

	// Addresses, not RAM: the client crashes when it has no room for something, even if the computer has enough memory
	void AddMemory() {
		SYSTEM_INFO system;
		GetSystemInfo(&system);
		const ULONGLONG uEnd = (ULONGLONG)(DWORD)system.lpMaximumApplicationAddress + 1;
		ULONGLONG uFree = 0, uLargest = 0, uMapped = 0, uPrivate = 0, uImage = 0;
		MEMORY_BASIC_INFORMATION info;
		for (ULONGLONG uAddress = 0; uAddress < uEnd && VirtualQuery((const void*)(DWORD)uAddress, &info, sizeof(info)) != 0; uAddress += info.RegionSize) {
			if (info.State == MEM_FREE) {
				uFree += info.RegionSize;
				uLargest = max(uLargest, (ULONGLONG)info.RegionSize);
			}
			else {
				(info.Type == MEM_MAPPED ? uMapped : info.Type == MEM_IMAGE ? uImage : uPrivate) += info.RegionSize;
			}
		}
		Add(L"遊戲可用的記憶體：還剩 %d MB，共 %d MB，最大的連續空間 %d MB\r\n", (int)(uFree >> 20), (int)(uEnd >> 20), (int)(uLargest >> 20));
		Add(L"已使用：WZ 檔 %d MB，圖片與資料 %d MB，程式 %d MB\r\n", (int)(uMapped >> 20), (int)(uPrivate >> 20), (int)(uImage >> 20));
	}

	// The primary monitor, the client only uses this one to start Direct3D
	void KeepDisplay() {
		desktop.dmSize = sizeof(desktop);
		if (!EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &desktop)) {
			desktop.dmPelsWidth = 0;
		}
		DISPLAY_DEVICEW device = {};
		device.cb = sizeof(device);
		for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); i++) {
			if (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) {
				graphicsCard = device;
				break;
			}
		}
	}

	void AddDisplay() {
		if (desktop.dmPelsWidth != 0) {
			Add(L"主螢幕：%dx%d，%d Hz，%d 位元色，%s\r\n", (int)desktop.dmPelsWidth, (int)desktop.dmPelsHeight,
				(int)desktop.dmDisplayFrequency, (int)desktop.dmBitsPerPel, graphicsCard.DeviceString);
		}
	}

	void End() {
		AddConnections();
		AddDisplay();
		AddMemory();
		Add(L"\r\n");

		wchar_t sPath[MAX_PATH];
		wchar_t sOldPath[MAX_PATH];
		const DWORD dwLength = GetModuleFileNameW(nullptr, sPath, MAX_PATH);
		wchar_t* pName = dwLength != 0 && dwLength < MAX_PATH ? wcsrchr(sPath, L'\\') : nullptr;
		if (pName == nullptr) {
			return;
		}
		pName[1] = 0;
		wcscpy_s(sOldPath, sPath);
		if (wcscat_s(sPath, kFileName) != 0 || wcscat_s(sOldPath, kOldFileName) != 0) {
			return;
		}
		WIN32_FILE_ATTRIBUTE_DATA data;
		if (GetFileAttributesExW(sPath, GetFileExInfoStandard, &data) && (data.nFileSizeHigh != 0 || data.nFileSizeLow > kMaxFileSize)) {
			MoveFileExW(sPath, sOldPath, MOVEFILE_REPLACE_EXISTING);
		}
		HANDLE hFile = CreateFileW(sPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hFile == INVALID_HANDLE_VALUE) {
			DEBUG(L"Unable to write Error.log");
			return;
		}
		DWORD dwWritten;
		if (GetLastError() != ERROR_ALREADY_EXISTS) {
			WriteFile(hFile, "\xEF\xBB\xBF", 3, &dwWritten, nullptr); // Otherwise Notepad could guess another encoding
		}
		const int nSize = WideCharToMultiByte(CP_UTF8, 0, text, (int)nText, utf8, sizeof(utf8), nullptr, nullptr);
		WriteFile(hFile, utf8, nSize, &dwWritten, nullptr);
		CloseHandle(hFile);
	}

	const Record& GetRecord(int nIndex) {
		return records[nIndex % kMaxRecords];
	}

	// The client catches an error inside of a window message and throws the same code again in its main loop,
	// so the place is in the first of them
	void AddLastException() {
		const int nOldest = max(nRecords - kMaxRecords, 0);
		int nFirst = nRecords - 1;
		if (nFirst < 0) {
			return;
		}
		while (nFirst > nOldest && GetRecord(nFirst - 1).dwCode == GetRecord(nFirst).dwCode && IsType(GetRecord(nFirst - 1), GetRecord(nFirst).sType) &&
			GetRecord(nFirst).dwTick - GetRecord(nFirst - 1).dwTick < 5000) {
			nFirst--;
		}
		AddDetails(GetRecord(nFirst));

		// The client turns some errors into another one, such as during its start
		const DWORD dwTick = GetRecord(nFirst).dwTick;
		bool bTitle = false;
		for (int i = max(nFirst - 3, nOldest); i < nFirst; i++) {
			if (dwTick - GetRecord(i).dwTick < 5000) {
				if (!bTitle) {
					Add(L"前 5 秒內的其他錯誤（可能已經處理好，不一定有關）：\r\n");
					bTitle = true;
				}
				Add(L"  ");
				AddCode(GetRecord(i));
			}
		}
	}

	void WriteMessage(const char* sMessage) {
		EnterCriticalSection(&lock);
		if (++nEntries <= kMaxEntries) {
			wchar_t sWide[1024] = {};
			if (sMessage != nullptr) {
				MultiByteToWideChar(CP_ACP, 0, sMessage, -1, sWide, _countof(sWide) - 1);
			}
			Begin();
			Add(L"遊戲關閉，畫面上的訊息：%s\r\n", sWide[0] != 0 ? sWide : L"（沒有文字）");
			AddLastException();
			End();
		}
		LeaveCriticalSection(&lock);
	}

	// The client returns to the login screen, or closes itself if it can't connect to the login server either
	void WriteDisconnect(const Record& record) {
		EnterCriticalSection(&lock);
		if (!bDisconnectWritten && ++nDisconnects <= kMaxDisconnects && ++nEntries <= kMaxEntries) {
			const Connection* pConnection = GetConnection();
			const bool bLost = pConnection != nullptr && pConnection->state == kLost;
			Begin();
			Add(L"遊戲沒有當掉，但是%s\r\n", record.dwCode == 0x21000001 ? L"連不上頻道伺服器" : L"與伺服器的連線中斷了");
			if (bLost) {
				Add(L"原因：");
				AddNetworkError(pConnection->nError);
				Add(L"。詳細原因請看伺服器在同一時間的記錄\r\n");
			}
			Add(L"錯誤代碼：");
			AddCode(record);
			if (record.nOpcode >= 0) {
				Add(L"正在處理的封包：0x%X（send.ini）\r\n", record.nOpcode);
			}
			if (!bLost) {
				AddStack(record); // The client itself has decided it, such as after a refused change of the channel
			}
			End();
		}
		bDisconnectWritten = true;
		LeaveCriticalSection(&lock);
	}

	void WriteCrash(const EXCEPTION_POINTERS* pException) {
		EnterCriticalSection(&lock);
		if (++nEntries <= kMaxEntries) {
			const EXCEPTION_RECORD* pRecord = pException->ExceptionRecord;
			const bool bFault = pRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
				dwFaultAddress == (DWORD)pRecord->ExceptionAddress && dwFaultThreadId == GetCurrentThreadId();
			const CONTEXT* pContext = bFault ? &faultContext : pException->ContextRecord;
			Begin();
			Add(L"遊戲當掉，沒有顯示訊息\r\n");
			if (pRecord->ExceptionCode == kCppException) {
				AddLastException(); // Nobody caught it
			}
			else {
				const DWORD dwAddress = (DWORD)pRecord->ExceptionAddress;
				wchar_t sLocation[MAX_PATH] = L"";
				if (dwAddress < kCodeBegin || dwAddress >= kCodeEnd) {
					GetLocation(dwAddress, sLocation);
				}
				Add(L"位置：%08X %s\r\n", dwAddress, sLocation);
				if (pRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && pRecord->NumberParameters >= 2) {
					const ULONG_PTR uKind = pRecord->ExceptionInformation[0];
					Add(L"%s0x%08X\r\n", uKind == 0 ? L"讀取的位址：" : uKind == 1 ? L"寫入的位址：" : L"執行的位址：", pRecord->ExceptionInformation[1]);
				}
				Add(L"暫存器：eax %08X ebx %08X ecx %08X edx %08X esi %08X edi %08X ebp %08X esp %08X\r\n", pContext->Eax, pContext->Ebx,
					pContext->Ecx, pContext->Edx, pContext->Esi, pContext->Edi, pContext->Ebp, pContext->Esp);
				Record& record = AddRecord(pContext);
				record.dwCode = pRecord->ExceptionCode;
				if (bFault) {
					record.nStack = nFaultStack; // The filter runs on the same stack and may have overwritten it
					memcpy(record.stack, faultStack, nFaultStack * sizeof(DWORD));
				}
				AddDetails(record);
			}
			End();
		}
		LeaveCriticalSection(&lock);
	}
#pragma endregion

#pragma region Hooks
	void KeepFault(const EXCEPTION_POINTERS* pException) {
		EnterCriticalSection(&lock);
		faultContext = *pException->ContextRecord;
		dwFaultAddress = (DWORD)pException->ExceptionRecord->ExceptionAddress;
		dwFaultThreadId = GetCurrentThreadId();
		const NT_TIB* pTib = (const NT_TIB*)NtCurrentTeb();
		const DWORD dwEsp = faultContext.Esp;
		const DWORD dwBase = (DWORD)pTib->StackBase;
		nFaultStack = dwEsp >= (DWORD)pTib->StackLimit && dwEsp < dwBase ? (int)min((dwBase - dwEsp) / sizeof(DWORD), _countof(faultStack)) : 0;
		memcpy(faultStack, (const void*)dwEsp, nFaultStack * sizeof(DWORD));
		LeaveCriticalSection(&lock);
	}

	// Runs for every C++ exception and access violation, also for those that are caught
	LONG CALLBACK OnException(EXCEPTION_POINTERS* pException) {
		const EXCEPTION_RECORD* pRecord = pException->ExceptionRecord;
		if (pRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
			KeepFault(pException);
			return EXCEPTION_CONTINUE_SEARCH;
		}
		// Without an object it is the same exception, thrown again in a catch block
		if (pRecord->ExceptionCode != kCppException || pRecord->NumberParameters < 3 || pRecord->ExceptionInformation[1] == 0 || pRecord->ExceptionInformation[2] == 0) {
			return EXCEPTION_CONTINUE_SEARCH;
		}
		const DWORD dwError = GetLastError();
		EnterCriticalSection(&lock);
		Record& record = AddRecord(pException->ContextRecord);
		strncpy_s(record.sType, GetTypeName(pRecord), _TRUNCATE);
		const DWORD* pObject = (const DWORD*)pRecord->ExceptionInformation[1];
		if (IsType(record, ".?AV_com_error@@")) {
			record.dwCode = pObject[1]; // Behind the virtual table
		}
		else if (strncmp(record.sType, ".?AVC", 5) == 0 || strncmp(record.sType, ".?AW4", 5) == 0 || IsType(record, ".?AVZException@@")) {
			record.dwCode = pObject[0];
		}
		const bool bSilent = IsType(record, ".?AVCTerminateException@@") && record.dwCode == kSilentTermination;
		if (IsType(record, ".?AVCDisconnectException@@")) {
			WriteDisconnect(record);
		}
		LeaveCriticalSection(&lock);
		if (bSilent) {
			WriteMessage(nullptr);
		}
		SetLastError(dwError);
		return EXCEPTION_CONTINUE_SEARCH;
	}

	// The client sets its own filter after this one, so it is only remembered
	static LPTOP_LEVEL_EXCEPTION_FILTER pClientFilter = nullptr;
	LONG WINAPI OnCrash(EXCEPTION_POINTERS* pException) {
		WriteCrash(pException);
		return pClientFilter != nullptr ? pClientFilter(pException) : EXCEPTION_CONTINUE_SEARCH;
	}

	static auto _SetUnhandledExceptionFilter = decltype(&SetUnhandledExceptionFilter)(GetProcAddress(GetModuleHandleW(L"KERNEL32"), "SetUnhandledExceptionFilter"));
	LPTOP_LEVEL_EXCEPTION_FILTER WINAPI SetUnhandledExceptionFilter_Hook(LPTOP_LEVEL_EXCEPTION_FILTER pFilter) {
		const LPTOP_LEVEL_EXCEPTION_FILTER pOld = pClientFilter;
		pClientFilter = pFilter;
		return pOld;
	}

	void __fastcall ShowError_Hook(void* ecx, void* edx, const char* sText, const char* sText2, const char* sText3) {
		WriteMessage(sText);
		ShowError(ecx, sText, sText2, sText3);
	}

	void __fastcall ShowLinkError_Hook(void* ecx, void* edx, const char* sText, const char* sLink) {
		WriteMessage(sText);
		ShowLinkError(ecx, sText, sLink);
	}

	ResourceRead& BeginRead(const wchar_t** psPath) {
		ResourceRead& read = reads[(InterlockedIncrement(&nReads) - 1) & (kMaxReads - 1)];
		const wchar_t* sPath = psPath != nullptr ? *psPath : nullptr;
		wcsncpy_s(read.sPath, sPath != nullptr ? sPath : L"", _TRUNCATE);
		read.state = kReading; // Stays if the client throws
		return read;
	}

	VARIANT* EndRead(ResourceRead& read, VARIANT* pResult) {
		read.state = pResult->vt == VT_EMPTY ? kEmpty : kFound;
		return pResult;
	}

	VARIANT* __fastcall IWzResMan__GetObject_Hook(void* ecx, void* edx, VARIANT* pResult, const wchar_t** psPath, VARIANT* pParam, VARIANT* pAux) {
		ResourceRead& read = BeginRead(psPath);
		return EndRead(read, IWzResMan__GetObject(ecx, pResult, psPath, pParam, pAux));
	}

	VARIANT* __fastcall IWzProperty__GetItem_Hook(void* ecx, void* edx, VARIANT* pResult, const wchar_t** psPath) {
		ResourceRead& read = BeginRead(psPath);
		return EndRead(read, IWzProperty__GetItem(ecx, pResult, psPath));
	}

	int __fastcall CClientSocket__OnConnect_Hook(void* ecx, void* edx, int bSuccess) {
		Connection* pConnection = GetConnection();
		if (pConnection != nullptr && pConnection->state == kConnecting) {
			if (bSuccess) {
				pConnection->state = kConnected;
				pConnection->dwConnected = GetTickCount();
			}
			else {
				EndConnection(kFailed, 0);
			}
		}
		return CClientSocket__OnConnect(ecx, bSuccess);
	}

	void __fastcall CClientSocket__OnError_Hook(void* ecx, void* edx, int nError) {
		const Connection* pConnection = GetConnection();
		EndConnection(pConnection != nullptr && pConnection->state == kConnecting ? kFailed : kLost, nError);
		CClientSocket__OnError(ecx, nError);
	}

	void __fastcall CClientSocket__OnClose_Hook(void* ecx, void* edx) {
		EndConnection(kLost, 0);
		CClientSocket__OnClose(ecx);
	}

	// COutPacket: the data at 4, its length at 8. It isn't encrypted yet
	void __fastcall CClientSocket__SendPacket_Hook(void* ecx, void* edx, const BYTE* pPacket) {
		const BYTE* pData = *(const BYTE* const*)(pPacket + 4);
		const DWORD dwLength = *(const DWORD*)(pPacket + 8);
		if (pData != nullptr && dwLength >= sizeof(WORD)) {
			AddPacket(sent, *(const WORD*)pData, dwLength - sizeof(WORD));
		}
		CClientSocket__SendPacket(ecx, pPacket);
	}

	// mov eax, dwHandler; call; the beginning of every function with an exception handler
	bool IsFunction(DWORD dwAddress, DWORD dwHandler) {
		const DWORD kProlog = 0x00A8A81C;
		const BYTE* p = (const BYTE*)dwAddress;
		return p[0] == 0xB8 && *(const DWORD*)(p + 1) == dwHandler && p[5] == 0xE8 && dwAddress + 10 + *(const DWORD*)(p + 6) == kProlog;
	}
#pragma endregion
}

namespace ErrorLog {
	PacketScope::PacketScope(int nOpcode) : nOld(nPacket) {
		nPacket = nOpcode;
	}

	PacketScope::~PacketScope() {
		nPacket = nOld;
	}

	bool Hook() {
		if (!IsFunction(kShowError, 0x00ACDF80) || !IsFunction(kShowLinkError, 0x00ACE014)) {
			DEBUG(L"Unable to match the error messages of the client");
			return false;
		}
		InitializeCriticalSection(&lock);
		dwMainThreadId = GetCurrentThreadId();
		KeepDisplay();
		ULONG uGuarantee = 64 * 1024; // Enough to write the file after a stack overflow of this thread, the main thread
		SetThreadStackGuarantee(&uGuarantee);
		pClientFilter = _SetUnhandledExceptionFilter(OnCrash);
		return AddVectoredExceptionHandler(1, OnException) != nullptr &&
			SHOOK(true, &_SetUnhandledExceptionFilter, SetUnhandledExceptionFilter_Hook) &&
			SHOOK(true, &ShowError, ShowError_Hook) && SHOOK(true, &ShowLinkError, ShowLinkError_Hook);
	}

	bool HookResources() {
		if (!IsFunction(kGetObject, 0x00A9ED20) || !IsFunction(kGetItem, 0x00A9EC9C)) {
			DEBUG(L"Unable to match the resource functions of the client");
			return false;
		}
		return SHOOK(true, &IWzResMan__GetObject, IWzResMan__GetObject_Hook) && SHOOK(true, &IWzProperty__GetItem, IWzProperty__GetItem_Hook);
	}

	bool HookConnection() {
		if (!IsFunction(kOnConnect, 0x00AAAC65) || !IsFunction(kOnError, 0x00AAAD4C) || !IsFunction(kOnClose, 0x00AAAD70) || !IsFunction(kSendPacket, 0x00AAAD84)) {
			DEBUG(L"Unable to match the connection of the client");
			return false;
		}
		return SHOOK(true, &CClientSocket__OnConnect, CClientSocket__OnConnect_Hook) && SHOOK(true, &CClientSocket__OnError, CClientSocket__OnError_Hook) &&
			SHOOK(true, &CClientSocket__OnClose, CClientSocket__OnClose_Hook) && SHOOK(true, &CClientSocket__SendPacket, CClientSocket__SendPacket_Hook);
	}

	void OnConnecting(const char* sAddress, unsigned short uPort) {
		if (GetCurrentThreadId() != dwMainThreadId) {
			return; // Of a Windows library
		}
		Connection& connection = connections[nConnections++ % kMaxConnections];
		connection = {};
		strncpy_s(connection.sAddress, sAddress, _TRUNCATE);
		connection.uPort = uPort;
		GetLocalTime(&connection.time);
		connection.dwStart = GetTickCount();
		bDisconnectWritten = false;
	}

	void OnReceive(int nOpcode, DWORD dwSize) {
		AddPacket(received, nOpcode, dwSize);
	}
}
