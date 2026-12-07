# StoutWall 1.1.9.2611B：UI修整、性能排查与功能验收报告

2026-12-01 · PE四段版本1.1.9.2611 · x86 · Windows 7 SP1兼容目标

本报告对应本轮源码和最终运行包，覆盖按钮布局、模式说明、菜单、五尺寸、图库和切图性能、故障兜底及完整页面图录。本轮未提交或推送Git。文中的“通过”仅指明确列出的验证层级。

## 1. 交付结论与阅读方法

已完成本轮截图批注涉及的UI调整，并优化兼容层上方的读取、缓存和预取实现；保留gallery.dll及DDT/EDT格式。主窗560×620 DIP、工作台1040×660 DIP和原有固定模态窗口保持，继续采用Direct2D 1.0 + DirectWrite 1.0。新增手机尺寸选项是按本轮最新要求恢复，不引入窄屏窗口或竖向卡片布局。

建议先读第2节变更清单、第4节性能数据及第10节未闭环项目，再打开第12节全部实机帧图录。HTML与PDF为同一份报告；单文件HTML内嵌所有截图，便于直接转交。源代码定位均为生成报告时的仓库相对路径和1起始行号。


| 交付项 | 内容 / 结果 |
| --- | --- |
| 运行包 | StoutWall-1.1.9.2611B-UI-20261201.zip；完整解压后运行；另附隔离查看入口 |
| 版本核验 | 从最终EXE的VERSIONINFO实际读取：产品1.1.9.2611B，文件1.1.9.2611 |
| 全量构建 | /W4 /WX，编译和链接0 warning；日志evidence/build.log |
| 界面回归 | 核心112项 / 专项68项 / 真实图库副本49项；共68张实际程序帧截图 |
| 独立产物审查 | 109项通过；PE、固定DIP、图标、业务资源像素等验证；与UI检查存在覆盖交集，不重复计为独立业务功能 |
| 业务与在线链路 | backend、theme、preview、三源15张原图、真实在线五尺寸入库收藏导出均通过 |
| 原图库保护 | D盘560个文件，1,408,936,386 B；无新增/缺失/内容或mtime变化 |
| 仍需后续验收 | 应用缓存冷态仍约15.4秒；真实D库独占打开-3；实际桌面动画、物理输入、Win7、多屏和RDP尚未闭环 |

## 2. 本轮逐项变更与源码证据

| 用户问题 / 要求 | 本轮实现 | 精确位置 |
| --- | --- | --- |
| 图标文字偏左、尾部空白 | 用DWrite实际测宽，图标+6DIP间距+文字作为整体居中；按钮按现有固定窗口收紧。普通操作按钮统一走同一原语 | `src/ui/UiPrimitives.cpp:33` |
| 下拉列表过宽 | 按标题/副文实际测宽，160–420DIP限宽并受工作区限制；格式名称和扩展名分行。下拉项目保持常规左对齐，箭头/勾选独立对齐 | `src/ui/UiPopup.cpp:61` |
| 首页规格角标 | 文本实测宽+两侧8DIP留白，居中显示；手机规格完整显示 | `src/ui/MainWindow.cpp:22` |
| 每日模式不需要上一张/下一张 | 首页与托盘均不绘制；图库/收藏按实际数量控制可用性 | `src/ui/MainWindow.cpp:33`；`src/ui/UiApp.cpp:143` |
| 模式名称与设置一致 | 统一为每日一图模式、壁纸库模式、收藏模式；首页同时显示图标、名称、箭头 | `src/ui/UiApp.hpp:12` |
| 暂停后黄色实心播放图标 | 增加Fluent Play Regular透明图标，用空心播放轮廓和柔和选中底色，取消黄色实心效果 | `src/ui/MainWindow.cpp:34` |
| 新增三模式说明 | 设置运行模式旁Info图标；悬停显示三行简述，点击打开三模式介绍；弹窗前关闭菜单与Tooltip | `src/ui/MainWindow.cpp:48`；`src/ui/MainWindow.cpp:83` |
| 所有尺寸缺少1080×1920 | 统一五尺寸数组接入桌面、工作台、主题与原图导出；4K界面显示仍限1080p；手机图在横框内完整contain | `src/ui/UiApp.hpp:10` |
| 工作台详情松散 | title/description/作者/日期/thID按实际测高连续排布；长文本内部滚动；版权入口可点并显示完整链接提示；无来源字段 | `src/ui/WorkbenchWindow.cpp:32` |
| 独立浏览尺寸 | 仅改变工作台显示源，不改桌面应用尺寸；原图主导出按工作台所选尺寸 | `src/ui/WorkbenchWindow.cpp:48` |
| 主题格式/颜色/文案 | 格式菜单紧凑，旧版18色名称恢复；现代/兼容颜色标签联动；深色选项简写深色模式；保存路径旁浏览保留 | `src/ui/UiApp.hpp:14`；`src/ui/ModalDialogs.cpp:55` |
| 托盘顶部信息不全 | 标题、©作者、description三行，顶部可开版权页，整体适当加宽并受屏幕工作区限制 | `src/ui/UiApp.cpp:141` |
| 三模式收入子菜单 | 真正二级D2D菜单，左右键进入/返回，Esc/外点/失焦关闭；无关闭本菜单历史补丁 | `src/ui/UiPopup.cpp:79` |
| 打开主窗口图标 | 改用Fluent Window Regular，不再用图片图标 | `src/ui/UiApp.cpp:150` |
| 刷新工作台效果可疑 | 改为后端关闭/重开并重新读取索引，重建序列与预览，不仅清UI位图 | `src/ProductBackend.cpp:1030` |
| 损坏项会显示上一张图 | 后端损坏选择返回空显示源，Frame清掉旧解码帧；首页给出预览暂不可用。显式应用失败保留当前，自动轮播有界跳过 | `src/ui/UiApp.cpp:39`；`src/ui/MainWindow.cpp:18` |

所有按钮并未改成内容决定整个窗口的流式布局：固定DIP窗口内按语义给定宽度，按钮内容整体居中；菜单与角标按实际文字宽度自适应。表单值、列表项、复选文字和正文按阅读习惯左对齐。模式信息Tooltip高度按三行内容扩展，避免把三种模式挤进26DIP单行。

## 3. 切换桌面壁纸的官方接口与淡入淡出边界


正式路径位于`src/Platform.cpp:192`：验证文件后运行时激活DesktopWallpaper COM，使用IDesktopWallpaper::SetWallpaper(NULL, path)；接口不存在或调用失败则回退SystemParametersInfoW(SPI_SETDESKWALLPAPER)。没有静态导入Win8新入口，也未改变Win7编译目标。

必须区别“使用官方多显示器/幻灯片接口提供的SetWallpaper”与“把整个播放列表交给Windows自动计时”：本轮采用前者，仍由StoutWall维护唯一调度器、暂停状态、顺序和收藏筛选；没有调用SetSlideshow/SetSlideshowOptions另起系统轮播。否则会产生软件暂停但系统继续换图、随机顺序与当前元信息不同步等双调度风险。

为避免Shell按固定文件名复用旧图，`src/ProductBackend.cpp:563`使用原JPEG内容哈希生成不可变路径，保留最近8个准备文件；兼容保存文件Current_Wall.jpg仍在。同图同尺寸同字节不重复写/应用。

微软官方文档明确SetWallpaper的最低客户端为Windows 8，NULL monitorID作用于全部显示器；SetSlideshow则设置一个图像集合。所查文档没有承诺SetWallpaper必定播放淡入淡出，因此不能把接口切换等同于动画已验收。此次未在真实桌面上确认过渡动画，Windows视觉效果、Shell状态等影响也未做对照，留待手动验收。

官方资料（2026-12-01核对）：[SetWallpaper](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-idesktopwallpaper-setwallpaper)、[SetSlideshow](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-idesktopwallpaper-setslideshow)、[SetSlideshowOptions](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-idesktopwallpaper-setslideshowoptions)。本节API行为来源于官方文档，实际应用链与回退路径为静态代码分析结论；本轮性能表不含真实桌面调用耗时。

## 4. 加载过慢：根因、修改与定量对比

### 4.1 测试对象与统计口径

测试机Windows 10.0.26300；相同x86构建路线。真实图库来自D:/StoutWallGallery的完整字节副本：560个物理文件、1,408,936,386 B，其中557个DDT/EDT文件、1,408,503,516 B；gallery.dll实际索引275条。文件数量不等于有效壁纸数量。原库独占打开返回-3，未强制解除锁定、未停止用户程序，失败原因尚未进一步分离为权限或共享条件。

“冷”均指新隔离数据根、应用缓存未建立，未清Windows文件缓存；“热”指相同运行/缓存已建立。下表是同机本轮一组前后结果，不是统计显著性结论，也不是磁盘硬件冷启动。性能基准与编译顺序执行，无并行编译干扰。工作台结构首帧与全部索引/图片就绪是不同指标。


| 真实275条压力指标 | 修改前 | 修改后 | 解释 / 样本 |
| --- | --- | --- | --- |
| 后端初始化 | 31,692.259 ms | 15,424.904 ms | 应用缓存冷态；单次，缩短约51.3%，仍偏慢 |
| 缓存重开初始化 | 无同口径值 | 232.241 ms | 单次；缓存必须在兼容层关闭后才能可靠建立 |
| 单记录元数据P50 / P95 | 93.570 / 176.986 ms | 58.685 / 99.732 ms | 275条；减少DLL字段调用次数 |
| 1080p源提取P50 / P95 | 44.055 / 61.302 ms | 46.611 / 59.758 ms | 275条；原兼容层提取无实质提速 |
| 冷UHD下一张P50 / P95 | 847.781 / 1,267.104 ms | 717.258 / 1,042.642 ms | 24次；no_desktop，不含实际Shell应用 |
| 预取完成后UHD下一张P50 / P95 | 无同口径值 | 23.425 / 27.665 ms | 24次；最大仍1,039.158ms，不能只报告中位数 |
| 预取本身P50 / P95 | 无 | 1,009.203 / 1,176.940 ms | 24次；成本移到提前准备，未凭空消失 |
| 暂停操作P50 / P95 | 7.963 / 9.405 ms | 8.339 / 10.335 ms | 12次；无显著改善宣称 |

| 真实库preview基准 | 修改前 | 修改后 | 口径 |
| --- | --- | --- | --- |
| 首次进入图库模式 | 1,161.205 ms | 836.267 ms | 同工具单次，含原图读取；不等于骨架首帧 |
| 热切图库模式P50 / P95 | 33.070 / 55.236 ms | 16.250 / 18.815 ms | 15次 |
| 热选中预览P50 / P95 | 4.795 / 8.135 ms | 3.183 / 3.667 ms | 25次 |
| 1080p显示源解码P50 / P95 | 17.939 / 18.846 ms | 16.610 / 17.525 ms | 15次；像素8,294,400 B |
| UHD原图解码P50 / P95 | 74.298 / 83.268 ms | 62.130 / 67.521 ms | 15次；仅基准对照，界面仍用显示源 |
| 进程首个主窗创建+首绘 | 943.177 ms | 566.704 ms | 单次，含首个D2D设备等冷开销 |
| 主窗后工作台结构首帧 | 35.293 ms | 34.226 ms | 单次；不包含全部后端初始化/缩略图到齐 |
| 查看器复用帧首绘 | 43.036 ms | 22.767 ms | 单次；并非重新解码4K原图 |
| 查看器模式重绘P50 / P95 | 1.297 / 3.542 ms | 0.412 / 0.964 ms | 40次，保留ID2D1Bitmap |

原前置审计中的407.7ms查看器首绘和10.86ms模式重绘属于更早的渲染路径，不与本轮修改前真实HWND基准混用。本表把本轮baseline与final原样对照，完整日志见evidence/pressure-baseline.log、pressure-verified.log、baseline-real.log、preview-real-final.log。压力后端峰值工作集104,841,216 B；真实库UI滚动峰值156,762,112 B，属于不同进程/场景，不能互作同口径峰值。

### 4.2 调用链与瓶颈定位


| 问题与真实原因 | 调用链 / 证据 | 本轮措施与剩余成本 |
| --- | --- | --- |
| 冷读索引：每条记录的字段经gallery.dll逐次取出，调用成本远大于UI绘制 | Initialize → LoadRecords → Library_GetRecord → Field；`src/Library.cpp:87`；`src/ProductBackend.cpp:358` | 常见字段用8192B栈缓冲单次读，长字段不足才扩容重试；不再每字段先询长度再读取。冷读275条仍约15秒 |
| 修改收藏等原先可能触发全库重读 | `src/ProductBackend.cpp:920`；`src/ProductBackend.cpp:654` | 收藏/删除/清收藏增量更新内存记录；新入库校验数量和末条再追加，否则回退全读 |
| 重复选中/切图反复从EDT提取同原图 | `src/ProductBackend.cpp:387`；`src/OriginalImageCache.hpp:14` | 原JPEG内存16MiB+磁盘128MiB缓存，路径/日期/尺寸/源EDT大小mtime构成key，checksum/长度校验；原图不重编码 |
| 下一张既要读4K原图又要读显示源 | `src/ProductBackend.cpp:1195`；`src/ui/UiApp.cpp:91` | 在同一兼容层线程提前准备下一张原尺寸和1080p；单次DLL调用不可抢占，提前连续点击仍可能排队 |
| UI快照重复昂贵查找/提取 | `src/ui/UiApp.cpp:41`；`src/ProductBackend.cpp:536` | 后端快照直接给入库状态；按日期/尺寸缓存选中源；UI仅持有有限解码帧 |
| 五尺寸联网入库串行等待 | `src/ProductBackend.cpp:664` | 最多固定5路下载，结束后回到同一DLL线程提交入库；真实线上完整收藏入库1,836.107ms，单次网络结果非上界 |
| 查看器切模式不该重新上传位图 | `src/ui/ViewerWindow.cpp:4` | 复用已解码显示帧和保留bitmap，仅更新绘制矩阵/平铺brush；目标使用IMMEDIATELY |
| 损坏图片造成图片/元数据错配或轮播失败 | `src/ProductBackend.cpp:543`；`src/ui/UiApp.cpp:39` | 真实库20260826无法解码；清旧图、保留说明；显式应用失败不提交当前状态；轮播有界尝试跳过 |

### 4.3 缓存正确性与生命周期修正

本轮额外发现兼容层打开期间会独占DDT：若此时计算源指纹，元数据缓存实际上不能建立。已在`src/ProductBackend.cpp:850`将指纹读取放在Library_OpenW之前，在关闭后保存缓存；SaveRecordCache在libraryOpen时不写，Shutdown/析构完成关闭后才保存。首次资格只消费一次，显式ReloadLibrary始终重新读取DLL。

缓存只存兼容层返回的SWL_Record，不解释或改写DDT/EDT。`src/GalleryMetadataCache.hpp:22`校验magic、记录尺寸、count≤8000、文件精确长度、所有DDT名称/内容指纹、payload checksum及定长字符串终止。坏缓存直接丢弃回到兼容层读取。原JPEG缓存也验证header/长度/checksum并用临时文件替换；缓存异常不会使原本可读的图库失效。后台集成测试覆盖截断缓存、收藏持久化、外部DDT变化、显式刷新和重开失效。

## 5. 真实图库压力、x86内存与数据保护

### 5.1 实测范围

真实源库未迁移、未清空、未改正式配置。完整副本执行275条元数据和显示源扫描、24次冷UHD切图、24次预取后切图、12次暂停、坏图恢复及重开；UI执行28次快速大幅滚动和反向返回、模拟150%/200%DPI、WM_DISPLAYCHANGE资源恢复、手机尺寸切换。UI流程约75.06秒，退出码0，49项检查通过。

结束后重新对源D库全部560文件核对：新增0、缺失0、内容变化0、mtime变化0。证据evidence/original-gallery-before.json与original-gallery-content-check-final.json。UI截图里的275条/37收藏是副本当时状态，不是按EDT文件个数推算。


| 内存/磁盘项目 | 数量与预算 / 实测值 | 生命周期与说明 |
| --- | --- | --- |
| 100%缩略像素 | 264×148×4=156,288 B；64张约9.54MiB | WIC先缩放到图卡物理像素；上传D2D后释放pending CPU缓冲 |
| 200%缩略像素 | 528×296×4=625,152 B；64张约38.16MiB | 实际解码保持源比例，可能差1行；48MiB和64张双阈LRU |
| 任务与过时代际 | 每批最多2张；滚动改变generation | 尚未开始/已经完成的旧结果丢弃；正在DLL调用的单项无法强行中止 |
| 1080p CPU显示帧 | 8,294,400 B=7.91MiB/帧 | 当前/选中/worker/查看器有限共享；为恢复保留有限帧，不声称所有CPU帧上传后均释放 |
| 原JPEG RAM缓存 | 16MiB目标预算 | 压缩字节，独立于UI缩略图；当前原图与瞬时返回副本还会另占内存 |
| 原JPEG磁盘缓存 | 128MiB目标预算；单项接受上限64MiB | 磁盘LRU、原始字节，非进程RAM预算；删除失败等文件系统异常不承诺严格硬上限 |
| 真实库滚动峰值工作集 | 156,762,112 B = 149.50MiB | 75秒流程的OS进程峰值工作集 |
| 真实库最大采样PrivateUsage | 113,938,432 B = 108.66MiB | 离散采样最大值，不是严格全程虚拟地址峰值 |
| 地址空间 | /LARGEADDRESSAWARE未启用，仍按x86默认2GiB预算 | 无升级x64；没有实测2000条独立图片叠加4K主题导出 |

缩略图实现：`src/ui/UiIcons.cpp:30`的WIC Fant缩放；`src/ui/WorkbenchWindow.cpp:59`仅请求可见区，每批2张；`src/ui/WorkbenchWindow.cpp:58`校验generation；`src/ui/WorkbenchWindow.cpp:60`执行64张/48MiB双阈值；上传后reset pending。缓存预算只约束该缓存，不是全进程RSS或VA上界。

## 6. 深度功能复核矩阵

验证层级：B=真实后端集成（隔离夹具）；N=实际联网；U=真实程序中的场景驱动/消息命中及D2D帧；S=静态源码分析；M=仍需真实系统交互。U不是桌面鼠标自动化，也不能替代IME、浏览器和Shell验收。


| 功能 / 边界 | 本轮结果 | 层级 / 证据 |
| --- | --- | --- |
| 三运行模式与空集合 | 0/1条图库、稀疏收藏、空收藏拦截；拒绝后模式/单选态不残留 | B+U；backend-final.log；core-ui-results.log |
| 每日一图手动刷新 | 真实当日元数据拉取成功；不自动保存时保持未入库；暂停不被显式刷新解除 | N+B；live-backend-final.log |
| 未入库收藏 | 确认取消回滚由UI受控状态验证；真实收藏触发五尺寸入库，成功后才提交收藏/入库状态 | U+N+B；unimported-favorite；live-backend-final.log |
| 五尺寸与重复入库 | 五尺寸全部导出逐字节一致；重复StoreLatest不增加条数 | N+B；live-backend-final.log |
| 暂停与轮播调度 | intervalMs=0；暂停tick不换图；更改模式/频率同步；显式动作不偷偷恢复自动计时 | B+U；backend-final.log；core-ui-results.log |
| 图库顺序/随机与收藏随机 | 保留原随机序列语义；修正收藏必须随机及周期边界相邻重复；2收藏tick回归通过 | B；SequenceRandom及backend-final.log |
| 上一张/下一张 | 每日隐藏；图库/收藏数量不足禁用；失败应用保留状态，坏项有界跳过 | B+U；pressure-verified.log、detail-ui-results.log |
| 图库当前桌面标记 | 仅已入库当前壁纸标记，不设当前使用页签 | U+S；工作台截图与currentInLibrary快照 |
| 工作台全部/收藏筛选 | 不改全局模式；空筛选清空右侧选中，不残留旧详情 | B+U；empty-favorites截图与core-ui-results.log |
| 工作台收藏/删除/清空 | 收藏提交后刷新；删除保留至少2条约束；两步危险确认，默认取消；清空只移除标记 | B+U；四张确认图、backend-final.log |
| 工作台应用壁纸 | 必要时询问切换模式；失败不提交当前/配置；测试模式不改真实桌面 | B+U；backend-final.log；真实Shell为M |
| 五尺寸/全部原图导出 | 当前预览尺寸主按钮导出，Split菜单额外规格和全部详情；尺寸/原字节保真 | B+U；backend/theme/live测试 |
| 重新读取图库 | 关闭重开DLL、重读外部修改、缓存失效、序列和选中更新 | B+U；新增backend CheckRefinement与refreshed-workbench |
| 三壁纸源测试 | 三个公开源元数据成功、15种图像下载校验成功；UI测试入口异步返回 | N+B+U；network-live.log；实际源按钮延迟不作为总体上界 |
| 网络超时/取消/失败保存 | 本地代理拒绝、CONNECT/TLS停滞、期限、下载取消、旧目标保留；未断开宿主网络 | B；backend-final.log，网络不可用截图为受控提示 |
| 主题包现代/兼容 | 收藏×2格式×5尺寸参数/原图校验、整库UHD、单收藏、中文名、防覆盖、非法输入/坏归档/重试 | B；theme-verified.log |
| 主题UI与导出过程 | 范围/格式/尺寸/间隔/填充/18色/联动/名称/路径/浏览；忙时锁输入，结果复核成品非空 | U+B+S；theme系列截图；目录浏览取消为S/M |
| 图库位置/迁移 | 迁移冲突、源锁失败回滚、字节一致重试通过；本轮未实际迁移D库 | B+U；backend-final.log、gallery-location |
| 目录/文件选择取消 | 选择返回空串立即return，保留原路径；系统对话框物理取消未操作 | S；ModalDialogs；M待验收 |
| 明暗/强调色/对比度 | 浅深/青瓷绿、系统能力裁剪、WCAG对比度断言、Interface.ini偏好 | U+S；preview基准、浅深截图；Win7能力为M |
| 字体/图标与旧品牌 | DWrite字体回退；旧花形图标；32个内嵌Fluent PNG，无图标字体依赖 | 产物审查+S；109检查与resources明细 |
| 快捷指令/帮助/反馈 | 双二维码、复制链接、教程；反馈main@ybjun.com；隔离模式只记外链/复制日志 | U+S；ios/about截图；真实剪贴板/默认浏览器为M |
| 首启/首关/托盘驻留 | 提示/偏好与First更新；主窗隐藏后托盘可唤起；托盘不可用保留主窗 | U+S；first-run、first-close、tray-hidden-menu |
| 托盘完整菜单 | 顶部标题作者说明；每日隐藏前后；暂停/收藏/保存/刷新；三模式子菜单；主窗/退出 | U+S；detail/core截图，原生任务栏鼠标路径为M |
| 设置模式介绍 | Info命中、Tooltip绑定、点击说明、弹窗前清浮层；真实350ms悬停仍需鼠标验收 | U+S；detail-ui-results.log，mode-info-tooltip、mode-information |
| 查看器 | 四显示模式、保留bitmap、淡隐、Esc/双击/右键、受控设备恢复 | U+S；preview-real-final.log；真实副屏和RDP为M |
| 工作线程异常 | bad_alloc后续任务可执行；UI入队失败/资源错误兜底 | B+S；backend-final.log；TaskRunner |
| 开机自启 | 仅单个开关保存界面偏好；未写注册表/任务计划 | B+U+S；保持用户既定边界，不宣称系统自启机制已重做 |
| 退出 | 确认后停调度、停止worker、关闭DLL、保存缓存、移除托盘 | B+U+S；UI场景正常退出与cache重开 |

不开放七日壁纸、主题手动选图和停用合集站；取消旧主题导出测试提示。未新增自启写入，不重写或反编译gallery.dll。本轮保持业务功能的同时允许优化ProductBackend/Library/Platform实现，因此不沿用上一轮“所有后端源码完全不变”的旧报告表述。

## 7. 设备资源、DPI与Windows 7硬兼容


| 项目 | 当前证据 | 结论边界 |
| --- | --- | --- |
| 渲染基线 | `src/ui/UiWindowBase.cpp:83`；UiIcons共享D2D/DWrite/WIC工厂 | ID2D1HwndRenderTarget、DWrite1.0、WIC；未引入DeviceContext/Effects/DirectComposition |
| D2D资源丢失 | `src/ui/UiWindowBase.cpp:91`；OnResourcesLost清图标/图刷/工作台cache/查看器bitmap | 受控WM_DISPLAYCHANGE/目标重建通过；不是实际RDP断连、锁屏和驱动重置验证 |
| DPI声明 | resources/app.manifest：PerMonitorV2,PerMonitor及dpiAware=true/pm | Win7读取旧声明；真实系统兼容需要Win7运行测试 |
| DPI响应 | `src/ui/UiWindowBase.cpp:108` | 重设矩形/SetDpi、布局与Edit字体；125/150/200%消息模拟通过，未真实跨屏拖拽 |
| 多显示器/托盘位置 | Viewer取触发窗口所在监视器rcMonitor；Popup限制rcWork并支持负坐标 | 静态分析+受控布局；真实负坐标副屏、独立DPI任务栏为待验收 |
| 系统新入口 | DPI、DWM深色/圆角/强调色等动态GetProcAddress；DesktopWallpaper运行时COM探测 | 导入表黑名单通过，不等于全部Win7运行路径已认证 |
| 字体与系统外观 | Microsoft YaHei UI → Microsoft YaHei → Segoe UI；旧系统不显示跟随系统项 | 字体族选择/系统能力判断为S；Win7无DWM、服务器实际行为待实机 |

## 8. 资源、构建与运行包体积

| 文件 | 字节 | MiB | PE子系统 | 静态导入审查 |
| --- | --- | --- | --- | --- |
| StoutWall.exe | 909,824 | 0.868 | 6.01 | x86；无动态CRT/黑名单新系统API |
| assets.dll | 284,672 | 0.271 | 6.00 | x86；无动态CRT/黑名单新系统API |
| gallery.dll | 815,104 | 0.777 | 4.00 | x86；无动态CRT/黑名单新系统API |
| 7za.exe | 949,248 | 0.905 | 6.01 | x86；无动态CRT/黑名单新系统API |
| cabarc.exe | 114,688 | 0.109 | 4.00 | x86；无动态CRT/黑名单新系统API |

assets.dll现为284,672 B（278 KiB），32项Fluent图标+9项旧业务资产，共41项；小于400KB。旧9项已经以RGBA逐像素/ICO各帧比对无损压缩，本轮新增空心Play和Window两个图标及MIT许可。上一轮清理的历史源码/payload保持移除，不把本轮缓存新增误称为旧UI复刻线。

| 旧业务资源ID | 当前文件 | 像素/格式 | 旧字节 → 新字节 | 核验 |
| --- | --- | --- | --- | --- |
| IMG/icon | product/legacy-icon.ico | 256×256 ICO | 432,254 → 51,860 | RGBA/ICO帧相等 |
| IMG/nopic | product/legacy-1.png | 496×280 PNG | 8,680 → 8,680 | RGBA/ICO帧相等 |
| XML/_启动窗口/图片框EX5/扩展属性数据/0 | product/legacy-2.png | 177×178 PNG | 11,139 → 9,842 | RGBA/ICO帧相等 |
| XML/_启动窗口/图片框EX4/扩展属性数据/0 | product/legacy-3.png | 311×313 PNG | 71,321 → 57,294 | RGBA/ICO帧相等 |
| XML/_启动窗口/图片框EX3/扩展属性数据/0 | product/legacy-4.png | 1710×624 PNG | 4,268,298 → 112,452 | RGBA/ICO帧相等 |
| XML/_启动窗口/图片框EX2/扩展属性数据/0 | product/legacy-5.png | 256×256 PNG | 10,697 → 8,643 | RGBA/ICO帧相等 |
| XML/iOS窗口/图片框EX1/扩展属性数据/0 | product/legacy-6.png | 450×450 PNG | 6,427 → 5,142 | RGBA/ICO帧相等 |
| XML/iOS窗口/图片框EX2/扩展属性数据/0 | product/legacy-7.png | 450×450 PNG | 6,458 → 5,162 | RGBA/ICO帧相等 |
| XML/大图窗口/超级按钮EX1/扩展属性数据/0 | product/legacy-8.png | 64×64 PNG | 554 → 424 | RGBA/ICO帧相等 |

最终EXE SHA-256：`f4323931fcf13706a1e0675f1277f53f1c2fcbb160da38d639cd0fdac8700150`。

gallery.dll SHA-256：`af9aaf5a5b2770632eaa7baa8d65cb02c773edb057bb694cf6e7960370f6bef4`，字节保持。

运行包ZIP 64,355,365 B（61.37MiB）；解压后文件共65,727,250 B。大头是GalleryBase.EDT 62,590,577 B（59.69MiB）基础图库，不是可执行代码。主EXE仅909,824 B（约888.5KiB）；不包含测试EXE、不携带D盘私人图库或正式配置。完整文件hash见运行包manifest.json及evidence/package.json。

## 9. 工程模块与复现入口


| 源码文件 | 当前字节 | 职责 |
| --- | --- | --- |
| src/ui/UiPrimitives.cpp | 9,044 | 按钮/测宽/控件绘制与命中 |
| src/ui/UiPopup.cpp | 10,334 | 本轮剥离的菜单/子菜单/Tooltip/浮窗宽度 |
| src/ui/MainWindow.cpp | 13,030 | 三页与模式说明、完整名称、空心播放 |
| src/ui/WorkbenchWindow.cpp | 10,315 | 虚拟两列、详情排版、独立五尺寸、LRU |
| src/ui/ModalDialogs.cpp | 12,905 | 主题/迁移/iOS/危险确认与三个逻辑Edit |
| src/ui/ViewerWindow.cpp | 2,379 | 保留位图四模式与淡隐 |
| src/ui/UiApp.cpp | 23,527 | 后端快照绑定、菜单协调、预取、错误帧清理 |
| src/ui/UiIcons.cpp | 3,966 | 共享工厂、WIC缩放、Alpha着色 |
| src/ui/UiWindowBase.cpp | 13,705 | 固定DIP窗壳、DPI、目标重建与消息 |
| src/ui/UiTheme.cpp | 3,998 | 系统能力、强调色、明暗持久化 |
| src/ProductBackend.cpp | 67,182 | 业务编排、增量记录、原图缓存、预取、坏图回滚 |
| src/Library.cpp | 16,440 | 原DLL桥接、字段读取、路径规范化 |
| src/Platform.cpp | 27,404 | 官方桌面接口及Win7回退、既有主题输出 |
| src/GalleryMetadataCache.hpp | 3,564 | 可丢弃SWL_Record缓存与DDT指纹 |
| src/OriginalImageCache.hpp | 2,885 | 原JPEG磁盘缓存、校验与淘汰 |
| src/PerformanceTrace.hpp | 784 | 仅环境变量启用的阶段CSV |

本轮新增测试/工具：library_pressure_probe、live_backend_smoke_test、run_ui_refinement、run_gallery_stress_ui；扩展backend_integration_test/UiTestDriver/verify_ui_artifacts。ProductBackend仍是较大的编排文件，后续可继续按缓存/播放/导出边界拆分，但不能在功能未确认时盲拆。

复现时使用新的隔离数据根，避免覆盖测试结果；图库副本每次约1.4GB，不要无谓重复复制。原始命令、场景和指标以evidence为准。示例（在项目根目录PowerShell执行；构建先设STOUTWALL_OUT和STOUTWALL_OBJ）：

```powershell
$env:STOUTWALL_OUT="$PWD/build/ui-refinement-20261201/bin"
$env:STOUTWALL_OBJ="$PWD/build/ui-refinement-20261201/obj"
cmd /c build.cmd
tools/run_ui_acceptance.ps1 -Runtime $env:STOUTWALL_OUT -Root build/tests/<new-core-root> -Wait
tools/run_ui_refinement.ps1 -Runtime $env:STOUTWALL_OUT -Root build/tests/<new-detail-root>
cmd /c tools/run_backend_integration_test.cmd
cmd /c tools/run_theme_integration_test.cmd
python -B tools/audit_product_pe.py $env:STOUTWALL_OUT build/<new-pe-result>.json
```

图库压力UI使用run_gallery_stress_ui.ps1对已有隔离库运行。所有UI场景都有ui-scenario.txt和ui-results.log可追溯。在线测试依赖外网，本轮首次默认沙箱DNS失败后，以已授权联网权限重跑通过；未把环境DNS失败伪装成业务通过。

## 10. 未闭环项目与建议优先级


| 优先级 | 尚存问题 / 事实 | 下一步与验收 |
| --- | --- | --- |
| P0 数据与错误态 | 真实库20260826对应EDT仅2560B、预览不可解码；当前已清旧图/应用回滚/轮播跳过 | 保留原文件；如用户需要恢复再单独重下该日期，不能静默修复用户库 |
| P1 冷初始化 | 应用缓存冷态仍15.4秒，不满足秒开索引预期 | 在兼容层串行约束内研究分批元数据和优先当前项、可取消低优先级任务；保留缓存指纹正确性。比较首个可交互时刻与全库就绪，不能混口径 |
| P1 快速连续切图 | 冷Next仍P50 717ms；预取工作约1秒且不可抢占单次DLL调用 | 再做任务优先级/分阶段预取与过时日期丢弃；记录点击到当前图完成端到端，不只报告热路径 |
| P1 桌面动画 | 代码已选官方接口，但未真实验证淡入淡出；SetWallpaper文档无动画保证 | 在正常模式记录旧/新两图、系统视觉效果开关、调用耗时和录像；Win7单独验证SPI回退。若改系统SetSlideshow需先设计暂停/状态同步 |
| P1 原D库连接 | 只读文件可读，但DLL独占打开返回-3；具体原因未定 | 在用户可接受时对进程占用/ACL/目录共享条件做定向排查，再决定正式库路径；本轮未强制解锁 |
| P1 真实系统输入 | Computer Use在当前环境返回GetCursorPos拒绝访问和CreateForMonitor错误，不能可靠输入 | 本轮改用真实HWND场景驱动；后续实际鼠标350msTooltip、菜单外点、IME、复制、系统选择取消、默认浏览器和托盘任务栏需手动验收 |
| P1 兼容实机 | Win7 SP1无Platform Update、真实异DPI/负坐标副屏、RDP断连未实测 | 保留x86和D2D/DWrite1.0；实机逐项跑同场景，不用消息模拟代替 |
| P2 长期与极限负载 | 本次275条、约75秒UI压力，并非2000条长期+4K导出并发 | 补500/2000条独立图长期压力、VA碎片与PrivateUsage峰值、设备丢失循环、取消/退出时资源收敛 |
| P2 工程治理 | ProductBackend仍偏大，缓存与编排耦合仍有继续拆分空间 | 功能固定后按记录仓储/原图缓存/播放调度拆模块；每步保留既有回归，不改变gallery.dll格式 |

## 11. 验证材料索引与使用说明

构建/PE：evidence/build.log、pe-audit-final.json、artifacts-final.json；功能：backend-final.log、theme-verified.log、network-live.log、live-backend-final.log；性能：pressure-baseline.log、pressure-verified.log、pressure-verified-profile.csv、baseline-real.log、preview-real-final.log；UI：core/detail/stress-ui-results.log及对应场景；数据保护：original-gallery-before.json、original-gallery-content-check-final.json；图录与包校验：screenshots.json、package.json。

测试截图来自隔离运行的实际程序HWND/D2D表面读回，不是HTML模拟图或设计生图；可能不包含桌面合成阴影。部分空状态/首启/未入库收藏提示使用受控夹具，不能当作真实断网或自然首启录像。模式介绍Tooltip的截图由真实命中区绑定的文本生成，以保证稳定取帧；未宣称真实系统鼠标350ms悬停已成功。

先解压运行包，双击“查看界面（隔离模式）.cmd”审阅；需要验证实际桌面时再正常运行StoutWall.exe。正常模式会使用专用配置并更换桌面，隔离模式不改桌面与系统自启。主窗口×隐藏到托盘，退出入口在设置/关于/托盘。旧版正式软件与新程序不要同时独占同一图库。

## 12. 全部页面与状态图录（68张）

每张图保留原始像素，不用缩略拼图替代。core为全功能基线，detail为本轮定向修整，stress为275条真实图库完整副本。含模拟DPI图时在标题中明确标注，实际窗口仍为固定逻辑尺寸。


| 序号 | 组别 | 页面 / 状态 | 实际像素 |
| --- | --- | --- | --- |
| 1 | core | 关于页面 | 560×620 |
| 2 | core | 清空收藏：第一次确认 | 420×210 |
| 3 | core | 清空收藏：最终确认 | 420×210 |
| 4 | core | 删除壁纸：第一次确认 | 420×210 |
| 5 | core | 删除壁纸：最终确认 | 420×210 |
| 6 | core | 空收藏筛选与空详情 | 1040×660 |
| 7 | core | 空收藏模式拦截提示 | 420×210 |
| 8 | core | 首次关闭主窗口提示 | 540×540 |
| 9 | core | 首次启动提示 | 420×210 |
| 10 | core | 图库完整路径提示 | 420×46 |
| 11 | core | 图库位置模态窗 | 480×270 |
| 12 | core | 当前壁纸：深色 | 560×620 |
| 13 | core | 当前壁纸：浅色 | 560×620 |
| 14 | core | 当前壁纸：兜底青瓷绿 | 560×620 |
| 15 | core | 原图导出分裂菜单 | 278×238 |
| 16 | core | 跨端快捷指令窗口 | 480×390 |
| 17 | core | 主窗口：125%模拟DPI | 700×775 |
| 18 | core | 主窗口：150%模拟DPI | 840×930 |
| 19 | core | 主窗口：200%模拟DPI | 1120×1240 |
| 20 | core | 首页运行模式菜单 | 160×124 |
| 21 | core | 受控网络不可用提示 | 420×210 |
| 22 | core | 设置：底部动作与图库 | 560×620 |
| 23 | core | 设置：壁纸与播放 | 560×620 |
| 24 | core | 主题导出：兼容格式 | 540×540 |
| 25 | core | 主题导出：深色 | 540×540 |
| 26 | core | 主题导出：150%模拟DPI | 810×810 |
| 27 | core | 主题导出：现代格式 | 540×540 |
| 28 | core | 主题包导出成功结果 | 420×210 |
| 29 | core | 普通图标提示 | 92×26 |
| 30 | core | 主窗口隐藏后的托盘菜单 | 360×442 |
| 31 | core | 托盘菜单：图库模式 | 360×442 |
| 32 | core | 未入库壁纸收藏询问 | 420×210 |
| 33 | core | 全屏查看器：悬浮操作栏 | 2736×2904 |
| 34 | core | 全屏查看器：沉浸态 | 2736×2904 |
| 35 | core | 工作台：深色 | 1040×660 |
| 36 | core | 工作台：150%模拟DPI | 1560×990 |
| 37 | core | 工作台：浅色 | 1040×660 |
| 38 | core | 工作台：网格滚动 | 1040×660 |
| 39 | detail | 本轮关于页面：深色 | 560×620 |
| 40 | detail | 本轮关于页面：浅色 | 560×620 |
| 41 | detail | 紧凑主题格式菜单 | 230×86 |
| 42 | detail | 每日一图首页：深色 | 560×620 |
| 43 | detail | 每日一图首页：浅色 | 560×620 |
| 44 | detail | 每日一图托盘：隐藏前后切换 | 360×366 |
| 45 | detail | 桌面应用：五尺寸选项 | 236×200 |
| 46 | detail | 工作台：五尺寸预览 | 164×200 |
| 47 | detail | 主题导出：五尺寸选项 | 230×200 |
| 48 | detail | 首页完整运行模式名称 | 160×124 |
| 49 | detail | 恢复旧版18色名称 | 230×694 |
| 50 | detail | 模式介绍Tooltip：深色 | 188×61 |
| 51 | detail | 模式介绍Tooltip：浅色 | 188×61 |
| 52 | detail | 三种运行模式说明弹窗 | 420×210 |
| 53 | detail | 手机尺寸预览：深色 | 1040×660 |
| 54 | detail | 手机尺寸预览：浅色 | 1040×660 |
| 55 | detail | 手机尺寸大图查看器 | 2736×2904 |
| 56 | detail | 重新读取后的工作台 | 1040×660 |
| 57 | detail | 本轮设置顶部：深色 | 560×620 |
| 58 | detail | 本轮设置底部：居中按钮 | 560×620 |
| 59 | detail | 本轮设置顶部：模式说明入口 | 560×620 |
| 60 | detail | 本轮主题导出：深色 | 540×540 |
| 61 | detail | 本轮主题导出：浅色 | 540×540 |
| 62 | detail | 托盘运行模式二级菜单 | 180×124 |
| 63 | stress | 真实图库副本：150%模拟DPI | 1560×990 |
| 64 | stress | 真实图库副本：200%模拟DPI | 2080×1320 |
| 65 | stress | 真实275条图库副本：首屏 | 1040×660 |
| 66 | stress | 真实图库副本：尾屏 | 1040×660 |
| 67 | stress | 真实图库副本：手机尺寸预览 | 1040×660 |
| 68 | stress | 真实图库副本：返回首屏 | 1040×660 |

### 图01 · 关于页面

![图01 关于页面](images/core-about.png)

core · 560×620 px · 42,697 B

### 图02 · 清空收藏：第一次确认

![图02 清空收藏：第一次确认](images/core-clear-step1.png)

core · 420×210 px · 7,852 B

### 图03 · 清空收藏：最终确认

![图03 清空收藏：最终确认](images/core-clear-step2.png)

core · 420×210 px · 8,561 B

### 图04 · 删除壁纸：第一次确认

![图04 删除壁纸：第一次确认](images/core-delete-step1.png)

core · 420×210 px · 9,666 B

### 图05 · 删除壁纸：最终确认

![图05 删除壁纸：最终确认](images/core-delete-step2.png)

core · 420×210 px · 8,176 B

### 图06 · 空收藏筛选与空详情

![图06 空收藏筛选与空详情](images/core-empty-favorites.png)

core · 1040×660 px · 21,787 B

### 图07 · 空收藏模式拦截提示

![图07 空收藏模式拦截提示](images/core-empty-mode-notice.png)

core · 420×210 px · 6,055 B

### 图08 · 首次关闭主窗口提示

![图08 首次关闭主窗口提示](images/core-first-close.png)

core · 540×540 px · 30,292 B

### 图09 · 首次启动提示

![图09 首次启动提示](images/core-first-run.png)

core · 420×210 px · 7,444 B

### 图10 · 图库完整路径提示

![图10 图库完整路径提示](images/core-full-path-tooltip.png)

core · 420×46 px · 4,745 B

### 图11 · 图库位置模态窗

![图11 图库位置模态窗](images/core-gallery-location.png)

core · 480×270 px · 12,933 B

### 图12 · 当前壁纸：深色

![图12 当前壁纸：深色](images/core-home-dark.png)

core · 560×620 px · 288,454 B

### 图13 · 当前壁纸：浅色

![图13 当前壁纸：浅色](images/core-home-light.png)

core · 560×620 px · 288,330 B

### 图14 · 当前壁纸：兜底青瓷绿

![图14 当前壁纸：兜底青瓷绿](images/core-home-sage.png)

core · 560×620 px · 288,454 B

### 图15 · 原图导出分裂菜单

![图15 原图导出分裂菜单](images/core-image-export-menu.png)

core · 278×238 px · 4,613 B

### 图16 · 跨端快捷指令窗口

![图16 跨端快捷指令窗口](images/core-ios-shortcuts.png)

core · 480×390 px · 23,896 B

### 图17 · 主窗口：125%模拟DPI

![图17 主窗口：125%模拟DPI](images/core-main-dpi-125.png)

core · 700×775 px · 54,596 B

### 图18 · 主窗口：150%模拟DPI

![图18 主窗口：150%模拟DPI](images/core-main-dpi-150.png)

core · 840×930 px · 69,602 B

### 图19 · 主窗口：200%模拟DPI

![图19 主窗口：200%模拟DPI](images/core-main-dpi-200.png)

core · 1120×1240 px · 138,285 B

### 图20 · 首页运行模式菜单

![图20 首页运行模式菜单](images/core-mode-menu.png)

core · 160×124 px · 4,723 B

### 图21 · 受控网络不可用提示

![图21 受控网络不可用提示](images/core-offline-notice.png)

core · 420×210 px · 5,654 B

### 图22 · 设置：底部动作与图库

![图22 设置：底部动作与图库](images/core-settings-bottom.png)

core · 560×620 px · 32,029 B

### 图23 · 设置：壁纸与播放

![图23 设置：壁纸与播放](images/core-settings-top.png)

core · 560×620 px · 33,818 B

### 图24 · 主题导出：兼容格式

![图24 主题导出：兼容格式](images/core-theme-compatible.png)

core · 540×540 px · 29,171 B

### 图25 · 主题导出：深色

![图25 主题导出：深色](images/core-theme-dark.png)

core · 540×540 px · 30,630 B

### 图26 · 主题导出：150%模拟DPI

![图26 主题导出：150%模拟DPI](images/core-theme-dpi-150.png)

core · 810×810 px · 49,265 B

### 图27 · 主题导出：现代格式

![图27 主题导出：现代格式](images/core-theme-modern.png)

core · 540×540 px · 30,703 B

### 图28 · 主题包导出成功结果

![图28 主题包导出成功结果](images/core-theme-result.png)

core · 420×210 px · 7,223 B

### 图29 · 普通图标提示

![图29 普通图标提示](images/core-tooltip.png)

core · 92×26 px · 1,363 B

### 图30 · 主窗口隐藏后的托盘菜单

![图30 主窗口隐藏后的托盘菜单](images/core-tray-hidden-menu.png)

core · 360×442 px · 16,198 B

### 图31 · 托盘菜单：图库模式

![图31 托盘菜单：图库模式](images/core-tray-menu.png)

core · 360×442 px · 16,198 B

### 图32 · 未入库壁纸收藏询问

![图32 未入库壁纸收藏询问](images/core-unimported-favorite.png)

core · 420×210 px · 8,286 B

### 图33 · 全屏查看器：悬浮操作栏

![图33 全屏查看器：悬浮操作栏](images/core-viewer-controls.png)

core · 2736×2904 px · 4,377,347 B

### 图34 · 全屏查看器：沉浸态

![图34 全屏查看器：沉浸态](images/core-viewer-immersive.png)

core · 2736×2904 px · 4,373,343 B

### 图35 · 工作台：深色

![图35 工作台：深色](images/core-workbench-dark.png)

core · 1040×660 px · 550,751 B

### 图36 · 工作台：150%模拟DPI

![图36 工作台：150%模拟DPI](images/core-workbench-dpi-150.png)

core · 1560×990 px · 1,060,158 B

### 图37 · 工作台：浅色

![图37 工作台：浅色](images/core-workbench-light.png)

core · 1040×660 px · 509,526 B

### 图38 · 工作台：网格滚动

![图38 工作台：网格滚动](images/core-workbench-scroll.png)

core · 1040×660 px · 506,306 B

### 图39 · 本轮关于页面：深色

![图39 本轮关于页面：深色](images/detail-about-refined-dark.png)

detail · 560×620 px · 42,339 B

### 图40 · 本轮关于页面：浅色

![图40 本轮关于页面：浅色](images/detail-about-refined-light.png)

detail · 560×620 px · 42,697 B

### 图41 · 紧凑主题格式菜单

![图41 紧凑主题格式菜单](images/detail-compact-theme-formats.png)

detail · 230×86 px · 4,848 B

### 图42 · 每日一图首页：深色

![图42 每日一图首页：深色](images/detail-daily-home-dark.png)

detail · 560×620 px · 337,278 B

### 图43 · 每日一图首页：浅色

![图43 每日一图首页：浅色](images/detail-daily-home-light.png)

detail · 560×620 px · 340,717 B

### 图44 · 每日一图托盘：隐藏前后切换

![图44 每日一图托盘：隐藏前后切换](images/detail-daily-tray-menu-dark.png)

detail · 360×366 px · 14,416 B

### 图45 · 桌面应用：五尺寸选项

![图45 桌面应用：五尺寸选项](images/detail-five-desktop-sizes.png)

detail · 236×200 px · 4,097 B

### 图46 · 工作台：五尺寸预览

![图46 工作台：五尺寸预览](images/detail-five-preview-sizes.png)

detail · 164×200 px · 4,156 B

### 图47 · 主题导出：五尺寸选项

![图47 主题导出：五尺寸选项](images/detail-five-theme-sizes.png)

detail · 230×200 px · 4,493 B

### 图48 · 首页完整运行模式名称

![图48 首页完整运行模式名称](images/detail-home-mode-menu.png)

detail · 160×124 px · 4,497 B

### 图49 · 恢复旧版18色名称

![图49 恢复旧版18色名称](images/detail-legacy-theme-colors.png)

detail · 230×694 px · 14,425 B

### 图50 · 模式介绍Tooltip：深色

![图50 模式介绍Tooltip：深色](images/detail-mode-info-tooltip-dark.png)

detail · 188×61 px · 3,819 B

### 图51 · 模式介绍Tooltip：浅色

![图51 模式介绍Tooltip：浅色](images/detail-mode-info-tooltip.png)

detail · 188×61 px · 3,608 B

### 图52 · 三种运行模式说明弹窗

![图52 三种运行模式说明弹窗](images/detail-mode-information.png)

detail · 420×210 px · 10,898 B

### 图53 · 手机尺寸预览：深色

![图53 手机尺寸预览：深色](images/detail-portrait-preview-dark.png)

detail · 1040×660 px · 214,584 B

### 图54 · 手机尺寸预览：浅色

![图54 手机尺寸预览：浅色](images/detail-portrait-preview-light.png)

detail · 1040×660 px · 216,693 B

### 图55 · 手机尺寸大图查看器

![图55 手机尺寸大图查看器](images/detail-portrait-viewer.png)

detail · 2736×2904 px · 5,230,482 B

### 图56 · 重新读取后的工作台

![图56 重新读取后的工作台](images/detail-refreshed-workbench.png)

detail · 1040×660 px · 557,378 B

### 图57 · 本轮设置顶部：深色

![图57 本轮设置顶部：深色](images/detail-settings-dark-top.png)

detail · 560×620 px · 33,590 B

### 图58 · 本轮设置底部：居中按钮

![图58 本轮设置底部：居中按钮](images/detail-settings-refined-bottom.png)

detail · 560×620 px · 32,029 B

### 图59 · 本轮设置顶部：模式说明入口

![图59 本轮设置顶部：模式说明入口](images/detail-settings-refined-light.png)

detail · 560×620 px · 33,818 B

### 图60 · 本轮主题导出：深色

![图60 本轮主题导出：深色](images/detail-theme-refined-dark.png)

detail · 540×540 px · 30,620 B

### 图61 · 本轮主题导出：浅色

![图61 本轮主题导出：浅色](images/detail-theme-refined-light.png)

detail · 540×540 px · 30,361 B

### 图62 · 托盘运行模式二级菜单

![图62 托盘运行模式二级菜单](images/detail-tray-mode-submenu-dark.png)

detail · 180×124 px · 4,560 B

### 图63 · 真实图库副本：150%模拟DPI

![图63 真实图库副本：150%模拟DPI](images/stress-real-gallery-dpi-150.png)

stress · 1560×990 px · 1,182,558 B

### 图64 · 真实图库副本：200%模拟DPI

![图64 真实图库副本：200%模拟DPI](images/stress-real-gallery-dpi-200.png)

stress · 2080×1320 px · 1,982,211 B

### 图65 · 真实275条图库副本：首屏

![图65 真实275条图库副本：首屏](images/stress-real-gallery-first.png)

stress · 1040×660 px · 570,233 B

### 图66 · 真实图库副本：尾屏

![图66 真实图库副本：尾屏](images/stress-real-gallery-last.png)

stress · 1040×660 px · 458,273 B

### 图67 · 真实图库副本：手机尺寸预览

![图67 真实图库副本：手机尺寸预览](images/stress-real-gallery-portrait.png)

stress · 1040×660 px · 223,860 B

### 图68 · 真实图库副本：返回首屏

![图68 真实图库副本：返回首屏](images/stress-real-gallery-return.png)

stress · 1040×660 px · 570,233 B
