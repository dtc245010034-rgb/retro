// Retro ESP32-C6 v2 – dang dock de ban, mat truoc nga ra sau, canh bo tron.
// Mat truoc: man hinh trai, 3 nut doc phai. USB-C ra thanh TRAI.
// Khong han: linh kien gan len tam day (board, DHT11, buzzer) + truot vao mat truoc (man, nut),
// roi up tam day vao than va bat 4 vit M3.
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
usb_over = 0.6;          // cong USB lo ra khoi mep board – DO LAI
dht   = [32, 14, 1.6];   // module DHT11 (dai x rong x day PCB)
dht_s = [15.5, 12, 5.5]; // than cam bien (dai x cao x day)
dht_s_x = 12.5;          // vi tri cam bien tinh tu dau CO chan – DO LAI
buzz  = [15, 18.5];      // PCB module buzzer
buzz_d = 12;  buzz_h = 8;
btn   = 12;  btn_cap = 7.5;  btn_pitch = 14;

// ---- Hinh dang ----
W = 92;  D = 66;
L = 54;                          // chieu dai mat nghieng
Hf = L * cos(tilt);              // cao mep tren mat truoc (~52)
Yf = L * sin(tilt);              // mep tren lui vao (~14)
Hb = 48;                         // cao phia sau
foot = 2;                        // chan de cao 2 mm (buzzer keu xuong mat ban)

// (y, z). Keo day xuong -r roi cat o z=0 => day phang, chi bo canh tren va canh dung
profile = [[-r * tan(tilt), -r], [D, -r], [D, Hb], [Yf, Hf]];

// ---- Vi tri ben trong ----
tft_x = wall + rail + 2;
tft_s = (L - tft[1]) / 2;
btn_x = W - 14;

// Board ESP32: chi do 2 dau ngan -> 2 hang chan doc canh dai de trong de cam dupont
board_lift = 20;                 // khoang trong duoi board cho dau dupont (~14) + be day
bx = wall + tol + usb_over;      // mep trai board
by = 27;                         // mep truoc board (sau cum man hinh)
bz = wall + board_lift;          // mat duoi board

// DHT11: nam ngang sat thanh sau ben phai, chan quay sang trai, cam bien lo qua o thanh sau
dx = W - wall - 3.5 - dht[0];   // mep trai PCB DHT
dz = 27;                         // mep duoi PCB DHT
dy = D - wall - 0.3 - dht_s[2] - dht[2];   // mat trong PCB DHT

// Buzzer: up xuong, keu qua luoi o tam day
bzx = 62;  bzy = 26;

// ---- Vit day: 4 x M3x10 tu ren dau chim ----
boss_d = 7;  boss_h = 10;  screw_pilot = 2.6;  screw_head = 6;
screws = [[8, 9], [W - 8, 9], [7, D - 6], [W - 6, 40]];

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
    sphere(r);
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
    outer();
    inner();
    face() {
      translate([tft_x + (tft[0] - tft_win[0])/2 + tft_win_off, -5, tft_s + (tft[1] - tft_win[1])/2])
        cube([tft_win[0], 10, tft_win[1]]);
      for (i = [-1:1]) translate([btn_x, -5, L/2 + i*btn_pitch]) rotate([-90, 0, 0]) cylinder(d = btn_cap, h = 10);
    }
    // cua USB-C thanh trai – DO LAI
    translate([-1, by + 3, bz + board[2] - 0.5]) cube([wall + 8, board[1] - 4, usb_z + 2]);
    // o lo cam bien DHT11 + khe doi luu ben duoi
    translate([dx + dht_s_x - 0.5, D - wall - 1, dz + 1 - 0.5]) cube([dht_s[0] + 1, wall + 2, dht_s[1] + 1]);
    for (x = [0:3]) translate([dx + dht_s_x + 1 + x*4, D - wall - 1, dz - 8]) cube([2, wall + 2, 6]);
    // khe gio tren (tren ESP)
    for (x = [14:6:50]) translate([x, by + 2, Hb - 8]) cube([2.5, board[1] - 4, 20]);
  }
  face() { tft_rails(); btn_pockets(); }
  bosses();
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
  }
}

// Ray giu man: mo phia duoi, man truot len theo mat nghieng, dung o chan tren
module tft_rails() {
  y_pcb = wall + tft_glass_t + tol;
  for (s = [0, 1]) translate([s == 0 ? tft_x - rail : tft_x + tft[0] + tol, 0, tft_s - 4]) difference() {
    cube([rail, y_pcb + tft[2] + tol + 2, tft[1] + 6]);
    translate([s == 0 ? rail - 1.6 : -0.1, y_pcb, -1]) cube([1.7, tft[2] + tol, tft[1] + 5]);
  }
  translate([tft_x, 0, tft_s + tft[1] + tol]) cube([tft[0] + tol, tft_glass_t + 4, 2]);
}

module btn_pockets() {
  s = btn + tol;
  translate([btn_x - s/2 - 1.6, wall - 0.5, L/2 - 1.5*btn_pitch + (btn_pitch - s)/2 - 1.6]) difference() {
    cube([s + 3.2, 4, 3*btn_pitch + 3.2 - (btn_pitch - s)]);
    for (i = [0:2]) translate([1.6, -1, 1.6 + i*btn_pitch]) cube([s, 6, s]);
  }
}

// ================= Tam day =================
module base() {
  difference() {
    union() {
      intersection() { inner(tol); translate([-1, -1, 0]) cube([W + 2, D + 2, wall]); }
      board_mount();
      dht_mount();
      buzz_mount();
      for (x = [14, W - 14], y = [14, D - 14]) translate([x, y, -foot]) cylinder(d = 8, h = foot + 0.5);
    }
    for (p = screws) translate([p[0], p[1], -foot - 1]) {
      cylinder(d = 3.4, h = wall + foot + 2);
      translate([0, 0, foot]) cylinder(d1 = screw_head + 1, d2 = 3.4, h = (screw_head + 1 - 3.4) / 2 + 1);
    }
    // luoi loa duoi buzzer
    for (a = [0:60:359], rr = [0, 3.5]) translate([bzx + buzz[0]/2 + rr*cos(a), bzy + buzz[1]/2 + rr*sin(a), -foot - 1])
      cylinder(d = 2, h = wall + foot + 2);
  }
}

// Board: dau trai ga len go do, dau phai truot vao ranh U. Giua 2 go hoan toan trong.
module board_mount() {
  w = board[1] - 8;    // be ngang go, nam giua 2 hang chan
  translate([bx - 0.5, by + 4, wall - 0.5]) cube([5, w, board_lift + 0.5]);
  translate([bx + board[0] - 5, by + 4, wall - 0.5]) difference() {
    cube([8, w, board_lift + 0.5 + board[2] + tol + 2]);
    translate([-1, -1, board_lift + 0.5]) cube([5 + 1 + tol, w + 2, board[2] + tol]);
  }
}

// DHT11: tru phai co ranh giu canh PCB, go trai do goc duoi (tranh header ben trai)
module dht_mount() {
  translate([dx + dht[0] - 2, dy - 2.5, wall - 0.5]) difference() {
    cube([5.5, D - wall - (dy - 2.5) - 0.6, dz - wall + 0.5 + dht[1] + 1]);
    translate([-1, 2.5 - tol/2, dz - wall + 0.5]) cube([2 + 1 + tol, dht[2] + tol, 100]);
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
ex = 100;   // tach roi: 0 = lap xong, ~40 = no tung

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
  translate([bx, by, bz]) {
    color("#1a237e") cube(board);
    color("#cfd8dc") translate([20, 1.5, board[2]]) cube([25.5, 18, 3.1]);
    for (y = [5, 16]) color("#9e9e9e") translate([-usb_over, y, board[2]]) cube([7.3, 9, 3.2]);
    for (y = [0, board[1] - 2.5]) {
      color("#111") translate([2, y, -2.5]) cube([42, 2.5, 2.5]);
      color("#333") translate([6, y, -16.5]) cube([30, 2.5, 14]);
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

part = "view";   // "view" | "body" | "base"
if (part == "body") body();
if (part == "base") base();
if (part == "view") {
  color("#eceff1", ex > 0 ? 0.55 : 1) body();
  face() dummies_face();
  translate([0, 0, -ex]) { color("#546e7a") base(); dummies_base(); }
}
