# Joe Android Emulator 项目交接与 V1.0 → V1.1.0 阶段总结报告

- **日期**：2026-12-12
- **主仓库目录**：`C:\Users\joech\Documents\ChatGPT\Joe Android Emulator`
- **当前版本**：`V1.1.0`（Git 提交：`a6064bb`）
- **目标平台**：Windows 11 x64（实测主机：ASUS ROG Strix G18 G814JIR / i9-14900HX / RTX 4070 Laptop GPU / 16 GiB RAM / Windows 11 家庭版 26H2 x64）
- **技术栈**：C++17 · Qt 6.12.1 Widgets · CMake 4.3.1 · Visual Studio 2026 (MSVC v145) · Google Android Emulator 37.3.10.0 · Official Platform-Tools 37.0.3 (ADB)

---

## 一、核心设计原则（严格保持未变更）

以下四项已批准产品决策在 V1.0 与 V1.1.0 中均完整遵守：

1. **单实例管理**：同一时间仅管理由 Joe 启动的一台受管模拟器；外部设备与真机仅只读展示，不接管、不批量强杀。
2. **独立显示窗口**：Android 虚拟设备画面由官方引擎独立窗口渲染显示，Joe 负责桌面控制、状态监测与设备交互。
3. **仅管理已有 AVD**：外部引用本机已准备好的 Android SDK 与 AVD，不内置、不打包官方引擎或系统镜像。
4. **默认单 APK 首次安装不覆盖**：通过 `adb -s <serial> install -R <apk>` 显式禁用 AOSP 默认替换行为，已有同名应用不会被覆盖。

---

## 二、项目交接与环境梳理

1. **交接审查与主仓库定位**：
   - 初期从早期 V0.1 评审目录（`Documents\Codex\2026-12-12\joe-android-emulator-windows-gui-android`）启动审查并搭建过渡骨架；
   - 随后定位到正式 V1.0 主仓库 `C:\Users\joech\Documents\ChatGPT\Joe Android Emulator`（已包含 M1–M6 成果、`.deps\Qt` Qt 6.12.1、`.deps\sdk` 官方 SDK 与测试 AVD `Joe_API_35`）。
2. **过渡文件安全清理**：
   - 经用户确认后，已清理前期过渡创建的 `D:\Qt`、`D:\Android`、`Documents\Codex\...\JoeAndroidEmulator`、`work\aqt-venv`、`work\aqt-settings.ini` 以及主仓库 `out\` 下的临时测试产物。
   - 清理后 D 盘恢复至 `152.24 GB` 可用空间，主仓库与 Codex 原始评审报告完整无损。

---

## 三、V1.0 正式发布包验收结果（M7）

- **单元测试**：Release x64 构建下 CTest **5/5** 全部通过（`session.safety`、`windows.ownership`、`gui.no_sdk`、`application.guard`、`android.adapters`，耗时 `1.36s`）。
- **产物完整性与数据边界**：
  - 正式包：`outputs\Joe-Android-Emulator-1.0.0-win-x64.zip`（SHA-256：`895D7E8692E080415613A293791082EBFCA441FC65C9CFC0B1F2509A35CFD9EA`）
  - 可执行文件 SHA-256 与构建输出完全一致（`AB5995335138B68BFBE8490B328CDF4967B4111EDB7C43B8CED5E9BBF3C60A37`），仅含 17 个桌面运行文件，**零 Android 引擎、镜像、AVD、密钥、日志或 APK 夹带**。
- **单实例互斥与路径兼容性**：
  - 从 ZIP 独立解压目录重复启动第二份程序，正确提示“Joe 已在本次 Windows 会话中运行，请使用已打开的管理窗口。”并安全退出（退出码 `0`）。
  - 含空格路径（`Joe Android Emulator\.deps\sdk`）脱离 Android Studio 运行正常。
- **连续 3 轮真机 GUI 启停实测**（`Joe_API_35`，Android 15 API 35 x86_64，WHPX 10.0.26300，RTX 4070）：

| 轮次 | 启动至就绪 | 峰值内存（QEMU / Joe） | 就绪探针验证 | 安全停机耗时 | 残留进程 / `5554–5555` 监听 / ADB PID |
|---|---|---|---|---|---|
| 第 1 轮 | `5.53s` | `1224.2 MB` / `68.1 MB` | `sys.boot_completed=1` + `pm path android` | `23.35s` | `0` / `0` / `17148`（未变） |
| 第 2 轮 | `5.55s` | `1173.3 MB` / `68.1 MB` | 同上 + 3 项 APK GUI 实测 | `22.28s` | `0` / `0` / `17148`（未变） |
| 第 3 轮 | `5.11s` | `1253.7 MB` / `71.3 MB` | `sys.boot_completed=1` + `pm path android` | `21.34s` | `0` / `0` / `17148`（未变，`adb devices -l` 为空） |

- **第 2 轮 APK GUI 实测**：
  - 新签名包 `dev.joe.emulator.releasecheck` 首次安装成功（第三方应用 `3 → 4`，`firstInstallTime = lastUpdateTime = 2026-12-12 22:35:40`）。
  - 重复提交同一 APK 被显式拒绝（`安装未完成 · 设备已安装该应用，已拒绝覆盖。`），时间戳保持不变。
  - 提交损坏文件 `corrupt-test.apk` 明确报错（`安装未完成 · 无法解析 APK，请检查文件和签名。`），应用列表完好。

---

## 四、V1.1.0 新增功能交付与实机验收（M8）

### 1. 本版新增与改进内容

| 模块 | 实现要点 | 对应文件 |
|---|---|---|
| **实时资源监控** | 通过 Windows Job Object（`JobObjectBasicProcessIdList` + `K32GetProcessMemoryInfo`）只读汇总受管进程组工作集内存、进程数与运行时长，每 2 秒刷新，停机后归零 | `src/platform/Host.{h,cpp}`、`src/application/Manager.{h,cpp}`、`src/ui/MainWindow.cpp` |
| **一键 PNG 截图** | 新增无损二进制读取 `Runner::runBinary` 与 PNG 文件头校验；调用 `adb -s <serial> exec-out screencap -p` 原子写入 `%USERPROFILE%\Pictures\JoeAndroidEmulator\Joe_yyyyMMdd-HHmmss.png`，旁置「截图目录」快捷打开按钮 | `src/android/Sdk.{h,cpp}`、`src/application/Manager.{h,cpp}`、`src/ui/MainWindow.cpp` |
| **启动与安全卸载第三方应用** | 严格校验包名格式且仅允许操作 `-3` 第三方列表；支持选中后点击「启动应用」（或双击包名）拉起应用；「卸载应用」强制二次确认核对设备序列号与包名，卸载后自动刷新列表 | `src/android/Sdk.{h,cpp}`、`src/application/Manager.{h,cpp}`、`src/ui/MainWindow.cpp` |
| **拖拽安装 APK** | 主窗口支持单 `.apk` 文件拖拽，放置后自动切换至「应用管理」页并弹出与按钮安装一致的确认框（默认 `-R` 不覆盖） | `src/ui/MainWindow.{h,cpp}` |
| **列表选中与打包脚本修复** | 同时监听 `itemSelectionChanged` 与 `currentItemChanged` 兼容鼠标/键盘/辅助功能选中；`tools/Package-Windows.ps1` 补齐 `System.IO.Compression.FileSystem` 加载以兼容 PowerShell 5.1 | `src/ui/MainWindow.cpp`、`tools/Package-Windows.ps1` |

### 2. V1.1.0 构建、测试与真机验收数据

- **构建与测试**：Release x64 零警告编译通过；扩充后的 CTest **5/5** 全量通过（耗时 `1.26s`），新增覆盖 `EngineJob::stats()`、包名校验、二进制 PNG 流读取、未配置拦截与 V1.1 按钮状态。
- **正式发布包**：
  - 解压目录：`outputs\Joe-Android-Emulator-1.1.0-win-x64\JoeAndroidEmulator.exe`
  - 压缩包：`outputs\Joe-Android-Emulator-1.1.0-win-x64.zip`（SHA-256：`E7E66E574AF639C84568077E478BDD4872F0692212D1F29BCF1A7A5E9C7A9AA7`）
- **真机 GUI 全流程实测（`Joe_API_35`）**：
  - 冷启动至就绪：`15.29s`。
  - 实时资源监控动态更新：`运行时长 00:00:14 · 引擎内存 2150 MB · 进程数 5` → `运行时长 00:00:16 · 引擎内存 2560 MB · 进程数 5`。
  - 一键截图：成功保存 `Joe_20261212-225227.png`（`1,328,880 bytes`，真实分辨率 **`1080×2280`**）。
  - 安装测试包 `dev.joe.emulator.appverify`：成功（`安装成功，未替换已有应用。`）。
  - 启动应用：选中 `com.github.kr328.clash` 点击「启动应用」返回 `已请求在独立窗口启动 com.github.kr328.clash。`。
  - 安全卸载：选中 `dev.joe.emulator.appverify` 点击「卸载应用」→ 弹窗确认「卸载」→ 提示 `已卸载第三方应用 dev.joe.emulator.appverify。`，并经 `adb shell pm list packages -3` 核实已移除。
  - 安全停机与退出：`21.26s` 确认停机，监控条归零，残留 `emulator`/`qemu-system-x86_64` 进程为 `0`，`5554/5555` 监听为 `0`，ADB 服务 PID `17148` 不变，系统 VBS 维持为 `2`，主窗口退出码 `0`。

---

## 五、代码与工程目录结构

```text
C:\Users\joech\Documents\ChatGPT\Joe Android Emulator\
├── CMakeLists.txt                     # 顶层工程配置（V1.1.0 / C++17 / MSVC x64）
├── .gitignore                         # 严格排除 .deps/、out/、outputs/、*.apk、*.log
├── src/
│   ├── CMakeLists.txt                 # Qt 6.12.1 目标与测试定义
│   ├── domain/Session.{h,cpp}         # 纯 C++ 状态机、ADB 解析、端口分配与写权限守卫
│   ├── platform/Host.{h,cpp}          # Windows Job Object 进程归属、端口监听检查与资源统计
│   ├── android/Sdk.{h,cpp}            # SDK 校验、隔离环境变量、QProcess 文本与二进制执行器
│   ├── application/Manager.{h,cpp}    # 会话控制器（启停、轮询绑定、安装、启动/卸载应用、截图）
│   ├── ui/MainWindow.{h,cpp}          # Fusion 桌面界面（虚拟设备 / 应用管理 / 运行诊断 / 环境设置）
│   └── app/{main.cpp,Version.rc}      # 入口、会话级单实例互斥锁与 Windows 版本资源
├── tests/
│   ├── session_tests.cpp              # 领域状态机与解析单测
│   ├── host_tests.cpp                 # Job Object 隔离与内存统计单测
│   ├── adapter_tests.cpp              # 进程执行器、PNG 二进制流与包名/参数单测
│   ├── manager_tests.cpp              # 未配置拦截守卫单测
│   ├── gui_tests.cpp                  # 无 SDK 模式 UI 状态单测
│   └── fixtures/AndroidManifest.xml   # 自制测试 APK 清单
├── tools/
│   ├── New-TestApk.ps1                # 生成本地临时签名测试 APK
│   └── Package-Windows.ps1            # 独立桌面运行包构建、依赖检查与 ZIP 打包
├── docs/
│   ├── V0.1-review.md                 # 初始环境检测与架构评审
│   ├── Local-use.md                   # V1.1 本地使用说明
│   ├── progress.md                    # M1–M8 开发与验收流水记录
│   └── Joe-Android-Emulator-V1.1-Summary.md  # 本文档
└── outputs/
    ├── Joe-Android-Emulator-1.0.0-win-x64(.zip)
    └── Joe-Android-Emulator-1.1.0-win-x64(.zip)
```

---

## 六、已知边界与未验证事项

1. **拖拽安装手势**：主窗口 `dragEnterEvent` / `dropEvent` 已接入单 `.apk` 文件校验并复用确认安装流程，但尚未通过自动化脚本模拟 OS 级拖拽动作，建议桌面手动拖入一个 `.apk` 体感复核。
2. **Windows 10 x64**：本机仅实测 Windows 11 26H2 x64，Windows 10 兼容性保持“未验证”。
3. **对外分发许可合规**：当前构建仅供本机开发与测试使用；如未来面向公众分发，需另行完成 Qt 6 许可（LGPL v3 / 商业许可）与 Android SDK 条款法务审查。

---

## 七、快速使用与后续 V1.2 路线建议

### 1. 直接运行 V1.1.0
直接双击或运行：
```text
C:\Users\joech\Documents\ChatGPT\Joe Android Emulator\outputs\Joe-Android-Emulator-1.1.0-win-x64\JoeAndroidEmulator.exe
```

### 2. 本地重新编译与打包命令
```powershell
Set-Location 'C:\Users\joech\Documents\ChatGPT\Joe Android Emulator'
$cmake = 'E:\Visual Studio\1\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest = 'E:\Visual Studio\1\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe'

& $cmake --build out\win64 --config Release --parallel 1
& $ctest --test-dir out\win64 -C Release --output-on-failure
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\Package-Windows.ps1 -Name 'Joe-Android-Emulator-1.1.1-win-x64'
```

### 3. V1.2 候选迭代方向（待用户确认）
- **启动参数配置**：支持在界面配置并保存 GPU 模式（`auto` / `host` / `swiftshader_indirect` 软件回退）、冷启动选项（`-no-snapshot-load`）、音频开关（`-no-audio`）与内存/核数设置。
- **AVD 生命周期管理**：展示 AVD 硬件参数（API 级别、ABI、分辨率、RAM），支持安全的 Wipe Data、复制、新建与删除 AVD。
- **V2.0 远期评估**：多实例并发管理或窗口画面嵌入（涉及核心单实例架构调整，待专项设计评审）。
