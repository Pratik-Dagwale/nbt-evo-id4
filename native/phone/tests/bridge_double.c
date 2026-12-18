/* POSIX-only fixture. No external tools or USB access. */
#if !defined(EV_PHONE_TEST_BRIDGE) || defined(_WIN32)
#error "Only for isolated Linux tests"
#endif
#include "../bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static ev_bridge_result event(const char *name,const char *failure)
{
    FILE *f;
    const char *mode=getenv("EV_FAKE_ADB");
    if (getenv("ADB_SERVER_SOCKET") || getenv("ANDROID_ADB_SERVER_ADDRESS") ||
        getenv("ANDROID_ADB_SERVER_PORT") || getenv("ANDROID_SERIAL"))
        return EV_BRIDGE_FAILED;
    f=fopen("bridge-events.txt","ab");
    if (!f) return EV_BRIDGE_FAILED;
    fprintf(f,"%s\n",name);
    fclose(f);
    return mode && !strcmp(mode,failure) ? EV_BRIDGE_FAILED : EV_BRIDGE_OK;
}
ev_bridge_result ev_bridge_open(void) { return event("open","refuse"); }
ev_bridge_result ev_bridge_close(void) { return event("close","close-failure"); }
