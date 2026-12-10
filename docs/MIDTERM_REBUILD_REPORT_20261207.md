# StoutWall 中期重制报告

工程与验收更新：2026-12-08；部署完成：2026-12-09；初稿：2026-12-07。产品：胖哥每日壁纸 / StoutWall。内部版本：**1.1.9.2611B**；PE 数值版本：**1.1.9.2611**。

## 1. 当前成果

重制版已建立 C++17 业务层、Direct2D 1.0 / DirectWrite 1.0 界面和可重复的隔离回归链。日常运行使用普通用户权限，配置与运行数据存于用户目录。当前具备每日一图、壁纸库轮播、收藏轮播、五尺寸入库与导出、Windows 主题包导出、图库管理、托盘驻留等主要业务。

12 月 7 日补齐 **HKCU Run 开机自启、`-q` 静默启动和同一数据目录的重复启动保护**，修正退出状态与性能日志并发。12 月 8 日补齐已有图库切换、复制校验后迁移、7z 打包和默认图库盘符选择，工作台使用独立任务栏入口；同时收紧托盘信息区、自动折行，并将壁纸描述字号调为 12 DIP。长期测试产物更新至 `C:\StoutWall_R\`，保留用户目前已生成的配置、图片和缓存。

工程继续保持 **x86、静态 CRT、PE 子系统 6.01、Windows 7 SP1 兼容目标**。数据库兼容层 `gallery.dll`、DDT/EDT 格式和旧业务图片保留；界面、网络、配置、调度、主题参数生成和系统壁纸适配已由 C++ 实现。

正文说明实现与证据，已知问题及环境验证边界列在第 10 节。第 9 节分别记录 12 月 7 日和 12 月 8 日的验收；性能历史数据保留原测量日期和样本口径。

## 2. 重制过程与阶段产物

| 阶段 | 已完成工作 | 可核查材料 |
|---|---|---|
| 原始工程整理与业务基线 | 整理易语言解包目录、窗口事件、DLL 接口和资源；区分正式版 V1.0.7.2511 与未完成的 1.1.0 分支；记录旧版窗口、即时设置、模式、入库、确认链与托盘行为 | `docs/PORTING_NOTES.md`；`docs/ux-handoff-20261128/original/`；上级目录 `src/` 旧源码 |
| C++ 过渡实现 | 建立 Network / Platform / Library 接口、ProductBackend 业务门面、单工作线程和集成测试；接通既有图库；保留五尺寸和主题导出 | `src/Network.*`、`Platform.*`、`Library.*`、`ProductBackend.*`、`TaskRunner.*`；`docs/ACCEPTANCE.md` |
| 本机业务回归 | 修复 UHD 收藏主题导出、Unicode 主题名、同名保护、非法参数、迁移回滚、短暂文件占用重试、空集合和退出取消；完成真实五分钟隔离轮播 | `docs/LOCAL_ACCEPTANCE.md`；`docs/NETWORK_ACCEPTANCE.md` |
| 预览与工程审计 | 4K 界面使用 1080p 显示源；区分原图应用与显示解码；建立预览基准，审查死文件、DPI、设备资源、内存、导入表和资源体积 | `docs/PERFORMANCE_20261126.md`；`docs/TECH_AUDIT_PRE_UI_REDESIGN_261129.md` |
| 2026-11-29 路线 B 落地 | 自绘标题栏、三页主窗、三栏独立工作台、主题/位置/iOS/确认模态、D2D 浮层与查看器；清理历史复刻线；压缩资源并嵌入 Fluent 图标 | `src/ui/`；`docs/ui-redesign-20261129/README.md` |
| 2026-12-01 界面与性能修整 | 按反馈统一图文按钮内容居中、紧凑菜单、五尺寸选项、竖图预览、旧版 18 色名称、每日模式隐藏上一/下一张、空心播放图标、模式说明和托盘子菜单；增加缓存与性能取证 | `docs/ui-refinement-20261201/README.md`；相应测试工具 |
| 2026-12-07 交接单 A/B/C | A/B 调整设置、模态、图卡与托盘细节；启动分两段、扫完即缓存、空闲关库、延迟两段预取；C 输出独立只读深查报告 | `docs/midterm-20261207/history/ACCEPTANCE_AND_PERFORMANCE.md`、`FULL_AUDIT_REPORT_ONLY.md`；原件来自 `build/handoff-20261207/reports/` |
| 本轮开机启动与中期检查 | 普通权限评估；HKCU Run 真实登记/查询/删除封装；`-q` 路由与单实例联动；退出状态修复；最终构建、业务/主题/启动/UI/PE 回归；干净部署 | 本报告；`docs/midterm-20261207/evidence/`；`tools/startup_*` |
| 2026-12-08 图库与界面收尾 | 分开选择已有库与迁移现有库；异步检查完整资源；提交后按选择清理旧库；7z 最高压缩；默认固定盘；工作台独立任务栏；按钮、徽标、尺寸文案及托盘排版 | 本报告第 9.1 节；`docs/midterm-20261208/evidence/` |

前述界面交付中的 HTML、PDF、ZIP 作为历史审阅产物留在本机。本轮交付以 Markdown 中期报告、源代码和测试二进制为主。

## 3. 当前架构与模块职责

```text
ProductUi / wWinMain
  ├─ ProductOptions：参数、用户目录、测试隔离
  ├─ SingleInstance：目录独占锁、已有窗口激活
  └─ ui::Application
       ├─ UiTheme / RenderServices / UiPrimitives / UiPopup
       ├─ MainWindow / WorkbenchWindow / ViewerWindow / ModalDialog
       └─ TaskRunner：UI 消息投递、串行工作线程、取消
            └─ ProductBackend：三模式、当前项、图库、导出与调度状态
                 ├─ Network：WinHTTP / 元数据 / 图片下载校验
                 ├─ Platform：配置 / 桌面壁纸 / 归档 / 主题 / 进程
                 ├─ StartupRegistration：HKCU Run
                 └─ Library：Unicode 接口 / 串行图库兼容包装
                      └─ gallery.dll → DDT / EDT
```

| 模块 | 实现与职责 | 关键源码 |
|---|---|---|
| 产品入口 | 初始化 DPI 与 STA COM，解析参数，启动 Application，启动失败给中文提示 | `src/ProductUi.cpp:16`；`src/ui/ProductOptions.cpp:9` |
| UI 应用绑定 | UI 保存快照；操作交给 TaskRunner；Frame 在工作线程解码，Done 在 UI 线程绑定结果；管理托盘、模态、异步缩略图和退出 | `src/ui/UiApp.cpp:39`、`:49`、`:64`、`:79` |
| 业务状态机 | 所有图库操作由同一工作线程执行；维护当前壁纸、选中项、模式、暂停、随机序列、间隔和持久化 | `src/ProductBackend.cpp:344`、`:719`、`:820`、`:960` |
| 工作队列 | 普通队列优先于按到期时间排列的低优先队列；停止时设置取消事件，清空待运行任务，join 工作线程并回收消息载荷 | `src/TaskRunner.cpp:32`、`:77`、`:86`、`:95` |
| 网络 | WinHTTP 异步回调、有界总超时、取消事件、TLS 1.2、HTTPS 图片、响应大小上限、JPEG 和目标尺寸检查、临时文件替换 | `src/Network.cpp:110`、`:123`、`:146`、`:201` |
| 图库包装 | 加载固定 runtime 中的 gallery.dll，解析导出函数，ANSI/Unicode 转换，查询/收藏/导入/删除/导出，迁移与错误处理 | `src/Library.cpp:67`、`:70`；`src/Library.hpp` |
| 平台 | 用户级配置原子写、Windows 壁纸接口、归档子进程与主题生成、取消/退出码/输出检查 | `src/Platform.cpp:57`、`:188`、`:192`、`:225` |
| 渲染资源 | Application 级复用 D2D / DWrite / WIC 工厂；WIC 先缩放后转换 PBGRA；图标按状态实时着色 | `src/ui/UiIcons.cpp:6`、`:18`、`:43` |
| 窗口基座 | 固定 DIP、自绘细标题栏、命中/焦点/键盘/滚动、DPI 动态探测、D2D 目标创建和丢失重建 | `src/ui/UiWindowBase.cpp:9`、`:22`、`:78`、`:108` |

12 月 8 日源码盘点为 **48 个产品 C++ 源/头文件、5,040 行**（含隔离测试驱动）。ProductUi 已缩成入口适配；ProductBackend 为 76,898 字节 / 1,368 行，仍是下一轮职责拆分的主要对象。UI 的一些函数采用长行布局，行数少不能直接代表复杂度低。

### 3.1 界面结构与交互

| 窗口 | 结构与能力 |
|---|---|
| 主窗 560×620 DIP | 当前壁纸 / 设置 / 关于；首页显示已应用壁纸；日期、title、description、作者、规格、收藏、版权链接、刷新/重置、保存和运行模式；每日模式隐藏上下张 |
| 设置页 | 即时生效；三模式说明；三来源与连通测试；五尺寸；自动保存、间隔、乱序；浅深/系统外观、系统强调色；自启、图库位置、快捷指令、退出 |
| 关于页 | 旧花形图标、版本与作者、帮助/反馈/Bing、反馈邮箱 `main@ybjun.com`、公众号入口 |
| 工作台 1040×660 DIP | 独立任务栏窗口；全部/收藏、两列虚拟图卡、独立预览尺寸、详情、等宽的设为壁纸/收藏按钮、两步删除、带尺寸的原图导出、主题导出、位置/迁移、打包与清空收藏 |
| 主题模态 540×540 DIP | 全库/收藏、两种主题格式、尺寸、轮播间隔、填充方式、18 色、相关复选项、主题名、保存位置和浏览、进度/结果 |
| 位置 / iOS / 确认 | 位置/迁移 480×390，含选择新库与迁移现有库两页；快捷指令 480×390；两步删除/清空收藏、未入库收藏确认、空集合、离线、首启、首关、退出等统一模态 |
| 查看器 | 按触发窗口所在显示器全屏；适应/居中/平铺/拉伸；悬浮控件静止淡隐；Esc、双击及关闭入口 |
| 托盘 | 标题/说明/作者自动折行，菜单最大 320 DIP；描述 12 DIP，信息末行到分割线约 9 DIP；条件上下张、暂停、收藏、保存、刷新；运行模式子菜单、打开主窗与退出 |

核心控件统一使用 D2D / DWrite。原生子窗口只用于图库路径、主题名称、保存位置三处单行 Edit；文件选择沿用系统对话框。图标为 33 张内嵌 64×64 白 Alpha PNG，通过 FillOpacityMask 着色。九项旧业务图片保持像素等价，`assets.dll` 为 **285,696 字节（279 KiB）**，早期资源 DLL 为 4,818,432 字节。

最新用户反馈要求已覆盖桌面尺寸、工作台预览及主题导出的 `1080×1920` 选项。横屏图卡保持固定几何，竖图在固定预览框中等比显示。停用的合集站、七日壁纸、主题手动选图和旧主题“测试阶段”提示继续排除。

## 4. 易语言复用边界与 C++ 重写范围

### 4.1 仍复用的运行组件、格式与资源

| 保留项 | 实际作用 | 当前 C++ 如何衔接 |
|---|---|---|
| **gallery.dll** | 旧版易语言图库兼容层，实际处理 DDT/EDT 记录、图片与收藏标记；保留 x86 / stdcall / ANSI 接口 | Library 通过 LoadLibraryExW/GetProcAddress 调用 `Gallery_Open/Close/Count/GetDate/GetField/GetFavorite/GetImage/SetFavorite/ExportImage/Import/Delete/Check/CleanupOrphan` 等函数；C++ 负责串行生命周期、文本转换、错误与缓冲容量校验 |
| **DDT / EDT** | 原图库数据格式、基础库与主题模板 | 不改变格式；首次安装从基础包释放库，导出及迁移通过包装层完成 |
| **GalleryBase.EDT** | 首次运行的基础图库资产，62,590,577 字节 | 从安装目录读取，用 7za 解压到用户图库；不写安装目录中的基础包 |
| **ForTheme.EDT** | 主题描述的原始模板，18,880 字节 | 复制到用户临时目录后解包，C++ 填写主题参数，再以 CABARC 打包 |
| **cabarc.exe** | CAB 格式主题包打包工具，114,688 字节 | C++ 启动子进程，检查退出码和成品；内部描述文件固定英文名 `main.theme` |
| 旧花形图标、二维码等 | 业务识别和跨端入口资产 | 无损重压缩后编入 assets.dll；不依赖旧 EXUI 渲染控件 |

`gallery.dll` 为 **815,104 字节**，SHA-256：`AF9AAF5A5B2770632EAA7BAA8D65CB02C773EDB057BB694CF6E7960370F6BEF4`。构建后依赖哈希与仓库原件核对一致。更完整的固定依赖来源和校验值见 `dependencies/README.md`。

运行重制版无需安装易语言 IDE。图库内部仍由 gallery.dll 执行；“静态编译”具体指 C++ 模块和 CRT 静态链接，分发依赖见第 11 节。

### 4.2 已由 C++ 重写的逻辑

| 功能 | 当前实现 | 与旧版的关系 |
|---|---|---|
| 全部产品窗口与控件 | Win32 窗口消息 + D2D 1.0 / DWrite 1.0，独立主题/控件/浮层/视图模块 | 已替换旧 EXUI/易语言窗口代码；旧截图和 XML 用作业务基线 |
| 应用状态与事件编排 | ProductBackend 请求/快照；Application 只绑定状态；TaskRunner 串行执行并回传结果 | 保留三模式和主要业务约束，执行组织重写 |
| 下载与错误处理 | WinHTTP、总截止时间、取消、格式/尺寸检查、临时文件替换；五尺寸下载后串行入库 | 替换旧网络和下载调用；图库导入仍通过兼容层 |
| 配置与目录 | Unicode 界面；UTF-8 BOM 配置、原子替换；外观独立 Interface.ini；LocalAppData 数据根 | 替换旧配置/写入组织，保留主要配置含义 |
| 桌面应用 | 能力探测后使用 IDesktopWallpaper::SetWallpaper；不可用时 SPI_SETDESKWALLPAPER | 替换写 windir 的旧模块；保持一套应用内调度器 |
| 主题参数及校验 | C++ 生成格式、轮播、颜色、深浅/透明参数；临时模板转 UTF-16LE BOM；固定 main.theme；保护同名成品 | 保留主题格式与参数语义，修复中文/混合 Unicode 名称和旧 UHD 原图尺寸问题 |
| 图库索引缓存 | 文件指纹、缓存校验、扫描后关闭图库再落缓存；失败或失效时重新读取兼容层 | C++ 新增的性能层 |
| 图片缓存与预览 | 原图 JPEG 缓存、磁盘缓存、1080p 显示源、WIC 缩放、图卡 LRU、代际丢弃 | C++ 新增，原图应用/导出继续使用原始字节 |
| 删除/收藏/迁移保护 | UI 两步确认；后端图库数量约束、收藏状态提交后更新、失败保留状态、迁移冲突/锁定回滚 | 保留业务边界，明确动词替代旧反向“点否执行”语义 |
| 自启与重复启动 | HKCU Run、-q、用户数据目录独占文件锁与窗口激活消息 | 本轮替换旧 Run.exe 和分系统任务计划/HKLM 方案 |

### 4.3 保留业务语义、后续可优化的算法

1. **随机轮播**：由 C++ 生成有放回随机序列并避免相邻重复，收藏模式强制随机；当前实现不保证一轮遍历每张一次。实现见 `src/SequenceRandom.hpp` 和 `ProductBackend::BuildSequence/Step`。
2. **每日更新**：由父调度维护一次性 daily 计划；Platform 的 `SWP_GetChangeInterval` 对 daily 始终返回 0，失败时由父层安排 60 秒重试；暂停状态阻断 Tick。手动刷新可主动取图。
3. **图库数量与确认**：图库至少保留两张；删除与清空收藏均先经过两步确认；清空收藏只去标记，收藏模式空后回到图库模式。
4. **主题编码**：当前代码对临时主题描述使用 UTF-16LE BOM，并保留英文内部文件名。Unicode 回归已读回验证，旧版曾遇到的 ANSI/中文文件名经验按历史背景保留。

## 5. 普通权限评估与开机启动实现

### 5.1 权限结论

**重制版日常运行不需要管理员身份。**

| 权限相关操作 | 现有行为与证据 |
|---|---|
| 程序令牌 | `resources/app.manifest` 声明 `requestedExecutionLevel=asInvoker`，没有自动 runas 路由 |
| 日常数据 | `%LOCALAPPDATA%\StoutWall` 存 Base64 cfg、明文 Interface.ini、work、当前 JPG 和缓存。启动时在新根实例锁后安全复制迁移旧 `%LOCALAPPDATA%\StoutWallReBuild2`；已有外置图库路径保留，默认图库为 `dataRoot\Gallery` |
| 安装目录 | 读取程序、图库 DLL、资源 DLL、基础包和归档工具；用户数据写入独立目录 |
| 桌面壁纸 | `src/Platform.cpp:192` 使用当前用户的 Windows 壁纸接口，不写 `%windir%` |
| 开机启动 | 新增 StartupRegistration 只写 HKCU Run 的本产品命名值 |
| 导出与迁移 | 写用户选择的目标；不可写目标返回错误。选择受保护目录不会触发隐式提权 |

本轮真实 Win32 自启测试取得 **未提权令牌**，随后在一次性 HKCU 测试键完成真实注册表操作。asInvoker 会继承启动者令牌；长期使用直接正常启动即可。

### 5.2 HKCU Run 与 UI 一致性

```text
键：HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run
值名：StoutWallReBuild2
类型：REG_SZ
数据："C:\StoutWall_R\StoutWall.exe" -q
```

| 情况 | 实现行为 | 代码 |
|---|---|---|
| 开启 | 验证绝对路径、可执行文件存在、引号/换行和 Run 命令长度；写入后读取核对，成功再更新 UI | `src/StartupRegistration.cpp::Command/Set/Read`；`src/ProductBackend.cpp:1062` |
| 关闭 | 只删除 `StoutWallReBuild2` 值；缺失时幂等成功；保留同键其他程序 | 同上 `Set(false)` |
| 启动读取 | 以当前注册表命令为准；旧 INI 的 AutoRun=1 不会自动创建真实自启 | `ProductBackend.cpp:333`、`:886` |
| 外部更改 | 主窗重新激活时排队刷新注册状态 | `src/ui/UiApp.cpp:109`、`:114` |
| 其他安装路径 | 标记“其他位置”；用户显式开启后写当前安装路径，正常启动不擅自重登记 | `StartupState::otherCommand`；`MainWindow.cpp:60` |
| 读写失败 | 读取错误禁用开关并显示简短提示；写失败保留此前快照并报告失败 | `MainWindow.cpp` 自启行；`UiApp.cpp::ActionError` |
| 隔离测试 | `--test-mode` / `--ui-test` 的开关只写隔离配置，不访问正式 Run | `ProductBackend.cpp:334`、`:1064` |

开关显示的是本产品 Run 命令的登记状态。Windows 策略和任务管理器的“启动应用”禁用状态可另行阻止登录启动；本程序不写 StartupApproved、不绕过系统禁用。Run 在**当前用户登录后**触发，Windows 可以延迟调度。程序移动路径后，重新显式开启开关可更新登记路径。

官方依据：Microsoft Learn 的 Run/RunOnce registry keys 和 Application manifests 文档。本轮保留了相应原文取证；文档地址分别为 `https://learn.microsoft.com/en-us/windows/win32/setupapi/run-and-runonce-registry-keys`、`https://learn.microsoft.com/en-us/windows/win32/sbscs/application-manifests`。

### 5.3 -q 与重复启动

| 场景 | 行为 |
|---|---|
| 第一次无参数启动 | 正常显示主窗，初始化数据与托盘；首次提示自启、首次关闭说明托盘驻留 |
| 第一次 `-q` | 完成同一后端初始化，仅显示托盘；托盘添加失败时显示主窗，保留可操作入口 |
| 已运行，再次 `-q` | 新进程在工厂和后端创建前退出，不显示主窗 |
| 已运行，再次手动启动 | 新进程向原窗口投递注册消息，恢复已有主窗；有模态时一并显示模态 |
| 同目录并发启动 | `instance.lock` 使用 share=0 的 CreateFile 独占句柄；只有持锁实例能继续初始化 |
| 退出后重启 | 关闭锁句柄后允许新实例；残留空锁文件不代表仍有锁 |
| 不同隔离数据根 | 各自独立锁，允许测试实例并存 |

参数解析见 `src/ui/ProductOptions.cpp:28`；单实例在 `UiApp.cpp:52` 接入，具体实现见 `src/ui/SingleInstance.hpp`。锁文件位于用户数据根，程序目录可保持只读。

### 5.4 旧版任务计划检查

旧源码的任务名为 `StoutWallAutoRun`，启动器为 `StoutWallRun.exe`；旧 Win7 分支写 HKLM Run。当前用 Task Scheduler COM 递归扫描所有可访问文件夹及隐藏任务，按任务名和 XML 匹配 `StoutWall|胖哥每日壁纸`。

**2026-12-07 扫描 231 项任务，匹配 0 项，因此无需删除。** 指定任务的 schtasks 查询也返回不存在。新产品正式 HKCU Run 值在交付前只读检查为缺失；回归没有开启真实自启。证据见 `evidence/legacy-task-audit.json`、`evidence/product-run-state.txt`。

### 5.5 对照旧版启动事件

逐项对照上级目录 `src/窗口程序集_启动窗口.txt` 的 `__启动窗口_创建完毕`，当前对应关系如下。

| 旧版启动行为 | 当前重制版 | 核查位置 |
|---|---|---|
| 检查管理员权限，不满足即退出 | asInvoker 普通权限运行；写入用户可写位置 | `resources/app.manifest`、`UiSupport.cpp` |
| 全局标识禁止重复运行 | 同一数据根文件锁；手动重复唤回，重复 -q 安静退出 | `SingleInstance.hpp`、`UiApp.cpp` |
| 禁用系统 DPI 缩放 | D2D/DWrite 固定 DIP，跟随实际窗口 DPI 重建 | `UiWindowBase.cpp` |
| 初始化五尺寸与更换频率 | 继续保留五尺寸及原频率选项 | `UiSupport.cpp`、`ProductBackend.cpp` |
| 程序目录存配置与当前 JPG，初始化图库 | 配置、当前图与缓存进入 LocalAppData；图库按现有配置或固定盘默认策略 | `ProductOptions.cpp`、`ProductBackend::InitializeImmediate` |
| 缺少首启图片时写入硬编码的 20230809 元数据 | 后端处理当前图读取、记录回退和当日下载；基础库提供离线记录 | `ProductBackend::CompleteInitialization` |
| 首启询问自启，按系统版本写 HKLM 或最高权限任务计划，依赖 Run.exe | 统一用户级 HKCU Run，直接启动 StoutWall.exe -q；以真实登记值回显 | `StartupRegistration.cpp`、`UiApp.cpp` |
| 应用当前图、自动入库，再按 -q 隐藏窗口 | 参数提前解析，quiet 控制窗口显示；应用与入库交给后端初始化及串行任务 | `ProductOptions.cpp`、`UiApp.cpp`、`ProductBackend.cpp` |

旧版七日壁纸和主题手选并无完整业务实现，继续按既定范围排除。`PORTING_NOTES.md` 的早期路径、自启和壁纸接口约束作为历史记录保留，当前行为以源码、本报告及后续用户定版要求为准。

## 6. 本轮中期检查与修复

| 检查点 | 发现与处理 | 验证 |
|---|---|---|
| 跨线程退出状态 | 工作线程读取 UI 写入的 closing 原为普通 bool；改为 `std::atomic<bool>` | `src/ui/UiApp.hpp`；完整构建及退出场景 |
| 退出任务提交失败 | 原路径可能一直停在 closing/busy；提交返回 0 时恢复可交互状态并提示重试 | `UiApp.cpp::Exit`；静态路径复核，正常退出回归 |
| 性能日志并发追加 | Record 新增静态 mutex，将本进程各线程的完整记录串行写入 | `src/PerformanceTrace.hpp`；基准日志产出 |
| 自启写失败与旁路影响 | 一次性测试键施加拒写 ACL，验证失败保留原值；关闭不影响哨兵值 | `tools/startup_integration_test.cpp` |
| 错误自启数据 | 覆盖错误类型、非 NUL 结尾、额外参数、其他路径、路径不存在、超长命令和幂等 | 同上 |
| 单实例锁与窗口 | 原生文件锁测试 + 真实 GUI 二进制进程间测试 | `tools/startup_ui_test.py` |
| DPI 截图误判 | 新增每次截图的内部 DPI、GetDpiForWindow、外框/客户区/目标像素尺寸；普通页面按实时 DPI 验证固定 DIP；模拟 DPI 后恢复系统 DPI | `UiTestDriver.cpp`；`verify_ui_artifacts.py` |
| Tooltip 取证时序 | 路径 Tooltip 原测试借用了收藏按钮坐标且跨消息等待，易被真实鼠标离开事件关闭；改按路径命中区定位并在同一测试消息抓帧 | 浮层实际 D2D 帧检查；悬停/键盘等另由 UI 专项覆盖 |

DPI 证据揭示了此前像素审查的实际差异：一次本轮运行中 `settings-top` 仍为 internal/Window DPI=96、560×620；随后系统报告 192 DPI，`settings-bottom` 和 `about` 为 1120×1240，工作台为 2080×1320，窗口、客户区、D2D 目标和 PNG 完全同尺寸。原校验器把普通页面全部按 96 DPI 比较，出现 12 项失败。新校验同时验证逻辑尺寸、实时 DPI、各物理矩形及模拟场景的指定 DPI；没有放宽固定窗口尺寸。历史运行缺少该跟踪，旧的 11 项失败保留在历史报告中。

### 6.1 12 月 8 日图库与界面改动

| 改动 | 最终行为 |
|---|---|
| 选择新库 | 目标路径初始为空；后台检查索引及每条记录的五尺寸 JPEG，完整解码后才允许切换。检查失败恢复原库会话；检查不修复目标或清理其目录 |
| 旧库保留选项 | 切库默认保留旧库；只有勾选“换库后删除旧壁纸库”才在新库与配置提交后尝试清理。清理失败报告旧文件仍保留 |
| 迁移现有库 | 预检目标冲突与目录重叠；复制到暂存目录，发布文件后打开并校验新库；后端提交成功后清理原位置，失败按路径回滚 |
| 图库打包 | 暂时关闭图库并刷新索引，调用 7za -t7z -mx=9；只打包图库根目录普通文件，跳过 work 等子目录；成功后恢复会话。输出先写临时文件，成功后替换目标包 |
| 默认位置 | 现有 Gallery/dir 保持有效；未设置路径时，选系统盘之后首个固定盘下的 StoutWallGallery，只有系统盘时回退系统盘；隔离测试始终使用测试根/Gallery |
| 工作台 | 独立任务栏窗口；左下“位置/迁移”“打包”；设为壁纸与收藏各 114 DIP；当前桌面徽标宽度为文字宽度加 16 DIP；导出按钮显示所选原图尺寸 |
| 托盘信息 | 标题、描述、作者按 DWrite 实测自然折行，菜单最大 320 DIP；描述由 10.5 调至 12 DIP；短内容不再固定撑高，末行至分割线为 9 DIP |
| 子菜单 | 修复静止光标产生的 WM_MOUSEMOVE 清掉键盘打开子菜单的问题；只有坐标真实变化才更新鼠标选择，并覆盖左右键返回/重开 |

迁移和已有库检查会完整读取五尺寸资源，耗时随库规模增长。任务在后台串行执行，界面显示检查中状态；当前尚未提供逐张进度和检查中取消入口。

## 7. 性能、缓存与 32 位内存

### 7.1 当前优化如何工作

| 环节 | 当前机制 | 证据 |
|---|---|---|
| 冷启动 | InitializeImmediate 先读取配置和当前缓存，再后台 CompleteInitialization 扫描图库 | `UiApp.cpp:59`、`:95`；`ProductBackend.cpp:865` |
| 索引缓存 | 扫描结束即关闭图库，再计算指纹并写缓存；再次启动可跳过逐字段扫描 | `ProductBackend::LoadRecords/CloseLibraryAndSaveCache/SaveRecordCache` |
| 缩略图 | 可见卡片优先，WIC Fant 直接缩至图卡物理像素；每完成一图向 UI 投递；上传后释放 pending CPU 像素 | `UiIcons.cpp:18`；`WorkbenchWindow.cpp:18`；`UiApp.cpp::Thumbnails` |
| 滚动取消 | generation 改变后丢弃过期结果并停止后续图请求；缓存按 64 张和 48 MiB 双阈值 LRU 淘汰 | `WorkbenchWindow::RequestVisible/Accept/Trim`；`UiApp.cpp::Thumbnails` |
| 大图 | 优先复用已解码的显示帧；绘制模式变更复用 ID2D1Bitmap，只更新布局/画刷；设备丢失后按保留 CPU 帧重建 | `ViewerWindow.cpp`；`UiPrimitives.cpp::Image/Bitmap` |
| 4K 显示 | 当前/详情/查看器使用 1080p 显示源；应用、保存、主题和原图导出保持原尺寸字节 | `ProductBackend::PreviewImage/RefreshSelectedImage`；`UiApp.cpp:40` |
| 下一张预取 | 1100ms 空闲防抖，先显示源再原图；请求更新时取消未开始的旧代际工作 | `UiApp.cpp::SchedulePrefetch`、`Done(103)`；`ProductBackend::PrefetchNextPreview/Original` |
| 空闲图库 | 1800ms 后低优先关闭，后续操作按需重开，减少长期 DLL 会话占用 | `UiApp.cpp::ScheduleIdleClose`；`ProductBackend::CloseIfIdle/EnsureLibraryOpen` |
| 文件写入 | 当前内容未变则跳过写入和重复应用；临时文件完成后替换，短暂锁定有限重试 | `ProductBackend.cpp:594`；`WriteFile` 辅助函数 |

### 7.2 小型隔离夹具的本轮基准

夹具为既有独立基础库副本，约 16 条记录；使用真实图库 DLL、WIC 和 D2D。`first_gallery_mode` 是同步后端切换耗时；工作台骨架、主窗冷建、查看器首绘分别测量。测试模式不调用真实桌面壁纸设置。

| 指标 | 本轮一次运行 | 样本 |
|---|---:|---|
| 后端初始化 | 243.312 ms | 1 |
| 首次后端图库模式 | 821.833 ms | 1 |
| 冷选记录 UHD P50 / P95 | 71.490 / 75.587 ms | 8 |
| 热选记录 UHD P50 / P95 | 2.126 / 2.256 ms | 25 |
| 热切图库模式 P50 / P95 | 11.333 / 12.512 ms | 15 |
| 原 UHD 解码为显示帧 P50 / P95 | 70.031 / 73.139 ms | 15 |
| 显示源解码 P50 / P95 | 12.471 / 15.975 ms | 15 |
| 主窗冷创建与首绘 | 875.269 ms | 1，含进程首次设备开销 |
| 工作台创建与骨架 | 40.263 ms | 1 |
| 查看器首绘 | 51.056 ms | 1 |
| 查看器模式重绘 P50 / P95 | 2.097 / 4.265 ms | 40 |
| 基准进程峰值工作集 / 当前 Private | 108,462,080 / 91,713,536 B | 单次取样 |

早期 GDI 基线查看器首绘为 407.691ms，模式重绘 P50 为 10.863ms；此前 D2D 三次测量首绘中位为 21.425ms，P50 模式重绘中位为 0.608ms。当前结果说明设备冷开销和环境波动仍明显；不能用不同运行中的最小值组成一个加速结论。原始日志保留在 `evidence/preview-final.log`。

### 7.3 大图库的已知实测

以下来自 2026-12-07 较早的独立 **275 条图库副本**测量，本轮没有重新访问 D 盘源库。详细原始口径在历史性能报告中。

| 指标 | 结果 | 工程含义 |
|---|---:|---|
| 冷 metadata_load | 20,797.1 ms | 逐条 DLL 字段读取仍慢，已放后台 |
| 1375 次字段 API 合计 | 12,894.017 ms | 比同批编码转换的 5.430ms 高很多 |
| 同 root 热 metadata_load | 32.738 ms | 缓存有效时可省重复全扫 |
| 冷 UHD Next P50 / P95 / Max | 871.200 / 1188.521 / 1373.327 ms | 回源仍需接近一秒 |
| 预取后 Next P50 / P95 / Max | 23.148 / 27.875 / 920.766 ms | 命中快，尾部保留回源/串行开销 |
| UI 连续 Next 完成 P50 / P95 / Max | 2157 / 3828 / 7453 ms，24 次提交中 22 条有效完成计时 | 端到端速度仍需改善；缺失 2 条不补零 |
| UI 停顿后 Next | 1860 / 4594 / 4875 ms，24/24 条 | 预取运行后最大排队 860ms |
| current_jpeg_write | 1540.95 / 4550.29 / 5774.88 ms，48 条 | 包含创建/写/flush/关闭/替换，尚未细分到系统调用 |

`first_interactive` 从主窗及工厂创建后的内部打点起算，不能用作进程启动到第一帧总耗时。275 条冷索引与 16 条后端切换也分别保留口径。下一轮性能优化优先补全请求 ID 和分段文件 IO 计时，再确定写盘、回源与预取策略。

### 7.4 内存预算

| 对象 | 估算 / 实测 | 生命周期与边界 |
|---|---:|---|
| 1080p PBGRA 帧 | 1920×1080×4 = 8,294,400 B | 当前帧和详情帧可能各一份；保留 CPU 帧以支持设备恢复 |
| 100% 图卡像素 | 264×148×4 = 156,288 B | 本轮实际解码字节一致 |
| 64 张 100% 图卡 | 9.54 MiB | 上传后释放 pending 像素；设备位图受 LRU 限制 |
| 64 张 200% 图卡 | 约 38.4 MiB | 64 张 + 48 MiB 双阈值 |
| 一份完整 4K PBGRA | 33,177,600 B | 导出主要传原 JPEG；解码、快照和工具进程另计 |
| 元数据与序列 | 记录结构约 15 KiB；2000 条单份约 29 MiB | 快照、过滤结果和播放序列可形成多份 |
| 大库 UI 实测峰值 | Private 105,259,008 B，工作集 121,364,480 B，句柄 362 | 275 条副本历史样本 |
| 地址空间 | 未启用 LARGEADDRESSAWARE | 继续按 x86 约 2 GiB 用户 VA 控制风险 |

48 MiB 是图卡缓存预算。全进程还包含 JPEG LRU、磁盘读取副本、当前/详情 CPU 帧、D2D/驱动资源、元数据和临时分配，需分别监测。

### 7.5 12 月 8 日 275 条副本复测

独立副本 `build/tests/d-gallery-snapshot-20261208-01/` 完成 28 次快速滚动，UI 场景退出码 0、RESULT PASS。运行 87.869 秒，峰值工作集 113,442,816 字节，最大采样 Private 为 87,453,696 字节。`ui-memory.json` 和场景日志归档至 `docs/midterm-20261208/evidence/`；这组数据表示副本浏览和滚动通过。

该副本的 20260826 记录有一项 4K EDT 资源只有 2,560 字节，全量资源检查应拒绝此库。真实 `D:/Stoutwallgallery` 经旧图库 DLL 直接打开还曾失败，而独立副本能够浏览；原因尚未定位。D 盘源库未由本轮修复、清理或覆盖，不能把副本滚动通过表述为真实 D 盘库全部资源校验通过。

## 8. 构建、PE 与兼容性

`build.cmd` 保持 `/std:c++17 /MT /W4 /WX /O2 /Gy /Gw`，链接使用 `/MACHINE:X86 /SUBSYSTEM:WINDOWS,6.01 /OPT:REF /OPT:ICF /INCREMENTAL:NO`。Network、Platform、Library、UI 和后端分别形成静态库链接进 StoutWall.exe。资源 DLL 无入口点。

| 项目 | 当前实现 / 检查 |
|---|---|
| 渲染 | ID2D1HwndRenderTarget、DWrite 1.0、CLSID_WICImagingFactory；无 D2D 1.1 DeviceContext/Effect、DirectComposition |
| 新系统 API | GetDpiForWindow、DPI awareness、DWM 属性/主题色经动态函数探测；旧系统回退 |
| 字体 | 实际检测 Microsoft YaHei UI → Microsoft YaHei → Segoe UI；图标不依赖系统图标字体 |
| 外观 | 支持能力键和工作站/服务器 build 门槛；不支持系统明暗时移除跟随系统选项 |
| DPI | manifest 同时声明 PerMonitorV2/PerMonitor 与旧 dpiAware；WM_DPICHANGED 更新固定 DIP 对应的物理尺寸、target 和 Edit 字体 |
| 设备重建 | D2DERR_RECREATE_TARGET / WM_DISPLAYCHANGE 清理 Painter、图标、图卡与目标，再重建 |
| PE 审查 | 发布 EXE/DLL 为 x86、子系统≤6.01；未发现动态 CRT、自研代码 DLL、黑名单新 API 静态导入和延迟导入 |

## 9. 回归结果与证据索引

以下表格记录 2026-12-07 的回归。所有可写测试使用新建独立目录。真实注册表专项使用 `HKCU\Software\StoutWallReBuild2-Tests\Startup-<pid>-<tick>\Run`，退出时清理。测试不会设置真实桌面壁纸。本节 `evidence/` 和 `history/` 均相对 `docs/midterm-20261207/`；12 月 8 日结果另列在第 9.1 节。

| 检查 | 结果 / 覆盖 | 证据 |
|---|---|---|
| 最终完整编译 | 六阶段成功，/W4 /WX，编译警告 0 | `evidence/build-accepted.log` |
| 后台集成 | PASS；模式、暂停、空/单图、收藏、五尺寸、删除、导出、迁移/回滚、缓存损坏与重开、网络故障/取消/退出、自启隔离读写 | `evidence/backend-final.log` |
| 主题集成 | PASS；两格式×五尺寸、UHD、单收藏、Unicode 名称、参数和原字节、同名保护、坏模板/坏图/非法名、失败后重试 | `evidence/theme-tests.log` |
| 真实注册表自启专项 | **32 项 PASS**；未提权、命令往返、中文路径、幂等、错误格式、旁路值、拒写回滚、260 字符、实例锁 | `evidence/startup-native-final.log` |
| -q / 重复启动 GUI | PASS；隐藏主窗、重复 quiet 不展示、手动重复唤回、隔离开关往返、同 root 退出重启 | `evidence/startup-ui-summary.json`、`startup-ui-final-02.log` |
| 核心 UI 场景 | **133 PASS / 0 FAIL / 1 LIMIT**，40 张内部验证截图；覆盖三页、浅深、首启首关、工作台、主题、两步确认、菜单、Tooltip、空收藏、模拟 DPI 和设备重建 | `evidence/ui-core-results.log` |
| UI 反馈专项 | **68 PASS / 0 FAIL**；五尺寸、每日按钮、空心 Play、模式说明、模式名称/子菜单、18 色和竖图 | `evidence/ui-refinement-results.log` |
| 独立资源 / 几何审查 | **156 PASS / 0 FAIL**；九项业务像素等价、33 图标 Alpha/哈希、资源体积、DLL 一致、PE、固定 DIP/实时 DPI/目标/PNG、日志无 NUL | `evidence/artifact-accepted.json` |
| 预览基准 | PASS；解码、缩图、bitmap 复用、模式、设备恢复、坏图清旧帧、>4 MiB 图片、原尺寸保存导出 | `evidence/preview-final.log` |
| 旧版计划任务 | 231 项扫描，0 匹配 | `evidence/legacy-task-audit.json` |

较早同日回归还覆盖：三来源当日元数据 + 15 张实网 JPEG；13 次后端空闲关闭及 120 次 DLL 开/读/关；275 条副本顺序与滚动压力。详情及路径保留在 `history/ACCEPTANCE_AND_PERFORMANCE.md`。

曾出现的失败运行保存在 `build/startup-20261207/`：沙箱注册表/桌面可见性受限、Tooltip 取证时序、固定 96 DPI 校验器与实际系统 DPI 不一致。另一次菜单 Esc 检查时浮层已消失，同一二进制重跑通过；尚缺消息级跟踪以区分失焦和生命周期因素。后一次日志夹有 23 个 NUL，改为初始化清空后以 append 方式记录，并新增日志完整性断言；最终日志 NUL=0，缺口产生原因未独立定位。相应原日志保存在 `evidence/ui-prior-menu-intermittent.log` 和 `ui-prior-nul.log`，后续若复现应增加消息及写入来源追踪。

### 9.1 2026-12-08 最终回归

最终构建目录为 `build/release-candidate-20261208/bin`；源码基于 `956e7811c88ae84bb2217adf3ed21e4c96857cfc` 加当前未提交改动，未提交或推送。下表证据相对 `docs/midterm-20261208/evidence/`。

| 检查 | 本次结果 | 证据 |
|---|---|---|
| 最终完整构建 | 六阶段成功，/W4 /WX；UiPopup、UiTestDriver 对象均晚于最终字号源码 | `build-final-font.log` |
| 核心 UI | **142 PASS / 0 FAIL / 1 LIMIT**，41 张内部截图，退出码 0、RESULT PASS、NUL=0；包含位置/迁移两页 | `ui-core-results.log`、`ui-core-capture-geometry.csv` |
| 反馈 UI | **87 PASS / 0 FAIL**，27 张内部截图，退出码 0、RESULT PASS、NUL=0；包含 320 DIP 上限、9 DIP 底边、12 DIP 描述、三字段换行、子菜单左右键、独立任务栏与工作台按钮 | `ui-refinement-results.log` |
| 后端增强集成 | PASS、退出码 0；坏库拒绝并恢复原会话、切库保留/清理、迁移冲突/锁定回滚、7z 跳过子目录及解包逐文件字节比对、缓存与业务回归 | `backend-accepted.log` |
| 主题集成 | PASS、退出码 0；两格式×五尺寸、原字节/参数、收藏、UHD、Unicode、坏模板与重试 | `theme-final.log` |
| 静默启动与重复启动 | **5/5 PASS**；隐藏窗口、重复 -q、手动唤回、隔离自启开关、退出后重启释放锁 | `startup-ui-accepted.log`、`startup-ui-summary.json` |
| 资源/几何 | **160 项全部 PASS**；41 张图的尺寸、DPI、渲染目标、资源像素/Alpha、日志完整性 | `artifact-accepted.json` |
| PE | PASS；5 个发布 PE 文件 x86、兼容目标及依赖审查 | `pe-final.json` |

唯一 LIMIT 为固定 560×620 DIP 主窗在 192 DPI 需要 1120×1240 物理像素，超过本机 1920×1032 工作区；测试验证几何一致，屏幕可达性问题仍列为待处理项。

失败证据保留：首轮反馈脚本未重置设置页滚动、运行模式子菜单被静止光标事件关闭，修复后重新验收；增强后端首次比对时活跃图库索引仍独占打开，测试改为 Shutdown 后读文件，重新完成字节比对；沙箱下静默启动外部枚举未取得窗口，在正常桌面权限下以全新隔离目录重跑通过。相应日志按 `prior-` 前缀归档，未将失败运行计入通过结果。

截图仅用于内部验收，保留于 `build/tests/ui-core-resume-20261208-01/screenshots/` 和 `build/tests/ui-refinement-resume-20261208-02/screenshots/`，本报告不嵌入截图。预览性能与真实注册表的专项数字沿用第 9 节注明的 12 月 7 日记录，本次未重新测量。

## 10. 现存问题与长期测试重点

以下清单区分已发现的实现问题和需要真实环境确认的行为。

| 优先级 | 问题 / 证据 | 下一步改动或验证 |
|---|---|---|
| P1 | 275 条库冷字段读取和 current_jpeg_write 尾延迟高；单 worker 正在执行的图库 DLL 提取不能抢占 | 给每次请求增加 ID/时间戳；细分写入/flush/rename；对比冷/热 Next、短间隔连点和停顿后 Next，再调整 IO/预取 |
| P1 | 同进程空闲重开图库后，外部 DDT 变动不自动完整重扫；手动刷新/重启可使缓存重新核对 | 在独立副本验证外部变更，增加重开指纹/版本一致性策略 |
| P1 | 快照/序列/图片副本和 x86 VA 没有统一预算；目前压力样本为 275 条 | 500/2000 条副本、200% DPI 滚动 + 4K 导出，记录 Private/Commit/最大连续空闲 VA 和 OOM 恢复 |
| P1 | 固定 560×620 DIP 在 200% 为 1120×1240，超出 1920×1032 工作区 | 保持既定固定几何；由真实目标屏幕确认可达性策略，避免将模拟尺寸通过当成可用性通过 |
| P1 | Win7 SP1 未装 Platform Update、真实混合 DPI/负坐标多屏、RDP 断连/重连尚未本轮实机验收 | 分环境实际启动、拖屏、托盘定位和资源重建；Win7 HTTPS 另验证 TLS 1.2 补丁/证书条件 |
| P1 | 12 月 8 日 275 条副本可浏览，但 20260826 的一项 4K EDT 损坏；真实 D 盘库经旧 DLL 直接打开失败的原因未定位 | 在副本继续定位打开条件与资源损坏；真实原库保持原样，修复方案另行确认 |
| P1 | 日常真实桌面过渡、登录自启时机和长时跨日依赖 Shell/网络/系统状态 | 本机正常用户长期使用；验证应用图、暂停跨日、睡眠唤醒、Explorer 重启和重新登录 |
| P2 | Interface.ini 保存未处理返回值；若写失败可出现本次界面变化而重启丢失 | 补写入错误反馈，测试只读/磁盘满/锁定与恢复 |
| P2 | 剪贴板操作未检查 CopySystemText 结果就显示成功 | 检查返回值，模拟剪贴板占用并验证失败提示 |
| P2 | 部分低优先任务用代际空返回，未从队列合并清除；SourceTest 加载期入口及自启刷新仍经过一般图库分派路径 | 记录队列深度与无效任务数量，按操作类型减轻无关库读写 |
| P2 | 缓存临时文件命名/磁盘预算为当前策略，断电、磁盘满、强杀恢复覆盖不完整 | 独立副本故障矩阵、残留清理和写保护测试 |
| P2 | 自绘控件尚无完整 UI Automation / 读屏 provider；Edit 真实中文 IME/混合 DPI 焦点需实测 | 检查 Narrator/Inspect、输入法组合串、Tab/Shift+Tab、剪贴板 |
| P2 | ProductBackend 仍集中；若干 UI 函数长行密集；进程期系统模块固定驻留 | 在业务行为不变的前提下分职责和格式化；按进程期/设备期/帧期复核资源 |

每日调度和随机算法当前按第 4.3 节保留。后续可单独讨论跨日刷新机制和无放回随机播放，避免在 UI 或启动修复中改变播放语义。

Windows 托管壁纸集合及系统桌面右键“下一个桌面壁纸”的新模式，本轮仅保留方案分析，尚未实现。后续需先确定支持的系统版本、集合目录与更新方式、与现有暂停/切换模式的衔接，再单独实现和验收。

### 10.1 本机长期使用记录建议

| 场景 | 观察与记录 |
|---|---|
| 首次正常启动 | 基础库释放、当日取图、欢迎/自启询问、首次关闭到托盘；记录源、模式和尺寸 |
| 开启自启后重新登录 | 是否仅托盘出现；双击 EXE 是否唤回原实例；任务管理器禁用后是否停止登录启动 |
| 每日/图库/收藏切换 | 空收藏拒绝；单收藏上下张状态；暂停与实际自动更换一致；保存/收藏失败不错误点亮 |
| 跨日与睡眠 | 暂停跨日不自动取新图；继续、手动刷新、失败重试与恢复；睡眠唤醒后状态 |
| 连续换图 | 冷/热、4K/1080p、连续点击与停顿后点击；记时间、日期、是否卡 UI、是否真正更新桌面 |
| 图库管理 | 工作台滚动、筛选、详情、原图五尺寸、主题两格式、迁移/删除/清空的取消及确认 |
| 系统事件 | Explorer 重启后托盘恢复、锁屏/解锁、显示器切换、DPI、网络恢复、退出/重新启动 |

发现问题时保留 `%LOCALAPPDATA%\StoutWallReBuild2` 下的 cfg、Interface.ini、ui-errors.log（若有），并记录发生时间、模式、壁纸日期、尺寸和点击顺序。性能 CSV 由环境变量 `STOUTWALL_PROFILE` 指定，默认日常运行不自动记录该基准文件。

## 11. 长期测试包与更新状态

交付入口：**`C:\StoutWall_R\StoutWall.exe`**。该目录包含正式运行文件与许可：

| 文件 | 用途 |
|---|---|
| StoutWall.exe | 静态 CRT 的 x86 主程序，含 C++ 界面和业务模块 |
| assets.dll | 9 项旧业务图片 + 33 图标资源 |
| gallery.dll | 旧图库格式兼容层 |
| 7za.exe | 本地静态编译的 7-Zip 归档工具 |
| cabarc.exe | Windows 主题包 CAB 工具 |
| GalleryBase.EDT / ForTheme.EDT | 首次基础库与主题模板 |
| LICENSE / 7-Zip / Fluent 许可 | 对应产品和随附第三方资产许可 |
| README_长期测试.md / 文件校验清单 | 启动、自启、数据目录、备份位置和文件 SHA-256 |

发布目录不带 StoutWall.cfg、Interface.ini、Current_Wall.jpg、缓存、测试图库、集成测试程序和测试输出。缺失配置由首次运行按默认值生成；不放置空 cfg，以免改变“缺失配置”的默认分支。交付前不运行该目录的正常模式。

12 月 7 日首次交付时，为取得首次安装状态，将当时的整个 LocalAppData 数据目录同卷改名备份。该记录保留在 `docs/midterm-20261207/evidence/deployment.json`。

首次备份目录：`C:/Users/CRH38/AppData/Local/StoutWallReBuild2.before-longtest-20261207-174251`。当日校验确认数据根尚未初始化、14 个初始文件与暂存目录 SHA-256 一致。**12 月 8 日用户数据根已经存在，包含 StoutWall.cfg、Interface.ini、当前图片与缓存；本次只更新程序包，保留这些现有数据。** D 盘真实图库不参与部署复制或删除。

当前配置根为 `%LOCALAPPDATA%\StoutWall\`。`StoutWall.cfg` 使用 Base64 保存 UTF-8 INI，读取兼容旧 UTF-8/UTF-16 明文；图库位置由 `Gallery/dir` 指定，默认使用 `dataRoot\Gallery`。迁移保留旧根并处理冲突，外置图库不自动移动。安装目录保持无个人配置状态，不影响继续使用已有配置。更新包已标明基准 Git 提交及未提交改动，并附产品源码 SHA-256 清单。

**2026-12-09（Asia/Shanghai）部署完成**：旧程序包已整目录备份，实际备份路径和部署时间以 `C:/StoutWall_R/deployment.json` 的 `PreviousProgramBackup` 与 `Time` 为准。19 个暂存文件逐项核对字节数与 SHA-256，另生成独立 `deployment.json` 回执，当前交付共 20 个文件；159 个源码与资源文件通过指纹核验。现有数据根顶层文件部署前后哈希一致，安装目录个人配置为零，未启动正常模式。实际部署回执同时保存在 `docs/midterm-20261208/evidence/deployment.json`。

## 12. 回归复现与后续工作

在项目根设置独立构建目录后运行：

```powershell
$env:STOUTWALL_OUT = Join-Path $PWD 'build/release-candidate-20261208/bin'
$env:STOUTWALL_OBJ = Join-Path $PWD 'build/release-candidate-20261208/obj'
& './build.cmd'
& './tools/run_backend_integration_test.cmd'
& './tools/run_theme_integration_test.cmd'
python tools/audit_product_pe.py $env:STOUTWALL_OUT build/release-candidate-20261208/pe-audit.json
```

UI 测试按顺序运行，避免相互争抢桌面焦点。`run_ui_acceptance.ps1 -Runtime <目录> -Root <新目录> -Wait` 生成核心场景；`run_ui_refinement.ps1` 覆盖反馈专项；`verify_ui_artifacts.py <runtime> <core-root> <output.json> --allow-backend-changes` 读取运行结果与 DPI 跟踪。启动 GUI 测试调用 `startup_ui_test.py <runtime> <既有独立fixture的Gallery> <新目录>`。

真实注册表专项可通过 `run_startup_integration_test.cmd` 构建运行；受限沙箱无法访问注册表时，在正常用户进程运行生成的测试 EXE，不需要管理员。所有夹具均使用仓库 build 下已有独立副本，不指向用户 D 盘图库。

下一轮顺序：先长期测试登录/桌面/跨日与异常恢复，再用完整请求链定位 4K 尾延迟，随后处理同进程外部图库一致性、x86 规模压力、输入/无障碍和可维护性拆分。Win7 与真实多显示器按独立环境验收记录推进。
