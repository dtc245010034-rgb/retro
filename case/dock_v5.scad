// Retro ESP32-C6 v5 "Retro mini TV + day leo reu" – vien man lom nhu TV CRT, cam co chu, ranh hong.
// Mat truoc: man hinh trai, 3 nut doc phai. ESP32 lat up, USB-C ra MAT SAU.
// Khong han: linh kien gan len tam day (board, DHT11, buzzer) + truot vao mat truoc (man, nut),
// roi up tam day vao than va bat 4 vit M3.
// Don vi mm. "DO LAI" = can do bang thuoc kep truoc khi in.
$fn = 48;
tol  = 0.4;
wall = 2.4;
r    = 6;            // ban kinh bo canh ngoai
tilt = 22;           // goc nga man hinh (do) – nga nhieu hon de ha chieu cao
rail = 3;

// ---- Linh kien ----
tft   = [58, 35, 1.6];   // PCB man – DO LAI
tft_glass_t = 4.2;       // kinh + khung LCD – DO LAIe
tft_win = [37, 29];
tft_win_off = 4;         // vung sang lech phai (header ben trai) – DO LAI
board = [54, 27, 1.6];   // MUSE LAB ESP32-C6 N16: dai 54, rong 27 (da do)
ant_over = 7;            // anten module lo ra khoi mep PCB (da do ~7 mm)
usb_z = 3.2;             // cao cong USB-C – DO LAI
usb_over = 2;            // cong USB lo ra khoi mep board (~2 mm theo anh)
dht   = [32, 14, 1.6];   // module DHT11 (dai x rong x day PCB)
dht_s = [15.5, 12, 5.5]; // than cam bien (dai x cao x day)
dht_s_x = 15.5;          // vi tri cam bien tinh tu dau CO chan – DO LAI
buzz  = [15, 18.5];      // PCB module buzzer
buzz_d = 12;  buzz_h = 8;
btn   = 12;  btn_cap = 7.5;  btn_pitch = 14;

// ---- Hinh dang ----
W = 92;  D = 76;                 // sau hon 10 mm de vua board 54 mm + anten
L = 60;                          // chieu dai mat nghieng
Hf = L * cos(tilt);              // cao mep tren mat truoc (~52)
Yf = L * sin(tilt);              // mep tren lui vao (~14)
Hb = 44;                         // cao phia sau
foot = 2;                        // chan de cao 2 mm (buzzer keu xuong mat ban)

// (y, z). Keo day xuong -r roi cat o z=0 => day phang, chi bo canh tren va canh dung
profile = [[-r * tan(tilt), -r], [D, -r], [D, Hb], [Yf, Hf]];

// ---- Vi tri ben trong ----
tft_x = wall + rail + 2;
tft_s = 17;                      // nang man len, chua phan "cam" ben duoi

// ---- Kieu Retro TV ----
bezel_d   = 2;                   // do lom vien man
bezel_pad = 5;                   // vien lom rong hon o nhin moi phia
bezel_r   = 4.5;                 // bo goc vien lom (goc tron kieu CRT)
front_t   = wall + bezel_d;      // be day mat truoc vung man (them de lung sau vien lom)
leaf_icon = false;               // icon la o cam (da bo)
leaf_size = 10;                  // icon la khac chim o cam (cao ~10 mm)
groove_z  = [26, 31, 36];        // 3 ranh ngang 2 ben hong
win_x = tft_x + (tft[0] - tft_win[0])/2 + tft_win_off;
win_z = tft_s + (tft[1] - tft_win[1])/2;
btn_x = W - 14;
btn_c = L/2 + 2;                 // tam cot nut, nang len de tranh tru vit truoc

// Board ESP32: LAT UP (linh kien quay xuong, chan quay len), nam doc theo chieu sau,
// dau USB sat thanh sau. Do bang 4 tru nho o 4 goc -> 2 hang chan tren mat tren de cam dupont tu tren.
board_lift = 5;                  // mat duoi PCB (phia linh kien) cach mat day
bx = 13;                         // mep trai board (board rong 28 theo X)
by = D - wall - tol - usb_over - board[0];   // mep truoc board (dai 46.2 theo Y)
bz = wall + board_lift;          // mat duoi PCB

// DHT11: nam ngang sat thanh sau ben phai, chan quay sang trai, cam bien lo qua o thanh sau
dx = W - wall - 3.5 - dht[0];   // mep trai PCB DHT
dz = 12;                         // mep duoi PCB DHT
dy = D - wall - 0.3 - dht_s[2] - dht[2];   // mat trong PCB DHT

// Buzzer: up xuong, keu qua luoi o tam day
bzx = 62;  bzy = 26;

// ---- Vit day: 4 x M3x10 tu ren dau chim ----
boss_d = 7;  boss_h = 10;  screw_pilot = 2.6;  screw_head = 6;
screws = [[W - 6, 12], [W - 6, 34], [7, 44], [7, D - 6]];   // tranh ray man, cot nut, board, DHT

// ================= Hinh hoc =================
module prism(p, w) { rotate([90, 0, 90]) linear_extrude(w) polygon(p); }
module above0() { intersection() { children(); translate([-50, -50, 0]) cube([W + 100, D + 100, 200]); } }

function inset(p, d) = [for (i = [0:len(p)-1]) let(
    a = p[(i + len(p) - 1) % len(p)], b = p[i], c = p[(i + 1) % len(p)],
    n1 = nrm(b - a), n2 = nrm(c - b), m = (n1 + n2) / norm(n1 + n2),
    k = d / (m * n1)) b + m * k];
function nrm(v) = let(u = v / norm(v)) [-u[1], u[0]];

module outer() {
  above0() minkowski() {
    translate([r, 0, 0]) prism(inset(profile, r), W - 2*r);
    sphere(r, $fn = 72);   // mat bo min
  }
}
module inner(extra = 0) {   // dong dang outer -> thanh day deu ca o goc bo
  minkowski() {
    translate([r, 0, 0]) prism(inset(profile, r), W - 2*r);
    sphere(r - wall - extra, $fn = 24);
  }
}

// He toa do mat truoc: x = ngang, y = vao trong, z = doc theo mat nghieng
module face() { rotate([-tilt, 0, 0]) children(); }

// ================= Than hop =================
module body() {
  difference() {
    union() {
      difference() { outer(); inner(); }
      face() bezel_back();
    }
    face() {
      // vien lom kieu CRT + o nhin vat mep o day vien
      translate([win_x - bezel_pad, 0, win_z - bezel_pad]) opening_recess(tft_win[0] + 2*bezel_pad, tft_win[1] + 2*bezel_pad, bezel_r, bezel_d);
      translate([win_x, bezel_d, win_z]) opening(tft_win[0], tft_win[1], 1.5, 1);
      // icon la o cam: bat lai bang leaf_icon = true
      if (leaf_icon) translate([win_x + tft_win[0]/2, 1.0, (win_z - bezel_pad) / 2 + 1.5]) rotate([90, 0, 0])
        linear_extrude(2) leaf2d(leaf_size);
      for (i = [-1:1]) translate([btn_x, 0, btn_c + i*btn_pitch]) round_hole(btn_cap);
    }
    side_grooves();
    // cua USB-C mat sau (cong nam duoi PCB vi board lat up) – DO LAI
    back_opening(bx + 0.5, bz - usb_z - 1, board[1] - 1, usb_z + 1.5, 1.2);   // 2 cong trai gan het be ngang
    // o lo cam bien DHT11 + khe doi luu ben duoi
    back_opening(dx + dht_s_x - 0.5, dz + 0.5, dht_s[0] + 1, dht_s[1] + 1, 1.5);
    for (x = [0:3]) back_opening(dx + dht_s_x + 1 + x*4, dz - 8, 2, 6, 0.99, 0.6);
  }
  face() { tft_rails(); btn_pockets(); }
  bosses();
}

// ---- Lo co bo vat mep ngoai (khong sac canh) ----
// Toa do cuc bo: mat ngoai o y = 0, xuyen vao +y.
module rr(w, h, r, t) { hull() for (x = [r, w - r], z = [r, h - r]) translate([x, 0, z]) rotate([-90, 0, 0]) cylinder(r = r, h = t); }
module opening(w, h, r, ch = 1.2) {
  translate([0, -5, 0]) rr(w, h, r, 15);
  hull() {                                            // vat 45 do o mep ngoai
    translate([0, ch, 0]) rr(w, h, r, 0.01);
    translate([-ch - 0.5, -0.5, -ch - 0.5]) rr(w + 2*ch + 1, h + 2*ch + 1, r + ch + 0.5, 0.01);
  }
}
module round_hole(d, ch = 1) {
  rotate([-90, 0, 0]) {
    translate([0, 0, -5]) cylinder(d = d, h = 15);
    translate([0, 0, -0.5]) cylinder(d1 = d + 2*ch + 1, d2 = d, h = ch + 0.5);
  }
}
module back_opening(x, z, w, h, r, ch = 1) { translate([x, D, z]) mirror([0, 1, 0]) opening(w, h, r, ch); }

// Icon la: phien la hinh thau dau + gan giua + cuong, nghieng nhe
module leaf2d(s) {
  rotate(-30) {
    difference() {
      intersection() {                                     // phien la
        translate([-s * 0.32, 0]) circle(d = s * 1.15, $fn = 96);
        translate([ s * 0.32, 0]) circle(d = s * 1.15, $fn = 96);
      }
      square([s * 0.07, s * 0.8], center = true);           // gan giua (de lai noi)
      for (y = [-0.15, 0.1]) for (m = [0, 1]) mirror([m, 0])  // gan phu
        translate([0, y * s]) rotate(40) translate([0, -s * 0.03]) square([s * 0.28, s * 0.06]);
    }
    translate([-s * 0.04, -s * 0.72]) square([s * 0.08, s * 0.26]);   // cuong
  }
}

// Khoi lung sau vien lom -> mat truoc vung man van day >= wall
module bezel_back() {
  translate([win_x - bezel_pad - 2, wall - 0.5, win_z - bezel_pad - 2])
    rr(tft_win[0] + 2*bezel_pad + 4, tft_win[1] + 2*bezel_pad + 4, bezel_r + 2, bezel_d + 0.5);
}
// Hoc lom: day phang o y = d, mep ngoai vat 1 mm
module opening_recess(w, h, r, d, ch = 1) {
  translate([0, -5, 0]) rr(w, h, r, 5 + d);
  hull() {
    translate([0, ch, 0]) rr(w, h, r, 0.01);
    translate([-ch - 0.5, -0.5, -ch - 0.5]) rr(w + 2*ch + 1, h + 2*ch + 1, r + ch + 0.5, 0.01);
  }
}
// 3 ranh ngang mang 2 ben hong, chay tu sau mat nghieng toi gan mat sau
module side_grooves() {
  for (z = groove_z, x = [0, W]) hull() for (y = [z * tan(tilt) + 10, D - 9]) translate([x, y, z]) sphere(d = 1.4, $fn = 16);
}

// 4 tru ren, moi tru co gan noi vao thanh ben gan nhat
module bosses() {
  for (p = screws) difference() {
    hull() {
      translate([p[0], p[1], wall]) cylinder(d = boss_d, h = boss_h);
      translate([p[0] < W/2 ? wall - 0.5 : p[0], p[1] - 1, wall])
        cube([abs((p[0] < W/2 ? wall : W - wall) - p[0]) + 0.5, 2, boss_h]);
    }
    translate([p[0], p[1], wall - 1]) cylinder(d = screw_pilot, h = boss_h - 1);
    btn_clear();
  }
}

// Ray giu man: mo phia duoi, man truot len theo mat nghieng, dung o chan tren
module tft_rails() {
  y_pcb = front_t + tft_glass_t + tol;
  y0 = wall - 0.5;                    // bat dau trong thanh -> khong lo ra mat ngoai
  for (s = [0, 1]) translate([s == 0 ? tft_x - rail : tft_x + tft[0] + tol, y0, tft_s - 4]) difference() {
    cube([rail, y_pcb - y0 + tft[2] + tol + 2, tft[1] + 6]);
    translate([s == 0 ? rail - 1.6 : -0.1, y_pcb - y0, -1]) cube([1.7, tft[2] + tol, tft[1] + 5]);
  }
  translate([tft_x, y0, tft_s + tft[1] + tol]) cube([tft[0] + tol, tft_glass_t + 4, 2]);
}

module btn_clear() face() for (i = [-1:1]) translate([btn_x - (btn + 0.6)/2, wall - 0.3, btn_c + i*btn_pitch - (btn + 0.6)/2]) cube([btn + 0.6, 4.2, btn + 0.6]);   // cho de module nut 12x12

module btn_pockets() {
  s = btn + tol;
  translate([btn_x - s/2 - 1.6, wall - 0.5, btn_c - 1.5*btn_pitch + (btn_pitch - s)/2 - 1.6]) difference() {
    cube([s + 3.2, 4, 3*btn_pitch + 3.2 - (btn_pitch - s)]);
    for (i = [0:2]) translate([1.6, -1, 1.6 + i*btn_pitch]) cube([s, 6, s]);
  }
}

// ================= Tam day =================
module base() {
  difference() {
    union() {
      intersection() { inner(tol); translate([-1, -1, 0]) cube([W + 2, D + 2, wall]); }
      intersection() { union() { board_mount(); dht_mount(); buzz_mount(); } inner(tol); }   // cat theo long than: khong cham thanh / goc bo
      for (p = [[14, 14], [W - 14, 14], [10, 52], [W - 14, D - 14]]) translate([p[0], p[1], -foot]) cylinder(d = 8, h = foot + 0.5);   // chan, tranh khe tan nhiet
    }
    for (p = screws) translate([p[0], p[1], -foot - 1]) {
      cylinder(d = 3.4, h = wall + foot + 2);
      translate([0, 0, foot]) cylinder(d1 = screw_head + 1, d2 = 3.4, h = (screw_head + 1 - 3.4) / 2 + 1);
    }
    // khe tan nhiet duoi ESP32 (module + chip quay xuong)
    for (x = [bx + 7:4:bx + board[1] - 5]) translate([x, by + 3, -foot - 1])
      hull() for (y = [0, board[0] - 8]) translate([0, y, 0]) cylinder(d = 2, h = wall + foot + 2);
    // luoi loa duoi buzzer
    for (a = [0:60:359], rr = [0, 3.5]) translate([bzx + buzz[0]/2 + rr*cos(a), bzy + buzz[1]/2 + rr*sin(a), -foot - 1])
      cylinder(d = 2, h = wall + foot + 2);
  }
}

// Board lat up: 4 tru goc co ga do PCB + vanh chan phia truoc; dau sau gai vao cua USB
module board_mount() {
  t = board[2] + tol;              // be day PCB + dung sai
  // 4 de do PCB (bo tron), nam ngoai vung module + cong USB
  for (x = [1.5, board[1] - 4.5], y = [1, board[0] - 12]) translate   // tru sau lui ra truoc 2 cong USB-C (cong nam duoi PCB, 5.3 mm cuoi) -> khong vuong cong cam cap
  ([bx + x, by + y, wall - 0.5])
    hull() for (dx = [1.5], dy = [0, 3]) translate([dx, dy + 1.5, 0]) cylinder(d = 3, h = board_lift + 0.5);
  // Phia truoc: 2 vau co ranh o 2 goc (chua trong o giua cho anten module lo ra)
  for (x = [0, board[1] - 4]) translate([bx + x, by - 2.5, wall - 0.5]) difference() {
    hull() for (xx = [1, 3], z = [0, board_lift + 0.5 + t + 1.5 - 1]) translate([xx, 0, z]) rotate([-90, 0, 0]) cylinder(r = 1, h = 2.5 + 3);
    translate([-1, 2.5, board_lift + 0.5]) cube([6, 5, t]);
  }
  // Phia sau: 2 moc gai dan hoi o 2 goc (ngoai mep doc), an xuong la khoa – DO LAI cho trong o goc PCB
  for (s = [0, 1]) translate([s == 0 ? bx - tol/2 : bx + board[1] + tol/2, by + board[0] - 4.5, wall - 0.5])
    mirror([s == 0 ? 0 : 1, 0, 0]) {
      translate([-1.6, 0, 0]) cube([1.6, 4, board_lift + 0.5 + t + 2.2]);                  // than moc (deo)
      translate([0, 0, board_lift + 0.5 + t]) hull() {                                    // rang moc, co doc de an vao
        cube([0.01, 4, 2.2]);
        translate([0, 0, 0]) cube([0.9, 4, 0.4]);
      }
    }
}

// DHT11: tru phai co ranh giu canh PCB, go trai do goc duoi (tranh header ben trai)
module dht_mount() {
  translate([dx + dht[0] - 2, dy - 2.5, wall - 0.5]) difference() {
    cube([5.5, D - wall - (dy - 2.5) - 0.6, dz - wall + 0.5 + dht[1] + 1]);
    translate([-1, 2.5 - tol/2, dz - wall + 0.5]) cube([2 + 1 + tol, dht[2] + tol, 100]);
    // chua cho than cam bien (nam sau PCB): tru chi giu canh PCB bang ranh, khong de len cam bien
    translate([dht_s_x - dht[0] + 1.5, 2.5 + dht[2] + tol/2, -1]) cube([dht_s[0] + 1, 50, 100]);
  }
  translate([dx + 1, dy - 2.5, wall - 0.5]) difference() {
    cube([5, 2.5 + dht[2] + tol + 1, dz - wall + 0.5 + 3]);
    translate([-1, 2.5 - tol/2, dz - wall + 0.5]) cube([7, dht[2] + tol + 5, 10]);
  }
}

// Buzzer up: cot loa cham day, PCB nam tren, khung giu 4 canh
module buzz_mount() {
  translate([bzx - 2, bzy - 2, wall - 0.5]) difference() {
    cube([buzz[0] + tol + 4, buzz[1] + tol + 4, buzz_h + 0.5 + 3]);
    translate([2, 2, -1]) cube([buzz[0] + tol, buzz[1] + tol, 100]);
  }
}

// ================= Mo hinh co mau (chi de xem) =================
ex = 0;// tach roi: 0 = lap xong, ~40 = no tung

module dummies_face() {
  y_pcb = front_t + tft_glass_t + tol;
  win_cx = tft_x + (tft[0] - tft_win[0])/2 + tft_win_off + tft_win[0]/2;
  translate([0, 0, -ex]) {
    color("#c62828") translate([tft_x, y_pcb, tft_s]) cube([tft[0], tft[2], tft[1]]);
    color("#212121") translate([win_cx - 23, front_t + 0.1, tft_s]) cube([46, tft_glass_t, tft[1]]);
    color("#4fc3f7") translate([win_cx - 17.5, front_t - 0.3, tft_s + 3.5]) cube([35, 0.5, 28]);
    color("#111") translate([tft_x + 0.5, y_pcb + tft[2], tft_s + 7]) cube([2.6, 9, 20.5]);
  }
  for (i = [-1:1]) translate([btn_x, 0, btn_c + i*btn_pitch]) {
    color("#37474f") translate([-6, wall, -6]) cube([12, 3.6, 12]);
    color("#111") translate([0, wall + 0.5, 0]) rotate([90, 0, 0]) cylinder(d = 6.5, h = wall + 2);
  }
}

module dummies_base() {
  translate([bx, by, bz]) {   // ESP32 lat up
    color("#1a237e") cube([board[1], board[0], board[2]]);
    color("#cfd8dc") translate([4.5, -ant_over, -3.2]) cube([18, 25.5, 3.2]);   // module + anten lo ra
    for (x = [1.5, 16.5]) color("#9e9e9e") translate([x, board[0] - 7.3 + usb_over, -3.2]) cube([9, 7.3, 3.2]);
    for (x = [0, board[1] - 2.5]) {
      color("#111") translate([x, 7, board[2]]) cube([2.5, 38.1, 2.5]);
      color("#333") translate([x, 10, board[2] + 2.5 + 3]) cube([2.5, 32, 14]);
    }
  }
  translate([dx, dy, dz]) {
    color("#1565c0") cube([dht[0], dht[2], dht[1]]);
    color("#81d4fa") translate([dht_s_x, dht[2], 1]) cube([dht_s[0], dht_s[2], dht_s[1]]);
    color("#111") translate([-6, 0, 3]) cube([6, 2.5, 8]);
    color("#333") translate([-20, -1, 2.5]) cube([14, 4.5, 9]);
  }
  translate([bzx, bzy, wall + buzz_h]) {
    color("#263238") cube([buzz[0], buzz[1], 1.6]);
    color("#111") translate([buzz[0]/2, buzz[1]/2, -buzz_h]) cylinder(d = buzz_d, h = buzz_h);
  }
  for (p = screws) color("#b0bec5") translate([p[0], p[1], -foot - ex * 0.6]) {
    cylinder(d1 = 3.4, d2 = screw_head, h = 1.6);
    translate([0, 0, 1.6]) cylinder(d = 3, h = 8.4);
  }
}

// ================= Trang tri: day leo la + reu (v5) =================
deco = true;                     // false = bo hoa van
// 4 mau in cung luc (AMS), bam theo ui_demo/pc_app (kem + reu + la + nau am), dung nhua co san (PLA + PETG tron duoc):
c_body = "#f1ede0";              // PLA Lite White       - than (gan mau kem #EDE6D3)
c_moss = "#79a85a";              // PLA Silk Light Green - reu (nhat, bong)
c_vine = "#4a3228";              // PETG Dark Brown      - day leo (hop nen "Hoang hon")
c_leaf = "#0a9a48";              // PETG Green           - la (dam hon reu)
c_base = "#4a3228";              // PETG Dark Brown      - tam day (in rieng, co moc gai + vit nen dung PETG)
moss_h = 0.4;  vine_h = 0.6;  leaf_h = 0.8;  embed = 0.4;   // do noi / do chim vao than

// Vo mong om sat mat ngoai: tu -embed toi +h (bam theo ca goc bo)
module outer_off(t) {
  above0() minkowski() {
    translate([r, 0, 0]) prism(inset(profile, r), W - 2*r);
    sphere(r + t, $fn = 40);
  }
}
module skin(h) { difference() { outer_off(h); outer_off(-embed); } }

module leaf_shape(s) {           // la: dau nhon, goc tai (0,0), huong +Y
  translate([0, s/2]) intersection() {
    translate([-s * 0.28, 0]) circle(d = s * 1.05, $fn = 40);
    translate([ s * 0.28, 0]) circle(d = s * 1.05, $fn = 40);
  }
}
module vine2d(pts, w = 1.1) { for (i = [0:len(pts) - 2]) hull() { translate(pts[i]) circle(d = w, $fn = 16); translate(pts[i + 1]) circle(d = w, $fn = 16); } }
module blobs2d(b) { for (c = b) translate([c[0], c[1]]) circle(r = c[2], $fn = 32); }

// --- Mat truoc (toa do mat nghieng: x ngang, z doc mat) ---
vine_f = [[2.5, 0.5], [6, 6], [4, 12], [7.5, 18], [5, 25], [8, 31], [5.5, 37], [7.5, 43], [5, 48]];
leaf_f = [[6, 6, -40, 5.5], [4, 12, 45, 4.5], [7.5, 18, -35, 6], [5, 25, 50, 5], [8, 31, -30, 5],
          [5.5, 37, 55, 4.5], [7.5, 43, -25, 4], [5, 48, 30, 3.5], [3, 20, 80, 3.5]];
moss_f = [[2, 2, 4.5], [7, 1.5, 3.5], [12, 1.8, 2.8], [16.5, 1.2, 1.8], [3, 7.5, 3.2], [1.5, 12, 2.6],
          [6, 10, 2.2], [2, 17, 2], [1.2, 22, 1.5], [9.5, 4.5, 2]];
// --- Hong trai (toa do y ve sau, z len) ---
vine_s = [[6, 19], [11, 18.5], [16, 20.5], [21, 19], [25, 15.5], [30, 14], [35, 15.5], [39, 18.5], [42, 21]];   // duoi 3 ranh, uon tu nhien
leaf_s = [[11, 18.5, 20, 5.5], [16, 20.5, -150, 4.5], [21, 19, 35, 5], [25, 15.5, -120, 4], [30, 14, -170, 3.5],
          [35, 15.5, 60, 4.5], [39, 18.5, -100, 3.5], [42, 21, 20, 3]];
// --- Hong phai (x = W): canh cay mong tren cac ranh, leo len goc tren phia sau ---
vine_w = [[26, 38.3], [32, 39.2], [38, 38.6], [44, 39.8], [50, 39.3], [56, 40.6], [61, 40.2],      // than canh chay doc duoi mep tren
          [62.5, 42], [64.5, 44.2], [66.5, 46]];                                                   // leo len goc tren sau
vine_w2 = [[61, 40.2], [65, 39.6], [69, 40.4]];                                                    // nhanh phu ve phia sau
leaf_w = [[32, 39.2, 25, 3.6], [38, 38.6, -25, 3.4], [44, 39.8, 30, 3.8], [50, 39.3, -20, 3.4], [56, 40.6, 25, 3.8],
          [61, 40.2, 70, 3.4], [62.5, 42, -35, 3.6], [64.5, 44.2, 40, 3.8], [66.5, 46, 5, 3.4], [65, 39.6, 80, 3.2], [69, 40.4, 30, 3.2], [29, 38.8, 40, 3]];
// --- Noc (nhin tu tren, x ngang, y vao trong): canh noi tu hong phai, leo qua goc bo roi bo ngang noc ---
vine_r = [for (i = [0:21]) let(x = 91 - i * 3.1) [x, 65 - (91 - x) * 0.2 + 2.6 * sin((91 - x) * 7)]];   // duong uon luon nhe
function dir_ang(p, i) = let(a = p[max(i - 1, 0)], b = p[min(i + 1, len(p) - 1)]) atan2(b[1] - a[1], b[0] - a[0]);
moss_s = [[3, 2, 4], [8, 1.5, 3.5], [6, 6.5, 2.8], [13, 2.2, 3.2], [18, 1.5, 2.5], [10, 8.5, 2], [23, 1.2, 1.8], [15, 6, 1.6]];

module mask_front() { face() translate([0, 3, 0]) rotate([90, 0, 0]) linear_extrude(6) children(); }
module mask_side() { translate([-3, 0, 0]) rotate([90, 0, 90]) linear_extrude(6) children(); }
function roof_z(y) = Hf + (Hb - Hf) * (y - Yf) / (D - Yf);                  // do cao mat noc theo y
roof_band = [[0, roof_z(0) - 3.4], [D, roof_z(D) - 3.4], [D, 100], [0, 100]];   // chi lay lop vo sat mat noc, khong an xuong hong
module mask_roof() intersection() { translate([0, 0, 20]) linear_extrude(60) children(); translate([-1, 0, 0]) prism(roof_band, W + 2); }
module mask_side_w() { translate([W - 3, 0, 0]) rotate([90, 0, 90]) linear_extrude(6) children(); }

module moss2d_f() { blobs2d(moss_f); }
module moss2d_s() { blobs2d(moss_s); }
module vine2d_f() { vine2d(vine_f); }
module vine2d_s() { vine2d(vine_s); }
module vine2d_r() { vine2d(vine_r); }
module leaf2d_r() { for (i = [1:2:len(vine_r) - 1]) translate(vine_r[i]) rotate(dir_ang(vine_r, i) - 90 + (i % 4 == 1 ? 55 : -55)) leaf_shape(4.4 + 0.7 * sin(i * 55)); }
module vine2d_w() { translate([0, 1.2]) { vine2d(vine_w); vine2d(vine_w2); } }
module leaf2d_w() { translate([0, 1.2]) for (l = leaf_w) translate([l[0], l[1]]) rotate(l[2]) leaf_shape(l[3] + 0.4); }
module leaf2d_f() { for (l = leaf_f) translate([l[0], l[1]]) rotate(l[2]) leaf_shape(l[3]); }
module leaf2d_s() { for (l = leaf_s) translate([l[0], l[1]]) rotate(l[2]) leaf_shape(l[3]); }

module deco_moss() { intersection() { skin(moss_h); union() { mask_front() moss2d_f(); mask_side() moss2d_s(); } } }
module deco_vine() { intersection() { skin(vine_h); union() { mask_front() vine2d_f(); mask_side() vine2d_s(); mask_side_w() vine2d_w(); mask_roof() vine2d_r(); } } }
module deco_leaf() {
  intersection() { skin(leaf_h); union() { mask_front() leaf2d_f(); mask_side() leaf2d_s(); mask_side_w() leaf2d_w(); mask_roof() leaf2d_r(); } }
}
module body_print() { difference() { body(); if (deco) { deco_moss(); deco_vine(); deco_leaf(); } } }   // than co hoc chim cho hoa van

fast = true;         // true = XEM NHANH (nap STL san, khong lag). false = tinh lai tu dau (cham, dung khi sua hinh)
show_parts = true ;   // false = an het linh kien (man, nut, ESP, DHT, buzzer, vit), chi con vo hop
part = "view";   // "view" | "body" | "base" | "inside" | "moss" | "vine" | "leaf" | "body_mono"
if (part == "body") body_print();                       // in da mau: than
if (part == "moss") deco_moss();                        // in da mau: reu
if (part == "vine") deco_vine();                        // in da mau: day leo
if (part == "leaf") deco_leaf();                        // in da mau: xanh la
if (part == "body_mono") union() { body(); if (deco) { deco_moss(); deco_vine(); deco_leaf(); } }   // in 1 mau roi tu son
if (part == "base") base();
if (part == "view") {
  if (fast) {   // nap STL da xuat san -> xoay muot, khong tinh lai
    color(c_body, ex > 0 ? 0.55 : 1) import("print_v5/dock_v5_body.stl");
    if (deco) { color(c_moss) import("print_v5/dock_v5_moss.stl"); color(c_vine) import("print_v5/dock_v5_vine.stl"); color(c_leaf) import("print_v5/dock_v5_leaf.stl"); }
  } else {
    color(c_body, ex > 0 ? 0.55 : 1) body_print();
    if (deco) { color(c_moss) deco_moss(); color(c_vine) deco_vine(); color(c_leaf) deco_leaf(); }
  }
  if (show_parts) face() dummies_face();
  translate([0, 0, -ex]) {
    if (fast) color(c_base) import("print_v5/dock_v5_base.stl"); else color(c_base) base();
    if (show_parts) dummies_base();
  }
}
if (part == "inside") { color(c_base) base(); dummies_base(); face() dummies_face(); }
