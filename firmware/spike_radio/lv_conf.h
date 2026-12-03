/* lv_conf.h cho spike_radio (LVGL 9.6). Chi ghi cac gia tri khac mac dinh.
 * Nap bang co bien dich: -DLV_CONF_INCLUDE_SIMPLE -I<thu muc spike_radio> (xem build.sh).
 * Khong sua thu vien da cai. */
#if 1 /* bat noi dung */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16

/* Cap phat bang malloc cua he thong (heap ESP-IDF) de so do heap phan anh dung muc dung that,
 * khong bi tru san mot ho 64 KB cua bo cap phat noi bo cua LVGL. */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB

#define LV_DEF_REFR_PERIOD 33
#define LV_USE_OS LV_OS_NONE
#define LV_USE_LOG 0
#define LV_USE_PERF_MONITOR 0
#define LV_USE_SYSMON 0

/* Font: 14 cho chu thuong, 28 cho so lon (theo spec). */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#endif /* LV_CONF_H */
#endif
