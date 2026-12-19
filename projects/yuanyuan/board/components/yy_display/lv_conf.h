#ifndef LV_CONF_H
#define LV_CONF_H
#ifndef __ASSEMBLER__
#ifdef __cplusplus
extern "C" {
#endif
void yy_lv_assert_failed(void);
#ifdef __cplusplus
}
#endif
#endif
#define LV_ASSERT_HANDLER yy_lv_assert_failed();
#define LV_COLOR_DEPTH 16
#define LV_USE_OS LV_OS_NONE
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_USE_LABEL 1
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_ANIMIMG 0
#define LV_USE_ARC 1
#define LV_USE_BAR 0
#define LV_USE_BUTTON 0
#define LV_USE_BUTTONMATRIX 0
#define LV_USE_CALENDAR 0
#define LV_USE_CANVAS 1
#define LV_USE_CHART 0
#define LV_USE_CHECKBOX 0
#define LV_USE_DROPDOWN 0
#define LV_USE_IMAGE 1
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_KEYBOARD 0
#define LV_USE_LED 0
#define LV_USE_LINE 1
#define LV_USE_LIST 0
#define LV_USE_LOTTIE 0
#define LV_USE_MENU 0
#define LV_USE_MSGBOX 0
#define LV_USE_ROLLER 0
#define LV_USE_SCALE 0
#define LV_USE_SLIDER 0
#define LV_USE_SPAN 0
#define LV_USE_SPINBOX 0
#define LV_USE_SPINNER 0
#define LV_USE_SWITCH 0
#define LV_USE_TABLE 0
#define LV_USE_TABVIEW 0
#define LV_USE_TEXTAREA 0
#define LV_USE_TILEVIEW 0
#define LV_USE_WIN 0
#endif
