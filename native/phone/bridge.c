#include "bridge.h"

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <shlobj.h>
#include <wchar.h>

static int attempted, registered;
static wchar_t executable[MAX_PATH];

static int locate(void)
{
#ifdef EV_PHONE_TEST_BRIDGE
    const wchar_t suffix[] = L"\\fake_adb.exe";
    DWORD n = GetModuleFileNameW(NULL, executable, MAX_PATH);
    wchar_t *name;
    if (!n || n >= MAX_PATH) return 0;
    name = wcsrchr(executable, L'\\');
    if (!name) return 0;
    *name = 0;
#else
    const wchar_t suffix[] = L"\\Android\\Sdk\\platform-tools\\adb.exe";
    PWSTR dir = NULL;
    HRESULT hr = SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &dir);
    int ok = SUCCEEDED(hr) && dir && wcslen(dir) < MAX_PATH;
    if (ok) wcscpy(executable, dir);
    CoTaskMemFree(dir);
    if (!ok) return 0;
#endif
    if (wcslen(executable) + sizeof suffix / sizeof suffix[0] > MAX_PATH)
        return 0;
    wcscat(executable, suffix);
    return 1;
}

/* Require the standard local path and reject redirected components.
 * The user must install the SDK from Google. This is no signature check. */
static int local_file(void)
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

static int default_server(void)
{
    static const wchar_t *const vars[] = {
        L"ADB_SERVER_SOCKET", L"ANDROID_ADB_SERVER_ADDRESS",
        L"ANDROID_ADB_SERVER_PORT", L"ANDROID_SERIAL"
    };
    size_t i;
    for (i = 0; i < sizeof vars / sizeof vars[0]; ++i)
        if (GetEnvironmentVariableW(vars[i], NULL, 0) ||
            GetLastError() != ERROR_ENVVAR_NOT_FOUND) return 0;
    return 1;
}

static ev_bridge_result invoke(int remove)
{
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    STARTUPINFOEXW si = {0};
    SIZE_T bytes = 0;
    PROCESS_INFORMATION pi = {0};
    DWORD code;
    HANDLE sink;
    BOOL created = FALSE;
    ev_bridge_result result = EV_BRIDGE_UNCERTAIN;
    wchar_t command[MAX_PATH + 80] = L"\"";
    const wchar_t *cwd = NULL;
#ifndef EV_PHONE_TEST_BRIDGE
    wchar_t folder[MAX_PATH];
#endif
    if (!local_file()) return EV_BRIDGE_MISSING;
    if (!default_server()) return EV_BRIDGE_FAILED;
#ifndef EV_PHONE_TEST_BRIDGE
    wcscpy(folder, executable);
    *wcsrchr(folder, L'\\') = 0;
    cwd = folder;
#endif
    wcscat(command, executable);
    wcscat(command, remove ? L"\" -d forward --remove tcp:5277" :
                             L"\" -d forward --no-rebind tcp:5277 tcp:5277");
    sink = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    if (sink == INVALID_HANDLE_VALUE) return EV_BRIDGE_FAILED;
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = sink;
    /* Do not pass any inherited files, pipes or console handles to ADB. */
    InitializeProcThreadAttributeList(NULL, 1, 0, &bytes);
    if (bytes) si.lpAttributeList = HeapAlloc(GetProcessHeap(), 0, bytes);
    if (si.lpAttributeList) {
        if (InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes)) {
            if (UpdateProcThreadAttribute(si.lpAttributeList, 0,
                    PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &sink, sizeof sink, NULL, NULL))
                created = CreateProcessW(executable, command, NULL, NULL, TRUE,
                              CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                              NULL, cwd, &si.StartupInfo, &pi);
            DeleteProcThreadAttributeList(si.lpAttributeList);
        }
        HeapFree(GetProcessHeap(), 0, si.lpAttributeList);
    }
    CloseHandle(sink);
    if (!created) return EV_BRIDGE_FAILED;
    CloseHandle(pi.hThread);
    if (WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0) {
        if (GetExitCodeProcess(pi.hProcess, &code))
            result = code == 0 ? EV_BRIDGE_OK : EV_BRIDGE_FAILED;
    } else {
        /* Only the client process we launched. Never kill an ADB server. */
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 1000);
    }
    CloseHandle(pi.hProcess);
    return result;
}

ev_bridge_result ev_bridge_open(void)
{
    ev_bridge_result r;
    if (attempted) return EV_BRIDGE_FAILED;
    attempted = 1;
    if (!locate()) return EV_BRIDGE_MISSING;
    r = invoke(0);
    registered = r == EV_BRIDGE_OK;
    return r;
}

ev_bridge_result ev_bridge_close(void)
{
    if (!registered) return EV_BRIDGE_FAILED;
    registered = 0;
    return invoke(1);
}
