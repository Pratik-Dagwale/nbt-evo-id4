/* Windows CI only. Never open a device or a network connection. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    static const char expected[] =
        "[general]\r\ninputmode=rotary\r\nresolution=1280x720\r\n"
        "marginwidth=0\r\nmarginheight=240\r\ncropmargins=true\r\n"
        "dpi=160\r\nframerate=30\r\ndriverposition=right\r\n";
    const char *mode = getenv("EV_FAKE_DHU");
    const char *path;
    char buf[sizeof expected];
    FILE *f;

    if (argc != 4 || strcmp(argv[1], "--adb=5277") ||
        strcmp(argv[2], "--input=rotary") || strncmp(argv[3], "--config=", 9))
        return 20;
    path = argv[3] + 9;
    if (strlen(path) < 4 || path[1] != ':' || path[2] != '\\' || !strchr(path, ' '))
        return 21;
    f = fopen(path, "rb");
    if (!f || fread(buf, 1, sizeof buf, f) != sizeof expected - 1 ||
        ferror(f) || fclose(f) || memcmp(buf, expected, sizeof expected - 1))
        return 22;

    /* The launch must follow exactly one successful forward and precede removal. */
    f = fopen("bridge-events.txt", "rb");
    if (!f || fread(buf, 1, sizeof buf, f) != 5 || ferror(f) ||
        fclose(f) || memcmp(buf, "open\n", 5)) return 23;
    f = fopen("bridge-events.txt", "ab");
    if (!f || fputs("dhu\n", f) == EOF || fclose(f)) return 24;
    if (mode && !strcmp(mode, "fail")) return 25;
    if (mode && !strcmp(mode, "hang")) Sleep(20000);
    return 0;
}
