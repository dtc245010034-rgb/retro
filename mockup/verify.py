#!/usr/bin/env python3
"""Kiểm tra và chụp mockup bằng Chrome headless (hồ sơ tạm, không đụng Chrome của người dùng).

  python3 -I mockup/verify.py dock-check           chữ không tràn ô, không ra ngoài 160x128, không đè nhau, nút bấm
  python3 -I mockup/verify.py dock-shots  OUT      chụp mọi trang dock x 3 bộ màu
  python3 -I mockup/verify.py app-check            app.html: không tràn ngang, không chữ bị cắt, tương phản chữ >= AA trên điểm ảnh đã vẽ
  python3 -I mockup/verify.py app-shots   OUT      chụp 6 màn app ở 1280x800, 1600x900, 1024x700
  python3 -I mockup/verify.py text-check          chữ Việt: dạng NFC, đủ glyph Be Vietnam Pro, không emoji
  python3 -I mockup/verify.py sheets      OUT      ghép dock-sheet.png và app-sheet.png (OUT có dock/ và app/ do dock-shots, app-shots tạo)
"""
import json, os, sys, time, unicodedata
HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(HERE, 'tools'))
from cdp import Chrome

DOCK = 'file://' + os.path.join(HERE, 'dock.html')
APP = 'file://' + os.path.join(HERE, 'app.html')
D3 = "dock.S.notifs[0].unread=false;"
DEVS = "[{n:'Đèn bàn',on:true,ok:true,ic:'bulb'},{n:'Quạt mini',on:false,ok:true,ic:'fan'},{n:'Đèn ngủ ở cửa sổ phòng khách',on:false,ok:false,ic:'bulb'},{n:'Ổ cắm bàn làm việc',on:true,ok:true,ic:'plug'}]"

# tên: (nhãn tiếng Việt, mã JS dựng màn hình)
CASES = {
 '01-home': ('Trang chủ', "dock.open(0)"),
 '02-home-dht-loi-pc-tat': ('Trang chủ, DHT lỗi, tắt PC', "dock.go({pc:false,dht:false});dock.open(0)"),
 '03-home-mat-wifi': ('Trang chủ, mất Wi-Fi', "dock.go({wifi:false});dock.open(0)"),
 '04-thoitiet': ('Thời tiết', "dock.open(1)"),
 '05-thoitiet-mat-mang': ('Thời tiết, mất mạng', "dock.go({wifi:false});dock.open(1)"),
 '06-thongbao-trang': ('Thông báo (chọn trang)', "dock.open(2)"),
 '07-thongbao-ds': ('Thông báo: danh sách', "dock.open(2,[{id:'list',sel:0}])"),
 '08-thongbao-chitiet': ('Thông báo: chi tiết', "dock.open(2,[{id:'list',sel:0},{id:'detail',i:0,sc:0}])"),
 '09-thongbao-dai-dau': ('Thông báo dài: đầu', "dock.notify(dock.LONG_NOTIF)"),
 '10-thongbao-dai-giua': ('Thông báo dài: giữa', "dock.notify(dock.LONG_NOTIF);dock.S.stack[1].sc=8;dock.render()"),
 '11-thongbao-dai-cuoi': ('Thông báo dài: cuối', "dock.notify(dock.LONG_NOTIF);dock.S.stack[1].sc=dock.bodyLines(dock.S.notifs[0])-3;dock.render()"),
 '12-thongbao-rong': ('Thông báo: trống', "dock.go({notifs:[]});dock.open(2)"),
 '13-thietbi': ('Thiết bị', "dock.go({devs:%s});dock.open(3)" % DEVS),
 '14-thietbi-chon': ('Thiết bị: đang chọn', "dock.go({devs:%s});dock.open(3,[{id:'list',sel:2}])" % DEVS),
 '15-thietbi-rong': ('Thiết bị: trống', "dock.go({devs:[]});dock.open(3)"),
 '16-caidat': ('Cài đặt', "dock.open(4)"),
 '17-caidat-menu': ('Cài đặt: đang chọn', "dock.open(4,[{id:'menu',sel:1}])"),
 '18-manhinh': ('Cài đặt: Màn hình', "dock.open(4,[{id:'menu',sel:0},{id:'display',sel:0}])"),
 '19-wifi': ('Cài đặt: Wi-Fi', "dock.open(4,[{id:'menu',sel:1},{id:'wifi',sel:1}])"),
 '20-wifi-cuoi': ('Wi-Fi: cuối danh sách', "dock.open(4,[{id:'menu',sel:1},{id:'wifi',sel:6}])"),
 '21-wifi-daluu': ('Wi-Fi: mạng đã lưu', "dock.open(4,[{id:'menu',sel:1},{id:'wifi',sel:5},{id:'saved',sel:0}])"),
 '22-wifi-quen': ('Wi-Fi: quên mạng (hỏi lại)', "dock.open(4,[{id:'menu',sel:1},{id:'wifi',sel:6},{id:'confirm',what:'forget',sel:0}])"),
 '23-doianh': ('Đổi ảnh qua điện thoại', "dock.open(4,[{id:'menu',sel:2},{id:'ble',sel:0}])"),
 '24-doianh-ma': ('Đổi ảnh: mã 6 số', "dock.go({bleLeft:178});dock.open(4,[{id:'menu',sel:2},{id:'ble',sel:0},{id:'blecode'}])"),
 '25-zigbee': ('Zigbee', "dock.open(4,[{id:'menu',sel:3},{id:'zigbee',sel:3}])"),
 '26-zigbee-ghep': ('Zigbee: đang ghép 3 phút', "dock.go({pairLeft:171,pairFound:false});dock.open(4,[{id:'menu',sel:3},{id:'zigbee',sel:3},{id:'pair'}])"),
 '27-zigbee-ghep-xong': ('Zigbee: ghép xong', "dock.go({pairFound:true});dock.open(4,[{id:'menu',sel:3},{id:'zigbee',sel:3},{id:'pair'}])"),
 '28-thongtin': ('Thông tin thiết bị', "dock.open(4,[{id:'menu',sel:4},{id:'device',sel:0}])"),
 '29-thongtin-cuoi': ('Thông tin: cuối danh sách', "dock.open(4,[{id:'menu',sel:4},{id:'device',sel:6}])"),
 '30-khoiphuc': ('Khôi phục gốc (hỏi lại)', "dock.open(4,[{id:'menu',sel:4},{id:'device',sel:6},{id:'confirm',what:'reset',sel:1}])"),
 '31-cho-la': ('Chờ: đồng hồ lá rơi', "dock.go({idleKind:'leaves',idle:true})"),
 '32-cho-anh-goc': ('Chờ: ảnh, giờ ở góc', "dock.go({idleKind:'corner',idle:true})"),
 '33-cho-anh-giua': ('Chờ: ảnh, giờ ở giữa', "dock.go({idleKind:'center',idle:true})"),
 '34-cho-anh-an-gio': ('Chờ: ảnh, ẩn giờ', "dock.go({idleKind:'none',idle:true})"),
}
# trường hợp xấu nhất, chỉ để kiểm tra (không chụp vào bảng)
STRESS = {
 'xau-home-so-dai': "dock.go({city:'Thành phố Hồ Chí Minh',temp:'38,8',hum:'90%',clk24:false});dock.open(0)",
 'xau-home-12h-mat-mang': "dock.go({clk24:false,wifi:false});dock.open(1)",
 'xau-ds-thongbao-dai': "dock.go({notifs:[dock.LONG_NOTIF].concat(dock.S.notifs)});dock.open(2,[{id:'list',sel:0}])",
 'xau-trang-thongbao-dai': "dock.go({notifs:[dock.LONG_NOTIF].concat(dock.S.notifs)});dock.open(2)",
 'xau-thietbi-ten-dai': "dock.go({devs:%s});dock.open(3,[{id:'list',sel:2}])" % DEVS,
 'xau-wifi-12h': "dock.go({clk24:false});dock.open(4,[{id:'menu',sel:1},{id:'wifi',sel:2}])",
 'xau-quen-mang-dai': "dock.go({net:'Mang_nha_hang_xom_rat_dai_2.4G'});dock.open(4,[{id:'menu',sel:1},{id:'wifi',sel:6},{id:'confirm',what:'forget',sel:1}])",
 'xau-chi-tiet-ngan': "dock.go({notifs:[{app:'A',from:'B',time:'1',unread:true,body:'Ngắn.'}]});dock.open(2,[{id:'list',sel:0},{id:'detail',i:0,sc:0}])",
}

CHECK_JS = r"""(()=>{
 const scr=document.getElementById('scr'),F=scr.getBoundingClientRect();
 const R=e=>{const r=e.getBoundingClientRect();return {l:r.left-F.left,t:r.top-F.top,r:r.right-F.left,b:r.bottom-F.top}};
 const inter=(a,b)=>({l:Math.max(a.l,b.l),t:Math.max(a.t,b.t),r:Math.min(a.r,b.r),b:Math.min(a.b,b.b)});
 const area=a=>Math.max(0,a.r-a.l)*Math.max(0,a.b-a.t);
 const inside=(a,b,e=.6)=>a.l>=b.l-e&&a.t>=b.t-e&&a.r<=b.r+e&&a.b<=b.b+e;
 const cv=document.createElement('canvas').getContext('2d');
 const out={over:[],outside:[],overlap:[],straddle:[],trunc:[],mq:[],lines:[],clipped:[],gap:[]};
 const texts=[...scr.querySelectorAll('.t')].filter(e=>e.textContent.trim()).map(e=>{
   const box=R(e),rg=document.createRange();rg.selectNodeContents(e);
   const rr=rg.getBoundingClientRect(),cs=getComputedStyle(e);
   let ink;
   if(e.classList.contains('nbody'))ink={l:box.l,t:box.t,r:box.r,b:box.b};
   else{ // khung mực thật của các ký tự: đỉnh dấu đến chân chữ, theo số đo font
     cv.font=cs.fontWeight+' '+cs.fontSize+' BVP';const m=cv.measureText(e.textContent),base=rr.top-F.top+m.fontBoundingBoxAscent;
     ink={l:rr.left-F.left,r:rr.right-F.left,t:base-m.actualBoundingBoxAscent,b:base+m.actualBoundingBoxDescent};
     ink.l=Math.max(ink.l,box.l);ink.r=Math.min(ink.r,box.r);
     // chữ có bị khung .t cắt theo chiều dọc không (khung có đệm đủ để dấu chồng không bị cắt)
     if(ink.t<box.t-.5||ink.b>box.b+.5)out.clipped.push(e.textContent.trim().slice(0,30)+' mực '+ink.t.toFixed(1)+'..'+ink.b.toFixed(1)+' khung '+box.t.toFixed(1)+'..'+box.b.toFixed(1))}
   return {e,box,ink,txt:e.textContent.trim().slice(0,40)}}).filter(o=>o.txt);
 for(const o of texts){const e=o.e;
   if(!inside(o.ink,{l:0,t:0,r:160,b:128},.01))out.outside.push(o.txt+' '+JSON.stringify(o.ink));
   if(e.scrollWidth>e.clientWidth+.5){ if(e.classList.contains('mq'))out.mq.push(o.txt); else if(e.classList.contains('ell'))out.trunc.push(o.txt); else out.over.push('rộng: '+o.txt+' '+e.scrollWidth+'>'+e.clientWidth)}
   if(!e.classList.contains('nbody')&&!e.classList.contains('mq')&&e.scrollHeight>e.clientHeight+.5)out.over.push('cao: '+o.txt+' '+e.scrollHeight+'>'+e.clientHeight);
   if(e.classList.contains('nbody')){const inner=e.firstElementChild,lh=+e.dataset.lh;
     if(e.clientHeight%lh!==0)out.lines.push('khung nội dung không chia hết dòng');
     const tr=new DOMMatrix(getComputedStyle(inner).transform).m42;if(Math.abs(tr%lh)>.01)out.lines.push('cuộn lệch dòng '+tr);
     const qs=[];const tw=document.createTreeWalker(inner,NodeFilter.SHOW_TEXT);let tn;while(tn=tw.nextNode()){const r2=document.createRange();r2.selectNodeContents(tn);qs.push(...r2.getClientRects())}
     for(const q of qs){ // khung dòng = vùng chữ 14 px + 3 px mỗi phía (dòng cao 20 px)
       const t=q.top-F.top-3,b=q.bottom-F.top+3,B=o.box;
       if((t<B.t-.5&&b>B.t+.5)||(t<B.b-.5&&b>B.b+.5))out.lines.push('dòng bị cắt nửa '+Math.round(t)+'-'+Math.round(b))}}}
 // nhãn chạy ngang phải cách chữ bên cạnh cùng hàng ít nhất 6 px
 for(const m of texts.filter(o=>o.e.classList.contains('mq')))for(const o of texts){if(o===m)continue;
   const dy=Math.min(m.box.b,o.box.b)-Math.max(m.box.t,o.box.t);if(dy>6&&o.ink.l>=m.box.r-.5&&o.ink.l-m.box.r<6)out.gap.push(m.txt+' / '+o.txt+' hở '+(o.ink.l-m.box.r).toFixed(1)+' px')}
 for(let i=0;i<texts.length;i++)for(let j=i+1;j<texts.length;j++){const a=texts[i].ink,b=texts[j].ink;
   const x=inter(a,b);if(x.r-x.l>.3&&x.b-x.t>1.2)out.overlap.push(texts[i].txt+' / '+texts[j].txt)}
 const panels=[...scr.querySelectorAll('.p,.btn,.sel')].map(e=>R(e));
 for(const o of texts)for(const P of panels){const x=inter(o.ink,P);if(area(x)>.3&&!inside(o.ink,P,.6))out.straddle.push(o.txt)}
 return out})()"""

COVER_JS = r"""(()=>{const b=document.querySelector('#scr .nbody'),inner=b.firstElementChild,I=inner.getBoundingClientRect(),B=b.getBoundingClientRect();
 const all=[],vis=[],qs=[];const tw=document.createTreeWalker(inner,NodeFilter.SHOW_TEXT);let tn;while(tn=tw.nextNode()){const r2=document.createRange();r2.selectNodeContents(tn);qs.push(...r2.getClientRects())}
 for(const q of qs){if(q.width<.5)continue;const id=Math.round(q.top-I.top);if(!all.includes(id))all.push(id);
  if(q.top-3>=B.top-.5&&q.bottom+3<=B.bottom+.5&&!vis.includes(id))vis.push(id)}
 return {all,vis}})()"""

MQ_JS = r"""(()=>{const out=[];for(const b of document.querySelectorAll('#scr .mq')){const mi=b.firstElementChild,w=+b.dataset.mqw,bw=b.clientWidth,txt=b.textContent.slice(0,30);
 if(w<=bw+.5){out.push({txt,fits:true});continue}
 const gap=parseFloat(getComputedStyle(mi).getPropertyValue('--gap')),B=b.getBoundingClientRect();mi.style.animation='none';
 const cl=getComputedStyle(b).overflowX;
 for(const [name,off] of [['dau',0],['duoi',-(w-bw)],['noi-vong',-(w+gap)]]){mi.style.transform='translateX('+off+'px)';
  const sp=[...mi.children].filter(e=>e.tagName==='SPAN'),r1=sp[0].getBoundingClientRect(),r2=sp[1].getBoundingClientRect();
  out.push({txt,name,clip:cl,bw,gap,r1:[r1.left-B.left,r1.right-B.left],r2:[r2.left-B.left,r2.right-B.left],anim:mi.style.animationName})}}
 return out})()"""

CLIP_JS = r"""(()=>{ // khung dòng + đệm có đủ chỗ cho dấu chồng của chữ Việt không (khoảng trống >= 0)
 const caps='ẤẦẨẪẬẮẰẲẴẶẾỀỂỄỆỐỒỔỖỘỚỜỞỠỢỨỪỬỮỰỲỴỶỸ',low='áạảãấầẩẫậắằẳẵặéẹẻẽếềểễệíịỉĩóọỏõốồổỗộớờởỡợúụủũứừửữựýỳỵỷỹ gjpqy,;()[]',num='0123456789:,.°-%/';
 const c=document.createElement('canvas').getContext('2d'),res=[];
 for(const [sz,lh,ext,w,S,tag] of [[11,14,3,500,caps+low,'chữ'],[11,14,3,600,caps+low,'chữ'],[14,18,4,600,caps+low,'chữ'],[28,32,2,700,num,'số'],[11,20,0,500,caps+low,'nội dung thông báo'],[11,20,0,600,caps+low,'người gửi trong vùng cuộn']]){
   c.font=w+' '+sz+'px BVP';const m=c.measureText(S);
   const base=ext+(lh-(m.fontBoundingBoxAscent+m.fontBoundingBoxDescent))/2+m.fontBoundingBoxAscent;
   res.push({sz,lh,w,tag,above:+(base-m.actualBoundingBoxAscent).toFixed(2),below:+((ext+lh-(base-ext))-m.actualBoundingBoxDescent).toFixed(2)})}
 return res})()"""


def dock_page(c, scale=1):
    c.size(1280, 800)
    c.goto(DOCK + '?still&scale=%d' % scale)


def run_case(c, th, js):
    c.js("dock.reset();dock.go({theme:%d,idleAfter:3});1" % th)
    c.js(js + ";1")
    time.sleep(.08)


def dock_check():
    c = Chrome(); bad = 0; n = 0
    try:
        dock_page(c, 1)
        print('Cỡ chữ và dấu chồng (khoảng trống trên/dưới trong khung chữ, phải >= 0):')
        for r in c.js(CLIP_JS):
            ok = r['above'] >= -0.01 and r['below'] >= -0.01
            print('  %2dpx dòng %2d w%d %-20s chừa trên %5.2f dưới %5.2f px  %s' % (r['sz'], r['lh'], r['w'], r['tag'], r['above'], r['below'], 'ok' if ok else 'CẮT'))
            bad += (not ok)
        allc = [(k, v[1]) for k, v in CASES.items()] + list(STRESS.items())
        trunc = {}
        for th in range(3):
            for name, js in allc:
                run_case(c, th, js); n += 1
                r = c.js(CHECK_JS)
                for k in ('over', 'outside', 'overlap', 'straddle', 'lines', 'clipped', 'gap'):
                    for m in r[k]:
                        bad += 1; print('LỖI [%s | bộ màu %d] %s: %s' % (name, th, k, m))
                for m in r['trunc']: trunc.setdefault(m, set()).add(name)
        # cuộn từng bước trong thông báo dài: không dòng nào bị cắt nửa
        for th in range(3):
            run_case(c, th, "dock.notify(dock.LONG_NOTIF)")
            total = c.js("dock.bodyLines(dock.S.notifs[0])")
            steps = 0
            while True:
                r = c.js(CHECK_JS); n += 1; steps += 1
                for k in ('over', 'outside', 'overlap', 'straddle', 'lines', 'clipped', 'gap'):
                    for m in r[k]:
                        bad += 1; print('LỖI [cuộn bước %d | bộ màu %d] %s: %s' % (steps, th, k, m))
                before = c.js("dock.S.stack[1].sc"); c.js("dock.press(2)")
                if c.js("dock.S.stack[1].i") != 0 or c.js("dock.S.stack[1].sc") == before and steps > 40: break
                if c.js("dock.S.stack[1].sc") == before: break
            print('Thông báo dài: %d dòng, %d bước cuộn, bộ màu %d' % (total, steps, th))
        # nhãn chạy ngang: trạng thái đầu, đuôi (đọc hết chữ), nối vòng; vùng cuộn phủ mọi dòng kể cả người gửi xuống dòng
        for th in range(3):
            run_case(c, th, "dock.notify(dock.LONG_NOTIF)")
            res = c.js(MQ_JS); marq = [m for m in res if not m.get('fits')]
            bad += (len(marq) == 0)
            if not marq: print('LỖI nhãn chạy ngang không xuất hiện ở thông báo dài')
            for m in marq:
                ok = (m['clip'] != 'visible' and abs(m['r1'][0]) < .6) if m['name'] == 'dau' else \
                     (m['r1'][1] <= m['bw'] + .6 and m['r1'][1] >= m['bw'] - 1 and m['r2'][0] >= m['bw'] + m['gap'] - 1) if m['name'] == 'duoi' else \
                     (abs(m['r2'][0]) < .6)
                bad += (not ok)
                print('  %s nhãn “%s” [%s] chữ 1 %.1f..%.1f, chữ 2 %.1f..%.1f, khung %d, hở %d px, bộ màu %d' % ('ok  ' if ok else 'LỖI', m['txt'], m['name'], m['r1'][0], m['r1'][1], m['r2'][0], m['r2'][1], m['bw'], m['gap'], th))
        for th in range(3):
            for label, js in (('người gửi dài', "dock.notify(dock.LONG_NOTIF)"), ('người gửi ngắn', "dock.notify(dock.S.notifs[1])")):
                run_case(c, th, js); seen = set(); allids = set(); last = None
                for _ in range(60):
                    cv = c.js(COVER_JS); allids |= set(cv['all']); seen |= set(cv['vis']); last = cv
                    sc = c.js("dock.S.stack[1].sc"); c.js("dock.press(2)")
                    if c.js("dock.S.stack[1].i") != 0 or c.js("dock.S.stack[1].sc") == sc: break
                miss = sorted(allids - seen)
                ok = not miss and max(allids) in last['vis']
                bad += (not ok)
                print('  %s vùng cuộn (%s, bộ màu %d): %d dòng, %d dòng từng hiện trọn%s, dòng cuối %s' % ('ok  ' if ok else 'LỖI', label, th, len(allids), len(seen), '' if not miss else ', THIẾU ' + str(miss), 'đọc được' if max(allids) in last['vis'] else 'KHÔNG tới được'))
        print('\nChữ bị cắt thành “…” (chủ ý, là nội dung người dùng hoặc tên dài):')
        for m, w in sorted(trunc.items()): print('  %-44s (%d tình huống)' % (m, len(w)))
        # nút bấm
        bad += buttons_test(c)
        print('\nJS lỗi:', c.errors or 'không'); bad += len(c.errors)
        print('Đã kiểm tra %d màn, %d lỗi' % (n, bad))
    finally:
        c.close()
    return bad


def buttons_test(c):
    bad = 0
    def S(e): return c.js(e)
    def check(cond, msg):
        nonlocal bad
        print('  %s %s' % ('ok  ' if cond else 'LỖI', msg)); bad += (not cond)
    print('\nNút bấm (sự kiện bàn phím thật, và chuột lên nút trên hộp):')
    c.js("dock.reset()")
    c.key('ArrowDown'); check(S("dock.S.page") == 1, '▼ ở màn Trang chủ chuyển sang Thời tiết')
    c.key('ArrowUp'); check(S("dock.S.page") == 0, '▲ quay về Trang chủ')
    c.key('ArrowUp'); check(S("dock.S.page") == 4, '▲ từ Trang chủ vòng sang Cài đặt (5 trang xoay vòng)')
    c.key('Enter'); check(S("dock.S.focus") is True and S("dock.S.stack.length") == 1, 'OK ở Cài đặt vào menu')
    c.key('ArrowDown'); check(S("dock.S.stack[0].sel") == 1, '▼ trong menu di chuyển xuống Wi-Fi')
    c.key('Enter'); check(S("dock.S.stack.length") == 2 and S("dock.S.stack[1].id") == 'wifi', 'OK vào Wi-Fi')
    c.key('Enter', down=True, up=False); time.sleep(.8); c.key('Enter', down=False, up=True); time.sleep(.1)
    check(S("dock.S.stack.length") == 1, 'giữ OK 0,8 giây = quay lại một cấp (về menu)')
    check(S("dock.S.stack[0].sel") == 1, '… và nhớ vị trí đã chọn')
    c.key('Enter', down=True, up=False); time.sleep(.8); c.key('Enter', down=False, up=True); time.sleep(.1)
    check(S("dock.S.focus") is False and S("dock.S.page") == 4, 'giữ OK lần nữa = thoát về chọn trang, vẫn ở Cài đặt')
    c.js("dock.reset();dock.open(4,[{id:'menu',sel:0},{id:'display',sel:0}])")
    b0 = S("dock.S.bright"); c.key('Enter'); check(S("dock.S.bright") == b0 % 5 + 1, 'OK ở dòng Độ sáng đổi độ sáng')
    c.key('Enter', down=True, up=False); time.sleep(.3); c.key('Enter', down=False, up=True)
    check(S("dock.S.stack.length") == 2, 'OK bấm ngắn (nhả trước 0,6 giây) không bị tính là giữ')
    c.js("dock.reset();dock.open(4,[{id:'menu',sel:0},{id:'display',sel:1}])")
    t0 = S("dock.S.theme"); c.key('Enter'); check(S("dock.S.theme") == (t0 + 1) % 3, 'OK ở dòng Bộ màu đổi bộ màu')
    # màn chờ: lần bấm đầu chỉ đánh thức
    c.js("dock.reset();dock.go({idle:true})"); p0 = S("dock.S.page")
    c.key('ArrowDown'); check(S("dock.S.idle") is False and S("dock.S.page") == p0, 'đang chờ: bấm ▼ lần đầu chỉ đánh thức, chưa đổi trang')
    c.key('ArrowDown'); check(S("dock.S.page") == p0 + 1, '… bấm lần hai mới đổi trang')
    c.js("dock.reset();dock.go({idle:true})"); c.key('Enter', down=True, up=False); time.sleep(.8); c.key('Enter', down=False, up=True)
    check(S("dock.S.idle") is False and S("dock.S.focus") is False, 'đang chờ: giữ OK cũng chỉ đánh thức')
    # nút trên hộp bằng chuột
    c.js("dock.reset()"); r = c.js("(()=>{const e=document.querySelector('[data-b=\"2\"]').getBoundingClientRect();return [e.x+e.width/2,e.y+e.height/2]})()")
    c.send('Input.dispatchMouseEvent', type='mousePressed', x=r[0], y=r[1], button='left', clickCount=1)
    c.send('Input.dispatchMouseEvent', type='mouseReleased', x=r[0], y=r[1], button='left', clickCount=1)
    check(S("dock.S.page") == 1, 'bấm chuột vào nút ▼ trên hộp chuyển trang')
    r = c.js("(()=>{const e=document.querySelector('[data-b=\"1\"]').getBoundingClientRect();return [e.x+e.width/2,e.y+e.height/2]})()")
    c.js("dock.reset();dock.open(4,[{id:'menu',sel:0},{id:'display',sel:0}])")
    c.send('Input.dispatchMouseEvent', type='mousePressed', x=r[0], y=r[1], button='left', clickCount=1); time.sleep(.8)
    c.send('Input.dispatchMouseEvent', type='mouseReleased', x=r[0], y=r[1], button='left', clickCount=1)
    check(S("dock.S.stack.length") == 1, 'giữ chuột 0,8 giây trên nút OK = quay lại')
    # thiết bị: bật/tắt có xác nhận, thiết bị mất liên lạc không giả vờ bật
    c.js("dock.reset();dock.open(3,[{id:'list',sel:0}])"); on0 = S("dock.S.devs[0].on")
    c.key('Enter'); check(S("dock.S.devs[0].pend") is True and S("dock.S.devs[0].on") == on0, 'bấm OK trên thiết bị: hiện “Đang gửi…”, chưa đổi trạng thái')
    time.sleep(1); check(S("dock.S.devs[0].on") == (not on0), '… sau khi có phản hồi mới đổi')
    c.js("dock.open(3,[{id:'list',sel:2}])"); on2 = S("dock.S.devs[2].on"); c.key('Enter'); time.sleep(1.4)
    check(S("dock.S.devs[2].on") == on2 and S("dock.S.devs[2].ok") is False, 'thiết bị không phản hồi: không đổi trạng thái giả')
    # thông báo mới: tự hiện, đánh thức, đánh dấu đã đọc
    c.js("dock.reset();dock.go({idle:true});document.getElementById('sNotif').click()")
    check(S("dock.S.idle") is False and S("dock.PAGES[dock.S.page].id") == 'notif' and S("dock.S.stack[1].id") == 'detail', 'thông báo mới: thoát chờ và tự hiện nội dung')
    return bad


# ---------------------------------------------------------------- ảnh chụp
def dock_shots(out):
    os.makedirs(out, exist_ok=True)
    c = Chrome()
    try:
        c.size(1280, 800); c.goto(DOCK + '?still')
        rect = c.js("(()=>{const r=document.getElementById('lcd').getBoundingClientRect();return [r.x,r.y,r.width,r.height]})()")
        for th in range(3):
            for name, (lab, js) in CASES.items():
                run_case(c, th, js); time.sleep(.1)
                c.shot('%s/t%d-%s.png' % (out, th, name), clip=rect)
        # bản 1x (điểm ảnh thật) của vài trang, để xem chữ 11 px có đọc được không
        c.goto(DOCK + '?still&scale=1')
        r1 = c.js("(()=>{const r=document.getElementById('lcd').getBoundingClientRect();return [r.x,r.y,r.width,r.height]})()")
        for name in ('08-thongbao-chitiet', '19-wifi', '01-home'):
            run_case(c, 0, CASES[name][1]); c.shot('%s/px1-%s.png' % (out, name), clip=r1)
        # chụp cả vỏ TV
        c.goto(DOCK + '?still'); run_case(c, 0, CASES['01-home'][1]); c.shot(out + '/tv-full.png')
        print('JS lỗi:', c.errors or 'không')
    finally:
        c.close()



# ---------------------------------------------------------------- app.html
APP_PAGES = ['tong-quan', 'thong-bao', 'thoi-tiet', 'man-cho', 'thiet-bi', 'cai-dat']
APP_NAMES = {'tong-quan': 'Tổng quan', 'thong-bao': 'Thông báo', 'thoi-tiet': 'Thời tiết', 'man-cho': 'Màn chờ', 'thiet-bi': 'Thiết bị', 'cai-dat': 'Cài đặt'}
APP_CHECK_JS = r"""(()=>{
 const main=document.getElementById('main'),page=document.querySelector('.page.on');const side=document.querySelector('aside');
 const out={hscroll:[],clipped:[],overlap:[],outside:[],trunc:[],fields:[]};
 if(document.documentElement.scrollWidth>innerWidth+1)out.hscroll.push('trang '+document.documentElement.scrollWidth+'>'+innerWidth);
 if(main.scrollWidth>main.clientWidth+1)out.hscroll.push('khung nội dung '+main.scrollWidth+'>'+main.clientWidth);
 const hid=e=>e.closest('[hidden]')||getComputedStyle(e).visibility==='hidden'||getComputedStyle(e).display==='none';
 const boxes=['.pane','.drop','.btn','.tog button','.lcd','.net','.swatch button','.log','.thumb','.name-in','.res button'];
 const rects=[],walker=document.createTreeWalker(page,NodeFilter.SHOW_TEXT);let n;
 while(n=walker.nextNode()){if(!n.textContent.trim())continue;const el=n.parentElement;if(hid(el))continue;
  const r=document.createRange();r.selectNodeContents(n);const rs=[...r.getClientRects()].filter(q=>q.width>0.5&&q.height>0.5);if(!rs.length)continue;
  const sc=el.closest('.inst');if(sc){const R=sc.getBoundingClientRect(),q=r.getBoundingClientRect();if(q.top<R.top-1||q.bottom>R.bottom+1)continue}
  const ell=el.closest('.ell');
  if(ell&&ell.scrollWidth>ell.clientWidth+.5){out.trunc.push(n.textContent.trim().slice(0,50));continue}
  const b=r.getBoundingClientRect();
  let host=null;for(const sel of boxes){const h=el.closest(sel);if(h&&(!host||host.contains(h)))host=h}
  if(host){const H=host.getBoundingClientRect();if(b.left<H.left-1||b.right>H.right+1||b.top<H.top-1||b.bottom>H.bottom+1)out.outside.push(n.textContent.trim().slice(0,40)+' ngoài '+(host.className||host.tagName))}
  if(!el.closest('.log')&&(b.left<0||b.right>innerWidth+1))out.outside.push('ngoài cửa sổ: '+n.textContent.trim().slice(0,40));
  for(const q of rs)rects.push({q,t:n.textContent.trim().slice(0,30),el})}
 for(let i=0;i<rects.length;i++)for(let j=i+1;j<rects.length;j++){const a=rects[i].q,b=rects[j].q;
  if(rects[i].el===rects[j].el)continue;
  const w=Math.min(a.right,b.right)-Math.max(a.left,b.left),h=Math.min(a.bottom,b.bottom)-Math.max(a.top,b.top);
  if(w>1&&h>3)out.overlap.push(rects[i].t+' / '+rects[j].t)}
 for(const e of page.querySelectorAll('*')){if(hid(e))continue;const cs=getComputedStyle(e);
  if(e.matches('input:not([type=checkbox]):not([type=range]),select,textarea')){ if(e.scrollWidth>e.clientWidth+1&&!e.matches('textarea'))out.fields.push((e.id||e.name||e.tagName)+' chữ dài hơn ô')}
  if(/(hidden|clip)/.test(cs.overflowX+cs.overflowY)&&!e.matches('.ell,.bar,.bar i,.lcd,.thumb,.sw,.pane,.inst,html,body')&&(e.scrollWidth>e.clientWidth+1||e.scrollHeight>e.clientHeight+1))out.clipped.push((e.className||e.tagName)+' '+e.scrollWidth+'x'+e.scrollHeight+' trong '+e.clientWidth+'x'+e.clientHeight)}
 return out})()"""


# ---- tương phản chữ trên nền mờ: đo trên điểm ảnh đã vẽ (ảnh rừng + kính mờ), điểm xấu nhất dưới từng dòng chữ ----
APP_TEXT_JS = r"""(()=>{
 const items=[],roots=[document.querySelector('aside'),document.querySelector('.page.on')];
 const hid=e=>e.closest('[hidden]')||getComputedStyle(e).visibility==='hidden'||getComputedStyle(e).display==='none';
 const col=c=>{const m=c.match(/rgba?\(([^)]+)\)/)[1].split(',').map(parseFloat);return [m[0],m[1],m[2],m.length>3?m[3]:1]};
 const eff=el=>{let o=1;for(let e=el;e&&e!==document.documentElement;e=e.parentElement)o*=parseFloat(getComputedStyle(e).opacity);return o};
 const clipped=(el,b)=>{for(let e=el.parentElement;e&&e!==document.body;e=e.parentElement){const cs=getComputedStyle(e);
   if(/(hidden|auto|scroll|clip)/.test(cs.overflowX+cs.overflowY)){const r=e.getBoundingClientRect();
     if(b.left<r.left-1||b.right>r.right+1||b.top<r.top-1||b.bottom>r.bottom+1)return true}}return false};
 const fixed=root=>root===document.querySelector('aside');
 const add=(t,el,b,c,fs,fw,fx)=>{if(b.width<1||b.height<1)return;if(b.top<0||b.bottom>innerHeight||b.left<0||b.right>innerWidth)return;if(clipped(el,b))return;
   items.push({t:t.slice(0,40),x:b.left,y:b.top,w:b.width,h:b.height,ay:fx?b.top:b.top+document.getElementById('main').scrollTop,c:c,o:eff(el),fs:fs,fw:fw})};
 for(const root of roots){
  const wk=document.createTreeWalker(root,NodeFilter.SHOW_TEXT);let n;
  while(n=wk.nextNode()){if(!n.textContent.trim())continue;const el=n.parentElement;if(hid(el))continue;
   const cs=getComputedStyle(el),r=document.createRange();r.selectNodeContents(n);
   for(const q of r.getClientRects())add(n.textContent.trim(),el,q,col(cs.color),parseFloat(cs.fontSize),parseInt(cs.fontWeight),fixed(root))}
  for(const e of root.querySelectorAll('input:not([type=checkbox]):not([type=range]),select,textarea')){if(hid(e))continue;
   const cs=getComputedStyle(e),b=e.getBoundingClientRect(),pl=parseFloat(cs.paddingLeft)+parseFloat(cs.borderLeftWidth),pt=parseFloat(cs.paddingTop)+parseFloat(cs.borderTopWidth);
   const has=e.tagName==='SELECT'||e.value;let c=col(cs.color);if(!has){c=col(getComputedStyle(e,'::placeholder').color)}
   const fs=parseFloat(cs.fontSize);
   add((e.value||e.placeholder||e.tagName).slice(0,30),e,{left:b.left+pl,right:Math.min(b.right-pl-(e.tagName==='SELECT'?24:0),b.left+pl+Math.min(60,b.width/3)),top:b.top+pt+1,bottom:b.top+pt+fs*1.1,width:1,height:1},c,fs,parseInt(cs.fontWeight))}}
 return items})()"""
HIDE_TEXT_JS = "(()=>{const s=document.createElement('style');s.id='hide-text';s.textContent='*{color:transparent!important;-webkit-text-fill-color:transparent!important;text-shadow:none!important}::placeholder{color:transparent!important}';document.head.appendChild(s)})()"
SHOW_TEXT_JS = "(()=>{const s=document.getElementById('hide-text');if(s)s.remove()})()"
CONTRAST_MIN, CONTRAST_MIN_LARGE = 4.5, 3.0


def _lum(a):
    import numpy as np
    a = a / 255.0
    a = np.where(a <= 0.03928, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    return 0.2126 * a[..., 0] + 0.7152 * a[..., 1] + 0.0722 * a[..., 2]


def contrast_page(c, tag, verbose=False):
    """Trả về (số lỗi, tỉ lệ thấp nhất, số dòng chữ đã đo). Cuộn khung nội dung từng bước để đo cả phần dưới."""
    import numpy as np, tempfile
    from PIL import Image
    H = c.js('innerHeight'); sh = c.js("document.getElementById('main').scrollHeight"); ch = c.js("document.getElementById('main').clientHeight")
    seen = set(); bad = 0; worst = (99, ''); n = 0
    top = 0
    while True:
        c.js("document.getElementById('main').scrollTop=%d" % top); time.sleep(.25)
        items = c.js(APP_TEXT_JS)
        c.js(HIDE_TEXT_JS); time.sleep(.1)
        f = tempfile.mktemp(suffix='.png'); c.shot(f); c.js(SHOW_TEXT_JS)
        im = np.asarray(Image.open(f).convert('RGB')).astype(float); os.remove(f)
        for it in items:
            key = (it['t'], round(it['x']), round(it['ay']))
            if key in seen: continue
            seen.add(key)
            x0, x1 = max(0, int(it['x'])), min(im.shape[1], int(it['x'] + it['w']) + 1)
            y0, y1 = max(0, int(it['y'])), min(im.shape[0], int(it['y'] + it['h']) + 1)
            if x1 <= x0 or y1 <= y0: continue
            bg = im[y0:y1, x0:x1].reshape(-1, 3)
            r, g, b, al = it['c']; a = al * it['o']
            fg = a * np.array([r, g, b]) + (1 - a) * bg
            L1, L2 = _lum(fg), _lum(bg)
            ratio = (np.maximum(L1, L2) + .05) / (np.minimum(L1, L2) + .05)
            m = float(ratio.min()); n += 1
            need = CONTRAST_MIN_LARGE if (it['fs'] >= 24 or (it['fs'] >= 18.66 and it['fw'] >= 700)) else CONTRAST_MIN
            if m < worst[0]: worst = (m, it['t'])
            if m < need:
                bad += 1; print('LỖI [%s] tương phản %.2f < %.1f: “%s” (%gpx w%d)' % (tag, m, need, it['t'], it['fs'], it['fw']))
        if top + ch >= sh - 1: break
        top += max(200, ch - 140)
    c.js("document.getElementById('main').scrollTop=0")
    if verbose: print('  tương phản [%s] %d dòng chữ, thấp nhất %.2f (“%s”)' % (tag, n, worst[0], worst[1]))
    return bad, worst[0], n


def app_bg_check(c):
    """Mọi nền có sẵn, màu trơn và ảnh người dùng chọn: tương phản AA ở độ mờ mặc định và ở mức thấp nhất của thanh trượt; bán kính; nhớ lựa chọn."""
    import tempfile, numpy as np
    from PIL import Image
    bad = 0; cstat = []
    c.size(1280, 800)
    c.goto(APP + '#cai-dat', wait=.7); c.js("localStorage.clear()"); c.goto(APP + '#cai-dat', wait=.7)
    # bán kính: kính <= 10, mọi thứ khác <= 10 trừ công tắc
    r = c.js("""[...document.querySelectorAll('body *')].filter(e=>!e.closest('.sw')&&!e.matches('.sw,input[type=range],iframe,.bg,.bg *,svg,svg *')&&parseFloat(getComputedStyle(e).borderTopLeftRadius)>10.01).map(e=>(e.className||e.tagName)+' '+getComputedStyle(e).borderTopLeftRadius).slice(0,5)""")
    for m in r: bad += 1; print('LỖI bán kính > 10 px:', m)
    r = c.js("""[...document.querySelectorAll('.btn,input[type=text],input[type=password],select,textarea,.drop,.log')].filter(e=>parseFloat(getComputedStyle(e).borderTopLeftRadius)>6.01).map(e=>(e.className||e.tagName)).slice(0,5)""")
    for m in r: bad += 1; print('LỖI bán kính nút/ô nhập > 6 px:', m)
    pane = c.js("getComputedStyle(document.querySelector('.pane')).borderTopLeftRadius")
    print('  %s bán kính: kính %s, nút và ô nhập <= 6 px, công tắc giữ nguyên' % ('ok  ' if pane == '10px' else 'LỖI', pane)); bad += (pane != '10px')
    tests = [('Rừng sương', "{k:'img',i:0}"), ('Núi và hồ', "{k:'img',i:1}"), ('Sườn núi', "{k:'img',i:2}"),
             ('màu trơn sáng', "{k:'color',color:'#d9d3bd'}"), ('màu trơn tối', "{k:'color',color:'#2c3a2a'}")]
    tmp = tempfile.mkdtemp(prefix='retro-bg-')
    rng = np.random.default_rng(3)
    for name, base in (('dark', 24), ('mid', 125), ('light', 235)):  # ảnh thử của người dùng: tối, xám giữa, sáng
        h, w = 640, 960
        a = np.clip(base + rng.normal(0, 22, (h, w, 1)) + np.linspace(-20, 20, w)[None, :, None], 0, 255).repeat(3, axis=2).astype('uint8')
        Image.fromarray(a).save('%s/%s.jpg' % (tmp, name), quality=80)
    for name, js in tests:
        for a in (69, 0):
            c.goto(APP + '#tong-quan', wait=.5); c.js("RetroBg.set(Object.assign(%s,{a:%d}))" % (js, a)); time.sleep(.4)
            mn = c.js("RetroBg.min()"); val = c.js("+document.getElementById('bg-a').value"); smin = c.js("+document.getElementById('bg-a').min")
            ok = smin == mn and val >= mn
            if not ok: bad += 1; print('LỖI [%s] thanh trượt min %s, giá trị %s, tính được %s' % (name, smin, val, mn))
            for pg in APP_PAGES:
                c.js("location.hash='#%s'" % pg); time.sleep(.25)
                b, lo, k = contrast_page(c, 'nền %s, mờ %d%%, %s' % (name, val, pg)); bad += b; cstat.append((lo, k, name, val))
        print('  nền %-14s: mức thấp nhất của thanh trượt %d%%, đã đo ở %d%% và %d%%' % (name, mn, 69 if mn <= 69 else mn, mn))
    for name in ('dark', 'mid', 'light'):
        c.goto(APP + '#cai-dat', wait=.5)
        doc = c.send('DOM.getDocument'); nid = c.send('DOM.querySelector', nodeId=doc['root']['nodeId'], selector='#bg-file')['nodeId']
        c.send('DOM.setFileInputFiles', files=['%s/%s.jpg' % (tmp, name)], nodeId=nid); time.sleep(1.2)
        st = c.js("RetroBg.state.k+' '+document.getElementById('bg-img').src.slice(0,5)")
        ok = st == 'custom blob:'; print('  %s ảnh của bạn (%s) áp ngay bằng object URL: %s' % ('ok  ' if ok else 'LỖI', name, st)); bad += (not ok)
        mn = c.js("RetroBg.min()")
        for a in (69, 0):
            c.js("RetroBg.set({a:%d})" % a); time.sleep(.3)
            val = c.js("+document.getElementById('bg-a').value")
            for pg in APP_PAGES:
                c.js("location.hash='#%s'" % pg); time.sleep(.25)
                b, lo, k = contrast_page(c, 'ảnh của bạn %s, mờ %d%%, %s' % (name, val, pg)); bad += b; cstat.append((lo, k, 'ảnh ' + name, val))
        print('  ảnh của bạn %-5s: mức thấp nhất %d%%' % (name, mn))
    # nhớ lựa chọn: bấm ô Sườn núi, tải lại, còn nguyên
    c.goto(APP + '#cai-dat', wait=.5); c.js("localStorage.clear()"); c.goto(APP + '#cai-dat', wait=.5)
    c.js("document.querySelector('#bg-list button[data-i=\"2\"]').click()"); time.sleep(.3)
    c.goto(APP + '#cai-dat', wait=.6)
    st = c.js("RetroBg.state.k+RetroBg.state.i+' '+document.getElementById('bg-img').getAttribute('src')")
    ok = st == 'img2 assets/mist-slope.jpg'; print('  %s lựa chọn nền được nhớ sau khi tải lại: %s' % ('ok  ' if ok else 'LỖI', st)); bad += (not ok)
    c.js("localStorage.clear()")
    import shutil; shutil.rmtree(tmp, ignore_errors=True)
    print('Tương phản trên mọi nền: %d dòng chữ ở %d lượt, thấp nhất %.2f' % (sum(k for _, k, _, _ in cstat), len(cstat), min(lo for lo, _, _, _ in cstat)))
    return bad


def app_safety_check(c):
    """Escape thuộc tính, khôi phục ảnh của bạn sau khi tải lại, hạn mức localStorage, thu hồi object URL, file hỏng, dữ liệu lưu xấu."""
    import tempfile, shutil, numpy as np
    from PIL import Image
    bad = 0; tmp = tempfile.mkdtemp(prefix='retro-fix-')
    rng = np.random.default_rng(5)
    a = np.clip(rng.normal(150, 30, (300, 400, 3)), 0, 255).astype('uint8'); Image.fromarray(a).save(tmp + '/a.png')
    open(tmp + '/x.txt', 'w').write('không phải ảnh'); open(tmp + '/bad.jpg', 'wb').write(b'\xff\xd8\xff\xe0 hong het')
    def ok(cond, msg):
        nonlocal bad
        print('  %s %s' % ('ok  ' if cond else 'LỖI', msg)); bad += (not cond)
    def fresh(pg):
        c.goto('about:blank', wait=.1); c.goto(APP + '#' + pg, wait=.7)
    def pick(path):
        doc = c.send('DOM.getDocument'); nid = c.send('DOM.querySelector', nodeId=doc['root']['nodeId'], selector='#bg-file')['nodeId']
        c.send('DOM.setFileInputFiles', files=[path], nodeId=nid); time.sleep(1.2)
    c.size(1280, 800)
    # 1. escape: tên app từ bên ngoài không chạy được mã
    fresh('thong-bao'); c.js("localStorage.clear()"); fresh('thong-bao')
    c.js("window.__pwn=0;window.alert=()=>{window.__pwn++}")
    names = ['" onfocus="alert(1)" autofocus="', '<img src=x onerror=window.__pwn=1>', "'><svg onload=window.__pwn=2>"]
    for nm in names:
        c.js("document.getElementById('tb-name').value=%s;document.getElementById('tb-name-go').click()" % json.dumps(nm)); time.sleep(.2)
    time.sleep(.5)
    r = c.js("""(()=>{const li=[...document.querySelectorAll('#tb-apps li')].slice(0,3);
      return {pwn:window.__pwn,img:document.querySelectorAll('#tb-apps img,#tb-apps svg').length,attr:[...document.querySelectorAll('#tb-apps *')].filter(e=>e.hasAttribute('onfocus')||e.hasAttribute('onerror')||e.hasAttribute('onload')||e.hasAttribute('autofocus')).length,
      texts:li.map(l=>l.querySelector('b').textContent),aria:li.map(l=>l.querySelector('[data-rm]').getAttribute('aria-label')),n:DATA.apps.length}})()""")
    ok(r['pwn'] == 0 and r['img'] == 0 and r['attr'] == 0, 'tên app độc hại không chạy mã, không sinh thẻ/thuộc tính lạ (%s)' % {k: r[k] for k in ('pwn', 'img', 'attr')})
    ok(r['texts'][::-1] == [nm[:40] for nm in names], 'tên hiện đúng nguyên văn: %s' % r['texts'])
    ok(all('Bỏ ' + t + ' khỏi' in al for t, al in zip(r['texts'], r['aria'])), 'aria-label giữ nguyên tên')
    # 2. khôi phục ảnh của bạn sau khi tải lại
    fresh('cai-dat'); c.js("localStorage.clear()"); fresh('cai-dat')
    pick(tmp + '/a.png')
    st = c.js("RetroBg.state.k+' '+document.getElementById('bg-img').src.slice(0,5)+' '+!!RetroBg.state.cd"); ok(st == 'custom blob: true', 'chọn ảnh qua ô file: áp ngay, đã lưu bản thu nhỏ (%s)' % st)
    fresh('cai-dat'); time.sleep(1.2)
    st = c.js("RetroBg.state.k+' '+document.getElementById('bg-img').src.slice(0,16)+' '+!!RetroBg.state.cd+' '+(JSON.parse(localStorage.getItem('retro-app-bg')).cd||'').slice(0,5)+' '+!!document.querySelector('#bg-list button[data-k=custom][aria-pressed=true]')")
    ok(st == 'custom data:image/jpeg; true data: true', 'tải lại: ảnh của bạn và lựa chọn còn nguyên, bản lưu không bị ghi đè (%s)' % st)
    # 3. hạn mức localStorage
    fresh('cai-dat'); c.js("localStorage.clear()"); fresh('cai-dat')
    c.js("Storage.prototype.setItem=function(){throw new DOMException('đầy','QuotaExceededError')}")
    pick(tmp + '/a.png')
    r = c.js("({k:RetroBg.state.k,cd:RetroBg.state.cd,src:document.getElementById('bg-img').src.slice(0,5),msg:document.getElementById('bg-msg').textContent,hid:document.getElementById('bg-msg').hidden})")
    ok(r['k'] == 'custom' and r['cd'] is None and r['src'] == 'blob:' and r['msg'] == 'Ảnh lớn, chỉ dùng tới khi tắt app' and not r['hid'], 'lưu lỗi (hết hạn mức): ảnh vẫn dùng trong phiên, một dòng báo rõ (%s)' % r['msg'])
    # 4. thu hồi object URL, chọn lại cùng file, file không phải ảnh, ảnh hỏng
    fresh('cai-dat'); c.js("localStorage.clear()"); fresh('cai-dat')
    c.js("window.__made=[];window.__rev=[];const mk=URL.createObjectURL.bind(URL),rv=URL.revokeObjectURL.bind(URL);URL.createObjectURL=f=>{const u=mk(f);__made.push(u);return u};URL.revokeObjectURL=u=>{__rev.push(u);rv(u)}")
    pick(tmp + '/a.png'); pick(tmp + '/a.png')
    r = c.js("({made:__made.length,rev:__rev,cur:RetroBg.state.custom.url,first:__made[0]})")
    ok(r['made'] == 2 and r['rev'] == [r['first']] and r['cur'] != r['first'], 'chọn lại đúng file đó vẫn nhận; URL cũ được thu hồi, URL đang dùng thì không')
    pick(tmp + '/x.txt'); r = c.js("({msg:document.getElementById('bg-msg').textContent,k:RetroBg.state.k})")
    ok(r['msg'].startswith('Đây không phải ảnh') and r['k'] == 'custom', 'file không phải ảnh: báo một dòng, giữ ảnh đang dùng')
    n = c.js("__rev.length"); pick(tmp + '/bad.jpg'); r = c.js("({msg:document.getElementById('bg-msg').textContent,rev:__rev.length,made:__made.length,k:RetroBg.state.k})")
    ok(r['msg'].startswith('Không đọc được ảnh') and r['rev'] == n + 1 and r['k'] == 'custom', 'ảnh hỏng: báo một dòng, thu hồi URL của nó, giữ ảnh đang dùng')
    # 5. kiểm dữ liệu đã lưu
    for label, val in (('k lạ, a quá lớn', {'k': 'evil', 'i': 99, 'color': 'red', 'a': 9999, 'cd': 'javascript:alert(1)'}),
                       ('a âm, ảnh lưu sai dạng', {'k': 'custom', 'i': -3, 'color': '#zzzzzz', 'a': -50, 'cd': 'data:image/svg+xml;base64,PHN2Zz48L3N2Zz4='}),
                       ('không phải số', {'k': 'img', 'i': 'x', 'a': 'abc', 'cd': 5})):
        fresh('cai-dat'); c.js("localStorage.setItem('retro-app-bg',%s)" % json.dumps(json.dumps(val))); fresh('cai-dat'); time.sleep(.5)
        r = c.js("({k:RetroBg.state.k,i:RetroBg.state.i,a:RetroBg.state.a,cd:RetroBg.state.cd,col:RetroBg.state.color,v:+document.getElementById('bg-a').value,min:+document.getElementById('bg-a').min})")
        good = r['k'] in ('img', 'color') and 0 <= r['i'] <= 2 and 50 <= r['a'] <= 96 and not r.get('cd') and r['col'] == '#d9d3bd' and r['min'] <= r['v'] <= 96
        ok(good, 'dữ liệu lưu xấu (%s) bị bỏ hoặc kẹp lại: %s' % (label, {k: r[k] for k in ('k', 'i', 'a')}))
    fresh('cai-dat'); c.js("localStorage.clear()")
    shutil.rmtree(tmp, ignore_errors=True)
    return bad


def app_check():
    c = Chrome(); bad = 0; n = 0; cstat = []
    try:
        for (w, h) in ((1280, 800), (1600, 900)):
            c.size(w, h)
            for pg in APP_PAGES:
                c.goto(APP + '#' + pg, wait=.7); time.sleep(.3); n += 1
                r = c.js(APP_CHECK_JS)
                for k in ('hscroll', 'clipped', 'overlap', 'outside', 'fields'):
                    for m in r[k]:
                        bad += 1; print('LỖI [%s %dx%d] %s: %s' % (pg, w, h, k, m))
                for m in sorted(set(r['trunc'])): print('  cắt “…” có chủ ý [%s %d]: %s' % (pg, w, m))
                b, lo, k = contrast_page(c, '%s %dx%d' % (pg, w, h)); bad += b; cstat.append((lo, k))
        # mở các trạng thái ẩn: ghép Zigbee, nhập mật khẩu Wi-Fi, thông báo gửi thử
        c.size(1280, 800)
        for pg, js in (('thiet-bi', "document.getElementById('dv-pairbtn').click()"),
                       ('cai-dat', "document.querySelector('#wf-list button[data-i=\"1\"]').click()"),
                       ('thong-bao', "document.getElementById('t-send').click()"),
                       ('thong-bao', "document.getElementById('tb-add').click()"),
                       ('thong-bao', "document.getElementById('tb-add').click();document.querySelector('#tb-inst button[data-add=Firefox]').click();document.getElementById('tb-name').value='Trình ghi chú rất dài của một nhóm học tập';document.getElementById('tb-name-go').click()")):
            c.goto('about:blank', wait=.1); c.goto(APP + '#' + pg, wait=.7); c.js(js); time.sleep(.2); n += 1
            r = c.js(APP_CHECK_JS)
            for k in ('hscroll', 'clipped', 'overlap', 'outside', 'fields'):
                for m in r[k]: bad += 1; print('LỖI [%s, trạng thái mở] %s: %s' % (pg, k, m))
            b, lo, k = contrast_page(c, '%s, trạng thái mở' % pg); bad += b; cstat.append((lo, k))
        # cửa sổ hẹp (cửa sổ app thu nhỏ)
        for w, h in ((1024, 700),):
            c.size(w, h)
            for pg in APP_PAGES:
                c.goto(APP + '#' + pg, wait=.7); n += 1
                r = c.js(APP_CHECK_JS)
                for k in ('hscroll', 'clipped', 'overlap', 'outside', 'fields'):
                    for m in r[k]: bad += 1; print('LỖI [%s %dx%d] %s: %s' % (pg, w, h, k, m))
                b, lo, k = contrast_page(c, '%s %dx%d' % (pg, w, h)); bad += b; cstat.append((lo, k))
        # nút và công tắc hoạt động
        c.size(1280, 800); c.goto(APP + '#thong-bao', wait=.6)
        on0 = c.js("DATA.apps[2].on"); c.js("document.querySelector('#tb-apps input[data-i=\"2\"]').click()")
        ok = c.js("DATA.apps[2].on") == (not on0); print('  %s công tắc app bật/tắt' % ('ok  ' if ok else 'LỖI')); bad += (not ok)
        c.js("document.querySelector('#nav a[data-p=\"cai-dat\"]').click()"); time.sleep(.2)
        ok = c.js("document.querySelector('.page.on').id") == 'p-cai-dat'; print('  %s thanh bên chuyển màn' % ('ok  ' if ok else 'LỖI')); bad += (not ok)
        # thêm app trước khi nó gửi thông báo
        c.goto('about:blank', wait=.1); c.goto(APP + '#thong-bao', wait=.6)
        r = c.js("""(()=>{const q=s=>document.querySelector(s),n0=DATA.apps.length;q('#tb-add').click();
         q('#tb-inst button[data-add=Firefox]').click();const a=DATA.apps[0];
         const r1=a.n==='Firefox'&&a.on&&a.sound&&a.cnt===0&&document.querySelector('#tb-apps li .sub').textContent==='chưa gửi thông báo nào'&&!q('#tb-inst button[data-add=Firefox]');
         q('#tb-name').value='firefox';q('#tb-name-go').click();const r2=DATA.apps.length===n0+1;
         q('#tb-name').value='  Ghi   chú  ';q('#tb-name-go').click();const r3=DATA.apps[0].n==='Ghi chú'&&DATA.apps.length===n0+2;
         q('#tb-q').value='zoo';q('#tb-q').dispatchEvent(new Event('input'));const r4=document.querySelectorAll('#tb-inst button[data-add]').length===1;
         q('#tb-apps button[data-rm=\"0\"]').click();const r5=DATA.apps.length===n0+1&&DATA.apps[0].n==='Firefox';
         return [r1,r2,r3,r4,r5]})()""")
        for nm, ok in zip(('thêm từ danh sách app đã cài (bật, kêu, chưa gửi gì)', 'không thêm trùng', 'thêm tay, gọn khoảng trắng', 'tìm trong danh sách app đã cài', 'bỏ app khỏi danh sách'), r):
            print('  %s %s' % ('ok  ' if ok else 'LỖI', nm)); bad += (not ok)
        print('JS lỗi:', c.errors or 'không'); bad += len(c.errors)
        bad += app_bg_check(c)
        bad += app_safety_check(c)
        print('Tương phản chữ (WCAG AA, đo trên điểm ảnh đã vẽ): %d dòng chữ ở %d lượt màn, thấp nhất %.2f (cần >= %.1f, chữ lớn >= %.1f)' % (sum(k for _, k in cstat), len(cstat), min(lo for lo, _ in cstat), CONTRAST_MIN, CONTRAST_MIN_LARGE))
        print('Đã kiểm tra %d lượt màn, %d lỗi' % (n, bad))
    finally:
        c.close()
    return bad


def app_shots(out):
    os.makedirs(out, exist_ok=True)
    c = Chrome()
    try:
        for (w, h) in ((1280, 800), (1600, 900), (1024, 700)):
            c.size(w, h)
            for pg in APP_PAGES:
                c.goto(APP + '#' + pg, wait=.8); time.sleep(.5)
                c.shot('%s/%d-%s.png' % (out, w, pg))
        # ảnh toàn trang (cuộn trong khung nội dung) để xem phần dưới màn hình
        for pg in APP_PAGES:
            c.size(1280, 800); c.goto(APP + '#' + pg, wait=.8)
            sh = c.js("document.getElementById('main').scrollHeight")
            if sh > 800:
                c.size(1280, sh); time.sleep(.5); c.shot('%s/full-1280-%s.png' % (out, pg))
        # trạng thái mở
        c.size(1280, 800)
        for name, pg, js in (('ghep-zigbee', 'thiet-bi', "document.getElementById('dv-pairbtn').click()"),
                             ('wifi-mat-khau', 'cai-dat', "document.querySelector('#wf-list button[data-i=\"1\"]').click()")):
            c.goto(APP + '#' + pg, wait=.8); c.js(js); time.sleep(.4); c.shot('%s/state-%s.png' % (out, name))
        for name, js in (('them-app', "document.getElementById('tb-add').click()"),
                         ('them-app-da-them', "document.getElementById('tb-add').click();document.querySelector('#tb-inst button[data-add=Firefox]').click();document.getElementById('tb-name').value='Ghi chú nhanh';document.getElementById('tb-name-go').click();document.getElementById('tb-add').click()")):
            c.goto('about:blank', wait=.1); c.goto(APP + '#thong-bao', wait=.8); c.js(js); time.sleep(.4); c.shot('%s/state-%s.png' % (out, name))
        # phần Ảnh nền và mỗi nền có sẵn (nhớ xóa localStorage để không dính sang ảnh khác)
        for name, pg, js in (('anh-nen', 'cai-dat', "document.getElementById('main').scrollTop=document.getElementById('bg-pane').offsetTop-24"),
                             ('bg-nui-ho', 'tong-quan', "RetroBg.set({k:'img',i:1})"),
                             ('bg-suon-nui', 'man-cho', "RetroBg.set({k:'img',i:2})"),
                             ('bg-mau-tron', 'thong-bao', "RetroBg.set({k:'color',color:'#d9d3bd'})"),
                             ('bg-cai-dat-nui-ho', 'cai-dat', "RetroBg.set({k:'img',i:1});document.getElementById('main').scrollTop=document.getElementById('bg-pane').offsetTop-24")):
            c.goto(APP + '#' + pg, wait=.8); c.js("localStorage.clear()"); c.js(js); time.sleep(.5); c.shot('%s/state-%s.png' % (out, name))
        c.js("localStorage.clear()")
        print('JS lỗi:', c.errors or 'không')
    finally:
        c.close()


# ---------------------------------------------------------------- chữ Việt: NFC và đủ glyph
def text_check():
    from fontTools.ttLib import TTFont
    bad = 0
    for f in ('dock.html', 'app.html', 'assets/LICENSES.txt'):
        t = open(os.path.join(HERE, f), encoding='utf-8').read()
        ok = unicodedata.is_normalized('NFC', t); print('  %s %s ở dạng NFC' % ('ok  ' if ok else 'LỖI', f)); bad += (not ok)
    cmaps = [TTFont(os.path.join(HERE, 'assets/fonts/BeVietnamPro-%s.ttf' % w)).getBestCmap() for w in ('Regular', 'Medium', 'SemiBold', 'Bold')]
    c = Chrome(); chars = {}
    try:
        c.size(1280, 800)
        c.goto(DOCK + '?still&scale=1')
        for name, (lab, js) in CASES.items():
            run_case(c, 0, js)
            for ch in set(c.js("document.getElementById('scr').innerText + document.getElementById('scr').textContent")): chars.setdefault(ch, 'dock ' + name)
        for pg in APP_PAGES:
            c.goto(APP + '#' + pg, wait=.6)
            for ch in set(c.js("document.querySelector('.page.on').innerText")): chars.setdefault(ch, 'app ' + pg)
    finally:
        c.close()
    miss = [(ch, w) for ch, w in chars.items() if ch not in ' \n\t ' and not all(ord(ch) in cm for cm in cmaps)]
    for ch, w in miss: print('LỖI  ký tự U+%04X %r không có trong Be Vietnam Pro (%s)' % (ord(ch), ch, w)); bad += 1
    emo = [ch for ch in chars if ord(ch) >= 0x1F000 or 0x2600 <= ord(ch) <= 0x27BF]
    for ch in emo: print('LỖI  ký tự giống emoji/biểu tượng: U+%04X' % ord(ch)); bad += 1
    print('  %s %d ký tự khác nhau trong mọi màn, đều có glyph, không emoji' % ('ok  ' if not miss and not emo else 'LỖI', len(chars)))
    return bad


# ---------------------------------------------------------------- bảng tổng hợp
def sheets(src, out):
    from PIL import Image, ImageDraw, ImageFont
    font = lambda sz: ImageFont.truetype(os.path.join(HERE, 'assets/fonts/BeVietnamPro-SemiBold.ttf'), sz)
    BG, FG = (237, 230, 211), (47, 58, 41)
    # ---- dock: mỗi dòng một màn, 3 bộ màu cạnh nhau, 2x (320x256)
    key = ['01-home', '02-home-dht-loi-pc-tat', '04-thoitiet', '07-thongbao-ds', '08-thongbao-chitiet', '09-thongbao-dai-dau', '11-thongbao-dai-cuoi',
           '13-thietbi', '17-caidat-menu', '19-wifi', '24-doianh-ma', '26-zigbee-ghep', '30-khoiphuc', '31-cho-la', '32-cho-anh-goc']
    rest = [k for k in CASES if k not in key]
    cw, ch, pad, head = 320, 256, 10, 30
    names = ['Rêu đêm', 'Kem sáng', 'Hoàng hôn']
    W = 3 * cw + 4 * pad
    rows1 = len(key); rows2 = (len(rest) + 2) // 3
    H = 70 + rows1 * (ch + head + pad) + 60 + rows2 * (ch + 24 + pad) + pad
    M = Image.new('RGB', (W, H), BG); d = ImageDraw.Draw(M)
    d.text((pad, 14), 'Retro dock 160×128, phóng 2 lần. Cột: Rêu đêm, Kem sáng, Hoàng hôn', font=font(20), fill=FG)
    y = 60
    for k in key:
        d.text((pad, y), CASES[k][0], font=font(18), fill=FG); y += head
        for t in range(3):
            im = Image.open('%s/t%d-%s.png' % (src, t, k)).convert('RGB').resize((cw, ch), Image.LANCZOS)
            M.paste(im, (pad + t * (cw + pad), y))
        y += ch + pad
    d.text((pad, y + 10), 'Các trạng thái còn lại, bộ màu Rêu đêm', font=font(20), fill=FG); y += 50
    for i in range(0, len(rest), 3):
        row = rest[i:i + 3]
        for j, k in enumerate(row):
            d.text((pad + j * (cw + pad), y), CASES[k][0], font=font(14), fill=FG)
        y += 24
        for j, k in enumerate(row):
            im = Image.open('%s/t0-%s.png' % (src, k)).convert('RGB').resize((cw, ch), Image.LANCZOS)
            M.paste(im, (pad + j * (cw + pad), y))
        y += ch + pad
    M.crop((0, 0, W, y)).save(os.path.join(out, 'dock-sheet.png'), optimize=True)
    # ---- app: một cột, 1280x800 giữ nguyên cỡ (đọc được trên điện thoại khi phóng), 6 màn rồi 2 trạng thái mở
    aw, ah = 1280, 800
    app = src.replace('/dock', '/app')
    shots = [('%s/1280-%s.png' % (app, pg), APP_NAMES[pg]) for pg in APP_PAGES]
    shots += [('%s/state-ghep-zigbee.png' % app, 'Thiết bị: đang ghép Zigbee'), ('%s/state-wifi-mat-khau.png' % app, 'Cài đặt: chọn mạng Wi-Fi, nhập mật khẩu'),
              ('%s/state-them-app.png' % app, 'Thông báo: Thêm app, chọn từ app đã cài hoặc nhập tên'), ('%s/state-them-app-da-them.png' % app, 'Thông báo: sau khi thêm Firefox và Ghi chú nhanh'),
              ('%s/state-anh-nen.png' % app, 'Cài đặt: Ảnh nền (nền Rừng sương)'), ('%s/state-bg-cai-dat-nui-ho.png' % app, 'Cài đặt: Ảnh nền, đã chọn Núi và hồ'),
              ('%s/state-bg-nui-ho.png' % app, 'Tổng quan trên nền Núi và hồ'), ('%s/state-bg-suon-nui.png' % app, 'Màn chờ trên nền Sườn núi'),
              ('%s/state-bg-mau-tron.png' % app, 'Thông báo trên màu trơn')]
    M = Image.new('RGB', (aw + 2 * pad, 60 + len(shots) * (ah + head + pad)), BG); d = ImageDraw.Draw(M)
    d.text((pad, 14), 'Retro app máy tính, cửa sổ 1280×800', font=font(24), fill=FG)
    y = 60
    for f, name in shots:
        d.text((pad, y), name, font=font(22), fill=FG); y += head
        M.paste(Image.open(f).convert('RGB'), (pad, y)); y += ah + pad
    M.crop((0, 0, aw + 2 * pad, y)).save(os.path.join(out, 'app-sheet.png'), optimize=True)


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'dock-check': sys.exit(1 if dock_check() else 0)
    elif cmd == 'dock-shots': dock_shots(sys.argv[2])
    elif cmd == 'app-check': sys.exit(1 if app_check() else 0)
    elif cmd == 'app-shots': app_shots(sys.argv[2])
    elif cmd == 'text-check': sys.exit(1 if text_check() else 0)
    elif cmd == 'sheets': sheets(sys.argv[2] + '/dock', sys.argv[2])
    else: print(__doc__); sys.exit(2)
