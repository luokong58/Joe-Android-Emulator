# Joe Android Emulator 1.0 · 本机使用

适用于 Windows 11 x64。请保留同目录 DLL 和 platforms 文件夹。程序调用本机 SDK，不包含 Android 官方引擎、镜像或测试 APK。本构建仅供本地开发验收，未经发行许可审查，请勿对外分发。

1. 从此文件夹启动 JoeAndroidEmulator.exe。在「环境设置」选择包含 emulator 和 platform-tools 的 SDK 根目录。若设备放在自定义目录，再选择包含 AVD 的 .ini 文件的目录。
2. 单击「验证并保存」。在「虚拟设备」选择已有 AVD，启动后等待“已就绪”。Android 画面使用独立窗口。
3. 在「应用管理」查看第三方包，选择一个 APK 并核对目标。仅允许首次安装。在「虚拟设备」停止当前实例。
4. 「运行诊断」提供版本、硬件加速与状态信息。若其他服务占用 5037、当前身份不确定、设备失联或停止未确认，请检查对应模拟器窗口。不要按进程名批量结束任务。

也可以用 --sdk 和 --avd-home 参数为本次会话指定绝对路径。它们不会直接写入设置。用户配置保存在 QSettings 用户级 INI，原始引擎日志保存在应用本地数据目录，可能包含个人路径，请勿直接公开。

桌面端采用 Qt 6.12.1 动态库和 MSVC 运行库。Qt 许可见 https://doc.qt.io/qt-6/licensing.html ，Android SDK 条款见 https://developer.android.com/studio 。本地运行和公共发布的许可范围需分别核查。
