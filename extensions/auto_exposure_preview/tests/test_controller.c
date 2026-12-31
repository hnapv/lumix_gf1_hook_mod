#include "ap_controller.h"
#include <assert.h>
#include <stdio.h>

typedef struct {
    unsigned enables, updates, releases;
    bool failed_enable, failed_update, failed_release;
} fake;

static bool enable(void *p, const ap_exposure *e) {
    fake *f = p; assert(e); ++f->enables; return !f->failed_enable;
}
static bool update(void *p, const ap_exposure *e) {
    fake *f = p; assert(e); ++f->updates; return !f->failed_update;
}
static bool release(void *p) {
    fake *f = p; ++f->releases; return !f->failed_release;
}
static ap_context context(void) {
    return (ap_context){ .enabled=true, .photo_manual=true, .live_view=true,
        .sample_valid=true, .exposure={100,250,28} };
}
static ap_backend backend(fake *f) {
    return (ap_backend){enable,update,release,f,true};
}
int main(void) {
    ap_controller c;
    fake f = {0};
    ap_backend b = backend(&f);
    ap_context s = context();
    ap_init(&c);
    b.verified=false;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED && f.enables==0);
    b.verified=true;
    s.photo_manual=false;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED && f.enables==0);
    s.photo_manual=true;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.enables==1);
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.updates==0);
    s.exposure.iso_code++;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.updates==1);
    s.exposure.shutter_code++;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.updates==2);
    s.exposure.aperture_code++;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.updates==3);
    s.menu_open=true;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED && f.releases==1);
    s.menu_open=false;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.enables==2);
    s.capture_busy=true;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED && f.releases==2);
    s.capture_busy=false;
    s.flash_active=true;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED && f.enables==2);
    s.flash_active=false;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.enables==3);
    s.manual_preview_requested=true;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED && f.releases==3);
    s.manual_preview_requested=false;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.enables==4);
    s.sample_valid=false;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED && f.releases==4);
    s.sample_valid=true;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE && f.enables==5);
    f.failed_update=true;
    s.exposure.iso_code++;
    assert(ap_poll(&c,&s,&b)==AP_FAULT && f.releases==5);
    assert(ap_poll(&c,&s,&b)==AP_FAULT && f.enables==5);
    ap_init(&c); f.failed_update=false; f.failed_enable=true;
    assert(ap_poll(&c,&s,&b)==AP_FAULT && f.releases==6);
    ap_init(&c); f.failed_enable=false;
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE);
    f.failed_release=true; s.enabled=false;
    assert(ap_poll(&c,&s,&b)==AP_FAULT && c.rollback_failed);
    ap_init(&c); f.failed_release=false; s=context();
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE);
    s.live_view=false;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED);
    s=context();
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE);
    s.photo_manual=false;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED);
    s=context();
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE);
    s.flash_active=true;
    assert(ap_poll(&c,&s,&b)==AP_DISABLED);
    s=context();
    assert(ap_poll(&c,&s,&b)==AP_ACTIVE);
    b.verified=false;
    assert(ap_poll(&c,&s,&b)==AP_FAULT && c.rollback_failed);
    puts("Auto preview controller: all host assertions passed");
    return 0;
}
