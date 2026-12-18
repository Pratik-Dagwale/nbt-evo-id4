/* Windows test double. Record only the requested operation. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    FILE *events;
    const char *mode = getenv("EV_FAKE_ADB");
    int opening;
    if ((argc != 6 && argc != 5) || strcmp(argv[1], "-d") ||
        strcmp(argv[2], "forward") || strcmp(argv[4], "tcp:5277")) return 20;
    opening = argc == 6;
    if (opening) {
        if (strcmp(argv[3], "--no-rebind") || strcmp(argv[5], "tcp:5277")) return 21;
    } else if (strcmp(argv[3], "--remove")) return 22;
    events = fopen("bridge-events.txt", "ab");
    if (!events) return 23;
    if (fputs(opening ? "open\n" : "close\n", events) == EOF) return 24;
    if (fclose(events)) return 25;
    puts("FAKE_ADB_STDOUT");
    fputs("FAKE_ADB_STDERR\n", stderr);
    if (mode && !strcmp(mode, opening ? "refuse" : "close-failure")) return 1;
    return 0;
}
