# Joe Android Emulator V2.0.0 阶段交付总结报告

- **项目仓库**：`C:\Users\joech\Documents\ChatGPT\Joe Android Emulator`
- **目标平台**：Windows 11 x64（C++17 + Qt 6.12.1 Widgets/OpenGL + CMake + MSVC v145）
- **底层引擎**：官方 Google Android Emulator 37.3.10.0 + ADB 37.0.3（不替换引擎、不改动系统虚拟化/VBS）
- **最终交付包**：`outputs\Joe-Android-Emulator-2.0.0-win-x64.zip`
  - **SHA-256**：`4C1A6473842312FB0BA840E62DA59FA72755A23510B9D7AEE900F89FF01D0244`

---

## 一、从 V1.1 到 V2.0 的里程碑演进总览

| 版本 | 核心定位 | 关键交付能力 | 发布包 SHA-256 |
|---|---|---|---|
| **V1.2.0** | 应用桌面与高级启动配置 | 零 Root `joe-appmeta.dex` 真实图标与名称提取、圆角图标网格/列表切换、搜索、安装卸载自动刷新；`gpu/ram/cores/coldBoot/noAudio` 高级启动参数（不改原 `config.ini`） | `35CC8B77DB892E05542F8E291C6FA1974C537EF9E68779F5BDE3A228E6BCE7F0` |
| **V1.3.0** | 宿主机互通与自研 gRPC 底座 | 零第三方重型依赖的原生 HTTP/2 (`h2c`) gRPC 客户端与 Protobuf 线协议编解码；双向剪贴板、文件拖放快传、可控双向同步共享目录（冲突保留副本）、原生 H.264 MP4 录屏 | `A69DA08AECFC0F012FEA352644C8CEDFA8B552DD4FEFB4F5322A9B9292E8BAC9` |
| **V1.4.0** | 虚拟定位 | `QPainter` + `Qt6Network` 轻量瓦片地图选点（零 WebEngine 内存开销、支持离线网格）、手动坐标与城市预设、GCJ-02 转 WGS-84 纠偏、GPX/KML 解析与动态路线模拟、`setGps(passiveUpdate=false)` 防回滚注入 | `E655F352ACC956DA32A90DCDAA5EF929871B4717120A2E6C825C1C4528DD1DCB` |
| **V1.5.0** | 网络环境仿真 | 宿主机物理网卡与系统代理只读检测（透明复用 QEMU NAT，零物理网卡改动）、Wi-Fi/移动数据开关、预设与自定义弱网带宽/延迟（`adb emu network`）、设备全局 HTTP 代理与宿主机代理一键映射（`10.0.2.2`） | `D2DB954FEFECA6E2201C4A54F07C53DAE7507552F9D1F9403ECE5BA3DA2277CD` |
| **V1.6.0** | Google 服务生态 | 下载校验官方 `system-images;android-35;google_apis_playstore;x86_64`（SHA-1 匹配）、安全 AVD 创建向导（拒绝覆盖既有设备）、独立创建并验收 `Joe_Play_API_35`（非 Root `user` 构建，含 GMS/Play 商店）；修复 `user` 构建首次启动 `adbd` 重连问题 | `C04B70599DEEAD25B1C98CDBAF3869AE44F93500F21AE3398E347B592943F647` |
| **V2.0.0** | 统一窗口桌面模拟器 | `-qt-hide-window` + gRPC `streamScreenshot(RGBA8888)` + `QOpenGLWidget` 统一画面与右侧工具栏（返回/主页/多任务/旋转/音量/截图/录屏/快捷导航/停止）、触控/滚轮滑动/双指缩放/键盘转发、会话级 `grpc.token` 真鉴权与 `grpc-status` 严格校验、独立窗口兼容模式回退 | `4C1A6473842312FB0BA840E62DA59FA72755A23510B9D7AEE900F89FF01D0244` |

---

## 二、V2.0.0 最终实测验收证据

1. **构建与自动化测试**：
   - MSVC v145 Release x64 **0 警告**编译通过。
   - CTest **5/5 全量通过**（`1.40s`）：`session.safety`、`windows.ownership`、`gui.no_sdk`、`application.guard`、`android.adapters`。
   - 打包校验通过：`Qt6Core` / `Qt6Gui` / `Qt6Widgets` / `Qt6Network` / `Qt6OpenGL` / `Qt6OpenGLWidgets` / `platforms\qwindows.dll` / MSVC CRT 完整部署，且严格拦截一切 Android SDK、镜像、AVD、APK 与密钥文件。
2. **双 AVD 统一窗口真机验收（含实景窗口视觉核验）**：
   - **`Joe_API_35`（AOSP API 35）**：统一窗口 `21.48s` 就绪，独立 QEMU 窗口数 `0`，实测 `511×1080 · 30–31 fps`（`204 帧`），实时横屏旋转 `1080×511`，应用桌面启动应用自动回跳统一画面，安全停机 `21.55s`。
   - **`Joe_Play_API_35`（Google Play 非 Root `user` 构建）**：统一窗口 `19.52s` 就绪，实测 `511×1080 · 14–30 fps`（`426 帧`），成功将官方 Google Play 商店登录页完整渲染于统一主窗口内，安全停机 `21.53s`。
3. **兼容模式与严格鉴权回归**：
   - 勾选「独立窗口兼容模式」后正常拉起原生窗口（`Standalone qemu windows visible: 1`），取消勾选恢复统一窗口。
   - 在严格 `grpc-status == 0` 校验下，通过 `%LOCALAPPDATA%\Temp\avd\running\pid_*.ini` 自动获取的会话 `grpc.token` 实测通过剪贴板推送与虚拟定位注入。
4. **安全与系统不变量**：
   - 原有 `Joe_API_35.avd\config.ini` SHA-256 全程零修改：`EB70C19157EB7181B95A3D0A6C50FEA1C0E1195E566A313744C317782CCD1044`。
   - Windows VBS 状态全程保持 `2`，未改动 BIOS、系统虚拟化开关、宿主机网卡配置或全局环境变量。
   - 未执行 `adb kill-server`，验收结束后残留 `qemu`/`emulator`/`JoeAndroidEmulator` 进程数为 `0`，`5554/5555/8554` 监听端口数为 `0`。

---

## 三、如实说明未覆盖与已知边界

1. **跨操作系统矩阵**：仅在当前开发机 **Windows 11 x64 (i9-14900HX / RTX 4070 Laptop / 16 GB RAM)** 完成真机验证；尚未在 Windows 10 x64 或纯核显/无独显主机上实测。
2. **Google 账号端到端人工登录**：已验证官方 `google_apis_playstore` 非 Root 镜像、GMS、Play 商店界面与宿主机代理一键映射（`10.0.2.2:7897`）；因不持有也不应自动输入用户真实 Google 账号密码，实际账号登录与商店应用下载留待用户按需登录验收。同时受官方模拟器硬件机制限制，不具备硬件级 Play Integrity 强认证，Joe 不做任何安全绕过。
3. **软件发行许可**：桌面端使用 Qt 6.12.1 动态库（LGPLv3/GPLv3）并调用本机 Android SDK，当前发布包供本地使用与验收；若未来对外公开发布或商用分发，仍需单独完成合规许可与第三方归属声明审查。
