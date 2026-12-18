#ifndef EVOBENCH_QNX_RECEIVER_H
#define EVOBENCH_QNX_RECEIVER_H
#include "../wired.h"
#include "usb_io.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Non-owning entry points. The authorised host supplies the active device
 * and stable attachment tokens. No search, claim, detach or reset is made.
 * Use a fresh binding for each enumeration, retire it after each call.
 * No entry point starts a projection session or runs on a vehicle by itself. */
typedef struct {
    ev_attachment attachment;
    ev_qnx_usb io;
} ev_qnx_binding;

ev_result ev_qnx_begin(ev_wired *session, ev_qnx_binding *normal);
ev_result ev_qnx_version(ev_wired *session, ev_qnx_binding *accessory,
                         uint8_t scratch[EV_MAX_RESPONSE]);

#ifdef __cplusplus
}
#endif
#endif
