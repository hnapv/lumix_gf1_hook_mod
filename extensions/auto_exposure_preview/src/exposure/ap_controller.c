/* SPDX-License-Identifier: MIT */
#include "ap_controller.h"

static bool same(const ap_exposure *a, const ap_exposure *b) {
    return a->iso_code == b->iso_code &&
           a->shutter_code == b->shutter_code &&
           a->aperture_code == b->aperture_code;
}

static bool eligible(const ap_context *s) {
    return s->enabled && s->photo_manual && s->live_view &&
           !s->menu_open && !s->capture_busy && !s->flash_active &&
           !s->manual_preview_requested && s->sample_valid;
}

static bool ready(const ap_backend *b) {
    return b && b->verified && b->enable && b->refresh && b->release;
}

void ap_init(ap_controller *ctl) {
    ctl->active = false;
    ctl->fault = false;
    ctl->rollback_failed = false;
    ctl->applied.iso_code = 0;
    ctl->applied.shutter_code = 0;
    ctl->applied.aperture_code = 0;
}

static ap_status fail(ap_controller *ctl, const ap_backend *b, bool rollback) {
    if (rollback) {
        /* Even an unsuccessful enable may have made a partial change. */
        ctl->rollback_failed = !b || !b->release || !b->release(b->opaque);
    }
    ctl->active = false;
    ctl->fault = true;
    return AP_FAULT;
}

ap_status ap_poll(ap_controller *ctl, const ap_context *ctx, const ap_backend *b) {
    if (ctl->fault) return AP_FAULT;
    if (!ready(b)) {
        /* Unverified backend must have no hardware side effects. */
        if (!ctl->active) return AP_DISABLED;
        /* An adapter must remain stable while owned. If it is withdrawn,
         * we cannot claim the camera state was restored. */
        ctl->rollback_failed = true;
        return fail(ctl, b, false);
    }
    if (!ctx || !eligible(ctx)) {
        if (ctl->active && !b->release(b->opaque)) {
            ctl->active = false;
            ctl->fault = true;
            ctl->rollback_failed = true;
            return AP_FAULT;
        }
        ctl->active = false;
        return AP_DISABLED;
    }
    if (!ctl->active) {
        if (!b->enable(b->opaque, &ctx->exposure))
            return fail(ctl, b, true);
        ctl->active = true;
        ctl->applied = ctx->exposure;
    } else if (!same(&ctl->applied, &ctx->exposure)) {
        if (!b->refresh(b->opaque, &ctx->exposure))
            return fail(ctl, b, true);
        ctl->applied = ctx->exposure;
    }
    return AP_ACTIVE;
}
