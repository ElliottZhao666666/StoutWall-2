# 配置存储、迁移与隔离测试交接

## Platform 接口

    DWORD SWP_CALL SWP_ReadAutoRunPreference(const wchar_t* iniPath, BOOL* enabled);
    DWORD SWP_CALL SWP_WriteAutoRunPreference(const wchar_t* iniPath, BOOL enabled);

StoutWall.cfg 保存为不带 BOM 的 ASCII Base64，Base64 内容是 UTF-8 INI。读取兼容带 BOM UTF-8、无 BOM UTF-8、UTF-16LE/BE（含 BOM 和可识别的无 BOM 旧文件）。配置语法、数值、日期、字符串边界和 Base64 均严格校验；损坏文件先按原始字节写入唯一 .corrupt-<GUID>.bak，再原子写入默认配置。有效配置更新字段时保留未知节、键和注释。Interface.ini 不经过该层，继续由 UI 以明文读写。

SWP_Config 尾部新增 wchar_t dailyLatestEnddate[9]，对应 [Daily]LatestEnddate。每日调度由父层管理，SWP_GetChangeInterval 在 SWP_DAILY 下始终返回 0，包括失败路径。图库游标是可增大的轮播位置，按 DWORD 范围校验并保留。

SWP_Options 尾部新增 wchar_t workDir[SWP_PATH_CAP]。非空时，SWP_ExportTheme 和 SWP_CreateGalleryArchive 的解包、清单和中间包均优先创建在该目录下；空值保留独立调用的原有临时目录行为。父层 PlatformOptions 应把它设置为 dataRoot\\work。

## 迁移边界

MigrateLegacyDataRoot 只处理显式的 %LOCALAPPDATA%\\StoutWallReBuild2 到 %LOCALAPPDATA%\\StoutWall。迁移时持有旧根 instance.lock，旧实例占用时拒绝快照；instance.lock、迁移回执和未完成迁移目录不会被复制。目标已有文件或目录只记冲突并保留双方内容，旧根始终保留。

迁移回执存在且内容正确时仍检查 StoutWall.cfg：如果 Gallery/dir 指向旧根内部，则改为目标根对应路径并保存；指向 D 盘等外置图库时保持原路径，不自动移动。迁移入口由 Application::Run 在新根实例锁取得后调用，解析命令行阶段不迁移。

## 数据根内缓存与临时路径

- GalleryMetadata.cache：图库索引缓存。
- ImageCache\\*.cache：从图库提取的原图 JPEG 缓存。
- DesktopFrames\\*.jpg：兼容桌面帧缓存。
- work\\product-*：后端操作临时目录。
- work\\StoutWall-Theme-*：主题导出和图库归档的 Platform 临时工作目录。

主题导出和图库归档的最终文件仍写入调用者指定的输出目录；只有中间文件受 workDir 约束。

## 验证

tools\\run_config_migration_test.cmd 在新建隔离目录运行，覆盖旧编码兼容、Base64、Unicode、未知键、损坏备份恢复、原子保存失败、并发序列化、每日间隔、迁移锁、迁移冲突、回执后的旧路径修复、外置图库保留和重定向路径拒绝，共 449 项通过。测试未访问真实壁纸、正式 Run 或真实用户数据。
