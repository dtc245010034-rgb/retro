#!/usr/bin/env python3
"""Sinh src/icons.c va src/icons.h: icon A8 (mot kenh alpha) tu cac SVG trong mockup/dock.html.
Ve bang Chrome headless (canvas, 1x, khu rang cua) nen anh khop mockup tung diem anh.
Dung:  python3 -I firmware/retro/tools/gen_icons.py
Chay lai khi sua IC trong mockup/dock.html. Khong tai gi tu mang."""
import json, os, re, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
SRC = os.path.join(HERE, '..', 'src')
sys.dont_write_bytecode = True

USED = ['leaf', 'back', 'chev', 'drop', 'bell', 'sun', 'cloud', 'rain', 'part', 'bulb', 'fan', 'plug',
        'display', 'wifi', 'photo', 'zb', 'chip']
html = open(os.path.join(ROOT, 'mockup', 'dock.html'), encoding='utf-8').read()
icons = {m.group(1): (int(m.group(2)), int(m.group(3)), m.group(4))
         for m in re.finditer(r"(\w+):\[(\d+),(\d+),'(.*?)'\]", html[html.index('const IC={'):html.index('function I(')])}
# wifi gach cheo: mockup cat mot khoang ho quanh net gach bang mau nen; mot mau thi cat that su
icons['wifix'] = (14, 12, '<mask id="m"><rect width="14" height="12" fill="#fff"/><path d="M1.5 1.5 12.5 11" stroke="#000" stroke-width="3.6"/></mask>'
                  '<g mask="url(#m)">' + icons['wifi'][2] + '</g><path d="M1.5 1.5 12.5 11" stroke="#000" stroke-width="1.6" stroke-linecap="round"/>')
USED.append('wifix')
# day leo mep trai: vector rieng trong ham vine() cua mockup
icons['vine'] = (10, 110, '<path d="M4 110C8 90 1 70 5 52S2 20 5 0" fill="none" stroke="currentColor" stroke-width="1.1"/><g fill="currentColor"><ellipse cx="7.4" cy="88" rx="2.6" ry="1.4" transform="rotate(-30 7.4 88)"/><ellipse cx="2" cy="70" rx="2.6" ry="1.4" transform="rotate(30 2 70)"/><ellipse cx="7" cy="48" rx="2.6" ry="1.4" transform="rotate(-30 7 48)"/><ellipse cx="2.4" cy="28" rx="2.4" ry="1.3" transform="rotate(30 2.4 28)"/></g>')
USED.append('vine')
LEAF_FRAMES = 8  # la roi: 8 goc xoay san, doi khung khi roi (khong can xoay luc chay)
LS = 16

jobs = [{'name': n, 'w': icons[n][0], 'h': icons[n][1], 'svg': icons[n][2].replace('currentColor', '#000')} for n in USED]
for i in range(LEAF_FRAMES):
    jobs.append({'name': 'leaf_r%d' % i, 'w': LS, 'h': LS, 'leaf': 360 * i // LEAF_FRAMES, 'svg': icons['leaf'][2].replace('currentColor', '#000')})

page = """<!doctype html><meta charset=utf-8><body><pre id=o></pre><script>
const J=%s,out={};let n=0;
function done(){if(++n==J.length)document.getElementById('o').textContent='@@'+JSON.stringify(out)+'@@'}
J.forEach(j=>{const img=new Image();
 const svg=`<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${j.leaf!==undefined?10:j.w} ${j.leaf!==undefined?10:j.h}" width="${j.leaf!==undefined?10:j.w}" height="${j.leaf!==undefined?10:j.h}">${j.svg}</svg>`;
 img.onload=()=>{const c=document.createElement('canvas');c.width=j.w;c.height=j.h;const x=c.getContext('2d');
  if(j.leaf!==undefined){x.translate(j.w/2,j.h/2);x.rotate(j.leaf*Math.PI/180);x.scale(1.2,1.2);x.drawImage(img,-5,-5)}else x.drawImage(img,0,0,j.w,j.h);
  const d=x.getImageData(0,0,j.w,j.h).data,a=[];for(let i=3;i<d.length;i+=4)a.push(d[i]);out[j.name]=a;done()};
 img.src='data:image/svg+xml;charset=utf-8,'+encodeURIComponent(svg)});
</script>""" % json.dumps(jobs)
with tempfile.TemporaryDirectory() as td:
    p = os.path.join(td, 'icons.html')
    open(p, 'w', encoding='utf-8').write(page)
    r = subprocess.run(['google-chrome', '--headless=new', '--no-sandbox', '--disable-gpu', '--hide-scrollbars',
                        '--user-data-dir=' + os.path.join(td, 'prof'), '--virtual-time-budget=8000', '--dump-dom', 'file://' + p],
                       capture_output=True, text=True, timeout=120)
m = re.search(r'@@(.*?)@@', r.stdout, re.S)
if not m:
    sys.exit('Chrome khong tra ve du lieu icon:\n' + r.stderr[-800:])
data = json.loads(m.group(1))

hdr = ['// SINH TU DONG bang firmware/retro/tools/gen_icons.py tu mockup/dock.html. Khong sua tay.',
       '// Icon A8 (alpha), to mau luc chay bang image_recolor.',
       '#pragma once', '#include "lvgl.h"', '#ifdef __cplusplus', 'extern "C" {', '#endif']
c = ['// SINH TU DONG bang firmware/retro/tools/gen_icons.py tu mockup/dock.html. Khong sua tay.',
     '#include "icons.h"', '']
for j in jobs:
    n, w, h = j['name'], j['w'], j['h']
    a = data[n]
    assert len(a) == w * h, n
    c.append('static const uint8_t d_%s[%d] = {' % (n, w * h))
    for y in range(h):
        c.append('  ' + ','.join('%d' % v for v in a[y * w:(y + 1) * w]) + ',')
    c.append('};')
    c.append('const lv_image_dsc_t icon_%s = {{LV_IMAGE_HEADER_MAGIC, LV_COLOR_FORMAT_A8, 0, %d, %d, %d, 0}, %d, d_%s, 0, 0};' % (n, w, h, w, w * h, n))
    c.append('')
    hdr.append('extern const lv_image_dsc_t icon_%s;  // %dx%d' % (n, w, h))
hdr.append('#define ICON_LEAF_FRAMES %d' % LEAF_FRAMES)
hdr.append('extern const lv_image_dsc_t* const icon_leaf_frames[ICON_LEAF_FRAMES];')
hdr += ['#ifdef __cplusplus', '}', '#endif', '']
c.append('const lv_image_dsc_t* const icon_leaf_frames[ICON_LEAF_FRAMES] = {' + ','.join('&icon_leaf_r%d' % i for i in range(LEAF_FRAMES)) + '};')
open(os.path.join(SRC, 'icons.h'), 'w').write('\n'.join(hdr))
open(os.path.join(SRC, 'icons.c'), 'w').write('\n'.join(c) + '\n')
tot = sum(len(v) for v in data.values())
print('icons: %d anh, %d byte du lieu' % (len(data), tot))
