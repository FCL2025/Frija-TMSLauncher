# Frija-TMSLauncher
TW MapleStory v113-v194 Launcher

> Based on [TMSLauncher](https://github.com/zhyonc/TMSLauncher) by [zhyonc](https://github.com/zhyonc). Special thanks to the original author!

## Feature
- Fix domain: Unable to show ads window if not set
- Skip ads window: Quick start
- Skip opening logo(optional): Set `IsSkipLogo` in `Config.h`, TMS113 only
- Remove login buttons(optional): Find account, find password, soft keyboard, join and official website. Set `IsRemoveLoginButtons` in `Config.h`, TMS113 only
- Show every cash shop item: The Frija-v113 server only sends the items that are not for sale, so the shop no longer depends on the packet size, TMS113 only
- Choose the resolution in the system option window: 800*600, 1024*720, 1280*768, 1600*900, FHD, 2K and 4K, takes effect at once. The background is `UI2.wz/UIWindowNew.img/SysOpt/backgrnd`; without it the window stays as it was. Login, cash shop and auction are always 800*600. Set `IsChangeResolution` in `Config.h`, TMS113 only
- Quick slots next to the status bar: From 1280*768 they are no longer above it, and the button that hides them is removed. Needs the resolution option, TMS113 only
- Opacity of skill effects in the system option window: One slider for your own skills and one for other players, 0% (invisible) to 100% in steps of 5%, takes effect at once. Needs the resolution option and its background. Set `IsChangeSkillEffect` in `Config.h`, TMS113 only
- Show or hide damage numbers in the system option window: One check box for your own damage and one for other players, takes effect at once. Healing is always shown. Needs the resolution option and its background. Set `IsChangeDamageNumber` in `Config.h`, TMS113 only
- Add ability and skill points as fast as you click: Removes the half second between two points of the client. Set `IsFastPointAllocation` in `Config.h`, TMS113 only
- Give all ability points to the primary stat(optional): The automatic distribution of the stat window no longer adds points to the secondary stat. A pirate before the second job still has one button for STR and one for DEX. Set `PrimaryStatOnly` in `Hook.ini`, TMS113 only
- Attack with Chinese units in the detail window of the stat window: Such as 1萬3250 ~ 4萬4565 from 10,000 on. Set `IsChineseAttackRange` in `Config.h`, TMS113 only
- Remove locale check: Still displays unknown text
- Redirect: Modify connection ip and port or resolve remote domain
- Send connection key to server(optional)：Avoid using cmd bat to connect login server
- XOR all packets from server/client(optional): The header and payload of packet will be xor
- Remove Security Client(HS/X3): Let us successfully enter the game without interruption 
- Mount IMG file(optional): Check if base.wz exists? wz default mode or img mode
- Mount Multiple.wz files(optional): Check if base.wz and multiple.wz exists? wz multiple mode or wz default mode 
- Fix window mode error: Allow older clients(BeforeBB) to run at the recent displays
- Customize game window title and icon, and allow multiple game windows
- Change max damage: Uses the max damage that the server announces, up to 999,999,999,999,999 per hit, TMS113 only. For servers that don't announce one, set `MaxDamage` in `Config.h`, up to 2,147,483,647
- Damage skins: Uses the skins of a newer client in `Effect2.wz`, with animated pictures and the units 萬, 億 and 兆. The server decides the skin of every player, so everyone sees the skins of the others, see [DamageSkin](#damageskin), TMS113 only
- Remove the limit of 1999 total weapon attack, magic attack and both defenses, of the player and of monsters, and the limit of 199,999 for a hit of a monster. Raise the max damage as well, otherwise it limits every hit. Set `IsNoAttackLimit` in `Config.h`, TMS113 only
- Raise the limit of 30,000 HP and MP to 999,999. The server has to send the values behind the last field of its packets, see `HpTail.java` in Frija-v113, otherwise nothing changes. Set `IsMoreHp` in `Config.h`, TMS113 only
- Use up to 4GB of memory instead of 2GB: `Launcher.exe` sets a flag in `MapleStory.exe` before the start and keeps the original file as `MapleStory.exe.2gb.bak`. Needs 64-bit Windows, TMS113 only
- Error log: When the client closes itself or crashes, the reason is added to `Error.log` in the MapleStory directory: the message on the screen, the error code and its meaning, the last resources, the packet and the call path. TMS113 only
- Remove CRC: Prevent client crashes after 30 seconds or upon entering field

## Test version
The supported version range is v113-v194  
Please tell me if you find any errors during login to these versions
### Anti-Cheat
- Versions in which HS were removed: v113-v183
- Versions in which BC counldn't be removed: v160-v165
- Versions in which X3 were removed: v184-v194
### CRC
- Versions in which CWvsApp::Run CRC were removed: v113-v182
- Versions in which CWvsContext::OnEnterField CRC were removed: v183-v194
### IMG
1. Supported version range is v113-v194
2. Using `HaRepacker` to convert all wz files except `List.wz` to `Data` folder
3. Put `MoveImg.bat` into `Data` folder
4. Run the bat will quickly format folder name
5. Remove `Base.wz` file from the client root directory to another location
### MultipleWZ
1. Supported version range is v113-v158
2. Using `HaRepacker` to open list.wz
3. Separate other WZ files based on the order defined in List.wz
4. The wz file name format is as follows `Character.wz` `Character2.wz` ... `Character99.wz`
5. There is no need to add wz directory in `Base.wz`
### DamageSkin
1. Supported version is v113
2. Put an `Effect2.wz` with the new structure (`DamageSkin.img/<id>/effect/NoRed0`, `NoRed1`, `NoCri0`, `NoCri1`, `NoCustom`) into the client root directory. Its maple version must be the one of the client, `HaRepacker` can change it
3. On a Frija-v113 server a GM changes the skin with `!damageskin <id>`, such as `!damageskin 319`. 0 is the original look
4. For servers that don't send a skin, set your own one with `DamageSkinID` in `Config.h`
## How to use
### Debug
1. Set `GAME_DIR` in `Launcher.cpp` to MapleStory directory
2. Set `Launcher` as the startup project
3. Set options in `Config.h`, and server address, port, window title, double jump, melee swing, action lock and automatic point distribution in `Hook.ini`
4. Select `Debug x86` and press F5 (run Visual Studio as administrator). It builds both projects and starts the client in `GAME_DIR` with the new `Hook.dll`
5. Only the `Hook.ini` in MapleStory directory is used. Every build adds new settings to the one in `GAME_DIR` and keeps the values that are already set there
6. Debug log is enabled automatically. Recommend using [DebugView](https://learn.microsoft.com/en-us/sysinternals/downloads/debugview) to see debug log

### Release
1. Build solution with `Release x86` mode
2. Put `Launcher.exe`, `Hook.dll` and `Hook.ini` into MapleStory directory. The computer needs the [Visual C++ Redistributable x86](https://aka.ms/vs/17/release/vc_redist.x86.exe)
3. Set server address, port, window title, double jump (`DoubleJump`), shooting at close range instead of swinging (`NoMeleeSwing`), changing equipment or channel right after an attack or a hit (`NoActionLock`) and giving all points to the primary stat (`PrimaryStatOnly`) in `Hook.ini` (`true` or `false`), no need to rebuild
4. Run `Launcher.exe` to connect login server

## Credits
- Special thanks to [zhyonc](https://github.com/zhyonc), the author of the original project [TMSLauncher](https://github.com/zhyonc/TMSLauncher)
- [EmuClient](https://github.com/Riremito/EmuClient) shared by Riremito
- [Tools](https://github.com/Riremito/tools) shared by Riremito
- [kinoko_client](https://github.com/iw2d/kinoko_client) shared by iw2d
- [HaRepacker](https://github.com/lastbattle/Harepacker-resurrected) shared by lastbattle