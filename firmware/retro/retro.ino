// Retro dock, firmware 0.4.1 (ESP32-C6). Code nam trong src/: app (ghep), board (phan cung), ui + theme + fonts (LVGL),
// model (trang thai), proto (giao thuc USB JSON moi dong), settings (NVS), text (loc chu Viet), keys (3 nut).
// Bien dich va nap: firmware/retro/build.sh. Giao thuc: xem src/proto.h.
#include "src/app.h"

void setup() { appSetup(); }
void loop() { appLoop(); }
