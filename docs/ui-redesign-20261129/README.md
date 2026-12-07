# StoutWall 1.1.9.2611B · UI 定版重构与工程验收

2026-11-29；PE四段版本1.1.9.2611；起始提交a5754dc05652047501de944083e2dfa5e923ab40。本轮未提交或推送Git。

## 1. 交付结论与阅读入口

正式程序已切换为固定DIP的摄影画廊界面。主窗三页、壁纸库工作台、模态窗、全屏查看器、下拉/Tooltip及托盘浮窗均采用Direct2D 1.0 + DirectWrite 1.0。只有图库路径、主题名称、主题保存位置使用Win32单行Edit。

完整产品以/W4 /WX构建成功，0个编译器警告；后端与主题集成测试exit 0。隔离UI场景112条PASS、RESULT PASS；资源/几何/PE/截图核验110项通过，共38张有效程序帧。直接查看本目录index.html，原始证据位于evidence/。

运行包：build/deliverables/StoutWall-1.1.9.2611B-UI-20261129.zip。完整解压后建议先运行“查看界面（隔离模式）.cmd”；StoutWall.exe无参数启动是正常运行，会按配置更新桌面。REPORT_SINGLE_FILE.html已内嵌全部38张图，可单独发给审阅者，无需附带images目录；点击图片可切换原始像素大小。

尚未执行Win7 SP1无Platform Update实机、真实异DPI双屏拖拽/副屏托盘、RDP断连重连及500–2000张独立照片持续压力测试。导入/接口检查和受控恢复不替代这些实机验收。

## 2. 几何、视觉与输入边界

| 对象 | 当前实现 | 代码证据 |
| --- | --- | --- |
| 主窗 | 560×620 DIP；32DIP标题+42DIP导航；三页；首页零滚动，无底状态栏 | `src/ui/MainWindow.cpp:7` |
| 首页 | 520×292图像，按整数DIP取整16:9；圆角10；等比裁剪；单层图标栏 | `src/ui/MainWindow.cpp:14` |
| 工作台 | 1040×660；156/574/310三栏；264×148图卡两列；网格/详情独立滚动 | `src/ui/WorkbenchWindow.cpp:5` |
| 模态 | 主题540×540；位置480×270；iOS480×390；确认420×210 | `src/ui/ModalDialogs.cpp:8` |
| 窗壳 | 无THICKFRAME/MAXIMIZEBOX；NCCALCSIZE去系统标题；HTCAPTION保留拖拽；动态DWM | `src/ui/UiWindowBase.cpp:22` |
| 主题 | 给定浅深Token；系统强调色剥离Alpha；Sage兜底；AccentText≥4.5:1；OnAccent黑白择优 | `src/ui/UiTheme.cpp:46` |
| 系统外观 | 工作站build≥17763、服务器≥26100且存在能力键；旧系统移除跟随系统选项 | `src/ui/UiTheme.cpp:21` |
| 字体/图标 | YaHei UI→YaHei→Segoe UI；30个64×64纯白Alpha PNG；FillOpacityMask着色 | `src/ui/UiIcons.cpp:44` |
| 原生输入 | 仅三处逻辑字段，主题窗2个、位置窗1个；WM_CTLCOLOREDIT；D2D外框 | `src/ui/ModalDialogs.cpp:20` |
| 浮层 | 普通下拉/Tooltip不激活；托盘浮窗取得前台；外部点击、失活或Esc关闭 | `src/ui/UiPrimitives.cpp:98` |

首页各指定垂直间距相加超过560×620外框。本次优先保留固定外框、520×292预览、完整元信息、唯一操作栏和零滚动，收紧元信息间距。普通Tooltip为26 DIP，长图库路径允许换行以完整显示。旧花形图标全局使用；公众号二维码取旧EX3图片中的方形区域，未误用EX4其他站点二维码。

## 3. 逐页功能与状态覆盖

| 区域 | 落实内容 | 主要证据 |
| --- | --- | --- |
| 首页 | 日期/title/description/©作者、规格角标、大图、收藏；前后/暂停/版权网页/刷新或洗牌/入库/模式菜单；无设为壁纸和第二层模式行 | home-light/dark/sage、mode-menu、tooltip |
| 设置·壁纸播放 | 三模式；三壁纸源+异步测试；四桌面尺寸；自动五尺寸入库；10档更换频率；乱序+重置；每日/收藏模式禁用规则；即时提交 | settings-top；MainWindow::Settings/OnClick |
| 设置·外观常规 | 浅深与跟随系统能力裁剪；强调色开关；自启偏好；路径中间省略及完整提示；图库位置/iOS/刷新/退出 | settings-bottom、full-path-tooltip |
| 关于 | 旧图标、准确版本、月半菌署名、简介、帮助/反馈/iOS/Bing/退出、版权、main@ybjun.com复制及公众号二维码 | about |
| 工作台 | 全部/收藏仅筛本窗；独立四横屏预览；虚拟两列图卡；当前桌面/收藏标记；无来源字段；应用/收藏/删除/五尺寸+全部详情导出 | workbench-light/dark/scroll、image-export-menu |
| 主题窗 | 整库/收藏；现代/兼容；四横屏尺寸、间隔、填充、18色；格式联动复选；主题名/路径/浏览；活动进度、忙时锁定、产物复核和结果 | theme-modern/compatible/dark/result；theme集成测试 |
| 位置/iOS | 路径Edit、浏览取消保留、迁移确认和活动进度；双二维码、双复制、教程和完成 | gallery-location、ios-shortcuts；backend迁移测试 |
| 查看器 | owner所在显示器rcMonitor全屏；四显示模式；1.5s静止淡隐；右键/Esc/双击关闭；保留位图重绘 | viewer-controls/immersive；preview_benchmark |
| 托盘 | 标题作者链接、前后/暂停/收藏/入库/刷新/三模式/主窗/退出；无关闭本菜单补丁；隐藏主窗后仍能取得前台 | tray-menu/tray-hidden-menu |

主题与迁移显示活动进度条；当前后端接口没有逐张/逐字节进度回调，因此没有伪造完成百分比。导出结束并确认成品非零后反馈成功。iOS手机二维码和手机原图导出是保留业务，不引入竖屏窗口/竖屏图卡。

## 4. 一致性、危险确认与功能边界

| 状态 | 处理 | 验证 |
| --- | --- | --- |
| 空收藏 | 菜单/分段禁用；SetMode二次拦截；原单选态不变 | UI empty_favorites_mode_unchanged、mode_state；后端0/1图边界 |
| 未入库收藏 | 先询问；取消返回；后台成功快照回来后才点亮，下载期禁重入 | UI临时未入库状态验证取消；实际五尺寸入库由backend回归 |
| 暂停 | 成功回传config.paused唯一状态；调度检查paused/busy/modal；重算deadline | UI暂停开关断言；backend暂停tick |
| 删除 | 保留至少2张；两步明确动词；默认取消；确认日期未变再提交 | UI两步截图并取消；backend真实夹具删除 |
| 清收藏 | 两步说明仅清标记、不删图片；默认取消；成功后刷新空筛选/详情 | UI执行第二次确认；favorite_count、empty_filter_clears_detail |
| 目录取消 | 系统选择返回空串立即return，保留原路径 | `src/ui/ModalDialogs.cpp:80` |
| 模态 | 弹出前关菜单/Tooltip，禁用owner并恢复；危险焦点在取消 | `src/ui/ModalDialogs.cpp:8` |
| 首启/首关/退出 | 首启仅保存自启偏好；首关提示托盘并更新First；托盘不可用保留主窗；退出明确确认 | first-run/first-close；Application::HideMain/Exit |
| OOM | TaskRunner分配/工作异常保护；入队拒绝返回0；UI恢复busy/thumbnailPending，初始化失败安全退出 | 新增worker bad_alloc后继续执行测试；UI分支静态检查 |
| 隔离 | --ui-test新root，不写真实桌面/旧图库；链接/剪贴板改为记录；输出限定隔离根 | ProductOptions/UiSupport和backend testMode |

不开放七日壁纸与主题手选；移除停用合集站与旧主题测试阶段提示；自启只有偏好，不新增注册表/任务计划写入。离线截图为受控提示态，未切断宿主机网络；网络拒绝/TLS超时/取消/目标保留通过本地代理回归。

## 5. 模块拆分与设备资源生命周期

| 源码 | 字节 | 职责 |
| --- | --- | --- |
| src/ui/UiTheme.cpp | 3,939 | Token、系统能力、ThemeColorProvider与Interface.ini；预留WallpaperDynamic不暴露 |
| src/ui/UiIcons.cpp | 3,966 | 共享D2D/DWrite/WIC工厂、Fant先缩放、白Alpha图标动态着色 |
| src/ui/UiPrimitives.cpp | 13,486 | 控件原语、命中/焦点、文字裁切、滚动、菜单与Tooltip |
| src/ui/UiWindowBase.cpp | 13,705 | 固定DIP窗壳、DWM/DPI降级、设备资源恢复、键盘和Toast |
| src/ui/MainWindow.cpp | 12,290 | 三页布局与状态绑定 |
| src/ui/WorkbenchWindow.cpp | 9,982 | 三栏虚拟网格、generation和双阈LRU |
| src/ui/ViewerWindow.cpp | 2,379 | 共享显示帧、四模式、淡隐与保留bitmap/brush |
| src/ui/ModalDialogs.cpp | 13,111 | 主题/位置/iOS/确认/信息；三处逻辑Edit |
| src/ui/UiApp.cpp | 22,040 | TaskRunner上的后端请求/快照、窗口和托盘协调 |
| src/ui/UiSupport.cpp | 10,368 | 从旧线剥离路径/字段/图库显示源/导出详情辅助 |
| src/ui/ProductOptions.cpp | 3,507 | 参数与隔离数据根 |
| src/ui/UiTestDriver.cpp | 7,598 | 仅ui-test启用的真实窗口场景驱动与帧读回 |

ProductUi.cpp仅保留入口适配（1,025 B）。ProductBackend.cpp、Library.cpp、Network.cpp、Platform.cpp和Version.h与起始提交内容一致（归一换行比较）；gallery.dll字节一致。TaskRunner.cpp仅增加内存/异常保护，不改变串行、取消、停止业务语义。

D2DERR_RECREATE_TARGET与WM_DISPLAYCHANGE清理Painter图标/图片/通用刷、工作台cache、查看器bitmap/tile brush，再释放HwndRenderTarget；DPI变化SetDpi并重建，重算Edit字体和位置。全局工厂、字体及有限CPU预览保留供恢复。受控恢复测试通过，不代替真实RDP/显卡重置。

Manifest声明PerMonitorV2,PerMonitor与dpiAware=true/pm；DPI和DWM新入口动态查询并安全降级；Win7回退System DPI。没有引入D2D1.1设备上下文、Effects、DirectComposition或系统图标字体。导入黑名单通过不等于Win7运行认证。

## 6. 历史清理与资源瘦身

先剥离有效辅助到UiSupport/ProductOptions，再删除ReplicaUi、Ui.cpp、Core、Integration、Presentation、ProductLayout、GalleryWorkbench、OriginalLayout、旧assets.rc/manifest.json、extract_ui/extract_assets/verify_product等19个死源码/脚本文件。清除224个旧payload bin，共30,350,637 B。历史报告、前置审计及用户原有交接zip/ux-handoff目录保持。旧审计行号对应旧版，本轮以src/ui和本报告为准。

| 原资源ID | 新文件 | 像素/格式 | 原字节 | 新字节 | 验证 |
| --- | --- | --- | --- | --- | --- |
| IMG/icon | product/legacy-icon.ico | 256×256 ICO | 432,254 | 51,860 | RGBA逐像素相等 |
| IMG/nopic | product/legacy-1.png | 496×280 PNG | 8,680 | 8,680 | RGBA逐像素相等 |
| XML/_启动窗口/图片框EX5/扩展属性数据/0 | product/legacy-2.png | 177×178 PNG | 11,139 | 9,842 | RGBA逐像素相等 |
| XML/_启动窗口/图片框EX4/扩展属性数据/0 | product/legacy-3.png | 311×313 PNG | 71,321 | 57,294 | RGBA逐像素相等 |
| XML/_启动窗口/图片框EX3/扩展属性数据/0 | product/legacy-4.png | 1710×624 PNG | 4,268,298 | 112,452 | RGBA逐像素相等 |
| XML/_启动窗口/图片框EX2/扩展属性数据/0 | product/legacy-5.png | 256×256 PNG | 10,697 | 8,643 | RGBA逐像素相等 |
| XML/iOS窗口/图片框EX1/扩展属性数据/0 | product/legacy-6.png | 450×450 PNG | 6,427 | 5,142 | RGBA逐像素相等 |
| XML/iOS窗口/图片框EX2/扩展属性数据/0 | product/legacy-7.png | 450×450 PNG | 6,458 | 5,162 | RGBA逐像素相等 |
| XML/大图窗口/超级按钮EX1/扩展属性数据/0 | product/legacy-8.png | 64×64 PNG | 554 | 424 | RGBA逐像素相等 |

ICO比较全部九尺寸帧。保留原9项业务ID，并新增30项Fluent图标，共39项。最大BMP由4,268,298 B无损压为112,452 B PNG；assets.dll从4,818,432 B降至283,648 B（277 KiB，减94.1%），低于400 KB。原SVG、PNG hash与微软MIT许可均保留于resources/icons/。

## 7. 性能实测与口径

同机同夹具三次顺序运行，未并行跑集成测试；原样保留全部日志。单位ms。启动项各n=1、重绘各40样本、显示源解码各15样本。历史来自前置审计：旧查看器使用内存DC直接OnDrawItem，新版是真实HWND渲染路径，渲染管线不完全相同。

| 指标 | 历史 | 第1次 | 第2次 | 第3次 | 三次中位数 |
| --- | --- | --- | --- | --- | --- |
| 后端首次切图库 | 881.156 | 1572.726 | 548.227 | 778.463 | 778.463 |
| 1080p解码P50 | 13.952 | 14.162 | 12.787 | 15.459 | 14.162 |
| 进程首个主窗创建+首绘 | 无同口径值 | 679.119 | 458.316 | 560.203 | 560.203 |
| 主窗后工作台结构首帧 | 无同口径值 | 25.577 | 20.960 | 26.445 | 25.577 |
| 查看器复用帧首绘 | 407.691（旧DC） | 28.802 | 20.739 | 21.425 | 21.425 |
| 查看器模式重绘P50 | 10.863 | 0.608 | 0.458 | 0.615 | 0.608 |
| 查看器模式重绘P95 | 12.050 | 0.983 | 1.141 | 0.907 | 0.983 |

工作台先呈文字与图卡骨架，缩略图在后台每批至多两张提取/解码，过时代际丢弃；上传后清CPU缩略像素。查看器复用1080p显示帧，模式切换保留bitmap身份，只改矩阵/平铺brush；正式target采用IMMEDIATELY。位图身份、资源恢复、缩略尺寸和对比度断言通过。

仍有明确余量：首个主窗约458–679 ms，首次后端图库切换548–1573 ms且首次样本慢于历史。本轮保持后端实现不动，不能把881 ms到工作台21 ms称作同一指标优化。20–26 ms只指主窗已显示后的工作台结构首帧，不包括后端首次读取或全部缩略图到齐。

查看器按既定4K界面预览用1080p策略共享显示帧；没有额外把4K原图解码为界面预览。因此没有将“后台补齐4K细节帧”宣称为完成：它与本轮1080p显示源上限存在口径冲突。桌面应用、原图保存、主题包始终保留原尺寸。

## 8. x86内存与缓存预算

| 项目 | 估算/观测 | 生命周期与范围 |
| --- | --- | --- |
| 1080p CPU帧 | 8,294,400 B=7.91 MiB/帧 | 当前/选中/worker/查看器可共享；GPU上传后保留有限CPU帧供恢复，不宣称全部CPU立即释放 |
| 100%缩略 | 264×148×4=156,288 B；64张9.54 MiB | WIC Fant先缩放，UI上传后reset pending |
| 200%缩略 | 528×296×4=625,152 B；64张38.16 MiB | 实际按图片比例取整；64张+48 MiB双阈LRU |
| 短时解码 | 最多2张pending；100%约0.30 MiB，200%约1.19 MiB额外CPU像素 | generation变化丢弃过时任务；不囤积全库1080p |
| 基准峰值工作集 | 85.41 MiB / 85.79 MiB / 85.91 MiB | 同一小夹具基准流程，不是2000图+4K导出压力峰值 |
| 测点PrivateUsage | 70.35 MiB / 70.81 MiB / 70.97 MiB | 流程末测点，非全程PrivateBytes峰值 |
| 虚拟地址 | 未启用LAA；继续按x86默认2 GiB预算 | 没有改x64或靠扩大地址空间替代缓存治理 |

48 MiB仅为缩略图设备位图预算，不是全进程RSS/VA硬上限；另有主窗/详情/查看器位图、CPU帧、render target、WIC临时状态、JPEG/索引及主题打包缓冲。本轮没有足够证据给出全进程严格上界，也未实测500–2000张独立照片叠加4K导出的长期压力。

## 9. 构建、PE与回归证据

| 运行PE | 字节 | 架构/子系统 | 动态CRT/黑名单静态新API | 结果 |
| --- | --- | --- | --- | --- |
| StoutWall.exe | 826,880 | 0x014C / 6.01 | 0/0 | PASS |
| assets.dll | 283,648 | 0x014C / 6.00 | 0/0 | PASS |
| gallery.dll | 815,104 | 0x014C / 4.00 | 0/0 | PASS |
| 7za.exe | 949,248 | 0x014C / 6.01 | 0/0 | PASS |
| cabarc.exe | 114,688 | 0x014C / 4.00 | 0/0 | PASS |

产品使用C++17、/MT、/W4 /WX、/OPT:REF /OPT:ICF。所有运行PE为x86且子系统≤6.01，无列举的未保护静态新API、无动态CRT、无delay import。gallery.dll SHA256：af9aaf5a5b2770632eaa7baa8d65cb02c773edb057bb694cf6e7960370f6bef4。

| 检查 | 结果与覆盖 | 证据文件（本目录evidence/） |
| --- | --- | --- |
| 完整构建 | exit0，0个C/LNK警告，最终exe hash与PE审计一致 | ui-redesign-build.log |
| backend集成 | exit0；配置、五尺寸、收藏、模式/暂停tick、删除、锁冲突、迁移回滚、worker OOM恢复、代理/TLS超时/取消/退出 | ui-redesign-backend_integration_test.log |
| theme集成 | exit0；现代/兼容、整库/收藏/尺寸、Unicode名称、坏包/非法JPEG/slot/name、重试/同名保护 | ui-redesign-theme_integration_test.log |
| network smoke | 仅build-only编译exit0；未重新下载三源15图；本地异常网络测试在backend执行 | ui-redesign-network_smoke_test.log |
| preview基准 | 3次exit0；位图身份/target恢复/对比度；>4MiB样本4,211,824B逐字节保持；原尺寸保存导出 | ui-redesign-preview.log、repeat2/3.log |
| UI场景 | 112条PASS；38帧；主窗/工作台无子控件，主题2Edit/位置1Edit；空集/焦点/暂停/托盘 | ui-results.log、ui-scenario.txt |
| 独立核验 | 110项PASS；9资源RGBA、30图标hash、核心文件、PE、几何及非黑帧 | ui-redesign-verification.json |
| 运行包 | ZIP CRC和逐文件SHA256相等；不含测试EXE、夹具、用户配置 | package.json、包内manifest.json |

截图方法：Computer Use激活失败GetCursorPos E_ACCESSDENIED；WGC捕获失败CreateForMonitor 0x80070057。最终从实际HWND同一个ID2D1HwndRenderTarget经ID2D1GdiInteropRenderTarget读回D2D帧，再合成三处允许的真实Edit WM_PRINT并由WIC写PNG。GDI_COMPATIBLE/RETAIN_CONTENTS仅ui-test启用。图像不是HTML/生图，也不是成功的外部WGC屏幕抓取。

UI驱动调用真实窗口命令/消息和后端，不是外部鼠标端到端操作。DPI图由合成WM_DPICHANGED覆盖125/150/200%，资源恢复由WM_DISPLAYCHANGE触发，不代表真实双屏拖拽/RDP验收。全部PNG均有尺寸/颜色方差/hash校验，核心页面与新增托盘/路径提示已逐图查看。

## 10. 实际程序完整图册

全屏截图来自当前测试显示器2736×2904物理矩形，应用铺满该显示器；未新增竖屏专用布局。点击图片可查看原始像素。

### 图01 · 当前壁纸·深色

![当前壁纸·深色](images/home-dark.png)

### 图02 · 当前壁纸·浅色

![当前壁纸·浅色](images/home-light.png)

### 图03 · 当前壁纸·Sage兜底

![当前壁纸·Sage兜底](images/home-sage.png)

### 图04 · 设置·上半区

![设置·上半区](images/settings-top.png)

### 图05 · 设置·下半区

![设置·下半区](images/settings-bottom.png)

### 图06 · 图库完整路径提示

![图库完整路径提示](images/full-path-tooltip.png)

### 图07 · 关于

![关于](images/about.png)

### 图08 · 工作台·深色

![工作台·深色](images/workbench-dark.png)

### 图09 · 工作台·浅色

![工作台·浅色](images/workbench-light.png)

### 图10 · 工作台·虚拟滚动

![工作台·虚拟滚动](images/workbench-scroll.png)

### 图11 · 原图导出分裂菜单

![原图导出分裂菜单](images/image-export-menu.png)

### 图12 · 首页模式菜单

![首页模式菜单](images/mode-menu.png)

### 图13 · 图标悬停提示

![图标悬停提示](images/tooltip.png)

### 图14 · 主题导出·现代格式

![主题导出·现代格式](images/theme-modern.png)

### 图15 · 主题导出·兼容格式

![主题导出·兼容格式](images/theme-compatible.png)

### 图16 · 主题导出·深色

![主题导出·深色](images/theme-dark.png)

### 图17 · 主题导出完成

![主题导出完成](images/theme-result.png)

### 图18 · 图库位置

![图库位置](images/gallery-location.png)

### 图19 · 跨端快捷指令

![跨端快捷指令](images/ios-shortcuts.png)

### 图20 · 删除壁纸·第一步

![删除壁纸·第一步](images/delete-step1.png)

### 图21 · 删除壁纸·第二步

![删除壁纸·第二步](images/delete-step2.png)

### 图22 · 清空收藏·第一步

![清空收藏·第一步](images/clear-step1.png)

### 图23 · 清空收藏·第二步

![清空收藏·第二步](images/clear-step2.png)

### 图24 · 空收藏筛选·详情清空

![空收藏筛选·详情清空](images/empty-favorites.png)

### 图25 · 空收藏切模式拦截

![空收藏切模式拦截](images/empty-mode-notice.png)

### 图26 · 未入库壁纸收藏询问

![未入库壁纸收藏询问](images/unimported-favorite.png)

### 图27 · 首次启动询问

![首次启动询问](images/first-run.png)

### 图28 · 首次关闭提示

![首次关闭提示](images/first-close.png)

### 图29 · 受控离线提示态

![受控离线提示态](images/offline-notice.png)

### 图30 · 托盘菜单

![托盘菜单](images/tray-menu.png)

### 图31 · 隐藏主窗后的托盘菜单

![隐藏主窗后的托盘菜单](images/tray-hidden-menu.png)

### 图32 · 全屏查看器·悬浮控制

![全屏查看器·悬浮控制](images/viewer-controls.png)

### 图33 · 全屏查看器·淡隐后

![全屏查看器·淡隐后](images/viewer-immersive.png)

### 图34 · 主窗·合成125% DPI

![主窗·合成125% DPI](images/main-dpi-125.png)

### 图35 · 主窗·合成150% DPI

![主窗·合成150% DPI](images/main-dpi-150.png)

### 图36 · 主窗·合成200% DPI

![主窗·合成200% DPI](images/main-dpi-200.png)

### 图37 · 工作台·合成150% DPI

![工作台·合成150% DPI](images/workbench-dpi-150.png)

### 图38 · 主题窗·合成150% DPI

![主题窗·合成150% DPI](images/theme-dpi-150.png)

## 11. 后续验收与已知取舍

| 级别 | 项目 | 回归方法/当前范围 |
| --- | --- | --- |
| P0 | Win7 SP1无Platform Update | 待实机逐页启动、字体回退、深浅色、图库/主题/查看器；当前为API/PE基线检查 |
| P0 | 大图库+4K导出压力 | 待500–2000张独立照片持续滚动/切图/导出；采样PrivateBytes、WorkingSet、VA及失败恢复 |
| P1 | 真实多屏/负坐标/DPI | 代码有owner monitor、工作区和WM_DPICHANGED；待真实异DPI跨屏/副屏托盘 |
| P1 | RDP/锁屏/显卡重置 | 受控target重建通过；待实际D2DERR_RECREATE_TARGET恢复 |
| P1 | 冷启动与后端抖动 | 保留三次全部样本；后续独立分段跟踪工厂/字体/索引/提取；本轮未改后端实现 |
| P1 | 无障碍/IME实机 | Tab/Shift+Tab、Enter/Space、Esc、菜单方向键、原生Edit已接入；未做完整UI Automation/读屏和外部IME输入测试 |
| P2 | 精确导出进度 | 现为真实忙态活动条；待后端进度回调后改为逐张/逐字节百分比 |

本轮用户界面不暴露降采样/main.theme/原型/未实现等开发文案。本报告保留工程口径。未执行旧软件迁移、自启机制重写、提交或推送。

## 12. 复现与包校验

```powershell
$env:STOUTWALL_OUT="$PWD/build/ui-redesign/bin"
$env:STOUTWALL_OBJ="$PWD/build/ui-redesign/obj"
cmd /d /c build.cmd
cmd /d /c tools\run_backend_integration_test.cmd
cmd /d /c tools\run_theme_integration_test.cmd
cmd /d /c tools\run_preview_benchmark.cmd
python -B tools/audit_product_pe.py build/ui-redesign/bin build/ui-redesign-pe.json
tools/run_ui_acceptance.ps1
# 等待新隔离根中的ui-results.log出现RESULT PASS，再以实际根路径替换<ROOT>
python -B tools/verify_ui_artifacts.py build/ui-redesign/bin <ROOT> build/ui-redesign-verification.json
python -B tools/package_ui_redesign.py <ROOT>
```

ZIP：StoutWall-1.1.9.2611B-UI-20261129.zip；64,353,626 B；SHA256：b02ff248d4d72eee0aef21e87d2add52d790694dd57bcf26c838facbb9f587c3。解压后共15个文件，65,642,997 B。主程序826,880 B；assets.dll 283,648 B；GalleryBase.EDT 62,590,577 B占大部分，作为初始图库兼容数据保留。
