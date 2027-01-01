#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "hook/osd.c"

static gf1_look_rec_t records[63];
static unsigned w=361, h=240, stride_value=384;
static uint32_t raw_fb=0x1064D000;
static unsigned refreshes;
static void map_region(uintptr_t p, size_t n) {
    assert(mmap((void*)p,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void*)p);
}
const gf1_look_rec_t *colour_get_slot(int i){return i>=0 && i<63?&records[i]:0;}
uint16_t fw_osd_get_width(void){return w;}
uint16_t fw_osd_get_height(void){return h;}
uint32_t fw_osd_get_stride(void){return stride_value;}
uint32_t fw_osd_get_fb(uint32_t i,uint32_t plane){assert(i==0 && plane==0);return raw_fb;}
uint32_t fw_cache_sync_hw(int n){(void)n;return 0;}
void fw_osd_refresh(void){refreshes++;}
void osd_flip_hook_trampoline(void){}
void osd_rotate_hook_trampoline(void){}
void reference_osd_on_flip(void);
void reference_osd_flip_hook_trampoline(void){}
static unsigned used_bytes(void){
    unsigned n=0;for(unsigned i=0;i<HOOK_H;i++){unsigned k=menu_offsets[i]+menu_lengths[i];if(k>n)n=k;}
    return n;
}
int main(int argc,char **argv){
    assert(argc==2 || argc==3);FILE *f=fopen(argv[1],"rb");assert(f);
    assert(fread(records,sizeof(records),1,f)==1);assert(fgetc(f)==EOF);fclose(f);
    if(argc==3){
        map_region(0x40000000,0x800000);
        f=fopen(argv[2],"rb");assert(f);
        assert(fread((void*)(uintptr_t)0x40000000,0x800000,1,f)==1);fclose(f);
    } else map_region(0x40395000,0x3000);
    map_region(0x74121000,0x1000);map_region(0x7412A000,0x1000);map_region(0x7bd92000,0x1000);
    map_region(0xB464D000,0x18000);map_region(0xB46CB000,0x18000);
    /* Synthetic native-style font bitmap table: no Panasonic assets in CI. */
    uint32_t *font=(uint32_t *)(uintptr_t)GF1_FONT18_PTRS;
    if(argc==2) for(unsigned c=32;c<127;c++){
        uint8_t *g=(uint8_t*)(uintptr_t)(0x40395800+c*32);
        g[1]=7;g[3]=18;
        for(unsigned y=0;y<18;y++)g[5+y]=(uint8_t)(c*37u+y*19u);
        font[c]=(uint32_t)(uintptr_t)g;
    }
    uint8_t *fb=(uint8_t*)(uintptr_t)0xB464D000, *fb2=(uint8_t*)(uintptr_t)0xB46CB900;
    unsigned maxcache=0, misses=0;
    static uint8_t expected[384*240];
    HOOK_STATE->hook_open=1;HOOK_STATE->valid_count=63;
    *(volatile uint32_t*)GF1_UI_STATE_ADDR=0x27;
    *(volatile uint32_t*)GF1_APP_MODE_ADDR=1;
    for(w=360;w<=361;w++){
        for(unsigned sel=0;sel<64;sel++){
            HOOK_STATE->selected_idx=(uint8_t)sel;
            raw_fb=0x1064D000;memset(fb,0xE7,sizeof(expected));
            reference_osd_on_flip();memcpy(expected,fb,sizeof(expected));
            memset(fb,0xE7,sizeof(expected));osd_on_flip();
            unsigned cache=used_bytes();
            if(menu_cached_sel!=sel)misses++;
            else if(cache>maxcache)maxcache=cache;
            /* Compare original layout everywhere except the new NO FILM
             * title marker (all pixels outside that header still match). */
            for(unsigned y=0;y<240;y++){
                if(sel==0u && y>=HOOK_Y+4 && y<HOOK_Y+22){
                    assert(!memcmp(fb+y*384+w,expected+y*384+w,384-w));continue;}
                assert(!memcmp(fb+y*384,expected+y*384,384));
            }
            /* Alternate bank, cached state and a complete stock redraw. */
            raw_fb=0x106CB900;memset(fb2,0xE7,sizeof(expected));osd_on_flip();
            assert(!memcmp(fb,fb2,sizeof(expected)));
            /* Emulate a native refresh that overwrites only the right
             * side and crosses an aligned word boundary. The entire
             * right side must return to the exact final menu pixels. */
            for(unsigned y=HOOK_Y;y<240;y++)
                memset(fb2+y*384+277,0x00,w-277);
            osd_on_flip();assert(!memcmp(fb,fb2,sizeof(expected)));
            /* Unchanged frame should not change any values. */
            osd_on_flip();assert(!memcmp(fb,fb2,sizeof(expected)));
        }
    }
    assert(misses==0);
    w=361;raw_fb=0x1064D000;memcpy(expected,fb,sizeof(expected));
    /* Invalid buffer and UI states must not write. */
    raw_fb=0;osd_on_flip();raw_fb=0x1064D000;
    h=239;osd_on_flip();h=240;
    *(volatile uint32_t*)GF1_UI_STATE_ADDR=1;osd_on_flip();
    assert(!memcmp(expected,fb,sizeof(expected)));
    *(volatile uint32_t*)GF1_UI_STATE_ADDR=0x27;
    HOOK_STATE->hook_open=0;osd_on_flip();assert(!memcmp(expected,fb,sizeof(expected)));
    osd_clear_hook_band();
    assert(!memcmp(expected,fb,HOOK_Y*384));
    for(unsigned y=HOOK_Y;y<240;y++){for(unsigned x=0;x<w;x++)assert(fb[y*384+x]==0);
        assert(!memcmp(expected+y*384+w,fb+y*384+w,384-w));}
    assert(refreshes==1);
    /* Snapshot R/B/A, without altering any native display RAM. */
    HOOK_STATE->hook_open=1;HOOK_STATE->selected_idx=0;raw_fb=0x1064D000;
    volatile uint8_t *n=(volatile uint8_t*)0x7412AE00;
    volatile uint16_t *s=(volatile uint16_t*)0x7412A08C;
    volatile uint32_t *p=(volatile uint32_t*)0x7412A8B0;
    static uint8_t old_native[4096];
    n[0x44]=0;n[0x45]=2;n[0x46]=1;n[0x47]=0;n[0x4a]=0;
    n[0x54]=0;n[0x55]=1;n[0x56]=1;n[0x57]=1;
    s[0]=0x1064;s[2]=0xd000;s[1]=0x1074;s[3]=0xa200;*p=0;
    memcpy(old_native,(void*)0x7412A000,sizeof(old_native));
    osd_before_native_rotate();
    assert(menu_diag.stage==1 && menu_diag.rotate_seen==1);
    assert(!memcmp(old_native,(void*)0x7412A000,sizeof(old_native)));
    n[0x44]=1;raw_fb=0x106CB900;n[0x46]=0;
    memcpy(old_native,(void*)0x7412A000,sizeof(old_native));
    osd_on_flip();
    assert(!memcmp(old_native,(void*)0x7412A000,sizeof(old_native)));
    n[0x46]=1;s[0]=0x106c;s[2]=0xb900;*p=1;
    memcpy(old_native,(void*)0x7412A000,sizeof(old_native));
    osd_diag_after_submit();
    assert(menu_diag.stage==2 && refreshes==2);
    assert(!memcmp(old_native,(void*)0x7412A000,sizeof(old_native)));
    assert(!strcmp(menu_diag.rows[0],"M4 R 000201000000010101 S1064D000 F1064D000 P00000000"));
    assert(!strcmp(menu_diag.rows[1],"B 010200000000010101 S1064D000 F106CB900 P00000000"));
    assert(!strcmp(menu_diag.rows[2],"A 010201000000010101 S106CB900 Q1074A200 P00000001"));
    char frozen[3][60];memcpy(frozen,menu_diag.rows,sizeof(frozen));
    memset(fb2,0xE7,sizeof(expected));reference_osd_on_flip();
    memcpy(expected,fb2,sizeof(expected));memset(fb2,0xE7,sizeof(expected));
    osd_on_flip();
    for(unsigned y=0;y<240;y++){
        if(y>=HOOK_Y+3 && y<HOOK_Y+26)continue;
        assert(!memcmp(fb2+y*384,expected+y*384,384));
    }
    n[0x54]=1;osd_before_native_rotate();osd_on_flip();osd_diag_after_submit();
    assert(!memcmp(frozen,menu_diag.rows,sizeof(frozen)) && refreshes==2);
    HOOK_STATE->selected_idx=1;osd_on_flip();osd_diag_after_submit();
    assert(menu_diag.stage==0);
    HOOK_STATE->selected_idx=0;
    for(unsigned i=0;i<4;i++){
        osd_on_flip();osd_diag_after_submit();
        assert(menu_diag.stage==(i==3?2:1));
    }
    assert(!strcmp(menu_diag.rows[0],"M4 R NONE") && refreshes==6);
    puts("M4: R/B/A capture, read-only native fields, freeze, restart, no-rotate fallback, original pixels outside title");
    printf("OSD: 128 selection/width cases, both banks, exact pixel comparison, bounds; max RLE %u/%u bytes\n",maxcache,MENU_RLE_MAX);
}
