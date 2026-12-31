#include <assert.h>
#include <string.h>
#include "gf1_diag_menu.h"
int main(void) {
    gf1_menu_metrics v = { .state=0x27, .app=1, .raw=0x1064D000,
        .stride=0x180, .width=360, .height=240, .av=0x123, .tv=0x456,
        .meter=0xFFFF, .mode=0x12, .iso=4, .meter_ui=0xFE, .guard=1 };
    char lines[GF1_MENU_DIAG_ROWS][GF1_MENU_DIAG_COLS + 1];
    gf1_menu_format(&v, lines);
    assert(strcmp(lines[0],"D62 OFF S 00000027 A 00000001 FB 1064D000")==0);
    assert(strcmp(lines[1],"W 0168 H 00F0 STR 00000180 GUARD 1")==0);
    assert(strcmp(lines[2],"M 12 ISO 04 TV 0456 AV 0123 EV FFFF UI FE")==0);
    for (unsigned i=0;i<GF1_MENU_DIAG_ROWS;i++) assert(strlen(lines[i])<=GF1_MENU_DIAG_COLS);
    return 0;
}
