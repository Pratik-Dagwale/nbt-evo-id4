#include "../src/bench.h"
#include <assert.h>

/* The Linux portable build uses Windows-size wchar_t. */
static int contains(const wchar_t *text,const wchar_t *part) {
    if (!part || !*part) return 0;
    for (; *text; ++text) {
        size_t i=0;
        while (part[i] && text[i]==part[i]) ++i;
        if (!part[i]) return 1;
    }
    return 0;
}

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
    assert(contains(preflight(UNIT_D15252I,0,BIN_JAY),L"NBTevo_D15252I"));
    assert(contains(preflight(UNIT_D15252I,1,BIN_JAY),L"Reject this original NBT release"));
    assert(contains(preflight(UNIT_EVO,1,BIN_VALINET),L"excludes NBT Evo"));
    assert(contains(preflight(UNIT_EVO,1,BIN_ELF_ARM),L"ARM alone"));
    assert(contains(preflight(UNIT_EVO,1,BIN_ELF_X86),L"Reject this x86"));
    assert(contains(preflight(UNIT_D15252I,1,BIN_UNVERIFIED),L"unopened"));
    assert(contains(preflight(UNIT_CONFLICT,1,BIN_JAY),L"conflicting"));
    assert(contains(preflight(UNIT_UNKNOWN,1,BIN_JAY),L"inconclusive"));
    assert(contains(preflight(UNIT_NBT,1,BIN_VALINET),L"outside this Evo project"));
    assert(contains(preflight(UNIT_OTHER,1,BIN_ELF_ARM),L"Neither"));
    assert(contains(preflight(UNIT_EVO,2,BIN_ARCHIVE),L"Invalid"));
    for(int u=0;u<=UNIT_CONFLICT;++u)
        for(int b=0;b<=BIN_UNVERIFIED;++b)
            for(int i=0;i<=USB_ACCESSORY;++i)
                for(int l=0;l<=LAB_ERROR;++l)
                    for(int checked=0;checked<=1;++checked) {
                        assert(report(buffer,LEN(buffer),(Unit)u,checked,(Binary)b,(USB)i,(Lab)l));
                        assert(contains(buffer,L"Use at your own risk. Keep ENET disconnected."));
                        assert(contains(buffer,L"Head unit installation blocked"));
                        assert(contains(buffer,preflight((Unit)u,checked,(Binary)b)));
                        assert(contains(buffer,L"no vehicle installer or tested rollback"));
                        assert(contains(buffer,L"No file inspected")==!checked);
                    }
    assert(!report(NULL,1,UNIT_EVO,1,BIN_PE,USB_GOOGLE,LAB_DONE));
    assert(!report(buffer,LEN(buffer),UNIT_EVO,-1,BIN_PE,USB_GOOGLE,LAB_DONE));
    assert(!report(buffer,20,UNIT_D15252I,0,BIN_UNKNOWN,USB_NONE,LAB_IDLE) && !buffer[0]);
    assert(!report(buffer,200,(Unit)-1,0,BIN_UNKNOWN,USB_NONE,LAB_IDLE));
    assert(LEN(usb_notes)==LEN(usb_names));
    return 0;
}
