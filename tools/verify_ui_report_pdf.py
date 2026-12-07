"""Render every delivered report page and check text/image coverage."""
import hashlib
import json
import re
import shutil
from pathlib import Path

import pypdfium2 as pdfium
from PIL import Image, ImageDraw, ImageStat
from pypdf import PdfReader

ROOT = Path(__file__).resolve().parents[1]
REPORT = ROOT / 'docs/ui-refinement-20261201'
QA = ROOT / 'build/ui-refinement-20261201/pdf-qa'


def main():
    QA.mkdir(parents=True, exist_ok=True)
    path = REPORT / 'StoutWall-UI-Refinement-20261201.pdf'
    reader = PdfReader(path)
    shots = json.loads((REPORT / 'evidence/screenshots.json').read_text('utf-8'))
    texts = [p.extract_text() or '' for p in reader.pages]
    all_text = '\n'.join(texts)
    assert all(t.strip() for t in texts)
    for phrase in ['UI修整', '1.1.9.2611B', '15,424.904', '232.241', 'main@ybjun.com', '三种运行模式']:
        assert phrase in all_text, phrase
    figures = []
    for n, (page, text) in enumerate(zip(reader.pages, texts), 1):
        m = re.search(r'图\s*(\d\d)\s*·', text)
        if m:
            assert len(page.images) > 0, n
            figures.append({'figure': int(m[1]), 'pdf_page': n})
    assert [r['figure'] for r in figures] == list(range(1, len(shots) + 1))
    pdf = pdfium.PdfDocument(str(path))
    pages = []
    for i in range(len(pdf)):
        page = pdf[i]
        bitmap = page.render(scale=1.25)
        im = bitmap.to_pil().convert('RGB')
        variance = sum(ImageStat.Stat(im).var)
        assert variance > 1, (i + 1, variance)
        dst = QA / f'page-{i + 1:03d}.jpg'
        im.save(dst, quality=92)
        pages.append({'page': i + 1, 'size': list(im.size), 'variance': round(variance, 3), 'text_chars': len(texts[i])})
        bitmap.close()
        page.close()
    pdf.close()
    for start in range(0, len(pages), 16):
        batch = pages[start:start + 16]
        canvas = Image.new('RGB', (1360, ((len(batch) + 3) // 4) * 490), '#c6c7c3')
        draw = ImageDraw.Draw(canvas)
        for i, row in enumerate(batch):
            with Image.open(QA / f"page-{row['page']:03d}.jpg") as im:
                im.thumbnail((324, 458))
                x, y = (i % 4) * 340 + 8, (i // 4) * 490 + 24
                canvas.paste(im, (x, y))
                draw.text((x, y - 18), f"Page {row['page']}", fill='#14171a')
        canvas.save(QA / f'contact-{start // 16 + 1:02d}.jpg', quality=95)
    smoke = ROOT / 'build/tests/delivered-package-20261201'
    smoke_log = (smoke / 'ui-results.log').read_text('utf-8-sig')
    assert smoke_log.rstrip().endswith('RESULT PASS') and 'FAIL ' not in smoke_log
    for name in ['ui-results.log', 'ui-scenario.txt']:
        shutil.copy2(smoke / name, REPORT / 'evidence' / ('delivered-' + name))
    result = dict(passed=True, bytes=path.stat().st_size, sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                  page_count=len(pages), figure_count=len(figures), figures=figures, pages=pages,
                  render_engine='PDFium via pypdfium2; 1.25x page raster; every page rendered',
                  visual_review='Contact sheets and selected full pages require visual inspection.',
                  delivered_runtime_smoke_passed=True)
    (REPORT / 'evidence/pdf-verification.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps({k: v for k, v in result.items() if k not in ['figures', 'pages']}, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
