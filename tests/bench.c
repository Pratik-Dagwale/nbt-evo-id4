#include "../src/bench.h"
#include <assert.h>
int main(void) {
    static const wchar_t path[]=L"C:\\Android SDK\\extras\\google\\auto\\desktop-head-unit.exe";
    wchar_t buffer[2048],folder[261];
    assert(identify(L"nbtevo_d15252i")==UNIT_D15252I);
    assert(inspect(NULL,1)==BIN_UNKNOWN);
    assert(command(path,1,buffer,LEN(buffer),folder,LEN(folder)));
    assert(same(folder,L"C:\\Android SDK\\extras\\google\\auto"));
    assert(same(buffer,L"\"C:\\Android SDK\\extras\\google\\auto\\desktop-head-unit.exe\" --usb --input=rotary"));
    assert(command(path,0,buffer,LEN(buffer),folder,LEN(folder)));
    assert(same(buffer,L"\"C:\\Android SDK\\extras\\google\\auto\\desktop-head-unit.exe\" --usb --input=touch"));
    assert(!command(path,1,buffer,10,folder,LEN(folder)) && !buffer[0]);
    assert(!command(path,0,buffer,LEN(buffer),folder,4));
    assert(!command(L"C:\\Temp\\desktop-head-unit.exe",0,buffer,200,folder,260));
    const wchar_t *bad[]={NULL,L"",L"Z:",L"C:\\",L"c:foo",L".\\relative.exe",
        L"\\\\host\\file",L"C:\\path\\..\\file",L"C:\\test.exe:stream",L"C:\\x\".exe",L"C:\\\\abc",
        L"C:\\x\nz",L"C:\\x\\test.\\z",L"C:/test",L"C:\\file  ",L"C:\\te*t.exe"};
    for(size_t i=0;i<LEN(bad);++i) assert(!local_file(bad[i]));
    assert(local_file(L"C:\\folder with spaces\\report.txt"));
    assert(detect_usb(NULL,0)==USB_FAILED);
    assert(detect_usb(L"\0",2)==USB_NONE);
    const wchar_t devices[]=L"USB\\VID_18d1&PID_4ee1\\ABC\0USB\\VID_18D1&PID_2d01&MI_00\\123\0";
    assert(detect_usb(devices,LEN(devices))==USB_ACCESSORY);
    for(size_t i=0;i<LEN(devices);++i) assert(detect_usb(devices,i)==USB_FAILED);
#define TEST_USB(lit,want) assert(detect_usb(lit,LEN(lit))==(want))
    TEST_USB(L"USB\\VID_18D1&PID_2d00\0",USB_ACCESSORY);
    TEST_USB(L"USB\\VID_18D1&PID_2D04\0",USB_ACCESSORY);
    TEST_USB(L"USB\\VID_18D1&PID_2D05\0",USB_ACCESSORY);
    TEST_USB(L"USB\\VID_18D1&PID_2D02\0",USB_GOOGLE);
    TEST_USB(L"usb\\vid_18d1&pid_2d03\0",USB_GOOGLE);
    TEST_USB(L"USB\\VID_18D1&PID_2D005\0",USB_NONE);
    TEST_USB(L"USB\\VID_1234&PID_2D00\0",USB_NONE);
    TEST_USB(L"USB\\VID_18D1&PID_2DOO\0",USB_NONE);
    for(int u=0;u<=UNIT_CONFLICT;++u)
        for(int b=0;b<=BIN_UNVERIFIED;++b)
            for(int i=0;i<=USB_ACCESSORY;++i)
                for(int l=0;l<=LAB_ERROR;++l)
                    assert(report(buffer,LEN(buffer),(Unit)u,1,(Binary)b,(USB)i,(Lab)l));
    assert(!report(buffer,20,UNIT_D15252I,0,BIN_UNKNOWN,USB_NONE,LAB_IDLE) && !buffer[0]);
    assert(!report(buffer,200,(Unit)-1,0,BIN_UNKNOWN,USB_NONE,LAB_IDLE));
    assert(LEN(usb_notes)==LEN(usb_names));
    return 0;
}
