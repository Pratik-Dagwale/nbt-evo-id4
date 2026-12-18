#include "bridge.h"
#include "session.h"
#include <stdio.h>
#include <string.h>

static const char *label(ev_result r)
{
    switch (r) {
    case EV_OK: return "VERSION_REPLY";
    case EV_VERSION_REFUSED: return "REFUSED";
    case EV_VERSION_EXTENSION: return "EXTENSION";
    case EV_UNSUPPORTED: return "OTHER_VERSION";
    case EV_TIMEOUT: return "TIMEOUT";
    case EV_CLOCK: return "CLOCK_ERROR";
    case EV_FRAMING: return "INVALID_FRAME";
    default: return "NO_REPLY";
    }
}

static int run(void)
{
    char line[32];
    ev_bridge_result b;
    ev_version response={0};
    ev_result r;
    puts("EvoBench 1.1    |    Phone version check    |    Windows x64\n"
         "USE AT YOUR OWN RISK. Keep the car and ENET disconnected.\n"
         "This optional developer test needs Google's Platform-Tools, one\n"
         "USB phone and its Android Auto head unit server. Only authorise\n"
         "debugging on a trusted personal PC. See the phone guide first.\n\n"
         "This opens a temporary ADB forward, sends one version request\n"
         "and tries to remove the forward. No projection, car access or install.\n"
         "Keep this window open until the cleanup result appears.\n");
    fputs("Type CHECK and press Enter to proceed, or press Enter to cancel. ",stdout);
    fflush(stdout);
    if (!fgets(line,sizeof line,stdin) || strcmp(line,"CHECK\n")) {
        puts("Cancelled. No test was started.");
        return 0;
    }
    puts("Checking the USB connection. Approve only your own computer.");
    fflush(stdout);
    b=ev_bridge_open();
    if (b!=EV_BRIDGE_OK) {
        if (b==EV_BRIDGE_MISSING) {
            puts("EV1 RESULT=SDK_MISSING");
            puts("Check Google's default Android SDK Platform-Tools installation.");
        } else if (b==EV_BRIDGE_UNCERTAIN) {
            puts("EV1 RESULT=BRIDGE_UNCERTAIN");
            puts("Could not verify the forward. Follow the cleanup steps in the guide.");
        } else {
            puts("EV1 RESULT=FORWARD_FAILED");
            puts("Check the USB authorisation, single phone and unused port 5277.");
        }
        return 2;
    }
    r=ev_phone_version(&response);
    b=ev_bridge_close();
    printf("EV1 RESULT=%s",label(r));
    if (r==EV_OK || r==EV_UNSUPPORTED || r==EV_VERSION_REFUSED ||
        r==EV_VERSION_EXTENSION)
        printf(" VERSION=%u.%u STATUS=%u EXTRA=%u",(unsigned)response.major,
               (unsigned)response.minor,(unsigned)response.status,
               (unsigned)response.extension_size);
    printf(" CLEANUP=%s\n",b==EV_BRIDGE_OK?"OK":"CHECK");
    if (b!=EV_BRIDGE_OK)
        puts("Forward removal unconfirmed. Follow the cleanup steps in the guide.");
    if (r==EV_OK || r==EV_VERSION_EXTENSION)
        puts("Version response only. Phone identity and projection remain unverified.");
    else
        puts("No supported plain version reply. Stop here. Do not try this on a car.");
    return b!=EV_BRIDGE_OK ? 4 : (r==EV_OK ? 0 : 3);
}

int main(int argc, char **argv)
{
    int code;
    (void)argv;
    if (argc!=1) return 1;
    code=run();
    puts("\nStop the phone's head unit server, unplug USB and turn USB debugging\n"
         "back off if enabled for this test. Share only the EV1 line.\n"
         "Press Enter to exit.");
    fflush(stdout);
    (void)getchar();
    return code;
}
