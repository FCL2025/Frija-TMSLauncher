#include "pch.h"
#include "SkillFormula.h"

#include <climits>
#include <cmath>

namespace {
	const int kMaxDepth = 32;

	class Parser {
	public:
		Parser(const wchar_t* sFormula, int nLevel) : m_p(sFormula), m_nLevel(nLevel) {}

		bool Run(double& result) {
			result = Sum();
			Skip();
			return m_ok && *m_p == 0 && std::isfinite(result);
		}

	private:
		void Skip() {
			while (*m_p == L' ') {
				m_p++;
			}
		}

		bool Take(wchar_t c) {
			Skip();
			if (*m_p != c) {
				return false;
			}
			m_p++;
			return true;
		}

		double Fail() {
			m_ok = false;
			return 0;
		}

		double Sum() {
			double value = Product();
			while (m_ok) {
				if (Take(L'+')) {
					value += Product();
				}
				else if (Take(L'-')) {
					value -= Product();
				}
				else {
					break;
				}
			}
			return value;
		}

		double Product() {
			double value = Factor();
			while (m_ok) {
				if (Take(L'*')) {
					value *= Factor();
				}
				else if (Take(L'/')) {
					const double divisor = Factor();
					value = divisor != 0 ? value / divisor : Fail();
				}
				else {
					break;
				}
			}
			return value;
		}

		double Brackets() {
			if (!Take(L'(') || ++m_nDepth > kMaxDepth) {
				return Fail();
			}
			const double value = Sum();
			m_nDepth--;
			return Take(L')') ? value : Fail();
		}

		double Factor() {
			// Without recursion, because a sign can be repeated
			bool bNegative = false;
			while (Take(L'-')) {
				bNegative = !bNegative;
			}
			const double value = Value();
			return bNegative ? -value : value;
		}

		double Value() {
			Skip();
			if (*m_p == L'(') {
				return Brackets();
			}
			if (Take(L'x') || Take(L'X')) {
				return m_nLevel;
			}
			if (Take(L'u')) {
				return std::ceil(Brackets());
			}
			if (Take(L'd')) {
				return std::floor(Brackets());
			}
			return Number();
		}

		// Not wcstod, which also reads 1e5, 0x10 and nan
		double Number() {
			double value = 0;
			double scale = 1;
			bool bDigit = false;
			bool bPoint = false;
			for (; (*m_p >= L'0' && *m_p <= L'9') || (*m_p == L'.' && !bPoint); m_p++) {
				if (*m_p == L'.') {
					bPoint = true;
					continue;
				}
				bDigit = true;
				value = value * 10 + (*m_p - L'0');
				scale = bPoint ? scale * 10 : scale;
			}
			return bDigit ? value / scale : Fail();
		}

		const wchar_t* m_p;
		const int m_nLevel;
		int m_nDepth = 0;
		bool m_ok = true;
	};

	bool IsNameCharacter(wchar_t c) {
		return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_';
	}
}

namespace SkillFormula {
	bool Calculate(const wchar_t* sFormula, int nLevel, int& nResult) {
		double value;
		if (sFormula == nullptr || !Parser(sFormula, nLevel).Run(value)) {
			return false;
		}
		nResult = (int)max((double)INT_MIN, min((double)INT_MAX, value));
		return true;
	}

	long ToOldMastery(long nMastery) {
		return max(0, (nMastery - 10 + 4) / 5);
	}

	std::wstring Describe(const std::wstring& sText, const std::function<bool(const std::wstring& sName, std::wstring& sValue)>& getValue) {
		std::wstring sResult;
		for (size_t i = 0; i < sText.size();) {
			if (sText[i] != L'#') {
				sResult += sText[i++];
				continue;
			}
			size_t nEnd = i + 1;
			while (nEnd < sText.size() && IsNameCharacter(sText[nEnd])) {
				nEnd++;
			}
			// A text can follow without a space. #c starts a colour, it is no value
			std::wstring sValue;
			while (nEnd > i + 1 && !getValue(sText.substr(i + 1, nEnd - i - 1), sValue)) {
				nEnd--;
			}
			if (nEnd > i + 1) {
				sResult += sValue;
				i = nEnd;
			}
			else {
				sResult += sText[i++];
			}
		}
		return sResult;
	}
}
