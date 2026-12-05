/* lv_conf.h cho dock Retro (LVGL 9.6). Chi ghi cac gia tri khac mac dinh.
 * Nap bang co bien dich: -DLV_CONF_INCLUDE_SIMPLE -I<firmware/retro/src> (xem tests/host/run.sh va spike_radio/build.sh).
 * Khong sua thu vien da cai. */
#if 1 /* bat noi dung */
#ifndef LV_CONF_H
#define LV_CONF_H
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
/* Cap phat bang malloc cua he thong (heap ESP-IDF): so do heap phan anh dung muc dung that. */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_DEF_REFR_PERIOD 33
#define LV_USE_OS LV_OS_NONE
#define LV_USE_LOG 0
#define LV_USE_PERF_MONITOR 0
#define LV_USE_SYSMON 0

/* Font chi dung font Be Vietnam Pro nhung san (src/fonts), khong bien dich Montserrat. */
#define LV_FONT_MONTSERRAT_14 0
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(ui_font_11) LV_FONT_DECLARE(ui_font_11b) LV_FONT_DECLARE(ui_font_14) LV_FONT_DECLARE(ui_font_28)
#define LV_USE_CUSTOM_FONT_DEFAULT 1
#define LV_FONT_DEFAULT &ui_font_11
/* Mau do hoa va kieu ve tu viet bang tay (theme.cpp), khong dung theme co san. */
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO 0
/* Khoang ho khi chu chay vong (so lan do rong dau cach, ~3 px moi lan o co 11): 9 lan ~ 27 px nhu mockup. */
#define LV_LABEL_WAIT_CHAR_COUNT 9
#endif /* LV_CONF_H */
#endif
