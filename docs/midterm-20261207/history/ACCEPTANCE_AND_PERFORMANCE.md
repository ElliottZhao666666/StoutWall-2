# H-20261207-001 修改、验收与性能报告

日期：2026-12-07；节点：codex-legion；工程：E:/BlahBlah/e/胖哥每日壁纸/1.1.0UNPACK/StoutWall_ReBuild_2。产品1.1.9.2611B，PE数值版本1.1.9.2611。

## 1. 本次交付状态

范围A/B代码与隔离候选包已形成；范围C已输出独立只读报告。**本单未满足全部验收，维持in_progress，不标done。** 未满足项包括：真实源库560文件完整哈希未核验、11项截图像素几何不符、冷4K和文件写入尾延迟仍高、预取启动后的请求仍可等待860ms、连续请求缺失2条完成计时、同进程外部修改DDT一致性未闭环。候选包用于审阅和真机反馈，不冒充正式发布。

本轮不提交/推送、不改gallery.dll、不改“关于”页内容、不开放排除功能。范围C新发现的问题未修复，见FULL_AUDIT_REPORT_ONLY.md。

## 2. 范围A逐项矩阵

| 条目 | 本轮实现及代码位置 | 截图/验证与结论 |
|---|---|---|
| A1 模态标题栏 | ModalDialogs.cpp:12 showMinimize=false；UiWindowBase.cpp:26、76按窗口类型保留最小化 | 首启/首关、删除两步、清空两步、图库位置、iOS、主题均仅关闭；主窗/工作台仍保留最小化 |
| A1 三处Edit边距 | ModalDialogs.cpp:28-34 字体重设并EM_SETMARGINS左右8×Scale | 主题2处、图库位置1处；UI断言通过；物理IME/长路径光标仍待真机 |
| A2 设置页右轴与层级 | MainWindow.cpp:43-61；同类下拉200DIP；来源146+6+48；测试文字按钮；分组SemiBold/留白；末行去线 | settings-top/bottom、settings-refined-light/bottom和dark-top；视觉已核对 |
| A2 退出柔化 | MainWindow.cpp设置页使用DangerOutline；UiPrimitives.cpp:37-42浅红描边，hover/press红底白字 | settings-bottom；关于页原有退出样式未改 |
| A3 复选框与18色浮层 | UiPrimitives.cpp:55-57明确浅/深描边；ModalDialogs.cpp:7、71色块RGB/300DIP上限；UiPopup.cpp:18-44、59-83限高/滚动/可视选中 | theme-colors-top/scrolled、theme-compatible/dark；键盘翻滚脚本通过；物理拖动待验 |
| A4 工作台 | WorkbenchWindow.cpp:9-23侧栏统一轴线/当前桌面实心强调色/竖图6DIP留白；底部删除边框与连续SplitButton（详情函数） | workbench-light/dark/scroll、portrait-preview-light/dark；保持三栏固定逻辑几何；像素审查有待验项见第3节 |
| A4 深色Toast | UiWindowBase.cpp:88 #2C3138/浅描边/亮字 | 深色状态实际帧可见，非白底浮层 |
| A5 托盘 | UiApp.cpp:149-164标题→说明→作者，276DIP宽限制、分组线、运行模式子菜单 | tray-menu、daily-tray-menu-dark、tray-mode-submenu-dark；每日无上一/下一张；外部关闭脚本通过 |
| A5 iOS | ModalDialogs.cpp:69复制改Copy图标，教程柔和强调入口；product-assets.rc新增Copy | ios-shortcuts；33张64×64白Alpha PNG全部验证；MIT许可随包 |
| A6 截图对应 | tools/run_ui_acceptance.ps1先关闭前一模态再抓首关、修正主题名称/导出流程 | 图08固定对应core-first-close.png，图28对应core-theme-result.png；已逐图目视核验真实内容 |

关于页保护：本轮MainWindow::About到Select之间的UTF8函数段与交接前baseline/source逐字节等同，SHA256=254a015011d5ffd7556725fe0f382e027a823f17465c8f42af0b63fd7ca37eb1。只是保留截图记录，没有重做。

## 3. 构建、功能回归与产物审查

| 检查 | 结果 | 原始证据/边界 |
|---|---|---|
| 最终完整构建 | PASS，exit0，编译器warning/error匹配0 | release-candidate/build-final.log；build.cmd:20为/W4 /WX /MT C++17；链接/OPT:REF /OPT:ICF |
| PE/版本 | PASS；x86 0x014C，子系统6.01，无动态CRT/黑名单新API/延迟导入；数值四段1.1.9.2611 | release-candidate/pe-audit.json；字符串版本允许B |
| assets / DLL | assets 285,696 B（279KiB）；9项旧业务图像无损检查通过，33图标通过；gallery815,104 B且哈希固定 | artifact-audit.json非几何项均通过；gallery SHA256=af9aaf5a5b2770632eaa7baa8d65cb02c773edb057bb694cf6e7960370f6bef4 |
| backend集成 | PASS，exit0 | backend-final.log：模式、暂停、空/单图库、坏图、删除/收藏、导出迁移回滚、缓存截断/校验与DDT重启失效、网络超时/取消/线程退出 |
| theme集成 | PASS，exit0 | theme-final.log：两格式五尺寸、单收藏、中文名、同名保护、原字节、坏包重试、非法JPEG/尺寸/名称 |
| preview小fixture | PASS，exit0 | preview-final.log；16条基准，与275条不可混比 |
| preview 275条 | PASS，exit0；速度未全部改善 | preview-275-final.log；设备重建/坏图清旧帧/4,211,824字节大图完整读取/原尺寸导出通过 |
| UI核心 | 134 PASS / 0 FAIL / 1 LIMIT；40图 | core-ui-results.log；真实HWND/D2D帧+程序消息，不是物理鼠标测试 |
| UI专项 | 68 PASS / 0 FAIL；24图 | refinement-ui-results.log；模式说明/五尺寸/空心Play/菜单/竖图/缓存等 |
| 资源与像素审查 | **101 PASS / 11 FAIL，共112检查，未全过** | release-candidate/artifact-audit.json；11个pixel_geometry项见下；不删失败项 |
| 在线 | 三源metadata+15 JPEG PASS | final/network-online-evidence-20261207.log；元数据日期20261207；沙箱12007/HTTP0失败已保留并联网重跑 |
| 空闲关闭与重开 | PASS，13次backend实际空闲关闭+120次DLL开/读/关 | idle-final.log；前后元数据、收藏数量一致；不能外推无限时长无泄漏 |
| 275条顺序/滚动压力 | 顺序probe RESULT PASS，275条UI28次滚动exit0 | final/pressure-sequential-20261207.log、pressure-current-20261207；坏预览20260826已保留并验证跳过 |

像素失败清单：clear-step1/2、delete-step1/2、gallery-location、ios-shortcuts、main-dpi-200、theme-compatible、theme-modern、workbench-dark/light。例：workbench-light PNG为2080×1320，而脚本按100%DPI期待1040×660；theme-modern为1080×1080而期待540×540；main-dpi-200为2240×2480，而期待1120×1240。UI场景中相应逻辑DIP断言通过，两者不能互相覆盖。模拟DPI后的系统反馈/截图时实际DPI需进一步测量，当前证据不足以仅归罪于脚本，也不足以证明真实混合DPI已通过。

最新版核心log的200%记录为wanted1120×1240、work1920×1080、actual1120×1240；即使尺寸吻合，也超出工作区。前一轮记录work1920×1032、actual1120×1100属于另一运行，均保留，不能混写成最新数据。

## 4. 范围B架构与有效边界

| 改动 | 调用链与实证 | 状态 |
|---|---|---|
| 冷启解耦 | UiApp.cpp:53 InitializeImmediate→Frame→Done(1):90→异步CompleteInitialization(106)；ProductBackend.cpp:850-940 | 首屏配置/当前缓存先出，索引扫描后台；加载期操作/模态busy有返回恢复 |
| 扫完即缓存 | CompleteInitialization→LoadRecords→CloseLibraryAndSaveCache→关DLL后GalleryFingerprint/WriteRecordCache（ProductBackend.cpp:359-390） | 强杀模拟后热启仍命中；缓存写失败不会假装成功保存 |
| 空闲关库 | UiApp.cpp:140低优先1800ms任务→CloseLibraryIfIdle；EnsureLibraryOpen按需重开 | 13次backend关闭及120次wrapper循环过；同进程外部变更未闭环，见C14 |
| 预取防抖/两段 | UiApp.cpp:64增加generation；139延时1100ms第一段1080p；79再投104低优先原图任务；ProductBackend.cpp:1252-1253校验目标 | 可取消未开始任务；已经进入DLL的4K提取不能中断，停顿后抢点仍可能等待 |
| 微打点 | Library.cpp:85-109 日期、5个字段、编码转换、整记录；PerformanceTrace.hpp | 定位到DLL字段调用占主要部分；Gallery_GetFavorite没有独立标签，剩余项不能全部归因编码或某一个导出函数 |

首屏指标口径：first_interactive从UiApp.cpp:53的startupAt_开始，**不包含之前services.Initialize和主窗Create**；它是内部准备阶段至可交互绑定，不是进程启动到用户首帧总耗时。index_ready是后台CompleteInitialization耗时，不是从进程入口算的累计。首次HWND/D2D创建由独立preview基准另报。

| 275条样本 | startup_config_current | first_interactive（有限口径） | metadata_load | index_ready |
|---|---:|---:|---:|---:|
| 冷启动早先测量 |42.357ms|47ms|20,502.7ms|22,103.1ms|
| 强杀模拟冷扫 |41.733ms|47ms|20,942.3ms|未记录|
| 同root强杀后热启 |34.348ms|47ms|32.738ms|1,180.61ms|
| 最终UI连续测试冷扫 |84.335ms|719ms|20,797.1ms|见原始profile|

不能宣称“全库索引1.18秒冷加载”或“整个应用47ms启动”。缓存消除重复扫描的价值成立，首次20余秒全扫仍在后台发生。

## 5. 同口径顺序probe前后对照（275条，ms）

| 指标 | 改前P50/P95/Max | 改后P50/P95/Max | 结论 |
|---|---|---|---|
| 冷UHD Next，n24 |717.258 / 1042.642 / 1159.385|871.200 / 1188.521 / 1373.327|未改善，DLL回源仍慢|
| 同步预取工作，n24 |1009.203 / 1176.940 / 1232.317|909.577 / 1097.803 / 1116.802|仍约一秒|
| 预取后Next，n24 |23.425 / 27.665 / 1039.158|23.148 / 27.875 / 920.766|中位很快，尾部仍高|
| backend初始化单次 |15424.904|16355.097|同步初始化本身没消失；UI已拆分|
| metadata_load单次 |14447.1|见冷扫20,502.7|不同运行有波动，不计算虚假的加速比例|

probe直接同步调用PrefetchNext，绕过UI防抖（tools/library_pressure_probe.cpp:51-62），不能用它证明1100ms策略。以下补测才走Application/TaskRunner。

## 6. 最终候选UI连续请求与停顿后请求（ms）

| 场景 | 提交数/有效完成时长 | 队列等待P50/P95/Max | 提交至Done P50/P95/Max |
|---|---|---|---|
| 连续下一张，完成后约200ms再请求 |24 / 22（2条完成计时缺失）|0 / 0 / 16|2157 / 3828 / 7453|
| 停顿约3.6s后下一张 |24 / 24|0 / 0 / 860|1860 / 4594 / 4875|

STOUTWALL_PROFILE保留48条排队数据、46条完成数据；按queue分隔关联区段，不错误地取前24个完成样本充当第一组。日志无ui-errors文件，场景RESULT PASS只证明脚本执行，不能据此填补2条缺失时长。P50取排序中位上值，P95取floor((n-1)×0.95)。通过OnClick/ready驱动，忙时按钮本来禁用，未模拟物理鼠标每秒数十次的全部输入排队。

current_jpeg_write共48次：P50=1540.95，P95=4550.29，Max=5774.88。此区段覆盖WriteFile全部行为：文件创建/写/flush/关闭/替换/重试。它不区分具体syscall，**不能断言是杀毒、磁盘或某个API造成**。这说明仅优化预取无法解决当前端到端体验。后续应增加分段IO诊断，再经授权优化写入路径。

UI压力峰值：Private105,259,008 B，WS121,364,480 B，句柄362。空闲关库独立测试：初始179句柄/20,647,936 B Private，循环10至120均178句柄/18,636,800 B Private；再次构造后端后Private29,958,144 B，与多实例仍存活有关，不能把差值直接判泄漏。

## 7. 元数据微打点与预览

最终冷扫：275次日期API合计1467.852ms；1375次字段API合计12894.017ms；同1375次CP_ACP→UTF16转换合计5.430ms；275条ReadRecord wrapper合计18777.753ms；总metadata_load20797.1ms。字段API P50/P95/Max=9.0854/18.1417/21.0679ms；整记录P50/P95/Max=65.7045/120.407/129.265ms。

字段读取明显比编码转换昂贵。wrapper剩余约5878ms包含Gallery_GetFavorite、赋值、检查及微打点开销，尚未单独分解；不能把它全写作DLL某函数耗时，也不应反编译DLL。

| 275条preview指标 | 本任务前一候选测量 | 最终候选测量 |
|---|---:|---:|
| 同步backend初始化 |16052.377|23927.797|
| 首次图库模式 |695.154|1432.205|
| 主窗创建+首绘 |856.915|1287.388|
| 工作台骨架 |21.706|57.809|
| 查看器首绘 |26.757|57.624|
| 查看器重绘P50/P95 |0.409 / 1.122|1.685 / 4.404|
| 1080p解码P50/P95 |15.442 / 16.685|23.994 / 28.805|
| 缩略图像素字节 |156288|156288|
| 峰值WS/Private |132194304 / 116965376|132304896 / 116723712|

两轮均同机同275副本入口，整体时延存在显著波动；最终值没有全面变快，不能只挑更好的一次交付。较早407.7ms查看器首绘/10.86ms重绘属于更前版本背景，不据此计算本轮A/B净收益。原图导出保持原字节，UI 4K预览仍使用1080p显示源。

## 8. 原库保护事件与未满足验收

约束禁止本轮触碰D:/StoutWallGallery。续接中误做过一次只读文件枚举及索引哈希尝试，无写入/删除/迁移/解锁，索引因锁定哈希失败；已向用户说明并停止后续源库访问。默认非Force枚举558项/1408504070B与原560项/1408936386B差432316B，等于两隐藏项icon.ico432254B+desktop.ini62B，**不能据此判丢文件，也不能声称560项全部零变动已验收**。原始baseline/original-gallery-before.json保留；本次不为补证据再次访问源库。

因此按handoff-protocol“只有已满足验收标准才标done”，本轮维持in_progress，四段回执写明已交付内容及验收缺口。范围C问题待用户/审阅方决定下一轮修改范围；本轮不擅自修复。

## 9. 交付材料

- FULL_AUDIT_REPORT_ONLY.md：范围C八维度问题、P0/P1/P2和下一步验证；仅报告。
- TEST_CHECKLIST.md：可直接照做的真机步骤与回传格式。
- COMPLETE_REPORT.html / COMPLETE_REPORT.pdf：本报告、审计、清单与64张实际程序帧的完整图文版。
- StoutWall-1.1.9.2611B-H-20261207-Test-Final：最新Program+独立TestData+隔离入口；无自动危险scenario。
- 运行包ZIP、图文报告ZIP、MANIFEST.md：精确大小、SHA256与本机路径。

二进制仅在codex-legion本机。MCP仅接收Markdown、必要原始文本与MANIFEST；清单不代表PDF/ZIP已上传。
