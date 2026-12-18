/* EvoBench | no protocol or network client, no vehicle writes. */
#ifdef EVO_CROSS
#include "winlite.h"
#else
#ifndef UNICODE
#define UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <commdlg.h>
#include <cfgmgr32.h>
#include <shellapi.h>
#include <bcrypt.h>
#endif
#include "bench.h"
#include "qr.h"
#include "releases.h"

_Static_assert(sizeof(wchar_t)==2 && sizeof(void*)==8,"Build for 64-bit Windows.");
enum { OVERVIEW, DESKTOP, CAR };
enum { FIRST=101, SECOND, THIRD, SAVE, VERSION, INSPECT, SOURCES,
       REFRESH, SELECT_DHU, ROTARY, TOUCH, HELP, APPHELP, LAST };
enum { WIDTH=910, HEIGHT=600, PATH_CAP=260 };
static const wchar_t title[]=L"EvoBench  |  NBT Evo ID4";
static HINSTANCE instance;
static HWND window,control[LAST];
static HANDLE process;
static int page,checked;
static Unit unit=UNIT_D15252I;
static Binary binary;
static USB usb;
static Lab lab;
static wchar_t dhu[PATH_CAP];
static HFONT body, small, bold, heading, big;
static const COLORREF ink=RGB(22,37,56), note=RGB(68,88,109),
    accent=RGB(0,104,103), paper=RGB(243,246,249), white=RGB(255,255,255),
    line=RGB(210,219,228), muted=RGB(181,202,213);

static void alert(const wchar_t *message) {
    MessageBoxW(window,message,title,MB_OK|MB_ICONWARNING);
}
static void link_to(const wchar_t *url) {
    if ((intptr_t)ShellExecuteW(window,L"open",url,NULL,NULL,SW_SHOWNORMAL)<=32)
        alert(L"Could not open the default browser. See the links in README.md.");
}
static void refresh_screen(void) {
    InvalidateRect(window,NULL,FALSE);
}

/* Only paths selected locally by the user, or the usual per-user SDK path.
   Reject network roots and leaf reparse points. Do not search PATH. */
static int local_drive(const wchar_t *path) {
    if (!local_file(path)) return 0;
    wchar_t root[]={path[0],L':',L'\\',0};
    UINT kind=GetDriveTypeW(root);
    return kind==DRIVE_FIXED || kind==DRIVE_REMOVABLE;
}
static int regular_file(const wchar_t *path) {
    if (!local_drive(path)) return 0;
    DWORD flags=GetFileAttributesW(path);
    return flags!=INVALID_FILE_ATTRIBUTES && !(flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
static int choose(wchar_t *path,int save,int sdk) {
    OPENFILENAMEW box={0};
    box.lStructSize=sizeof(box);
    box.hwndOwner=window;
    box.lpstrFile=path;
    box.nMaxFile=PATH_CAP;
    box.lpstrTitle=save ? L"Save a new report" : sdk ?
        L"Select Google's SDK executable in extras\\google\\auto" : L"Check a file without running it";
    box.lpstrFilter=save ? L"Text report\0*.txt\0\0" : sdk ?
        L"Desktop Head Unit\0desktop-head-unit.exe\0\0" : L"All files\0*.*\0\0";
    box.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_EXPLORER|OFN_NODEREFERENCELINKS|OFN_HIDEREADONLY;
    if (save) box.lpstrDefExt=L"txt";
    else box.Flags|=OFN_FILEMUSTEXIST;
    BOOL ok=save ? GetSaveFileNameW(&box) : GetOpenFileNameW(&box);
    if (!ok && CommDlgExtendedError()) alert(L"Windows could not complete the file selection. Try a shorter local path.");
    return !!ok;
}
static void inspect_file(void) {
    wchar_t path[PATH_CAP]={0};
    static uint8_t bytes[4096];
    if (!choose(path,0,0)) return;
    checked=0;
    binary=BIN_UNKNOWN;
    refresh_screen();
    if (!regular_file(path)) { alert(L"Select a regular local file, not a shortcut or network location."); return; }
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if (h==INVALID_HANDLE_VALUE) { alert(L"Windows could not open this file for reading."); return; }
    DWORD n=0;
    BOOL ok=ReadFile(h,bytes,sizeof(bytes),&n,NULL);
    if (ok) binary=check_release(h,bytes,n,inspect(bytes,n));
    CloseHandle(h);
    if (!ok) { alert(L"Could not read the file header."); return; }
    checked=1;
    for (volatile size_t i=0;i<n;++i) bytes[i]=0;
    refresh_screen();
}
static void save_report(void) {
    wchar_t path[PATH_CAP]=L"EvoBench-report.txt";
    static wchar_t output[2048];
    if (!choose(path,1,0)) return;
    size_t n=0;
    while (path[n]) ++n;
    if (!local_drive(path) || n<5 || !same(path+n-4,L".txt")) {
        alert(L"Choose a new .txt file on a local drive."); return;
    }
    output[0]=0xfeff;
    if (!report(output+1,LEN(output)-1,unit,checked,binary,usb,lab)) {
        alert(L"The report could not be prepared."); return;
    }
    HANDLE h=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (h==INVALID_HANDLE_VALUE) { alert(L"Could not create the report. Use a new filename in a writable folder."); return; }
    n=1;
    while (output[n]) ++n;
    DWORD bytes=(DWORD)(n*sizeof(wchar_t)),written=0;
    BOOL ok=WriteFile(h,output,bytes,&written,NULL);
    if (!CloseHandle(h) || !ok || bytes!=written) alert(L"Report may be incomplete. Check available space and save under a new name.");
    else MessageBoxW(window,L"Report saved. It contains no raw input, filenames or USB serial numbers.",title,MB_ICONINFORMATION);
}

static void check_usb(void) {
    static wchar_t list[65536];
    ULONG status=CM_Get_Device_ID_ListW(L"USB",list,(ULONG)LEN(list),
            CM_GETIDLIST_FILTER_ENUMERATOR|CM_GETIDLIST_FILTER_PRESENT);
    usb=status==CR_SUCCESS ? detect_usb(list,LEN(list)) : USB_FAILED;
    for (volatile size_t i=0;i<LEN(list);++i) list[i]=0;
    refresh_screen();
}
static void default_sdk(void) {
    DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",dhu,PATH_CAP);
    if (!len || len>=PATH_CAP || !add(dhu,LEN(dhu),L"\\Android\\Sdk\\extras\\google\\auto\\desktop-head-unit.exe")
        || !regular_file(dhu)) dhu[0]=0;
}
static void pick_sdk(void) {
    wchar_t path[PATH_CAP]={0},folder[PATH_CAP],cmd[PATH_CAP+48];
    if (!choose(path,0,1)) return;
    if (!regular_file(path) || !command(path,1,cmd,LEN(cmd),folder,LEN(folder))) {
        alert(L"Select the Google SDK file extras\\google\\auto\\desktop-head-unit.exe on a local drive. No file was run.");
        return;
    }
    dhu[0]=0;
    add(dhu,LEN(dhu),path);
    refresh_screen();
}
static void buttons_enabled(void) {
    EnableWindow(control[ROTARY],process==NULL);
    EnableWindow(control[TOUCH],process==NULL);
    EnableWindow(control[SELECT_DHU],process==NULL);
}
static void poll_emulator(void) {
    if (!process) return;
    DWORD result=WaitForSingleObject(process,0),code=1;
    if (result==WAIT_TIMEOUT) return;
    lab=result==WAIT_OBJECT_0 && GetExitCodeProcess(process,&code) && !code ? LAB_DONE : LAB_ERROR;
    CloseHandle(process);
    process=NULL;
    KillTimer(window,1);
    buttons_enabled();
    check_usb();
}
static void launch(int rotary) {
    static wchar_t prompt[700],linebuf[PATH_CAP+48],folder[PATH_CAP];
    if (process) return;
    if (!dhu[0]) pick_sdk();
    if (!dhu[0]) return;
    if (!command(dhu,rotary,linebuf,LEN(linebuf),folder,LEN(folder)) || !regular_file(dhu)) {
        dhu[0]=0;
        refresh_screen();
        alert(L"Select the installed Desktop Head Unit in your Google Android SDK."); return;
    }
    prompt[0]=0;
    if (!add(prompt,LEN(prompt),L"Start this USB test on the laptop?\n\n")
        || !add(prompt,LEN(prompt),linebuf)
        || !add(prompt,LEN(prompt),L"\n\nUse only your trusted Google SDK installation. This app does not verify its signature. Connect only the intended phone. The emulator targets the first compatible device.")) return;
    if (MessageBoxW(window,prompt,title,MB_YESNO|MB_DEFBUTTON2|MB_ICONINFORMATION)!=IDYES) return;
    STARTUPINFOW startInfo={0};
    PROCESS_INFORMATION child={0};
    startInfo.cb=sizeof(startInfo);
    if (!SetTimer(window,1,750,NULL)) { alert(L"Could not start the session monitor."); return; }
    if (!CreateProcessW(dhu,linebuf,NULL,NULL,FALSE,CREATE_NEW_CONSOLE,NULL,folder,&startInfo,&child)) {
        KillTimer(window,1);
        lab=LAB_ERROR;
        refresh_screen();
        alert(L"Windows could not start Google's Desktop Head Unit. Verify the installation in SDK Manager."); return;
    }
    CloseHandle(child.hThread);
    process=child.hProcess;
    lab=LAB_RUNNING;
    buttons_enabled();
    check_usb();
}

static void action(int id);
static LRESULT CALLBACK wnd_proc(HWND,UINT,WPARAM,LPARAM);

/* UI in logical pixels. Windows applies display scaling to the whole window. */
static void fill(HDC dc,int x,int y,int w,int h,COLORREF colour) {
    RECT r={x,y,x+w,y+h};
    HBRUSH b=CreateSolidBrush(colour);
    if (b) { FillRect(dc,&r,b); DeleteObject(b); }
}
static void label(HDC dc,HFONT font,COLORREF colour,int x,int y,int w,int h,const wchar_t *s) {
    RECT r={x,y,x+w,y+h};
    HGDIOBJ old=SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,colour);
    DrawTextW(dc,s,-1,&r,DT_NOPREFIX|DT_WORDBREAK);
    SelectObject(dc,old);
}
static void card(HDC dc,int y,int h) {
    fill(dc,232,y,648,h,line);
    fill(dc,233,y+1,646,h-2,white);
}
static void qr_code(HDC dc,int x,int y,int index) {
    const int step=3;
    HBRUSH black=CreateSolidBrush(0);
    fill(dc,x,y,45*step,45*step,white);
    for (int r=0;r<37;++r) for (int c=0;c<37;++c) {
        if (app_qr[index][r][c]=='1') {
            int a=x+(c+4)*step,b=y+(r+4)*step;
            RECT pixel={a,b,a+step,b+step};
            FillRect(dc,&pixel,black);
        }
    }
    DeleteObject(black);
}
static void paint(HDC dc) {
    fill(dc,0,0,WIDTH,HEIGHT,paper);
    fill(dc,0,0,202,HEIGHT,ink);
    fill(dc,22,32,8,29,RGB(62,214,189));
    label(dc,heading,white,40,28,156,40,L"EvoBench");
    label(dc,small,muted,22,73,170,22,L"NBT EVO   /   ID4");
    label(dc,bold,RGB(255,204,138),22,382,170,25,L"Use at your own risk");
    label(dc,small,muted,22,412,170,78,L"Keep ENET disconnected.\nNo vehicle connection.\nNo firmware writes.\nNo tested rollback.");
    label(dc,small,muted,22,551,170,22,L"1.1    /    WINDOWS x64");
    label(dc,small,accent,232,29,646,22,
          page==OVERVIEW ? L"01    /    COMPATIBILITY" : page==DESKTOP ? L"02    /    LAPTOP ONLY" : L"03    /    STOCK ID4");
    if (page==OVERVIEW) {
        label(dc,big,ink,232,52,644,45,L"Identify the head unit");
        card(dc,113,252);
        label(dc,bold,ink,254,133,604,25,L"Software version or map name");
        label(dc,body,note,254,161,604,24,L"Navigation  >  Options  >  Navigation system version");
        label(dc,small,note,254,229,604,20,L"Editable example from BMW service bulletin SI B65 25 15. No automatic vehicle scan.");
        fill(dc,254,261,600,1,line);
        label(dc,heading,accent,254,274,604,32,unit_names[unit]);
        label(dc,body,ink,254,308,602,49,unit_reasons[unit]);
        card(dc,379,124);
        label(dc,bold,ink,254,399,405,24,L"Check a local file");
        label(dc,body,note,254,433,600,56,checked ? binary_names[binary] :
              L"Check a file header. Files matching the size of a listed release also get a full SHA-256 check. Nothing is run or extracted.");
        fill(dc,232,515,435,72,RGB(255,239,220));
        fill(dc,232,515,4,72,RGB(173,72,20));
        label(dc,bold,RGB(135,50,8),247,519,408,22,L"Head unit installation blocked");
        label(dc,small,ink,247,543,408,42,preflight(unit,checked,binary));
    } else if (page==DESKTOP) {
        label(dc,big,ink,232,52,646,45,L"Test Android Auto over USB");
        card(dc,113,126);
        label(dc,bold,ink,254,132,438,26,usb_names[usb]);
        label(dc,body,note,254,175,600,56,usb_notes[usb]);
        card(dc,253,221);
        label(dc,bold,ink,254,272,412,25,L"Google Desktop Head Unit 2.x");
        label(dc,body,note,254,312,601,58,dhu[0] ?
            L"SDK executable located. Confirm the full path before starting. Use only one unlocked phone and a USB data cable." :
            L"In Android Studio, use SDK Manager > SDK Tools to install the Android Auto Desktop Head Unit Emulator. Then select its executable.");
        label(dc,body,accent,254,427,601,40,lab_names[lab]);
        label(dc,body,ink,232,493,643,28,L"Rotary keys     1 / 2  turn      Arrows  move      Enter  select      Backspace  back");
        label(dc,small,note,232,530,440,59,L"Projection appears on the laptop. Check the emulator window and phone to verify it. Windows may require WinUSB.");
    } else {
        label(dc,big,ink,232,52,645,45,L"Connect to an ID4 display");
        card(dc,113,166);
        label(dc,bold,ink,254,133,600,27,L"Full Android Auto  /  separate receiver");
        label(dc,body,note,254,167,600,99,
            L"Confirm an interface specifically for NBT Evo ID4 with the supplier. Check screen, audio, microphone, iDrive and reversing camera support.\n\nUse its data USB port, or pair by Bluetooth and keep Wi-Fi on for wireless projection. A wireless dongle alone needs an existing receiver.");
        card(dc,294,220);
        label(dc,bold,ink,254,312,612,27,L"BMW Apps  /  limited integration");
        label(dc,body,note,254,350,306,155,
            L"Look for ConnectedDrive > Connection Assistant. If available, try My BMW and AAIdrive. Connect the phone directly by USB and select Bluetooth Audio.\n\nThis can add music controls and other features. It cannot project Android Auto.");
        qr_code(dc,575,345,0);
        qr_code(dc,724,345,1);
        label(dc,small,ink,614,480,96,24,L"My BMW");
        label(dc,small,ink,761,480,98,24,L"AAIdrive");
        label(dc,small,note,232,536,420,48,L"Scan for Google Play. Phone, region and BMW Apps availability affect support. Complete setup while parked.");
    }
}
static void draw_button(DRAWITEMSTRUCT *item) {
    UINT id=item->CtlID;
    RECT r=item->rcItem;
    int nav=id>=FIRST && id<=THIRD;
    int selected=nav && id==(unsigned)(FIRST+page);
    int main_button=selected || id==ROTARY || id==SAVE || id==INSPECT;
    int down=item->itemState&ODS_SELECTED;
    int disabled=item->itemState&ODS_DISABLED;
    COLORREF bg=down ? RGB(45,77,94) : disabled ? paper : main_button ? accent :
                nav ? RGB(36,55,77) : RGB(225,237,240);
    COLORREF fg=disabled ? note : nav||main_button||down ? white : ink;
    fill(item->hDC,r.left,r.top,r.right-r.left,r.bottom-r.top,bg);
    wchar_t text[80];
    GetWindowTextW(item->hwndItem,text,(int)LEN(text));
    HGDIOBJ old=SelectObject(item->hDC,bold);
    SetTextColor(item->hDC,fg);
    SetBkMode(item->hDC,TRANSPARENT);
    DrawTextW(item->hDC,text,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    SelectObject(item->hDC,old);
    if (item->itemState&ODS_FOCUS) {
        r.left+=3; r.top+=3; r.right-=3; r.bottom-=3;
        DrawFocusRect(item->hDC,&r);
    }
}
static void go_to(int index) {
    page=index;
    for (int i=VERSION;i<LAST;++i) {
        int show=i<=SOURCES ? page==OVERVIEW : i<=HELP ? page==DESKTOP : page==CAR;
        ShowWindow(control[i],show ? SW_SHOW : SW_HIDE);
    }
    for (int i=FIRST;i<=THIRD;++i) InvalidateRect(control[i],NULL,TRUE);
    SetFocus(control[FIRST+page]);
    if (page==DESKTOP) { check_usb(); poll_emulator(); }
    refresh_screen();
}
static void action(int id) {
    switch (id) {
        case FIRST: case SECOND: case THIRD: go_to(id-FIRST); break;
        case SAVE: save_report(); break;
        case INSPECT: inspect_file(); break;
        case SOURCES: link_to(L"https://github.com/Pratik-Dagwale/nbt-evo-id4#evidence"); break;
        case REFRESH: check_usb(); poll_emulator(); break;
        case SELECT_DHU: pick_sdk(); break;
        case ROTARY: case TOUCH: launch(id==ROTARY); break;
        case HELP: link_to(L"https://developer.android.com/training/cars/testing/dhu"); break;
        case APPHELP: link_to(L"https://github.com/BimmerGestalt/AAIdrive#install"); break;
    }
}

static LRESULT CALLBACK wnd_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc=BeginPaint(w,&ps);
            paint(dc);
            EndPaint(w,&ps);
            return 0;
        }
        case WM_DRAWITEM:
            if (lp && wp>=FIRST && wp<LAST) { draw_button((DRAWITEMSTRUCT*)lp); return TRUE; }
            break;
        case WM_COMMAND: {
            int id=LOWORD(wp);
            if (id==VERSION && HIWORD(wp)==EN_CHANGE && control[VERSION]) {
                wchar_t input[256];
                if (!GetWindowTextW(control[VERSION],input,(int)LEN(input))) input[0]=0;
                unit=identify(input);
                refresh_screen();
            } else if (HIWORD(wp)==BN_CLICKED && id>=FIRST && id<LAST && lp) action(id);
            return 0;
        }
        case WM_TIMER:
            if (wp==1) poll_emulator();
            return 0;
        case WM_DESTROY:
            if (process) { KillTimer(w,1); CloseHandle(process); }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
static HFONT font(int size,int weight) {
    return CreateFontW(-size,0,0,0,weight,0,0,0,1,0,0,5,0,L"Segoe UI");
}
static int widget(int id,int x,int y,int w,int h,const wchar_t *text) {
    int edit=id==VERSION;
    DWORD flags=WS_CHILD|WS_TABSTOP|(edit?ES_AUTOHSCROLL:BS_OWNERDRAW);
    HWND c=CreateWindowExW(edit ? WS_EX_CLIENTEDGE : 0,edit ? L"EDIT" : L"BUTTON",
        text,flags,x,y,w,h,window,(HMENU)(intptr_t)id,instance,NULL);
    if (!c) return 0;
    control[id]=c;
    SendMessageW(c,WM_SETFONT,(WPARAM)(edit ? bold : body),FALSE);
    if (edit) SendMessageW(c,EM_SETLIMITTEXT,255,0);
    if (id<VERSION) ShowWindow(c,SW_SHOW);
    return 1;
}
static int run_app(void) {
    instance=GetModuleHandleW(NULL);
    WNDCLASSW cls={0};
    cls.hInstance=instance;
    cls.lpszClassName=L"EvoBenchMainWindow";
    cls.lpfnWndProc=wnd_proc;
    cls.hCursor=LoadCursorW(NULL,IDC_ARROW);
    if (!RegisterClassW(&cls)) return 1;
    RECT bounds={0,0,WIDTH,HEIGHT};
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    if (!AdjustWindowRect(&bounds,style,FALSE)) return 1;
    window=CreateWindowExW(0,cls.lpszClassName,title,style,CW_USEDEFAULT,CW_USEDEFAULT,
        bounds.right-bounds.left,bounds.bottom-bounds.top,NULL,NULL,instance,NULL);
    if (!window) return 1;
    body=font(16,400); small=font(14,400); bold=font(16,600);
    heading=font(24,600); big=font(32,600);
    if (!body||!small||!bold||!heading||!big) return 1;
    if (!widget(FIRST,18,133,166,44,L"Head unit")
      || !widget(SECOND,18,187,166,44,L"USB test")
      || !widget(THIRD,18,241,166,44,L"ID4 options")
      || !widget(SAVE,18,494,166,40,L"Save report")
      || !widget(VERSION,254,191,602,30,L"NBTevo_D15252I")
      || !widget(INSPECT,686,392,170,35,L"Inspect file...")
      || !widget(SOURCES,686,527,194,39,L"Project sources")
      || !widget(REFRESH,691,127,165,36,L"Refresh USB")
      || !widget(SELECT_DHU,691,266,165,36,L"Locate SDK tool...")
      || !widget(ROTARY,254,371,188,40,L"Start rotary test")
      || !widget(TOUCH,456,371,188,40,L"Start touch test")
      || !widget(HELP,686,527,194,39,L"Google setup guide")
      || !widget(APPHELP,686,527,194,39,L"AAIdrive guide")) return 1;
    default_sdk();
    go_to(OVERVIEW);
    ShowWindow(window,SW_SHOW);
    UpdateWindow(window);
    MSG msg;
    BOOL result;
    while ((result=GetMessageW(&msg,NULL,0,0))>0) {
        if (!IsDialogMessageW(window,&msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    DeleteObject(body); DeleteObject(small); DeleteObject(bold);
    DeleteObject(heading); DeleteObject(big);
    return result<0 ? 1 : 0;
}

#ifdef EVO_CROSS
void start(void) { ExitProcess((UINT)run_app()); }
#else
int WINAPI wWinMain(HINSTANCE h,HINSTANCE prev,wchar_t *cmd,int show) {
    (void)h; (void)prev; (void)cmd; (void)show;
    return run_app();
}
#endif
