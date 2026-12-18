/* Minimal x64 Windows ABI for the optional cross build. The normal Windows
   build uses the actual platform headers. No 32-bit or ANSI build is supported. */
#ifndef EVO_WINLITE_H
#define EVO_WINLITE_H
#include <stdint.h>
#include <stddef.h>
typedef void *HANDLE, *HWND, *HDC, *HINSTANCE, *HBRUSH, *HGDIOBJ, *HFONT, *HMENU;
typedef uint32_t DWORD, UINT, COLORREF, ULONG;
typedef uint16_t WORD;
typedef int32_t BOOL;
typedef uintptr_t WPARAM, UINT_PTR;
typedef intptr_t LPARAM, LRESULT;
typedef struct { int32_t left,top,right,bottom; } RECT;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; int32_t x,y; DWORD reserved; } MSG;
typedef struct { HDC hdc; BOOL erase; RECT paint; BOOL restore,update; uint8_t data[32]; } PAINTSTRUCT;
typedef struct {
    UINT style;
    LRESULT (*lpfnWndProc)(HWND,UINT,WPARAM,LPARAM);
    int cbClsExtra,cbWndExtra;
    HINSTANCE hInstance;
    void *hIcon,*hCursor;
    HBRUSH hbrBackground;
    const wchar_t *lpszMenuName,*lpszClassName;
} WNDCLASSW;
typedef struct {
    DWORD lStructSize;
    HWND hwndOwner;
    HINSTANCE hInstance;
    const wchar_t *lpstrFilter;
    wchar_t *custom;
    DWORD customSize,index;
    wchar_t *lpstrFile;
    DWORD nMaxFile;
    wchar_t *titleFile;
    DWORD titleSize;
    const wchar_t *lpstrInitialDir,*lpstrTitle;
    DWORD Flags;
    WORD offset,extension;
    const wchar_t *lpstrDefExt;
    LPARAM hookData;
    void *hook,*templateName,*reserved;
    DWORD flags,reservedFlags;
} OPENFILENAMEW;
typedef struct {
    DWORD cb;
    wchar_t *reserved,*desktop,*title;
    DWORD pos[8];
    WORD show,reservedSize;
    void *extra;
    HANDLE in,out,err;
} STARTUPINFOW;
typedef struct { HANDLE hProcess,hThread; DWORD pid,tid; } PROCESS_INFORMATION;
typedef struct { UINT CtlType,CtlID,itemID,itemAction,itemState; HWND hwndItem; HDC hDC; RECT rcItem; uintptr_t itemData; } DRAWITEMSTRUCT;
_Static_assert(sizeof(WNDCLASSW)==72 && sizeof(MSG)==48 && sizeof(PAINTSTRUCT)==72,"Win32 window ABI");
_Static_assert(sizeof(OPENFILENAMEW)==152 && sizeof(STARTUPINFOW)==104 && sizeof(DRAWITEMSTRUCT)==64,"Win32 dialog ABI");
typedef void *BCRYPT_ALG_HANDLE,*BCRYPT_HASH_HANDLE;
typedef union { int64_t QuadPart; } LARGE_INTEGER;
extern BOOL GetFileSizeEx(HANDLE,LARGE_INTEGER*);
extern int32_t BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE*,const wchar_t*,const wchar_t*,ULONG);
extern int32_t BCryptCreateHash(BCRYPT_ALG_HANDLE,BCRYPT_HASH_HANDLE*,uint8_t*,ULONG,uint8_t*,ULONG,ULONG);
extern int32_t BCryptHashData(BCRYPT_HASH_HANDLE,uint8_t*,ULONG,ULONG);
extern int32_t BCryptFinishHash(BCRYPT_HASH_HANDLE,uint8_t*,ULONG,ULONG);
extern int32_t BCryptDestroyHash(BCRYPT_HASH_HANDLE);
extern int32_t BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE,ULONG);
#define CALLBACK
#define WINAPI
#define RGB(r,g,b) ((uint32_t)((r)|((g)<<8)|((b)<<16)))
#define LOWORD(n) ((WORD)(n))
#define HIWORD(n) ((WORD)(((uintptr_t)(n))>>16))
#define TRUE 1
#define FALSE 0
#define WS_CAPTION 0xc00000
#define WS_SYSMENU 0x80000
#define WS_MINIMIZEBOX 0x20000
#define WS_CLIPCHILDREN 0x2000000
#define WS_CHILD 0x40000000
#define WS_TABSTOP 0x10000
#define WS_EX_CLIENTEDGE 0x200
#define ES_AUTOHSCROLL 0x80
#define BS_OWNERDRAW 11
#define ODS_FOCUS 16
#define ODS_SELECTED 1
#define ODS_DISABLED 4
#define CW_USEDEFAULT ((int)0x80000000)
#define SW_SHOW 5
#define SW_HIDE 0
#define SW_SHOWNORMAL 1
#define MB_OK 0
#define MB_ICONWARNING 48
#define MB_ICONINFORMATION 64
#define MB_YESNO 4
#define MB_DEFBUTTON2 256
#define IDYES 6
#define WM_DESTROY 2
#define WM_PAINT 15
#define WM_ERASEBKGND 20
#define WM_SETFONT 48
#define WM_DRAWITEM 43
#define WM_COMMAND 273
#define WM_TIMER 275
#define EM_SETLIMITTEXT 197
#define EN_CHANGE 0x0300
#define BN_CLICKED 0
#define IDC_ARROW ((wchar_t*)32512)
#define DT_CENTER 1
#define DT_VCENTER 4
#define DT_WORDBREAK 16
#define DT_SINGLELINE 32
#define DT_NOPREFIX 2048
#define TRANSPARENT 1
#define OFN_FILEMUSTEXIST 0x1000
#define OFN_PATHMUSTEXIST 0x800
#define OFN_NOCHANGEDIR 8
#define OFN_HIDEREADONLY 4
#define OFN_EXPLORER 0x80000
#define OFN_NODEREFERENCELINKS 0x100000
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000
#define FILE_SHARE_READ 1
#define OPEN_EXISTING 3
#define CREATE_NEW 1
#define FILE_ATTRIBUTE_NORMAL 128
#define FILE_ATTRIBUTE_DIRECTORY 16
#define FILE_ATTRIBUTE_REPARSE_POINT 1024
#define INVALID_FILE_ATTRIBUTES 0xffffffffu
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define DRIVE_FIXED 3
#define DRIVE_REMOVABLE 2
#define CREATE_NEW_CONSOLE 0x10
#define WAIT_TIMEOUT 258
#define WAIT_OBJECT_0 0
#define CM_GETIDLIST_FILTER_ENUMERATOR 1
#define CM_GETIDLIST_FILTER_PRESENT 0x100
#define CR_SUCCESS 0
extern HINSTANCE GetModuleHandleW(const wchar_t *);
extern _Noreturn void ExitProcess(UINT);
extern HANDLE CreateFileW(const wchar_t*,DWORD,DWORD,void*,DWORD,DWORD,HANDLE);
extern BOOL ReadFile(HANDLE,void*,DWORD,DWORD*,void*);
extern BOOL WriteFile(HANDLE,const void*,DWORD,DWORD*,void*);
extern BOOL CloseHandle(HANDLE);
extern DWORD GetFileAttributesW(const wchar_t*);
extern UINT GetDriveTypeW(const wchar_t*);
extern BOOL CreateProcessW(const wchar_t*,wchar_t*,void*,void*,BOOL,DWORD,void*,const wchar_t*,STARTUPINFOW*,PROCESS_INFORMATION*);
extern DWORD WaitForSingleObject(HANDLE,DWORD);
extern BOOL GetExitCodeProcess(HANDLE,DWORD*);
extern DWORD GetEnvironmentVariableW(const wchar_t*,wchar_t*,DWORD);
extern WORD RegisterClassW(const WNDCLASSW*);
extern HWND CreateWindowExW(DWORD,const wchar_t*,const wchar_t*,DWORD,int,int,int,int,HWND,HMENU,HINSTANCE,void*);
extern BOOL AdjustWindowRect(RECT*,DWORD,BOOL);
extern void *LoadCursorW(HINSTANCE,const wchar_t*);
extern BOOL ShowWindow(HWND,int);
extern BOOL UpdateWindow(HWND);
extern BOOL InvalidateRect(HWND,const RECT*,BOOL);
extern BOOL EnableWindow(HWND,BOOL);
extern HWND SetFocus(HWND);
extern int GetWindowTextW(HWND,wchar_t*,int);
extern BOOL GetMessageW(MSG*,HWND,UINT,UINT);
extern BOOL TranslateMessage(const MSG*);
extern LRESULT DispatchMessageW(const MSG*);
extern BOOL IsDialogMessageW(HWND,MSG*);
extern LRESULT SendMessageW(HWND,UINT,WPARAM,LPARAM);
extern LRESULT DefWindowProcW(HWND,UINT,WPARAM,LPARAM);
extern void PostQuitMessage(int);
extern UINT_PTR SetTimer(HWND,UINT_PTR,UINT,void*);
extern BOOL KillTimer(HWND,UINT_PTR);
extern int MessageBoxW(HWND,const wchar_t*,const wchar_t*,UINT);
extern HDC BeginPaint(HWND,PAINTSTRUCT*);
extern BOOL EndPaint(HWND,const PAINTSTRUCT*);
extern int FillRect(HDC,const RECT*,HBRUSH);
extern BOOL DrawFocusRect(HDC,const RECT*);
extern int DrawTextW(HDC,const wchar_t*,int,RECT*,UINT);
extern HFONT CreateFontW(int,int,int,int,int,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,const wchar_t*);
extern HBRUSH CreateSolidBrush(COLORREF);
extern HGDIOBJ SelectObject(HDC,HGDIOBJ);
extern BOOL DeleteObject(HGDIOBJ);
extern COLORREF SetTextColor(HDC,COLORREF);
extern int SetBkMode(HDC,int);
extern BOOL GetOpenFileNameW(OPENFILENAMEW*);
extern BOOL GetSaveFileNameW(OPENFILENAMEW*);
extern DWORD CommDlgExtendedError(void);
extern ULONG CM_Get_Device_ID_ListW(const wchar_t*,wchar_t*,ULONG,ULONG);
extern HINSTANCE ShellExecuteW(HWND,const wchar_t*,const wchar_t*,const wchar_t*,const wchar_t*,int);
#endif
