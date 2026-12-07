# 开发约定

- 所有新 Git 提交均使用中文描述；推送前检查提交描述。
- 当前版本统一定义在 src/Version.h；B 表示内部 beta，PE 数值版本使用不含 B 的四段版本。
- 主线使用 C++17、Win32、Direct2D/DirectWrite。2026-11-29 起按用户定版规范实施核心区纯 Direct2D 1.0 + DirectWrite 1.0，自绘基座位于 src/ui；不再依赖早期复刻线。
- 本机验收使用 --ui-test 或 --test-mode 与新建独立数据目录。测试不能操作真实桌面壁纸、系统自启项或旧软件数据。
- 自启实现为普通权限 HKCU Run + -q；真实注册表回归仅使用 HKCU\Software\StoutWallReBuild2-Tests 下的一次性测试键。隔离 UI/后端模式不得访问正式 Run 项。
- 4K 界面预览使用 1920×1080；桌面应用、保存及导出仍保留所选原尺寸。
- Win7 实机测试暂缓，不能将本机测试结果表述为 Win7 验收通过。
