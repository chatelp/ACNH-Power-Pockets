// Visual + flow harness for the panel UI (source/pp_ui.cpp) on macOS / Linux.
// Renders the REAL UI with a software SDL renderer into 1280x720 BMP screenshots,
// driven by scripted button presses, against a FAKE engine (no save involved).
// Run through tests/host/ui_shots.sh.
#define STB_IMAGE_IMPLEMENTATION
#include "../../source/stb_image.h"
#include "../../source/pp_ui.h"
#include <switch.h>

#include <SDL2/SDL.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <deque>
#include <sys/stat.h>

using namespace pp;

static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static SDL_Surface* g_surf = nullptr;
static std::string g_out;
static int g_shot = 0;
static GameDate gd(int y, int mo, int d, int h) { GameDate g; g.year = y; g.month = mo; g.day = d; g.hour = h; g.valid = true; return g; }
static GameDate fakeNow = gd(2026, 11, 11, 14);          // Wednesday 11 Nov 2026, 2 PM
static int fakeWday = 3;

static void shot(const char* name) {
    char p[512];
    snprintf(p, sizeof p, "%s/%02d-%s.bmp", g_out.c_str(), ++g_shot, name);
    SDL_SaveBMP(g_surf, p);
    printf("  shot %s\n", p);
}
static void frame(Ui& ui, uint64_t down, uint64_t held) { ui.frame(down, held); SDL_Delay(1); }
static void press(Ui& ui, uint64_t b, int n = 1) { for (int i = 0; i < n; i++) { frame(ui, b, b); frame(ui, 0, 0); } }
static void idle(Ui& ui, int n = 3) { for (int i = 0; i < n; i++) frame(ui, 0, 0); }
// Hold-to-confirm: A held for ~1.7 s of real time (the dialog needs 1.5 s), then released.
static void holdA(Ui& ui) {
    for (int i = 0; i < 110; i++) { ui.frame(i == 0 ? HidNpadButton_A : 0, HidNpadButton_A); SDL_Delay(16); }
    idle(ui, 5);
}

static uint16_t idOf(const std::vector<Item>& items, const char* name) {
    for (size_t i = 0; i < items.size(); i++) if (items[i].name == name) return (uint16_t)i;
    return ID_EMPTY;
}
static void put(uint8_t* p, int slot, uint16_t id, uint16_t cnt) {
    uint8_t* r = p + (slot - 1) * 8; memset(r, 0, 8);
    r[0] = id & 0xFF; r[1] = id >> 8; r[4] = cnt & 0xFF; r[5] = cnt >> 8;
}
static bool copy(const std::string& a, const std::string& b) { return copyFile(a.c_str(), b.c_str()); }

static const char* FAV_NAMES[] = {
    "Nook Miles Ticket", "Bell bag", "Bell voucher", "99,000 Bells", "gold roses", "cherry-blossom petal",
    "star fragment", "large star fragment", "star wand", "gold nugget", "iron nugget", "pearl", "gold bars",
    "customization kit", "golden axe", "golden net", "golden rod", "golden shovel", "golden slingshot",
    "golden watering can", "crown (No Variations)", "royal crown (No Variations)" };
static const char* LOADOUT_NAMES[] = { "Mining", "Fishing", "Terraforming", "Custom 1", "Custom 2" };

// A 680-byte design: a name, an author, 4 colours, and a picture chosen by `kind`
// (0 heart, 1 stripes, 2 moon on transparency).
static void putUtf16(uint8_t* d, uint32_t off, const char* s, int maxChars) {
    for (int i = 0; s[i] && i < maxChars; i++) { d[off + 2 * i] = (uint8_t)s[i]; d[off + 2 * i + 1] = 0; }
}
static std::vector<uint8_t> makeDesign(const char* name, const char* author, int kind) {
    std::vector<uint8_t> d(DESIGN_SIZE, 0);
    d[4] = 9;
    putUtf16(d.data(), DESIGN_NAME_OFF, name, 20);
    putUtf16(d.data(), DESIGN_TOWN_OFF + 4, "Kiwi", 10);
    putUtf16(d.data(), DESIGN_PLAYER_OFF + 4, author, 10);
    const uint8_t pal[12] = { 0xE0, 0x30, 0x40, 0xFF, 0xF4, 0xD0, 0x30, 0x60, 0xC0, 0xF0, 0xD0, 0x40 };
    memcpy(d.data() + DESIGN_PALETTE_OFF, pal, sizeof pal);
    bool clear = false;
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        int v;
        if (kind == 0) { const float fx = (x - 15.5f) / 12.f, fy = (y - 13.f) / 12.f, q = fx * fx + fy * fy - 1; v = q * q * q - fx * fx * fy * fy * fy < 0 ? 0 : 1; }
        else if (kind == 1) v = (y / 8) % 2 ? 2 : 1;
        else { const int a = (x - 16) * (x - 16) + (y - 16) * (y - 16), b = (x - 22) * (x - 22) + (y - 12) * (y - 12); v = a < 140 && b >= 110 ? 3 : DESIGN_CLEAR; }
        if (v == DESIGN_CLEAR) clear = true;
        designSetPixel(d.data(), x, y, v);
    }
    d[DESIGN_USAGE_OFF] = clear ? 0x02 : 0x00; d[DESIGN_USAGE_OFF + 1] = 0xEE;
    return d;
}
static std::string b64(const std::vector<uint8_t>& d) { return base64Encode(d.data(), d.size()); }

struct FakeReceiver : Receiver {
    bool on = true, isOpen = false, locked = false; int opens = 0, closes = 0;
    std::deque<std::string> inbox; std::vector<ReceiveReply> replies;
    ReceiveKind kind = RK_LIST;
    bool open(std::string& address, int& code, bool& offline, ReceiveKind k) override { kind = k; offline = !on; if (!on) return false; opens++; isOpen = true; address = "http://192.168.1.23:8080"; code = 4821; return true; }
    void close() override { closes++; isOpen = false; }
    void poll(const std::function<ReceiveReply(const std::string&)>& onText) override { while (!inbox.empty()) { replies.push_back(onText(inbox.front())); inbox.pop_front(); } }
    bool lockedOut() override { return locked; }
};

struct FakeUpdater : Updater {
    UpdateState st = UPD_IDLE; UpdateError err = UE_NONE; ReleaseInfo rel; bool on = true, place = true;
    int pct = 0, checks = 0, downloads = 0, cancels = 0, discards = 0;
    bool online() override { return on; }
    bool canInstall() override { return place; }
    void check() override { checks++; st = UPD_CHECKING; }
    void download() override { downloads++; pct = 0; st = UPD_DOWNLOADING; }
    void cancel() override { cancels++; st = UPD_CANCELLED; }
    void discard() override { discards++; st = UPD_IDLE; }
    UpdateState state() override { return st; }
    int percent() override { return pct; }
    UpdateError error() override { return err; }
    const ReleaseInfo& release() override { return rel; }
    bool test = false;
    bool testChannel() override { return test; }
    void setTestChannel(bool on) override { test = on; }
};

int main(int argc, char** argv) {
    if (argc < 3) { printf("usage: ui_harness <repo-root> <out-dir>\n"); return 2; }
    std::string root = argv[1];
    g_out = argv[2];
    std::string sd = g_out + "/sd/";
    copy(root + "/assets/font.ttf", sd + "font.ttf");
    copy(root + "/assets/icon.png", sd + "icon.png");
    copy(root + "/assets/ui_icons.png", sd + "ui_icons.png");
    copy(root + "/assets/author.png", sd + "author.png");
    copy(root + "/assets/catalogue_ac.txt", sd + "catalogue_ac.txt");
    copy(root + "/assets/nonstackable.txt", sd + "nonstackable.txt");
    copy(root + "/assets/item_glyphs.png", sd + "item_glyphs.png");
    copy(root + "/assets/item_glyphs.txt", sd + "item_glyphs.txt");
    copy(root + "/assets/item_stacks.txt", sd + "item_stacks.txt");
    copy(root + "/assets/item_collections.txt", sd + "item_collections.txt");

    // items.txt, exactly like main.cpp loads it
    std::vector<Item> items;
    FILE* it = fopen((root + "/assets/items.txt").c_str(), "rb");
    char line[256]; uint16_t id = 0;
    while (it && fgets(line, sizeof line, it)) {
        size_t n = strlen(line);
        while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        items.push_back({ id++, line });
    }
    if (it) fclose(it);
    CHECK(items.size() > 10000);

    Favorites favs; StackRules stack;
    favs.load(items, FAV_NAMES, 22, sd + "user_favorites.txt");
    GlyphMap glyphs;
    glyphs.build(items, (sd + "item_glyphs.txt").c_str());
    StackLimits limits;
    CHECK(limits.load((sd + "item_stacks.txt").c_str(), items.size()));
    stack.build(items, (sd + "nonstackable.txt").c_str(), &glyphs, &limits);
    CHECK(stack.maxQty(idOf(items, "wood")) == 30 && stack.maxQty(idOf(items, "Nook Miles Ticket")) == 10);
    CHECK(glyphs.loaded() && glyphs.glyphOf(idOf(items, "golden axe")) != 0);
    CHECK(stack.isSingle(idOf(items, "golden axe")) && stack.isSingle(idOf(items, "star wand")));
    CHECK(!stack.isSingle(idOf(items, "Nook Miles Ticket")));
    ItemCollections cols;
    CHECK(cols.load((sd + "item_collections.txt").c_str(), items) && cols.count() == 113);

    // Fake save: pockets + money
    uint8_t pockets[POCKETS_BYTES];
    for (int s = 1; s <= 20; s++) put(pockets, s, ID_EMPTY, 0);
    put(pockets, 1, idOf(items, "golden axe"), 0);
    put(pockets, 2, idOf(items, "Nook Miles Ticket"), 3);
    put(pockets, 3, idOf(items, "wood"), 29);                // raw 29 = 30, a full stack
    put(pockets, 6, idOf(items, "golden shovel"), 0);
    put(pockets, 11, idOf(items, "apple"), 9);
    put(pockets, 12, idOf(items, "star wand"), 5);          // non-stackable with an odd count
    put(pockets, 13, idOf(items, "wood"), 49);               // 50 wood: more than the game allows (30)
    uint32_t vals[4] = { 12345, 4800000, 230500, 98000 };
    uint8_t loadout[POCKETS_BYTES]; memcpy(loadout, pockets, sizeof loadout);
    put(loadout, 4, idOf(items, "iron nugget"), 29);
    loadoutWrite((sd + "l_0.dat").c_str(), loadout);

    // Fake engine. apply() reproduces what main.cpp + doSave() do with the slot vars (I2).
    int applyCalls = 0, restoreCalls = 0, doctorCalls = 0, sessionCalls = 0, kbCalls = 0;
    int gSlot = 7; int32_t gNewId = 0x1234, gNewCount = 55;     // deliberately stale
    uint8_t written[POCKETS_BYTES]; uint32_t writtenVals[4] = { 0, 0, 0, 0 };
    std::deque<std::string> keyboard;

    EngineHooks h;
    h.pockets = pockets; h.vals = vals; h.items = &items; h.favorites = &favs; h.stack = &stack; h.limits = &limits; h.glyphs = &glyphs;
    h.collections = &cols;
    h.saveReady = true; h.editSupported = true; h.loadoutNames = LOADOUT_NAMES; h.loadoutCount = 5;
    h.sdDir = sd; h.version = "1.4.0";
    h.apply = [&]() {
        applyCalls++;
        syncSaveSlotVars(pockets, gSlot, gNewId, gNewCount);
        uint8_t out[POCKETS_BYTES]; memcpy(out, pockets, sizeof out);
        uint8_t* r = out + (gSlot - 1) * 8;                      // doSave's extra write
        r[0] = gNewId & 0xFF; r[1] = (gNewId >> 8) & 0xFF; r[4] = gNewCount & 0xFF; r[5] = (gNewCount >> 8) & 0xFF;
        memcpy(written, out, sizeof written); memcpy(writtenVals, vals, sizeof writtenVals);
        return ER_OK;
    };
    h.restore = [&]() { restoreCalls++; return ER_OK; };
    FakeUpdater upd;
    h.updater = &upd;
    FakeReceiver rx;
    ClothingIds clothing; CHECK(clothing.load((sd + "catalogue_ac.txt").c_str()));
    ImportedLists lists;
    mkdir((sd + "lists").c_str(), 0777);
    {
        FILE* lf = fopen((sd + "lists/catalogue-2026-11-26.json").c_str(), "wb");
        fprintf(lf, "{\"lists\":[{\"name\":\"Japanese bedroom\",\"items\":{\"%d\":1,\"%d\":1,\"c652-1\":1,\"%d\":25}},{\"name\":\"Mining trip\",\"items\":{\"%d\":30,\"%d\":2}}]}",
                idOf(items, "imperial bed"), idOf(items, "imperial chest"), idOf(items, "Nook Miles Ticket"), idOf(items, "iron nugget"), idOf(items, "golden shovel"));
        fclose(lf);
    }
    lists.load(sd + "lists", items, clothing);
    CHECK(lists.listCount() == 2);
    // Stalk Market as main.cpp would read it, and a fake console clock.
    TurnipWeek week; week.present = true; week.buy = 98; week.pattern = 1; week.saved = gd(2026, 11, 11, 9);
    { const uint32_t pr[14] = { 0, 0, 85, 80, 76, 72, 110, 160, 532, 201, 140, 90, 60, 50 }; memcpy(week.price, pr, sizeof pr); }
    h.turnips = [&](TurnipWeek& w) { w = week; return true; };
    h.clock = [&](GameDate& g, int& wd) { g = fakeNow; wd = fakeWday; return true; };
    h.doctor = [&]() { doctorCalls++; return ER_OK; };
    h.checkBackup = [&](bool) { return BC_OK; };
    h.writeSessionBackup = [&]() { sessionCalls++; return true; };
    h.sessionToBackup = [&]() { return true; };
    h.info = [&](InfoData& d) {
        d.saveSizeOk = true; d.personalSize = 0x74A40; d.mainSize = 0x9B0E90;
        d.pRegOk = 2; d.pRegCount = 2; d.mRegOk = 19; d.mRegCount = 19; d.poisonAllZero = true;
        d.backupPersonal = 0x74A40; d.backupMain = 0x9B0E90; d.sessionPersonal = -1; d.sessionMain = -1;
    };
    h.keyboard = [&](const char*, const char* init) {
        kbCalls++;
        if (keyboard.empty()) return std::string(init ? init : "");
        std::string s = keyboard.front(); keyboard.pop_front(); return s;
    };
    h.reloadLists = [&]() { favs.load(items, FAV_NAMES, 22, sd + "user_favorites.txt"); glyphs.build(items, (sd + "item_glyphs.txt").c_str()); stack.build(items, (sd + "nonstackable.txt").c_str(), &glyphs); };

    TTF_Init();
    g_surf = SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* ren = SDL_CreateSoftwareRenderer(g_surf);
    Ui ui;
    CHECK(ui.init(ren, sd));
    ui.splash();
    shot("splash");
    ui.start(h);
    idle(ui);
    shot("pockets-start");

    const uint64_t A = HidNpadButton_A, B = HidNpadButton_B, Y = HidNpadButton_Y, L = HidNpadButton_L, R = HidNpadButton_R,
                   UP = HidNpadButton_Up, DOWN = HidNpadButton_Down, LEFT = HidNpadButton_Left, RIGHT = HidNpadButton_Right,
                   PLUS = HidNpadButton_Plus, MINUS = HidNpadButton_Minus, ZL = HidNpadButton_ZL, ZR = HidNpadButton_ZR,
                   X = HidNpadButton_X;

    // A stack above the game's limit is flagged in the grid and in the detail line, never changed.
    press(ui, RIGHT); press(ui, DOWN, 2); idle(ui);
    shot("pockets-over-max");
    CHECK(readSlot(pockets, 13).raw == 49);
    // Slot 13 > Quantity... (3rd entry: Take, Fill, Quantity) > A: the stepper starts at the limit and writes it.
    press(ui, A); idle(ui); press(ui, DOWN, 2); press(ui, A); idle(ui);
    shot("quantity-over-max");
    press(ui, A); idle(ui);
    CHECK(readSlot(pockets, 13).raw == qtyToRaw(30));
    setSlotRaw(pockets, 13, 49); idle(ui);                // back to the loaded state: no pending change
    press(ui, UP, 2); press(ui, LEFT); idle(ui);

    // ZL / ZR must do nothing anymore (upstream: instant restore / Doctor).
    press(ui, ZL); press(ui, ZR); press(ui, ZR);
    CHECK(restoreCalls == 0 && doctorCalls == 0);

    // Favorites: take Nook Miles Ticket with quantity 10, back to Pockets automatically.
    press(ui, R); idle(ui);
    shot("favorites");
    int nmt = -1;
    for (size_t i = 0; i < favs.list().size(); i++) if (favs.list()[i].label == "Nook Miles Ticket") nmt = (int)i;
    CHECK(nmt >= 0);
    press(ui, DOWN, nmt);
    press(ui, A); idle(ui);
    shot("favorites-menu");
    press(ui, DOWN); press(ui, A); idle(ui);                // "Take with quantity..."
    press(ui, UP); press(ui, RIGHT); idle(ui);              // 1 -> 10 (capped: tickets stack to 10), +1 stays 10
    shot("quantity-stepper");
    press(ui, A); idle(ui);
    shot("pockets-holding");

    // 10 x Y from slot 1: only empty slots get filled, occupied ones untouched.
    uint8_t before[POCKETS_BYTES]; memcpy(before, pockets, sizeof before);
    press(ui, Y, 10); idle(ui);
    shot("pockets-after-10-Y");
    int filled = 0; bool occupiedKept = true;
    for (int s = 1; s <= 20; s++) {
        SlotRec b0 = readSlot(before, s), a0 = readSlot(pockets, s);
        if (b0.id != ID_EMPTY && memcmp(before + (s - 1) * 8, pockets + (s - 1) * 8, 8) != 0) occupiedKept = false;
        if (b0.id == ID_EMPTY && a0.id == idOf(items, "Nook Miles Ticket")) filled++;
    }
    CHECK(filled == 10 && occupiedKept);
    CHECK(readSlot(pockets, 4).raw == qtyToRaw(10));

    // Slot menu on an occupied slot (slot 1, golden axe).
    press(ui, UP, 12); press(ui, LEFT); idle(ui);
    press(ui, A); idle(ui);
    shot("slot-menu");
    press(ui, B); idle(ui);

    // Catalog: search "golden", take golden axe (1/slot) -> quantity clamped.
    press(ui, R, 2); press(ui, A); keyboard.push_back("golden");
    // The first A already ran the keyboard with an empty queue; type again.
    press(ui, A); idle(ui);
    shot("catalog-results");
    press(ui, DOWN); press(ui, A); idle(ui);
    shot("catalog-menu");
    press(ui, B);

    // Catalog: X searches from any page or row, without going back to the search field.
    {
        keyboard.push_back("a");
        int k0 = kbCalls;
        press(ui, X); idle(ui);                                   // cursor on a result: X opens the keyboard
        CHECK(kbCalls == k0 + 1 && keyboard.empty());
        press(ui, RIGHT, 2); press(ui, DOWN, 3); idle(ui);       // page 3, row 4
        shot("catalog-search-hint");
        keyboard.push_back("golden");
        press(ui, X); idle(ui);                                   // new search from deep in the results
        CHECK(kbCalls == k0 + 2 && keyboard.empty());
        shot("catalog-x-new-results");                            // cursor back on the first result, page 1
        int k1 = kbCalls;
        press(ui, A); idle(ui);                                   // A on a result still opens the item menu, not the keyboard
        CHECK(kbCalls == k1);
        press(ui, B); idle(ui);
        press(ui, UP); idle(ui);                                  // UP from the first result goes to the field
        press(ui, A); idle(ui);                                   // A on the field types (empty queue: unchanged)
        CHECK(kbCalls == k1 + 1);
        press(ui, DOWN); idle(ui);
    }

    // Bells & Miles (after Designs, tested on their own below): wallet +3,000 via the stepper.
    press(ui, R, 2); idle(ui);
    press(ui, Y); press(ui, RIGHT, 3); idle(ui);
    shot("money-stepper");
    press(ui, A); idle(ui);
    CHECK(vals[0] == 15345);
    vals[0] = 150000; press(ui, DOWN); press(ui, UP); idle(ui);   // above the game's wallet max
    shot("money-wallet-warning");

    // Turnips: read-only Stalk Market, clock on Wednesday PM of the save's week.
    press(ui, R); idle(ui);
    shot("turnips-empty-pockets");
    {
        uint8_t keep20[8]; memcpy(keep20, pockets + 19 * 8, 8);
        put(pockets, 20, ID_TURNIPS_100, qtyToRaw(4));        // 400 turnips
        press(ui, L); press(ui, R); idle(ui);
        shot("turnips");
        uint8_t snap[POCKETS_BYTES]; memcpy(snap, pockets, sizeof snap);
        press(ui, A); press(ui, Y); press(ui, B); idle(ui);    // no action on this panel
        CHECK(memcmp(snap, pockets, sizeof snap) == 0 && applyCalls == 0);
        fakeNow = gd(2026, 11, 16, 10); fakeWday = 1;          // next Monday: the stored week is over
        press(ui, L); press(ui, R); idle(ui);
        shot("turnips-past-week");
        fakeNow = gd(2026, 11, 11, 14); fakeWday = 3;
        memcpy(pockets + 19 * 8, keep20, 8);
        press(ui, L); press(ui, R); idle(ui);
    }

    // Loadouts
    press(ui, R); idle(ui);
    shot("loadouts");

    // System: restore is blocked while changes are pending.
    press(ui, R); idle(ui);
    shot("system-blocked");
    press(ui, A); idle(ui);
    shot("system-blocked-dialog");
    press(ui, B); idle(ui);
    CHECK(restoreCalls == 0);

    // Review and Apply (exactly one engine call; doSave's extra write is a no-op).
    press(ui, PLUS); idle(ui);
    shot("review");
    uint8_t expect[POCKETS_BYTES]; memcpy(expect, pockets, sizeof expect);
    uint32_t expectVals[4]; memcpy(expectVals, vals, sizeof expectVals);
    press(ui, A); idle(ui, 2);                              // "Apply" is focused
    shot("writing");
    idle(ui, 4);
    shot("applied-toast");
    CHECK(applyCalls == 1 && sessionCalls >= 1);
    CHECK(memcmp(written, expect, sizeof expect) == 0);
    CHECK(memcmp(writtenVals, expectVals, sizeof expectVals) == 0);

    // Now restore is allowed: danger dialog + hold A 1.5 s.
    press(ui, A); idle(ui);
    shot("danger-dialog");
    press(ui, RIGHT); idle(ui);
    for (int i = 0; i < 50; i++) { frame(ui, i == 0 ? A : 0, A); SDL_Delay(14); }
    shot("danger-hold-gauge");
    CHECK(restoreCalls == 0);                               // not yet: < 1.5 s
    for (int i = 0; i < 80 && restoreCalls == 0; i++) { frame(ui, 0, A); SDL_Delay(16); }
    frame(ui, 0, 0); idle(ui, 4);
    CHECK(restoreCalls == 1);
    shot("restored");

    // About and updates (fake updater: no network here).
    CHECK(upd.checks == 0);                                  // nothing on its own
    press(ui, DOWN, 4); press(ui, A); idle(ui);
    shot("about");
    press(ui, LEFT); press(ui, A); idle(ui);
    shot("update-ask");
    press(ui, B); idle(ui);
    CHECK(upd.checks == 0);
    press(ui, A); idle(ui); press(ui, LEFT); press(ui, A); idle(ui); press(ui, RIGHT); press(ui, A); idle(ui);
    shot("update-checking");
    CHECK(upd.checks == 1);
    press(ui, A); press(ui, PLUS); press(ui, MINUS); press(ui, R); idle(ui);      // only B does something now
    CHECK(upd.cancels == 0);
    upd.rel.version = "1.4.1"; upd.rel.size = 4101574;
    upd.rel.highlights = { "Browse collections.", "Filter by type with ZL / ZR: All, Furniture, Walls, floors & rugs, Clothing, Other.", "X searches from any page of the Catalog." };
    upd.st = UPD_AVAILABLE; idle(ui);
    shot("update-available");
    press(ui, RIGHT); press(ui, A); idle(ui);
    CHECK(upd.downloads == 1);
    upd.pct = 42; idle(ui);
    shot("update-downloading");
    press(ui, B); idle(ui);
    CHECK(upd.cancels == 1);
    shot("update-cancelled");
    press(ui, A); idle(ui); press(ui, LEFT); press(ui, A); idle(ui); press(ui, RIGHT); press(ui, A); idle(ui);
    upd.st = UPD_AVAILABLE; idle(ui); press(ui, RIGHT); press(ui, A); idle(ui);
    upd.st = UPD_PREPARING; idle(ui);
    upd.st = UPD_READY; idle(ui);
    shot("update-install");
    press(ui, A); idle(ui);                                  // "Not now" is focused
    CHECK(upd.discards == 1 && !ui.installRequested());
    const UpdateError errs[] = { UE_OFFLINE, UE_TLS, UE_HTTP, UE_LIMIT, UE_NETWORK, UE_RELEASE, UE_CHECKSUM, UE_PACKAGE, UE_SD };
    for (UpdateError x : errs) {
        press(ui, A); idle(ui); press(ui, LEFT); press(ui, A); idle(ui); press(ui, RIGHT); press(ui, A); idle(ui);
        upd.err = x; upd.st = UPD_FAILED; idle(ui);
        if (x == UE_TLS) shot("update-failed");
        press(ui, A); idle(ui);
    }
    upd.on = false;
    { int n = upd.checks; press(ui, A); idle(ui); press(ui, LEFT); press(ui, A); idle(ui); press(ui, RIGHT); press(ui, A); idle(ui); CHECK(upd.checks == n); press(ui, A); idle(ui); }
    upd.on = true;
    press(ui, UP, 4); idle(ui);

    // Discard: change, then minus.
    press(ui, L, 7); idle(ui);
    press(ui, DOWN, 2); press(ui, A); idle(ui);
    int clearIdx = 7;                                        // "Clear slot" is the last entry (9 entries)
    press(ui, DOWN, clearIdx + 1); press(ui, A); idle(ui);
    CHECK(slotEmpty(pockets, 3));
    press(ui, MINUS); idle(ui);
    shot("discard-dialog");
    press(ui, RIGHT); press(ui, A); idle(ui);
    CHECK(!slotEmpty(pockets, 3));

    // Quit with pending changes asks first.
    press(ui, Y); idle(ui);
    press(ui, PLUS); press(ui, LEFT, 2); idle(ui);          // Apply -> (wrap) Back -> Quit without applying
    press(ui, A); idle(ui);
    shot("quit-dialog");
    press(ui, B); idle(ui);                                  // "Stay": nothing quits, nothing is written
    CHECK(applyCalls == 1);
    CHECK(ui.frame(0, 0));

    // Favorites in two groups: the user's own first, then the built-in ones.
    press(ui, B); idle(ui);                                  // close Review
    CHECK(favs.add(idOf(items, "apple")) == Favorites::ADDED);
    CHECK(favs.add(idOf(items, "wood")) == Favorites::ADDED);
    CHECK(favs.add(idOf(items, "sea bass")) == Favorites::ADDED);
    press(ui, R); idle(ui);
    press(ui, LEFT, 6); idle(ui);                            // the panel remembers its cursor: back to page 1
    shot("favorites-groups");
    press(ui, RIGHT); idle(ui);                              // next page starts mid-group: header repeated
    shot("favorites-groups-page2");
    press(ui, LEFT); idle(ui);                               // first row of page 1 = first of YOURS, A-Z: apple
    press(ui, Y); idle(ui);
    CHECK(readSlot(pockets, 1).id == idOf(items, "golden axe"));   // taking never writes
    press(ui, Y); idle(ui);                                  // place it in the next empty slot
    {
        bool placed = false;
        for (int s = 1; s <= 20; s++) if (readSlot(pockets, s).id == idOf(items, "apple") && s != 11) placed = true;
        CHECK(placed);
    }
    shot("pockets-apple-from-yours");

    // Fatal screen (save not mounted)
    EngineHooks f; f.saveReady = false; f.fatalError = "Mount failed! Close ACNH fully first.";
    Ui ui2; ui2.init(ren, sd); ui2.start(f); idle(ui2);
    shot("fatal");
    ui2.shutdown();

    // A still held from the Homebrew Menu must not dismiss the fatal screen; a real press does.
    {
        Ui u; u.init(ren, sd); u.start(f);
        bool stays = true;
        for (int i = 0; i < 5; i++) stays = stays && u.frame(i == 0 ? A : 0, A);
        CHECK(stays);
        CHECK(u.frame(0, 0) && !u.frame(A, A));
        u.shutdown();
    }

    // ---------------- 30 and 40 slots (pocket upgrades) ----------------
    {
        uint8_t pk[POCKETS_BYTES]; memcpy(pk, pockets, sizeof pk);
        uint8_t bag[POCKETS_BYTES]; for (int s2 = 1; s2 <= 20; s2++) put(bag, s2, ID_EMPTY, 0);
        put(bag, 1, idOf(items, "iron nugget"), 29); put(bag, 2, idOf(items, "Nook Miles Ticket"), 9);
        put(bag, 3, idOf(items, "golden shovel"), 0); put(bag, 12, idOf(items, "100 turnips"), 3);
        put(bag, 20, idOf(items, "cherry"), 9);
        uint32_t vv[4] = { 100, 200, 300, 400 };
        EngineHooks x = h;
        x.pockets = Pockets(pk, bag, 40); x.vals = vv;
        Ui u; u.init(ren, sd); u.start(x); idle(u);
        shot("pockets-40-slots");
        press(u, RIGHT, 3); press(u, DOWN, 9); idle(u);           // slot 40, in the last column
        shot("pockets-40-slot-40");
        CHECK(readSlot(x.pockets, 40).id == idOf(items, "cherry"));
        press(u, RIGHT); idle(u);                                // no column 5: stays on slot 40
        press(u, A); idle(u); shot("pockets-40-menu"); press(u, B); idle(u);
        // A 40-slot loadout, previewed in 4 columns.
        CHECK(loadoutWrite((sd + "l_1.dat").c_str(), x.pockets));
        CHECK(fileSize((sd + "l_1.dat").c_str()) == 320);
        press(u, R, 6); press(u, DOWN); idle(u);
        shot("loadouts-40-slots");
        press(u, L, 6); idle(u);
        u.shutdown();

        // The same pockets with 30 slots: the cherry in slot 40 is locked and the
        // 40-slot loadout can't be loaded.
        uint8_t pk3[POCKETS_BYTES]; memcpy(pk3, pockets, sizeof pk3);
        uint8_t keep[POCKETS_BYTES]; memcpy(keep, bag, sizeof keep);
        EngineHooks y = h;
        y.pockets = Pockets(pk3, bag, 30); y.vals = vv;
        Ui u3; u3.init(ren, sd); u3.start(y); idle(u3);
        shot("pockets-30-slots");
        press(u3, R, 6); press(u3, DOWN); idle(u3);
        shot("loadouts-40-in-30-slots");
        press(u3, Y); idle(u3);                                  // load: refused with an error dialog
        shot("loadouts-too-big-refused");
        press(u3, A); idle(u3);
        CHECK(memcmp(keep, bag, sizeof keep) == 0 && memcmp(pk3, pockets, sizeof pk3) == 0);
        u3.shutdown();
        remove((sd + "l_1.dat").c_str());
    }

    // ---------------- Catalog collections and the ZL / ZR type filter ----------------
    {
        uint8_t pk[POCKETS_BYTES]; for (int s2 = 1; s2 <= 20; s2++) put(pk, s2, ID_EMPTY, 0);
        uint32_t vv[4] = { 100, 200, 300, 400 };
        EngineHooks x = h;
        x.pockets = pk; x.vals = vv;
        Ui u; u.init(ren, sd); u.start(x); idle(u);
        const Collection& jp = cols.groups()[0].list[0];
        CHECK(jp.name == "Japanese, traditional");
        auto inJp = [&](uint16_t i) { for (size_t k = 0; k < jp.ids.size(); k++) if (jp.ids[k] == i) return true; return false; };
        // Y takes the focused result (back to Pockets), Y again drops it in the next empty slot;
        // that slot is then emptied again, and R R goes back to the Catalog.
        auto takeFocused = [&]() -> uint16_t {
            press(u, Y); idle(u); press(u, Y); idle(u);
            uint16_t got = ID_EMPTY;
            for (int s2 = 1; s2 <= 20; s2++)
                if (readSlot(pk, s2).id != ID_EMPTY) { got = readSlot(pk, s2).id; put(pk, s2, ID_EMPTY, 0); }
            idle(u);
            press(u, R, 2); idle(u);
            return got;
        };
        const int k0 = kbCalls;
        press(u, R, 2); press(u, RIGHT); idle(u);                  // row 0: from the search field to the collection box
        shot("catalog-collection-box");
        press(u, A); idle(u);
        CHECK(kbCalls == k0);                                      // A on the box opens the list, not the keyboard
        shot("catalog-collections");
        press(u, RIGHT); idle(u);
        shot("catalog-collections-page2");
        press(u, LEFT); press(u, B); idle(u);                      // B: back to the Catalog, nothing chosen
        press(u, A); press(u, A); idle(u);                         // list again, A on the first entry: Japanese, traditional
        shot("catalog-japanese");
        const std::vector<int> jpAz = collectionItems(jp, items);
        uint16_t t = takeFocused();
        CHECK(t == jpAz[0] && inJp(t));                            // A-Z: the first item of the collection
        press(u, ZR); idle(u);                                     // All -> Furniture
        shot("catalog-japanese-furniture");
        t = takeFocused();
        CHECK(inJp(t) && cols.typeOf(t) == IT_FURNITURE);
        press(u, ZR, 2); idle(u);                                  // -> Walls, floors & rugs -> Clothing
        shot("catalog-japanese-clothing");
        t = takeFocused();
        CHECK(inJp(t) && cols.typeOf(t) == IT_CLOTHING);
        press(u, ZR); idle(u);                                     // -> Other
        std::vector<int> jpOther = filterByType(jpAz, cols, TF_OTHER);
        if (jpOther.empty()) shot("catalog-filter-empty");
        else { t = takeFocused(); CHECK(inJp(t) && cols.typeOf(t) == IT_OTHER); }
        press(u, ZR); idle(u);                                     // -> All (wraps)
        keyboard.push_back("golden");
        press(u, X); idle(u);                                      // a search replaces the collection
        CHECK(kbCalls == k0 + 1);
        shot("catalog-search-after-collection");
        t = takeFocused();
        CHECK(t < items.size() && items[t].name.find("golden") != std::string::npos);
        press(u, ZL); idle(u);                                     // All -> Other (wraps back)
        shot("catalog-search-other");
        t = takeFocused();
        CHECK(t < items.size() && items[t].name.find("golden") != std::string::npos && cols.typeOf(t) == IT_OTHER);
        CHECK(applyCalls == 1 && restoreCalls == 1);               // nothing written by any of this
        u.shutdown();

        // Without item_collections.txt: the box says so, A and ZL / ZR only show a toast.
        ItemCollections none;
        EngineHooks z = h;
        uint8_t pk2[POCKETS_BYTES]; memcpy(pk2, pk, sizeof pk2);
        z.pockets = pk2; z.vals = vv; z.collections = &none;
        Ui un; un.init(ren, sd); un.start(z); idle(un);
        press(un, R, 2); press(un, RIGHT); press(un, A); idle(un);
        shot("catalog-no-collections");
        press(un, ZR); press(un, ZL); press(un, Y); idle(un);
        CHECK(memcmp(pk2, pk, sizeof pk2) == 0 && kbCalls == k0 + 1);
        un.shutdown();
    }

    // ---------------- Fault injection: every engine hook can fail ----------------
    {
        uint8_t pk[POCKETS_BYTES]; memcpy(pk, loadout, sizeof pk);
        uint32_t vv[4] = { 100, 200, 300, 400 };
        int applyN = 0, restoreN = 0, doctorN = 0, checkN = 0, copyN = 0;
        EngineResult applyRes = ER_BACKUP_FAILED, doctorRes = ER_NAND_FAILED;
        BackupCheck checkRes = BC_OK;
        bool sessionOk = false, copyOk = false;
        EngineHooks x = h;
        x.pockets = pk; x.vals = vv;
        x.apply = [&]() { applyN++; return applyRes; };
        x.restore = [&]() { restoreN++; return ER_OK; };
        x.doctor = [&]() { doctorN++; return doctorRes; };
        x.checkBackup = [&](bool) { checkN++; return checkRes; };
        x.writeSessionBackup = [&]() { return sessionOk; };
        x.sessionToBackup = [&]() { copyN++; return copyOk; };
        Ui u; u.init(ren, sd); u.start(x); idle(u);
        auto clearSlot1 = [&]() { press(u, A); press(u, UP); press(u, A); idle(u); };   // cursor on slot 1: "Clear slot" is the last entry

        // Pre-edit backup fails: Cancel writes nothing; "Apply anyway" calls the engine once.
        clearSlot1();
        CHECK(slotEmpty(pk, 1));
        press(u, PLUS); press(u, A); idle(u, 4);
        shot("fault-pre-edit-backup-failed");
        press(u, B); idle(u);
        CHECK(applyN == 0);
        press(u, A); idle(u, 4); press(u, RIGHT); press(u, A); idle(u, 4);
        CHECK(applyN == 1);
        // The engine reported "BAK...": changes stay pending, Base untouched, restore blocked (I6).
        shot("fault-sd-backup-failed");
        press(u, A); press(u, B); idle(u);
        CHECK(slotEmpty(pk, 1));
        press(u, MINUS); press(u, RIGHT); press(u, A); idle(u);
        CHECK(!slotEmpty(pk, 1));                               // discard goes back to the real console state
        press(u, R, 7); press(u, A); idle(u);
        shot("fault-restore-blocked-untrusted");
        CHECK(restoreN == 0 && checkN == 0);
        press(u, A); press(u, L, 7); idle(u);

        // NAND write failed: pending kept, nothing re-based. Then a good Apply re-bases.
        sessionOk = true; applyRes = ER_NAND_FAILED;
        clearSlot1();
        press(u, PLUS); press(u, A); idle(u, 4);
        CHECK(applyN == 2);
        press(u, A); idle(u);
        applyRes = ER_OK;
        press(u, A); idle(u, 5);
        CHECK(applyN == 3 && slotEmpty(pk, 1));
        press(u, MINUS); idle(u);                               // nothing left to discard
        CHECK(slotEmpty(pk, 1));

        // Backup check fails: the restore block is never reached (I8).
        checkRes = BC_CORRUPT;
        press(u, R, 7); press(u, A); idle(u);
        CHECK(checkN == 1 && restoreN == 0);
        press(u, A); idle(u);
        // Pre-edit restore: the copy over backup_*.dat fails => nothing restored, regular restore blocked.
        checkRes = BC_OK;
        press(u, DOWN); press(u, A); idle(u); press(u, RIGHT); idle(u);
        holdA(u);
        CHECK(copyN == 1 && restoreN == 0);
        press(u, A); idle(u);
        int checksBefore = checkN;
        press(u, UP); press(u, A); idle(u);
        CHECK(restoreN == 0 && checkN == checksBefore);
        press(u, A); idle(u);
        // The copy works on a second try: restored, and the regular backup is trusted again.
        copyOk = true;
        press(u, DOWN); press(u, A); idle(u); press(u, RIGHT); idle(u);
        holdA(u);
        CHECK(copyN == 2 && restoreN == 1);
        press(u, UP); press(u, A); idle(u); press(u, RIGHT); idle(u);
        holdA(u);
        CHECK(restoreN == 2);

        // Save Doctor fails: the session is locked (I7). No edit, no Apply, no restore, no second Doctor.
        press(u, DOWN, 2); press(u, A); idle(u); press(u, RIGHT); idle(u);
        holdA(u);
        CHECK(doctorN == 1);
        shot("fault-doctor-failed");
        press(u, A); idle(u);
        press(u, A); idle(u); press(u, A); idle(u);              // Doctor again: blocked dialog, closed
        press(u, UP, 2); press(u, A); idle(u); press(u, A); idle(u);   // restore: blocked
        CHECK(doctorN == 1 && restoreN == 2);
        press(u, L, 7); press(u, DOWN); idle(u);
        uint8_t keep[POCKETS_BYTES]; memcpy(keep, pk, sizeof keep);
        press(u, A); press(u, UP); press(u, A); idle(u);         // Clear slot 2: refused
        press(u, A); idle(u);
        press(u, R, 4); press(u, Y); idle(u); press(u, A); idle(u);     // money stepper: refused
        CHECK(memcmp(keep, pk, sizeof pk) == 0 && vv[0] == 100 && applyN == 3);
        u.shutdown();
    }

    // ---------------- Read-only save (unexpected file sizes, I9) ----------------
    {
        uint8_t pk[POCKETS_BYTES]; memcpy(pk, loadout, sizeof pk);
        uint8_t keep[POCKETS_BYTES]; memcpy(keep, pk, sizeof keep);
        uint32_t vv[4] = { 100, 200, 300, 400 };
        int calls = 0;
        EngineHooks x = h;
        x.pockets = pk; x.vals = vv; x.editSupported = false;
        x.apply = [&]() { calls++; return ER_OK; };
        x.restore = [&]() { calls++; return ER_OK; };
        x.doctor = [&]() { calls++; return ER_OK; };
        x.checkBackup = [&](bool) { calls++; return BC_OK; };
        x.writeSessionBackup = [&]() { calls++; return true; };
        x.sessionToBackup = [&]() { calls++; return true; };
        Ui u; u.init(ren, sd); u.start(x); idle(u);
        shot("read-only");
        press(u, A); press(u, UP); press(u, A); idle(u); press(u, A);                    // Clear slot
        press(u, A); press(u, DOWN, 2); press(u, A); idle(u); press(u, A);               // Quantity
        press(u, R); press(u, Y); press(u, Y); idle(u); press(u, A);                     // take a favorite, place it
        press(u, R, 5); press(u, Y); idle(u); press(u, A);                               // load a loadout
        press(u, L, 2); press(u, Y); idle(u); press(u, A);                               // money stepper
        press(u, A); press(u, DOWN, 2); press(u, A); idle(u); press(u, A);               // Set to max
        press(u, R, 3);
        for (int row = 0; row < 3; row++) { press(u, A); idle(u); press(u, A); press(u, DOWN); }   // restore, pre-edit, Doctor
        press(u, PLUS); idle(u);
        CHECK(memcmp(keep, pk, sizeof pk) == 0 && vv[0] == 100 && vv[1] == 200 && vv[2] == 300 && vv[3] == 400);
        CHECK(calls == 0);
        u.shutdown();
    }

    // Lists from catalogue.ac: Catalog > Browse collections > Your lists.
    {
        EngineHooks hl = h;                                     // the lists only here: the other tests know the Catalog without them
        hl.receiver = &rx; hl.lists = &lists; hl.clothing = &clothing; hl.listsDir = sd + "lists";
        Ui ui; ui.init(ren, sd); ui.start(hl); idle(ui);        // a fresh UI: Pockets, nothing held
        press(ui, R, 2); press(ui, RIGHT); press(ui, A); idle(ui);
        shot("lists-browse");
        press(ui, DOWN); press(ui, A); idle(ui);
        shot("lists-menu");
        press(ui, B); press(ui, Y); idle(ui);                   // Y opens the list
        shot("lists-open");
        press(ui, UP); press(ui, RIGHT); press(ui, A); idle(ui);   // back to the list of collections
        press(ui, A); press(ui, DOWN); press(ui, A); idle(ui);  // its menu > Fill pockets
        shot("lists-fill");
        press(ui, B); idle(ui);
        press(ui, UP); press(ui, A); idle(ui);                  // Receive
        CHECK(rx.opens == 1 && rx.isOpen);
        shot("lists-receive");
        rx.inbox.push_back("{\"name\":\"From my phone\",\"items\":{\"2768\":5,\"d1\":1}}");
        rx.inbox.push_back("not a list");
        idle(ui);
        CHECK(rx.replies.size() == 2 && rx.replies[0].ok && !rx.replies[1].ok);
        shot("lists-received");
        press(ui, A); press(ui, PLUS); idle(ui);                // nothing else works while receiving
        CHECK(rx.isOpen);
        press(ui, B); idle(ui);
        CHECK(!rx.isOpen && rx.closes == 1);
        CHECK(lists.listCount() == 3);
        rx.on = false; press(ui, A); idle(ui); shot("lists-offline"); press(ui, A); idle(ui); rx.on = true;
        ui.shutdown();
    }

    // Custom designs: the SD card's designs, the island flag and My Designs (pointers into a fake main.dat).
    {
        std::vector<uint8_t> slots(DESIGN_SLOTS * DESIGN_SIZE, 0), flag(DESIGN_SIZE, 0), edited(DESIGN_SLOTS, 1);
        const std::vector<uint8_t> old0 = makeDesign("Old shirt", "Marie", 1), old1 = makeDesign("Sign", "Marie", 0), flag0 = makeDesign("Island", "Marie", 1);
        memcpy(slots.data(), old0.data(), DESIGN_SIZE);
        memcpy(slots.data() + DESIGN_SIZE, old1.data(), DESIGN_SIZE);
        memcpy(flag.data(), flag0.data(), DESIGN_SIZE);
        const std::vector<uint8_t> slots0 = slots, flagOrig = flag, edited0 = edited;
        const std::string ddir = sd + "designs";
        const std::vector<uint8_t> heart = makeDesign("Heart", "Ana", 0), moon = makeDesign("Moon flag", "Ana", 2);
        CHECK(storeDesignFile(ddir, heart.data()) == "Heart.acnh" && storeDesignFile(ddir, moon.data()) == "Moon flag.acnh");
        { FILE* f = fopen((ddir + "/Zz pro.nhd").c_str(), "wb"); std::vector<uint8_t> pro(DESIGN_PRO_SIZE, 1); fwrite(pro.data(), 1, pro.size(), f); fclose(f); }
        EngineHooks hd = h;
        hd.designs = Designs(slots.data(), flag.data(), edited.data());
        hd.owner.valid = true;
        memcpy(hd.owner.town, "\x11\x22\x33\x44K\0i\0w\0i\0", 12);
        memcpy(hd.owner.player, "\x55\x66\x77\x88P\0i\0p\0", 10);
        hd.designsDir = ddir; hd.receiver = &rx;
        int applied = 0;
        hd.apply = [&]() { applied++; return ER_OK; };
        Ui ui; ui.init(ren, sd); ui.start(hd); idle(ui);
        press(ui, R, 3); idle(ui);                                // Pockets > Favorites > Catalog > Designs
        shot("designs");
        press(ui, DOWN); press(ui, Y); idle(ui);                  // Heart: Y puts it on the flag
        shot("designs-on-flag");
        CHECK(designName(flag.data()) == "Heart" && designAuthor(flag.data()) == "Pip" && memcmp(flag.data() + DESIGN_TOWN_OFF, "\x11\x22\x33\x44", 4) == 0);
        CHECK(memcmp(slots.data(), slots0.data(), slots.size()) == 0 && edited == edited0);   // only the flag
        press(ui, B); press(ui, DOWN); press(ui, A); idle(ui);    // back to the SD card list; Moon flag: its menu
        shot("designs-file-menu");
        press(ui, DOWN); press(ui, A); idle(ui);                  // Put in My Designs...: the first empty slot
        shot("designs-placing");
        press(ui, LEFT, 2); press(ui, A); idle(ui);               // slot 1 holds "Old shirt": asked first
        shot("designs-replace");
        CHECK(designName(slots.data()) == "Old shirt");
        press(ui, A); idle(ui);                                   // Replace
        CHECK(designName(slots.data()) == "Moon flag" && edited[0] == 0 && edited[1] == 1);
        CHECK(designHasClear(slots.data()) && slots[DESIGN_USAGE_OFF] == 0x02);
        press(ui, A); idle(ui);
        shot("designs-target-menu");
        press(ui, B); idle(ui);
        press(ui, PLUS); idle(ui);
        shot("review-designs");
        press(ui, UP, 2); press(ui, A); press(ui, A); idle(ui);   // the flag's row > Revert this change
        CHECK(memcmp(flag.data(), flagOrig.data(), DESIGN_SIZE) == 0 && designName(slots.data()) == "Moon flag");
        press(ui, B); idle(ui);
        press(ui, MINUS); press(ui, RIGHT); press(ui, A); idle(ui);   // Discard all: My Design 1 and its edited byte back
        CHECK(slots == slots0 && edited == edited0 && flag == flagOrig && applied == 0);
        // Receive a design from the page: kept on the SD card, nothing placed.
        press(ui, LEFT); press(ui, UP, 2); press(ui, A); idle(ui);   // to the SD card list, row 0: Receive
        CHECK(rx.isOpen && rx.kind == RK_DESIGN);
        shot("designs-receive");
        const size_t r0 = rx.replies.size();
        rx.inbox.push_back(b64(makeDesign("Star", "Leo", 2)));
        rx.inbox.push_back("not base64!");
        { std::vector<uint8_t> pro(DESIGN_PRO_SIZE, 1); rx.inbox.push_back(b64(pro)); }
        rx.inbox.push_back(b64(std::vector<uint8_t>(DESIGN_SIZE, 0)));
        idle(ui);
        CHECK(rx.replies.size() == r0 + 4 && rx.replies[r0].ok && !rx.replies[r0 + 1].ok && !rx.replies[r0 + 2].ok && !rx.replies[r0 + 3].ok);
        shot("designs-received");
        press(ui, B); idle(ui);
        CHECK(loadDesignFiles(ddir).size() == 4 && slots == slots0 && flag == flagOrig);
        shot("designs-after-receive");
        // Save to the SD card: what is on the island becomes a file.
        press(ui, RIGHT); press(ui, RIGHT); press(ui, A); press(ui, DOWN); press(ui, A); idle(ui);   // "Sign" (My Design 2)
        CHECK(fileSize((ddir + "/Sign.acnh").c_str()) == (long)DESIGN_SIZE);
        // An unusable file: Y and the menu say why.
        press(ui, LEFT, 2); press(ui, DOWN, 2); idle(ui);         // Zz pro.nhd
        press(ui, Y); idle(ui);
        shot("designs-pro-file");
        CHECK(slots == slots0 && flag == flagOrig);
        ui.shutdown();
    }

    // The island's other residents: the first one with ZL / ZR in the help bar, another one read-only.
    {
        EngineHooks h0 = h;
        h0.residents = { { 0, "Pierre" }, { 1, "Marie" }, { 3, "" } };
        int asked = -1;
        h0.selectResident = [&](int dir) { asked = dir; };
        Ui u0; u0.init(ren, sd); u0.start(h0); idle(u0);
        shot("residents-first");
        press(u0, ZR); idle(u0);
        CHECK(asked == 1);
        EngineHooks hv = h0;
        hv.resident = 1; hv.editSupported = false; hv.loanUnknown = true;
        u0.start(hv); idle(u0);
        shot("residents-view");
        press(u0, R, 4); idle(u0);                                    // Bells & Miles
        shot("residents-view-money");
        press(u0, L, 4); idle(u0);
        asked = -1; press(u0, ZR); idle(u0); CHECK(asked == 3);
        asked = -1; press(u0, ZL); idle(u0); CHECK(asked == 0);
        u0.shutdown();
    }

    // The Developer screen: the code in About, then its rows and buttons.
    {
        EngineHooks hd = h;
        hd.version = "1.5.0"; hd.commit = "4052818";
        hd.devInfo = [](std::vector<std::pair<std::string, std::string>>& rows) {
            rows = { { "Build", "1.5.0 \xC2\xB7 commit 4052818 \xC2\xB7 built Dec 17 2026" }, { "Channel", "Public releases" },
                     { "Installed", "by hand, sdmc:/switch/acnh_power_pockets/acnh_power_pockets.nro" }, { "Save", "3.0.x layout" },
                     { "Save root", "Villager1/, Photograph/, Villager0/, mainHeader.dat, main.dat, landname.dat" },
                     { "Residents", "Pierre (0), Gilles (1)" }, { "Hashes", "personal 2/2 \xC2\xB7 main 19/19 (resident 0, on the console)" },
                     { "Network", "connected" } };
        };
        int reports = 0;
        hd.devReport = [&]() { reports++; return true; };
        Ui ud; ud.init(ren, sd); ud.start(hd); idle(ud);
        press(ud, L); press(ud, DOWN, 4); press(ud, A); idle(ud);          // About
        const uint64_t code[] = { UP, UP, DOWN, DOWN, LEFT, RIGHT, LEFT, RIGHT, B, A };
        for (uint64_t k : code) press(ud, k);
        idle(ud);
        shot("developer");
        press(ud, LEFT, 3); press(ud, A); idle(ud);                        // Test builds: Off -> On
        CHECK(upd.test);
        shot("developer-test-on");
        press(ud, RIGHT, 2); press(ud, A); idle(ud);
        CHECK(reports == 1);
        press(ud, B); idle(ud);
        shot("about-testing");
        upd.test = false;
        press(ud, B); idle(ud);                                           // close About
        // The same code with the sticks, and with extra bits on each key: still opens it.
        press(ud, A); idle(ud);                                           // the cursor is still on About
        const uint64_t noisy[] = { HidNpadButton_StickLUp, HidNpadButton_Up | HidNpadButton_StickRUp, HidNpadButton_StickLDown, HidNpadButton_Down | HidNpadButton_ZL,
                                   HidNpadButton_StickRLeft, HidNpadButton_Right | HidNpadButton_StickLRight, HidNpadButton_Left, HidNpadButton_StickLRight,
                                   B | HidNpadButton_ZR, A };
        reports = 0;
        for (uint64_t k : noisy) press(ud, k);
        idle(ud);
        shot("developer-sticks");
        press(ud, LEFT); press(ud, A); idle(ud);                           // Write report: only the Developer screen has it
        CHECK(reports == 1);
        ud.shutdown();
    }

    // Installed by the Homebrew App Store: no updater, About says to update it there.
    {
        EngineHooks hs = h;
        hs.updater = nullptr; hs.fromStore = true;
        Ui us; us.init(ren, sd); us.start(hs); idle(us);
        press(us, L); press(us, DOWN, 4); press(us, A); idle(us);       // Pockets wraps to System, then About
        shot("about-store");
        press(us, A); idle(us);                                           // Close, the only button
        press(us, A); idle(us);
        us.shutdown();
    }

    ui.shutdown();
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
