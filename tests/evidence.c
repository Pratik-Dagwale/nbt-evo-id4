#include "../src/evidence.h"

#if !defined(__STDC_HOSTED__) || __STDC_HOSTED__
#define EV_TEST_HOSTED 1
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #x); abort(); } } while (0)
#else
#define EV_TEST_HOSTED 0
#define CHECK(x) do { if (!(x)) __builtin_trap(); } while (0)
#endif

static void labels(void) {
    static const struct { const wchar_t *input; Unit want; } cases[] = {
        { NULL, UNIT_UNKNOWN }, { L"", UNIT_UNKNOWN }, { L"   ", UNIT_UNKNOWN },
        { L"nbtevo_d15252i", UNIT_D15252I },
        { L"NBTevo_D15252I", UNIT_D15252I },
        { L"  Road Map AUSTRALIA EVO 2015-3+\r\nNBTevo_D15252I  ", UNIT_D15252I },
        { L"<name>HU_NBT2</name> NBTevo_D15252I", UNIT_D15252I },
        { L"NBTevo_D152521", UNIT_EVO }, /* digit 1 is not letter I */
        { L"NBTevo_D15252L", UNIT_EVO },
        { L"NBTevo_E17054A", UNIT_EVO }, { L"NBTevo_Y24073J", UNIT_EVO },
        { L"NBTevo_E15413", UNIT_EVO }, { L"NBT EVO ID4", UNIT_EVO },
        { L"Road Map EUROPE EAST EVO 2026-1", UNIT_EVO },
        { L" HU-H2 ", UNIT_EVO }, { L"evo", UNIT_EVO },
        { L"HU_NBT2", UNIT_EVO }, { L"hu_nbt", UNIT_NBT },
        { L"NEXT", UNIT_NBT }, { L"Road Map EUROPE EAST NEXT 2025", UNIT_NBT },
        { L"NBT_I14472A", UNIT_NBT },
        { L"HU_NBT\nNBTevo_D15252I", UNIT_CONFLICT },
        { L"NBTevo_D15252I, NBTevo_E15413", UNIT_CONFLICT },
        { L"Road Map AUSTRALIA NEXT\nHU_NBT2", UNIT_CONFLICT },
        { L"HU_NBT2 + HU_NBT", UNIT_CONFLICT },
        { L"HU_NBT2 NEXT", UNIT_CONFLICT }, { L"HU_NBT EVO", UNIT_CONFLICT },
        { L"NEXT\nEVO", UNIT_CONFLICT }, { L"NEXT\nNBTevo_D15252I", UNIT_CONFLICT },
        { L"HU_ENTRYNAV2, NBTevo_D15252I", UNIT_CONFLICT },
        { L"ENTRY EVO", UNIT_OTHER }, { L"EntryEvo", UNIT_OTHER },
        { L"HU_ENTRYNAV", UNIT_OTHER }, { L"HU_CIC", UNIT_OTHER },
        { L"Road Map AUSTRALIA WAY 2021", UNIT_OTHER },
        { L"ID4", UNIT_UNKNOWN }, { L"BMW 2015", UNIT_UNKNOWN },
        { L"See next step", UNIT_UNKNOWN }, { L"XNBTevo_D15252I", UNIT_UNKNOWN },
        { L"NBTevo_D15252I-extra", UNIT_UNKNOWN }, { L"HU_NBT21", UNIT_UNKNOWN },
        { L"NBTevo_D15252IX", UNIT_UNKNOWN }, { L"\u03a9HU_NBT", UNIT_UNKNOWN },
        { L"Road Map\nPress NEXT", UNIT_UNKNOWN }, { L"HU_NBT_2", UNIT_UNKNOWN },
        { L"NextGen EVOlution", UNIT_UNKNOWN }, { L"NBTevo_", UNIT_UNKNOWN }
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        CHECK(identify(cases[i].input) == cases[i].want);
}

static void prefixes(void) {
    uint8_t elf[64] = { 0x7f, 'E', 'L', 'F', 1, 1, 1,
                       [16] = 2, [18] = 3, [20] = 1, [40] = 52 };
    CHECK(inspect(NULL, 4096) == BIN_UNKNOWN);
    for (size_t n = 0; n < 52; ++n) CHECK(inspect(elf, n) == BIN_UNKNOWN);
    CHECK(inspect(elf, 52) == BIN_ELF_X86);
    elf[18] = 40;
    elf[16] = 3;
    CHECK(inspect(elf, 52) == BIN_ELF_ARM);
    elf[5] = 0;
    CHECK(inspect(elf, 52) == BIN_UNKNOWN);
    elf[5] = 1;
    elf[4] = 2;
    elf[52] = 64;
    CHECK(inspect(elf, 64) == BIN_UNKNOWN);
    elf[18] = 62;
    CHECK(inspect(elf, 63) == BIN_UNKNOWN);
    CHECK(inspect(elf, 64) == BIN_ELF_OTHER);
    elf[18] = 183;
    CHECK(inspect(elf, 64) == BIN_ELF_OTHER);
    elf[6] = 0;
    CHECK(inspect(elf, 64) == BIN_UNKNOWN);
    uint8_t be[52] = { 0x7f, 'E', 'L', 'F', 1, 2, 1,
                      [17] = 3, [19] = 40, [23] = 1, [41] = 52 };
    CHECK(inspect(be, sizeof be) == BIN_ELF_OTHER);
    uint8_t pe[280] = { 'M', 'Z', [60] = 128, [128] = 'P', 'E', [132] = 0x64, 0x86,
                        1, [148] = 112, [150] = 2, [152] = 0x0b, 2 };
    for (size_t n = 0; n < 264; ++n) CHECK(inspect(pe, n) == BIN_UNKNOWN);
    CHECK(inspect(pe, sizeof pe) == BIN_PE);
    pe[153] = 1;
    CHECK(inspect(pe, sizeof pe) == BIN_PE);
    pe[60] = pe[61] = pe[62] = pe[63] = 255;
    CHECK(inspect(pe, sizeof pe) == BIN_UNKNOWN);
    uint8_t zip[32] = { 'P', 'K', 3, 4, 20, [26] = 2, [30] = 'x', 'y' };
    for (size_t n = 0; n < 32; ++n) CHECK(inspect(zip, n) == BIN_UNKNOWN);
    CHECK(inspect(zip, sizeof zip) == BIN_ARCHIVE);
    zip[28] = 255;
    CHECK(inspect(zip, sizeof zip) == BIN_UNKNOWN);
    uint8_t empty[22] = { 'P', 'K', 5, 6 };
    CHECK(inspect(empty, sizeof empty) == BIN_ARCHIVE);
    CHECK(inspect(empty, sizeof empty - 1) == BIN_UNKNOWN);
    empty[10] = 2;
    CHECK(inspect(empty, sizeof empty) == BIN_UNKNOWN);
}

static uint32_t random_word(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

/* Deterministic synthetic input. Hosted tests allocate exactly n bytes to
   expose any prefix overread to AddressSanitizer, including truncated headers. */
static void exercise(void) {
    uint32_t state = 72335;
    static const uint8_t tags[][4] = {
        { 'M', 'Z', 0, 0 }, { 0x7f, 'E', 'L', 'F' }, { 'P', 'K', 3, 4 }, { 'P', 'K', 5, 6 }
    };
    for (unsigned i = 0; i < 12000; ++i) {
        size_t n = random_word(&state) % 4200;
#if EV_TEST_HOSTED
        uint8_t *data = malloc(n ? n : 1);
        CHECK(data);
#else
        uint8_t data[4200];
#endif
        for (size_t j = 0; j < n; ++j)
            data[j] = j < 4 ? tags[i % 4][j] : (uint8_t)(random_word(&state) >> 24);
        if (i % 4 == 0 && n >= 64) {
            data[61] = data[62] = data[63] = 0;
            data[60] = (uint8_t)(random_word(&state) >> 24);
        }
        Binary binary = inspect(data, n);
        CHECK((unsigned)binary <= BIN_ARCHIVE);
#if EV_TEST_HOSTED
        free(data);
#endif
        wchar_t label[100];
        static const wchar_t alphabet[] = L"NBTevo_D15252iHU- \r\n1234/\u03a9";
        n = random_word(&state) % 100;
        for (size_t j = 0; j < n; ++j)
            label[j] = alphabet[random_word(&state) % (sizeof alphabet / sizeof *alphabet - 1)];
        label[n] = 0;
        Unit unit = identify(label);
        CHECK((unsigned)unit <= UNIT_CONFLICT);
    }
}

#if defined(__linux__) && defined(__x86_64__)
__attribute__((sysv_abi))
#endif
int main(void) {
    labels();
    prefixes();
    exercise();
    return 0;
}
