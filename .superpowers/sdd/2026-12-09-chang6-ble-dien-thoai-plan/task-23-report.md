# Task 23 report
Status: DONE. Files: web/js/rv.js, web/js/conv.js, web/package.json ({"type":"module"}, needed so Node 18 treats .js as ESM),
web/tests/{rv,conv}.test.mjs, make_fixtures.py, fixtures/ (*.bin are gitignored globally, added with git add -f).

## API
rv.js: W,H,MAX_FRAMES,MAX_FILE,NPIX,MIN_DELAY,MAX_DELAY; toRgb565(rgba); encode([{px,delay}]) -> Uint8Array (same validation as Python).
conv.js: groupByTime(items{img,delay},k) -> [{img,delay}]; normDelay; checkCrop(src,crop); convertRendered([{rgba,delay}]) (pure core: group, to565,
 encode, halve loop, errors); load(file) (ImageDecoder for GIF/WebP with frameCount>1, else createImageBitmap with from-image orientation;
 limits 40 MP/frame, 1000 frames, 120 MP total, error "Ảnh quá lớn"); render(src,crop,i) (OffscreenCanvas, black background, smoothing high);
 convert(src,crop); ImgError; ERR_TOO_LONG (exact PC sentence).

## Deviations from Python
- Resize by canvas drawImage (not Pillow LANCZOS); alpha composited by filling black first.
- Static image delay 0; animated delay = round(duration_us/1000) then normDelay (<=10 -> 100, clamp 20..10000).
- Single-frame "too complex" message and "Không đọc được ảnh" wrapping ported. Animated sources with 1 frame treated as static.
- groupByTime tested against Python-generated cases (group_cases.json, 9 cases incl. test_imgconv ones), exact (img index, delay) equality.
- load/render/convert are untested in Node (browser-only); not run on a device.

## Tests
node --test web/tests: 23 pass, 0 fail (encode byte-equal to Python .rv for 4 sets, toRgb565, groupByTime x9+, 1 MB error sentence, halving success).
