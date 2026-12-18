/* Windows-only, one user-approved Google DHU session. No phone packet
 * inspection, screen capture, keystroke injection or vehicle connection. */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <shlobj.h>
#include <wchar.h>
#include <stdio.h>
#include <string.h>
#include "../phone/bridge.h"
#include "../phone/local.h"

#if defined(EV_LIVE_TEST) != defined(EV_PHONE_TEST_BRIDGE)
#error "The live test must replace both ADB and the receiver"
#endif
#ifdef EV_LIVE_TEST
#define SESSION_MS 3000u
#else
#define SESSION_MS 600000u
#endif

static const char profile[] =
    "[general]\r\n"
    "inputmode=rotary\r\n"
    "resolution=1280x720\r\n"
    "marginwidth=0\r\n"
    "marginheight=240\r\n"
    "cropmargins=true\r\n"
    "dpi=160\r\n"
    "framerate=30\r\n"
    "driverposition=right\r\n";

static volatile LONG interrupted;

static BOOL WINAPI on_signal(DWORD code)
{
    if (code != CTRL_C_EVENT && code != CTRL_BREAK_EVENT) return FALSE;
    InterlockedExchange(&interrupted,1);
    return TRUE;
}

static int locate(wchar_t exe[MAX_PATH])
{
#ifdef EV_LIVE_TEST
    const wchar_t tail[]=L"\\fake_dhu.exe";
    wchar_t *last;
    DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH);
    if (!n || n>=MAX_PATH || !(last=wcsrchr(exe,L'\\'))) return 0;
    *last=0;
#else
    const wchar_t tail[]=L"\\Android\\Sdk\\extras\\google\\auto\\desktop-head-unit.exe";
    PWSTR dir=NULL;
    HRESULT hr=SHGetKnownFolderPath(&FOLDERID_LocalAppData,0,NULL,&dir);
    int ok=SUCCEEDED(hr) && dir && wcslen(dir)<MAX_PATH;
    if (ok) wcscpy(exe,dir);
    CoTaskMemFree(dir);
    if (!ok) return 0;
#endif
    if (wcslen(exe)+sizeof tail/sizeof tail[0]>MAX_PATH) return 0;
    wcscat(exe,tail);
    return ev_local_file(exe);
}

/* Never change the SDK's configuration. Give the child only a path. Keep
 * the verified file read-locked until the child has finished with it. */
static HANDLE make_profile(wchar_t created[MAX_PATH])
{
    wchar_t path[MAX_PATH], id[40], root[]=L"C:\\";
    DWORD n=GetTempPathW(MAX_PATH,path), count=0;
    char actual[sizeof profile];
    GUID guid;
    HANDLE f;
    int ok;
    if (n<3 || n>MAX_PATH-60 || path[1]!=L':' || path[2]!=L'\\') return NULL;
    root[0]=path[0];
    if (GetDriveTypeW(root)!=DRIVE_FIXED || FAILED(CoCreateGuid(&guid)) ||
        !StringFromGUID2(&guid,id,40)) return NULL;
    wcscat(path,L"EvoLive-");
    wcscat(path,id);
    wcscat(path,L".ini");
    f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,NULL);
    if (f==INVALID_HANDLE_VALUE) return NULL;
    wcscpy(created,path);
    ok=WriteFile(f,profile,sizeof profile-1,&count,NULL) && count==sizeof profile-1;
    if (!CloseHandle(f) || !ok || !ev_local_file(path)) return NULL;
    f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                  FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (f==INVALID_HANDLE_VALUE) return NULL;
    if (!ReadFile(f,actual,sizeof actual,&count,NULL) || count!=sizeof profile-1 ||
        memcmp(actual,profile,count)) {
        CloseHandle(f);
        return NULL;
    }
    return f;
}

static BOOL CALLBACK close_window(HWND hwnd, LPARAM pid)
{
    DWORD owner=0;
    GetWindowThreadProcessId(hwnd,&owner);
    if (owner==(DWORD)pid) PostMessageW(hwnd,WM_CLOSE,0,0);
    return TRUE;
}

typedef struct {
    int started, exited;
    DWORD exit_code;
    ULONGLONG elapsed;
} run_info;

/* BASIC shares the launcher's console so that a short-lived DHU cannot
 * take its diagnostics away. No redirection, scraping or capture. Keep
 * normal console editing available after the DHU changes its mode. */
typedef struct {
    HANDLE in, out;
    DWORD input_mode, output_mode;
} console_state;

static int console_open(console_state *c)
{
    DWORD share=FILE_SHARE_READ|FILE_SHARE_WRITE;
    c->in=CreateFileW(L"CONIN$",GENERIC_READ|GENERIC_WRITE,share,NULL,OPEN_EXISTING,0,NULL);
    c->out=CreateFileW(L"CONOUT$",GENERIC_READ|GENERIC_WRITE,share,NULL,OPEN_EXISTING,0,NULL);
    if (GetConsoleMode(c->in,&c->input_mode) && GetConsoleMode(c->out,&c->output_mode))
        return 1;
    if (c->in!=INVALID_HANDLE_VALUE) CloseHandle(c->in);
    if (c->out!=INVALID_HANDLE_VALUE) CloseHandle(c->out);
    return 0;
}

static int console_close(console_state *c)
{
    BOOL a=SetConsoleMode(c->in,c->input_mode);
    BOOL b=SetConsoleMode(c->out,c->output_mode);
    CloseHandle(c->in);
    CloseHandle(c->out);
    return a && b;
}

static const char *run_dhu(wchar_t exe[MAX_PATH],const wchar_t *ini,run_info *info)
{
    STARTUPINFOW si={0};
    PROCESS_INFORMATION pi={0};
    wchar_t cwd[MAX_PATH], cmd[2*MAX_PATH+80]=L"\"";
    const char *result="START";
    DWORD code;
    HANDLE job;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit={0};
    ULONGLONG start;
    if (InterlockedCompareExchange(&interrupted,0,0)) return "CANCEL";
    if (!ev_local_file(exe)) return result;
    wcscpy(cwd,exe);
    *wcsrchr(cwd,L'\\')=0;
    wcscat(cmd,exe);
    if (ini) {
        wcscat(cmd,L"\" --adb=5277 --input=rotary --config=\"");
        wcscat(cmd,ini);
    }
    wcscat(cmd,L"\"");
    si.cb=sizeof si;
    /* Apply a lifetime limit only to this new receiver and its children.
     * The separately launched ADB client/server is outside this job. */
    job=CreateJobObjectW(NULL,NULL);
    if (!job) return result;
    limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limit,sizeof limit) ||
        !CreateProcessW(exe,cmd,NULL,NULL,FALSE,CREATE_SUSPENDED|(ini?CREATE_NEW_CONSOLE:0),
                        NULL,cwd,&si,&pi)) {
        CloseHandle(job);
        return result;
    }
    if (!AssignProcessToJobObject(job,pi.hProcess) ||
        ResumeThread(pi.hThread)==(DWORD)-1) {
        TerminateProcess(pi.hProcess,1);
        WaitForSingleObject(pi.hProcess,2000);
    } else {
        info->started=1;
        start=GetTickCount64();
        for (;;) {
            DWORD state=WaitForSingleObject(pi.hProcess,200);
            if (state==WAIT_OBJECT_0) {
                if (GetExitCodeProcess(pi.hProcess,&code)) {
                    info->exited=1;
                    info->exit_code=code;
                    result=code ? "FAILED":"OK";
                } else result="FAILED";
                break;
            }
            if (state!=WAIT_TIMEOUT) result="FAILED";
            else if (InterlockedCompareExchange(&interrupted,0,0)) result="CANCEL";
            else if (GetTickCount64()-start>=SESSION_MS) result="TIMEOUT";
            else continue;
            EnumWindows(close_window,(LPARAM)pi.dwProcessId);
            if (WaitForSingleObject(pi.hProcess,1500)!=WAIT_OBJECT_0) {
                TerminateJobObject(job,1);
                WaitForSingleObject(pi.hProcess,2000);
            }
            break;
        }
        info->elapsed=GetTickCount64()-start;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(job);
    return result;
}

static int line(const char *prompt,char *buf,int size)
{
    char *end;
    int c;
    fputs(prompt,stdout);
    fflush(stdout);
    if (!fgets(buf,size,stdin)) return 0;
    end=strpbrk(buf,"\r\n");
    if (!end) {
        while ((c=getchar())!=EOF && c!='\n') {}
        return 0;
    }
    *end=0;
    return 1;
}

static const char *observation(const char *question)
{
    char answer[16];
    if (line(question,answer,sizeof answer)) {
        if (!_stricmp(answer,"y") || !_stricmp(answer,"yes")) return "YES";
        if (!_stricmp(answer,"n") || !_stricmp(answer,"no")) return "NO";
    }
    return "UNKNOWN";
}

/* An SDK process exiting zero is not evidence of projection. The only
 * observations reported are fixed choices, even for unrecognised input. */
static const char *hint(void)
{
    char answer[16];
    static const char *const labels[]={
        "NONE","PHONE","LINK","TLS","OPTIONS","DISPLAY","AUDIO","OTHER"
    };
    puts("Choose one clue you saw on the phone or in Google's output above.\n"
         "Do not paste any messages. Ignore a missing default headunit.ini alone.\n"
         "  0  No error seen            1  Phone setup, permissions or refusal\n"
         "  2  Connect, read or transport failed / disconnected\n"
         "  3  SSL, TLS or certificate error\n"
         "  4  Option, usage or invalid configuration\n"
         "  5  Display, video or graphics error\n"
         "  6  Audio error              7  Another error");
    if (line("Digit or Enter if unsure. ",answer,sizeof answer) &&
        answer[0]>='0' && answer[0]<='7' && !answer[1])
        return labels[answer[0]-'0'];
    return "UNKNOWN";
}

static int basic_report(const char *run,const run_info *info,const char *cleanup)
{
    const char *view="UNKNOWN", *end="NA", *clue="NA", *duration="NA";
    int success;
    if (info->started) {
        duration=info->elapsed<5000 ? "UNDER5S" :
                 info->elapsed<30000 ? "5TO29S":"30SPLUS";
        puts("A dashboard or the Android Auto app list counts. A logo alone does not.");
        view=observation("Did you see Android Auto on the laptop? [y/n, Enter if unsure] ");
        if (info->exited) {
            const char *manual=observation("Did you close the receiver yourself? [y/n] ");
            end=!strcmp(manual,"YES") ? "USER" : !strcmp(manual,"NO") ? "AUTO":"UNKNOWN";
        } else end="STOPPED";
        if (strcmp(view,"YES") || strcmp(end,"USER") || info->exit_code)
            clue=hint();
    }
    success=info->exited && !info->exit_code && !strcmp(view,"YES") &&
            !strcmp(end,"USER") && !strcmp(cleanup,"OK");
    if (info->exited) {
        run=info->exit_code ? "NONZERO":"ZERO";
        if (!info->exit_code && !success)
            puts("The receiver returned code 0. A stable session was not confirmed.");
    }
    printf("\nEV3 MODE=BASIC RUN=%s TIME=%s VIEW=%s END=%s HINT=%s CLEANUP=%s\n",
           run,duration,view,end,clue,cleanup);
    puts("Share only the EV3 line. Keep Google's console output private.");
    if (success) return 0;
    return !info->exited || info->exit_code || strcmp(cleanup,"OK") ? 1:2;
}

int main(int argc,char **argv)
{
    wchar_t exe[MAX_PATH], ini[MAX_PATH]={0};
    char answer[32];
    const char *run="MISSING",*cleanup="NA",*view="UNKNOWN",*rotary="UNKNOWN";
    HANDLE lock=NULL;
    ev_bridge_result bridge;
    console_state console={0};
    run_info info={0};
    int basic, attached=0, status;
    (void)argv;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOOPENFILEERRORBOX);
    puts("EvoLive 1.1 | Android Auto on your Windows PC | Use at your own risk.\n"
         "Leave ENET and the car disconnected. Use only your trusted private PC.\n"
         "Close other phone tools. Start the Android Auto head unit server.\n"
         "Connect one unlocked phone by USB. Approve only your own computer.\n"
         "Google's desktop receiver may show personal content and play audio.\n"
         "This temporarily forwards port 5277 via ADB. No vehicle writes.\n");
    puts("BASIC    Start Google with no launcher settings. Keep its messages here.\n"
         "LIVE     Try the wide screen and rotary keys in a separate console.\n"
         "Keep the phone unlocked. Never send screenshots or console text.");
    if (argc!=1 || !line("Type BASIC or LIVE, or press Enter to cancel. ",answer,sizeof answer)
        || (strcmp(answer,"LIVE") && strcmp(answer,"BASIC"))) {
        puts("Cancelled.");
        return 0;
    }
    basic=!strcmp(answer,"BASIC");
    if (!SetConsoleCtrlHandler(on_signal,TRUE)) { run="START"; goto done; }
    if (!locate(exe)) goto done;
    if (basic) {
        if (!console_open(&console)) { run="CONSOLE"; goto done; }
        attached=1;
        puts("BASIC uses Google's own settings. Check the unlocked phone for prompts.\n"
             "Once you see the dashboard, use Alt+Q in the receiver window to exit.\n"
             "If it closes by itself, wait for questions here. Keep this console open.\n"
             "The test ends after 10 minutes. Google's messages below are private.");
    } else {
        lock=make_profile(ini);
        if (!lock) { run="PROFILE"; goto done; }
        puts("Opening the USB connection. In the Android Auto window try 1 and 2.\n"
             "Look for focus moving left and right. Use Alt+Q there to finish.\n"
             "Leave this launcher open. Session limit is 10 minutes.");
    }
    fflush(stdout);
    bridge=ev_bridge_open();
    if (bridge!=EV_BRIDGE_OK) {
        if (bridge!=EV_BRIDGE_MISSING) run="FORWARD";
        if (bridge==EV_BRIDGE_UNCERTAIN) cleanup="CHECK";
        goto done;
    }
    run=run_dhu(exe,basic ? NULL:ini,&info);
    cleanup=ev_bridge_close()==EV_BRIDGE_OK ? "OK":"CHECK";
done:
    if (attached && !console_close(&console)) cleanup="CHECK";
    if (lock && !CloseHandle(lock)) cleanup="CHECK";
    if (ini[0] && !DeleteFileW(ini)) cleanup="CHECK";
    SetConsoleCtrlHandler(on_signal,FALSE);
    puts("\nStop the head unit server, unplug USB and turn USB debugging back off.");
    if (!strcmp(cleanup,"CHECK"))
        puts("Cleanup could not be verified. Restart the PC before trying again.");
    if (!strcmp(run,"MISSING"))
        puts("Check the default Google SDK installation of Desktop Head Unit and Platform-Tools.");
    if (!strcmp(run,"FORWARD"))
        puts("Check USB approval, other phone tools and port conflicts. Do not replace a forward.");
    if (!strcmp(run,"CONSOLE"))
        puts("Open EvoLive directly in a private Windows console.");
    if (basic) {
        status=basic_report(run,&info,cleanup);
        line("Press Enter to exit. ",answer,sizeof answer);
        return status;
    }
    if (!strcmp(run,"OK")) {
        puts("Report only what you observed. Enter skips an observation.");
        view=observation("Did the live Android Auto home screen or app launcher appear? [y/n] ");
        if (!strcmp(view,"YES"))
            rotary=observation("Did 1 and 2 move the focus between items? [y/n] ");
    }
    printf("\nEV2 RUN=%s VIEW=%s ROTARY=%s CLEANUP=%s\n",run,view,rotary,cleanup);
    puts("Share only that EV2 line. A desktop test cannot confirm BMW compatibility.");
    line("Press Enter to exit. ",answer,sizeof answer);
    return strcmp(run,"OK") || strcmp(cleanup,"OK") ? 1:0;
}
