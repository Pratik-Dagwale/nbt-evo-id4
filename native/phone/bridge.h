#ifndef EV_PHONE_BRIDGE_H
#define EV_PHONE_BRIDGE_H

typedef enum ev_bridge_result {
    EV_BRIDGE_OK = 0,
    EV_BRIDGE_MISSING,
    EV_BRIDGE_FAILED,
    EV_BRIDGE_UNCERTAIN
} ev_bridge_result;

/* Windows, one owner and one attempt per process. Obtain explicit consent
 * first. Close after every successful open, including on protocol failure.
 * Uncertain completion means the user may need to stop the server on the
 * phone and disconnect USB. Never remove an unconfirmed registration. */
ev_bridge_result ev_bridge_open(void);
ev_bridge_result ev_bridge_close(void);

#endif
