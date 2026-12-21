#pragma once
#include <config.h>
typedef enum { ACT_BOOT, ACT_REBOOT } Action;
typedef struct { Action act; int index; char cmdline[CMDLINE_MAX]; } UiResult;
UiResult ui_menu(Config *cfg, bool *stop_timeout);
