/* colour.h - GF1 Film Hook colour hook & GF1LOOKS.BIN loader/validator (SD-resident). */
#pragma once
#include <stdint.h>
#include "../platform/gf1_v122.h"
#include "../loader/sdloader.h"

#define GF1_LOOKS_MAGIC     0x4B314647u  /* "GF1K" LE */
#define GF1_LOOKS_VERSION   1u
#define GF1_LOOKS_REC_SIZE  256u
#define GF1_LOOKS_MAX_COUNT 63u
#define GF1_LOOK_BLOB_SIZE  152u         /* +0x40..+0xD7 contiguous colour payload */

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version;
    uint16_t rec_size;
    uint32_t count;
    uint32_t crc32;
    uint32_t fnv1a;
    uint8_t  reserved[12];
} gf1_looks_hdr_t;

typedef struct __attribute__((packed)) {
    uint16_t id;
    uint8_t  group;
    uint8_t  flags;
    uint8_t  meta[4];
    char     brand[16];
    char     name[32];
    uint8_t  canister_pal[8];
    /* --- 152 contiguous colour bytes (+0x40..+0xD7) --- */
    uint8_t  tone_exp[14];
    uint16_t tone_deltas[28];
    uint16_t pad0;
    int16_t  matrix_day[8];
    int16_t  matrix_warm[8];
    uint8_t  hue_day[24];
    uint8_t  hue_warm[24];
    /* --- labels --- */
    char     label1[16];
    char     label2[16];
    uint8_t  pad1[8];
} gf1_look_rec_t;

#define ACTIVE_LOOK   ((uint8_t *)GF1_HOOK_RAM_LOOK)
#define LOOKS_CACHE   ((uint8_t *)GF1_HOOK_RAM_LOOKS_BIN)

int  colour_install_ram_hook(void);
int  colour_load_looks_from_sd(void);
void colour_apply_slot(int slot);        /* slot < 0 restores stock colour */
const gf1_look_rec_t *colour_get_slot(int slot);
