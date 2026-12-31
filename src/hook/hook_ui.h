/* hook_ui.h - Q.MENU-only Film Hook controller (lives inside SD-resident A:\GF1HOOK.BIN). */
#pragma once
#include <stdint.h>
#include "../loader/sdloader.h"

#define HOOK_TIMER_ID      SDLOADER_TIMER_ID
#define HOOK_HOLD_MS       SDLOADER_HOLD_MS
#define HOOK_QMENU_HW_BIT  SDLOADER_QMENU_BIT

int hook_qmenu_on_event(uint32_t event, uint32_t arg);
