// Retro ESP32-C6 – dang dock de ban, mat truoc nga ra sau, canh bo tron.
// Mat truoc: man hinh trai, 3 nut doc phai. USB-C ra thanh TRAI.
// Khong han: lat up hop, tha/truot linh kien vao tu duoi, dong tam day (lap ep).
// Don vi mm. "DO LAI" = can do bang thuoc kep truoc khi in.
$fn = 48;
tol  = 0.4;
wall = 2.4;
r    = 6;            // ban kinh bo canh ngoai
tilt = 15;           // goc nga man hinh (do)
rail = 3;

// ---- Linh kien ----
tft   = [58, 35, 1.6];   // PCB man – DO LAI
tft_glass_t = 4.2;       // kinh + khung LCD – DO LAI
tft_win = [37, 29];
tft_win_off = 4;         // vung sang lech phai (header ben trai) – DO LAI
board = [46.2, 28, 1.6]; // ESP32-C6 – DO LAI
usb_z = 3.2;             // cao cong USB-C – DO LAI
dht   = [14, 32];
buzz  = [15, 18.5, 11];
btn   = 12;  btn_cap = 7.5;  btn_pitch = 14;

// ---- Hinh dang ----
W = 92;  D = 66;
L = 54;                          // chieu dai mat nghieng
Hf = L * cos(tilt);              // cao mep tren mat truoc (~52)
Yf = L * sin(tilt);              // mep tren lui vao (~14)
Hb = 44;                         // cao phia sau (mat tren doc nhe ve sau)
board_lift = 12;                 // cho dau dupont duoi board

// (y, z). Keo day xuong -r roi cat o z=0 => day phang, chi bo canh tren va canh dung
profile = [[-r * tan(tilt), -r], [D, -r], [D, Hb], [Yf, Hf]];

module prism(p, w) { rotate([90, 0, 90]) linear_extrude(w) polygon(p); }
module above0() { intersection() { children(); translate([-50, -50, 0]) cube([W + 100, D + 100, 200]); } }

module outer() {
  above0() minkowski() {
    translate([r, 0, 0]) prism(inset(profile, r), W - 2*r);
    sphere(r);
  }
}
// 2D inset cua tu giac loi (cung offset nhung tra ve diem)
function inset(p, d) = [for (i = [0:len(p)-1]) let(
    a = p[(i + len(p) - 1) % len(p)], b = p[i], c = p[(i + 1) % len(p)],
    n1 = nrm(b - a), n2 = nrm(c - b), m = (n1 + n2) / norm(n1 + n2),
    k = d / (m * n1)) b + m * k];
function nrm(v) = let(u = v / norm(v)) [-u[1], u[0]];

module inner(extra = 0) {
  // dong dang voi outer() nen thanh day deu ca o goc bo
  minkowski() {
    translate([r, 0, 0]) prism(inset(profile, r), W - 2*r);
    sphere(r - wall - extra, $fn = 24);
  }
}

// He toa do mat truoc: x = ngang, y = vao trong, z = doc theo mat nghieng
module face() { rotate([-tilt, 0, 0]) children(); }

tft_x = wall + rail + 2;
tft_s = (L - tft[1]) / 2;                       // vi tri day man doc theo mat
btn_x = W - 14;
by = D - wall - board[1] - tol - rail - 1.8;   // mep truoc board

// ---- Vit day: 4 x M3x10 tu ren (dau chim) ----
boss_d = 7;  boss_h = 10;  screw_pilot = 2.6;  screw_head = 6;
screws = [[8, 9], [W - 8, 9], [57, D - 7], [W - 6.5, D - 6.5]];   // tranh khay board + ngan buzzer

module body() {
  difference() {
    outer();
    inner();   // ruot, mo day
    face() {
      translate([tft_x + (tft[0] - tft_win[0])/2 + tft_win_off, -5, tft_s + (tft[1] - tft_win[1])/2])
        cube([tft_win[0], 10, tft_win[1]]);
      for (i = [-1:1]) translate([btn_x, -5, L/2 + i*btn_pitch]) rotate([-90, 0, 0]) cylinder(d = btn_cap, h = 10);
    }
    // cua USB-C thanh trai – DO LAI
    translate([-1, by - 1, wall + board_lift + board[2] - 0.5]) cube([wall + 8, board[1] + 2, usb_z + 2]);
    dht_wire_hole();
    // luoi loa mat sau
    for (x = [0:4], z = [0:2]) translate([W - 30 + x*4, D - 4, 12 + z*4]) rotate([-90, 0, 0]) cylinder(d = 2.2, h = 8);
    // khe gio tren
    for (x = [20:6:60]) translate([x, D - 34, Hb - 8]) cube([2.5, 24, 20]);
  }
  face() { tft_rails(); btn_pockets(); }
  dht_pocket();
  bosses();
}

// 4 tru ren cho vit M3 tu ren, noi vao thanh hop bang gan
module bosses() {
  for (p = screws) difference() {
    hull() {
      translate([p[0], p[1], wall]) cylinder(d = boss_d, h = boss_h);
      // gan: tru truoc noi vao thanh ben, tru sau noi vao thanh sau
      if (p[1] < D/2)
        translate([p[0] < W/2 ? wall - 0.5 : p[0], p[1] - 1, wall]) cube([abs((p[0] < W/2 ? wall : W - wall) - p[0]) + 0.5, 2, boss_h]);
      else
        translate([p[0] - 1, p[1], wall]) cube([2, D - wall - p[1] + 0.5, boss_h]);
    }
    translate([p[0], p[1], wall - 1]) cylinder(d = screw_pilot, h = boss_h - 1);
  }
}

// Ray giu man: mo phia duoi, man truot len theo mat nghieng, dung o dau ray
module tft_rails() {
  y_pcb = wall + tft_glass_t + tol;   // PCB nam sau thanh + lop kinh
  for (s = [0, 1]) translate([s == 0 ? tft_x - rail : tft_x + tft[0] + tol, 0, tft_s - 4]) difference() {
    cube([rail, y_pcb + tft[2] + tol + 2, tft[1] + 6]);
    translate([s == 0 ? rail - 1.6 : -0.1, y_pcb, -1]) cube([1.7, tft[2] + tol, tft[1] + 5]);
  }
  translate([tft_x, 0, tft_s + tft[1] + tol]) cube([tft[0] + tol, tft_glass_t + 4, 2]);  // chan tren
}

module btn_pockets() {
  s = btn + tol;
  translate([btn_x - s/2 - 1.6, wall - 0.5, L/2 - 1.5*btn_pitch + (btn_pitch - s)/2 - 1.6]) difference() {
    cube([s + 3.2, 4, 3*btn_pitch + 3.2 - (btn_pitch - s)]);
    for (i = [0:2]) translate([1.6, -1, 1.6 + i*btn_pitch]) cube([s, 6, s]);
  }
}

// DHT11 nam ngang o ngoai mat sau, tha tu tren xuong, mat cam bien quay ra luoi gio.
// Chan header chia theo +X -> kenh trong cho dau dupont, day re vao than qua lo o thanh sau.
dht_x0 = 6;  dht_z0 = 21;
dht_len = dht[1] + tol + 24;            // module + dau dupont + cho be day
module dht_pocket() {
  translate([dht_x0, D - 1, dht_z0]) difference() {
    hull() for (x = [0, dht_len + 4], z = [0, dht[0] + tol + 2]) translate([x, 0, z]) rotate([-90, 0, 0]) cylinder(r = 1.5, h = 14);
    translate([2, 1.5, 2]) cube([dht_len, 10.5, 100]);                         // long ngan, mo tren
    for (x = [4:4:dht[1] - 2]) translate([x, 11, 4]) cube([2, 5, dht[0] - 4]);    // luoi gio truoc cam bien
    for (x = [4:4:dht[1] - 2]) translate([x, 4, -1]) cube([2, 6, 4]);            // khe gio day (doi luu)
  }
  // 2 gan giu PCB cach thanh sau 2 mm (lop khi cach nhiet)
  for (x = [4, dht[1] - 2]) translate([dht_x0 + x, D, dht_z0 + 1]) cube([2, 2.5, dht[0] + tol]);
}
module dht_wire_hole() {   // lo luon day tu kenh vao than
  translate([dht_x0 + dht_len - 8, D - wall - 1, dht_z0 + 3]) cube([9, wall + 3, dht[0] - 3]);
}

// Tam day: ep vao mieng day, 4 vit M3 dau chim, mang khay board + ngan buzzer
module base() {
  difference() {
    union() {
      intersection() { inner(tol); translate([-1, -1, 0]) cube([W + 2, D + 2, wall]); }
      // ray board, dau USB sat thanh trai
      for (s = [0, 1]) translate([wall + tol, by - rail + s*(board[1] + tol + rail), wall - 0.5]) difference() {
        cube([board[0] + 4, rail, board_lift + board[2] + tol + 2]);
        translate([-1, s == 0 ? rail - 1.5 : -0.1, board_lift]) cube([board[0] + 10, 1.6, board[2] + tol]);
      }
      // ngan buzzer, mat loa quay ve luoi sau
      translate([W - 31, D - wall - buzz[2] - tol - 6, wall - 0.5]) difference() {
        cube([buzz[0] + tol + 4, buzz[2] + tol + 4, buzz[1] * 0.6]);
        translate([2, 2, 2]) cube([buzz[0] + tol, buzz[2] + tol, 100]);
      }
    }
    // lo vit + loe dau chim
    for (p = screws) translate([p[0], p[1], -1]) {
      cylinder(d = 3.4, h = wall + 2);
      cylinder(d1 = screw_head + 1, d2 = 3.4, h = (screw_head + 1 - 3.4) / 2 + 1);
    }
  }
}

// ---- Mo hinh lap rap co mau (chi de xem, khong in) ----
ex = 50 ;   // tach roi: 0 = lap xong, ~35 =5 no tung

module dummies_face() {
  y_pcb = wall + tft_glass_t + tol;
  win_cx = tft_x + (tft[0] - tft_win[0])/2 + tft_win_off + tft_win[0]/2;
  translate([0, 0, -ex]) {
    color("#c62828") translate([tft_x, y_pcb, tft_s]) cube([tft[0], tft[2], tft[1]]);
    color("#212121") translate([win_cx - 23, wall + 0.1, tft_s]) cube([46, tft_glass_t, tft[1]]);
    color("#4fc3f7") translate([win_cx - 17.5, wall - 0.3, tft_s + 3.5]) cube([35, 0.5, 28]);
    color("#111") translate([tft_x + 0.5, y_pcb + tft[2], tft_s + 7]) cube([2.6, 9, 20.5]);
  }
  for (i = [-1:1]) translate([btn_x, 0, L/2 + i*btn_pitch]) {
    color("#37474f") translate([-6, wall, -6]) cube([12, 3.6, 12]);
    color("#111") translate([0, wall + 0.5, 0]) rotate([90, 0, 0]) cylinder(d = 6.5, h = wall + 2);
  }
}

module dummies_base() {
  translate([wall + tol, by, wall + board_lift]) {
    color("#1a237e") cube([board[0], board[1], board[2]]);
    color("#cfd8dc") translate([20, 1.5, board[2]]) cube([25.5, 18, 3.1]);
    for (y = [5, 16]) color("#9e9e9e") translate([-0.6, y, board[2]]) cube([7.3, 9, 3.2]);
    color("#111") translate([2, 0, -9]) cube([42, 2.5, 9]);
    color("#111") translate([2, board[1] - 2.5, -9]) cube([42, 2.5, 9]);
  }
  translate([W - 29, D - wall - buzz[2] - 4, wall + 1.5]) {
    color("#263238") cube([buzz[0], 1.6, buzz[1]]);
    color("#111") translate([buzz[0]/2, 1.6, buzz[1]/2]) rotate([-90, 0, 0]) cylinder(d = 12, h = 8);
  }
  for (p = screws) color("#b0bec5") translate([p[0], p[1], -ex * 0.6 - 0.5]) {
    cylinder(d1 = 3.4, d2 = screw_head, h = 1.6);
    translate([0, 0, 1.6]) cylinder(d = 3, h = 8.4);
  }
}

module dummy_dht() {
  translate([dht_x0 + 2, D + 2.5, dht_z0 + 2 + ex * 0.8]) {
    color("#1565c0") cube([dht[1], 1.6, dht[0]]);
    color("#81d4fa") translate([4, 1.6, 1]) cube([15.5, 5.5, 12]);          // cam bien
    color("#111") translate([dht[1], -1, 3]) cube([2.5, 3.5, 8]);            // header
    color("#222") translate([dht[1] + 4, -1.5, 2.5]) cube([14, 4.5, 9]);     // dau dupont
    color("#e53935") translate([dht[1] + 18, 0, 6]) rotate([0, 90, 0]) cylinder(d = 1.6, h = 4);
  }
}

part = "view";   // "view" | "body" | "base"
if (part == "body") body();
if (part == "base") base();
if (part == "view") {
  color("#eceff1", ex > 0 ? 0.55 : 1) body();
  face() dummies_face();
  dummy_dht();
  translate([0, 0, -ex]) { color("#546e7a") base(); dummies_base(); }
}
