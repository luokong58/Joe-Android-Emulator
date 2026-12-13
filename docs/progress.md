# Joe Android Emulator V1.0 开发进度

目标平台为 Windows 11 x64。以 V0.1-review.md 为基线，保留一个受管实例、Android 独立窗口、管理已有 AVD、单 APK 首装四项决策。

## 2026-12-12 · M1

已复核工具链。Visual Studio 2026 与 CMake 可用。初次并行 MSBuild 在沙箱内卡住，改用独立 out/win64 目录和单节点构建。Release 构建通过，CTest 通过 1/1。覆盖 ADB 输出解析、端口选择、身份绑定、失联和安装回执。仍需进行 GUI 与真实 AVD 测试。

用户已确认项目内准备 Qt 和 Android 测试依赖并接受所选正式版 SDK 的许可。测试环境与用户运行时分离，不改系统 PATH、VBS 或虚拟化选项。

## 2026-12-12 · M2

Windows Job Object 与 TCP 监听进程检查已实现。补齐 IPv6 声明后 Release 构建通过，CTest 通过 2/2。程序启动测试子进程并核对进程组归属，端口表使用人工测试数据。当前未用实际引擎验证端口。Qt 6.12.1 Base 和 Platform-Tools 37.0.3 的文件摘要已与官方发布值比对。

## 2026-12-12 · M3

Qt 6.12.1 适配器在 Release 构建通过，CTest 通过 3/3。测试覆盖 QProcess 参数分离、超时、错误处理和解析。AOSP 的 PackageManagerShellCommand 默认允许替换，采用大写 -R 显式禁止替换，需在测试 AVD 上复核重复安装会被拒绝。

## 2026-12-12 · M4

完成设备控制器，Release 构建和 4/4 测试通过。Emulator 37.3.10.0 与 emulator-check.exe 均报告 WHPX 10.0.26300 可用。后者避免了前者处理带空格路径时的额外警告。未变更 Windows 设置。

## 2026-12-12 · M5

Qt Widgets 主窗口与四个页面已接入。Windows 原生窗口中文显示正常，离屏插件未加载系统字体。Release 构建与 CTest 5/5 通过。API 35 AOSP x86_64 镜像经 SHA-1 校验。SDK 命令行工具 24.0 的 sdkmanager 尝试引入 Android CLI 失败，现有 avdmanager 可直接调用。

## 2026-12-12 · 第一轮真实测试

直接解压的引擎缺少本地包注册信息，按下载索引、实际版本和本地 SDK 元数据格式新建 emulator/package.xml 后，avdmanager 创建了 Joe_API_35。打包候选程序读取配置、枚举并启动 Android 15，日志显示 WHPX 已工作、RTX 4070 参与渲染、首次开机耗时 28.805 秒。ADB 实测 sys.boot_completed 为 1，包管理器已响应。Windows 的 emu avd name 在名称与 OK 之间返回了额外空行，初版身份检查拒绝放行，本轮没有安装 APK。手动关闭独立窗口后确认退出。补入空行及歧义输出的回归测试。

## 2026-12-12 · M6

修复版 Release 与 5/5 测试通过。第二轮真实 GUI 验收启动了 Joe_API_35，在 emulator-5554 上安装 dev.joe.emulator.check，将列表从 0 更新到 1。相同 APK 重复安装被拒绝。第一次安装时间及最后更新时间均为 21:14:49，重试后没有改变。点击停止后 ADB 清单为空，5554、5555 释放，服务 PID 17148 保持不变，VBS 为 2。下一步验证正式包及重复启停。

## 2026-12-12 · M7 · V1.0 正式包验收通过

- 单元测试复核：CTest 5/5 全量通过（`session.safety`、`windows.ownership`、`gui.no_sdk`、`application.guard`、`android.adapters`，耗时 1.36s）。
- 正式包产物核查：`outputs\Joe-Android-Emulator-1.0.0-win-x64\JoeAndroidEmulator.exe` 与 Release 编译产物 SHA-256 一致（`AB5995335138B68BFBE8490B328CDF4967B4111EDB7C43B8CED5E9BBF3C60A37`）；ZIP 包（`SHA-256: 895D7E8692E080415613A293791082EBFCA441FC65C9CFC0B1F2509A35CFD9EA`）仅含 17 个桌面运行文件，零 Android 引擎/镜像/密钥/APK 夹带。
- 单实例与含空格路径验证：从 ZIP 解压副本启动时触发单实例互斥提示并安全退出（退出码 0）；含空格路径（`Joe Android Emulator\.deps\sdk`）脱离 Android Studio 运行正常。
- 正式包连续 3 轮真机启停（`Joe_API_35`，Android 15 API 35 x86_64，WHPX 10.0.26300）：
  - 第 1 轮：就绪 5.53s（峰值 QEMU 1224.2 MB / Joe 68.1 MB），停机 23.35s；无残留进程，5554/5555 监听释放，ADB 服务 PID 17148 不变。
  - 第 2 轮：就绪 5.55s（峰值 QEMU 1173.3 MB / Joe 68.1 MB）；经 GUI 安装新签名包 `dev.joe.emulator.releasecheck` 成功（列表 3 → 4，`firstInstallTime`/`lastUpdateTime` 为 `2026-12-12 22:35:40`）；同包重复安装被拒绝（`安装未完成 · 设备已安装该应用，已拒绝覆盖。`）且时间戳不变；损坏包 `corrupt-test.apk` 明确报错（`无法解析 APK，请检查文件和签名。`）；停机 22.28s，无残留，ADB PID 17148 不变。
  - 第 3 轮：就绪 5.11s（峰值 QEMU 1253.7 MB / Joe 71.3 MB），停机 21.34s；`adb devices -l` 为空，无残留进程，5554/5555 释放，ADB PID 17148 不变。
- 系统环境：VBS 维持为 2，未改动 Windows 系统功能、BIOS 或全局环境变量。
- 仍保留“未验证”项：Windows 10 x64 尚未实测；对外公开分发许可尚未完成正式法务评审。

## 2026-12-12 · M8 · V1.1.0 应用与快捷控制发布及真机验收通过

在完整保留 V1.0 四项核心架构决策（单实例、独立窗口、已有 AVD、默认不覆盖安装）的前提下，完成 V1.1.0 功能交付与真机 GUI 端到端验收：

- 新增能力：
  - **实时资源监控**：基于 Windows Job Object (`JobObjectBasicProcessIdList` + `K32GetProcessMemoryInfo`) 只读统计受管引擎总工作集内存、进程数与运行时长，在「虚拟设备」页每 2 秒刷新，停止后归零。
  - **一键截图**：通过 `Runner::runBinary` + `adb -s <serial> exec-out screencap -p` 无损读取 PNG 字节并校验 PNG 文件头，一键保存到 `%USERPROFILE%\Pictures\JoeAndroidEmulator\Joe_*.png`，并提供「截图目录」快捷打开按钮。
  - **应用启动与安全卸载**：在「应用管理」页新增「启动应用」（严格校验包名且仅限第三方列表）与「卸载应用」（二次确认弹窗、核对目标序列号与包名、卸载后自动刷新列表），同步支持双击包名启动。
  - **拖拽安装 APK**：主窗口支持拖入单个本地 `.apk` 文件，自动切换至「应用管理」并复用安装确认框（仍默认传递 `-R` 拒绝覆盖）。
  - **打包脚本兼容性修复**：`tools/Package-Windows.ps1` 补齐 `System.IO.Compression.FileSystem` 程序集加载，兼容 Windows PowerShell 5.1 与 PowerShell 7。
- 构建与单元测试：Release x64 零警告编译通过，CTest 扩充后 **5/5** 全量通过（耗时 1.26s），覆盖 `EngineJob::stats()`、包名校验、二进制 PNG 流读取、未配置写操作拦截与新增 GUI 按钮初始状态。
- 正式发布包：`outputs\Joe-Android-Emulator-1.1.0-win-x64.zip`（SHA-256 `E7E66E574AF639C84568077E478BDD4872F0692212D1F29BCF1A7A5E9C7A9AA7`），经自动依赖与禁带文件校验通过。
- 真机 GUI 端到端验收（`Joe_API_35`，Android 15 API 35 x86_64）：
  - 冷启动至就绪 `15.29s`，实时资源条动态更新（`00:00:14 · 2150 MB · 5 进程` → `00:00:16 · 2560 MB · 5 进程`）。
  - 一键截图保存有效 PNG（`Joe_20261212-225227.png`，`1328880 bytes`，分辨率 `1080×2280`）。
  - 经 GUI 安装临时测试包 `dev.joe.emulator.appverify` 成功；选中 `com.github.kr328.clash` 点击「启动应用」确认启动请求；选中 `dev.joe.emulator.appverify` 点击「卸载应用」经二次确认成功卸载并经 `adb shell pm list packages -3` 核实已移除。
  - 点击「停止设备」`21.26s` 内确认退出，实时监控归零，无残留 `emulator`/`qemu-system-x86_64` 进程，5554/5555 监听释放，ADB 服务 PID `17148` 不变，VBS 维持为 `2`，主窗口退出码 `0`。
  - 注：拖拽 `.apk` 放置事件已完成代码与校验接入，但未通过自动化拖拽模拟实测，建议您在桌面手动拖入一个 `.apk` 做一次体感验收。

## 2026-12-12 · M9 · V1.2.0 模拟器桌面与高级配置发布及真机验收通过

按 [V2.0-roadmap-review.md](V2.0-roadmap-review.md) 批准路线，在不改动底层引擎、不修改原始 AVD 配置的前提下完成 V1.2.0 交付与真机 GUI 全量验收：

- 新增能力：
  - **AVD 硬件参数只读解析与宿主机内存监测**：新增 `readAvdProfile` / `parseAvdConfigText` 与 `hostMemory()`，在「虚拟设备」页实时展示 `[AOSP]/[Google Play]`、API、ABI、分辨率/DPI、默认内存/核数及宿主机可用内存（`< 3.5 GB` 温和预警）。
  - **高级启动配置持久化**：支持在界面配置图形模式（`auto` / `host` / `swiftshader_indirect`）、内存覆写（默认 / `2048` / `3072` / `4096 MB`）、CPU 核数（默认 / `2` / `4` / `6` 核）、冷启动（`-no-snapshot-load`）与静音启动（`-no-audio`），保存至用户级 INI，运行中自动锁定，绝不修改 `.avd\config.ini`。
  - **模拟器应用桌面（真实图标与名称网格，免 Root）**：
    - 内置自研 4.4 KB 零 Root 元数据辅助程序 `src/android/appmeta/JoeAppMeta.java`（编译为 `joe-appmeta.dex` 并嵌入 Qt 资源），通过 `app_process` 批量调用系统 `PackageManager` 光栅化 96×96 PNG 真实图标（原生支持 Adaptive Icon / WebP / VectorDrawable）并读取本地化中文/英文名称与版本号，按 `apkPath` 缓存至本地 `appcache`；同时保留宿主机 `aapt2` + 彩色圆角首字母图标兜底链。
    - 「应用桌面」页默认采用圆角图标网格并支持一键切换详细列表，支持按应用名或包名搜索、单击/双击启动、右键菜单、查看应用详情及安装/卸载后自动刷新桌面。
- 构建与单元测试：Release x64 零警告编译通过，CTest **5/5** 全量通过（`1.28s`），覆盖 `hostMemory()`、AVD 配置解析、启动参数白名单校验、`pm list packages -3 -f` / `META`（含空图标尾随制表符回归）/ `aapt2` 解析、内嵌 DEX 资源与 V1.2 新增界面控件。
- 正式发布包：`outputs\Joe-Android-Emulator-1.2.0-win-x64.zip`（SHA-256：`35CC8B77DB892E05542F8E291C6FA1974C537EF9E68779F5BDE3A228E6BCE7F0`）。
- 真机 GUI 全量验收（`Joe_API_35`，Android 15 API 35 x86_64）：
  - AVD 硬件信息展示：`[AOSP] · API 35 · x86_64 · 1080×2280 @ 440dpi · 默认 2G · 4 核`，宿主机可用内存 `7.0 / 15.6 GB`。
  - 冷启动（`gpu=auto`, `-no-snapshot-load`）：`15.25s–17.29s` 就绪，引擎日志确认 `gles_mode_selected:host` 且无快照加载。
  - 真实图标与名称提取：`com.github.kr328.clash` 提取 `96×96` PNG（`2189 bytes`）与名称 `Clash for Android`（`2.5.12.premium`）；自制测试包提取名称 `Joe Device Check`（`1.0`）。
  - 搜索（按应用名 `Clash` 与按包名 `kr328` 均命中）、网格/列表视图切换、点击启动 `Clash for Android`、安装 `dev.joe.emulator.deskthree` 后桌面自动刷新出现、卸载后自动移除均验证通过。
  - 软件渲染回退启动（`gpu=swiftshader_indirect`, `-no-snapshot-load`）：`21.30s` 就绪，引擎日志确认 `vulkan_mode_selected:swiftshader gles_mode_selected:swiftshader` 与 `Google SwiftShader`。
  - 终验不变量：`Joe_API_35.avd\config.ini` SHA-256 全程零变化（`EB70C19157EB7181B95A3D0A6C50FEA1C0E1195E566A313744C317782CCD1044`）；停机 `21.19s` 确认退出，残留进程 `0`，5554/5555 监听 `0`，ADB PID `17148` 不变，VBS 维持为 `2`，主窗口退出码 `0`。

## 2026-12-13 · M10 · V1.3.0 宿主机互通与自研零依赖 gRPC 底座发布及真机验收通过

- 架构突破：在零新增第三方重型依赖（无需编译 3 GB C++ gRPC/Abseil）下，基于 `Qt6::Network` `QTcpSocket` 与纯 C++17 实现了自研 HTTP/2 (`h2c`) gRPC 客户端（`src/android/GrpcClient.{h,cpp}`）与 Protobuf 线协议编解码器（`src/android/ProtoWire.{h,cpp}`），直连 `emulator.exe -grpc <port> -grpc-use-token`（并经 Windows Job Object 校验端口归属），为 V1.3 剪贴板、V1.4 定位与 V2.0 统一画面提供统一控制底座。
- 新增能力：
  - **双向剪贴板**：接入官方 `setClipboard` / `streamClipboard` RPC，支持防回环自动双向同步与一键发送。
  - **文件快传与可控双向同步共享目录**：支持主窗口拖入非 `.apk` 文件直传 `/sdcard/Download/JoeShared` 并触发媒体库刷新；支持宿主机共享目录 `QFileSystemWatcher` 监听 + 差量双向同步与冲突副本保留。
  - **原生 H.264 MP4 录屏**：通过 `adb shell screenrecord` + 退出前 `SIGINT` 安全封装 `moov` 原子并自动拉回本地，同步清理设备端临时文件。
- 构建与验证：Release x64 零警告通过，CTest 5/5 通过（`1.30s`）；打包产物 `outputs\Joe-Android-Emulator-1.3.0-win-x64.zip`（SHA-256：`A69DA08AECFC0F012FEA352644C8CEDFA8B552DD4FEFB4F5322A9B9292E8BAC9`）。
- 真机 GUI 验收（`Joe_API_35`）：gRPC 通道自动连通；宿主机剪贴板推送成功；双向共享目录验证宿主机→设备与设备→宿主机内容一致；原生 MP4 录屏保存 `Joe_20261213-101551.mp4`（`432,502 bytes`，校验含完整 `ftyp` 与 `moov` 原子，设备端临时文件已清理）；停机 `22.26s` 确认退出，5554/5555/8554 端口全释放，残留进程 `0`，VBS 维持为 `2`。

## 2026-12-13 · M11 · V1.4.0 虚拟定位（静止选点与 GPX/KML 动态路线）发布及真机验收通过

- 新增能力：
  - **轻量级地图选点与坐标管理**（`src/ui/MapWidget.{h,cpp}`）：基于 `QPainter` + `Qt6Network` 实现零 WebEngine 内存开销的瓦片地图控件（支持 OSM 瓦片缓存与离线网格回退、拖拽平移、滚轮缩放、左键选点、轨迹折线与实时位置标记）；支持手动经纬度/海拔输入、常用城市预设及可选 GCJ-02 转 WGS-84 纠偏开关。
  - **GPX 1.1 / KML 2.2 轨迹解析与动态路线模拟**（`src/android/LocationRoute.{h,cpp}`）：支持标准 GPX/KML 文件导入与主窗口拖放加载、Haversine 距离插值与航向计算、多档速度选择（步行/骑行/驾车/高速）、循环播放、暂停/继续/停止控制。
  - **防回滚 GPS 注入**：优先通过自研 gRPC `setGps(passiveUpdate=false)` 实时注入（彻底避免 Emulator LocationUI 回滚覆盖），断连时自动降级至 `adb emu geo fix`。
- 构建与验证：Release x64 零警告通过，CTest 5/5 通过（`1.36s`）；打包产物 `outputs\Joe-Android-Emulator-1.4.0-win-x64.zip`（SHA-256：`E655F352ACC956DA32A90DCDAA5EF929871B4717120A2E6C825C1C4528DD1DCB`）。
- 真机 GUI 验收（`Joe_API_35`）：`7.11s` 就绪；gRPC 静止定位 `35.65860, 139.74540` 注入成功（同时确认 AOSP 空载时 `GnssService` 处于省电 `ProviderRequest[OFF]`，将在 V1.6 Google Play 镜像下进一步验证 GMS 主动位置消费）；导入 3 点 GPX 路线（全长 `2224 m`）并以 `15.0 m/s` 连续推进 4s 实时更新坐标；停机 `22.21s`，0 残留进程与监听端口。

## 2026-12-13 · M12 · V1.5.0 网络环境仿真发布及真机验收通过

- 新增能力：
  - **宿主机网络只读检测**（`src/platform/Host.{h,cpp}`）：只读查询 Windows 活动物理网卡与当前用户 WinINet 系统代理配置，透明复用 QEMU SLIRP/NAT，不桥接也不修改宿主机网卡配置。
  - **实时无线/数据开关与弱网仿真**（`src/android/Sdk.{h,cpp}`、`src/application/Manager.{h,cpp}`、「网络仿真」页 `nav6`）：支持 Wi-Fi / 移动数据实时切换（`svc wifi/data`），支持预设与自定义带宽/延迟（`full`/`5g`/`lte`/`umts`/`edge`/`gprs` 或自定义 kbps/ms，通过 `adb emu network speed/delay` 实时生效），支持实时读取 `emu network status` 与设备端配置。
  - **设备全局 HTTP 代理与宿主机代理一键映射**：支持一键将宿主机 `127.0.0.1:<port>` 映射为模拟器可访问的 `10.0.2.2:<port>`，一键应用与一键清除（`:0`），为 V1.6 Google Play 登录提供直接支撑。
- 构建与验证：Release x64 零警告通过，CTest 5/5 通过（`3.43s`）；打包产物 `outputs\Joe-Android-Emulator-1.5.0-win-x64.zip`（SHA-256：`D2DB954FEFECA6E2201C4A54F07C53DAE7507552F9D1F9403ECE5BA3DA2277CD`）。
- 真机 GUI 验收（`Joe_API_35`）：`11.14s` 就绪；只读识别宿主机适配器 `以太网` 与代理 `127.0.0.1:7897`；实测 Wi-Fi 关闭(`wifi_on=0`)/开启(`wifi_on=1`)、EDGE 弱网（`473600 bits/s`、`80~400 ms`）及恢复满速（`0 ms`）、HTTP 代理写入 `10.0.2.2:7890` 与清除 `:0` 全部由设备端回读确认；停机 `23.17s`，0 残留进程与端口。

## 2026-12-13 · M13 · V1.6.0 Google 服务生态（官方 Google Play API 35）发布及真机验收通过

- 官方镜像部署：下载并校验官方 `system-images;android-35;google_apis_playstore;x86_64`（`x86_64-35_r09.zip`，SHA-1 `2f0054868e6aab3c098acd3decba17a82aed4176` 精确匹配），安装于主仓库 `.deps\sdk\system-images\android-35\google_apis_playstore\x86_64\`。
- 新增能力与关键修复：
  - **系统镜像自动扫描与安全 AVD 创建向导**（`src/android/Sdk.{h,cpp}`、`MainWindow::showCreateAvdDialog`）：自动发现 `[Google Play]` / `[AOSP]` 镜像，新建独立 AVD（默认拒绝覆盖任何同名既有设备），在界面透明提示非 Root 特性、国内代理引导及模拟器无硬件 Play Integrity 认证边界。
  - **Google Play `user` 构建首次启动 `adbd` 重连修复**（`src/domain/Session.{h,cpp}`）：修复首次开机 `adbd` 授权重启导致 `transport_id` 变更触发误锁「连接受限」的问题——在进入 `Ready` 前允许经 Windows Job Object 归属与 AVD 身份校验平滑重绑，进入 `Ready` 后严格锁死 `transport_id`（保留全部原有安全防劫持测试断言）。
- 构建与验证：Release x64 零警告通过，CTest 5/5 通过（`1.45s`）；打包产物 `outputs\Joe-Android-Emulator-1.6.0-win-x64.zip`（SHA-256：`C04B70599DEEAD25B1C98CDBAF3869AE44F93500F21AE3398E347B592943F647`）。
- 真机 GUI 验收（`Joe_Play_API_35`）：通过 Joe UI 向导新建独立 `Joe_Play_API_35`（`[Google Play] · API 35 · x86_64 · 3072M · 4 核`）；`21.28s` 启动就绪；确认 `ro.build.type=user`（真非 Root 官方构建）且 `com.google.android.gms` / `com.android.vending` / `com.google.android.gsf` 完整就绪；实测拉起 Google Play 商店登录页（`UnauthenticatedMainActivity`）、gRPC 双向剪贴板通道连通、gRPC 虚拟定位、宿主机代理一键映射 `10.0.2.2:7897`、截屏保存（`60 KB`）及 `23.27s` 安全停机全部通过；原有 `Joe_API_35.avd\config.ini` SHA-256 全程零变更，0 残留进程与端口。

## 2026-12-13 · M14 · V2.0.0 统一窗口桌面模拟器正式达成与全量验收通过

- 核心能力与关键修复：
  - **统一窗口实时渲染与交互**（`src/ui/ScreenCanvas.{h,cpp}`、`MainWindow`）：基于 `QOpenGLWidget` 与官方 `-qt-hide-window` + gRPC `streamScreenshot(RGBA8888, 1080×1080)` 在 Joe 主窗口内实时渲染 Android 画面；集成右侧快捷工具栏（返回、主页、多任务、横竖屏旋转、音量+/-、截图、MP4 录屏、应用/定位/网络/互通快捷入口与安全停止）；支持左键点击/拖动触控（自动按旋转角还原自然面板坐标）、滚轮平滑触控滑动、`Ctrl+滚轮` 双指缩放、右键/Esc 返回、Home 主页及键盘输入；在「应用桌面」启动应用自动回跳统一画面；保留「独立窗口兼容模式」一键切换开关。
  - **高吞吐视频流优化与会话级 gRPC Token 真鉴权修复**（`src/android/GrpcClient.{h,cpp}`、`src/android/Sdk.{h,cpp}`）：实现 HTTP/2 读游标 `O(1)` 推进与 32MB/64MB 流控窗口；从 `%LOCALAPPDATA%\Temp\avd\running\pid_*.ini` 自动发现当前会话 `grpc.token` 并在 `GrpcClient` 严格校验 `grpc-status == 0`，使画面流、剪贴板与定位全链路实现真实鉴权通过。
- 构建与验证：Release x64 零警告通过，CTest 5/5 全量通过（`1.40s`）；打包产物 `outputs\Joe-Android-Emulator-2.0.0-win-x64.zip`（SHA-256：`4C1A6473842312FB0BA840E62DA59FA72755A23510B9D7AEE900F89FF01D0244`，完整部署 `Qt6OpenGL.dll` 与 `Qt6OpenGLWidgets.dll`，严禁打包任何 SDK/AVD/APK/密钥文件）。
- 双 AVD 真机终验与实景视觉核验：
  - **`Joe_API_35`（AOSP API 35）**：统一窗口 `21.48s` 就绪，独立 QEMU 窗口数 `0`，实测 `511×1080 · 30–31 fps`（`204 帧`），点击旋转实时切换 `1080×511` 横屏，从应用桌面启动应用自动回跳统一画面，实景截图确认方向正立清晰，安全停机 `21.55s`。
  - **`Joe_Play_API_35`（Google Play 非 Root `user` 构建）**：统一窗口 `19.52s` 就绪，实测 `511×1080 · 14–30 fps`（`426 帧`），实景截图确认官方 Google Play 商店登录页完整内嵌于 Joe 统一窗口，安全停机 `21.53s`。
  - **独立窗口兼容模式与严格鉴权回归**：开启兼容模式正常拉起原生窗口（`Standalone qemu windows visible: 1`），严格 `grpc-status == 0` 下双向剪贴板与虚拟定位均实测通过。
  - **安全不变量终检**：原有 `Joe_API_35.avd\config.ini` SHA-256 全程零变更（`EB70C19157EB7181B95A3D0A6C50FEA1C0E1195E566A313744C317782CCD1044`）；VBS 维持为 `2`；残留进程 `0`；5554/5555/8554 监听端口 `0`。
