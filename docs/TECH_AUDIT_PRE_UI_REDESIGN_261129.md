# StoutWall C++ 重制版：UI 定版前工程审计

- 日期：2026-11-29（Asia/Shanghai）。
- 工程根目录：E:/BlahBlah/e/胖哥每日壁纸/1.1.0UNPACK/StoutWall_ReBuild_2。
- 源码基线：Git HEAD `a5754dc05652047501de944083e2dfa5e923ab40`；版本 `1.1.9.2611B`（src/Version.h:1–6）。
- 范围：编译依赖、控件/渲染、性能、x86 内存、DPI/Win7 与资源。保持 x86、Win7 SP1+、PE 子系统≤6.01、D2D 1.0/DWrite 1.0；下一阶段采用路线 B。保留 gallery.dll、DDT/EDT 与后台业务语义；不建议升级 x64，不重写或反编译 gallery.dll，不评价 UI 美观度。
- 本轮操作：仅读取源码/配置/脚本/既有日志，内存中解析现有 PE/图像和无损试编码；没有启动产品、构建、运行会写数据的测试、删除或 Git 提交。唯一新增文件为本报告。

## 0. 证据口径与摘要

| 标记 | 证据类型 | 限制 |
| --- | --- | --- |
| S | 静态代码分析结论，附路径:行号/符号 | 不等同动态行为已实测 |
| B | 本轮只读 PE/资源/Git 检查 | 不执行目标二进制；图像试编码只在内存进行 |
| H | 已有基准/验收日志 | 不冒充本轮重测或 Win7 通过 |
| E | 明确假设的估算/后续工程方案 | 不冒充进程峰值、收益承诺或已实施修改 |
| U | 未测/未知 | Win7 无 Platform Update、RDP 丢设备、跨 DPI、500–2000 图压力、DLL 内部分配 |

代码路径相对工程根目录；表内未写src/前缀的源码文件均位于src/，未写tools/前缀的脚本均位于tools/。MiB=1,048,576 字节。Git 跟踪文件共313：根目录6、src32、tools14、resources230（含224 payload）、dependencies5、docs26。没有跟踪的 .cs/.csproj/.xaml/.sln/.vcxproj 或 .github CI。开始前已有未跟踪 `docs/StoutWall-UIUX-Handoff-20261129.zip`、`docs/ux-handoff-20261128/`，本轮不处理它们。[B：git ls-files/status]

| 级别 | 核心发现 | 主要证据 |
| --- | --- | --- |
| P0 | x86/6.01/静态 CRT 目标成立；Win7 硬兼容仍不能仅靠 PE passed 判断 | build.cmd:12,20,60；第5节 PE 表 |
| P0 | 存在 OOM 捕获边界缺口：worker new 在 try 外、noexcept 内字符串分配、UI 同步解码分配 | src/TaskRunner.cpp:48–51；src/Assets.cpp:63,72–86；src/ReplicaUi.cpp:1039,1065,1126,1153 |
| P0→P1 | 无界任务队列；旧预览任务只丢结果而不取消工作；快照/记录有多份深复制 | src/TaskRunner.cpp:17,59–64；src/ProductUi.cpp:616–625,866,1274,1281 |
| P1 | ReplicaUi/OriginalLayout.hpp 仍是正式依赖，不能直接删；Core/Ui/Presentation/Integration 是历史孤岛 | build.cmd:41–60；src/ProductUi.cpp:1428–1429；src/ReplicaUi.cpp:41,290,336 |
| P1 | 正式 UI 为 HWND+GDI文字/控件+WIC/D2D DC图像，没有正式 DWrite/HwndRenderTarget | src/ReplicaUi.hpp:95–96；src/ReplicaUi.cpp:733,746,800,867,877 |
| P1 | 407.691ms 是离屏 DC 首次 OnDrawItem；881.156ms 是后台 ChangeMode，不能当作首次打开图库窗口 | tools/preview_benchmark.cpp:160–182,204–207 |
| P1 | 缩略图已 WIC 缩小、D2D bitmap 已复用；仍有双份像素驻留、非 LRU 淘汰、UI解码 | src/ReplicaUi.cpp:779–780,885–886,1137–1157 |
| P1 | 仅 System DPI Aware，没有 PMv2/WM_DPICHANGED；全局 DPI 混入缩窗 fit | app.manifest:12；src/ProductUi.cpp:1494；src/ReplicaUi.cpp:119–123 |
| P1 | 4.595MiB assets.dll 的主因是一张4,268,298B BMP；九项全有正式用途 | product-assets.rc:2–10；第6节实测表 |
| P1 | build/win32 是旧 DLL 架构产物，默认测试路径可能误测；生成工具还会覆盖旧版本资源 | 第1.3/5节；extract_assets.py:355–413 |

### 0.1 产物来源必须区分

| 对象 | 本轮确认 | 用途/限制 |
| --- | --- | --- |
| 当前 build.cmd | 自研模块/CRT静态链接，保留图库/资源 DLL及外部归档工具 | 源码编译入口；本轮未执行 |
| build/ui-final/bin | 五个后续交付 PE；EXE/assets 与正式交付目录哈希相同 | 本报告二进制主样本 |
| build/deliverables/StoutWall-1.1.9.2611B-UI-20261128 | EXE/assets 与 ui-final/bin 完全一致 | 不据此宣称本轮运行通过 |
| build/win32 | EXE479,744B，仍导入 network/platform/library.dll；assets33,668,608B | 旧残留，不代表当前链接/体积 |
| docs/PERFORMANCE_20261126.md:29–41 | 更早一轮数据 | 不与 ui-final 数值混表 |
| docs/ui-review-20261128/README.md:193–225 | 既有构建/验收/性能记录 | H级证据；不覆盖本轮技术约束 |

`build/ui-final/build.log:1–19` 记录已有静态构建成功。没有重新构建，所以不能证明当前工作树和现有 EXE 逐字节可复现；以下将源码结论与 PE 结论分开。

## 1. 专项一：文件级依赖矩阵与清理边界

### 1.1 正式编译闭包

build.cmd:25–29 编 Network/Platform/Library 静态库；41–57 编 UI/后台库；60 链接。正式共10个.cpp：ProductUi、ReplicaUi、ProductLayout、GalleryWorkbench、Assets、ProductBackend、TaskRunner、Network、Platform、Library。

```text
ProductUi.cpp [STOUTWALL_PRODUCT_UI_ENTRY]
  -> stoutwall-ui.lib [ReplicaUi + ProductLayout + GalleryWorkbench + Assets]
       ReplicaUi -> OriginalLayout.hpp + ProductLayout
       ProductLayout -> GalleryWorkbench::Layout
       Assets -> assets.dll
  -> stoutwall-backend.lib [ProductBackend + TaskRunner]
  -> Network.lib + Platform.lib + Library.lib
       Library -> 动态 gallery.dll（13个导出）
  -> app.res [app.rc + app.ico + Version.h] + Windows系统库
部署另带：gallery.dll、assets.dll、7za.exe、cabarc.exe、ForTheme.EDT、GalleryBase.EDT
```

### 1.2 src 文件矩阵（32/32）

P=正式产品；T=测试也使用/仅测试入口；H=历史孤岛；C=仍半耦合或生成来源。头文件列直接包含者，传递依赖仍计入闭包。

| 文件 | 类别 | 编译/直接引用证据 | 判定 |
| --- | --- | --- | --- |
| ProductUi.cpp（86,360B/1518行） | P | build.cmd:43,60 | 正式入口，后续拆事件/绑定/窗口职责 |
| ProductUi.hpp | P | src/ProductUi.cpp:4 | 正式入口/选项声明 |
| ReplicaUi.cpp（66,339B/1164行） | P+C+T | build.cmd:45,55；run_preview_benchmark.cmd:25 | 正式 HWND/渲染宿主，不能直接删 |
| ReplicaUi.hpp | P+C+T | src/ProductUi.cpp:6；src/ReplicaUi.cpp:3；tools/preview_benchmark.cpp:4 | host/事件/ImageMode/缓存接口 |
| ProductLayout.cpp | P | build.cmd:47,55 | 正式布局覆盖 |
| ProductLayout.hpp | P+C | src/ProductLayout.cpp:1；src/GalleryWorkbench.hpp:2；src/ReplicaUi.cpp:5 | 仍依赖旧 ControlDef |
| GalleryWorkbench.cpp | P | build.cmd:53,55 | 布局与图卡行模型，不是完整独立 renderer |
| GalleryWorkbench.hpp | P | src/GalleryWorkbench.cpp:1；src/ProductLayout.cpp:2；src/ProductUi.cpp:11 | 正式工作台状态 |
| Assets.cpp | P+T | build.cmd:51,55；preview构建:25 | Bytes/LoadIcon活跃；LoadBitmap单符号无调用 |
| Assets.hpp | P+T | src/Assets.cpp:1；src/ProductUi.cpp:9；src/ReplicaUi.cpp:6；tools/preview_benchmark.cpp:5 | v6命名不等于死文件 |
| ProductBackend.cpp | P+T | build.cmd:41,57；backend/preview测试脚本 | 正式业务保持 |
| ProductBackend.hpp | P+T | src/ProductBackend.cpp:3；src/ProductUi.cpp:5；backend:6、preview:3、theme:3 | Action/Request/Snapshot契约 |
| TaskRunner.cpp | P+T | build.cmd:49,57；run_backend_integration_test.cmd:22 | 正式专用工作线程 |
| TaskRunner.hpp | P+T | src/ProductUi.cpp:7；src/TaskRunner.cpp:2；tools/backend_integration_test.cpp:8 | 活任务接口 |
| Network.cpp | P | build.cmd:25–29,60 | 静态网络模块 |
| NetworkApi.h | P+T | src/Network.cpp:2；src/ProductBackend.hpp:4；tools/network_smoke_test.cpp:2 | 产品与测试接口 |
| Platform.cpp | P | build.cmd:25–29,60 | 配置/系统壁纸/归档/主题导出保持 |
| PlatformApi.h | P | src/Platform.cpp:3；src/ProductBackend.hpp:5 | 活API/常量 |
| Library.cpp | P | build.cmd:25–29,60 | gallery ABI适配，保持 |
| LibraryApi.h | P | src/GalleryImage.hpp:2；src/Library.cpp:2；src/ProductBackend.hpp:3 | SWL_Record/C ABI |
| GalleryImage.hpp | P+T | src/ProductBackend.cpp:4；src/ProductUi.cpp:8；tools/preview_benchmark.cpp:7 | >4MiB完整读取辅助 |
| SequenceRandom.hpp | P+T | src/ProductBackend.cpp:5；tools/backend_integration_test.cpp:7 | 正式随机序列逻辑 |
| ThemeName.hpp | P+T | src/Platform.cpp:4；src/ProductUi.cpp:10；tools/theme_integration_test.cpp:4 | 正式主题名检查 |
| Version.h | P（H也引用） | src/Network.cpp:3；src/ReplicaUi.cpp:7；app.rc:3；src/Core.hpp:2 | 集中版本，不能随Core删除 |
| OriginalLayout.hpp（36,407B） | P+C | src/ProductLayout.hpp:3；src/ReplicaUi.cpp:4 | WindowDef/ControlDef/Original*仍被遍历 |
| OriginalLayout.json（55,940B） | C | extract_ui.py:182–187生成；无正式运行时读取 | 来源/再生证据，可归档非立即删除 |
| Ui.cpp（30,793B/760行） | H | src/Presentation.hpp:1；无现行构建/测试编译 | 历史UI孤岛 |
| Presentation.cpp（7,121B/150行） | H | src/Presentation.hpp:1；无现行构建编译 | 历史呈现层 |
| Presentation.hpp | H | src/Presentation.cpp:1；src/Ui.cpp:1；自身include src/Core.hpp:2 | 仅孤岛内部依赖 |
| Core.cpp（54,170B/1360行） | H | src/Core.hpp:1；无正式反向调用 | 不属于ProductBackend闭包 |
| Core.hpp | H | src/Core.cpp:1；src/Integration.cpp:1；src/Presentation.hpp:2 | 随孤岛成组归档 |
| Integration.cpp（28,904B/586行） | H | src/Core.hpp:1；四个当前测试脚本均不编它 | 不是tools/backend_integration_test.cpp |

本表路径均加 src/ 前缀。全仓include/脚本反向检索未见正式文件include Core.hpp/Presentation.hpp。README.md:11–15 所说WPF原型位于同级 StoutWall_ReBuild_2_Test，并非本仓库跟踪文件，不能列为本仓库待删项目。[S/B]

### 1.3 tools/ 与构建脚本（14/14 + build.cmd）

| 文件 | 实际引用/作用 | 当前状态与清理判定 |
| --- | --- | --- |
| build.cmd | 20=/MT、C++17、Win7宏；25–60正式闭包；63–69部署 | 活入口；73–75会删旧DLL，本轮未运行 |
| tools/build_7za.cmd | build.cmd:69调用；4–5固定25.01与revision 5e96a8279489832924056b1fa82f29d5837c9469 | 8–24 clone/build/copy；保留pin/许可证 |
| tools/run_backend_integration_test.cmd | 18–24编Backend/TaskRunner/测试，27执行 | 活测试；5–10默认win32/obj，夹具硬编码；需绑定当前产物 |
| tools/backend_integration_test.cpp | 上项:20 | 活测试保留，不是历史Integration.cpp |
| tools/run_theme_integration_test.cmd | 10复用ProductBackend.obj/三静态lib；12执行 | 活测试；复用obj可能陈旧，需构建哈希约束 |
| tools/theme_integration_test.cpp | 上项:10 | 活主题契约测试 |
| tools/run_preview_benchmark.cmd | 25编真实renderer/backend，27执行 | 8–13仍支持旧baseline；须区分宏/数据，不盲删 |
| tools/preview_benchmark.cpp | 真实UI几何/预览/原图保真探针 | 活基准；计时非端到端，见第3节 |
| tools/run_network_smoke_test.cmd | 7要求旧network.dll；11未定义STATIC_LINK；13复制旧DLL | 与正式静态线脱节，旧import lib/新静态lib可能混用；迁移测试，不直接删 |
| tools/network_smoke_test.cpp | 上项:11；NetworkApi | 活网络探针 |
| tools/verify_network_certificate.py | 36–55写证书、102启动probe、111–112写日志 | 活TLS测试助手；本轮不运行 |
| tools/verify_product.ps1 | 434–438按ListBox找图库；469–475旧页面标记；1012默认win32 | 旧五页定位器不适用三页/SysListView32；迁移测试目标，不能一概叫死文件 |
| tools/audit_product_pe.py | 10–50读PE；69–70写JSON | 只检DLL名/机器/子系统，不检函数版本/LAA/动态路径；本轮未运行main |
| tools/extract_ui.py | 133–180读父工程XML；182–187写OriginalLayout.hpp/json | 仍是当前生成来源，先消除Original*产品依赖再归档 |
| tools/extract_assets.py | 294–297 --build编历史assets.rc；355–413生成资源 | **可覆盖app.rc为旧1.1.0.2509并回灌全量资源**，优先封存/区分正式输出；不是生产入口 |

所有这些脚本本轮只读取，没有执行。verify_product.ps1:117,254 的SetThreadDpiAwarenessContext是测试环境依赖，不能当成产品Win7硬导入。

### 1.4 资源、依赖、文档与生成物

| 文件/集合 | 引用证据 | 处理分类 |
| --- | --- | --- |
| resources/app.rc、app.ico | build.cmd:21,37；app.rc:3引用Version.h | 正式资源保留；ICO与assets内图标重复 |
| resources/app.manifest | build.cmd:60 | 正式兼容/DPI声明 |
| resources/product-assets.rc | build.cmd:33 | 正式九项，见第6节 |
| resources/assets.rc | extract_assets.py:294–297,355–358 | 历史线，不入正式产品，但仍有生成/可选构建消费者 |
| resources/manifest.json | extract_assets.py:398–413；RESOURCE_PARITY来源说明 | 历史资源来源清单，不是正式运行依赖 |
| resources/payload/*.bin（224） | product-assets.rc用9项，旧assets.rc另用全量 | 9项4,815,828B；另215项25,534,809B不入现产品，先封存生成链再归档 |
| dependencies/gallery.dll | build.cmd:63；src/Library.cpp:66–75 | 13个动态导出，保留不反编译 |
| dependencies/runtime/cabarc.exe | build.cmd:65–66；Backend:1060；Platform:224 | 活主题导出依赖 |
| dependencies/runtime/ForTheme.EDT | build.cmd:65–66；Backend:1058,1067 | 活模板 |
| dependencies/runtime/GalleryBase.EDT | build.cmd:65–66；src/Library.cpp:105起 | 活初始图库 |
| dependencies/README.md | 依赖说明 | 保留维护 |
| README.md / DEVELOPMENT_BASELINE.md | README:11–15、BASELINE:6仍描述迁入Core/Integration | 标历史起点并更新当前入口，非整篇删 |
| docs/ACCEPTANCE.md / LOCAL_ACCEPTANCE.md / NETWORK_ACCEPTANCE.md | ACCEPTANCE:16,40旧五页；其它前轮记录 | 标日期/提交/适用范围，保留追溯 |
| docs/PERFORMANCE_20261126.md | 29–41旧基准 | 保留独立口径 |
| docs/RESOURCE_PARITY.md | 23等为历史683 entries/33,592,319B口径 | 与当前九项非同一集合，保留来源 |
| docs/PORTING_NOTES.md / UI_DESIGN_OPTIONS.md | 移植经历/未定版候选 | 归档说明与当前状态分开 |
| docs/ui-review-20261128/README.md / index.html / 17张images | README:193–225验收；01-home-light.png至17-viewer-mode-menu.png | 保留既有证据；README:235移除gallery的建议不适用本轮约束 |
| 根目录Library/Network/Platform的.obj/.lib/.exp（9个） | 非Git跟踪；当前脚本使用%OBJ%路径 | 共1,433,204B生成残留；确认无外部消费者后可清理 |
| build/*、runtime/*非跟踪目录 | 构建/测试/启动选项可能引用 | 包含夹具/交付/日志，不能整目录判安全删除 |
| .gitignore / AGENTS.md / LICENSE | 仓库约定/许可 | 保留 |

### 1.5 半耦合符号剥离矩阵

| 活符号/数据 | 调用/定义位置 | 后续剥离方案（本轮不改） |
| --- | --- | --- |
| ReplicaUi对象/CreateMain | src/ProductUi.cpp:359持有，1428–1429构造/创建 | 先建UiHost/WindowHost适配，再逐窗切纯D2D；不能先删renderer |
| SetText/SetChecked/SetSelection/SetItems/SetImage | src/ReplicaUi.hpp:41–60；src/ProductUi.cpp:628–650,864–903 | 从旧控件字符串名转为按页ViewState；保持原ProductAction |
| ReplicaUi::ImageMode | src/ReplicaUi.hpp:56–57；src/ProductUi.cpp:382,980–996 | 提取独立Fit/Center/Tile/Stretch枚举，共用查看器模型 |
| WindowHandle/Show/Close/PreTranslateMessage/UiEvent | src/ReplicaUi.hpp:33–40；src/ProductUi.cpp:1428–1435 | HWND生命周期/模态/关闭守卫/焦点先独立，不只搬绘图 |
| OriginalWindows/Controls/Tabs | src/ReplicaUi.cpp:41–43,290,336–339 | 逐窗独立ViewSpec，消除fallback后才能移除OriginalLayout.hpp |
| ControlDef/ProductControlLayout | src/ProductLayout.hpp:3；src/ProductLayout.cpp:70–75；src/GalleryWorkbench.cpp:69–83 | 去Lib3.*依赖，定义独立LayoutNode/ControlId |
| v6::AssetModule::Bytes/LoadIcon | src/ProductUi.cpp:383,1420–1428；src/ReplicaUi.cpp:452–458 | 支持borrowed EXE HMODULE，资源键兼容迁移后再撤assets.dll |
| Core/Presentation历史helper | 未见正式反向调用；见1.2 | 无需把Core辅助函数搬入产品，可成组清理孤岛 |
| AssetModule::LoadBitmap | src/Assets.hpp:22；src/Assets.cpp:154–215；src/tools无调用 | 可单独裁掉无调用方法，不能删整Assets.cpp |

### 1.6 分批安全清理清单（全部为未来计划）

| 批次 | 安全等级 | 范围 | 前置/回归 |
| --- | --- | --- | --- |
| C1 | **可直接删除（以当前仓库闭包为限）** | src/Ui.cpp、Presentation.cpp/.hpp、Core.cpp/.hpp、Integration.cpp六文件成组 | 再做反向符号检索；正式构建+backend/theme/preview；Git历史保留即可 |
| C2 | 生成残留可清理 | 根目录九个.obj/.lib/.exp | 核对仓库外脚本，隔离干净输出构建；不动夹具/验收证据 |
| C3 | **先解耦再删除** | ReplicaUi.*、OriginalLayout.hpp及旧ControlDef接口 | 路线B逐窗迁移、输入/焦点/模态/可访问性回归完成 |
| C4 | **先封存生成链再删除/归档** | assets.rc、manifest.json、215个非产品payload、extract_assets旧输出 | 防止重新覆盖app.rc/旧版本；核对九资源SHA与全局图标 |
| C5 | **先解除依赖再归档** | extract_ui.py、OriginalLayout.json | 正式无Original*消费者，保留来源说明 |
| C6 | 迁移而非删除测试 | 网络smoke旧DLL线、verify_product旧定位器 | 静态探针与三页/工作台定位器接替原覆盖 |
| C7 | 加历史标签/归档 | 旧五页验收、旧体积/性能/设计文档 | README指向现行基线，不抹去历史证据 |

“可直接删除”是清理建议，不是本轮操作，也不是对仓库外消费者的保证。

## 2. 专项二：渲染现状与路线 B 模块蓝图

### 2.1 当前技术事实（S）

正式路径没有DirectWrite、没有ID2D1HwndRenderTarget、没有GDI+。`src/ReplicaUi.hpp:95–96` 是一个D2D factory与一个共享DCRenderTarget；`src/ReplicaUi.cpp:774,877` 创建DC target，`733,746,800,804,867` 使用GDI DrawTextW。链接dwrite.lib不代表有DWrite调用；现行PE也无dwrite.dll导入。历史`src/Ui.cpp:715–717`才创建D2D/DWrite工厂，不能用其解释正式性能。

WIC采用CLSID_WICImagingFactory→frame→scaler→32bppPBGRA converter→CPU vector；图像再上传D2D bitmap，见`src/ReplicaUi.cpp:1039–1066,1126–1154`。原生控件/GDI文字与D2D图像处于不同HWND/DC。

| 元素 | 当前实现 | 证据与自绘边界 |
| --- | --- | --- |
| Tab导航 | SysTabControl32 HWND + GDI owner draw | src/ReplicaUi.cpp:55,74,603–617,737–752；仍保留HWND通知/焦点 |
| 普通/图片按钮 | BUTTON HWND，部分BS_OWNERDRAW | 58,73,809–918；GDI边框/文字，带图走D2D DC |
| SplitButton | BUTTON/BS_SPLITBUTTON | 57,324–326；tools/preview_benchmark.cpp:113–115；有自绘分支但原生split语义仍在 |
| Radio/Checkbox | BUTTON状态/通知，取消theme，有GDI绘制分支 | 59–60,321,843–867；不是纯D2D控件 |
| Label | STATIC HWND | 56,75及WM_CTLCOLOR；系统/GDI文字 |
| 图片 | STATIC/SS_OWNERDRAW HWND | 68,75,871–918；GDI清底+WIC/D2D DC |
| 文本 | EDIT HWND/WS_BORDER；只读项多行/WS_VSCROLL | 62–63,76；边框/选择/滚动属于系统 |
| Combo | COMBOBOX/CBS_OWNERDRAWFIXED | 64,77,723–735；GDI列表项，箭头/框/滚动条原生 |
| 图库图卡 | SysListView32/LVS_ICON，非LVS_OWNERDATA | 65–66,78,348–359,987–1008；GDI框/文字+D2D图像，系统滚动 |
| 其它列表 | LISTBOX HWND | 67,78；主题手选遗留，目前入口禁用 |
| Progress | PROGRESS_CLASS HWND | 61,79,187–189,1017–1025；色条可设置，行为/部分外观原生 |
| 菜单/对话框 | HMENU/TrackPopupMenu、IFileDialog、MessageBox | src/ProductUi.cpp:186–214,919–928,936–968；系统区域 |

### 2.2 逐窗口/页面控件清单

本表是静态盘点，未在本轮截图确认“白边实际可见”。残留风险指系统仍控制相应非客户区/子窗口绘制；当前已有CTLCOLOR、owner/custom draw、ListView三色等适配，不能说毫无深色支持。

| 窗口/页面 | 具体区域/控件 | 绘制路径 | 系统边缘/层级风险 | 证据 |
| --- | --- | --- | --- | --- |
| 主窗公共导航 | 选择夹EX1三页；超级按钮EX1工作台 | HWND + GDI Tab/按钮 | 原生子窗与未来D2D浮层Airspace | src/ProductLayout.cpp:7–9,66–67；src/ReplicaUi.cpp:603–617 |
| 主窗·今日 | 图片框EX1；标签EX1/2/3/4/5；图片按钮EX1–5；单选框EX1–3；按钮EX7/9 | 图片WIC/D2D DC；标签/按钮GDI/系统 | 多HWND焦点/状态矩形；不是单画布 | src/ProductLayout.cpp:10–25；src/ProductUi.cpp:868–881 |
| 主窗·设置 | 选择框EX1/2/3；组合框EX1/2；编辑框EX2；按钮EX1/12/5 | GDI/原生，Edit多行只读 | Combo箭头/滚动、Edit边框/竖滚动、Checkbox系统部分 | src/ProductLayout.cpp:26–37；src/ReplicaUi.cpp:59–64 |
| 主窗·关于 | 图片框EX2/3/4/5；标签EX9/10；编辑框EX3；退出/网站/iOS/反馈按钮 | 图WIC/D2D；文字GDI/多行Edit | Edit边框/滚动，外链行为保持 | src/ProductLayout.cpp:38–51；src/ReplicaUi.cpp:452–458 |
| 工作台·浏览 | 浏览页/按钮EX4导航；列表框EX1；图片框EX1；编辑框EX1详情；组合框EX2尺寸；收藏/应用/删除/刷新/多功能按钮EX1 | ListView custom draw；预览D2D；详情Edit | ListView竖滚动、详情Edit、Combo、SplitButton | src/GalleryWorkbench.cpp:6–16；src/ReplicaUi.cpp:348–359,755–807 |
| 工作台·主题导出 | WS_CHILD主题包窗口；编辑框EX1名称/EX2路径；4Combo、Radio/Check、进度条EX1、浏览/导出/说明 | GDI/原生 | 两Edit、四Combo、Progress与嵌套HWND | src/GalleryWorkbench.cpp:17–42；src/ReplicaUi.cpp:238–250,403–404,1102–1114 |
| 大图查看器 | 图片框EX1；超级按钮EX1关闭；四模式菜单 | WIC/D2D DC；关闭按钮独立HWND重画背后底图模拟透明 | 关闭按钮重复底图绘制；popup仍有child层级 | src/ReplicaUi.cpp:237–248,302–305,702–716,871–918；src/ProductUi.cpp:980–996 |
| 来源窗 | 3Radio、3说明、按钮EX1/EX13 | GDI/系统 | Radio/焦点/系统标题栏 | src/ProductLayout.cpp:103–113 |
| 图库位置窗（库迁移窗口） | 编辑框EX2路径、按钮EX2浏览、标签EX6、进度条EX1、按钮EX1 | 原生Edit/Progress、GDI | Edit边框、Progress；本轮不迁移 | src/ProductLayout.cpp:95–102 |
| iOS窗 | 两图片框EX1/2、说明标签、按钮EX4 | 两图WIC/D2D，其余GDI | 子窗/系统标题栏 | src/ProductLayout.cpp:84–94 |
| 原图导出/查看器右键 | 单尺寸/全部尺寸、Fit/Center/Tile/Stretch | HMENU | 菜单独立系统风格/定位 | src/ProductUi.cpp:747–762,980–996,919–928 |
| 托盘菜单 | Shell托盘、模式/暂停/操作/退出等 | Shell_NotifyIcon+HMENU | 系统主题；副屏/键盘触发待测 | src/ProductUi.cpp:936–968 |
| 通用消息/选择框 | 删除等确认/错误；文件/目录选择 | MessageBox/IFileDialog | 按路线B保留系统对话框，不要求核心画布替代 | src/ProductUi.cpp:186–214及各MessageBox调用 |
| 未开放定义 | 七日/主题手选及其LISTBOX/预览 | 有定义不代表功能可用 | 保持禁用，不在重构基座时顺手开放 | src/ProductUi.cpp:1025–1026,1099–1100,1455–1456；src/GalleryWorkbench.cpp:79–83 |

深色残留核对清单：主窗两只读Edit、工作台详情Edit、主题名/导出路径/图库路径单行Edit；主窗2、工作台1、主题4个Combo；ListView竖滚动；Radio/Check/Progress系统部分；SplitButton/系统菜单与标题栏。对应`src/ReplicaUi.cpp:49–79,169–196,321–326`。这些是具体应替换/保留的工程部位，不是审美评价。

### 2.3 源码职责蓝图（E，尚未实施）

ProductUi.cpp 1518行与ReplicaUi.cpp 1164行应拆为设备/控件输入/视图/绑定层。每.cpp约300–600行作为维护目标；复杂状态机另文件。GalleryWorkbench.cpp目前86行主要是布局/行模型，不应变成下一块巨石。

```text
src/ui/
  host/WindowHost.*             HWND、owner/modal、消息、close guard
  host/DpiContext.*             动态API、DIP/px、monitor/workarea
  host/SystemDialogs.*          既有IFileDialog/MessageBox/Shell适配
  render/RenderFactories.*      D2D1 factory、DWrite1 shared factory
  render/WindowRenderTarget.*   每顶层窗口HwndRenderTarget、resize/loss
  render/TextLayouts.*          DWrite格式/布局/省略/测量缓存
  render/ImageUploadCache.*     target-id+generation的D2D bitmap
  imaging/WicDecodeService.*    worker COM/WIC复用、尺寸化解码
  imaging/ImageBudget.*         compressed/CPU/upload/queue预算
  theme/ThemePalette.*          明暗/系统色/纯RGB accent
  theme/Contrast.*              对比色、disabled/focus/高对比度
  input/FocusRouter.*           hit-test/tab/capture/keyboard/Esc
  input/ControlState.*          hover/pressed/focus/disabled/check/open
  controls/Button.*             button/toggle/radio/check/split
  controls/TextBlock.*          DWrite文字/可选择只读详情
  controls/ScrollViewport.*     wheel/键盘/拖条/可见范围
  controls/ComboPopup.*          下拉/滚动/选择/关闭状态机
  controls/MenuPopup.*           内容菜单与系统托盘适配
  controls/EditBridge.*          少数单行Edit、IME/剪贴板/焦点
  gallery/CardLayout.*           O(可见项)定位/虚拟索引
  gallery/ThumbnailScheduler.*   generation/去重/取消/优先级
  views/HomeView.* / SettingsView.* / AboutView.*
  views/WorkbenchView.* / ThemeExportView.* / ViewerView.*
  views/SourceView.* / LibraryLocationView.* / IosView.*
  binding/ProductUiController.*  只派发既有ProductAction、接收结果
  binding/ViewState.*            轻量展示状态，不复写业务规则
```

线程规则不变：gallery.dll只由原专用工作线程调用（src/LibraryApi.h:11、src/Library.cpp:49–56）。后台WIC只接收已读压缩数据，不跨线程共享未经封送的COM对象；每解码线程初始化COM、复用其WIC factory。UI线程持有D2D single-thread factory/targets并限额上传。DWrite只用1.0接口，不以新FontFallback/DeviceContext接口为硬依赖。

| 元素 | 路线B落地策略 | 对等交互/迁移要求 |
| --- | --- | --- |
| 单行输入 | 少量原生EditBridge；D2D画外围，必要时显示/聚焦Edit | 保留中文IME、选择/粘贴/撤销；DPI字体同步；浮层不能覆盖活跃Edit HWND，需隐藏或避让 |
| 只读详情/关于/统计 | DWrite TextBlock，可选择文字视图 | 保留换行、滚动、复制/链接、可访问名称，替代滥用只读Edit |
| 滚动条 | D2D条+独立逻辑滚动模型 | wheel/Page/Home/End/拖动/焦点，按可见范围定位，淘汰全表扫描 |
| 下拉浮层 | 同画布D2D层；跨边界采用owned WS_POPUP+D2D1.0 target | 外点/失焦/Esc关闭、方向键/Enter、禁用项、工作区限制；不要用HWND层级补丁假装消除Airspace |
| SplitButton | 同一节点主区/箭头两命中区域 | 保留主动作、尺寸/全部尺寸菜单、Space/Enter/Alt+Down与可访问双语义 |
| 右键内容菜单 | 共用MenuPopup，跨界时owned popup host | 取消、焦点还原、负坐标/菜单键；原四种ImageMode不变 |
| 托盘菜单 | 保留Shell_NotifyIcon；优先系统HMENU | owner前台→TrackPopupMenu→WM_NULL；保留原项和键盘/失焦行为；纯内容区不要求另造非系统托盘 |
| 文件/目录选择/确认 | 保留IFileDialog/MessageBox | 两步确认、返回值、modal owner及业务含义保持 |
| Progress/占位 | D2D组件，绑定真实忙状态 | 没有真实进度时不捏造百分比；界面先返回消息循环 |

当前Esc/Tab依赖`src/ReplicaUi.cpp:432–442`的IsDialogMessageW；纯自绘不再自动继承原生键盘和可访问性。必须回归Tab/Shift+Tab、回车/空格、Esc/菜单键、焦点可见性、UI Automation角色/名称/状态和高对比度。不能以“已纯D2D”代替功能覆盖。

## 3. 专项三：性能归因与设备资源生命周期

### 3.1 既有基准（H）

来源`build/ui-final/preview-test.log:9–21`；不是本轮重跑。P95按排序下标(n-1)*95/100取值（tools/preview_benchmark.cpp:21–30），小样本尾部精度有限。

| 项目 | n | P50/单次ms | P95ms | 日志行 | 真正对象 |
| --- | ---: | ---: | ---: | --- | --- |
| 初始化 | 1 | 190.326 | — | 9 | Backend Initialize |
| 首次图库模式 | 1 | 881.156 | — | 10 | Backend ChangeMode |
| 冷选图UHD | 8 | 51.373 | 54.623 | 11 | Backend BrowseSelect |
| 热选图UHD | 25 | 1.713 | 1.822 | 12 | Backend BrowseSelect |
| 热图库模式UHD | 15 | 18.762 | 45.719 | 13 | Backend ChangeMode |
| 原UHD显示解码 | 15 | 63.935 | 67.775 | 15 | SetImage原压缩输入，输出仍限1080p |
| 1080p源解码 | 15 | 13.952 | 15.338 | 16 | SetImage显示源 |
| 查看器首绘 | 1 | 407.691 | — | 18 | 内存DC直接OnDrawItem |
| 模式重绘 | 40 | 10.863 | 12.050 | 19 | SetImageMode后直接OnDrawItem |

日志17：1920×1080、8,294,400B CPU像素；日志20：>4MiB样本4,211,824B完整。docs/PERFORMANCE_20261126.md:29–41是更早一轮，不能混用。

### 3.2 三项异常：已证事实、排除项和未知比例

| 现象 | 路径:行号/调用链 | 已证结构原因 | 排除/未知 | 后续改造点 |
| --- | --- | --- | --- | --- |
| 首绘407.691ms而解码13.952ms | tools/preview_benchmark.cpp:149–151先解码；160–169先建memoryDC/DIB；171只Measure(OnDrawItem)→src/ReplicaUi.cpp:872–878 Fill/lazy CreateDCRenderTarget/BindDC→885–886 lazy CreateBitmap→903–919 Draw/EndDraw | 首target创建、首次上传、全画面绘制与DC互操作处于计时内 | 无HwndRenderTarget；COM在测试:200、Replica factory在:235（Check前）已初始化；不含JPEG解码/窗口创建。未分段，不能把407ms全部归为某API | 分段QPC；路线B绕过DC桥接；控制首target/上传，worker解码 |
| 重绘P50 10.863/P95 12.050ms | 测试:176–182→SetImageMode（ReplicaUi:1027–1030）→OnDrawItem:875–919 | 每次BindDC、完整清屏/Draw/EndDraw；Tile:889–892每次局部BitmapBrush；DC桥接成本 | 不是每帧上传：885仅空时创建、测试:182断言bitmap指针不变；没有Hwnd present options，不能归VSync；RDP软件退化未测 | 保留bitmap复用，直接HWND target，缓存tile brush并纳入loss；避免无谓invalidate/关闭按钮重复底图 |
| 首图库模式881.156ms | 测试:207→Backend Execute:872–886→SelectGalleryMode:549–574→BuildSequence:409–433→ApplySequenceRecord:541–545→GetImage:367–389→src/GalleryImage.hpp:9–21→src/Library.cpp:136→gallery.dll；再ApplyCurrent:514–538/SaveConfig:886/RefreshSelectedImage:1106/MakeSnapshot:621–635 | 冷原图读取/解压、Current_Wall.jpg写盘、序列/快照复制、1080p预览准备均在调用内；WriteFile:141–149还有最多375ms冲突重试 | 不是图库窗口首开，无ProductUi/首屏图卡；索引已Initialize:785–788 LoadRecords。是否发生写盘重试、各段占比未知 | 分段读图/写盘/sequence/preview/snapshot；前台先结构占位，后台依序执行原业务，分批可见项读取/解码/上传 |

D2D/GDI互操作官方说明DC target先绘内部bitmap再经GDI输出DC，支持“有桥接成本”的结构结论，不提供本机407ms组成比例：[Microsoft Direct2D/GDI interoperation](https://learn.microsoft.com/en-us/windows/win32/direct2d/direct2d-and-gdi-interoperation-overview)。

真实产品已将Initialize/Execute放TaskRunner（src/ProductUi.cpp:1457–1463,465–477），所以“UI线程同步读取完整索引”不成立。现行UI阻塞点是结果处理中的SetImage（864–881）和最多六图的SetListItemImage循环（1269–1275）；每张在UI线程CoCreateInstance/WIC CopyPixels（src/ReplicaUi.cpp:1040–1066,1127–1154）。

所谓“骨架屏秒出”应是稳定结构/占位先呈现、返回消息循环，不是跳过初始化或更改壁纸应用结果。保留后台语义，只拆读取、WIC解码和UI上传、首屏优先、过时丢弃/取消及错误恢复。

### 3.3 D2D资源生命周期（S）

| 资源/阶段 | 现有实现 | 结论与缺口 |
| --- | --- | --- |
| ID2D1Factory | src/ReplicaUi.hpp:95；cpp:131单次创建，ComPtr | 每个ReplicaUi复用一个single-thread factory，不是每帧重建；创建HRESULT未检查，失败图像:874直接不画 |
| WIC对象 | SetImage/SetListItemImage局部ComPtr | 每新源重复激活，非每paint解码；宜worker按线程复用factory，COM失败须停止该job |
| DCRenderTarget | src/ReplicaUi.hpp:96；cpp:774/877懒建，多窗口共享/多DC Bind | 多尺寸Bind存在桥接；路线B每顶层target，bitmap按target identity缓存，不跨target误用 |
| 主图bitmap | Child.imageBitmap；885–886懒上传；1067新源reset | 已复用；CPU仍保留用于重传 |
| 图卡bitmap | TileImage.bitmap；779–780懒上传 | 已复用，与target同资源域 |
| BitmapBrush | 889–892局部ComPtr | 每次创建/退出释放，未发现持久brush泄漏；缓存后要纳入loss |
| SolidColorBrush | 正式图像路径无持久D2D SolidColorBrush，颜色多为GDI HBRUSH | 不能虚构其泄漏；新D2D控件brush必须统一管理 |
| D2DERR_RECREATE_TARGET | EndDraw:786/919→ResetImageTarget:1094–1100 | **已清所有窗口imageBitmap、所有tile.bitmap和target**，并非漏位图；但BindDC/CreateBitmap失败未统一分类，其他EndDraw错误忽略 |
| reset后的恢复 | CPU像素保留，可再次lazy upload | 未主动invalidate所有受影响子窗/重试失败帧，可能等下个消息；不能声明丢设备已验证 |
| RDP/锁屏/显示变化 | 依赖EndDraw被动loss路径 | 无WM_DISPLAYCHANGE/WM_DPICHANGED专门重布局；需未来反复重连/丢target观测资源计数 |

D2D资源域依据：[Microsoft ID2D1RenderTarget](https://learn.microsoft.com/en-us/windows/win32/api/d2d1/nn-d2d1-id2d1rendertarget)。路线B建立TargetGeneration，统一管理target/bitmap/brush/layer；factory、文本布局与可恢复源分开。若释放CPU像素，应保留压缩源/来源键并可重解码，不能破坏loss恢复。

### 3.4 下一阶段性能验证（未执行）

1. 固定EXE/图库SHA、系统/GPU/驱动/DPI/RDP状态，冷/热分别测Backend动作、UI可交互、首图可见、完整首屏与滚动；不混用离屏/端到端。
2. 首绘按target create、Bind/Resize、decode、upload、Draw、EndDraw分段QPC并记HRESULT/实际target类型；驱动/同步需要时再用ETW。
3. 四ImageMode分别数百次统计，热模式切换无loss/换源时上传计数应为零；比较真实HWND路径和离屏基准而不直接相减宣称收益。
4. Backend分离LoadRecords、原图/1080p读取、Current_Wall写盘/重试、MakeSnapshot；保存/导出保持原尺寸和字节。
5. 60Hz约16.7ms只是UI帧预算参考；最终每帧上传预算/低配目标由实测制定，本报告不给虚构优化后耗时。

## 4. 专项四：x86 内存、缓存和取消机制

### 4.1 真实存储结构/生命周期（S）

| 持有者 | 结构/数量限制 | 生命周期/复制 | 证据 |
| --- | --- | --- | --- |
| 图卡CPU像素 | Child::TileImage的width/height/vector pixels | 放入unordered_map<size_t,TileImage>；最多64项；清列表/窗口销毁释放 | src/ReplicaUi.hpp:67–81；cpp:1073–1074,1122–1124,1155–1157 |
| 图卡D2D位图 | 同一TileImage.bitmap/ComPtr | 首次绘制上传后保留；CPU pixels不清，双份驻留 | src/ReplicaUi.cpp:779–780；无上传后释放CPU逻辑 |
| 大图/主/工作台预览 | 每Child有vector image + imageBitmap | 三窗口各自一份，不能因同源就当共享；SetImage新源替换、窗口销毁释放 | src/ReplicaUi.hpp:77–80；cpp:1032–1070 |
| 后台压缩图LRU | imageCache/list，6项且16MiB逻辑字节 | 命中splice到首，按值返回；入缓存又复制bytes | src/ProductBackend.cpp:367–389 |
| current/selected原压缩数据 | currentImage/selectedImage | 后台常驻；MakeSnapshot再复制 | src/ProductBackend.cpp:303–310,621–626 |
| UI压缩源副本 | snapshot、drawnMainPreview/drawnPreview、previewBytes等 | UpdateUi snapshot=value深复制；显示源比较也保存副本 | src/ProductUi.cpp:374–377,864–881,1285 |
| 图库读取返回vector | 初始resize4MiB，最大64MiB | 最后resize实际长度不保证缩capacity；batch move保留原容量 | src/GalleryImage.hpp:11–21；src/ProductUi.cpp:415–417 |
| 缩略图batch | 一次最多6张压缩图 | 一个thumbnailTask在途，UI收到后逐张同步decode | src/ProductUi.cpp:398–419,1269–1275 |
| 图库大记录 | allRecords/sequence/临时result/sampled/快照records | SWL_Record含大量固定wchar数组；序列复制整条记录 | src/LibraryApi.h:12–20；Backend.cpp:409–433,621–624 |
| 结果消息 | new TaskResult + shared payload，PostMessage | worker产出可快于UI消化；每条posted消息仍持有结果 | src/TaskRunner.cpp:48–52,72–74 |

**缩略图确实先缩放，不是64张完整1080p。** `src/ReplicaUi.cpp:1137–1144`先IWICBitmapScaler，目标受180×102 DIP物理像素限制，再converter/CopyPixels。1920×1080源、96DPI时实际180×101（整数截断）。大图/主预览`1048–1053`上限1920×1080，其它静态图片最长边1200；源宽高都限制≤12000，stride乘法还有溢出检查`1063–1065,1150–1153`。

限制仍有三点：①WIC codec内部是否完整解码原图不能由目标vector大小保证；②上传后CPU图卡与大图像素都未释放；③图卡淘汰是`unordered_map.erase(begin())`，不是LRU。空图/失败也存占位，避免重绘重试风暴，但不能当“64张有效图”已全部驻留。

`vector.clear()`不释放capacity：`src/ReplicaUi.cpp:1035`清大图后仍可能保留旧分配；`src/GalleryImage.hpp:15,21`同理。预算要按capacity/实际分配计，不只看size。当前CPU保留是target丢失重传的来源，不能直接清空而不补可恢复源。

### 4.2 64张缩略图预算（E，普通16:9源）

用当前MulDiv和截断公式，假设全64张都上传；不含map/ComPtr/allocator/codec额外开销。D2D列是32bpp等值存储，不能机械当成进程Private Bytes。

| DPI/缩放 | 单图实际px | 64张CPU B | CPU MiB | CPU+D2D等值MiB |
| --- | --- | ---: | ---: | ---: |
| 96 /100% | 180×101 | 4,654,080 | 4.438 | 8.877 |
| 120 /125% | 225×126 | 7,257,600 | 6.921 | 13.843 |
| 144 /150% | 270×151 | 10,437,120 | 9.954 | 19.907 |
| 192 /200% | 360×202 | 18,616,320 | 17.754 | 35.508 |

现有全局dpi_还可能被fit压小（src/ReplicaUi.cpp:119–123），因此表是按指定dpi_推算，不是声称现行200%实机会得到此尺寸。作为对照，误按64×1920×1080×4会算成506.25MiB CPU，明显不符合代码。

### 4.3 大图、记录和batch预算

| 项目 | 公式 | 估算 |
| --- | --- | --- |
| 单1080p CPU | 1920×1080×4 | 8,294,400B=7.910MiB，与日志一致 |
| 主/工作台/查看器三CPU | 上项×3 | 23.730MiB |
| 三图CPU+D2D等值 | 上项×2 | 47.461MiB |
| 6张常见小JPEG读取batch | 6×4MiB初始capacity | 24MiB容量级；不是6×实际JPEG大小 |
| 6张达到接口上限batch | 6×64MiB | 384MiB量级，另有allocator开销；并非已实测 |
| 单SWL_Record | (9+2048+512+2048+1024+2048)×2 +对齐+int32 | 15,384B，按Windows x86默认对齐静态推算，未执行sizeof探针 |
| 500条record一份/4份/6份 | N×15,384 | 7.336 /29.343 /44.014MiB |
| 2000条record一份/4份/6份 | 同上 | 29.343 /117.371 /176.056MiB |
| 主题导出路径500/2000条 | N×1024 wchar×2 | 0.977 /3.906MiB；src/PlatformApi.h:15,52（SWP_Path） |

记录副本来源是allRecords、sequence、临时BuildSequence/result/sampled、FilteredRecords/MakeSnapshot、posted结果和UI snapshot；vector capacity增长会高于size×sizeof。`BuildSequence`当前生成长度与记录数相同的索引/采样，不是旧易语言“非常大的随机数组”，不能把旧实现问题直接移植到本版判断（Backend.cpp:426–431、SequenceRandom.hpp）。

### 4.4 缓存满 + 查看器 + 4K导出的峰值估算

4K导出**没有在可见C++路径解码全库为BGRA**：`src/ProductBackend.cpp:1032–1052,1073–1078`逐张Library_ExportW落盘；`src/Library.cpp:139–147`调用gallery导出到临时文件；`src/Platform.cpp:128–153`每次最多读1MiB JPEG头做尺寸验证，`221`逐文件复制，`224`启动CAB工具。gallery.dll内部峰值不透明，本轮不反编译；7za/cabarc是独立进程，RAM压力应单独测，不能计作宿主同一2GiB地址空间。

下面是可复核的**条件性预算示例，不是实测峰值或上界**：N=2000，按4份records留量，加导出chosen再1份、路径数组；三张1080p预览；64图卡；后台压缩cache16MiB；在途batch24MiB。4份记录代表all/sequence/UI/一个结果留量，不保证同一时刻这些对象恰好全重合。压缩源其它副本、WIC/DLL/driver、静态图片、堆碎片和额外排队结果另记为A/U/Q。

| 假设dpi | 可见CPU/缓存/记录预算MiB | 加D2D bitmap等值MiB | 若batch由24增到384MiB时等值总量 |
| --- | ---: | ---: | ---: |
| 96 | 218.788 | 246.957 | 606.957MiB + A+U+Q |
| 144 | 224.304 | 257.988 | 617.988MiB + A+U+Q |
| 192 | 232.104 | 273.588 | 633.588MiB + A+U+Q |

计算例：4R+3×7.910+T_cpu+16+24+R+3.906；bitmap等值另加3×7.910+T_cpu。D2D可能在GPU/共享/软件 backing中存储，进程VA必须以后以VirtualQuery/VMMap/计数器核对，不能用等值总量代替Commit或Working Set。CPU列仍按逻辑记录容量近似，不包含capacity额外空间。

当前队列无上限，Q无静态有限上界，因此无法诚实给出“全场景最高只用X MiB”。即便上述有限场景约数百MiB，x86连续大块分配、碎片、DLL/WIC临时缓冲或消息积压仍可先于2GiB用尽触发OOM。`src/ProductBackend.cpp:108–116`的通用ReadFile还允许接近INT32_MAX的压缩文件分配，未形成与UI预算统一的输入上限；这属于应补失败约束的静态风险，不是本轮触发案例。

### 4.5 LAA、过时任务与异常边界

| 检查项 | 当前事实 | 风险/建议边界 |
| --- | --- | --- |
| /LARGEADDRESSAWARE | build.cmd:60未写；现行EXE Characteristics=0x0102，无0x20 | 保持x86。LAA仅作额外余量选项；gallery及旧ABI高位地址安全未证实，不能未经测试直接开启当修复 |
| thumbnail并发 | src/ProductUi.cpp:398有thumbnailTask闸门，单批最多6图 | 不能说无限缩略图并发；但batch会把过时可见项读完 |
| thumbnail代际 | 645列表重建递增，1274返回时检查 | 快速滚动本身未增代；414只查全局退出event，不取消当前滚动过时任务 |
| 大图/右预览请求 | 616–625只去重同key/缓存key；1281按最新task id丢旧结果 | 不同key可排入旧请求；丢结果不等于节约gallery读取时间 |
| 通用任务队列 | src/TaskRunner.cpp:17 deque；64 push无上限/合并 | UI适配层先latest-wins/去重/背压，保留原后台动作顺序；不能强杀正在执行的gallery调用 |
| worker异常 | src/TaskRunner.cpp:48 new在49的try外；50 ErrorText也可能分配 | OOM可逃出线程入口造成terminate；未来用RAII与不分配的最低限度错误路径 |
| noexcept资源接口 | src/Assets.cpp:63 Bytes noexcept；72–86复制/拼接wstring | bad_alloc可直接terminate；需捕获或调整边界，当前未触发 |
| UI decode异常 | src/ReplicaUi.cpp:1039,1065,1126,1153分配 | 不能让异常穿WndProc；失败保留旧图/占位并回收预算 |
| worker COM | src/TaskRunner.cpp:39仅记HRESULT，失败仍继续work | 明确COM初始化失败处理；不可声称所有COM对象始终可建 |

LAA/地址空间依据：[Microsoft /LARGEADDRESSAWARE](https://learn.microsoft.com/en-us/cpp/build/reference/largeaddressaware-handle-large-addresses?view=msvc-170)、[4-Gigabyte Tuning](https://learn.microsoft.com/en-us/windows/win32/memory/4-gigabyte-tuning)。x86默认用户空间约2GiB；标LAA在64位Windows可得更多地址空间，不改变进程位数；32位系统额外空间还受系统配置限制。DLL的flag不必等同宿主地址可达性，真正需要验证的是DLL实际处理高位指针的正确性。

### 4.6 可实施内存方案（E）

1. **解码即尺寸化**：保留现有scaler-before-converter，移到有界WIC worker；key包含图日期/来源尺寸/目标物理像素/DPI/数据代际；图卡不复用大图缓存。静态关于/iOS图也按显示需求缓存，而非无条件保留最大源。
2. **数量+字节双阈值LRU**：分别计算compressed capacity、CPU pixels、D2D等值、在途任务；初始建议CPU图卡32MiB且≤64项、D2D图卡32MiB且≤64项，超过预算先降预取/淘汰远图，最终按低配实测调整。后端既有16MiB原图cache不改语义，纳入总账。
3. **CPU/D2D解耦**：成功上传后可释放多数远端CPU像素；保留少量近屏/大图或可重解码压缩源。丢target时按可见优先恢复，不能一次重解码64图卡。CPU释放应真正缩容量，避免clear假回收。
4. **取消/代际**：可见范围、排序/过滤、图库/尺寸/DPI改变更新generation；任务开始/读取前后/解码前/上传前检查。不能中断DLL时允许当前调用返回，随后直接丢弃并不继续整batch。大预览仅保留最新待执行key，UI不提交全部历史选择。
5. **结果背压/共享展示状态**：UI侧避免重复snapshot和压缩vector；posted结果仅保留必要展示数据/最新读请求。后台动作的执行顺序、事务和DDT/EDT格式保持，若以后调整Snapshot内部表示应作为单独数据表示变更验收，不重写业务。
6. **压力验收**：500/2000图、1000次快速滚动/切图、开关查看器、并行触发4K导出、关闭/取消/损坏大图；观测PeakCommit/PrivateBytes/最大空闲VA块、GDI/User/GPU计数与队列长度；确认低内存失败不终止、旧结果不闪回、退出不死锁。此轮未执行。

## 5. 专项五：DPI、多显示器与 Win7 硬兼容

### 5.1 DPI现状与场景表（S）

`resources/app.manifest:12`只有dpiAware=true，无dpiAwareness=PerMonitorV2；`src/ProductUi.cpp:1494`调用SetProcessDPIAware。`src/ReplicaUi.cpp:119`用桌面DC的LOGPIXELSX，`120–123`又按主屏workarea压小dpi_，把“真实DPI”和“窗口适配缩放”混在同一值。正式源码没有WM_DPICHANGED、GetDpiForWindow、AdjustWindowRectExForDpi或WM_DISPLAYCHANGE处理。

| 场景 | 当前实现/证据 | 静态判断 |
| --- | --- | --- |
| 125/150/200%首次开主窗/工作台/辅助窗 | src/ReplicaUi.cpp:245、298–301用全局MulDiv；124–130一次建font | 有初始缩放，但fit可能反向压小，不能视为正确的每屏DPI |
| 不同DPI屏间拖窗 | 无WM_DPICHANGED/每窗口dpi/字体重建 | 不支持PMv2；系统可能位图缩放，错位/模糊需要实测而非宣称通过 |
| 辅助窗居中 | 252–254用SPI_GETWORKAREA主屏 | 未按owner所在monitor，可能回主屏 |
| 主题内嵌页 | 238–250固定全局dpi偏移；child HWND | 迁移时统一父子DIP坐标，不能混物理像素 |
| 副屏/负坐标全屏 | 247–248取MonitorFromWindow(main_)的rcMonitor | rcMonitor支持负坐标；但选monitor固定main_，工作台在副屏而主窗在主屏会选错屏 |
| 全屏时显示器变化 | 无display-change resize/reposition | 分辨率/屏幕移除后恢复未处理/未验证 |
| 托盘副屏菜单 | src/ProductUi.cpp:919–928 GetCursorPos屏幕POINT→TrackPopupMenu；设前台+WM_NULL | 有符号POINT可表达负坐标；但无Shell_NotifyIconGetRect/工作区锚定/键盘定位策略，未做副屏任务栏实测 |

PMv2实施建议：manifest同时声明旧系统System Aware和新系统PerMonitorV2/PerMonitor回退；启动窗口前选择一次有效awareness，不重复冲突设置。GetDpiForWindow/SetProcessDpiAwarenessContext/AdjustWindowRectExForDpi一律动态探测；Win8.1可选动态Shcore per-monitor，Win7回System DPI。每窗口dpi/DIP与fit独立；WM_DPICHANGED应用建议RECT，重建font/text layout和对应物理尺寸图缓存；全屏按触发窗口/owner monitor，处理显示变化。依据：[Microsoft设置默认DPI awareness](https://learn.microsoft.com/en-us/windows/win32/hidpi/setting-the-default-dpi-awareness-for-a-process)、[High DPI desktop development](https://learn.microsoft.com/en-us/windows/win32/hidpi/high-dpi-desktop-application-development-on-windows)。这不要求引入Win8+硬导入。

### 5.2 构建与现有PE（B/S）

编译`build.cmd:20`：C++17、/EHsc /W4 /utf-8 /MT /O2 /Gy /Gw、STOUTWALL_STATIC_LINK、UNICODE、_WIN32_WINNT=WINVER=0x0601；`60` /MACHINE:X86 /SUBSYSTEM:WINDOWS,6.01 /OPT:REF /OPT:ICF。SDK默认10.0.26100.0、工具集14.44（`4–6,12`）。头文件宏/子系统约束不是完整API证明；/MT也不等于零DLL分发。

| 文件（build/ui-final/bin/） | 字节数 | Machine/PE | Subsystem | LAA | SHA-256 |
| --- | ---: | --- | --- | --- | --- |
| StoutWall.exe | 1,118,208 | 014C/PE32 | 6.01 | 否 | 0bf37af8a956be3599dea2dd923aec7196342db2ae6baa95d6fd477571f69265 |
| assets.dll | 4,818,432 | 014C/PE32 | 6.00 | 否 | 9be48a904bb42374d0003a8106adc0c82905612e64519d2147ee1b8e44ff5c41 |
| gallery.dll | 815,104 | 014C/PE32 | 4.00 | 否 | af9aaf5a5b2770632eaa7baa8d65cb02c773edb057bb694cf6e7960370f6bef4 |
| 7za.exe | 949,248 | 014C/PE32 | 6.01 | 否 | 8210f007e245091961630ecde158569ec58287e1cf5d8697f1aab49d87bdc3b9 |
| cabarc.exe | 114,688 | 014C/PE32 | 4.00 | 否 | 3ed33e71641645367442e65dca6dab0d326b22b48ef9a4c2a2488e67383aa9a6 |

五个PE延迟导入目录均为0，无MSVCRT/MSVCP/VCRUNTIME/UCRT动态导入；assets.dll无代码导入。EXE SizeOfImage=1,134,592、Characteristics=0x0102；assets SizeOfImage=4,829,184。ui-final与deliverables的EXE/assets哈希一致。旧build/win32 EXE哈希a9c1ad1e308dfcd7c010cb1f8b4c14046d3e183bf31ee367cf8a873c3cc00e8d，assets哈希7956d40731648477a9ca7bdb2095270598cb729c0d669cd10d89e035b1aba053，不能作为当前正式样本。

### 5.3 静态导入与动态API逐项核对

| 类别 | 本轮导入表/源码证据 | Win7判断与剩余边界 |
| --- | --- | --- |
| D2D1 | EXE d2d1.dll ordinal1；本机SysWOW64导出映射为D2D1CreateFactory；源码src/ReplicaUi.cpp:131 | 正式仅D2D1.0 DCRenderTarget/bitmap，无ID2D1DeviceContext/Factory1/Effect等1.1硬路径 |
| DWrite/WIC | 正式无dwrite.dll导入；WIC通过CoCreateInstance CLSID_WICImagingFactory | 没有使用WIC2 Factory；路线B应新增DWrite1.0，不需Win7 Platform Update接口 |
| User/Shell/COM | SetProcessDPIAware、SHCreateItemFromParsingName、IFileDialog/Co*、Shell_NotifyIcon | 这些属于Win7及以前API族；无GetDpiForWindow/Shell新DPI硬导入 |
| CommonControls | ImageList_*、InitCommonControlsEx、ordinal410/412/413 | 本机32位导出映射SetWindowSubclass/RemoveWindowSubclass/DefSubclassProc；manifest使用v6，未把测试脚本API混入产品 |
| Kernel/STL | InitializeCriticalSectionEx、SRW/ConditionVariable、Fls、GetTickCount64、GetFileInformationByHandleEx、SetFileInformationByHandle、LCMapStringEx等 | 未见Win8+命名硬导入；完整当前EXE导入附录供复核。仅系统API族审查不证明所有filesystem信息类/错误降级运行通过 |
| 动态版本 | src/ReplicaUi.cpp:88–95 GetProcAddress(RtlGetVersion) | 缺失时supported=false，安全禁系统跟随 |
| 动态DWM色 | src/ReplicaUi.cpp:105–112 LoadLibrary/GetProcAddress DwmGetColorizationColor | 失败回GetSysColor(COLOR_HIGHLIGHT)；ARGB拆成纯RGB，Win7 DWM关闭不硬失败 |
| 动态深色标题栏 | src/ReplicaUi.cpp:176–183 DwmSetWindowAttribute，20失败试19 | 函数/属性不支持时忽略，Win7保持系统标题栏；应记诊断但无新硬导入 |
| UxTheme | 静态SetWindowTheme，src/ReplicaUi.cpp:321等 | 不是Win10未公开暗色ordinal；Win7可用 |
| 图库模块 | src/Library.cpp:66–81 LoadLibraryEx绝对runtime路径，缺导出抛可处理错误；69–75共13个Gallery_* | 保留单线程/ANSI边界；DLL内部动态加载/分配不透明，导入表不是反编译或全面行为证明 |
| assets | src/Assets.cpp:49–50 LOAD_LIBRARY_AS_DATAFILE/AS_IMAGE_RESOURCE | 数据模块读取，无需执行DLL入口 |
| 第三方7za | 现有PE导入未发现Win8+硬API；源pin见build_7za.cmd:5 | C/DllSecur.c:48–54动态SetDefaultDllDirectories且判空；C/Alloc.c:267–271动态大页API判空；C/Threads.c:283–286动态亲和API判空。不能把FileManager GUI等未链接源码都算7za运行依赖 |
| 静态CRT中的新API字符串 | EXE能搜到GetTempPath2W/GetSystemTimePreciseAsFileTime字符串，但不在导入表 | 不是缺入口点证据；本机14.44源码明确动态回退，见下段 |

本机MSVC 14.44.35207源码绝对前缀：`C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/VC/Tools/MSVC/14.44.35207/crt/src/stl/`。`filesystem.cpp:826–839`动态查GetTempPath2W，缺失回GetTempPathW；`winapisupp.cpp:161–169`精确时钟缺失回GetSystemTimeAsFileTime，`174–184`临时路径同样回退。本轮未反汇编链接代码，因此是“PE无硬导入+工具集源码有降级”的组合证据，不宣称每条CRT分支已在Win7执行。

gallery.dll嵌入manifest含requireAdministrator，但DLL资源本身不能推导宿主自动提权；产品app.manifest:5为asInvoker。此项仅记录资源事实，不能误判为产品必需管理员运行。

### 5.4 字体、系统主题与网络能力

- **字体已用Microsoft YaHei**：src/ReplicaUi.cpp:124–130，不是Microsoft YaHei UI；不能把不存在的字体错误作为当前缺陷。路线B先探测字体集合，保持Microsoft YaHei及系统字体回退；复杂字形/emoji不能强依赖DWrite新版fallback接口。[S]
- **系统跟随已有门槛**：src/ReplicaUi.cpp:94–102要求Windows10 build≥17763，工作站或server build≥26100，同时AppsUseLightTheme存在，否则禁用跟随。Win7/8.x/早期Win10保持手动明暗；系统色失败回高亮色。该门槛是现有策略，不等于所有服务器版本已实测。[S]
- **网络入口与网络可用分开**：src/Network.cpp:117–123显式异步WinHTTP并启用TLS1.2，146限制响应≤64MiB；没有静态链接Win8+ HTTP接口。不代表旧系统根证书、Schannel策略、代理、服务器套件一定可用。不能把“启动不缺入口点”写成“无更新Win7可联网”；保持证书校验，不为兼容降TLS/忽略错误。依据：[Microsoft WinHTTP option flags](https://learn.microsoft.com/en-us/windows/win32/winhttp/option-flags)。[S/U]
- **初始化失败待回归**：D2D factory HRESULT未检查，worker COM失败仍执行，见3.3/4.5；Win7无Platform Update应验证1.0对象可创建、软件target/错误提示可恢复，而非引入D2D1.1补丁需求。[S/U]

总体结论：本轮未发现正式源/现行PE中显著的Win8+无保护硬导入，但**不能认定Win7 SP1（含无Platform Update）验收通过**。tools/audit_product_pe.py:45–50的passed仅覆盖机器/子系统/DLL名，未涵盖函数最低版本、DLL内部动态分支、codec、TLS/字体/显卡和资源重建。

## 6. 专项六：assets.dll 与 resources 体积

### 6.1 九项正式资源逐项明细（B）

正式入口`resources/product-assets.rc:2–10`，不是全量resources/assets.rc。九个RCDATA在现行PE中逐项SHA与文件名一致；资源语言1033。RC构建后名称出现ASCII大写和引号，`src/Assets.cpp:72–90`兼容原名/大写/带引号变体。下表列逻辑ID；每项文件都位于resources/payload/。

| RC行 / 资源ID（RCDATA） | payload文件名 | 格式/尺寸 | 原字节 | 无损试编码字节 | 正式使用位置 |
| --- | --- | --- | ---: | ---: | --- |
| 2 / IMG/icon | 082def294e64cb9feba5e840619fd7e96ca2201cd543e40a27eea3b9dd258781.bin | ICO（9帧16–256） | 432,254 | 51,860（完整9帧ICO） | src/ProductUi.cpp:1426–1428,1442；app.rc图标项 |
| 3 / IMG/nopic | db9feb8521bdb5aec4745cca7b3c5c75dc0b720cc23fe30c6e9d3f0d1b80722b.bin | PNG RGB 496×280 | 8,680 | 8,835（变大，建议留8,680） | src/ProductUi.cpp:1424–1425；缺图预览 |
| 4 / XML/_启动窗口/图片框EX5/扩展属性数据/0 | a212a088720d15af9cc81e3f0a552f2835ef98238ff2db2b4612315e0148c152.bin | PNG RGBA 177×178 | 11,139 | 9,842 | src/ProductLayout.cpp:41；src/ReplicaUi.cpp:452–458 |
| 5 / XML/_启动窗口/图片框EX4/扩展属性数据/0 | d84ecc1ab89a7a591341cc25d1f8739110e3ce07ba3c8a49aad517de5f502e13.bin | PNG RGBA 311×313 | 71,321 | 57,294 | src/ProductLayout.cpp:44；src/ReplicaUi.cpp:452–458 |
| 6 / XML/_启动窗口/图片框EX3/扩展属性数据/0 | 7d21ff620b9958edc3f58477773abf9188c737bc70f4e58ee9b827ac45d3e889.bin | BMP RGBA 1710×624，32bpp BITFIELDS | 4,268,298 | 112,452 | src/ProductLayout.cpp:43；src/ReplicaUi.cpp:452–458 |
| 7 / XML/_启动窗口/图片框EX2/扩展属性数据/0 | a5991ab076bdf916f167bee28aaa0554160597acabc700ccc4df829694469fca.bin | PNG RGBA 256×256 | 10,697 | 8,643 | src/ProductLayout.cpp:38；src/ReplicaUi.cpp:452–458 |
| 8 / XML/iOS窗口/图片框EX1/扩展属性数据/0 | 58252a90ed0f5d1df007a452e2ae355f0a147f34977ba8d754203db82944e96d.bin | PNG RGBA 450×450 | 6,427 | 5,142 | src/ProductLayout.cpp:90；src/ReplicaUi.cpp:452–458 |
| 9 / XML/iOS窗口/图片框EX2/扩展属性数据/0 | 7a895f827c2eda33df2caa5d2da7449e76fdc20fa624d1666cb29c1b01bcbd86.bin | PNG RGBA 450×450 | 6,458 | 5,162 | src/ProductLayout.cpp:89；src/ReplicaUi.cpp:452–458 |
| 10 / XML/大图窗口/超级按钮EX1/扩展属性数据/0 | 9ed06984d1715afd0de6b31b598f8de21d70e6ecbb794004d99b56b187b8a7b8.bin | PNG RGBA 64×64 | 554 | 424 | src/ReplicaUi.cpp:453,905–918（查看器关闭） |

试编码方法：Python3.14.2/Pillow，读取原文件到BytesIO，PNG使用optimize=True/compress_level=9；全在内存，没有创建压缩资源或临时脚本。八张位图重编码后逐RGBA像素比较相同；nopic试编码反而增大，应保留原PNG。BMP的DIB头为V5（124B）、compression=3/BITFIELDS、32bpp，不是有损压缩BMP；其大体积主要来自像素数据。

图标不是只比较256一帧：原ICO含256/128/96/72/64/48/32/24/16九个尺寸，原各图像块270,376 /67,624 /38,056 /21,640 /16,936 /9,640 /4,264 /2,440 /1,128B。逐帧PNG试编码8,096 /13,286 /9,781 /6,701 /5,656 /3,836 /2,156 /1,405 /793B，加ICO目录为**51,860B**；重新组装内存ICO后九帧RGBA逐像素均相同。仅最大帧8,096B不能作为完整ICO替代估算。

像素比较是Pillow解码意义下的等价，不是Windows显示验收：尚未验证BMP V5色彩profile/gamma、WIC预乘alpha/缩放、ICO AND mask/Win32选帧和Explorer/托盘缓存的视觉结果；不能只凭RGBA相同就宣布Win7/高DPI像素级显示完全等价。后续用同WIC/LoadIcon路径逐像素/截图比对，包括16/24/32/48/256尺寸与浅深背景。

### 6.2 体积组成与未使用payload

| 项目 | 数量/字节数 | 结论 |
| --- | ---: | --- |
| payload全目录 | 224个 /30,350,637B | 所有SHA均匹配文件名 |
| 正式九项payload | 9个 /4,815,828B | 全部有正式用途，不属于可任意删的旧图 |
| 非正式payload | 215个 /25,534,809B | 不进product-assets.rc；仍可能属于旧assets.rc/提取来源，按C4处理 |
| 最大关于BMP | 4,268,298B | 占九项88.631%，是主要体积原因 |
| assets.dll | 4,818,432B =4.595215MiB | 其中.rsrc 4,817,408B；无代码导入 |
| 九项以外开销 | DLL总大小减payload=2,604B | 包含VERSIONINFO440B、资源目录/对齐和PE头；主要不是DLL壳 |
| .rsrc结构/对齐留量 | 4,817,408−4,815,828−440=1,140B | 不能把4.595MiB归因于复杂执行代码 |
| EXE中的图标 | resources/app.ico=432,254B | 与IMG/icon完整字节相同，.rsrc图标与assets RCDATA重复 |
| 当前EXE .rsrc | 435,712B | 主要为图标及版本/manifest等；不能把整节都当图标纯数据 |

九项多为当前关于/iOS/查看器/placeholder/icon，不能因源自旧项目就删。`src/ReplicaUi.cpp:287–364`即使部分控件隐藏也先创建/LoadControlImage，静态资产仍可能在开窗时解码；最大BMP进入SetImage后还会受最长边1200限制（1048–1051），源文件压缩和运行像素预算是两件事。

### 6.3 无损压缩与移入EXE的可行性（E）

| 方案 | 可复核payload字节变化 | 预期效果/条件 |
| --- | --- | --- |
| 只将最大BMP改无损PNG | 4,268,298→112,452，减少4,155,846B；九项合计659,982B | 最小资源变更；保留其它图/完整原ICO，先验收WIC色彩/alpha |
| 其它PNG取更小无损编码，保留原nopic/ICO | 九项639,893B | 不对nopic做变大的重编码 |
| 九帧ICO也改PNG编码 | 九项259,499B | 保留全部尺寸；需Win7/Explorer/托盘/选帧实测 |
| 仅搬资源到EXE，不压缩/去重 | 仍要搬约4.816MB payload | 只少一个文件，不自动缩小总包，反而使EXE明显变大 |
| 先压缩再合并，复用已有EXE图标 | 新增非图标payload约207,639B（全PNG最小组合） | 去掉IMG/icon重复副本，保留RT_GROUP_ICON/RT_ICON |

当前EXE+assets共5,936,640B。粗略按当前EXE减重复/替换图标后加非图标payload：保留原九帧ICO约**1.26MiB EXE**；图标也压缩约**0.90MiB EXE**。这是节布局不变近似，资源目录/RT_ICON拆分/对齐、链接器和新DWrite/UI代码都会改变最终值，未经重链接不能交付精确新EXE大小。gallery.dll/归档工具/EDT仍保留，不能把移除assets.dll等同零依赖单EXE。

### 6.4 移除assets.dll的具体工程步骤

1. 将九资源压缩后纳入app.rc的明确清单，保持逻辑资源键；图标改走既有RT_GROUP_ICON/RT_ICON，不再保留第二份IMG/icon。资源提取工具不得覆盖正式app.rc/版本（extract_assets.py:359–387）。
2. `AssetModule::Open/Close`目前LoadLibraryEx/FreeLibrary（src/Assets.cpp:46–60）。新增borrowed HMODULE路径指向GetModuleHandleW(nullptr)，清楚区分借用/拥有；析构**不得FreeLibrary宿主EXE**。Bytes保留过渡键适配。
3. `src/ProductUi.cpp:1420–1427`当前硬依赖assets.dll路径/错误文本，需迁移；`tools/preview_benchmark.cpp:234–235`也打开DLL，测试与资源基线一起更新；不能只删部署文件。
4. build.cmd:31–38、部署清单、PE审计names（audit_product_pe.py:58）、依赖文档同步；旧全量生成链归档后再处理215个payload，不改gallery/EDT。
5. 回归全局图标、placeholder、关于四图、iOS两图、查看器关闭图；逐尺寸选帧/透明/色彩/DPI；确认不访问assets.dll且所有资源仍可加载，统计最终.rsrc/包大小。此轮未实施。

## 7. P0 → P1 → P2 前置施工清单与排期

下表为未来改造计划，不是本轮修改。工时为单人专注工程日粗估，正式UI/UX定版、环境准备和长时压力测试另计；不以日历承诺替代验证。顺序先控崩溃/兼容，再测量/性能/DPI/清理/资源，最后换纯D2D控件基座和逐窗绑定。

| 顺序/优先级 | 工作包 / 估时 | 改动范围 | 必须回归/完成标准 | 依赖 |
| --- | --- | --- | --- | --- |
| P0-1 | 固定产物身份、Win7硬导入清单 /0.5–1日 | 构建/PE检查/交付元数据；不改业务 | 独立输出EXE/五PE哈希、x86/≤6.01、导入函数版本；不再默认混用win32旧产物 | 无 |
| P0-2 | OOM/COM/资源失败边界 /1–2日 | TaskRunner分配/异常边界、Assets noexcept、UI decode返回；只加失败安全不改动作含义 | 注入分配/COM/target失败不越WndProc/线程边界，保留旧图/可诊断退出；gallery ABI不变 | P0-1 |
| P0-3 | 总预算与最低背压 /1–2日 | UI调度适配、结果/压缩/CPU预算 | 大输入与队列增长被限制；取消/关闭不死锁；后端原动作仍按序、无数据损失 | P0-2 |
| P0-4 | Win7 SP1启动/1.0初始化闸门 /0.5–1日+环境 | 兼容封装/测试，不引入1.1/新硬API | 无Platform Update运行：启动、WIC/D2D软件/硬件失败恢复、字体/对话框；联网能力单独记录；未具备环境保持U | P0-1/2 |
| P1-1 | 性能计时口径与分段 /0.5–1日 | preview基准/只读性能probe的后续版本 | 冷/热、离屏/真实窗口、backend/首图分开；可说明407/881每段占比 | P0-1 |
| P1-2 | 缩略图/大预览调度、WIC worker /2–3日 | UI适配层/imaging，不并发调用gallery | generation在读取/解码/上传均检查；仅最新预览待执行；UI不连续同步解码6张；原图保存字节一致 | P0-3/P1-1 |
| P1-3 | 双阈值LRU与CPU/D2D分层 /1–2日 | ImageBudget/Cache，不改DDT/EDT | 500/2000图、快速滚动+查看器+4K导出，容量/队列受限；loss后可重建，非clear假回收 | P1-2 |
| P1-4 | DPI/monitor host基础设施 /1–2日 | manifest、DpiContext/窗口归属；动态新API | 100/125/150/200%、混合DPI、负坐标屏、owner副屏全屏、托盘键盘/鼠标定位 | P0-4，环境就绪 |
| P1-5 | target loss统一处理 /0.5–1日 | target/bitmap/brush统一generation | RDP重连/锁屏/分辨率变化、反复开关窗口，资源计数无持续增长，失败后自动重绘 | P0-2；与P2 target共同复核 |
| P1-6 | 历史孤岛/测试入口清理 /0.5–1日 | C1/C2/C6/C7；先不删Replica/Original | 干净输出正式构建；backend/theme/preview/网络/TLS测试针对同一哈希；历史文档有标签 | P0-1 |
| P1-7 | 资源无损瘦身/合并 /1–2日 | 第6节九资源、Assets模块借用、RC/部署/测试清单 | 像素/色彩/alpha/图标全尺寸验收；不再加载assets.dll；gallery/EDT不变 | P0-2/P1-6 |
| P2-1 | D2D1.0/DWrite1.0基座 /2–3日 | render/theme/text/layout，按2.3拆文件 | 每顶层target、共享factory、文本/图片缓存、loss/resize；Win7无新硬导入 | P1-4/5 |
| P2-2 | 输入/控件/浮层 /2–4日 | focus/hit/capture、button/split/combo/scroll/menu、EditBridge/UIA | 鼠标/键盘/IME/剪贴板/Esc/外点关闭/可访问性，Edit与popup无Airspace覆盖 | P2-1 |
| P2-3 | 虚拟图库/查看器与全窗迁移 /3–5日 | Home/Settings/About/Workbench/Theme/Viewer/辅助视图及绑定 | 覆盖2.2所有窗口/菜单；旧后台动作/确认步数/禁用项不变；原尺寸导出保真 | P2-2/P1-2/3+UI定版 |
| P2-4 | 退役Replica/Original生成链 /0.5–1日 | C3/C5与残留旧布局键 | 正式及测试无旧符号/Lib3.*遍历，完整回归通过后再删；不借机开放未完成功能 | P2-3 |

不要求先重写ProductBackend、TaskRunner业务语义、Network/Platform/Library或gallery.dll才能实现路线B。必要的异常边界/数据表示/调度优化应做最小机械改动、单独验收；其余后台动作、随机/暂停/收藏/删除/迁移/主题导出事务与数据格式保留。

### 7.1 与UI定版方案合并施工前的检查闸门

- [ ] 已有唯一、可追溯的构建/测试产物路径；不将build/win32旧版当现行基线。
- [ ] 记录六专项问题ID、负责人/依赖；407/881具备分段计时证据后再承诺收益。
- [ ] OOM/取消/posted结果/设备重建预算明确定义，所有异常都有不继续扩大分配的最低处理。
- [ ] Win7与新系统兼容封装有静态导入闸门；未实测环境标U，不写通过。
- [ ] 九资源压缩/合并通过WIC/Win32显示等价检查；保留全局旧版图标。
- [ ] 逐窗功能/键盘/IME/菜单/模态/可访问性清单签收；设置即时生效等现有交互不变。
- [ ] ReplicaUi/OriginalLayout只有在所有正式消费者迁走且回归通过后才退役。

### 7.2 本轮未覆盖的动态验证

未运行新构建/单元或集成/压力/GUI测试，未测Win7/Win8/服务器/跨屏DPI/RDP target loss，不测网络在线端点，不读取或更改真实用户图库/设置/壁纸/自启。gallery.dll仅解析PE导入/资源，不反编译、不探测内部实现。资源试编码仅证明内存中可解码/像素比较与体积，不是已替换生产资源。

本报告结论足以界定下一阶段工程地基和保留边界；未测项保持明确，不能从“静态看可行”外推“所有平台已通过”。

## 附录 A：本轮只读 PE 导入表明细（B）

以下逐项列出现有五个PE的普通导入；所有延迟导入目录为0。ordinal保留原始编号；本机32位系统导出映射已核对主程序COMCTL32的410/412/413与D2D1的1。gallery/归档工具中古老系统ordinal不据名称猜测新增API；仍须Win7加载器实测，不能把ordinal存在本机等同目标系统已验收。

### build/ui-final/bin/StoutWall.exe

| DLL | 条目数 | 名称/ordinal（按导入表顺序） |
| --- | ---: | --- |
| COMCTL32.dll | 7 | `ImageList_SetImageCount`、`#410`、`#412`、`#413`、`ImageList_Destroy`、`ImageList_Create`、`InitCommonControlsEx` |
| d2d1.dll | 1 | `#1` |
| SHELL32.dll | 4 | `CommandLineToArgvW`、`ShellExecuteW`、`Shell_NotifyIconW`、`SHCreateItemFromParsingName` |
| ole32.dll | 6 | `CoCreateGuid`、`CoTaskMemFree`、`CoCreateInstance`、`CoInitializeEx`、`CoUninitialize`、`StringFromGUID2` |
| USER32.dll | 75 | `DestroyWindow`、`RegisterWindowMessageW`、`GetMessageW`、`TranslateMessage`、`DispatchMessageW`、`SendMessageW`、`PostMessageW`、`ShowWindow`、`IsWindowVisible`、`CloseClipboard`、`PeekMessageW`、`CreateIconFromResourceEx`、`GetAncestor`、`GetMonitorInfoW`、`MonitorFromWindow`、`SystemParametersInfoW`、`IsDialogMessageW`、`DestroyIcon`、`LoadIconW`、`LoadCursorW`、`GetClassNameW`、`GetParent`、`PtInRect`、`OffsetRect`、`IntersectRect`、`FillRect`、`DrawFocusRect`、`GetSysColorBrush`、`GetSysColor`、`MapWindowPoints`、`AdjustWindowRectEx`、`GetClientRect`、`GetWindowTextLengthW`、`GetWindowTextW`、`SetWindowTextW`、`RedrawWindow`、`InvalidateRect`、`EndPaint`、`BeginPaint`、`ReleaseDC`、`GetDC`、`SetActiveWindow`、`DrawTextW`、`EnableWindow`、`GetFocus`、`SetFocus`、`SetWindowPos`、`SetClipboardData`、`EmptyClipboard`、`IsWindow`、`CreateWindowExW`、`RegisterClassExW`、`UnregisterClassW`、`PostQuitMessage`、`DefWindowProcW`、`SetProcessDPIAware`、`CheckMenuRadioItem`、`GetWindowThreadProcessId`、`FindWindowExW`、`SetWindowLongW`、`GetWindowLongW`、`GetCursorPos`、`MessageBoxW`、`GetWindowRect`、`SetForegroundWindow`、`UpdateWindow`、`TrackPopupMenu`、`AppendMenuW`、`DestroyMenu`、`CreatePopupMenu`、`IsWindowEnabled`、`KillTimer`、`SetTimer`、`GetActiveWindow`、`OpenClipboard` |
| GDI32.dll | 14 | `MoveToEx`、`SetTextColor`、`SetBkMode`、`SetBkColor`、`SelectObject`、`RoundRect`、`LineTo`、`GetStockObject`、`GetDeviceCaps`、`Ellipse`、`DeleteObject`、`CreateSolidBrush`、`CreatePen`、`CreateFontW` |
| WINHTTP.dll | 13 | `WinHttpSetStatusCallback`、`WinHttpCrackUrl`、`WinHttpOpen`、`WinHttpCloseHandle`、`WinHttpConnect`、`WinHttpReadData`、`WinHttpQueryDataAvailable`、`WinHttpSetOption`、`WinHttpQueryHeaders`、`WinHttpReceiveResponse`、`WinHttpSendRequest`、`WinHttpOpenRequest`、`WinHttpSetTimeouts` |
| ADVAPI32.dll | 1 | `RegGetValueW` |
| UxTheme.dll | 1 | `SetWindowTheme` |
| KERNEL32.dll | 134 | `GetConsoleOutputCP`、`GetFileType`、`EnumSystemLocalesW`、`GetUserDefaultLCID`、`IsValidLocale`、`GetLocaleInfoW`、`LCMapStringW`、`VirtualProtect`、`FlsFree`、`FlsSetValue`、`FlsGetValue`、`FlsAlloc`、`HeapFree`、`HeapAlloc`、`GetStdHandle`、`ExitProcess`、`GetModuleHandleExW`、`FreeLibraryAndExitThread`、`ExitThread`、`CreateThread`、`TlsFree`、`TlsSetValue`、`TlsGetValue`、`TlsAlloc`、`InitializeCriticalSectionAndSpinCount`、`RtlUnwind`、`RaiseException`、`InitializeSListHead`、`GetConsoleMode`、`GetStartupInfoW`、`SetUnhandledExceptionFilter`、`WriteConsoleW`、`IsDebuggerPresent`、`IsProcessorFeaturePresent`、`GetCPInfo`、`GetStringTypeW`、`GetSystemTimeAsFileTime`、`QueryPerformanceCounter`、`LCMapStringEx`、`DecodePointer`、`EncodePointer`、`DeleteCriticalSection`、`InitializeCriticalSectionEx`、`LeaveCriticalSection`、`EnterCriticalSection`、`SleepConditionVariableSRW`、`WakeAllConditionVariable`、`WakeConditionVariable`、`TryAcquireSRWLockExclusive`、`AcquireSRWLockExclusive`、`SetFilePointerEx`、`ReadConsoleW`、`HeapReAlloc`、`IsValidCodePage`、`GetACP`、`GetOEMCP`、`GetCommandLineA`、`GetEnvironmentStringsW`、`FreeEnvironmentStringsW`、`GetProcessHeap`、`SetStdHandle`、`GetCurrentProcess`、`ReleaseSRWLockExclusive`、`GetExitCodeThread`、`WaitForSingleObjectEx`、`GetFileInformationByHandleEx`、`CopyFileW`、`AreFileApisANSI`、`GetTempPathW`、`HeapSize`、`UnhandledExceptionFilter`、`SetFileInformationByHandle`、`GetFullPathNameW`、`GetCommandLineW`、`GetEnvironmentVariableW`、`CreateFileW`、`GetFileAttributesW`、`WriteFile`、`CloseHandle`、`GetLastError`、`SetEvent`、`WaitForSingleObject`、`GetCurrentThreadId`、`GetTickCount64`、`GetModuleFileNameW`、`GlobalAlloc`、`GlobalUnlock`、`GlobalLock`、`GlobalFree`、`LocalFree`、`GetPrivateProfileIntW`、`WritePrivateProfileStringW`、`MultiByteToWideChar`、`WideCharToMultiByte`、`OutputDebugStringW`、`FreeLibrary`、`GetModuleHandleW`、`GetProcAddress`、`LoadLibraryW`、`MulDiv`、`LoadLibraryExW`、`LoadResource`、`LockResource`、`SizeofResource`、`FindResourceW`、`Sleep`、`GetCurrentProcessId`、`MoveFileExW`、`CreateEventW`、`DeleteFileW`、`FlushFileBuffers`、`GetFileSizeEx`、`ReadFile`、`ResetEvent`、`WaitForMultipleObjects`、`CreateDirectoryW`、`SetFileAttributesW`、`SetLastError`、`TerminateProcess`、`GetExitCodeProcess`、`CreateProcessW`、`GetLocalTime`、`CopyFileExW`、`WritePrivateProfileStringA`、`FormatMessageA`、`GetLocaleInfoEx`、`GetCurrentDirectoryW`、`FindClose`、`FindFirstFileW`、`FindFirstFileExW`、`FindNextFileW`、`GetFileAttributesExW`、`GetFileInformationByHandle`、`SetEndOfFile` |

总计 256 个导入条目。

### build/ui-final/bin/assets.dll

无导入表项（纯资源模块）。

### build/ui-final/bin/gallery.dll

| DLL | 条目数 | 名称/ordinal（按导入表顺序） |
| --- | ---: | --- |
| KERNEL32.dll | 129 | `SetEndOfFile`、`UnlockFile`、`LockFile`、`FlushFileBuffers`、`SetFilePointer`、`GetCurrentProcess`、`DuplicateHandle`、`lstrcpynA`、`SetLastError`、`FileTimeToLocalFileTime`、`FileTimeToSystemTime`、`LocalFree`、`InterlockedDecrement`、`CreateSemaphoreA`、`ResumeThread`、`ReleaseSemaphore`、`EnterCriticalSection`、`LeaveCriticalSection`、`GetProfileStringA`、`SetStdHandle`、`IsBadCodePtr`、`IsBadReadPtr`、`CompareStringW`、`CompareStringA`、`SetUnhandledExceptionFilter`、`GetStringTypeW`、`GetStringTypeA`、`IsBadWritePtr`、`VirtualAlloc`、`LCMapStringW`、`LCMapStringA`、`SetEnvironmentVariableA`、`VirtualFree`、`HeapCreate`、`HeapDestroy`、`GetEnvironmentVariableA`、`GetEnvironmentStringsW`、`GetEnvironmentStrings`、`FreeEnvironmentStringsW`、`FreeEnvironmentStringsA`、`GetStartupInfoA`、`GetFileType`、`GetStdHandle`、`SetHandleCount`、`GetACP`、`HeapSize`、`TerminateProcess`、`GetLocalTime`、`GetSystemTime`、`GetTimeZoneInformation`、`WriteFile`、`WaitForMultipleObjects`、`CreateFileA`、`SetEvent`、`FindResourceA`、`LoadResource`、`LockResource`、`ReadFile`、`GetModuleFileNameA`、`GetCurrentThreadId`、`ExitProcess`、`GlobalSize`、`GlobalFree`、`DeleteCriticalSection`、`InitializeCriticalSection`、`lstrcatA`、`lstrlenA`、`WinExec`、`lstrcpyA`、`FindNextFileA`、`GlobalReAlloc`、`HeapFree`、`HeapReAlloc`、`GetProcessHeap`、`HeapAlloc`、`MultiByteToWideChar`、`WideCharToMultiByte`、`GetFullPathNameA`、`FreeLibrary`、`LoadLibraryA`、`GetLastError`、`GetVersionExA`、`WritePrivateProfileStringA`、`GetPrivateProfileStringA`、`CreateThread`、`CreateEventA`、`Sleep`、`GlobalAlloc`、`GlobalLock`、`GlobalUnlock`、`FindFirstFileA`、`FindClose`、`GetFileAttributesA`、`MoveFileA`、`RaiseException`、`RtlUnwind`、`GetOEMCP`、`GetCPInfo`、`GetProcessVersion`、`SetErrorMode`、`GlobalFlags`、`GetCurrentThread`、`GetFileTime`、`GetFileSize`、`TlsGetValue`、`LocalReAlloc`、`TlsSetValue`、`TlsFree`、`GlobalHandle`、`TlsAlloc`、`DeleteFileA`、`SetCurrentDirectoryA`、`GetVolumeInformationA`、`GetModuleHandleA`、`GetProcAddress`、`LocalAlloc`、`lstrcmpA`、`GetVersion`、`GlobalGetAtomNameA`、`GlobalAddAtomA`、`GlobalFindAtomA`、`GlobalDeleteAtom`、`lstrcmpiA`、`MulDiv`、`GetCommandLineA`、`GetTickCount`、`WaitForSingleObject`、`CloseHandle`、`InterlockedIncrement` |
| USER32.dll | 152 | `SetClipboardData`、`EmptyClipboard`、`GetSystemMetrics`、`GetCursorPos`、`MessageBoxA`、`SetWindowPos`、`SendMessageA`、`DestroyCursor`、`SetParent`、`OpenClipboard`、`PostMessageA`、`GetTopWindow`、`GetClipboardData`、`CloseClipboard`、`GetParent`、`GetFocus`、`GetClientRect`、`InvalidateRect`、`ValidateRect`、`UpdateWindow`、`EqualRect`、`GetWindowRect`、`SetForegroundWindow`、`wsprintfA`、`IsWindow`、`DestroyMenu`、`IsChild`、`ReleaseDC`、`IsRectEmpty`、`FillRect`、`GetDC`、`SetCursor`、`LoadCursorA`、`SetCursorPos`、`SetActiveWindow`、`GetSysColor`、`SetWindowLongA`、`GetWindowLongA`、`RedrawWindow`、`EnableWindow`、`IsWindowVisible`、`OffsetRect`、`PtInRect`、`DestroyIcon`、`IntersectRect`、`InflateRect`、`SetRect`、`SetScrollPos`、`SetScrollRange`、`GetScrollRange`、`SetCapture`、`LoadIconA`、`TranslateMessage`、`DrawFrameControl`、`DrawEdge`、`DrawFocusRect`、`WindowFromPoint`、`GetMessageA`、`DispatchMessageA`、`SetRectEmpty`、`RegisterClipboardFormatA`、`CreateIconFromResourceEx`、`CreateIconFromResource`、`DrawIconEx`、`CreatePopupMenu`、`AppendMenuA`、`ModifyMenuA`、`CreateMenu`、`CreateAcceleratorTableA`、`GetDlgCtrlID`、`GetSubMenu`、`EnableMenuItem`、`ClientToScreen`、`EnumDisplaySettingsA`、`LoadImageA`、`SystemParametersInfoA`、`ShowWindow`、`IsWindowEnabled`、`TranslateAcceleratorA`、`GetKeyState`、`CopyAcceleratorTableA`、`PostQuitMessage`、`IsZoomed`、`GetClassInfoA`、`DefWindowProcA`、`GetMenu`、`SetMenu`、`PeekMessageA`、`IsIconic`、`GetWindowTextA`、`GetWindowTextLengthA`、`CharUpperA`、`GetWindowDC`、`BeginPaint`、`EndPaint`、`TabbedTextOutA`、`DrawTextA`、`GrayStringA`、`GetDlgItem`、`DestroyWindow`、`CreateDialogIndirectParamA`、`EndDialog`、`GetNextDlgTabItem`、`GetWindowPlacement`、`RegisterWindowMessageA`、`GetForegroundWindow`、`GetLastActivePopup`、`GetMessageTime`、`RemovePropA`、`CallWindowProcA`、`GetPropA`、`UnhookWindowsHookEx`、`SetPropA`、`GetClassLongA`、`CallNextHookEx`、`SetWindowsHookExA`、`CreateWindowExA`、`GetMenuItemID`、`GetMenuItemCount`、`RegisterClassA`、`GetScrollPos`、`AdjustWindowRectEx`、`MapWindowPoints`、`SendDlgItemMessageA`、`ScrollWindowEx`、`IsDialogMessageA`、`SetWindowTextA`、`MoveWindow`、`CheckMenuItem`、`SetMenuItemBitmaps`、`GetMenuState`、`GetMenuCheckMarkDimensions`、`GetClassNameA`、`GetDesktopWindow`、`UnregisterClassA`、`LoadStringA`、`GetSysColorBrush`、`SetFocus`、`GetActiveWindow`、`GetWindow`、`DestroyAcceleratorTable`、`SetWindowRgn`、`GetMessagePos`、`ScreenToClient`、`ChildWindowFromPointEx`、`CopyRect`、`LoadBitmapA`、`WinHelpA`、`KillTimer`、`SetTimer`、`ReleaseCapture`、`GetCapture` |
| GDI32.dll | 82 | `GetClipRgn`、`CreatePolygonRgn`、`SelectClipRgn`、`DeleteObject`、`CreateDIBitmap`、`GetSystemPaletteEntries`、`CreatePalette`、`StretchBlt`、`SelectPalette`、`RealizePalette`、`GetDIBits`、`GetWindowExtEx`、`GetViewportOrgEx`、`GetWindowOrgEx`、`BeginPath`、`EndPath`、`PathToRegion`、`CreateEllipticRgn`、`CreateRoundRectRgn`、`GetTextColor`、`GetBkMode`、`GetBkColor`、`GetROP2`、`GetStretchBltMode`、`GetPolyFillMode`、`CreateCompatibleBitmap`、`CreateDCA`、`CreateBitmap`、`SelectObject`、`GetObjectA`、`CreatePen`、`SetStretchBltMode`、`CombineRgn`、`CreateRectRgn`、`FillRgn`、`CreateSolidBrush`、`GetStockObject`、`CreateFontIndirectA`、`EndPage`、`EndDoc`、`DeleteDC`、`StartDocA`、`StartPage`、`BitBlt`、`CreateCompatibleDC`、`Ellipse`、`Rectangle`、`LPtoDP`、`DPtoLP`、`GetCurrentObject`、`RoundRect`、`GetTextExtentPoint32A`、`GetDeviceCaps`、`SaveDC`、`RestoreDC`、`SetBkMode`、`SetPolyFillMode`、`SetROP2`、`SetTextColor`、`SetMapMode`、`SetViewportOrgEx`、`OffsetViewportOrgEx`、`SetViewportExtEx`、`ScaleViewportExtEx`、`SetWindowOrgEx`、`SetWindowExtEx`、`ScaleWindowExtEx`、`GetClipBox`、`ExcludeClipRect`、`MoveToEx`、`LineTo`、`CreateRectRgnIndirect`、`SetBkColor`、`PatBlt`、`GetTextMetricsA`、`Escape`、`ExtTextOutA`、`TextOutA`、`RectVisible`、`PtVisible`、`GetViewportExtEx`、`ExtSelectClipRgn` |
| WINMM.dll | 17 | `midiStreamRestart`、`midiStreamClose`、`midiOutReset`、`midiStreamStop`、`midiStreamOut`、`midiOutPrepareHeader`、`midiStreamProperty`、`midiStreamOpen`、`midiOutUnprepareHeader`、`waveOutOpen`、`waveOutGetNumDevs`、`waveOutClose`、`waveOutReset`、`waveOutPause`、`waveOutWrite`、`waveOutPrepareHeader`、`waveOutUnprepareHeader` |
| WINSPOOL.DRV | 3 | `ClosePrinter`、`DocumentPropertiesA`、`OpenPrinterA` |
| ADVAPI32.dll | 5 | `RegCloseKey`、`RegOpenKeyExA`、`RegSetValueExA`、`RegQueryValueA`、`RegCreateKeyExA` |
| SHELL32.dll | 2 | `Shell_NotifyIconA`、`ShellExecuteA` |
| ole32.dll | 3 | `OleInitialize`、`OleUninitialize`、`CLSIDFromString` |
| OLEAUT32.dll | 3 | `#186`、`#163`、`#161` |
| COMCTL32.dll | 2 | `ImageList_Destroy`、`#17` |
| WS2_32.dll | 9 | `#17`、`#10`、`#16`、`#5`、`#1`、`#101`、`#3`、`#12`、`#116` |
| comdlg32.dll | 4 | `GetFileTitleA`、`GetSaveFileNameA`、`GetOpenFileNameA`、`ChooseColorA` |

总计 411 个导入条目。

### build/ui-final/bin/7za.exe

| DLL | 条目数 | 名称/ordinal（按导入表顺序） |
| --- | ---: | --- |
| OLEAUT32.dll | 6 | `#2`、`#4`、`#9`、`#10`、`#6`、`#7` |
| USER32.dll | 2 | `CharPrevExA`、`CharUpperW` |
| ADVAPI32.dll | 8 | `LookupPrivilegeValueW`、`GetFileSecurityW`、`SetFileSecurityW`、`RegQueryValueExW`、`RegOpenKeyExW`、`OpenProcessToken`、`AdjustTokenPrivileges`、`RegCloseKey` |
| KERNEL32.dll | 139 | `GetEnvironmentStringsW`、`FreeEnvironmentStringsW`、`SetEnvironmentVariableW`、`GetProcessHeap`、`GetStringTypeW`、`ReadConsoleW`、`HeapSize`、`WriteConsoleW`、`MapViewOfFile`、`GetLastError`、`MultiByteToWideChar`、`WideCharToMultiByte`、`FreeLibrary`、`GetModuleFileNameW`、`LoadLibraryExW`、`LoadLibraryW`、`LocalFree`、`FormatMessageW`、`SetCurrentDirectoryW`、`GetCurrentDirectoryW`、`CreateDirectoryW`、`CreateFileW`、`DeleteFileW`、`RemoveDirectoryW`、`SetFileAttributesW`、`SetFileTime`、`GetTempPathW`、`CloseHandle`、`SetLastError`、`GetCurrentProcessId`、`GetCurrentThreadId`、`GetTickCount`、`MoveFileW`、`MoveFileWithProgressW`、`CreateHardLinkW`、`GetStdHandle`、`FindClose`、`FindFirstFileW`、`FindNextFileW`、`GetFileAttributesW`、`GetFileInformationByHandle`、`GetLogicalDriveStringsW`、`GetModuleHandleA`、`GetProcAddress`、`GetFileSize`、`ReadFile`、`SetEndOfFile`、`SetFilePointer`、`WriteFile`、`DeviceIoControl`、`GetDiskFreeSpaceW`、`GetDiskFreeSpaceExW`、`GetCurrentProcess`、`GetModuleHandleW`、`CompareFileTime`、`FileTimeToLocalFileTime`、`FileTimeToSystemTime`、`GetSystemInfo`、`GlobalMemoryStatus`、`GetProcessAffinityMask`、`IsProcessorFeaturePresent`、`GetSystemTimeAsFileTime`、`FileTimeToDosDateTime`、`DosDateTimeToFileTime`、`EnterCriticalSection`、`LeaveCriticalSection`、`WaitForMultipleObjects`、`OpenEventW`、`OpenFileMappingW`、`DecodePointer`、`UnmapViewOfFile`、`SetProcessAffinityMask`、`GetConsoleMode`、`QueryPerformanceCounter`、`QueryPerformanceFrequency`、`DeleteCriticalSection`、`GetProcessTimes`、`SetConsoleCtrlHandler`、`GetCommandLineW`、`SetFileApisToOEM`、`GetConsoleScreenBufferInfo`、`GetVersionExW`、`SetConsoleMode`、`LocalFileTimeToFileTime`、`GetOEMCP`、`VirtualAlloc`、`VirtualFree`、`GetVersion`、`InitializeCriticalSection`、`SetEvent`、`ResetEvent`、`ReleaseSemaphore`、`WaitForSingleObject`、`CreateEventW`、`CreateSemaphoreW`、`ResumeThread`、`SetThreadAffinityMask`、`IsDebuggerPresent`、`UnhandledExceptionFilter`、`SetUnhandledExceptionFilter`、`GetStartupInfoW`、`InitializeSListHead`、`TerminateProcess`、`GetCPInfo`、`RaiseException`、`RtlUnwind`、`EncodePointer`、`VirtualQuery`、`InitializeCriticalSectionAndSpinCount`、`TlsAlloc`、`TlsGetValue`、`TlsSetValue`、`TlsFree`、`SetStdHandle`、`GetFileType`、`CreateThread`、`ExitThread`、`FreeLibraryAndExitThread`、`GetModuleHandleExW`、`ExitProcess`、`GetCommandLineA`、`HeapAlloc`、`HeapFree`、`FlsAlloc`、`FlsGetValue`、`FlsSetValue`、`FlsFree`、`InitializeCriticalSectionEx`、`VirtualProtect`、`CompareStringW`、`LCMapStringW`、`FlushFileBuffers`、`GetConsoleOutputCP`、`GetFileSizeEx`、`SetFilePointerEx`、`HeapReAlloc`、`FindFirstFileExW`、`IsValidCodePage`、`GetACP` |

总计 155 个导入条目。

### build/ui-final/bin/cabarc.exe

| DLL | 条目数 | 名称/ordinal（按导入表顺序） |
| --- | ---: | --- |
| KERNEL32.dll | 64 | `HeapDestroy`、`FileTimeToLocalFileTime`、`CloseHandle`、`GetLastError`、`GetFileInformationByHandle`、`CreateFileA`、`SetFileAttributesA`、`SetFileTime`、`LocalFileTimeToFileTime`、`DosDateTimeToFileTime`、`GetFileAttributesA`、`CreateDirectoryA`、`FindClose`、`FindNextFileA`、`FindFirstFileA`、`DeleteFileA`、`LocalAlloc`、`LocalFree`、`ReadFile`、`WriteFile`、`SetFilePointer`、`ExitProcess`、`TerminateProcess`、`GetCurrentProcess`、`HeapFree`、`HeapAlloc`、`GetCommandLineA`、`GetVersion`、`MultiByteToWideChar`、`LCMapStringA`、`WideCharToMultiByte`、`LCMapStringW`、`GetStringTypeA`、`GetStringTypeW`、`FileTimeToDosDateTime`、`HeapCreate`、`VirtualFree`、`VirtualAlloc`、`RtlUnwind`、`UnhandledExceptionFilter`、`GetModuleFileNameA`、`FreeEnvironmentStringsA`、`GetEnvironmentStrings`、`FreeEnvironmentStringsW`、`GetEnvironmentStringsW`、`GetCPInfo`、`GetACP`、`GetOEMCP`、`SetHandleCount`、`GetFileType`、`GetStdHandle`、`GetStartupInfoA`、`SetStdHandle`、`FlushFileBuffers`、`GetProcAddress`、`LoadLibraryA`、`CompareStringA`、`CompareStringW`、`SetEnvironmentVariableA`、`SetEndOfFile`、`HeapReAlloc`、`SetConsoleMode`、`ReadConsoleInputA`、`GetConsoleMode` |

总计 64 个导入条目。

## 附录 B：只读方法与复核入口

本轮使用git status/ls-files/rev-parse、rg/源码带行号读取、Python -B内存PE解析及Pillow BytesIO。未运行会写JSON的audit_product_pe.py main、会写测试目录的四个run脚本/证书脚本/GUI脚本、会编译/删除旧DLL的build.cmd，也没有创建临时脚本、图像或压缩资源。PE解析依据DOS头e_lfanew、PE32 optional header、section RVA映射、普通/延迟导入目录、COFF Characteristics与资源目录；不是通过LoadLibrary执行样本。

未来可用dumpbin /headers与/imports复核第5节/附录A，但应指向ui-final/bin或新的唯一构建目录，不默认指向win32。九项资源表的payload文件名本身是SHA-256，和PE RCDATA逐项比对；BMP/PNG/ICO格式来自魔数与解码，不按.bin后缀猜测。

### 关键证据文件索引

| 主题 | 入口 |
| --- | --- |
| 正式编译与模块 | build.cmd:20–60 |
| 声明/布局依赖 | src/ReplicaUi.hpp:30–81,95–96；src/ReplicaUi.cpp:41–43,287–364；ProductLayout.cpp；GalleryWorkbench.cpp |
| 图片解码/设备资源 | src/ReplicaUi.cpp:719–919,1032–1162 |
| 调度/结果处理 | src/ProductUi.cpp:397–420,616–650,864–903,1267–1293；src/TaskRunner.cpp:11–75 |
| 后台冷切换/缓存/导出 | src/ProductBackend.cpp:367–433,514–574,621–635,872–886,1032–1108 |
| 库ABI/读图容量 | src/LibraryApi.h:11–29；src/Library.cpp:49–81,136–147；src/GalleryImage.hpp:9–21 |
| 版本/DPI/资源 | Version.h；resources/app.manifest:3–12；product-assets.rc:2–10 |
| 当前历史基准 | build/ui-final/preview-test.log:9–21；tools/preview_benchmark.cpp:140–182,191–236 |
| 既有交付说明 | docs/ui-review-20261128/README.md:170–225 |

所有清理、模块拆分、预算阈值、PMv2和资源合并均为后续建议。本轮没有“修复完成”的结论，也没有Git提交。
