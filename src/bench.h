#ifndef EVOBENCH_BENCH_H
#define EVOBENCH_BENCH_H
#include "evidence.h"

#define LEN(a) (sizeof(a) / sizeof((a)[0]))

/* Fixed labels also form an allowlist for reports. User input, paths,
   USB descriptors, test timestamps and device serials never enter a report. */
static const wchar_t *const unit_names[] = {
    L"No conclusive match", L"NBT Evo  /  NBTevo_D15252I", L"NBT Evo family",
    L"Original NBT indicated", L"Another head unit family", L"Conflicting identifiers"
};
static const wchar_t *const unit_reasons[] = {
    L"Use the software line or full map name. The ID4 menu and year alone do not identify the unit.",
    L"BMW lists this software with EVO maps. Both linked installers exclude Evo. No verified stock ID4 port was found for this build.",
    L"Both linked projects exclude NBT Evo. A family match alone cannot establish the exact generation or firmware.",
    L"Check for both NEXT maps and HU_NBT. The linked projects target that combination. This result cannot verify installation readiness.",
    L"The label indicates a different platform. Neither linked project supports this family.",
    L"Check the version screen again. Enter only the identifiers from one vehicle and one software version."
};
static const wchar_t *const binary_names[] = {
    L"Unrecognised or incomplete header.", L"32-bit x86 ELF. The original NBT target cannot run on Evo.",
    L"32-bit ARM ELF. CPU type alone cannot confirm compatibility.",
    L"Other ELF format. Firmware compatibility is unknown.",
    L"Windows PE file. Its embedded payload has not been checked.",
    L"ZIP archive. No matching release identified. Contents have not been extracted.",
    L"SHA-256 matches JayJay3071 v2026.12.14. Original NBT only. Do not install on NBT Evo.",
    L"SHA-256 matches valinet v2026.12.14.48-be19f03d. Original NBT only. Do not install on NBT Evo.",
    L"File size matches a listed release but the hash could not be verified. Leave this file unopened."
};

/* This check can explain a stop, never authorise a vehicle installation.
   Recompute after either input changes. Desktop results cannot override it. */
static const wchar_t *preflight(Unit unit, int checked, Binary bin) {
    if ((unsigned)unit>=LEN(unit_names) || (unsigned)bin>=LEN(binary_names) ||
        (checked!=0 && checked!=1))
        return L"Invalid check result. Recheck the software label and file.";
    if (unit==UNIT_CONFLICT) return L"Resolve conflicting unit labels before assessing a package.";
    if (unit==UNIT_UNKNOWN) return L"Check the exact software label. ID4 alone is inconclusive.";
    if (unit==UNIT_OTHER) return L"Neither linked installer supports this head unit family.";
    if (checked && bin==BIN_UNVERIFIED)
        return L"File verification failed. Leave this package unopened.";
    if (unit==UNIT_NBT)
        return L"Original NBT is outside this Evo project. A label cannot verify its configuration.";
    if (checked) {
        switch (bin) {
            case BIN_JAY: case BIN_VALINET:
                return L"Reject this original NBT release. It excludes NBT Evo.";
            case BIN_ELF_X86:
                return L"Reject this x86 binary. It cannot run on NBT Evo.";
            case BIN_ELF_ARM:
                return L"ARM alone cannot verify the operating system or display interfaces.";
            case BIN_PE: case BIN_ARCHIVE:
                return L"The package contents and intended head unit are unverified.";
            default:
                return L"No verified Evo receiver was identified in this file.";
        }
    }
    return unit==UNIT_D15252I ?
        L"No verified receiver or tested rollback for NBTevo_D15252I." :
        L"No verified receiver or tested rollback for this Evo build.";
}

typedef enum { USB_UNCHECKED, USB_FAILED, USB_NONE, USB_GOOGLE, USB_ACCESSORY } USB;
static const wchar_t *const usb_names[] = {
    L"USB check pending", L"Windows could not list USB devices",
    L"No Google or accessory ID seen", L"Google USB device detected",
    L"Android USB accessory mode detected"
};
static const wchar_t *const usb_notes[] = {
    L"Use a data cable to connect your unlocked phone directly to this computer.",
    L"Check Device Manager, reconnect the phone and refresh.",
    L"Other brands may appear only after the session starts. Try a data cable and check Device Manager if the session fails.",
    L"A Google vendor ID is only a hint. The phone screen and emulator confirm whether projection starts.",
    L"USB accessory mode is active on a device. Confirm the Android Auto screen in Google's desktop emulator."
};

typedef enum { LAB_IDLE, LAB_RUNNING, LAB_DONE, LAB_ERROR } Lab;
static const wchar_t *const lab_names[] = {
    L"No desktop session started", L"Desktop emulator is running",
    L"Desktop emulator closed normally", L"Desktop emulator failed to start or exited with an error"
};

static int same(const wchar_t *a, const wchar_t *b) {
    while (*a && ev_upper(*a) == ev_upper(*b)) { ++a; ++b; }
    return !*a && !*b;
}

static int add(wchar_t *dest, size_t cap, const wchar_t *s) {
    size_t n = 0, k = 0;
    while (n < cap && dest[n]) ++n;
    if (n >= cap) return 0;
    while (s[k]) {
        if (k >= cap-n-1) return 0;
        ++k;
    }
    for (size_t j = 0; j <= k; ++j) dest[n+j] = s[j];
    return 1;
}

/* Restrict the test launcher to an explicitly selected Google SDK layout.
   A path check isn't a signature check. The operator verifies provenance. */
static int local_file(const wchar_t *s) {
    if (!s || !ev_letter(*s) || s[1]!=L':' || s[2]!=L'\\' || !s[3]) return 0;
    for (size_t i=3, start=3; ; ++i) {
        wchar_t c=s[i];
        if (!c || c==L'\\') {
            if (i==start || s[i-1]==L'.' || s[i-1]==L' ') return 0;
            if (!c) return 1;
            start=i+1;
        } else if (c<32 || c==L'"' || c==L'/' || c==L':' || c==L'*' ||
                   c==L'?' || c==L'<' || c==L'>' || c==L'|') return 0;
    }
}

static int command(const wchar_t *path, int rotary, wchar_t *line, size_t max,
                   wchar_t *folder, size_t room) {
    static const wchar_t tail[]=L"\\extras\\google\\auto\\desktop-head-unit.exe";
    size_t n=0,last=0;
    if (!max || !room) return 0;
    line[0]=folder[0]=0;
    if (!local_file(path)) return 0;
    while (path[n]) { if (path[n]==L'\\') last=n; ++n; }
    if (n < LEN(tail)-1 || !same(path+n-(LEN(tail)-1),tail) || last>=room) return 0;
    if (!add(line,max,L"\"") || !add(line,max,path) ||
        !add(line,max,rotary ? L"\" --usb --input=rotary" : L"\" --usb --input=touch")) {
        line[0]=0;
        return 0;
    }
    for (size_t j=0;j<last;++j) folder[j]=path[j];
    folder[last]=0;
    return 1;
}

/* Read only VID/PID fields. USB serials are never displayed or persisted.
   2D02 and 2D03 are audio-only. Never claim the phone is projecting. */
static USB detect_usb(const wchar_t *list, size_t capacity) {
    size_t pos=0;
    USB result=USB_NONE;
    const wchar_t prefix[]=L"USB\\VID_18D1&PID_";
    if (!list) return USB_FAILED;
    while (pos<capacity) {
        size_t start=pos;
        while (pos<capacity && list[pos]) ++pos;
        if (pos==capacity) break;
        if (start==pos) return result;
        const wchar_t *p=list+start;
        size_t j=0;
        while (prefix[j] && ev_upper(p[j])==prefix[j]) ++j;
        if (!prefix[j] && pos-start>=j+4) {
            p+=j;
            int ok=(p[4]==L'\\' || p[4]==L'&' || !p[4]);
            for (unsigned i=0;i<4;++i)
                if (!ev_digit(p[i]) && !(ev_upper(p[i])>=L'A' && ev_upper(p[i])<=L'F')) ok=0;
            if (ok && result<USB_GOOGLE) result=USB_GOOGLE;
            if (ok && p[0]==L'2' && ev_upper(p[1])==L'D' && p[2]==L'0' &&
                (p[3]==L'0'||p[3]==L'1'||p[3]==L'4'||p[3]==L'5')) result=USB_ACCESSORY;
        }
        ++pos;
    }
    return USB_FAILED;
}

static int report(wchar_t *out, size_t cap, Unit unit, int checked, Binary bin, USB usb, Lab lab) {
    if (!out || !cap || (checked!=0 && checked!=1) ||
        (unsigned)unit>=LEN(unit_names) || (unsigned)bin>=LEN(binary_names)
        || (unsigned)usb>=LEN(usb_names) || (unsigned)lab>=LEN(lab_names)) return 0;
    *out=0;
    const wchar_t *parts[]={
        L"EvoBench 1.1   |   Windows USB test and head unit report\r\n\r\n",
        L"Use at your own risk. Keep ENET disconnected.\r\n",
        L"Head unit installation blocked\r\n",preflight(unit,checked,bin),
        L"\r\nThis tool provides no vehicle installer or tested rollback.\r\n\r\n",
        L"Version label (manual input)\r\n",unit_names[unit],L"\r\n",unit_reasons[unit],
        L"\r\n\r\nLocal file\r\n", checked ? binary_names[bin] : L"No file inspected",
        L"\r\n\r\nLast USB check\r\n",usb_names[usb],L"\r\n\r\nDesktop session\r\n",lab_names[lab],
        L"\r\n\r\nNeither USB detection nor emulator state confirms Android Auto projection.\r\n",
        L"No vehicle connection, coding or firmware installation was attempted.\r\n",
        L"Stock NBT Evo ID4 needs a compatible receiver for full projection.\r\n",
        L"Confirm the unit, screen and audio path with the retrofit supplier.\r\n",
        L"Wireless Android Auto requires Bluetooth pairing and Wi-Fi.\r\n",
        L"\r\nEvidence and limitations\r\nhttps://github.com/Pratik-Dagwale/nbt-evo-id4\r\n"
    };
    for (size_t i=0;i<LEN(parts);++i)
        if (!add(out,cap,parts[i])) { *out=0; return 0; }
    return 1;
}
#endif
