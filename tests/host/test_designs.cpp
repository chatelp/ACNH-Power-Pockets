// Tests of the custom designs model (source/pp_designs.cpp). No third-party file: the
// reference design is built here, byte by byte, from the layout in pp_designs.h.
#include "../../source/pp_designs.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <cstring>
#include <vector>

using namespace pp;

static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void putName(uint8_t* d, uint32_t off, const char16_t* s, int maxChars) {
    for (int i = 0; i < maxChars; i++) { d[off + 2 * i] = 0; d[off + 2 * i + 1] = 0; }
    for (int i = 0; s[i] && i < maxChars; i++) { d[off + 2 * i] = (uint8_t)s[i]; d[off + 2 * i + 1] = (uint8_t)(s[i] >> 8); }
}
// A 680-byte design as ACPatterns writes one: "Star", made by "Ana" of "Kiwi", two colours,
// a red square on transparency, usage word 0xDD0F (unknown to the game, fixed on import).
static std::vector<uint8_t> sample() {
    std::vector<uint8_t> d(DESIGN_SIZE, 0);
    d[4] = 9;
    putName(d.data(), DESIGN_NAME_OFF, u"Star", 20);
    d[0x38] = 0xFF; d[0x39] = 0xFF; d[0x3A] = 0xFF; d[0x3B] = 0xFF;
    putName(d.data(), 0x3C, u"Kiwi", 10);
    d[0x54] = 0xFF; d[0x55] = 0xFF; d[0x56] = 0xFF; d[0x57] = 0xFF;
    putName(d.data(), 0x58, u"Ana", 10);
    d[0x70] = 0x0F; d[0x71] = 0xDD;
    const uint8_t pal[6] = { 0xFF, 0x00, 0x00, 0x00, 0x80, 0xFF };
    memcpy(d.data() + DESIGN_PALETTE_OFF, pal, 6);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) designSetPixel(d.data(), x, y, (x >= 8 && x < 24 && y >= 8 && y < 24) ? 0 : DESIGN_CLEAR);
    designSetPixel(d.data(), 1, 0, 1);
    return d;
}

static void testRead() {
    std::vector<uint8_t> d = sample();
    CHECK(designName(d.data()) == "Star" && designAuthor(d.data()) == "Ana" && designIsland(d.data()) == "Kiwi");
    CHECK(designPixel(d.data(), 0, 0) == DESIGN_CLEAR && designPixel(d.data(), 1, 0) == 1 && designPixel(d.data(), 8, 8) == 0);
    CHECK(d[DESIGN_PIXELS_OFF] == 0x1F);                          // pixel 0 in the low nibble, pixel 1 in the high one
    CHECK(designColor(d.data(), 0) == 0xFF0000 && designColor(d.data(), 1) == 0x0080FF && designColor(d.data(), 15) == 0);
    CHECK(designHasClear(d.data()) && !designBlank(d.data()));
    uint8_t rgba[32 * 32 * 4];
    designRgba(d.data(), rgba);
    CHECK(rgba[3] == 0 && rgba[4] == 0x00 && rgba[5] == 0x80 && rgba[6] == 0xFF && rgba[7] == 255);
    const uint8_t* c = rgba + (8 * 32 + 8) * 4;
    CHECK(c[0] == 0xFF && c[1] == 0 && c[2] == 0 && c[3] == 255);
    std::vector<uint8_t> z(DESIGN_SIZE, 0);
    CHECK(designBlank(z.data()) && designName(z.data()).empty());
    CHECK(designPixel(d.data(), -1, 0) == DESIGN_CLEAR && designPixel(d.data(), 32, 0) == DESIGN_CLEAR);
    // A name of 20 characters fills the field without a terminator.
    putName(d.data(), DESIGN_NAME_OFF, u"ABCDEFGHIJKLMNOPQRST", 20);
    CHECK(designName(d.data()) == "ABCDEFGHIJKLMNOPQRST" && d[DESIGN_NAME_OFF + 40] == 0xFF);   // stops before the island id
    putName(d.data(), DESIGN_NAME_OFF, u"\u00C9t\u00E9 \u2605", 20);
    CHECK(designName(d.data()) == "\xC3\x89t\xC3\xA9 \xE2\x98\x85");
}

static void testFiles() {
    std::vector<uint8_t> d = sample();
    CHECK(checkDesignFile(d.data(), d.size()) == DF_OK);
    CHECK(checkDesignFile(d.data(), 679) == DF_SIZE && checkDesignFile(d.data(), 620) == DF_SIZE && checkDesignFile(nullptr, 680) == DF_SIZE);
    std::vector<uint8_t> pro(DESIGN_PRO_SIZE, 0);
    CHECK(checkDesignFile(pro.data(), pro.size()) == DF_PRO);
    std::vector<uint8_t> bad = d;
    bad[DESIGN_NAME_OFF] = 0x00; bad[DESIGN_NAME_OFF + 1] = 0xDC;        // lone low surrogate
    CHECK(checkDesignFile(bad.data(), bad.size()) == DF_NAME);
    bad = d; bad[DESIGN_NAME_OFF] = 0x07; bad[DESIGN_NAME_OFF + 1] = 0;   // control character
    CHECK(checkDesignFile(bad.data(), bad.size()) == DF_NAME);

    normalizeDesign(d.data());
    CHECK(d[0x70] == 0x02 && d[0x71] == 0xEE && d[0x72] == 0 && d[0x73] == 0);    // transparency: 0xEE02
    std::vector<uint8_t> o = sample();
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) designSetPixel(o.data(), x, y, 1);
    o[DESIGN_TYPE_OFF] = 7;
    normalizeDesign(o.data());
    CHECK(o[0x70] == 0x00 && o[0x71] == 0xEE && o[DESIGN_TYPE_OFF] == 0);           // opaque: 0xEE00, plain design
    o[0x70] = 0x02;                                                                   // a known value stays as it is
    normalizeDesign(o.data());
    CHECK(o[0x70] == 0x02 && o[0x71] == 0xEE);

    const std::string b = base64Encode(d.data(), d.size());
    std::vector<uint8_t> back;
    CHECK(base64Decode(b, back) && back == d);
    CHECK(base64Decode("TWFu", back) && back.size() == 3 && back[0] == 'M' && back[2] == 'n');
    CHECK(base64Decode("TWE=", back) && back.size() == 2 && base64Decode("TQ==\r\n", back) && back.size() == 1);
    CHECK(!base64Decode("TW!u", back) && back.empty() && !base64Decode("T", back));
    CHECK(base64Encode((const uint8_t*)"Ma", 2) == "TWE=");

    CHECK(designFileName("Star") == "Star.acnh" && designFileName("a/b:c*?") == "abc.acnh");
    CHECK(designFileName(" .. ") == "design.acnh" && designFileName("") == "design.acnh" && designFileName("Flag.") == "Flag.acnh");
}

static void testOwner() {
    std::vector<uint8_t> personal(0x74A40, 0);
    for (int i = 0; i < 24; i++) { personal[PERSONAL_ID_OFF_30 + i] = (uint8_t)(0x10 + i); personal[PERSONAL_ID_OFF_30 + 0x1C + i] = (uint8_t)(0x40 + i); }
    DesignOwner o = ownerFromPersonal(personal.data(), personal.size());
    CHECK(o.valid && o.town[0] == 0x10 && o.player[23] == 0x40 + 23);
    CHECK(!ownerFromPersonal(personal.data(), 0xC000).valid && !ownerFromPersonal(nullptr, 0).valid);
    std::vector<uint8_t> zero(0x74A40, 0);
    CHECK(!ownerFromPersonal(zero.data(), zero.size()).valid);
    std::vector<uint8_t> d = sample();
    CHECK(!sameOwner(d.data(), o));
    setDesignOwner(d.data(), o);
    CHECK(sameOwner(d.data(), o) && d[0x38] == 0x10 && d[0x54] == 0x40 && d[0x6B] == 0x40 + 23);
    CHECK(d[0x50] == 0 && d[0x6C] == 0);                       // the bytes between and after are left alone
    CHECK(designName(d.data()) == "Star");
}

static void testPending() {
    // A fake main.dat region: 100 designs, the flag, the 100 "edited" bytes.
    std::vector<uint8_t> slots((size_t)DESIGN_SLOTS * DESIGN_SIZE, 0x11), flag(DESIGN_SIZE, 0x22), edited(DESIGN_SLOTS, 1);
    std::vector<uint8_t> slots0 = slots, flag0 = flag, edited0 = edited;
    Designs ds(slots.data(), flag.data(), edited.data());
    CHECK(ds.valid() && ds.block(DESIGN_FLAG) == flag.data() && ds.block(1) == slots.data() + DESIGN_SIZE && !ds.block(101) && !ds.block(-1));
    CHECK(!Designs().valid() && !Designs().block(0));
    DesignBase b;
    snapshotDesigns(b, ds);
    CHECK(b.valid && pendingDesigns(b, ds) == 0);
    DesignOwner o; o.valid = true; memset(o.town, 0xAA, 24); memset(o.player, 0xBB, 24);
    std::vector<uint8_t> d = sample();

    CHECK(placeDesign(ds, 7, d.data(), o));
    CHECK(pendingDesigns(b, ds) == 1 && designModified(b, ds, 7) && !designModified(b, ds, 6));
    // Only slot 7's 680 bytes and its "edited" byte changed.
    for (size_t i = 0; i < slots.size(); i++) if (i < 7 * DESIGN_SIZE || i >= 8 * DESIGN_SIZE) { if (slots[i] != slots0[i]) { CHECK(false); break; } }
    CHECK(flag == flag0 && edited[7] == 0 && edited[6] == 1 && edited[8] == 1);
    const uint8_t* s7 = ds.block(7);
    CHECK(designName(s7) == "Star" && sameOwner(s7, o) && s7[0x70] == 0x02 && s7[0x71] == 0xEE);

    CHECK(placeDesign(ds, DESIGN_FLAG, d.data(), o));
    CHECK(pendingDesigns(b, ds) == 2 && designModified(b, ds, DESIGN_FLAG) && designName(flag.data()) == "Star");
    CHECK(edited == std::vector<uint8_t>([&] { std::vector<uint8_t> e = edited0; e[7] = 0; return e; }()));   // the flag has no "edited" byte

    // The edited byte alone counts as a change, and reverts with the slot.
    revertDesign(b, ds, 7);
    CHECK(pendingDesigns(b, ds) == 1 && edited[7] == 1 && slots == slots0);
    edited[3] = 0;
    CHECK(designModified(b, ds, 3) && pendingDesigns(b, ds) == 2);
    discardDesigns(b, ds);
    CHECK(pendingDesigns(b, ds) == 0 && slots == slots0 && flag == flag0 && edited == edited0);

    // Refused: bad target, Pro size, no buffers. Nothing written.
    std::vector<uint8_t> bad = d; bad[DESIGN_NAME_OFF] = 7; bad[DESIGN_NAME_OFF + 1] = 0;
    CHECK(!placeDesign(ds, 101, d.data(), o) && !placeDesign(ds, -1, d.data(), o) && !placeDesign(ds, 0, bad.data(), o) && !placeDesign(Designs(), 0, d.data(), o));
    CHECK(pendingDesigns(b, ds) == 0);
    // An owner that couldn't be read leaves the file's own author.
    CHECK(placeDesign(ds, 0, d.data(), DesignOwner()) && designAuthor(ds.block(0)) == "Ana");
    // A new snapshot is the new base.
    snapshotDesigns(b, ds);
    CHECK(pendingDesigns(b, ds) == 0);
    DesignBase none; snapshotDesigns(none, Designs());
    CHECK(!none.valid && pendingDesigns(none, ds) == 0 && !baseDesign(none, 0));
}

static void testFolder() {
    char tmpl[] = "/tmp/pp_designs_XXXXXX";
    const char* root = mkdtemp(tmpl);
    CHECK(root != nullptr);
    if (!root) return;
    const std::string dir = std::string(root) + "/designs";
    CHECK(loadDesignFiles(dir).empty());                              // no folder yet
    std::vector<uint8_t> a = sample();
    CHECK(storeDesignFile(dir, a.data()) == "Star.acnh");             // makes the folder
    CHECK(storeDesignFile(dir, a.data()) == "Star.acnh");             // same bytes: same file
    std::vector<uint8_t> b = sample(); designSetPixel(b.data(), 0, 0, 1);
    CHECK(storeDesignFile(dir, b.data()) == "Star (2).acnh");         // same name, other design
    std::vector<uint8_t> bad(DESIGN_SIZE, 0);
    CHECK(storeDesignFile(dir, bad.data()).empty());                  // blank: not written
    FILE* f = fopen((dir + "/pro.nhpd").c_str(), "wb"); if (f) { fputs("x", f); fclose(f); }      // not listed
    f = fopen((dir + "/Short.NHD").c_str(), "wb"); if (f) { fputs("x", f); fclose(f); }           // listed, refused
    const std::vector<DesignFile> L = loadDesignFiles(dir);
    CHECK(L.size() == 3);
    if (L.size() == 3) {
        CHECK(L[0].file == "Short.NHD" && L[0].result == DF_SIZE);
        CHECK(L[1].file == "Star (2).acnh" && L[1].result == DF_OK && L[1].data == b);
        CHECK(L[2].file == "Star.acnh" && L[2].result == DF_OK && L[2].data == a);
    }
    std::string cmd = std::string("rm -rf '") + root + "'";
    CHECK(system(cmd.c_str()) == 0);
}

// Save layout 3.0.x, written out from NHSE (MainSaveOffsets30: LandMyDesign, PatternsPRO,
// PatternFlag): 100 normal designs, then 100 PRO designs, then the island flag. The flag at
// 0x22A298 (0x200 too early) put the first bytes of the flag over the last PRO design and left
// the flag's palette made of pixel bytes: the right shape, the wrong colours.
static void testLayout() {
    CHECK(DESIGNS_OFF_30 == 0x1E3958);
    CHECK(DESIGNS_PRO_OFF_30 == 0x1E3958 + 100 * 0x2A8);
    CHECK(DESIGN_FLAG_OFF_30 == 0x1F42F8 + 100 * 0x8A8 && DESIGN_FLAG_OFF_30 == 0x22A498);
    const uint32_t proEnd = DESIGNS_PRO_OFF_30 + DESIGN_SLOTS * DESIGN_PRO_SIZE;
    CHECK(DESIGNS_OFF_30 + DESIGN_SLOTS * DESIGN_SIZE <= DESIGNS_PRO_OFF_30);                  // My Designs: before the PRO ones
    CHECK(DESIGN_FLAG_OFF_30 >= proEnd || DESIGN_FLAG_OFF_30 + DESIGN_SIZE <= DESIGNS_PRO_OFF_30);   // the flag: in none of them
}

int main() {
    testLayout(); testRead(); testFiles(); testOwner(); testPending(); testFolder();
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
