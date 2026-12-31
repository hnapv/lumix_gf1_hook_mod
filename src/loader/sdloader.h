/* sdloader.h - Header format for SD-resident A:\GF1HOOK.BIN & shared state @ 0x7BD92000. */
#pragma once
#include <stdint.h>
#include "../platform/gf1_v122.h"

#define GF1_HOOK_MAGIC      0x48314647u  /* "GF1H" LE */
#define GF1_HOOK_VERSION    1u
#define HOOK_STATE_MAGIC    0x484F4F4Bu  /* "HOOK" - guards against 0xFF-filled boot RAM */

#define SDLOADER_TIMER_ID   0xC8u        /* timer slot 200 (100% unused by stock GF1) */
#define SDLOADER_TICK_MS    100u         /* 100 ms per hold-poll tick */
#define SDLOADER_HOLD_TICKS 10u          /* 10 x 100 ms = 1,000 ms (1.0s) single-button hold */
#define SDLOADER_HOLD_MS    1000u
#define SDLOADER_QMENU_BIT  0x2000u      /* Q.MENU in *(volatile u32*)GF1_UI_KEY_MASK */

typedef struct __attribute__((packed)) {
    uint32_t magic;                      /* GF1_HOOK_MAGIC ("GF1H") */
    uint16_t version;                    /* GF1_HOOK_VERSION (1) */
    uint16_t flags;                      /* reserved (0) */
    uint32_t code_size;                  /* payload bytes following this 32B header */
    uint32_t entry_vma;                  /* must equal GF1_HOOK_RAM_MOD_CODE (0x7BD96220) */
    uint32_t crc32;                      /* IEEE CRC-32 of payload bytes */
    uint32_t fnv1a;                      /* FNV-1a 32-bit of payload bytes */
    uint8_t  reserved[8];                /* zero-padded to 32 bytes */
} gf1_hook_hdr_t;

typedef int (*gf1_hook_entry_fn)(uint32_t event, uint32_t arg);

/* Shared static RAM state at GF1_HOOK_RAM_STATE (0x7BD92000).
 * NOTE: active_look_ptr MUST remain at offset +0x00 (read by colour_hook_trampoline!). */
typedef struct {
    volatile uint32_t active_look_ptr;   /* +0x00: 0 = stock, 0x7BD92100 = active look */
    uint32_t magic;                      /* +0x04: HOOK_STATE_MAGIC once zero-initialized */
    uint8_t  hook_loaded;                /* +0x08: 1 if A:\GF1HOOK.BIN verified in RAM */
    uint8_t  hook_checked;               /* +0x09: 1 if checked & missing/bad this press */
    uint8_t  ram_patch_ok;               /* +0x0A: 1 if 5-byte RAM colour hook verified */
    uint8_t  looks_loaded;               /* +0x0B: 1 if A:\GF1LOOKS.BIN valid */
    uint8_t  hook_open;                  /* +0x0C: 1 if Film Hook UI owns screen */
    uint8_t  hold_armed;                 /* +0x0D: 1 while waiting for Q.MENU hold timer */
    uint8_t  valid_count;                /* +0x0E: number of validated looks (<=63) */
    uint8_t  selected_idx;               /* +0x0F: cursor index (0=stock, 1..valid_count) */
    int8_t   committed_idx;              /* +0x10: last loaded roll (-1 = stock) */
    uint8_t  last_error;                 /* +0x11: 0=ok, 1=missing, 2=bad_hdr, 3=bad_crc, 4=no_valid */
    uint8_t  repeat_div;                 /* +0x12: D-pad auto-repeat throttle counter */
    uint8_t  hold_ticks;                 /* +0x13: 100ms ticks Q.MENU has been held continuously */
    uint8_t  valid_map[63];              /* +0x14..+0x52: slot -> record index */
} hook_state_t;

#define HOOK_STATE    ((hook_state_t *)GF1_HOOK_RAM_STATE)
#define HOOK_HDR      ((const gf1_hook_hdr_t *)GF1_HOOK_RAM_MOD)

int  sdloader_qmenu_hook(uint32_t event, uint32_t arg);
void sdloader_on_qmenu_open(void);
