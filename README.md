# StoutWall ReBuild 2

当前内部测试版：**1.1.9.2611B**（PE 数值版本 `1.1.9.2611`）。4K 壁纸的界面预览使用 1920×1080 图像；桌面应用、保存与导出仍保留选定原尺寸。

2026-11-29 主线改用固定 DIP 的摄影画廊界面：主窗 560×620（三页）、工作台 1040×660（三栏），主题导出为独立模态窗。核心区域、标题栏、浮层、菜单与确认框均由 Direct2D 1.0 + DirectWrite 1.0 绘制；仅图库路径、主题名称和主题保存目录使用原生单行 Edit。当前结果与截图见 [本轮验收报告](docs/ui-redesign-20261129/README.md)。

主工程采用 C++17 / Win32，x86、静态 CRT、PE 子系统 6.01。gallery.dll 与 DDT/EDT 格式保留；后端网络、图库和调度业务通过原有单工作线程运行。完整 Windows 7 实机验收尚待进行，本机检查不代替 Windows 7 验收。

src/ui 按主题、图标、控件原语、窗口壳、主窗、工作台、查看器、模态窗和应用绑定层拆分。早期 WPF/复刻线的死源码、旧布局生成器与未引用资源已退出主线。九项业务资源与 34 个微软 Fluent 图标打包在资源 DLL 中。微软图标的 MIT 许可和上游来源位于 resources/icons/。

2026-12-10 加入七日壁纸模式：仅必应中国、必应国际官方源可用，获取今日及过去七天共八张壁纸，复用图库的顺序、随机、暂停与频率调度。八张应用尺寸原图与一个 JSON 保存在数据目录的 7-days 下，其他预览尺寸按需缓存；工作台支持应用所选日期、收藏与五尺寸入库。切换自建源时安全回退每日一图。实现、回滚保护与验收证据见 [七日模式交付说明](docs/seven-days-20261210/REPORT.md)。

前置静态审计见 [工程审计](docs/TECH_AUDIT_PRE_UI_REDESIGN_261129.md)。docs/ui-review-20261128、docs/ux-handoff-20261128 和早期性能记录仅作为历史设计与行为基线保留，不代表当前渲染实现。

## 已确认边界

- 原易语言 1.1.0 是未完成功能的半成品，不应将七日壁纸和主题包自选视为已实现业务。
- gallery.dll 使用 x86 stdcall、ANSI 文本和串行会话；调用方必须是 32 位进程并显式管理生命周期。
- 新程序采用 Unicode 界面和 UTF-8 配置；图库格式继续由兼容层处理。
- 网络、配置、系统壁纸与图库写入需隔离测试，发布前建立可重复回归矩阵。
- 测试过程不读写旧软件的自动启动配置。

## 构建与运行

运行 `cmd /c build.cmd`，产物位于 `build/win32`。需要 Windows、Git、Visual Studio C++ x86 构建工具和 Windows SDK。默认工具链路径为 `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat`，MSVC 14.44、SDK 10.0.26100.0；其他安装可设置 `STOUTWALL_VSBUILD`、`STOUTWALL_MSVC_VERSION` 和 `STOUTWALL_SDK`。

首次构建会下载 7-Zip 25.01 的固定源码修订，静态编译独立的 7za.exe，并随产物保存许可文件。自研 network / platform / library、界面和后端分别构建为静态库后链接到主程序，全部使用 /MT；不再分发三个自研代码 DLL。assets.dll 只保留界面实际使用的旧图标、二维码等资源；旧数据库兼容层 gallery.dll 保留，以维持现有图库格式和业务行为。此结构不是零 DLL 分发。原版运行依赖及校验值见 [依赖说明](dependencies/README.md)。

无参数启动使用 `%LOCALAPPDATA%\StoutWall` 下的专用配置和图库；首次运行会在新根实例锁后安全复制旧 `%LOCALAPPDATA%\StoutWallReBuild2` 的用户文件，并按设置更新桌面。日常运行使用普通用户权限（asInvoker）。开启自启在 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 登记 `StoutWallReBuild2 = "<当前安装路径>\StoutWall.exe" -q`，关闭时删除该命名值；不创建计划任务。`-q` 启动仅显示托盘，托盘不可用时显示主窗。同一数据目录只运行一个实例：重复静默启动直接退出，重复手动启动唤回原主窗。

验收必须使用 `--test-mode` 或 `--ui-test`，该模式不会应用桌面壁纸，自启开关只写隔离配置，配置可用 `--data-root` 和 `--config` 指向独立测试目录。真实注册表专项 `tools/run_startup_integration_test.cmd` 只操作一次性测试键，不改产品 Run 项。完整架构、旧易语言复用边界、回归结果与长期测试清单见 [2026-12-07 中期重制报告](docs/MIDTERM_REBUILD_REPORT_20261207.md)。本机实测和 Win7 SP1 待测项见 [验收记录](docs/ACCEPTANCE.md)。

网络超时、取消、证书拒绝、三源下载及挂起请求下退出的复测入口和接续待办见 [网络验收与接续记录](docs/NETWORK_ACCEPTANCE.md)。

2026-11-21 进一步完成本机 Computer Use 实测和真实五分钟图库轮播，修复 UHD 收藏主题导出、Unicode 主题名称、参数遮挡和键盘导航。最终双启动 GUI、主题专项、后端及在途退出回归均通过，详细范围与日志见 [本机验收与修复记录](docs/LOCAL_ACCEPTANCE.md)。Win7 实机验收按用户要求留后续。

## 许可

延续原仓库的 [PolyForm Noncommercial License 1.0.0](LICENSE)。7-Zip 构建产物附带其上游许可。
