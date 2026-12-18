#ifndef EV_PHONE_SESSION_H
#define EV_PHONE_SESSION_H

#include "../wired.h"

/* Connect once to the operator-authorised local USB forward. No DNS,
 * caller-specified destinations, listeners, retries or authentication.
 * The ADB server is responsible for selecting the one authorised phone. */
ev_result ev_phone_version(ev_version *out);
#endif
