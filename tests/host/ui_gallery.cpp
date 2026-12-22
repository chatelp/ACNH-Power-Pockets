// README screenshots: renders the REAL UI (source/pp_ui.cpp) on the host with a fake
// engine and a hand-picked pocket, and saves one clean picture per panel.
// Nothing here is a test; the checks live in ui_harness.cpp. Run through
// tests/host/ui_gallery.sh, which writes the PNG files into docs/screenshots/.
#define STB_IMAGE_IMPLEMENTATION
#include "../../source/stb_image.h"
#include "../../source/pp_ui.h"
#include <switch.h>

#include <SDL2/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <deque>
#include <functional>
#include <sys/stat.h>

using namespace pp;

static SDL_Surface* g_surf = nullptr;
static std::string g_out;

static void shot(const char* name) {
    std::string p = g_out + "/" + name + ".bmp";
    SDL_SaveBMP(g_surf, p.c_str());
    printf("  %s\n", name);
}
static void frame(Ui& ui, uint64_t down, uint64_t held) { ui.frame(down, held); SDL_Delay(1); }
static void press(Ui& ui, uint64_t b, int n = 1) { for (int i = 0; i < n; i++) { frame(ui, b, b); frame(ui, 0, 0); } }
static void idle(Ui& ui, int n = 4) { for (int i = 0; i < n; i++) frame(ui, 0, 0); }
// Lets the 3-second toast expire so it doesn't sit in the picture.
static void settle(Ui& ui) { for (int i = 0; i < 160; i++) { ui.frame(0, 0); SDL_Delay(20); } }

static uint16_t idOf(const std::vector<Item>& items, const char* name) {
    for (size_t i = 0; i < items.size(); i++) if (items[i].name == name) return (uint16_t)i;
    printf("  !! item not found: %s\n", name);
    return ID_EMPTY;
}
static void put(uint8_t* p, int slot, uint16_t id, uint16_t cnt) {
    uint8_t* r = p + (slot - 1) * 8; memset(r, 0, 8);
    r[0] = id & 0xFF; r[1] = id >> 8; r[4] = cnt & 0xFF; r[5] = cnt >> 8;
}
static void clearAll(uint8_t* p) { for (int s = 1; s <= 20; s++) put(p, s, ID_EMPTY, 0); }

static const char* FAV_NAMES[] = {
    "Nook Miles Ticket", "Bell bag", "Bell voucher", "99,000 Bells", "gold roses", "cherry-blossom petal",
    "star fragment", "large star fragment", "star wand", "gold nugget", "iron nugget", "pearl", "gold bars",
    "customization kit", "golden axe", "golden net", "golden rod", "golden shovel", "golden slingshot",
    "golden watering can", "crown (No Variations)", "royal crown (No Variations)",
    "apple", "cherry", "orange", "peach", "pear", "coconut",
    "potato", "carrot", "wheat", "sugarcane", "tomato", "orange pumpkin",
    "wood", "softwood", "hardwood", "stone", "clay", "tree branch", "bamboo piece",
    "fish bait", "medicine", "pitfall seed", "white wrapping paper", "sapling", "ladder", "vaulting pole", "fossil",
    "young spring bamboo", "pine cone", "acorn", "maple leaf", "summer shell", "snowflake", "large snowflake",
    "red ornament", "heart crystal",
    "golden toilet", "golden seat", "golden casket", "robot hero", "Nintendo Switch", "wobbling Zipper toy",
    "coelacanth", "stringfish", "golden trout", "barreleye", "golden stag" };
// A 680-byte design drawn by `kind`: 0 heart, 1 stripes, 2 moon (transparent), 3 cherry blossom,
// 4 checkerboard, 5 sun, 6 wave, 7 star.
static void putUtf16(uint8_t* d, uint32_t off, const char* s, int maxChars) {
    for (int i = 0; s[i] && i < maxChars; i++) { d[off + 2 * i] = (uint8_t)s[i]; d[off + 2 * i + 1] = 0; }
}
static std::vector<uint8_t> makeDesign(const char* name, const char* author, int kind) {
    std::vector<uint8_t> d(DESIGN_SIZE, 0);
    d[4] = 9;
    putUtf16(d.data(), DESIGN_NAME_OFF, name, 20);
    putUtf16(d.data(), DESIGN_TOWN_OFF + 4, "Kiwi", 10);
    putUtf16(d.data(), DESIGN_PLAYER_OFF + 4, author, 10);
    const uint8_t pal[30] = { 0xE0, 0x30, 0x40,  0xFF, 0xF4, 0xD0,  0x30, 0x60, 0xC0,  0xF0, 0xD0, 0x40,  0xF6, 0xB8, 0xC8,
                              0x6A, 0x3A, 0x2A,  0x40, 0xA0, 0x50,  0x2A, 0x2A, 0x3A,  0x9C, 0xD8, 0xF0,  0xF0, 0x80, 0x30 };
    memcpy(d.data() + DESIGN_PALETTE_OFF, pal, sizeof pal);
    bool clear = false;
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        const float cx = x - 15.5f, cy = y - 15.5f, r2 = cx * cx + cy * cy;
        int v;
        if (kind == 0) { const float fx = cx / 12.f, fy = (y - 13.f) / 12.f, q = fx * fx + fy * fy - 1; v = q * q * q - fx * fx * fy * fy * fy < 0 ? 0 : 1; }
        else if (kind == 1) v = (y / 8) % 2 ? 2 : 1;
        else if (kind == 2) { const int a = (x - 16) * (x - 16) + (y - 16) * (y - 16), b = (x - 22) * (x - 22) + (y - 12) * (y - 12); v = a < 140 && b >= 110 ? 3 : DESIGN_CLEAR; }
        else if (kind == 3) { const float ang = atan2f(cy, cx), rr = 11.f + 3.5f * cosf(5 * ang); v = r2 < 9 ? 3 : r2 < rr * rr ? 4 : 8; }
        else if (kind == 4) v = ((x / 4) + (y / 4)) % 2 ? 7 : 1;
        else if (kind == 5) { const float ang = atan2f(cy, cx); v = r2 < 64 ? 9 : (r2 < 196 && cosf(8 * ang) > 0.3f) ? 3 : 8; }
        else if (kind == 6) v = y > 16 + 4 * sinf(x / 3.f) ? 2 : (y > 12 + 4 * sinf(x / 3.f + 1) ? 8 : 1);
        else { const float ang = atan2f(cy, cx), rr = 8.f + 6.f * (0.5f + 0.5f * cosf(5 * ang + 1.57f)); v = r2 < rr * rr ? 3 : 7; }
        if (v == DESIGN_CLEAR) clear = true;
        designSetPixel(d.data(), x, y, v);
    }
    d[DESIGN_USAGE_OFF] = clear ? 0x02 : 0x00; d[DESIGN_USAGE_OFF + 1] = 0xEE;
    return d;
}

static const char* LOADOUT_NAMES[] = { "Mining", "Fishing", "Terraforming", "Custom 1", "Custom 2" };

int main(int argc, char** argv) {
    if (argc < 3) { printf("usage: ui_gallery <repo-root> <out-dir>\n"); return 2; }
    const std::string root = argv[1];
    g_out = argv[2];
    const std::string sd = g_out + "/sd/";
    const char* assets[] = { "font.ttf", "icon.png", "ui_icons.png", "author.png", "nonstackable.txt", "item_glyphs.png", "item_glyphs.txt", "item_stacks.txt", "item_collections.txt", "catalogue_ac.txt" };
    for (const char* a : assets) copyFile((root + "/assets/" + a).c_str(), (sd + a).c_str());

    std::vector<Item> items;
    FILE* it = fopen((root + "/assets/items.txt").c_str(), "rb");
    char line[256]; uint16_t id = 0;
    while (it && fgets(line, sizeof line, it)) {
        size_t n = strlen(line);
        while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        items.push_back({ id++, line });
    }
    if (it) fclose(it);
    auto I = [&](const char* name) { return idOf(items, name); };

    Favorites favs; StackRules stack; GlyphMap glyphs;
    remove((sd + "user_favorites.txt").c_str());
    favs.load(items, FAV_NAMES, (int)(sizeof(FAV_NAMES) / sizeof(FAV_NAMES[0])), sd + "user_favorites.txt");
    favs.add(I("red roses")); favs.add(I("sea bass")); favs.add(I("wood"));
    glyphs.build(items, (sd + "item_glyphs.txt").c_str());
    StackLimits limits; limits.load((sd + "item_stacks.txt").c_str(), items.size());
    stack.build(items, (sd + "nonstackable.txt").c_str(), &glyphs, &limits);
    ItemCollections cols; cols.load((sd + "item_collections.txt").c_str(), items);

    // The "console" pockets: a bit of everything, five free slots.
    uint8_t pockets[POCKETS_BYTES]; clearAll(pockets);
    put(pockets, 1, I("golden axe"), 0);          put(pockets, 2, I("fishing rod"), 0);
    put(pockets, 3, I("shovel"), 0);              put(pockets, 4, I("red roses"), 9);
    put(pockets, 5, I("white tulips"), 9);       put(pockets, 6, I("blue hyacinths"), 4);
    put(pockets, 7, I("cherry"), 9);             put(pockets, 8, I("peach"), 9);
    put(pockets, 9, I("sea bass"), 0);            put(pockets, 10, I("wood"), 29);
    put(pockets, 11, I("iron nugget"), 29);       put(pockets, 12, I("star fragment"), 4);
    put(pockets, 13, I("straw hat (Red)"), 0);    put(pockets, 14, I("denim jacket (Blue)"), 0);
    put(pockets, 15, I("rain boots (Yellow)"), 0);
    put(pockets, 16, I("100 turnips"), 3);                 // 4 bundles of 100
    uint32_t vals[4] = { 12345, 4800000, 230500, 98000 };

    uint8_t lo[POCKETS_BYTES];
    clearAll(lo);
    put(lo, 1, I("golden axe"), 0); put(lo, 2, I("shovel"), 0); put(lo, 3, I("iron nugget"), 29); put(lo, 4, I("wood"), 29);
    put(lo, 5, I("star fragment"), 4); put(lo, 6, I("cherry"), 9); put(lo, 11, I("pearl"), 2);
    loadoutWrite((sd + "l_0.dat").c_str(), lo);
    clearAll(lo);
    put(lo, 1, I("fishing rod"), 0); put(lo, 2, I("sea bass"), 0); put(lo, 3, I("peach"), 9);
    loadoutWrite((sd + "l_1.dat").c_str(), lo);
    for (int i = 2; i < 5; i++) remove((sd + "l_" + std::to_string(i) + ".dat").c_str());

    bool preEdit = false, applied = false;
    std::deque<std::string> keyboard;
    EngineHooks h;
    h.pockets = pockets; h.vals = vals; h.items = &items; h.favorites = &favs; h.stack = &stack; h.limits = &limits; h.glyphs = &glyphs;
    h.collections = &cols;
    h.saveReady = true; h.editSupported = true; h.loadoutNames = LOADOUT_NAMES; h.loadoutCount = 5;
    h.sdDir = sd; h.version = "1.5.0";
    struct NoUpdater : Updater {                             // only there so that the button shows
        ReleaseInfo rel;
        bool online() override { return false; }
        bool canInstall() override { return false; }
        void check() override {}
        void download() override {}
        void cancel() override {}
        void discard() override {}
        UpdateState state() override { return UPD_IDLE; }
        int percent() override { return 0; }
        UpdateError error() override { return UE_NONE; }
        const ReleaseInfo& release() override { return rel; }
        bool testChannel() override { return false; }
        void setTestChannel(bool) override {}
    } upd;
    h.updater = &upd;
    h.apply = [&]() { applied = true; return ER_OK; };
    h.restore = [&]() { return ER_OK; };
    TurnipWeek week; week.present = true; week.buy = 98; week.pattern = 1;
    week.saved.year = 2026; week.saved.month = 11; week.saved.day = 11; week.saved.hour = 9; week.saved.valid = true;
    { const uint32_t pr[14] = { 0, 0, 85, 80, 76, 72, 110, 160, 532, 201, 140, 90, 60, 50 }; memcpy(week.price, pr, sizeof pr); }
    h.turnips = [&](TurnipWeek& w) { w = week; return true; };
    h.clock = [&](GameDate& g, int& wd) { g = week.saved; g.hour = 14; wd = 3; return true; };
    h.doctor = [&]() { return ER_OK; };
    h.checkBackup = [&](bool) { return BC_OK; };
    h.writeSessionBackup = [&]() { preEdit = true; return true; };
    h.sessionToBackup = [&]() { return true; };
    h.info = [&](InfoData& d) {
        d.saveSizeOk = true; d.personalSize = 0x74A40; d.mainSize = 0x9B0E90;
        d.pRegOk = applied ? 1 : 2; d.pRegCount = 2; d.mRegOk = 19; d.mRegCount = 19; d.poisonAllZero = true;
        d.backupPersonal = d.backupMain = applied ? 1 : -1;
        d.sessionPersonal = d.sessionMain = preEdit ? 1 : -1;
    };
    h.keyboard = [&](const char*, const char* init) {
        if (keyboard.empty()) return std::string(init ? init : "");
        std::string s = keyboard.front(); keyboard.pop_front(); return s;
    };
    h.reloadLists = [&]() {};

    TTF_Init();
    g_surf = SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* ren = SDL_CreateSoftwareRenderer(g_surf);
    Ui ui;
    if (!ui.init(ren, sd)) { printf("font.ttf could not be loaded\n"); return 1; }
    ui.start(h);
    idle(ui);

    const uint64_t A = HidNpadButton_A, B = HidNpadButton_B, Y = HidNpadButton_Y, R = HidNpadButton_R, L = HidNpadButton_L,
                   UP = HidNpadButton_Up, DOWN = HidNpadButton_Down, LEFT = HidNpadButton_Left, RIGHT = HidNpadButton_Right,
                   PLUS = HidNpadButton_Plus, ZL = HidNpadButton_ZL, ZR = HidNpadButton_ZR;

    // Favorites: YOURS then BUILT-IN.
    press(ui, R); idle(ui);
    shot("favorites");

    // Take Nook Miles Ticket x10 (grouped order: the user's 3 favorites come first).
    int nmt = 3;
    { std::vector<std::string> builtin;
      for (size_t i = 0; i < favs.list().size(); i++) if (favs.list()[i].builtin) builtin.push_back(favs.list()[i].label);
      for (size_t i = 0; i < builtin.size(); i++) if (builtin[i] == "Nook Miles Ticket") nmt = 3 + (int)i; }
    press(ui, DOWN, nmt); press(ui, A); press(ui, DOWN); press(ui, A);     // "Take with quantity..."
    press(ui, UP); press(ui, A); idle(ui);                                 // 1 -> 10 (tickets stack to 10), back in Pockets
    press(ui, Y, 3);                                                       // three empty slots filled
    settle(ui);
    shot("pockets");

    // Action menu of an occupied slot (slot 4, red roses).
    press(ui, LEFT); press(ui, UP, 9); press(ui, DOWN, 3); idle(ui);
    press(ui, A); idle(ui);
    shot("slot-menu");
    press(ui, B); idle(ui);

    // Catalog search: one picture per kind of item, tinted with the item's color.
    press(ui, R, 2); idle(ui);
    keyboard.push_back("sneakers");
    press(ui, A); idle(ui);
    press(ui, DOWN, 2); idle(ui);
    shot("catalog");

    // Catalog collections: the Japanese traditional style, furniture only.
    press(ui, UP, 3); press(ui, RIGHT); press(ui, A); idle(ui);   // row 0, collection box, the list
    press(ui, A); press(ui, ZR); press(ui, DOWN, 2); idle(ui);    // Japanese, traditional > Furniture
    shot("collections");
    press(ui, ZL); idle(ui);

    // Bells & Miles: one value already changed, the number editor open on another.
    press(ui, R, 2); idle(ui);
    press(ui, Y); press(ui, RIGHT, 5); press(ui, A); idle(ui);             // wallet + 5,000
    press(ui, DOWN, 2); press(ui, Y); press(ui, UP, 2); idle(ui);          // Nook Miles + 200,000, editor open
    shot("bells-miles");
    press(ui, A); idle(ui);

    // Turnips: the week's prices read from the save (fake clock: Wednesday afternoon).
    press(ui, R); idle(ui);
    shot("turnips");

    // Loadouts with their preview.
    press(ui, R); idle(ui);
    shot("loadouts");

    // Review: everything that would be written, before » after.
    press(ui, PLUS); idle(ui);
    shot("review");

    // Apply (fake engine), then the System panel and its hold-to-confirm dialog.
    press(ui, A); idle(ui, 8);
    settle(ui);
    press(ui, R); idle(ui);
    shot("system");
    press(ui, DOWN, 4); press(ui, A); idle(ui);
    shot("about");
    press(ui, B); press(ui, UP, 4); idle(ui);
    press(ui, A); idle(ui);
    press(ui, RIGHT); idle(ui);
    for (int i = 0; i < 45; i++) { frame(ui, i == 0 ? A : 0, A); SDL_Delay(19); }   // ~0.9 s of the 1.5 s hold
    shot("danger-dialog");
    frame(ui, 0, 0); press(ui, B); idle(ui);

    (void)L;
    ui.shutdown();

    // The island's other residents (made-up names): another resident's pockets, read-only,
    // then X: "Edit Marie's pockets?", the app restarting on them.
    {
        uint8_t mp[POCKETS_BYTES]; clearAll(mp);
        put(mp, 1, I("golden net"), 0);     put(mp, 2, I("golden watering can"), 0);
        put(mp, 3, I("pear"), 9);           put(mp, 4, I("Nook Miles Ticket"), 9);
        put(mp, 5, I("gold nugget"), 4);    put(mp, 6, I("pink cosmos"), 9);
        put(mp, 7, I("orange pumpkin"), 9); put(mp, 8, I("large star fragment"), 0);
        uint32_t mv[4] = { 8400, 1250000, 61200, 0 };
        EngineHooks hv = h;
        hv.pockets = mp; hv.vals = mv;
        hv.residents = { { 0, "Sam" }, { 1, "Marie" } };
        hv.resident = 1; hv.editing = 0; hv.editSupported = false; hv.loanUnknown = true;
        hv.selectResident = [](int) {};
        hv.editResident = [](int) {};
        Ui uv; uv.init(ren, sd); uv.start(hv); idle(uv);
        shot("resident-view");
        press(uv, HidNpadButton_X); idle(uv);
        shot("resident-edit");
        uv.shutdown();
    }

    // Lists from catalogue.ac: Your lists, one list open, and the Receive screen.
    {
        struct ShowReceiver : Receiver {
            bool open(std::string& address, int& code, bool& offline, ReceiveKind) override { offline = false; address = "http://192.168.1.23:8080"; code = 4821; return true; }
            void close() override {}
            void poll(const std::function<ReceiveReply(const std::string&)>&) override {}
            bool lockedOut() override { return false; }
        } rx;
        ClothingIds clothing; clothing.load((sd + "catalogue_ac.txt").c_str());
        const std::string dir = sd + "lists";
        mkdir(dir.c_str(), 0777);
        FILE* lf = fopen((dir + "/catalogue-2026-11-26.json").c_str(), "wb");
        if (lf) {
            fprintf(lf, "{\"lists\":[{\"name\":\"Japanese bedroom\",\"items\":{\"%d\":1,\"%d\":1,\"%d\":1,\"%d\":2,\"%d\":1,\"%d\":1,\"%d\":2,\"%d\":4}},"
                        "{\"name\":\"Garden party\",\"items\":{\"%d\":1,\"%d\":4,\"%d\":2,\"%d\":6,\"%d\":2}}]}",
                    I("imperial bed"), I("imperial chest"), I("imperial low table"), I("imperial partition"), I("imperial decorative shelves"),
                    I("bamboo shelf"), I("bamboo stool"), I("paper lantern"),
                    I("outdoor picnic set"), I("tiki torch"), I("garden lantern"), I("rope fence"), I("stone lion-dog"));
            fclose(lf);
        }
        ImportedLists lists; lists.load(dir, items, clothing);
        EngineHooks hl = h;
        hl.receiver = &rx; hl.lists = &lists; hl.clothing = &clothing; hl.listsDir = dir;
        hl.info = [&](InfoData& d) {
            d.saveSizeOk = true; d.personalSize = 0x74A40; d.mainSize = 0x9B0E90;
            d.pRegOk = d.pRegCount = 2; d.mRegOk = d.mRegCount = 19; d.poisonAllZero = true;
            d.backupPersonal = d.backupMain = d.sessionPersonal = d.sessionMain = 1;
        };
        Ui ul; ul.init(ren, sd); ul.start(hl); idle(ul);
        press(ul, R, 2); press(ul, RIGHT); press(ul, A); press(ul, DOWN); idle(ul);
        shot("lists");
        press(ul, Y); idle(ul);
        shot("list-open");
        press(ul, UP); press(ul, RIGHT); press(ul, A); press(ul, UP); press(ul, A); idle(ul);
        shot("list-receive");
        press(ul, B); idle(ul);
        ul.shutdown();
    }

    // Designs: three on the SD card, the island flag and My Designs; one put on the flag (pending).
    {
        std::vector<uint8_t> slots(DESIGN_SLOTS * DESIGN_SIZE, 0), flag(DESIGN_SIZE, 0), edited(DESIGN_SLOTS, 1);
        const struct { const char* name; int kind; } mine[] = { { "Kimono", 3 }, { "Picnic", 4 }, { "Beach towel", 6 }, { "Sunny", 5 },
                                                                 { "Navy shirt", 1 }, { "Lucky star", 7 }, { "Path", 4 } };
        for (int i = 0; i < 7; i++) { const std::vector<uint8_t> d = makeDesign(mine[i].name, "Pierre", mine[i].kind); memcpy(slots.data() + i * DESIGN_SIZE, d.data(), DESIGN_SIZE); }
        { const std::vector<uint8_t> f = makeDesign("Island", "Pierre", 6); memcpy(flag.data(), f.data(), DESIGN_SIZE); }
        const std::string ddir = sd + "designs";
        storeDesignFile(ddir, makeDesign("Cherry blossom", "Ana", 3).data());
        storeDesignFile(ddir, makeDesign("Heart", "Ana", 0).data());
        storeDesignFile(ddir, makeDesign("Moon", "Leo", 2).data());
        EngineHooks hd = h;
        hd.designs = Designs(slots.data(), flag.data(), edited.data());
        hd.owner.valid = true;
        memcpy(hd.owner.player + 4, "P\0i\0e\0r\0r\0e\0", 12);
        hd.designsDir = ddir;
        hd.info = [&](InfoData& d) {
            d.saveSizeOk = true; d.personalSize = 0x74A40; d.mainSize = 0x9B0E90;
            d.pRegOk = d.pRegCount = 2; d.mRegOk = d.mRegCount = 19; d.poisonAllZero = true;
            d.backupPersonal = d.backupMain = d.sessionPersonal = d.sessionMain = 1;
        };
        Ui ud; ud.init(ren, sd); ud.start(hd); idle(ud);
        press(ud, R, 3); press(ud, DOWN); press(ud, Y); idle(ud);      // Cherry blossom on the flag
        settle(ud);
        shot("designs");
        ud.shutdown();
    }

    // Pockets with the two upgrades (40 slots): the grid grows to 4 columns.
    {
        uint8_t bag[POCKETS_BYTES]; clearAll(bag);
        put(bag, 1, I("iron nugget"), 29);   put(bag, 2, I("gold nugget"), 9);  put(bag, 3, I("clay"), 19);
        put(bag, 4, I("stone"), 29);         put(bag, 5, I("tree branch"), 14); put(bag, 6, I("hardwood"), 29);
        put(bag, 11, I("apple"), 9);         put(bag, 12, I("orange"), 9);      put(bag, 13, I("coconut"), 4);
        put(bag, 14, I("pumpkin start"), 0);
        EngineHooks h40 = h;
        h40.pockets = Pockets(pockets, bag, 40);
        h40.info = [&](InfoData& d) {
            d.saveSizeOk = true; d.personalSize = 0x74A40; d.mainSize = 0x9B0E90;
            d.pRegOk = d.pRegCount = 2; d.mRegOk = d.mRegCount = 19; d.poisonAllZero = true;
            d.backupPersonal = d.backupMain = d.sessionPersonal = d.sessionMain = 1;
        };
        Ui u40; u40.init(ren, sd); u40.start(h40); idle(u40);
        press(u40, RIGHT, 2); press(u40, DOWN, 3); idle(u40);
        settle(u40);
        shot("pockets-40");
        u40.shutdown();
    }

    // Demo animation frames (tests/host/ui_gallery.sh turns them into demo.gif / demo.mp4):
    // take Nook Miles Tickets x10 from Favorites, ten presses of Y, the Review, Apply.
    // Each frame is saved with how long it stays on screen, in its file name.
    {
        uint8_t dp[POCKETS_BYTES]; clearAll(dp);
        put(dp, 1, I("golden axe"), 0);   put(dp, 2, I("golden net"), 0);   put(dp, 3, I("golden rod"), 0);
        put(dp, 4, I("golden shovel"), 0); put(dp, 5, I("golden watering can"), 0); put(dp, 6, I("ladder"), 0);
        put(dp, 7, I("wood"), 29);        put(dp, 8, I("iron nugget"), 17); put(dp, 9, I("cherry"), 9);
        put(dp, 10, I("star fragment"), 4);
        uint32_t dv[4] = { 12345, 4800000, 230500, 98000 };
        bool dApplied = false;
        EngineHooks hd = h;
        hd.pockets = Pockets(dp); hd.vals = dv;
        hd.apply = [&]() { dApplied = true; return ER_OK; };
        hd.info = [&](InfoData& d) {
            d.saveSizeOk = true; d.personalSize = 0x74A40; d.mainSize = 0x9B0E90;
            d.pRegOk = d.pRegCount = 2; d.mRegOk = d.mRegCount = 19; d.poisonAllZero = true;
            d.backupPersonal = d.backupMain = d.sessionPersonal = d.sessionMain = 1;
        };
        Ui ud; ud.init(ren, sd); ud.start(hd); idle(ud);
        int n = 0;
        auto f = [&](int ms) {
            char name[64]; snprintf(name, sizeof name, "demo/%03d_%d", n++, ms);
            shot(name);
        };
        f(1400);                                                    // pockets, 10 free slots
        press(ud, R); idle(ud); f(900);                             // Favorites
        int yours = 0, nmtD = -1;
        for (size_t i = 0; i < favs.list().size(); i++) if (!favs.list()[i].builtin) yours++;
        { int k = 0; for (size_t i = 0; i < favs.list().size(); i++) if (favs.list()[i].builtin) { if (favs.list()[i].label == "Nook Miles Ticket") nmtD = yours + k; k++; } }
        press(ud, DOWN, nmtD); idle(ud); f(700);                    // on Nook Miles Ticket
        press(ud, A); idle(ud); f(800);                             // its menu
        press(ud, DOWN); press(ud, A); idle(ud); f(500);            // Take with quantity...
        press(ud, UP); idle(ud); f(900);                            // x10
        press(ud, A); idle(ud); f(900);                             // back in Pockets, holding x10
        press(ud, DOWN, 9); press(ud, RIGHT); press(ud, UP, 9); idle(ud);   // cursor on slot 11
        for (int k = 0; k < 10; k++) { press(ud, Y); idle(ud); f(k == 9 ? 1100 : 330); }
        press(ud, PLUS); idle(ud); f(2200);                         // Review: 10 changes, before >> after
        press(ud, A); idle(ud, 8); f(2200);                         // Apply: "Changes applied"
        if (!dApplied) printf("  !! demo: Apply was not reached\n");
        ud.shutdown();
    }
    return 0;
}
