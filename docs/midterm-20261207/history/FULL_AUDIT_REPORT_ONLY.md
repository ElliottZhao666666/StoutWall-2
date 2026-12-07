# StoutWall 全项目深度彻查报告（范围 C，仅报告）

交接单：H-20261207-001。日期：2026-12-07。执行节点：codex-legion。产品：1.1.9.2611B，PE：1.1.9.2611。审计对象为本轮最终候选源码和 release-candidate/bin；代码定位相对 StoutWall_ReBuild_2。

本报告中的建议均未作为范围 C 修复实施。“静态发现”表示从调用关系确认了缺口或风险路径，不等于已复现崩溃；“实测”仅指附日志中的测试环境。未使用 Win7、混合 DPI 多屏或物理输入通过来替代证据。

## 1. 结论与覆盖

本轮 A/B 已落地 UI 收口、后台全库扫描、扫完关库写缓存、1800 ms 空闲关库、1100 ms 预取防抖及显示源/原图两段任务。现有回归能证明主要业务链路在隔离库内工作，不能证明所有压力和真实桌面环境均无问题。尤其是不可抢占的 DLL 调用、端到端文件写入尾延迟、外部修改后的同进程缓存一致性仍需保留边界。

没有足够证据确认可稳定复现的 P0 数据损坏或启动硬崩溃；下列 P1 不应被“测试通过”覆盖。P0 保留为发布阻断验证项，不编造 P0 数量。

| 层/文件组 | 已检查的责任边界 | 证据 | 结论类型 |
|---|---|---|---|
| ProductUi、ui/UiApp、TaskRunner | UI COM、线程交接、优先队列、退出、调度 | ProductUi.cpp:16-22；TaskRunner.cpp:14-102；ui/UiApp.cpp:35-140 | 静态 + 集成/UI 日志 |
| ui/MainWindow、ModalDialogs、WorkbenchWindow、ViewerWindow | 三页、全部模态、虚拟网格、查看器、菜单与键盘 | MainWindow.cpp:7-98；ModalDialogs.cpp:9-94；WorkbenchWindow.cpp:5-60；ViewerWindow.cpp:5-15 | 静态 + HWND/D2D 帧 |
| ProductBackend、Library、两类缓存 | 单线程 DLL、读写事务、缓存、序列、关闭重开 | ProductBackend.cpp:330-390、850-940、1077-1146、1236-1255；Library.cpp:16-136 | 静态 + backend/压力日志 |
| Network、Platform、ThemeName | 三源、取消/超时、配置、主题包工具退出与校验 | Network.cpp:110-151；Platform.cpp:58-87、225 起；ThemeName.hpp | 静态 + 在线/主题回归 |
| UiWindowBase、UiIcons、UiTheme、manifest | D2D 1.0、DWrite 1.0、DPI、字体与降级 | UiWindowBase.cpp:8-40、71-138；UiIcons.cpp:6-49；UiTheme.cpp:13-57；app.manifest:12 | 静态 + PE + 模拟 DPI/设备重建 |

## 2. 状态机、并发与调度

| 编号/优先级 | 发现、触发条件与影响 | 代码实证 | 建议与验证 |
|---|---|---|---|
| C01 / P1 | closing 为普通 bool，UI 退出写入与预取/关库 worker 读取没有共同锁或 atomic，存在 C++ 数据竞争；是否在当前机器表现为异常未复现 | ui/UiApp.hpp:44；UiApp.cpp:79、139-140、退出路径 | 统一用 atomic 或只让 worker 读取消令牌；并发退出、预取开始/结束、网络取消组合压力 |
| C02 / P1 | 一个 TaskRunner worker 仍不能抢占已经开始的 Gallery_GetImage。1100 ms 窗口内再次请求可使未启动任务失效，无法保证用户在原图预取已开始后点击仍无等待 | TaskRunner.cpp:42-73；UiApp.cpp:64、79、139；ProductBackend.cpp:1252-1253 | 后续评估更长空闲期或原图预取预算/禁用策略，保留 DLL 单线程；对预取开始前后边界分别注入请求 |
| C03 / P1 | SourceTest 只判断 busy/ready，未判断 libraryLoading。后台扫描期间点击测试源可能进入同一队列，等待整个扫描；是响应性风险，未认定数据损坏 | ui/UiApp.cpp:137；后台 106 任务 UiApp.cpp:88-89 | 下一轮明确扫描期允许动作并让源测试使用独立网络执行器；测加载中源测试、弹窗与退出 |
| C04 / P2 | 过时代际任务执行时会空返回，但 lowPriority 队列没有按类型替换或主动删除；频繁交互可积累多余任务/完成消息 | TaskRunner.cpp:14-16、86-91；UiApp.cpp:139-140 | 按操作键 coalesce，输出队列最大深度和等待分布；不是每个空任务都在调用 DLL |
| C05 / P1 | Exit 的 Shutdown Submit 返回 0 未处理；低内存或停止竞争时可能保留 closing 而无法走正常退出。Stop 会 join 当前不可抢占调用，退出可延后 | UiApp.cpp:169；TaskRunner.cpp:78-102 | 后续补失败退路与退出超时 UI；故障注入 Submit 分配失败，活动 DLL 调用下退出 |

保护机制也应保留：ProductBackend::CheckThread 和 Library::Thread 限定同一线程；TaskRunner 高优先任务优先于未启动低优先任务；缩略图和预取都有 generation。删除当前图后桌面仍保留已应用帧，不应仅凭“当前图不在库”就判为错乱（ProductBackend.cpp:1112-1123，UiApp.cpp:40-44）。

## 3. x86 内存、句柄与 D2D/WIC 生命周期

| 项目 | 实现证据/占用估计 | 审计结论 |
|---|---|---|
| 缩略图 | UiIcons.cpp:19-36 在 WIC Fant 缩放后分配 BGRA；WorkbenchWindow.cpp:59 请求 ceil(264×DPI)×ceil(149×DPI) | 100% 264×148 实测 156,288 B，非 8.29 MB 全图上传 |
| 缓存与 CPU 释放 | WorkbenchWindow.cpp:18 上传 tile.pending 后 reset；58-60 为 64 张/48 MiB 双阈值 LRU | GPU/驱动复制不保证等于一份 VA；pending 在上传前暂不计入 cacheBytes，但单次队列上限两张 |
| 高 DPI 图卡 | 200% 每张约 528×298×4=629,376 B，64 张约38.41 MiB | 双阈值能控制已上传图卡，不能代表进程总内存≤48 MiB |
| 主窗/详情 CPU 帧 | UiApp.cpp:39-44；UiPrimitives.cpp:79 保留 shared_ptr CPU 和设备 bitmap 以便恢复 | 1920×1080 每份8,294,400 B；当前/详情可共存，bitmap 上传后此类 CPU 帧有意保留 |
| 4K 解码/导出 | 3840×2160 BGRA=33,177,600 B；原图 JPEG、当前帧、副本及工具进程另计 | 导出没有把原图改成预览，多个临时 vector 和 x86 碎片仍可能增加 VA 峰值 |
| 元数据固定结构 | SWL_Record 约15 KiB，按 sizeof 实际值见证据摘要；ProductSnapshot/序列会复制 records | 2000 条每份约29 MiB，多快照/序列可能叠加数份；275 条低 WS 不能外推2000条 |
| 地址空间 | 最终 PE large_address_aware=false | 按约2 GiB VA 预算，不建议升级 x64；LAA 如将来启用须另作32位兼容回归 |

| 编号/优先级 | 风险与定位 | 后续验证 |
|---|---|---|
| C06 / P1 | UI OOM 恢复路径清 pending/busy，但全局资源总量没有统一字节预算，snapshot/sequence/JPEG 与D2D驱动分配不能只看图卡48MiB（UiApp.cpp:105；ProductBackend.hpp:26-43） | 500/2000条副本，200% DPI滚动+4K主题导出，记录 Private/Commit/VA最大连续空闲区与失败恢复 |
| C07 / P2 | Painter::Bitmap 每次绘制创建 bitmap brush，虽 ComPtr 会释放，仍有可减少的分配开销（UiPrimitives.cpp:73-77） | 缓存画刷后对比，不把它误报为每帧重建 bitmap |
| C08 / P2 | InitializeDpiAwareness 的 shcore LoadLibrary 未对应释放，属于初始化时少量模块驻留，不是滚动持续泄漏（UiWindowBase.cpp:12-14） | 进程模块生命周期审计；不把静态系统模块缓存全部当泄漏 |

D2D 工厂/DWrite/WIC 应用级复用（UiIcons.cpp:6-16）；UI 入口 CoInitializeEx 已存在（ProductUi.cpp:16），worker 也初始化 COM（TaskRunner.cpp:40）。WM_DISPLAYCHANGE/D2DERR_RECREATE_TARGET 调 LoseResources，释放 Painter 的图像、图标、brush，工作台 OnResourcesLost 清图卡，再清 render target（UiWindowBase.cpp:71、91、107；UiPrimitives.cpp:14；WorkbenchWindow.cpp:55）。模拟恢复已过；RDP/驱动真实重置仍未测。

## 4. Win7 SP1 与兼容边界

| 检查项 | 实证 | 结论/待验 |
|---|---|---|
| PE/x86/CRT | release-candidate/pe-audit.json；build.cmd /MT /W4 /WX /OPT:REF /OPT:ICF | 产物和静态导入审查通过；黑名单检查不是完整 Win7 启动实测 |
| 渲染接口 | UiWindowBase.cpp:80-83 使用 ID2D1HwndRenderTarget；UiIcons.cpp:7-9 CreateFactory/DWriteCreateFactory/CLSID_WICImagingFactory | 无 D2D1.1 DeviceContext/Effect/DirectComposition；Win7无Platform Update仍须实际启动 |
| 新 API | UiWindowBase.cpp:10-18、36-40；UiTheme.cpp:13-33 | GetDpiForWindow、DPI context、DWM均动态探测；失败使用系统DPI/中性色/无DWM边框 |
| 字体 | UiIcons.cpp:12-15 依次检测 YaHei UI→YaHei→Segoe UI | 无系统图标字体依赖；Win7字形宽度造成省略差异须真机确认 |
| TLS / P1(C09) | Network.cpp:123 明确要求 TLS1.2且使用系统证书栈 | “Win7 SP1可启动”不等于完全未更新系统能访问今日HTTPS；补丁、根证书和服务端协议为独立验收边界 |
| DWM / P2 | UiWindowBase.cpp:38-40 调20/33属性并忽略失败 | 旧系统不支持属性时无深色系统壳/圆角；1px外边框仍绘制，经典主题需观察拖动阴影 |

## 5. 高 DPI、多屏、固定窗口与输入

| 编号/优先级 | 静态结论与实测边界 | 建议 |
|---|---|---|
| C10 / P1 | 固定主窗560×620 DIP在200%需要1120×1240。早先work1920×1032、actual1120×1100；最新core-final3为work1920×1080、actual1120×1240，仍超工作区且PNG为2240×2480。不同运行不得混写 | 保持既定DIP，不擅自改为流式；记录真实DPI与截图时状态，由用户决定过小工作区支持边界/可达性策略 |
| C11 / P1 | Popup::Dimensions 按 owner monitor/dpi 算尺寸，Position再按anchor显示器限位；跨屏边缘弹窗可能在不同DPI显示器创建/定位。负坐标数学使用signed正确，但没有真实混合DPI证据（UiPopup.cpp:59-83） | 双屏100%/150%、负坐标副屏任务栏、边界菜单/Tooltip/子菜单测试 |
| C12 / P2 | 标准描边宽1 DIP在125%/150%变成非整数物理像素；并未全面做半像素/像素网格对齐（UiPrimitives.cpp:8-13） | 按物理像素对齐分割线与边界；用125/150/175%截图对照 |
| C13 / P2 | Edit 在WM_DPICHANGED重设字体与8×Scale边距，旧字体先删再替换；短暂使用已删除字体句柄的窗口期应收紧（ModalDialogs.cpp:28-34） | 先建立/挂新字体后释放旧字体；物理中文IME组合串下拖屏、Tab与复制粘贴 |
| C25 / P1 | 最终artifact-audit.json有11项pixel_geometry失败：模拟DPI后若干基准截图为预期2倍，例如工作台2080×1320，主题1080×1080。UiTestDriver逻辑几何断言通过不能替代截图尺寸一致性 | 记录捕获时GetDpiForWindow/内部dpi/rcWindow/rcClient/target pixelSize并复现消息顺序；不得先改脚本期待值掩盖，真实混合DPI待测 |

manifest 已声明 PerMonitorV2/PerMonitor 和旧dpiAware（resources/app.manifest:12）。查看器根据触发窗口 MonitorFromWindow 的 rcMonitor 创建，无硬编码主屏0,0（UiWindowBase.cpp:28-33）；WM_DPICHANGED 更新target DPI并释放设备资源（108-111）。模拟消息验证不等于真实跨屏拖拽通过。

## 6. 持久化、缓存与异常输入

| 编号/优先级 | 发现与触发条件 | 实证与建议 |
|---|---|---|
| C14 / P1 | 空闲关库后，外部程序可能修改DDT；EnsureLibraryOpen重开未重新比较fingerprint或全库重载，内存allRecords/sequence可能滞后。现有重启失效测试不覆盖同进程外部修改 | ProductBackend.cpp:335-339、363-384、891、1077-1082。后续明确同进程外部写入支持协议；关库期间修改独立副本后验证刷新/切图/收藏 |
| C15 / P1 | metadata cache固定.tmp，ofstream flush不等于FlushFileBuffers；MoveFileEx WRITE_THROUGH不能替代完整断电耐久证明，多进程共用root还可能竞争.tmp | GalleryMetadataCache.hpp:35-41。用唯一临时名、显式flush/关闭、失败清理；磁盘满/只读/杀进程/并行root测试。缓存可重建，未证明源库会损坏 |
| C16 / P1 | 原图磁盘缓存固定.tmp，替换返回未检查；删除失败仍可能写入超128MiB，故128MiB是最佳努力磁盘预算 | OriginalImageCache.hpp:19-31。写入后复核结果、临时残留清理、字节上限；缓存失败应继续回源 |
| C17 / P1 | Interface.ini三项写入返回值未处理；首启/首关偏好写入同样未检查，UI可能即时成功但重启丢失 | UiTheme.cpp:42-44；UiApp.cpp:109、168。后续提供保存失败反馈或统一原子偏好存储 |
| C18 / P1 | 当前壁纸WriteFile包含同步写入/flush/MoveFileEx WRITE_THROUGH，最新连续UI样本出现秒级current_jpeg_write。重试Sleep最多375ms不代表总函数有375ms上限 | ProductBackend.cpp:130-164、580；ui-next-275/profile.csv。用ETW/ProcMon区分写、flush、rename、扫描器和存储栈后再改，不凭日志猜是杀软 |
| C19 / P2 | gallery wrapper在CP_ACP无法无损表示路径时明确失败；不是任意Unicode/超长路径透明支持 | Library.cpp:32-48、101-103。测试非ACP字符、emoji、路径长度与权限；保持DLL协议，必要时明确可接受路径或合法暂存策略 |

已有保护：StoutWall.cfg 使用带BOM UTF8临时文件、FlushFileBuffers、替换重试（Platform.cpp:58-87）；metadata cache验证结构大小/数量/总长度/校验和/终止符（GalleryMetadataCache.hpp:23-34）；原图缓存核验length/checksum并以EDT大小和mtime构键（OriginalImageCache.hpp:7-17）。这些减小损坏风险，不等于断电、多进程和外部同进程编辑全部验证。

## 7. 交互、键盘与无障碍

| 编号/优先级 | 发现 | 证据/建议 |
|---|---|---|
| C20 / P1 | 自绘控件缺少UI Automation/IAccessible provider；Tab能遍历并不等于读屏、可访问名称/角色/选中态可用 | 全src检索未见WM_GETOBJECT/IRawElementProvider/IAccessible；UiWindowBase.cpp:131-133。后续建立UIA树，Narrator/Inspect.exe验收 |
| C21 / P2 | Copy忽略CopySystemText结果，可能剪贴板被占用却Toast“已复制”；ui-test拦截不验证真实剪贴板 | UiApp.cpp:142；UiSupport.cpp:56-68。后续按实际结果反馈，测试OpenClipboard失败/剪贴板占用 |
| C22 / P2 | 键盘Tab依据当次paint.hits遍历，滚动内容外不在hit列表，焦点滚入视口与原生Edit之间的Enter/Tab需物理验证 | UiWindowBase.cpp:131-133；ModalDialogs.cpp:25。危险模态focus=1默认取消已测；仍应验证Shift+Tab/IME Enter/子菜单Left/Esc |

菜单先关闭再打开模态（ModalDialogs.cpp:10），点击外部、capture loss、Esc有关闭路径（UiPopup.cpp后半、UiWindowBase.cpp:134）。现有程序消息测试覆盖状态和命中，不代表350ms真实鼠标、显示器捕获和系统文件选择交互已完成。

## 8. 主题导出与网络边界

| 检查 | 已有证据 | 保留风险/验证 |
|---|---|---|
| 两类主题、五尺寸、中文名称 | theme集成检验；Platform.cpp:225起、ThemeName.hpp | 禁止把当前测试包称作正式发版；单图、空收藏、非法保留名、已有文件保护以日志为准 |
| 打包结果校验 | Platform.cpp主题导出读取工具退出码与成品检查；UiApp.cpp:72 再查成品非空 | 真实Windows双击安装需另测；CABARC输入名main.theme兼容，不等于全部编码组合可支持 |
| 临时资源清理 | Platform.cpp:122-134 TempCleanup；ProductBackend.cpp:174起TempDirectory RAII | 磁盘满、写保护、进程强杀的残留与重启清理尚不充分 |
| 网络取消/超时 | Network.cpp:110-151 stop checks、异步WinHTTP、64MiB上限；backend回归中的代理慢响应/取消 | 网络不直接关远程桌面去测；离线路径用本地受控失败响应或断开单进程网络 |
| 三源实网 | final/network-online-evidence-20261207.log：三源当日元数据及15个JPEG通过，日期20261207 | 沙箱普通运行12007/HTTP0已用联网重跑排除；不能保证后续源永久在线 |

## 9. 安全隔离与交付治理

隔离路径不能只看IsWithin：它确实是词法判断（ui/UiSupport.cpp:37-43），但实际调用另有IsolatedDestination逐段GetFileAttributes检查并拒绝reparse point（UiSupport.cpp:98-130），ProductOptions.cpp也校验隔离config路径。因此本报告不把“无任何链接防护”列为问题。交付采用真实字节复制，不创建链接。

P2(C24)：PerformanceTrace::Record 每次独立打开追加文件，没有线程内序列化或request ID（PerformanceTrace.hpp:12-18）。最新UI测试48次请求仅收集到46条完成时长，未发现ui-errors.log；不能把缺失2条当成成功时长0，也不能仅凭缺行断定业务失败。后续应给诊断增加请求ID/时间戳、串行日志写入并核对计数；本次报告按请求区段只统计实际可读完成样本。

范围纪律：本轮不提交/推送，不清除已有用户未提交内容；范围C仅写报告。关于页绘制函数与交接前snapshot逐字节对照，见验收报告。gallery.dll以SHA256固定核验。二进制不经MCP上传，MANIFEST只提供本机路径/大小/校验。

源库事件必须披露：续接过程中曾误执行一次D盘源库的只读文件枚举及索引哈希尝试；索引因锁定未读成功，无写入、删除、迁移、解锁。本次默认非Force枚举558文件与原560基线差432,316 B，恰等于隐藏icon.ico 432,254 B和desktop.ini 62 B；不能据此认定丢文件，也不能声称560文件完整零变动已核验。事件已告知用户，后续停止全部源库访问，仅用既有副本。

## 10. 后续排期建议（本报告不实施）

| 顺序 | 范围与改动边界 | 验收手段 |
|---|---|---|
| P0验证门槛 | Win7 SP1无Platform Update启动、源库保护复核、x86极限OOM恢复；不改DLL/格式 | 独立Win7镜像、用户正常关闭原软件后自主管理备份/哈希、2000条副本VA记录 |
| P1-1 | C01/C05线程关闭与退出失败退路，仅UI调度层 | 预取/下载中退出、分配失败、反复打开关闭200次 |
| P1-2 | C14同进程外部修改一致性、C15-17缓存/INI耐久 | 独立副本外部变更、磁盘满/只读/短暂文件锁、强杀恢复、双进程 |
| P1-3 | C02/C18性能尾延迟，分段精细计时后定策略 | 冷Next/1100ms内连点/预取运行中抢点/停顿Next分别n≥30，P50/P95/Max |
| P1-4 | C06/C10/C11/C20内存、DPI可达性、无障碍 | 2000张+4K导出、真实双屏负坐标、Narrator和Inspect |
| P2 | C04/C07/C08/C12/C13/C21/C22/C24 | 队列深度、画刷分配、进程资源、像素对照、物理输入与诊断完整性 |

按交接协议，验收未完全满足时不标done。当前报告和测试包是可审阅候选，外部修改一致性、不可抢占边界、源库完整核验及真实环境项目均需留在回执中。
