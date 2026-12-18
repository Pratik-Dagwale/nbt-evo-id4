#ifndef EVOBENCH_EVIDENCE_H
#define EVOBENCH_EVIDENCE_H

#include <stddef.h>
#include <stdint.h>

/* Identification hints, never an installation or compatibility decision. */
typedef enum {
    UNIT_UNKNOWN, UNIT_D15252I, UNIT_EVO, UNIT_NBT, UNIT_OTHER, UNIT_CONFLICT
} Unit;

typedef enum {
    BIN_UNKNOWN, BIN_ELF_X86, BIN_ELF_ARM, BIN_ELF_OTHER, BIN_PE, BIN_ARCHIVE,
    BIN_JAY, BIN_VALINET, BIN_UNVERIFIED
} Binary;

static wchar_t ev_upper(wchar_t c) {
    return c >= L'a' && c <= L'z' ? (wchar_t)(c - L'a' + L'A') : c;
}

static int ev_digit(wchar_t c) {
    return c >= L'0' && c <= L'9';
}

static int ev_letter(wchar_t c) {
    return ev_upper(c) >= L'A' && ev_upper(c) <= L'Z';
}

/* Keep model suffixes attached. In particular HU_NBT2 must never match HU_NBT. */
static int ev_token_char(wchar_t c) {
    return ev_letter(c) || ev_digit(c) || c == L'_' || c == L'-' || c > 127;
}

static int ev_equals(const wchar_t *s, size_t n, const char *upper) {
    size_t i = 0;
    while (i < n && upper[i] && ev_upper(s[i]) == (wchar_t)upper[i]) ++i;
    return i == n && !upper[i];
}

/* BMW software examples include NBTevo_E17054A and NBT_I14472A. */
static int ev_build(const wchar_t *s, size_t n) {
    if ((n != 6 && n != 7) || !ev_letter(s[0])) return 0;
    for (size_t i = 1; i <= 5; ++i)
        if (!ev_digit(s[i])) return 0;
    return n == 6 || ev_letter(s[6]) || ev_digit(s[6]);
}

/* Input is a NUL-terminated version label or diagnostic excerpt.
   An isolated NEXT or EVO is a hint. In longer text, accept it only on a map
   line or to flag a possible contradiction with another identifier. */
static Unit identify(const wchar_t *text) {
    enum { EVO = 1, NBT = 2, OTHER = 4 };
    unsigned evidence = 0, hints = 0;
    int exact = 0, different_build = 0, map = 0, road = 0, entry = 0, nbt = 0;
    size_t count = 0;
    if (!text) return UNIT_UNKNOWN;
    while (*text) {
        if (!ev_token_char(*text)) {
            if (*text == L'\n' || *text == L'\r') map = road = entry = nbt = 0;
            ++text;
            continue;
        }
        const wchar_t *s = text++;
        while (ev_token_char(*text)) ++text;
        const size_t len = (size_t)(text - s);
        ++count;
#define EV_IS(name) ev_equals(s, len, name)
        if (EV_IS("NBTEVO_D15252I")) {
            exact = 1;
            evidence |= EVO;
        } else if (len > 7 && ev_equals(s, 7, "NBTEVO_") && ev_build(s + 7, len - 7)) {
            different_build = 1;
            evidence |= EVO;
        } else if (EV_IS("HU_NBT2") || EV_IS("HU-H2") || EV_IS("HU_NBTEVO")
                   || EV_IS("NBTEVO") || EV_IS("NBT_EVO") || EV_IS("NBT-EVO")) {
            evidence |= EVO;
        } else if (EV_IS("HU_NBT") || EV_IS("HU-H")
                   || (len > 4 && ev_equals(s, 4, "NBT_") && ev_build(s + 4, len - 4))) {
            evidence |= NBT;
        } else if (EV_IS("EVO")) {
            if (entry) evidence |= OTHER;
            else if (map || nbt) evidence |= EVO;
            else hints |= EVO;
        } else if (EV_IS("NEXT")) {
            if (map) evidence |= NBT;
            else hints |= NBT;
        } else if (EV_IS("ENTRYEVO") || EV_IS("ENTRY_EVO") || EV_IS("ENTRY-EVO")
                   || EV_IS("ENTRYNAV") || EV_IS("ENTRYNAV2") || EV_IS("HU_ENTRYNAV")
                   || EV_IS("HU_ENTRYNAV2") || EV_IS("HU_ENTRY") || EV_IS("HU-B2")
                   || EV_IS("HU_CIC") || EV_IS("CIC") || EV_IS("HU_MGU") || EV_IS("MGU")
                   || (map && (EV_IS("PREMIUM") || EV_IS("ROUTE") || EV_IS("MOVE")
                               || EV_IS("WAY") || EV_IS("LIVE") || EV_IS("MOTION")))) {
            evidence |= OTHER;
        }
        if (EV_IS("ROADMAP") || (road && EV_IS("MAP"))) map = 1;
        road = EV_IS("ROAD");
        nbt = EV_IS("NBT");
        entry = EV_IS("ENTRY");
#undef EV_IS
    }
    if (evidence || count == 1 || hints == (NBT | EVO)) evidence |= hints;
    if (!evidence) return UNIT_UNKNOWN;
    if ((evidence & (evidence - 1)) || (exact && different_build)) return UNIT_CONFLICT;
    if (evidence == OTHER) return UNIT_OTHER;
    if (evidence == NBT) return UNIT_NBT;
    return exact ? UNIT_D15252I : UNIT_EVO;
}

static uint16_t ev_u16(const uint8_t *p, int big) {
    return (uint16_t)((unsigned)p[big ? 0 : 1] << 8 | p[big ? 1 : 0]);
}

static uint32_t ev_u32(const uint8_t *p, int big) {
    return ((uint32_t)ev_u16(p + (big ? 0 : 2), big) << 16)
           | ev_u16(p + (big ? 2 : 0), big);
}

/* Only the first 4 KiB of a local file are available. A recognised header
   says nothing about the file body, target OS, signatures or trustworthiness. */
static Binary inspect(const uint8_t *buf, size_t n) {
    if (!buf || n < 4) return BIN_UNKNOWN;
    if (n > 4096) n = 4096;
    if (buf[0] == 0x7f && buf[1] == 'E' && buf[2] == 'L' && buf[3] == 'F') {
        if (n < 52 || (buf[4] != 1 && buf[4] != 2) ||
            (buf[5] != 1 && buf[5] != 2) || buf[6] != 1) return BIN_UNKNOWN;
        const int wide = buf[4] == 2, big = buf[5] == 2;
        const unsigned size = wide ? 64 : 52;
        if (n < size || ev_u16(buf + (wide ? 52 : 40), big) != size ||
            ev_u32(buf + 20, big) != 1) return BIN_UNKNOWN;
        const unsigned type = ev_u16(buf + 16, big), machine = ev_u16(buf + 18, big);
        if (!machine || type < 1 || type > 3) return BIN_UNKNOWN;
        if (wide && (machine == 3 || machine == 40)) return BIN_UNKNOWN;
        if (wide || big) return BIN_ELF_OTHER;
        if (machine == 3) return BIN_ELF_X86;
        if (machine == 40) return BIN_ELF_ARM;
        return BIN_ELF_OTHER;
    }
    if (buf[0] == 'M' && buf[1] == 'Z' && n >= 64) {
        const uint32_t off = ev_u32(buf + 60, 0);
        if (off < 64 || off > n - 26) return BIN_UNKNOWN;
        const uint8_t *pe = buf + off;
        const unsigned sections = ev_u16(pe + 6, 0), opt = ev_u16(pe + 20, 0);
        const unsigned magic = ev_u16(pe + 24, 0);
        if (ev_u32(pe, 0) != 0x4550 || !ev_u16(pe + 4, 0) || !sections ||
            sections > 96 || !(ev_u16(pe + 22, 0) & 2) || opt > n - off - 24)
            return BIN_UNKNOWN;
        if ((magic == 0x10b && opt >= 96) || (magic == 0x20b && opt >= 112)) return BIN_PE;
    }
    if (buf[0] == 'P' && buf[1] == 'K') {
        if (buf[2] == 3 && buf[3] == 4 && n >= 30) {
            const unsigned name = ev_u16(buf + 26, 0), extra = ev_u16(buf + 28, 0);
            if (ev_u16(buf + 4, 0) && name && name + extra <= n - 30) return BIN_ARCHIVE;
        }
        if (buf[2] == 5 && buf[3] == 6 && n >= 22 && ev_u16(buf + 20, 0) <= n - 22) {
            /* An end-of-central-directory record at offset zero is an empty ZIP. */
            for (size_t i = 4; i < 20; ++i) if (buf[i]) return BIN_UNKNOWN;
            return BIN_ARCHIVE;
        }
    }
    return BIN_UNKNOWN;
}

#endif
