/* SPDX-License-Identifier: MIT
 * Platform-independent Auto Exposure Preview policy. Not a GF1 hardware adapter.
 */
#ifndef AP_CONTROLLER_H
#define AP_CONTROLLER_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t iso_code, shutter_code, aperture_code;
} ap_exposure;

typedef struct {
    bool enabled, photo_manual, live_view;
    bool menu_open, capture_busy, flash_active, manual_preview_requested;
    bool sample_valid;
    ap_exposure exposure;
} ap_context;

/*
 * These operations MUST affect live-view simulation only, never alter the
 * selected capture exposure. Implementations must be idempotent. release()
 * must restore only the changes owned by auto preview (not manual preview).
 * A false return means the controller must stop and attempt a rollback.
 */
typedef struct {
    bool (*enable)(void *opaque, const ap_exposure *exposure);
    bool (*refresh)(void *opaque, const ap_exposure *exposure);
    bool (*release)(void *opaque);
    void *opaque;
    bool verified;  /* Never set until the target adapter has been validated. */
} ap_backend;

typedef enum {
    AP_DISABLED,
    AP_ACTIVE,
    AP_FAULT
} ap_status;

typedef struct {
    bool active, fault, rollback_failed;
    ap_exposure applied;
} ap_controller;

void ap_init(ap_controller *ctl);
ap_status ap_poll(ap_controller *ctl, const ap_context *ctx, const ap_backend *backend);
#endif
