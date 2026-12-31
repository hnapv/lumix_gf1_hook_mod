#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "hook/hook_ui.c"

static int restores, unlocks, redraws, selected, installed, changed_state;
static void map_region(uintptr_t p, size_t n) {
    assert(mmap((void*)p,n,PROT_READ|PROT_WRITE,
        MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void*)p);
}
void fw_timer_cancel(uint32_t i){(void)i;}
uint32_t fw_timer_start_ui(uint32_t i,uint32_t t){(void)i;(void)t;return 0;}
uint32_t fw_get_app_mode(void){return *(volatile uint32_t*)GF1_APP_MODE_ADDR;}
void fw_set_ui_state(uint32_t s){CURRENT_UI_STATE=s;}
void fw_qmenu_close_restore(void){restores++; QMENU_NATIVE_ACTIVE=0;CURRENT_UI_STATE=changed_state?2:1;QMENU_NATIVE_KEY_LOCK=1;}
void fw_qmenu_unlock_keys(void){unlocks++;QMENU_NATIVE_KEY_LOCK=0;}
int osd_install_flip_hook(void){return installed;}
void osd_draw_hook(void){redraws++;}
void osd_clear_hook_band(void){}
void osd_draw_error_banner(uint8_t i){(void)i;}
int colour_load_looks_from_sd(void){HOOK_STATE->looks_loaded=1;HOOK_STATE->valid_count=63;return 1;}
void colour_apply_slot(int i){selected=i;}
static void setup(uint8_t lock) {
    memset(HOOK_STATE,0,sizeof(*HOOK_STATE));
    *(volatile uint32_t*)GF1_APP_MODE_ADDR=1;
    CURRENT_UI_STATE=0x27;QMENU_NATIVE_ACTIVE=1;QMENU_NATIVE_KEY_LOCK=lock;
    restores=unlocks=redraws=0;selected=-9;installed=1;changed_state=0;
}
static int key(uint32_t k,uint32_t hi){return hook_qmenu_on_event(GF1_EV_KEY,k|(hi<<16));}
int main(void){
    map_region(0x74121000,0x1000);map_region(0x7412e000,0x1000);map_region(0x74133000,0x1000);map_region(0x7bd92000,0x1000);
    setup(0);assert(hook_qmenu_on_event(GF1_EV_HOOK_OPEN,0)==1);
    assert(HOOK_STATE->hook_open && restores==1 && unlocks==1 && QMENU_NATIVE_KEY_LOCK==0);
    /* Native press/release sequence, not isolated phase values. */
    assert(key(GF1_KEY_RIGHT,0)==1 && HOOK_STATE->selected_idx==2);
    assert(key(GF1_KEY_RIGHT,2)==1 && HOOK_STATE->selected_idx==2);
    assert(key(GF1_KEY_RIGHT,0)==1 && HOOK_STATE->selected_idx==3);
    assert(key(GF1_KEY_RIGHT,2)==1 && HOOK_STATE->selected_idx==3);
    assert(redraws==3);
    assert(key(GF1_KEY_LEFT,0)==1 && HOOK_STATE->selected_idx==2);
    assert(key(GF1_KEY_LEFT,2)==1 && HOOK_STATE->selected_idx==2);
    for(unsigned k=GF1_KEY_LEFT;k<=GF1_KEY_DOWN;k++){
        uint8_t before=HOOK_STATE->selected_idx;
        int before_draw=redraws;
        assert(key(k,2)==1 && HOOK_STATE->selected_idx==before && redraws==before_draw);
        assert(key(k,3)==1 && HOOK_STATE->selected_idx==before && redraws==before_draw);
    }
    assert(key(GF1_KEY_UP,0)==1 && HOOK_STATE->selected_idx==61);
    assert(key(GF1_KEY_UP,2)==1 && HOOK_STATE->selected_idx==61);
    assert(key(GF1_KEY_DOWN,0)==1 && HOOK_STATE->selected_idx==2);
    assert(key(GF1_KEY_DOWN,2)==1 && HOOK_STATE->selected_idx==2);
    assert(key(GF1_KEY_DIAL_CW,0)==1 && HOOK_STATE->selected_idx==3);
    assert(key(GF1_KEY_DIAL_CW,0)==1 && HOOK_STATE->selected_idx==4);
    assert(key(GF1_KEY_DIAL_CW,1)==1 && HOOK_STATE->selected_idx==4);
    assert(key(GF1_KEY_DIAL_CW,2)==1 && HOOK_STATE->selected_idx==4);
    assert(key(GF1_KEY_MENU_SET,1)==1 && HOOK_STATE->hook_open);
    assert(key(GF1_KEY_MENU_SET,2)==1 && HOOK_STATE->hook_open);
    assert(key(GF1_KEY_MENU_SET,0)==1 && !HOOK_STATE->hook_open);
    assert(HOOK_STATE->committed_idx==3 && restores==2 && unlocks==1);
    setup(1);hook_qmenu_on_event(GF1_EV_HOOK_OPEN,0);
    assert(HOOK_STATE->hook_open && unlocks==0 && QMENU_NATIVE_KEY_LOCK==1);
    setup(0);installed=0;hook_qmenu_on_event(GF1_EV_HOOK_OPEN,0);
    assert(!HOOK_STATE->hook_open && restores==0 && unlocks==0);
    setup(0);changed_state=1;hook_qmenu_on_event(GF1_EV_HOOK_OPEN,0);
    assert(!HOOK_STATE->hook_open && unlocks==0);
    setup(0);hook_qmenu_on_event(GF1_EV_HOOK_OPEN,0);
    assert(key(GF1_KEY_QMENU,1)==1 && HOOK_STATE->hook_open);
    assert(key(GF1_KEY_LEFT,0)==1 && HOOK_STATE->selected_idx==0);
    assert(key(GF1_KEY_LEFT,0)==1 && HOOK_STATE->selected_idx==63);
    for(int i=0;i<3;i++)assert(key(GF1_KEY_LEFT,1)==1 && HOOK_STATE->selected_idx==63);
    assert(key(GF1_KEY_LEFT,1)==1 && HOOK_STATE->selected_idx==62);
    assert(key(GF1_KEY_LEFT,2)==1 && HOOK_STATE->selected_idx==62);
    assert(key(GF1_KEY_DISP,0)==1 && !HOOK_STATE->hook_open && selected==-1);
    setup(0);hook_qmenu_on_event(GF1_EV_HOOK_OPEN,0);
    assert(key(GF1_KEY_SHUTTER_S1,0)==0 && !HOOK_STATE->hook_open);
    puts("menu controller: opening lock ownership, press/release pairs, consecutive detents, hold repeats, confirm, cancel, shutter and fallback passed");
}
