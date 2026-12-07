"""Package a verified isolated UI run and its review report; never commit or push."""
import argparse
import base64
import hashlib
import html
import json
import re
import shutil
import statistics
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BT = chr(96)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def ref(file, needle):
    lines = (ROOT / file).read_text('utf-8-sig').splitlines()
    n = next(n for n, line in enumerate(lines, 1) if needle in line)
    return BT + f'{file}:{n}' + BT


def table(headers, rows):
    def row(values):
        return '| ' + ' | '.join(str(v).replace('|', '&#124;') for v in values) + ' |'
    return '\n'.join([row(headers), row(['---'] * len(headers))] + [row(r) for r in rows])


def metrics(path):
    out = {}
    for line in path.read_text('utf-8-sig', errors='replace').splitlines():
        for k, v in re.findall(r'([a-z_]+)=([0-9.]+)', line):
            if k not in ('n', 'p50_ms', 'p95_ms'):
                out[k] = float(v)
        for prefix, name in [('viewer_mode_repaint,', 'repaint'), ('viewer_decode_display_source,', 'decode')]:
            if line.startswith(prefix):
                for quantile in ['p50', 'p95']:
                    out[name + '_' + quantile] = float(re.search(quantile + r'_ms=([0-9.]+)', line)[1])
    return out


def inline(text):
    text = html.escape(text)
    text = re.sub(r'\x60([^\x60]+)\x60', r'<code>\1</code>', text)
    text = re.sub(r'\*\*([^*]+)\*\*', r'<strong>\1</strong>', text)
    text = re.sub(r'!\[([^]]*)\]\(([^)]+)\)', r'<a href="\2"><img loading="lazy" src="\2" alt="\1"></a>', text)
    text = re.sub(r'(?<!!)\[([^]]+)\]\(([^)]+)\)', r'<a href="\2">\1</a>', text)
    return text.replace('&amp;#124;', '&#124;')


def render(text):
    lines, parts, nav = text.splitlines(), [], []
    i = 0
    while i < len(lines):
        line = lines[i]
        if not line:
            i += 1
            continue
        if line.startswith('#'):
            level = len(line) - len(line.lstrip('#'))
            title = line[level:].strip()
            anchor = 's' + str(i)
            if level == 2:
                nav.append(f'<a href="#{anchor}">{html.escape(title)}</a>')
            parts.append(f'<h{level} id="{anchor}">{inline(title)}</h{level}>')
        elif line.startswith('| '):
            rows = []
            while i < len(lines) and lines[i].startswith('| '):
                rows.append([c.strip() for c in lines[i].strip().strip('|').split('|')])
                i += 1
            parts.append('<div class="table"><table><tr>' + ''.join('<th>' + inline(c) + '</th>' for c in rows[0]) + '</tr>')
            for row in rows[2:]:
                parts.append('<tr>' + ''.join('<td>' + inline(c) + '</td>' for c in row) + '</tr>')
            parts.append('</table></div>')
            continue
        elif line.startswith(BT * 3):
            block = []
            i += 1
            while i < len(lines) and not lines[i].startswith(BT * 3):
                block.append(lines[i])
                i += 1
            parts.append('<pre><code>' + html.escape('\n'.join(block)) + '</code></pre>')
        elif line.startswith('- '):
            parts.append('<p class="item">• ' + inline(line[2:]) + '</p>')
        else:
            parts.append('<p>' + inline(line) + '</p>')
        i += 1
    css = 'body{margin:0;background:#f6f6f4;color:#1b1e21;font:15px/1.8 "Microsoft YaHei UI","Microsoft YaHei",sans-serif}main{max-width:1120px;margin:auto;padding:36px 28px 80px}h1{font-size:28px}h2{margin-top:50px;border-bottom:1px solid #ddd;padding-bottom:10px}h3{margin-top:34px}a{color:#2b7a62}nav{display:flex;flex-wrap:wrap;gap:6px 16px;font-size:12px;margin-bottom:32px}code{font:12px/1.7 Consolas,monospace;background:#eaeae6;padding:2px 4px;overflow-wrap:anywhere}pre{background:#eaeae6;padding:16px;overflow:auto}.table{overflow:auto}table{width:100%;border-collapse:collapse;font-size:12px}td,th{border:1px solid #ddd;text-align:left;padding:9px;vertical-align:top}th{background:#efefec}img{display:block;max-width:100%;height:auto;max-height:850px;object-fit:contain;object-position:left;margin:16px 0;border:1px solid #ddd}.item{margin:5px 0}@media print{nav{display:none}main{padding:0}h2,h3{break-after:avoid}img,tr{break-inside:avoid}}'
    return '<!doctype html><html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>StoutWall UI 重构验收</title><style>' + css + '</style></head><body><main><nav>' + ''.join(nav) + '</nav>' + '\n'.join(parts) + '</main></body></html>'


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('run', type=Path)
    args = parser.parse_args()
    runtime = ROOT / 'build/ui-redesign/bin'
    report = ROOT / 'docs/ui-redesign-20261129'
    delivery = ROOT / 'build/deliverables/StoutWall-1.1.9.2611B-UI-20261129'
    verify = json.loads((ROOT / 'build/ui-redesign-verification.json').read_text('utf-8'))
    pe = json.loads((ROOT / 'build/ui-redesign-pe.json').read_text('utf-8'))
    assert verify['passed'] and pe['passed']
    assert Path(verify['run']).resolve() == args.run.resolve()
    assert sha(runtime / 'StoutWall.exe') == pe['files'][0]['sha256']
    names = ['ui-redesign-preview.log', 'ui-redesign-preview-repeat2.log', 'ui-redesign-preview-repeat3.log']
    data = [metrics(ROOT / 'build' / n) for n in names]
    for n in names:
        assert 'PASS: isolated preview benchmark' in (ROOT / 'build' / n).read_text('utf-8', errors='replace')
    ui_log = (args.run / 'ui-results.log').read_text('utf-8')
    assert 'RESULT PASS' in ui_log and 'FAIL ' not in ui_log
    passes = sum(line.startswith('PASS ') for line in ui_log.splitlines())
    for path in [report / 'images', report / 'evidence', delivery]:
        path.mkdir(parents=True, exist_ok=True)
    for shot in verify['screenshots']:
        shutil.copy2(args.run / 'screenshots' / shot['name'], report / 'images' / shot['name'])
    logs = ['ui-redesign-build.log', 'ui-redesign-backend_integration_test.log', 'ui-redesign-theme_integration_test.log', 'ui-redesign-network_smoke_test.log', 'ui-redesign-pe.json', 'ui-redesign-pe.log', 'ui-redesign-verification.json'] + names
    for name in logs:
        shutil.copy2(ROOT / 'build' / name, report / 'evidence' / name)
    for name in ['ui-results.log', 'ui-scenario.txt']:
        shutil.copy2(args.run / name, report / 'evidence' / name)
    files = ['StoutWall.exe', 'assets.dll', 'gallery.dll', '7za.exe', 'cabarc.exe', 'ForTheme.EDT', 'GalleryBase.EDT', '7zip-copying.txt', '7zip-License.txt', '7zip-unRarLicense.txt']
    for name in files:
        shutil.copy2(runtime / name, delivery / name)
    shutil.copy2(ROOT / 'LICENSE', delivery / 'LICENSE.txt')
    shutil.copy2(ROOT / 'resources/icons/LICENSE-MIT.txt', delivery / 'Fluent-System-Icons-LICENSE.txt')
    (delivery / '查看界面（隔离模式）.cmd').write_bytes(b'@echo off\r\nstart "" "%~dp0StoutWall.exe" --ui-test\r\n')
    (delivery / '使用说明.txt').write_text('胖哥每日壁纸 StoutWall V1.1.9.2611B\n\n请完整解压后运行。\n\n查看界面（隔离模式）.cmd：创建新独立数据目录，不更改桌面、不写系统自启、不使用旧图库；外链与剪贴板操作只记日志。\nStoutWall.exe：正常运行，使用 %LOCALAPPDATA%\\StoutWallReBuild2 下的专用配置与图库，会按配置更改桌面壁纸。\n主窗关闭按钮隐藏到托盘；请从设置、关于或托盘退出。开机自启目前只保存偏好。\n\n保留全部同目录依赖；GalleryBase.EDT为初始图库数据，占约59.69 MiB。\nx86、静态CRT、PE子系统6.01；Win7实机、真实异DPI双屏与RDP重连仍待验证。\n带图报告：源码仓库 docs/ui-redesign-20261129/index.html。\n', encoding='utf-8-sig')
    manifest = {'version': '1.1.9.2611B', 'pe_version': '1.1.9.2611', 'date': '2026-11-29', 'files': [{'name': p.name, 'bytes': p.stat().st_size, 'sha256': sha(p)} for p in sorted(delivery.iterdir()) if p.is_file() and p.name != 'manifest.json']}
    (delivery / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
    expected = set(files + ['LICENSE.txt', 'Fluent-System-Icons-LICENSE.txt', '查看界面（隔离模式）.cmd', '使用说明.txt', 'manifest.json'])
    assert {p.name for p in delivery.iterdir()} == expected
    archive = delivery.parent / (delivery.name + '.zip')
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for p in sorted(delivery.iterdir()):
            z.write(p, delivery.name + '/' + p.name)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
        for item in manifest['files']:
            assert hashlib.sha256(z.read(delivery.name + '/' + item['name'])).hexdigest() == item['sha256']
    package = {'zip': str(archive), 'bytes': archive.stat().st_size, 'sha256': sha(archive), 'runtime_bytes': sum(p.stat().st_size for p in delivery.iterdir()), 'files': manifest['files']}
    (report / 'evidence/package.json').write_text(json.dumps(package, ensure_ascii=False, indent=2), encoding='utf-8')

    chunks = []
    add = chunks.append
    add('# StoutWall 1.1.9.2611B · UI 定版重构与工程验收\n\n2026-11-29；PE四段版本1.1.9.2611；起始提交a5754dc05652047501de944083e2dfa5e923ab40。本轮未提交或推送Git。')
    add('## 1. 交付结论与阅读入口\n\n正式程序已切换为固定DIP的摄影画廊界面。主窗三页、壁纸库工作台、模态窗、全屏查看器、下拉/Tooltip及托盘浮窗均采用Direct2D 1.0 + DirectWrite 1.0。只有图库路径、主题名称、主题保存位置使用Win32单行Edit。')
    add(f'完整产品以/W4 /WX构建成功，0个编译器警告；后端与主题集成测试exit 0。隔离UI场景{passes}条PASS、RESULT PASS；资源/几何/PE/截图核验{len(verify["checks"])}项通过，共38张有效程序帧。直接查看本目录index.html，原始证据位于evidence/。')
    add('运行包：build/deliverables/StoutWall-1.1.9.2611B-UI-20261129.zip。完整解压后建议先运行“查看界面（隔离模式）.cmd”；StoutWall.exe无参数启动是正常运行，会按配置更新桌面。REPORT_SINGLE_FILE.html已内嵌全部38张图，可单独发给审阅者，无需附带images目录；点击图片可切换原始像素大小。')
    add('尚未执行Win7 SP1无Platform Update实机、真实异DPI双屏拖拽/副屏托盘、RDP断连重连及500–2000张独立照片持续压力测试。导入/接口检查和受控恢复不替代这些实机验收。')

    add('## 2. 几何、视觉与输入边界')
    add(table(['对象', '当前实现', '代码证据'], [
        ['主窗', '560×620 DIP；32DIP标题+42DIP导航；三页；首页零滚动，无底状态栏', ref('src/ui/MainWindow.cpp', 'void MainWindow::OnPaint')],
        ['首页', '520×292图像，按整数DIP取整16:9；圆角10；等比裁剪；单层图标栏', ref('src/ui/MainWindow.cpp', 'void MainWindow::Home')],
        ['工作台', '1040×660；156/574/310三栏；264×148图卡两列；网格/详情独立滚动', ref('src/ui/WorkbenchWindow.cpp', 'void WorkbenchWindow::OnPaint')],
        ['模态', '主题540×540；位置480×270；iOS480×390；确认420×210', ref('src/ui/ModalDialogs.cpp', 'int ModalDialog::Run')],
        ['窗壳', '无THICKFRAME/MAXIMIZEBOX；NCCALCSIZE去系统标题；HTCAPTION保留拖拽；动态DWM', ref('src/ui/UiWindowBase.cpp', 'bool UiWindowBase::Create')],
        ['主题', '给定浅深Token；系统强调色剥离Alpha；Sage兜底；AccentText≥4.5:1；OnAccent黑白择优', ref('src/ui/UiTheme.cpp', 'void UiTheme::Refresh')],
        ['系统外观', '工作站build≥17763、服务器≥26100且存在能力键；旧系统移除跟随系统选项', ref('src/ui/UiTheme.cpp', 'static bool SystemAppearance')],
        ['字体/图标', 'YaHei UI→YaHei→Segoe UI；30个64×64纯白Alpha PNG；FillOpacityMask着色', ref('src/ui/UiIcons.cpp', 'void UiIcons::Draw')],
        ['原生输入', '仅三处逻辑字段，主题窗2个、位置窗1个；WM_CTLCOLOREDIT；D2D外框', ref('src/ui/ModalDialogs.cpp', 'void ModalDialog::CreateEdits')],
        ['浮层', '普通下拉/Tooltip不激活；托盘浮窗取得前台；外部点击、失活或Esc关闭', ref('src/ui/UiPrimitives.cpp', 'void ShowMenu')],
    ]))
    add('首页各指定垂直间距相加超过560×620外框。本次优先保留固定外框、520×292预览、完整元信息、唯一操作栏和零滚动，收紧元信息间距。普通Tooltip为26 DIP，长图库路径允许换行以完整显示。旧花形图标全局使用；公众号二维码取旧EX3图片中的方形区域，未误用EX4其他站点二维码。')

    add('## 3. 逐页功能与状态覆盖')
    add(table(['区域', '落实内容', '主要证据'], [
        ['首页', '日期/title/description/©作者、规格角标、大图、收藏；前后/暂停/版权网页/刷新或洗牌/入库/模式菜单；无设为壁纸和第二层模式行', 'home-light/dark/sage、mode-menu、tooltip'],
        ['设置·壁纸播放', '三模式；三壁纸源+异步测试；四桌面尺寸；自动五尺寸入库；10档更换频率；乱序+重置；每日/收藏模式禁用规则；即时提交', 'settings-top；MainWindow::Settings/OnClick'],
        ['设置·外观常规', '浅深与跟随系统能力裁剪；强调色开关；自启偏好；路径中间省略及完整提示；图库位置/iOS/刷新/退出', 'settings-bottom、full-path-tooltip'],
        ['关于', '旧图标、准确版本、月半菌署名、简介、帮助/反馈/iOS/Bing/退出、版权、main@ybjun.com复制及公众号二维码', 'about'],
        ['工作台', '全部/收藏仅筛本窗；独立四横屏预览；虚拟两列图卡；当前桌面/收藏标记；无来源字段；应用/收藏/删除/五尺寸+全部详情导出', 'workbench-light/dark/scroll、image-export-menu'],
        ['主题窗', '整库/收藏；现代/兼容；四横屏尺寸、间隔、填充、18色；格式联动复选；主题名/路径/浏览；活动进度、忙时锁定、产物复核和结果', 'theme-modern/compatible/dark/result；theme集成测试'],
        ['位置/iOS', '路径Edit、浏览取消保留、迁移确认和活动进度；双二维码、双复制、教程和完成', 'gallery-location、ios-shortcuts；backend迁移测试'],
        ['查看器', 'owner所在显示器rcMonitor全屏；四显示模式；1.5s静止淡隐；右键/Esc/双击关闭；保留位图重绘', 'viewer-controls/immersive；preview_benchmark'],
        ['托盘', '标题作者链接、前后/暂停/收藏/入库/刷新/三模式/主窗/退出；无关闭本菜单补丁；隐藏主窗后仍能取得前台', 'tray-menu/tray-hidden-menu'],
    ]))
    add('主题与迁移显示活动进度条；当前后端接口没有逐张/逐字节进度回调，因此没有伪造完成百分比。导出结束并确认成品非零后反馈成功。iOS手机二维码和手机原图导出是保留业务，不引入竖屏窗口/竖屏图卡。')

    add('## 4. 一致性、危险确认与功能边界')
    add(table(['状态', '处理', '验证'], [
        ['空收藏', '菜单/分段禁用；SetMode二次拦截；原单选态不变', 'UI empty_favorites_mode_unchanged、mode_state；后端0/1图边界'],
        ['未入库收藏', '先询问；取消返回；后台成功快照回来后才点亮，下载期禁重入', 'UI临时未入库状态验证取消；实际五尺寸入库由backend回归'],
        ['暂停', '成功回传config.paused唯一状态；调度检查paused/busy/modal；重算deadline', 'UI暂停开关断言；backend暂停tick'],
        ['删除', '保留至少2张；两步明确动词；默认取消；确认日期未变再提交', 'UI两步截图并取消；backend真实夹具删除'],
        ['清收藏', '两步说明仅清标记、不删图片；默认取消；成功后刷新空筛选/详情', 'UI执行第二次确认；favorite_count、empty_filter_clears_detail'],
        ['目录取消', '系统选择返回空串立即return，保留原路径', ref('src/ui/ModalDialogs.cpp', 'case 19:')],
        ['模态', '弹出前关菜单/Tooltip，禁用owner并恢复；危险焦点在取消', ref('src/ui/ModalDialogs.cpp', 'int ModalDialog::Run')],
        ['首启/首关/退出', '首启仅保存自启偏好；首关提示托盘并更新First；托盘不可用保留主窗；退出明确确认', 'first-run/first-close；Application::HideMain/Exit'],
        ['OOM', 'TaskRunner分配/工作异常保护；入队拒绝返回0；UI恢复busy/thumbnailPending，初始化失败安全退出', '新增worker bad_alloc后继续执行测试；UI分支静态检查'],
        ['隔离', '--ui-test新root，不写真实桌面/旧图库；链接/剪贴板改为记录；输出限定隔离根', 'ProductOptions/UiSupport和backend testMode'],
    ]))
    add('不开放七日壁纸与主题手选；移除停用合集站与旧主题测试阶段提示；自启只有偏好，不新增注册表/任务计划写入。离线截图为受控提示态，未切断宿主机网络；网络拒绝/TLS超时/取消/目标保留通过本地代理回归。')

    add('## 5. 模块拆分与设备资源生命周期')
    modules = [('UiTheme', 'Token、系统能力、ThemeColorProvider与Interface.ini；预留WallpaperDynamic不暴露'), ('UiIcons', '共享D2D/DWrite/WIC工厂、Fant先缩放、白Alpha图标动态着色'), ('UiPrimitives', '控件原语、命中/焦点、文字裁切、滚动、菜单与Tooltip'), ('UiWindowBase', '固定DIP窗壳、DWM/DPI降级、设备资源恢复、键盘和Toast'), ('MainWindow', '三页布局与状态绑定'), ('WorkbenchWindow', '三栏虚拟网格、generation和双阈LRU'), ('ViewerWindow', '共享显示帧、四模式、淡隐与保留bitmap/brush'), ('ModalDialogs', '主题/位置/iOS/确认/信息；三处逻辑Edit'), ('UiApp', 'TaskRunner上的后端请求/快照、窗口和托盘协调'), ('UiSupport', '从旧线剥离路径/字段/图库显示源/导出详情辅助'), ('ProductOptions', '参数与隔离数据根'), ('UiTestDriver', '仅ui-test启用的真实窗口场景驱动与帧读回')]
    add(table(['源码', '字节', '职责'], [['src/ui/' + n + '.cpp', f'{(ROOT / "src/ui" / (n + ".cpp")).stat().st_size:,}', d] for n, d in modules]))
    add(f'ProductUi.cpp仅保留入口适配（{(ROOT / "src/ProductUi.cpp").stat().st_size:,} B）。ProductBackend.cpp、Library.cpp、Network.cpp、Platform.cpp和Version.h与起始提交内容一致（归一换行比较）；gallery.dll字节一致。TaskRunner.cpp仅增加内存/异常保护，不改变串行、取消、停止业务语义。')
    add('D2DERR_RECREATE_TARGET与WM_DISPLAYCHANGE清理Painter图标/图片/通用刷、工作台cache、查看器bitmap/tile brush，再释放HwndRenderTarget；DPI变化SetDpi并重建，重算Edit字体和位置。全局工厂、字体及有限CPU预览保留供恢复。受控恢复测试通过，不代替真实RDP/显卡重置。')
    add('Manifest声明PerMonitorV2,PerMonitor与dpiAware=true/pm；DPI和DWM新入口动态查询并安全降级；Win7回退System DPI。没有引入D2D1.1设备上下文、Effects、DirectComposition或系统图标字体。导入黑名单通过不等于Win7运行认证。')

    add('## 6. 历史清理与资源瘦身')
    add('先剥离有效辅助到UiSupport/ProductOptions，再删除ReplicaUi、Ui.cpp、Core、Integration、Presentation、ProductLayout、GalleryWorkbench、OriginalLayout、旧assets.rc/manifest.json、extract_ui/extract_assets/verify_product等19个死源码/脚本文件。清除224个旧payload bin，共30,350,637 B。历史报告、前置审计及用户原有交接zip/ux-handoff目录保持。旧审计行号对应旧版，本轮以src/ui和本报告为准。')
    add(table(['原资源ID', '新文件', '像素/格式', '原字节', '新字节', '验证'], [[r['id'], r['file'], '×'.join(map(str, r['size'])) + ' ' + r['format'], f'{r["old_bytes"]:,}', f'{r["bytes"]:,}', 'RGBA逐像素相等'] for r in verify['resources']]))
    add('ICO比较全部九尺寸帧。保留原9项业务ID，并新增30项Fluent图标，共39项。最大BMP由4,268,298 B无损压为112,452 B PNG；assets.dll从4,818,432 B降至283,648 B（277 KiB，减94.1%），低于400 KB。原SVG、PNG hash与微软MIT许可均保留于resources/icons/。')

    add('## 7. 性能实测与口径')
    add('同机同夹具三次顺序运行，未并行跑集成测试；原样保留全部日志。单位ms。启动项各n=1、重绘各40样本、显示源解码各15样本。历史来自前置审计：旧查看器使用内存DC直接OnDrawItem，新版是真实HWND渲染路径，渲染管线不完全相同。')
    items = [('后端首次切图库', 'first_gallery_mode_ms', '881.156'), ('1080p解码P50', 'decode_p50', '13.952'), ('进程首个主窗创建+首绘', 'main_cold_create_and_first_paint_ms', '无同口径值'), ('主窗后工作台结构首帧', 'workbench_create_and_skeleton_ms', '无同口径值'), ('查看器复用帧首绘', 'viewer_first_paint_ms', '407.691（旧DC）'), ('查看器模式重绘P50', 'repaint_p50', '10.863'), ('查看器模式重绘P95', 'repaint_p95', '12.050')]
    add(table(['指标', '历史', '第1次', '第2次', '第3次', '三次中位数'], [[label, old] + [f'{m[key]:.3f}' for m in data] + [f'{statistics.median(m[key] for m in data):.3f}'] for label, key, old in items]))
    add('工作台先呈文字与图卡骨架，缩略图在后台每批至多两张提取/解码，过时代际丢弃；上传后清CPU缩略像素。查看器复用1080p显示帧，模式切换保留bitmap身份，只改矩阵/平铺brush；正式target采用IMMEDIATELY。位图身份、资源恢复、缩略尺寸和对比度断言通过。')
    add('仍有明确余量：首个主窗约458–679 ms，首次后端图库切换548–1573 ms且首次样本慢于历史。本轮保持后端实现不动，不能把881 ms到工作台21 ms称作同一指标优化。20–26 ms只指主窗已显示后的工作台结构首帧，不包括后端首次读取或全部缩略图到齐。')
    add('查看器按既定4K界面预览用1080p策略共享显示帧；没有额外把4K原图解码为界面预览。因此没有将“后台补齐4K细节帧”宣称为完成：它与本轮1080p显示源上限存在口径冲突。桌面应用、原图保存、主题包始终保留原尺寸。')

    add('## 8. x86内存与缓存预算')
    add(table(['项目', '估算/观测', '生命周期与范围'], [
        ['1080p CPU帧', '8,294,400 B=7.91 MiB/帧', '当前/选中/worker/查看器可共享；GPU上传后保留有限CPU帧供恢复，不宣称全部CPU立即释放'],
        ['100%缩略', '264×148×4=156,288 B；64张9.54 MiB', 'WIC Fant先缩放，UI上传后reset pending'],
        ['200%缩略', '528×296×4=625,152 B；64张38.16 MiB', '实际按图片比例取整；64张+48 MiB双阈LRU'],
        ['短时解码', '最多2张pending；100%约0.30 MiB，200%约1.19 MiB额外CPU像素', 'generation变化丢弃过时任务；不囤积全库1080p'],
        ['基准峰值工作集', ' / '.join(f'{m["probe_peak_working_set_bytes"]/1048576:.2f} MiB' for m in data), '同一小夹具基准流程，不是2000图+4K导出压力峰值'],
        ['测点PrivateUsage', ' / '.join(f'{m["probe_current_private_bytes"]/1048576:.2f} MiB' for m in data), '流程末测点，非全程PrivateBytes峰值'],
        ['虚拟地址', '未启用LAA；继续按x86默认2 GiB预算', '没有改x64或靠扩大地址空间替代缓存治理'],
    ]))
    add('48 MiB仅为缩略图设备位图预算，不是全进程RSS/VA硬上限；另有主窗/详情/查看器位图、CPU帧、render target、WIC临时状态、JPEG/索引及主题打包缓冲。本轮没有足够证据给出全进程严格上界，也未实测500–2000张独立照片叠加4K导出的长期压力。')

    add('## 9. 构建、PE与回归证据')
    add(table(['运行PE', '字节', '架构/子系统', '动态CRT/黑名单静态新API', '结果'], [[p['name'], f'{p["bytes"]:,}', p['machine'] + ' / ' + p['subsystem_version'], str(len(p['dynamic_crt'])) + '/' + str(len(p['hard_new_api'])), 'PASS'] for p in pe['files']]))
    add('产品使用C++17、/MT、/W4 /WX、/OPT:REF /OPT:ICF。所有运行PE为x86且子系统≤6.01，无列举的未保护静态新API、无动态CRT、无delay import。gallery.dll SHA256：' + verify['gallery_sha256'] + '。')
    add(table(['检查', '结果与覆盖', '证据文件（本目录evidence/）'], [
        ['完整构建', 'exit0，0个C/LNK警告，最终exe hash与PE审计一致', 'ui-redesign-build.log'],
        ['backend集成', 'exit0；配置、五尺寸、收藏、模式/暂停tick、删除、锁冲突、迁移回滚、worker OOM恢复、代理/TLS超时/取消/退出', 'ui-redesign-backend_integration_test.log'],
        ['theme集成', 'exit0；现代/兼容、整库/收藏/尺寸、Unicode名称、坏包/非法JPEG/slot/name、重试/同名保护', 'ui-redesign-theme_integration_test.log'],
        ['network smoke', '仅build-only编译exit0；未重新下载三源15图；本地异常网络测试在backend执行', 'ui-redesign-network_smoke_test.log'],
        ['preview基准', '3次exit0；位图身份/target恢复/对比度；>4MiB样本4,211,824B逐字节保持；原尺寸保存导出', 'ui-redesign-preview.log、repeat2/3.log'],
        ['UI场景', f'{passes}条PASS；38帧；主窗/工作台无子控件，主题2Edit/位置1Edit；空集/焦点/暂停/托盘', 'ui-results.log、ui-scenario.txt'],
        ['独立核验', '110项PASS；9资源RGBA、30图标hash、核心文件、PE、几何及非黑帧', 'ui-redesign-verification.json'],
        ['运行包', 'ZIP CRC和逐文件SHA256相等；不含测试EXE、夹具、用户配置', 'package.json、包内manifest.json'],
    ]))
    add('截图方法：Computer Use激活失败GetCursorPos E_ACCESSDENIED；WGC捕获失败CreateForMonitor 0x80070057。最终从实际HWND同一个ID2D1HwndRenderTarget经ID2D1GdiInteropRenderTarget读回D2D帧，再合成三处允许的真实Edit WM_PRINT并由WIC写PNG。GDI_COMPATIBLE/RETAIN_CONTENTS仅ui-test启用。图像不是HTML/生图，也不是成功的外部WGC屏幕抓取。')
    add('UI驱动调用真实窗口命令/消息和后端，不是外部鼠标端到端操作。DPI图由合成WM_DPICHANGED覆盖125/150/200%，资源恢复由WM_DISPLAYCHANGE触发，不代表真实双屏拖拽/RDP验收。全部PNG均有尺寸/颜色方差/hash校验，核心页面与新增托盘/路径提示已逐图查看。')

    add('## 10. 实际程序完整图册')
    captions = [('home-dark','当前壁纸·深色'), ('home-light','当前壁纸·浅色'), ('home-sage','当前壁纸·Sage兜底'), ('settings-top','设置·上半区'), ('settings-bottom','设置·下半区'), ('full-path-tooltip','图库完整路径提示'), ('about','关于'), ('workbench-dark','工作台·深色'), ('workbench-light','工作台·浅色'), ('workbench-scroll','工作台·虚拟滚动'), ('image-export-menu','原图导出分裂菜单'), ('mode-menu','首页模式菜单'), ('tooltip','图标悬停提示'), ('theme-modern','主题导出·现代格式'), ('theme-compatible','主题导出·兼容格式'), ('theme-dark','主题导出·深色'), ('theme-result','主题导出完成'), ('gallery-location','图库位置'), ('ios-shortcuts','跨端快捷指令'), ('delete-step1','删除壁纸·第一步'), ('delete-step2','删除壁纸·第二步'), ('clear-step1','清空收藏·第一步'), ('clear-step2','清空收藏·第二步'), ('empty-favorites','空收藏筛选·详情清空'), ('empty-mode-notice','空收藏切模式拦截'), ('unimported-favorite','未入库壁纸收藏询问'), ('first-run','首次启动询问'), ('first-close','首次关闭提示'), ('offline-notice','受控离线提示态'), ('tray-menu','托盘菜单'), ('tray-hidden-menu','隐藏主窗后的托盘菜单'), ('viewer-controls','全屏查看器·悬浮控制'), ('viewer-immersive','全屏查看器·淡隐后'), ('main-dpi-125','主窗·合成125% DPI'), ('main-dpi-150','主窗·合成150% DPI'), ('main-dpi-200','主窗·合成200% DPI'), ('workbench-dpi-150','工作台·合成150% DPI'), ('theme-dpi-150','主题窗·合成150% DPI')]
    assert {n + '.png' for n, _ in captions} == {s['name'] for s in verify['screenshots']}
    add('全屏截图来自当前测试显示器2736×2904物理矩形，应用铺满该显示器；未新增竖屏专用布局。点击图片可查看原始像素。')
    for n, (name, title) in enumerate(captions, 1):
        add(f'### 图{n:02d} · {title}\n\n![{title}](images/{name}.png)')

    add('## 11. 后续验收与已知取舍')
    add(table(['级别', '项目', '回归方法/当前范围'], [
        ['P0', 'Win7 SP1无Platform Update', '待实机逐页启动、字体回退、深浅色、图库/主题/查看器；当前为API/PE基线检查'],
        ['P0', '大图库+4K导出压力', '待500–2000张独立照片持续滚动/切图/导出；采样PrivateBytes、WorkingSet、VA及失败恢复'],
        ['P1', '真实多屏/负坐标/DPI', '代码有owner monitor、工作区和WM_DPICHANGED；待真实异DPI跨屏/副屏托盘'],
        ['P1', 'RDP/锁屏/显卡重置', '受控target重建通过；待实际D2DERR_RECREATE_TARGET恢复'],
        ['P1', '冷启动与后端抖动', '保留三次全部样本；后续独立分段跟踪工厂/字体/索引/提取；本轮未改后端实现'],
        ['P1', '无障碍/IME实机', 'Tab/Shift+Tab、Enter/Space、Esc、菜单方向键、原生Edit已接入；未做完整UI Automation/读屏和外部IME输入测试'],
        ['P2', '精确导出进度', '现为真实忙态活动条；待后端进度回调后改为逐张/逐字节百分比'],
    ]))
    add('本轮用户界面不暴露降采样/main.theme/原型/未实现等开发文案。本报告保留工程口径。未执行旧软件迁移、自启机制重写、提交或推送。')
    commands = '$env:STOUTWALL_OUT="$PWD/build/ui-redesign/bin"\n$env:STOUTWALL_OBJ="$PWD/build/ui-redesign/obj"\ncmd /d /c build.cmd\ncmd /d /c tools\\run_backend_integration_test.cmd\ncmd /d /c tools\\run_theme_integration_test.cmd\ncmd /d /c tools\\run_preview_benchmark.cmd\npython -B tools/audit_product_pe.py build/ui-redesign/bin build/ui-redesign-pe.json\ntools/run_ui_acceptance.ps1\n# 等待新隔离根中的ui-results.log出现RESULT PASS，再以实际根路径替换<ROOT>\npython -B tools/verify_ui_artifacts.py build/ui-redesign/bin <ROOT> build/ui-redesign-verification.json\npython -B tools/package_ui_redesign.py <ROOT>'
    add('## 12. 复现与包校验\n\n' + BT*3 + 'powershell\n' + commands + '\n' + BT*3)
    add(f'ZIP：{archive.name}；{package["bytes"]:,} B；SHA256：{package["sha256"]}。解压后共{len(expected)}个文件，{package["runtime_bytes"]:,} B。主程序826,880 B；assets.dll 283,648 B；GalleryBase.EDT 62,590,577 B占大部分，作为初始图库兼容数据保留。')
    text = '\n\n'.join(chunks) + '\n'
    (report / 'README.md').write_text(text, encoding='utf-8')
    document = render(text)
    (report / 'index.html').write_text(document, encoding='utf-8')
    standalone = document.replace('</style>', 'img.full-size{max-width:none;max-height:none}</style>')
    for shot in verify['screenshots']:
        name = shot['name']
        data = 'data:image/png;base64,' + base64.b64encode((report / 'images' / name).read_bytes()).decode('ascii')
        standalone = standalone.replace('src="images/' + name + '"', 'src="' + data + '"')
        standalone = standalone.replace('href="images/' + name + '"', 'href="#" onclick="this.firstElementChild.classList.toggle(\'full-size\');return false"')
    (report / 'REPORT_SINGLE_FILE.html').write_text(standalone, encoding='utf-8')
    print(json.dumps({'report':str(report / 'index.html'), 'markdown':str(report / 'README.md'), 'runtime':str(delivery), 'zip':str(archive), 'zip_bytes':package['bytes'], 'zip_sha256':package['sha256'], 'screenshots':len(captions), 'ui_passes':passes}, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
