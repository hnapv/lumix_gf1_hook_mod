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
uint32_t fw_osd_get_fb(uint32_t i,uint32_t plane){
    assert(i<=1 && plane==0);
    if (!i) return raw_fb;
    return raw_fb==0x1064D000 ? 0x106CB900 : raw_fb==0x106CB900 ? 0x1064D000 : 0;
}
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
    map_region(0x74121000,0x1000);map_region(0x7412a000,0x1000);map_region(0x7bd92000,0x1000);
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
    /* Model actual native front/pending RAM and native bank rotation.
     * Original unchanged renderer remains the pixel oracle. */
    HOOK_STATE->hook_open=1;HOOK_STATE->selected_idx=5;
    OSD_NATIVE_BANK=0;OSD_NATIVE_FLIP=0;OSD_PENDING=0;
    OSD_ADDR_HI=OSD_ADDR_HI_CH1=0x1064;
    OSD_ADDR_LO=OSD_ADDR_LO_CH1=0xd000;
    OSD_NATIVE_MODE=1; /* mode from the user's M4 camera capture */
    *(volatile uint8_t*)0x7412AE45=3;
    *(volatile uint8_t*)0x7412AE47=1;
    raw_fb=0x1064D000;
    memset(fb,0x12,sizeof(expected));memset(fb2,0x34,sizeof(expected));
    memcpy(expected,fb,sizeof(expected));
    osd_before_native_rotate();
    assert(prepared_bank==1 && OSD_NATIVE_FLIP==1);
    assert(!memcmp(expected,fb,sizeof(expected)));
    assert(!memcmp(fb,fb2,sizeof(expected))); /* forced copy to hidden */
    /* Native stock routine toggles bank, clears its flip flag,
     * then draws; emulate a partial native update to right/upper region. */
    OSD_NATIVE_BANK=1;OSD_NATIVE_FLIP=0;raw_fb=0x106CB900;
    memset(fb2+123,0x56,16);memset(fb2+HOOK_Y*384+245,0x00,100);
    osd_on_flip();
    assert(OSD_NATIVE_FLIP==1 && prepared_bank==BANK_UNKNOWN && menu_bank_marker==1);
    assert(!memcmp(expected,fb,sizeof(expected))); /* visible bank untouched */
    for(unsigned x=123;x<139;x++) assert(fb2[x]==0x56);
    /* The selected look matches reference OSD in hidden bank. */
    memcpy(expected,fb2,sizeof(expected));reference_osd_on_flip();
    assert(!memcmp(expected,fb2,sizeof(expected)));
    /* A queued address is not proof of a safe back bank. */
    OSD_ADDR_HI=OSD_ADDR_HI_CH1=0x106c;
    OSD_ADDR_LO=OSD_ADDR_LO_CH1=0xb900;OSD_PENDING=1;
    osd_before_native_rotate();
    assert(prepared_bank==BANK_BUSY);
    memcpy(expected,fb2,sizeof(expected));HOOK_STATE->selected_idx=6;
    osd_on_flip();assert(!memcmp(expected,fb2,sizeof(expected)));
    assert(prepared_bank==BANK_UNKNOWN);
    /* With pending cleared, normal stock rotation needs no copy. */
    OSD_PENDING=0;OSD_NATIVE_FLIP=1;
    memset(fb,0x78,sizeof(expected));memcpy(expected,fb,sizeof(expected));
    osd_before_native_rotate();assert(prepared_bank==0 && OSD_NATIVE_FLIP==1);
    assert(!memcmp(expected,fb,sizeof(expected)));
    OSD_NATIVE_BANK=0;OSD_NATIVE_FLIP=0;raw_fb=0x1064D000;
    osd_on_flip();assert(OSD_NATIVE_FLIP==1 && menu_bank_marker==1);
    /* M4 observed mode 1 with complete native rotation and identical
     * output shadows: verified path, neither plane 1 nor front written. */
    assert(*(volatile uint8_t*)0x7412AE45==3 && *(volatile uint8_t*)0x7412AE47==1);
    assert(OSD_NATIVE_MODE==1);
    OSD_ADDR_HI=OSD_ADDR_HI_CH1=0x1064;
    OSD_ADDR_LO=OSD_ADDR_LO_CH1=0xd000;
    memcpy(expected,fb,sizeof(expected));
    unsigned prior_refreshes=refreshes;
    osd_on_flip(); /* native offset-only postdraw, already on front */
    assert(!memcmp(expected,fb,sizeof(expected)) && refreshes==prior_refreshes);
    HOOK_STATE->selected_idx=7;
    osd_on_flip();
    assert(!memcmp(expected,fb,sizeof(expected)) && refreshes==prior_refreshes+1);
    /* A mismatched output shadow may mean both banks are visible. Never
     * force native rotation, even if pending is clear. */
    OSD_ADDR_HI_CH1=0x106c;OSD_ADDR_LO_CH1=0xb900;
    OSD_NATIVE_FLIP=0;
    osd_before_native_rotate();
    assert(prepared_bank==BANK_UNKNOWN && OSD_NATIVE_FLIP==0);
    assert(!memcmp(expected,fb,sizeof(expected)));
    OSD_ADDR_HI_CH1=0x1064;OSD_ADDR_LO_CH1=0xd000;
    OSD_NATIVE_MODE=2;
    osd_before_native_rotate();
    assert(prepared_bank==BANK_UNKNOWN && OSD_NATIVE_FLIP==0);
    OSD_NATIVE_MODE=1;
    OSD_ADDR_HI=OSD_ADDR_HI_CH1=0x106c;
    OSD_ADDR_LO=OSD_ADDR_LO_CH1=0xb900;
    /* Already-hidden native bank: avoid a native rotation into front. */
    OSD_NATIVE_FLIP=1;
    osd_before_native_rotate();assert(prepared_bank==0 && OSD_NATIVE_FLIP==0);
    /* Non-menu states leave native flags and both buffers alone. */
    HOOK_STATE->hook_open=0;OSD_NATIVE_FLIP=1;
    memcpy(expected,fb,sizeof(expected));osd_before_native_rotate();
    assert(OSD_NATIVE_FLIP==1 && prepared_bank==BANK_UNKNOWN);
    osd_on_flip();assert(!memcmp(expected,fb,sizeof(expected)));
    /* Guard installation: wrong bytes never touch either patch. */
    map_region(0x7bc47000,0x1000);map_region(0x7bcad000,0x1000);
    volatile uint8_t *ps=(volatile uint8_t *)GF1_OSD_FLIP_PATCH;
    volatile uint8_t *rs=(volatile uint8_t *)OSD_ROTATE_PATCH;
    for(unsigned i=0;i<6;i++){ps[i]=OSD_FLIP_ORIG[i];rs[i]=0;}
    assert(osd_install_flip_hook()==0 && mem_eq6(ps,OSD_FLIP_ORIG));
    for(unsigned i=0;i<6;i++)rs[i]=OSD_ROTATE_ORIG[i];
    assert(osd_install_flip_hook()==1 && ps[0]==0xdc && rs[0]==0xdc);
    assert(osd_install_flip_hook()==1);
    puts("M5: measured mode 1, both output shadows, native/forced flip, pending guard, offset-only callback, mode 2 and mismatch fallback, both hook signatures passed");
    printf("OSD: 128 selection/width cases, both banks, exact pixel comparison, bounds; max RLE %u/%u bytes\n",maxcache,MENU_RLE_MAX);
}
