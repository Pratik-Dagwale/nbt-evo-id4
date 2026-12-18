#ifndef EV_LOCAL_H
#define EV_LOCAL_H

#include <windows.h>

/* Require the standard local path and reject redirected components.
 * The user must install the SDK from Google. This is no signature check. */
static int ev_local_file(wchar_t *executable)
{
    wchar_t root[] = {executable[0], L':', L'\\', 0};
    wchar_t *p;
    if (executable[1] != L':' || executable[2] != L'\\' ||
        GetDriveTypeW(root) != DRIVE_FIXED) return 0;
    for (p = executable + 3; ; ++p) {
        DWORD attr;
        wchar_t end = *p;
        if (end && end != L'\\') continue;
        *p = 0;
        attr = GetFileAttributesW(executable);
        *p = end;
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
            return 0;
        if (!end) return !(attr & FILE_ATTRIBUTE_DIRECTORY);
        if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) return 0;
    }
}

#endif
