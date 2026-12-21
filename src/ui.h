#pragma once
#include "config.h"

typedef enum { ACT_BOOT, ACT_FIRMWARE, ACT_REBOOT, ACT_SHUTDOWN } Action;
typedef struct { Action act; int index; char cmdline[CMDLINE_MAX]; } UiResult;

void     ui_init(void);
UiResult ui_menu(Config *cfg, bool *stop_timeout);
void     ui_wait_key(void);
void     ui_clear(UINTN attr);
