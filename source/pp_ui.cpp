// ============================================================================
// ACNH Power Pockets - panel UI. Layout, colors and components follow
// docs/design/CHARTE.md; panels, buttons and flows follow docs/ux/UX_SPEC.md.
//
// Safety model ("BIOS"): every edit happens in memory (the 160-byte pocket
// buffer and g_vals). Nothing reaches the console save until Review > Apply,
// which calls the unchanged doSave() once through EngineHooks::apply. Restore
// and Save Doctor (direct NAND writes) live in the System panel behind a
// hold-to-confirm danger dialog and are blocked while changes are pending.
// ============================================================================
#include "pp_ui.h"
#include "pp_strings.h"

#include <switch.h>
#include "stb_image.h"

#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <algorithm>
#include <deque>
#include <cstdlib>

namespace pp {

// ------------------------------- theme tokens ------------------------------
namespace C {
static const SDL_Color bgLeaf      {0x7A,0xC1,0x43,255};
static const SDL_Color bgLeafDots  {0x6F,0xB7,0x39,255};
static const SDL_Color panel       {0xF8,0xF5,0xEC,255};
static const SDL_Color panelAlt    {0xF1,0xEB,0xDD,255};
static const SDL_Color sunken      {0xE6,0xDC,0xC3,255};
static const SDL_Color lineSoft    {0xDD,0xD0,0xB4,255};
static const SDL_Color wood        {0x7A,0x5C,0x3E,255};
static const SDL_Color woodDark    {0x5C,0x44,0x30,255};
static const SDL_Color woodInk     {0xEA,0xDF,0xC8,255};
static const SDL_Color woodMute    {0xA8,0x8C,0x6C,255};
static const SDL_Color textPrimary {0x5A,0x40,0x29,255};
static const SDL_Color textSecond  {0x7A,0x5C,0x3E,255};
static const SDL_Color inkStrong   {0x3B,0x2A,0x1A,255};
static const SDL_Color selectBg    {0x3F,0x7A,0x2E,255};
static const SDL_Color selectInk   {0xF8,0xF5,0xEC,255};
static const SDL_Color tabIdle     {0x8B,0x6B,0x47,255};
static const SDL_Color modified    {0xE8,0xA3,0x3D,255};
static const SDL_Color modifiedInk {0xA6,0x5F,0x00,255};
static const SDL_Color warn        {0xF2,0xC1,0x4E,255};
static const SDL_Color warnBg      {0xFC,0xEF,0xC7,255};
static const SDL_Color warnInk     {0x7A,0x4B,0x00,255};
static const SDL_Color error       {0xC0,0x39,0x2B,255};
static const SDL_Color errorBg     {0xF9,0xE1,0xDD,255};
static const SDL_Color errorInk    {0xA3,0x2F,0x23,255};
static const SDL_Color ok          {0x2E,0x7D,0x32,255};
static const SDL_Color disabledInk {0xB8,0xAC,0x98,255};
static const SDL_Color singleBg    {0xFC,0xE3,0xC2,255};
static const SDL_Color singleInk   {0x8C,0x3A,0x10,255};
static const SDL_Color veil        {0x2A,0x1E,0x12,153};
static const SDL_Color veilLight   {0x2A,0x1E,0x12, 80};
}

static const int LIST_X = 56, LIST_Y = 192, LIST_W = 1164, ROW_H = 40, ROW_PITCH = 44, ROWS = 8;
static const int GRID_Y = 188, CELL_H = 36, CELL_PITCH = 40, CELL_W = 576;
static const int DROW_H = 64, DROW_PITCH = 68;
static const uint32_t TOAST_MS = 3000, HOLD_CONFIRM_MS = 1500;
static const int ACCEL_FRAMES = 120;                    // ~2 s at 60 fps

enum Panel { P_POCKETS, P_FAVS, P_CATALOG, P_DESIGNS, P_MONEY, P_TURNIPS, P_LOADOUTS, P_SYSTEM, P_COUNT };
enum ToastKind { T_OK, T_INFO, T_WARN, T_ERR };
enum Icon { IC_STAR = 0, IC_CHECK, IC_WARN, IC_LOCK, IC_LOCK_LIGHT, IC_CROSS };

static std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap; va_start(ap, f); vsnprintf(buf, sizeof buf, f, ap); va_end(ap);
    return buf;
}
static const char* plural(int n) { return n == 1 ? "" : "s"; }

// ------------------------------ modal objects ------------------------------
struct MenuEntry {
    std::string label, detail, reason;
    bool enabled = true, destructive = false, isDefault = false;
    std::function<void()> run;
};
struct DialogButton {
    std::string label;
    bool destructive = false, hold = false;
    std::function<void()> run;
};
struct ReviewRow {
    int kind = 0;           // 0 header, 1 slot, 2 value, 3 design (idx: target)
    int slot = 0, idx = 0;
    uint16_t beforeId = ID_EMPTY, afterId = ID_EMPTY;
    std::string target, before, after;
};
struct Modal {
    enum Kind { MENU, STEPPER, DIALOG, REVIEW, WAIT, PROGRESS, RECEIVE } kind = MENU;
    std::string title, subtitle;
    // menu
    std::vector<MenuEntry> entries;
    int focus = 0;
    SDL_Rect anchor { 0, 0, 0, 0 };
    // stepper
    int64_t value = 0, minV = 0, maxV = 0, small = 1, big = 10, original = 0;
    bool money = false;
    std::function<void(int64_t)> onOk;
    // dialog
    std::vector<std::string> body;
    std::vector<DialogButton> buttons;
    int safe = 0;
    bool danger = false, about = false, dev = false;
    uint32_t holdStart = 0;
    bool holdArmed = false;
    float holdProgress = 0.f;
    // review
    std::vector<ReviewRow> rows;
    int rowFocus = -1;      // -1: in the button row
    int top = 0;
    // progress
    int percent = -1;       // -1: no bar
    // receive
    std::string address, status;
    int code = 0;
    ReceiveKind rx = RK_LIST;
};

struct Hand { bool valid = false; uint16_t id = ID_EMPTY; int qty = 1; };

struct Op {
    enum Kind { RECT, TEX } kind;
    SDL_Rect r;
    SDL_Color c;
    SDL_Texture* t;
    SDL_Rect src;
    bool hasSrc;
    bool mod;               // TEX only: multiply the texture by `c` (tinted glyph mask)
};

struct LoadoutInfo { bool exists = false, bad = false; int count = 0, slots = 0, lastUsed = 0; uint8_t data[ALL_SLOTS_BYTES]; };

// =============================== implementation ============================
struct Ui::Impl {
    SDL_Renderer* ren = nullptr;
    TTF_Font *fDisplay = nullptr, *fTitle = nullptr, *fBody = nullptr, *fSmall = nullptr, *fMicro = nullptr;
    SDL_Texture *appIcon = nullptr, *icons = nullptr, *bgTex = nullptr, *author = nullptr;
    SDL_Texture *glyphTex = nullptr;      // item_glyphs.png: 24x24 cells, rows = full color / tint mask / outlines
    int glyphCols = 0;
    bool glyphTintRows = false;
    std::string sdDir;
    EngineHooks* e = nullptr;

    Base base {};
    int panel = P_POCKETS;
    int focus[P_COUNT] = { 0 };
    std::deque<uint64_t> pressQueue;   // presses not handled yet (a blocking step started before them)
    int konami = 0;                 // progress of the code typed in About (Developer screen)
    Hand hand;
    bool backupTrusted = true, tainted = false, sessionWritten = false, quit = false, install = false;
    bool armed = false;                   // false until the buttons held at launch are released
    std::string query;
    std::vector<int> catAll;              // Catalog source: search results or a collection, A-Z
    std::vector<int> results;             // catAll through the ZL / ZR type filter (what the list shows)
    int  typeFilter = TF_ALL;
    int  collG = -1, collC = -1;          // the collection shown, -1 = none (search results)
    bool catCol = false;                  // row 0: the collection box has the cursor (else the search field)
    bool browsing = false;                // the collection list replaces the Catalog list
    int  browseFocus = 0;
    // Catalog groups: "Your lists" (catalogue.ac) first, then item_collections.txt.
    // In "Your lists", collection 0 is the Receive entry, then one per list or unreadable file.
    struct UserEntry { int kind; std::string file; int list; };   // kind: 0 receive, 1 list, 2 unreadable file
    std::vector<CollectionGroup> allG;
    std::vector<UserEntry> userEntries;
    bool userGroup = false;
    // Designs panel: zone 0 the designs on the SD card (row 0: Receive), zone 1 the island
    // (target 0..99 My Designs, 100 the flag). placing >= 0: a file waits for its target.
    DesignBase dbase;
    std::vector<DesignFile> dfiles;
    int dzone = 0, dtarget = DESIGN_FLAG, placing = -1;
    LoadoutInfo lo[8];
    InfoData info;
    bool infoValid = false;

    std::string toast;
    int toastKind = T_INFO;
    uint32_t toastUntil = 0;

    std::vector<Modal> modals;
    std::function<void()> pendingOp;
    int waitFrames = 0;

    int rep[4] = { 0, 0, 0, 0 };
    int holdDirFrames = 0;

    std::vector<Op> ops;
    std::vector<SDL_Texture*> owned;
    bool dirty = true;
    bool gaugeOn = false;
    SDL_Rect gaugeRect { 0, 0, 0, 0 };

    // ----------------------------- data helpers ----------------------------
    bool ready() const { return e && e->saveReady && e->pockets.main; }
    const std::vector<Item>& items() const { static std::vector<Item> none; return (e && e->items) ? *e->items : none; }
    bool itemsLoaded() const { return !items().empty(); }
    bool single(uint16_t id) const { return e && e->stack && e->stack->isSingle(id); }
    int  maxQty(uint16_t id) const { return e && e->stack ? e->stack->maxQty(id) : QTY_MAX; }
    bool overMax(uint16_t id, uint16_t raw) const { return e && e->stack && e->stack->overMax(id, raw); }
    // Detail-line note: "doesn't stack", "stacks to 30", or nothing when the limit is unknown.
    std::string stackNote(uint16_t id) const {
        if (single(id)) return S::DOESNT_STACK;
        int m = maxQty(id);
        return m < QTY_MAX || (e && e->limits && e->limits->maxOf(id) >= QTY_MAX) ? fmt(S::STACKS_TO_FMT, m) : std::string();
    }
    bool designsOn() const { return ready() && e->designs.valid() && dbase.valid; }
    int pendingDesignCount() const { return designsOn() ? pendingDesigns(dbase, e->designs) : 0; }
    int pending() const { return ready() ? pendingCount(base, e->pockets, e->vals) + pendingDesignCount() : 0; }
    // The loaded state becomes the reference (launch, after Apply, Restore or Doctor).
    void snapshotAll() {
        snapshotBase(base, e->pockets, e->vals);
        snapshotDesigns(dbase, e->designs);
    }

    std::string itemName(uint16_t id) const {
        if (id == ID_EMPTY) return S::EMPTY;
        const std::vector<Item>& it = items();
        if (id < it.size() && !it[id].name.empty()) return it[id].name;
        return fmt("ID %04X", (unsigned)id);
    }
    std::string qtyText(uint16_t id, uint16_t raw) const {
        if (single(id)) return std::string();      // +4 is a variant there, not a count
        return fmt("%s%d", S::TIMES, rawToQty(raw));
    }
    std::string slotText(const Pockets& pockets, int slot) const { return recText(readSlot(pockets, slot)); }
    std::string baseText(int slot) const { return recText(baseSlot(base, slot)); }
    std::string recText(SlotRec r) const {
        if (r.id == ID_EMPTY) return S::EMPTY;
        std::string q = qtyText(r.id, r.raw);
        return q.empty() ? itemName(r.id) : itemName(r.id) + " " + q;
    }
    std::string handText() const {
        if (!hand.valid) return std::string();
        if (single(hand.id)) return itemName(hand.id) + " (" + S::BADGE_SINGLE + ")";
        return fmt("%s %s%d", itemName(hand.id).c_str(), S::TIMES, hand.qty);
    }
    // ---- Other residents (read-only view) ----
    bool viewingOther() const { return e->resident != e->editing; }
    std::string residentName(int dir) const {
        for (const auto& r : e->residents) if (r.dir == dir) return r.name.empty() ? fmt("Resident %d", dir + 1) : r.name;
        return fmt("Resident %d", dir + 1);
    }
    std::string roError() const { return viewingOther() ? fmt(S::E_RO_RESIDENT_FMT, residentName(e->resident).c_str()) : std::string(S::E_RO); }
    // "Edit <name>'s pockets": the engine reads one resident per launch, so the app restarts.
    void askEditResident() {
        if (!viewingOther() || !e->editResident) return;
        if (pending() > 0) { setToast(T_WARN, S::T_RESIDENT_PENDING); return; }
        const int dir = e->resident;
        const std::string name = residentName(dir);
        Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::ED_TITLE_FMT, name.c_str());
        d.body.push_back(fmt(S::ED_B1_FMT, name.c_str()));
        if (dir != 0) d.body.push_back(S::ED_B2);
        DialogButton no; no.label = S::B_CANCEL; d.buttons.push_back(no);
        DialogButton go; go.label = S::B_RESTART; go.run = [this, dir]() { e->editResident(dir); quit = true; }; d.buttons.push_back(go);
        d.safe = 0; d.focus = 1;
        push(d);
    }
    void switchResident(int step) {
        const int n = (int)e->residents.size();
        if (n < 2 || !e->selectResident) return;
        if (pending() > 0) { setToast(T_WARN, S::T_RESIDENT_PENDING); return; }
        int at = 0;
        for (int i = 0; i < n; i++) if (e->residents[i].dir == e->resident) at = i;
        e->selectResident(e->residents[(at + step + n) % n].dir);
    }
    bool canEdit() {
        if (!ready()) return false;
        if (!e->editSupported) { showError(roError()); return false; }
        if (tainted) { showError(S::E_TAINTED); return false; }
        return true;
    }

    void setToast(int kind, const std::string& s) {
        toast = s; toastKind = kind; toastUntil = SDL_GetTicks() + TOAST_MS; dirty = true;
    }
    void showError(const std::string& msg, const char* title = S::D_ERR_TITLE) {
        Modal m; m.kind = Modal::DIALOG; m.title = title; m.body.push_back(msg);
        DialogButton b; b.label = S::B_OK; m.buttons.push_back(b); m.safe = 0; m.focus = 0;
        push(m);
    }
    void push(const Modal& m) { modals.push_back(m); dirty = true; }
    void popModal() { if (!modals.empty()) modals.pop_back(); dirty = true; }

    // ------------------------------- drawing -------------------------------
    void clearOps() {
        for (size_t i = 0; i < owned.size(); i++) SDL_DestroyTexture(owned[i]);
        owned.clear(); ops.clear();
        gaugeOn = false;
    }
    void fill(SDL_Rect r, SDL_Color c) { ops.push_back({ Op::RECT, r, c, nullptr, { 0, 0, 0, 0 }, false, false }); }
    // Chamfered corners: 2 rects (k <= 4) or a 3-step stair (k > 4). CHARTE 6.1.
    void fillRound(SDL_Rect a, int k, SDL_Color c) {
        if (k <= 0) { fill(a, c); return; }
        if (k <= 4) {
            fill({ a.x + k, a.y, a.w - 2 * k, a.h }, c);
            fill({ a.x, a.y + k, a.w, a.h - 2 * k }, c);
            return;
        }
        fill({ a.x + k, a.y, a.w - 2 * k, a.h }, c);
        fill({ a.x + k / 3, a.y + k / 3, a.w - 2 * (k / 3), a.h - 2 * (k / 3) }, c);
        fill({ a.x, a.y + k, a.w, a.h - 2 * k }, c);
    }
    void frameRect(SDL_Rect a, int t, SDL_Color c) {
        fill({ a.x, a.y, a.w, t }, c); fill({ a.x, a.y + a.h - t, a.w, t }, c);
        fill({ a.x, a.y, t, a.h }, c); fill({ a.x + a.w - t, a.y, t, a.h }, c);
    }
    int textWidth(TTF_Font* f, const std::string& s) {
        int w = 0, h = 0;
        if (f && !s.empty()) TTF_SizeUTF8(f, s.c_str(), &w, &h);
        return w;
    }
    int fontH(TTF_Font* f) { return f ? TTF_FontHeight(f) : 0; }
    // Measured truncation with an ellipsis (CHARTE 3.3), UTF-8 safe.
    std::string fit(TTF_Font* f, const std::string& s, int maxW) {
        if (textWidth(f, s) <= maxW) return s;
        std::string t = s;
        while (!t.empty()) {
            size_t n = t.size() - 1;
            while (n > 0 && ((unsigned char)t[n] & 0xC0) == 0x80) n--;
            t.erase(n);
            if (textWidth(f, t + S::ELLIPSIS) <= maxW) return t + S::ELLIPSIS;
        }
        return S::ELLIPSIS;
    }
    // Returns the drawn width.
    int text(TTF_Font* f, const std::string& s, SDL_Color c, int x, int y) {
        if (!f || s.empty()) return 0;
        SDL_Surface* surf = TTF_RenderUTF8_Blended(f, s.c_str(), c);
        if (!surf) return 0;
        SDL_Texture* t = SDL_CreateTextureFromSurface(ren, surf);
        int w = surf->w, h = surf->h;
        SDL_FreeSurface(surf);
        if (!t) return 0;
        owned.push_back(t);
        ops.push_back({ Op::TEX, { x, y, w, h }, c, t, { 0, 0, 0, 0 }, false, false });
        return w;
    }
    int textR(TTF_Font* f, const std::string& s, SDL_Color c, int right, int y) {
        int w = textWidth(f, s);
        text(f, s, c, right - w, y);
        return w;
    }
    void textC(TTF_Font* f, const std::string& s, SDL_Color c, SDL_Rect r) {
        int w = textWidth(f, s);
        text(f, s, c, r.x + (r.w - w) / 2, r.y + (r.h - fontH(f)) / 2);
    }
    int textMid(TTF_Font* f, const std::string& s, SDL_Color c, int x, SDL_Rect row) {
        return text(f, s, c, x, row.y + (row.h - fontH(f)) / 2);
    }
    // Item pictures are optional: without item_glyphs.png / item_glyphs.txt the layout is
    // the plain one (names start where the picture would be).
    bool glyphsOn() const { return glyphTex && glyphCols > 0 && e && e->glyphs && e->glyphs->loaded(); }
    int nameShift() const { return glyphsOn() ? 28 : 0; }
    void glyph(uint16_t id, int x, int y) {
        if (!glyphsOn() || id == ID_EMPTY) return;
        int g = e->glyphs->glyphOf(id);
        if (g < 0 || g >= glyphCols) g = 0;
        uint32_t rgb = 0;
        if (glyphTintRows && e->glyphs->colorOf(id, rgb)) {
            SDL_Color tint = { (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255 };
            ops.push_back({ Op::TEX, { x, y, 24, 24 }, tint, glyphTex, { g * 24, 24, 24, 24 }, true, true });
            ops.push_back({ Op::TEX, { x, y, 24, 24 }, C::panel, glyphTex, { g * 24, 48, 24, 24 }, true, false });
        } else {
            ops.push_back({ Op::TEX, { x, y, 24, 24 }, C::panel, glyphTex, { g * 24, 0, 24, 24 }, true, false });
        }
    }
    void icon(int idx, int x, int y, int size = 20) {
        if (!icons) return;
        ops.push_back({ Op::TEX, { x, y, size, size }, C::panel, icons, { idx * 24, 0, 24, 24 }, true, false });
    }
    // Badge pill (CHARTE 6.6). Returns its width.
    int badge(const std::string& s, SDL_Color bg, SDL_Color ink, int x, int y) {
        int w = textWidth(fMicro, s) + 16;
        fillRound({ x, y, w, 24 }, 2, bg);
        textC(fMicro, s, ink, { x, y, w, 24 });
        return w;
    }
    int badgeWidth(const std::string& s) { return textWidth(fMicro, s) + 16; }
    int favMark(int x, int y) {          // star icon, or the FAV pill when ui_icons.png is missing
        if (icons) { icon(IC_STAR, x, y); return 20; }
        return badge(S::BADGE_FAV, C::sunken, C::textPrimary, x, y - 2);
    }
    void keycap(const char* label, int x, int y, bool round, bool off) {
        SDL_Rect r = { x, y, round ? 32 : 40, 32 };
        fillRound(r, round ? 8 : 4, off ? C::woodDark : C::panel);
        textC(fSmall, label, off ? C::woodInk : C::woodDark, r);
    }

    // --------------------------------- frame -------------------------------
    void rebuild() {
        clearOps();
        // Background + dots
        fill({ 0, 0, 1280, 720 }, C::bgLeaf);
        if (!bgTex) for (int y = 20; y < 720; y += 48) for (int x = 20; x < 1280; x += 48) fill({ x, y, 8, 8 }, C::bgLeafDots);
        fill({ 32, 24, 1216, 672 }, C::panel);
        drawHeader();
        if (!ready()) { drawFatal(); drawHelp(); drawModals(); return; }
        bool review = !modals.empty() && modals[0].kind == Modal::REVIEW;
        if (review) drawReviewScreen(modals[0]);
        else {
            drawTabs();
            switch (panel) {
                case P_POCKETS: drawPockets(); break;
                case P_FAVS: drawFavorites(); break;
                case P_CATALOG: drawCatalog(); break;
                case P_DESIGNS: drawDesigns(); break;
                case P_MONEY: drawMoney(); break;
                case P_TURNIPS: drawTurnips(); break;
                case P_LOADOUTS: drawLoadouts(); break;
                default: drawSystem(); break;
            }
        }
        drawStatus();
        drawModals();
        drawHelp();
    }

    void drawHeader() {
        fill({ 32, 24, 1216, 64 }, C::wood);
        if (appIcon) ops.push_back({ Op::TEX, { 48, 32, 48, 48 }, C::panel, appIcon, { 0, 0, 0, 0 }, false, false });
        text(fDisplay, S::APP_TITLE, C::selectInk, 112, 24 + (64 - fontH(fDisplay)) / 2);
        if (!ready()) return;
        int n = pending();
        int right = 1232;
        // Pending chip
        std::string chip = n ? fmt(S::CHIP_CHANGES_FMT, n, plural(n)) : std::string(S::CHIP_UPTODATE);
        int cw = textWidth(fSmall, chip) + (n ? 48 : (icons ? 52 : 24));
        SDL_Rect cr = { right - cw, 36, cw, 40 };
        fillRound(cr, 4, n ? C::modified : C::ok);
        if (n) {
            fill({ cr.x + 16, cr.y + 16, 8, 8 }, C::inkStrong);
            text(fSmall, chip, C::inkStrong, cr.x + 32, cr.y + (40 - fontH(fSmall)) / 2);
        } else {
            int tx = cr.x + 12;
            if (icons) { icon(IC_CHECK, tx, cr.y + 10); tx += 28; }
            text(fSmall, chip, C::selectInk, tx, cr.y + (40 - fontH(fSmall)) / 2);
        }
        // Holding
        std::string h = hand.valid ? fmt(S::HOLDING_FMT, fit(fSmall, handText(), 460).c_str()) : std::string(S::HOLDING_NONE);
        int hw = textR(fSmall, h, hand.valid ? C::selectInk : C::woodInk, cr.x - 24, 24 + (64 - fontH(fSmall)) / 2);
        if (hand.valid) glyph(hand.id, cr.x - 24 - hw - 32, 24 + 20);
    }

    bool panelHasPending(int p) const {
        if (!ready()) return false;
        if (p == P_POCKETS) return pendingPockets(base, e->pockets) > 0;
        if (p == P_MONEY) return pendingVals(base, e->vals) > 0;
        if (p == P_DESIGNS) return pendingDesignCount() > 0;
        return false;
    }

    void drawTabs() {
        fill({ 32, 88, 1216, 56 }, C::woodDark);
        keycap("L", 48, 100, false, !modals.empty());
        keycap("R", 1192, 100, false, !modals.empty());
        for (int i = 0; i < P_COUNT; i++) {
            bool act = i == panel;
            SDL_Rect r = act ? SDL_Rect{ 104 + i * 135, 92, 131, 52 } : SDL_Rect{ 104 + i * 135, 96, 131, 48 };
            fill({ r.x + 4, r.y, r.w - 8, r.h }, act ? C::panel : C::tabIdle);
            fill({ r.x, r.y + 4, r.w, r.h - 4 }, act ? C::panel : C::tabIdle);
            const int tw = textWidth(fSmall, S::TAB[i]);
            const bool dot = panelHasPending(i), beside = dot && tw + 20 <= r.w - 12;   // a long label: the dot goes in the corner
            const int tx = r.x + (r.w - tw) / 2 - (beside ? 10 : 0);
            text(fSmall, S::TAB[i], act ? C::woodDark : C::selectInk, tx, r.y + (r.h - fontH(fSmall)) / 2);
            if (beside) fill({ tx + tw + 12, r.y + r.h / 2 - 4, 8, 8 }, C::modified);
            else if (dot) fill({ r.x + r.w - 14, r.y + 6, 8, 8 }, C::modified);
        }
    }

    void contextBanner(const std::string& left, const std::string& right = std::string(), bool warnStyle = false) {
        if (warnStyle) {
            fillRound({ 56, 150, 1168, 32 }, 4, C::warnBg);
            int x = 68;
            if (icons) { icon(IC_WARN, x, 156); x += 28; }
            text(fSmall, left, C::warnInk, x, 150 + (32 - fontH(fSmall)) / 2);
            return;
        }
        text(fSmall, left, C::textSecond, 56, 152);
        if (!right.empty()) textR(fSmall, right, C::textSecond, 1224, 152);
    }
    // Degraded-mode banner (items.txt missing / read-only) takes precedence.
    bool degradedBanner() {
        if (!e->editSupported) {
            if (viewingOther()) contextBanner(fmt(S::RO_RESIDENT_FMT, residentName(e->resident).c_str()), "", true);
            else contextBanner(S::RO_BANNER, "", true);
            return true;
        }
        if (hashStale()) { contextBanner(S::STALE_BANNER, "", true); return true; }
        if (!itemsLoaded()) { contextBanner(S::NO_ITEMS_BANNER, "", true); return true; }
        return false;
    }

    void pager(int page, int pages) {
        if (pages <= 1) return;
        static const int MAX_DOTS = 40;                        // beyond that the dots would run off the panel
        if (pages <= MAX_DOTS) {
            int total = pages * 16 - 8;
            int x0 = 640 - total / 2;
            for (int i = 0; i < pages; i++) fill({ x0 + i * 16, 564, 8, 8 }, i == page ? C::wood : C::lineSoft);
        }
        textR(fSmall, fmt("Page %d/%d", page + 1, pages), C::textSecond, 1220, 556);
    }

    // List row background (CHARTE 6.3). Returns the row rect.
    SDL_Rect listRow(int i, bool focused, bool zebra, bool modifiedTab) {
        SDL_Rect r = { LIST_X, LIST_Y + i * ROW_PITCH, LIST_W, ROW_H };
        if (focused) fillRound(r, 4, C::selectBg);
        else if (zebra) fillRound(r, 4, C::panelAlt);
        if (modifiedTab) fill({ r.x, r.y, 8, r.h }, C::modified);
        return r;
    }
    SDL_Rect doubleRow(int i, int y0, int w, bool focused, bool modifiedTab) {
        SDL_Rect r = { LIST_X, y0 + i * DROW_PITCH, w, DROW_H };
        fillRound(r, 4, focused ? C::selectBg : (i % 2 ? C::panelAlt : C::panel));
        if (modifiedTab) fill({ r.x, r.y, 8, r.h }, C::modified);
        return r;
    }

    // ------------------------------- Pockets -------------------------------
    // The grid has one column of 10 per row of the game's inventory: 2, 3 or 4 columns.
    int gridCols() const { return e->pockets.count / 10; }
    SDL_Rect slotRect(int s) const {
        const int cols = gridCols(), gap = 16, w = (1168 - (cols - 1) * gap) / cols;
        const int col = (s - 1) / 10, row = (s - 1) % 10;
        return { 56 + col * (w + gap), GRID_Y + row * CELL_PITCH, w, CELL_H };
    }
    void drawPockets() {
        const Pockets& p = e->pockets;
        if (!degradedBanner()) {
            int changed = pendingPockets(base, p);
            std::string who = e->residents.size() > 1 ? residentName(e->resident) + S::DOT : std::string();
            contextBanner(who + fmt("%d slots \xC2\xB7 %d used \xC2\xB7 %d changed", p.count, countItems(p), changed),
                          hand.valid ? "Y places in the next empty slot" : "Take an item in Favorites or Catalog (R)");
        }
        int f = focus[P_POCKETS];
        const bool narrow = gridCols() > 2;
        TTF_Font* nameFont = gridCols() > 3 ? fSmall : fBody;
        for (int s = 1; s <= p.count; s++) {
            SDL_Rect r = slotRect(s);
            bool foc = (s - 1) == f;
            bool mod = slotModified(base, p, s);
            SlotRec rec = readSlot(p, s);
            bool empty = rec.id == ID_EMPTY;
            SDL_Color ink = foc ? C::selectInk : C::textPrimary;
            if (foc) fillRound(r, 4, C::selectBg);
            else if (empty) { fillRound(r, 4, C::panel); frameRect(r, 2, C::lineSoft); }
            else fillRound(r, 4, C::panelAlt);
            SDL_Rect pill = { r.x, r.y, 44, CELL_H };
            fillRound(pill, 4, mod ? C::modified : (foc ? C::selectBg : C::sunken));
            textC(fSmall, fmt("%d", s), mod ? C::inkStrong : (foc ? C::selectInk : C::textSecond), pill);
            if (empty) { textMid(nameFont, S::EMPTY, foc ? C::selectInk : C::disabledInk, r.x + 56, r); continue; }
            // Right side: quantity, then badges to its left.
            int rx = r.x + r.w - 16;
            std::string q = qtyText(rec.id, rec.raw);
            if (!q.empty()) {
                rx -= textR(fSmall, q, foc ? C::selectInk : C::textSecond, rx, r.y + (CELL_H - fontH(fSmall)) / 2) + 8;
                // More than the game's stack limit: shown as-is, flagged, never changed by itself.
                if (overMax(rec.id, rec.raw)) {
                    if (icons) { icon(IC_WARN, rx - 20, r.y + 8); rx -= 28; }
                }
            }
            // Narrow columns (30 or 40 slots): the 1/slot badge and the star make room for the
            // name; the detail line still says "doesn't stack" and the Favorites panel has the star.
            if (single(rec.id) && !narrow) { int bw = badgeWidth(S::BADGE_SINGLE); badge(S::BADGE_SINGLE, C::singleBg, C::singleInk, rx - bw, r.y + 6); rx -= bw + 8; }
            if (e->favorites && e->favorites->isFav(rec.id) && !narrow) { rx -= 20; favMark(rx, r.y + 8); rx -= 8; }
            glyph(rec.id, r.x + 52, r.y + 6);
            const int nx = r.x + 56 + nameShift();
            textMid(nameFont, fit(nameFont, itemName(rec.id), rx - nx - 8), ink, nx, r);
        }
    }
    std::string pocketsDetail() {
        int s = focus[P_POCKETS] + 1;
        SlotRec r = readSlot(e->pockets, s);
        std::string d = fmt(S::SLOT_DETAIL_FMT, s);
        if (r.id != ID_EMPTY) {
            d += S::DOT + itemName(r.id) + S::DOT + fmt("0x%04X", (unsigned)r.id);
            std::string q = qtyText(r.id, r.raw);
            if (!q.empty()) d += S::DOT + q;
            if (overMax(r.id, r.raw)) d += S::DOT + fmt(S::OVER_MAX_FMT, maxQty(r.id));
            else { std::string n = stackNote(r.id); if (!n.empty()) d += S::DOT + n; }
            if (single(r.id) && r.raw) d += S::DOT + fmt(S::VARIANT_FMT, (int)r.raw);
        } else d += S::DOT + std::string(S::EMPTY);
        if (slotModified(base, e->pockets, s)) d += S::DOT + std::string("was ") + baseText(s);
        if (s > SLOT_COUNT) d += S::DOT + std::string(S::BAG_SLOT);
        return d;
    }
    void pocketsInput(uint64_t down, uint64_t nav) {
        int& f = focus[P_POCKETS];
        if (f >= e->pockets.count) f = 0;
        if (down & (HidNpadButton_ZL | HidNpadButton_ZR)) { switchResident((down & HidNpadButton_ZR) ? 1 : -1); return; }
        if (down & HidNpadButton_X) { askEditResident(); return; }
        int col = f / 10, row = f % 10;
        if ((nav & HidNpadButton_AnyUp) && row > 0) { f--; dirty = true; }
        if ((nav & HidNpadButton_AnyDown) && row < 9) { f++; dirty = true; }
        if ((nav & HidNpadButton_AnyLeft) && col > 0) { f -= 10; dirty = true; }
        if ((nav & HidNpadButton_AnyRight) && col < gridCols() - 1) { f += 10; dirty = true; }
        if (down & HidNpadButton_Y) pocketsQuick(f + 1);
        else if (down & HidNpadButton_A) pocketsMenu(f + 1);
    }
    void placeNext(int fromSlot) {
        if (!canEdit()) return;
        if (!hand.valid) { setToast(T_INFO, S::T_NOTHING_HELD); return; }
        int s = nextEmptySlot(e->pockets, fromSlot);
        if (s < 0) { setToast(T_WARN, S::T_FULL); return; }
        if (!placeInEmpty(e->pockets, s, hand.id, placeRaw(single(hand.id), hand.qty))) { setToast(T_ERR, S::T_BAD_ID); return; }
        int n = nextEmptySlot(e->pockets, s);
        focus[P_POCKETS] = (n > 0 ? n : s) - 1;
        setToast(T_INFO, fmt(S::T_PLACED_FMT, handText().c_str(), s));
    }
    void takeFromSlot(int slot) {
        SlotRec r = readSlot(e->pockets, slot);
        if (r.id == ID_EMPTY) return;
        int q = std::max(QTY_MIN, std::min(maxQty(r.id), rawToQty(r.raw)));
        setHand(r.id, q, false);
    }
    void setHand(uint16_t id, int qty, bool goPockets) {
        const int cap = maxQty(id);
        hand.valid = true; hand.id = id; hand.qty = std::max(QTY_MIN, std::min(cap, qty));
        if (goPockets) panel = P_POCKETS;
        if (qty > cap && single(id)) setToast(T_WARN, S::T_QTY_ONE);
        else if (qty > cap) setToast(T_WARN, fmt(S::T_QTY_CAP_FMT, cap));
        else setToast(T_INFO, fmt(S::T_HOLDING_FMT, handText().c_str()));
    }
    void pocketsQuick(int slot) {
        if (hand.valid) { placeNext(slot); return; }
        if (!slotEmpty(e->pockets, slot)) { takeFromSlot(slot); return; }
        setToast(T_INFO, S::T_NOTHING_HELD);
    }
    // `maxV` is the item's largest stack (StackRules::maxQty). `was` is shown as the
    // current value (0 = `initial`): the real count of a stack above the limit.
    void openQtyStepper(const std::string& title, int initial, int maxV, std::function<void(int64_t)> ok, int was = 0) {
        Modal m; m.kind = Modal::STEPPER; m.title = title;
        m.value = std::max(QTY_MIN, std::min(maxV, initial));
        m.original = was > 0 ? was : m.value;
        m.minV = QTY_MIN; m.maxV = maxV; m.small = 1; m.big = 10; m.money = false;
        m.onOk = ok;
        push(m);
    }
    void pocketsMenu(int slot) {
        Modal m; m.kind = Modal::MENU;
        SlotRec r = readSlot(e->pockets, slot);
        bool occ = r.id != ID_EMPTY;
        m.title = fmt(S::SLOT_DETAIL_FMT, slot) + S::DOT + slotText(e->pockets, slot);
        int empties = countEmpty(e->pockets);
        MenuEntry pl; pl.label = S::M_PLACE_NEXT; pl.detail = hand.valid ? handText() : std::string();
        pl.enabled = hand.valid && empties > 0; pl.reason = !hand.valid ? S::R_NOTHING_HELD : S::R_NO_EMPTY;
        pl.run = [this, slot]() { placeNext(slot); };
        MenuEntry tk; tk.label = S::M_TAKE; tk.enabled = occ; tk.reason = S::R_SLOT_EMPTY;
        tk.run = [this, slot]() { takeFromSlot(slot); };
        // The default entry (first, Y keycap) is always what Y does here.
        if (hand.valid || !occ) { pl.isDefault = true; m.entries.push_back(pl); }
        else { tk.isDefault = true; m.entries.push_back(tk); }
        MenuEntry fe; fe.label = fmt(S::M_FILL_EMPTY_FMT, empties); fe.enabled = hand.valid && empties > 0;
        fe.reason = !hand.valid ? S::R_NOTHING_HELD : S::R_NO_EMPTY;
        fe.run = [this]() { confirmFill(); };
        m.entries.push_back(fe);
        if (hand.valid || !occ) m.entries.push_back(tk);
        MenuEntry qt; qt.label = S::M_QTY; qt.enabled = occ && !single(r.id);
        qt.reason = !occ ? S::R_SLOT_EMPTY : S::R_SINGLE;
        if (occ && !single(r.id)) qt.detail = qtyText(r.id, r.raw);
        qt.run = [this, slot, r]() {
            if (!canEdit()) return;
            const int shown = std::max(QTY_MIN, std::min(maxQty(r.id), rawToQty(r.raw)));
            // Confirming without moving is not a change, except for a stack above the
            // item's limit: the stepper starts at the limit and confirming writes it.
            const bool over = overMax(r.id, r.raw);
            openQtyStepper(std::string(S::M_QTY) + " " + itemName(r.id), shown, maxQty(r.id),
                           [this, slot, shown, over](int64_t v) { if ((int)v != shown || over) setSlotRaw(e->pockets, slot, qtyToRaw((int)v)); dirty = true; },
                           rawToQty(r.raw));
        };
        m.entries.push_back(qt);
        MenuEntry hq; hq.label = S::M_HELD_QTY; hq.enabled = hand.valid && !single(hand.id);
        hq.reason = !hand.valid ? S::R_NOTHING_HELD : S::R_SINGLE;
        if (hq.enabled) hq.detail = fmt("%s%d", S::TIMES, hand.qty);
        hq.run = [this]() {
            openQtyStepper(S::M_HELD_QTY, hand.qty, maxQty(hand.id), [this](int64_t v) { hand.qty = (int)v; dirty = true; });
        };
        m.entries.push_back(hq);
        MenuEntry id; id.label = S::M_ENTER_ID;
        id.run = [this]() {
            std::string s = e->keyboard ? e->keyboard(S::KB_ENTER_ID, "") : std::string();
            uint16_t v = 0;
            if (s.empty()) return;
            if (!parseHexId(s, v) || !validPlaceId(v)) { setToast(T_WARN, S::T_BAD_ID); return; }
            setHand(v, hand.valid ? hand.qty : 1, false);
        };
        m.entries.push_back(id);
        bool fav = occ && e->favorites && e->favorites->isFav(r.id);
        MenuEntry fv; fv.label = fav ? favRemoveLabel(r.id) : S::M_ADD_FAV;
        fv.enabled = occ && itemsLoaded(); fv.reason = !occ ? S::R_SLOT_EMPTY : S::R_NO_ITEMS;
        fv.run = [this, r, fav]() { if (fav) confirmUnfav(r.id); else addFav(r.id); };
        m.entries.push_back(fv);
        MenuEntry rv; rv.label = S::M_REVERT; rv.enabled = slotModified(base, e->pockets, slot); rv.reason = S::R_NOT_MODIFIED;
        if (rv.enabled) rv.detail = "was " + baseText(slot);
        rv.run = [this, slot]() { revertSlot(base, e->pockets, slot); setToast(T_INFO, S::T_REVERTED); };
        m.entries.push_back(rv);
        MenuEntry cl; cl.label = S::M_CLEAR; cl.destructive = true; cl.enabled = occ; cl.reason = S::R_SLOT_EMPTY;
        cl.run = [this, slot]() {
            if (!canEdit()) return;
            if (clearSlot(e->pockets, slot)) setToast(T_INFO, fmt(S::T_CLEARED_FMT, slot));
        };
        m.entries.push_back(cl);
        { SDL_Rect sr = slotRect(slot); m.anchor = { std::min(sr.x, 648), sr.y, std::max(sr.w, CELL_W), sr.h }; }
        push(m);
    }
    void confirmFill() {
        if (!canEdit() || !hand.valid) return;
        int n = countEmpty(e->pockets);
        if (n == 0) { setToast(T_WARN, S::T_FULL); return; }
        Modal m; m.kind = Modal::DIALOG; m.title = S::D_FILL_TITLE;
        m.body.push_back(fmt(S::D_FILL_BODY_FMT, n, plural(n), handText().c_str()));
        DialogButton no; no.label = S::B_NO;
        DialogButton yes; yes.label = S::B_FILL;
        yes.run = [this]() {
            int filled = 0;
            uint16_t raw = placeRaw(single(hand.id), hand.qty);
            for (int s = 1; s <= e->pockets.count; s++) if (placeInEmpty(e->pockets, s, hand.id, raw)) filled++;
            setToast(T_INFO, fmt(S::T_FILLED_FMT, filled, plural(filled)));
        };
        m.buttons.push_back(no); m.buttons.push_back(yes); m.safe = 0; m.focus = 0;
        push(m);
    }

    // ------------------------------- Favorites -----------------------------
    void addFav(uint16_t id) {
        if (!e->favorites) return;
        switch (e->favorites->add(id)) {
            case Favorites::ADDED: setToast(T_OK, S::T_FAV_ADDED); break;
            case Favorites::FULL: showError(S::T_FAV_FULL, S::D_BLOCKED_TITLE); break;
            case Favorites::IO_ERROR: setToast(T_ERR, S::T_FAV_IO); break;
            case Favorites::READ_ONLY: setToast(T_WARN, S::T_FAV_RO); break;
            default: break;
        }
    }
    void confirmUnfav(uint16_t id) {
        Modal m; m.kind = Modal::DIALOG; m.title = fmt(S::D_UNFAV_TITLE_FMT, fit(fTitle, itemName(id), 300).c_str());
        if (!e->favorites->isUserAdded(id)) m.body.push_back(S::D_HIDE_BODY);
        DialogButton no; no.label = S::B_NO;
        DialogButton yes; yes.label = S::B_REMOVE; yes.destructive = true;
        yes.run = [this, id]() {
            Favorites::Result r = e->favorites->remove(id);
            if (r == Favorites::REMOVED) {
                setToast(T_OK, S::T_FAV_REMOVED);
                int n = (int)e->favorites->list().size();
                if (focus[P_FAVS] >= n) focus[P_FAVS] = n > 0 ? n - 1 : 0;
                dirty = true;
            } else if (r == Favorites::IO_ERROR) setToast(T_ERR, S::T_FAV_IO);
            else if (r == Favorites::READ_ONLY) setToast(T_WARN, S::T_FAV_RO);
        };
        m.buttons.push_back(no); m.buttons.push_back(yes);
        push(m);
    }
    void confirmResetFavs() {
        Modal m; m.kind = Modal::DIALOG; m.title = S::D_RESET_TITLE; m.body.push_back(S::D_RESET_BODY);
        DialogButton no; no.label = S::B_NO;
        DialogButton yes; yes.label = S::B_RESTORE_DEF; yes.destructive = true;
        yes.run = [this]() {
            if (e->favorites->resetToDefaults()) { focus[P_FAVS] = 0; setToast(T_OK, S::T_FAV_RESET); }
            else setToast(T_ERR, S::T_FAV_IO);
        };
        m.buttons.push_back(no); m.buttons.push_back(yes);
        push(m);
    }
    // One row of an item list (favorites / catalog): star column, name, badges, ID.
    void itemRow(int i, uint16_t id, bool foc) {
        SDL_Rect r = listRow(i, foc, i % 2 == 1, false);
        SDL_Color ink = foc ? C::selectInk : C::textPrimary;
        bool fav = e->favorites && e->favorites->isFav(id);
        if (fav && panel == P_CATALOG) favMark(r.x + 24, r.y + 10);
        int rx = r.x + r.w - 20;
        rx -= textR(fSmall, fmt("0x%04X", (unsigned)id), foc ? C::selectInk : C::textSecond, rx, r.y + (ROW_H - fontH(fSmall)) / 2) + 16;
        if (single(id)) { int bw = badgeWidth(S::BADGE_SINGLE); badge(S::BADGE_SINGLE, C::singleBg, C::singleInk, rx - bw, r.y + 8); rx -= bw + 8; }
        glyph(id, r.x + 52, r.y + 8);
        int x = r.x + 56 + nameShift();
        textMid(fBody, fit(fBody, itemName(id), rx - x - 8), ink, x, r);
    }
    void emptyState(const std::string& a, const std::string& b) {
        textC(fBody, a, C::textSecond, { 56, 300, 1168, 40 });
        textC(fSmall, b, C::textSecond, { 56, 344, 1168, 30 });
    }
    // Favorites are shown in two groups, each A-Z: the user's own first, then the built-in
    // ones (CHARTE 6.15). The focus index runs over this order. A group header takes one
    // row, is not focusable, and is repeated with "(cont.)" when a page starts mid-group.
    std::vector<Fav> favOrder() const {
        std::vector<Fav> out;
        if (!e || !e->favorites) return out;
        const std::vector<Fav>& L = e->favorites->list();           // already A-Z
        for (size_t i = 0; i < L.size(); i++) if (!L[i].builtin) out.push_back(L[i]);
        for (size_t i = 0; i < L.size(); i++) if (L[i].builtin) out.push_back(L[i]);
        return out;
    }
    struct FavRow { int item; bool cont; };                         // item < 0: header of the next item's group
    // Pages of a list split in groups: `sameGroup(i)` tells whether item i is in the group of item i - 1.
    template <class SameGroup>
    static std::vector<std::vector<FavRow> > groupedPages(int n, SameGroup sameGroup) {
        std::vector<std::vector<FavRow> > pages(1);
        for (int i = 0; i < n; i++) {
            const bool groupStart = i == 0 || !sameGroup(i);
            // A header and its first item stay together: both need room on the page.
            if ((int)pages.back().size() + (groupStart ? 2 : 1) > ROWS) pages.push_back(std::vector<FavRow>());
            if (groupStart || pages.back().empty()) pages.back().push_back({ -1, !groupStart });
            pages.back().push_back({ i, false });
        }
        return pages;
    }
    std::vector<std::vector<FavRow> > favPages(const std::vector<Fav>& L) const {
        return groupedPages((int)L.size(), [&L](int i) { return L[i].builtin == L[i - 1].builtin; });
    }
    // Page and row of a favorite in that layout.
    static bool favLocate(const std::vector<std::vector<FavRow> >& pages, int item, int& page, int& row) {
        for (size_t p = 0; p < pages.size(); p++)
            for (size_t r = 0; r < pages[p].size(); r++)
                if (pages[p][r].item == item) { page = (int)p; row = (int)r; return true; }
        page = row = 0;
        return false;
    }
    const char* favRemoveLabel(uint16_t id) const {
        return (e->favorites && e->favorites->isUserAdded(id)) ? S::M_REMOVE_FAV : S::M_HIDE_FAV;
    }
    void drawFavorites() {
        const std::vector<Fav> L = favOrder();
        int yours = 0;
        for (size_t i = 0; i < L.size(); i++) if (!L[i].builtin) yours++;
        if (!degradedBanner())
            contextBanner(fmt("%d favorite%s \xC2\xB7 A\xE2\x80\x93Z", (int)L.size(), plural((int)L.size())), "Add your own from the Catalog");
        if (L.empty()) { emptyState(S::FAVS_EMPTY, itemsLoaded() ? S::FAVS_EMPTY_HINT : S::FAVS_RO_HINT); return; }
        const int f = std::min(focus[P_FAVS], (int)L.size() - 1);
        const std::vector<std::vector<FavRow> > pages = favPages(L);
        int page = 0, row = 0;
        favLocate(pages, f, page, row);
        for (size_t r = 0; r < pages[page].size(); r++) {
            const FavRow& fr = pages[page][r];
            if (fr.item >= 0) { itemRow((int)r, L[fr.item].id, fr.item == f); continue; }
            const bool builtin = L[pages[page][r + 1].item].builtin;   // a header is always followed by an item
            const int y = LIST_Y + (int)r * ROW_PITCH;
            fillRound({ LIST_X, y + 4, LIST_W, 32 }, 4, C::panelAlt);
            std::string label = fmt("%s \xC2\xB7 %d", builtin ? S::FAV_GROUP_BUILTIN : S::FAV_GROUP_YOURS, builtin ? (int)L.size() - yours : yours);
            if (fr.cont) label += S::FAV_GROUP_CONT;
            text(fSmall, label, C::textSecond, LIST_X + 16, y + 4 + (32 - fontH(fSmall)) / 2);
        }
        pager(page, (int)pages.size());
    }
    void takeMenu(uint16_t id, bool fromFavs) {
        Modal m; m.kind = Modal::MENU; m.title = itemName(id) + S::DOT + fmt("0x%04X", (unsigned)id);
        MenuEntry tk; tk.label = S::M_TAKE_FAV; tk.isDefault = true;
        tk.detail = single(id) ? std::string(S::BADGE_SINGLE) : fmt("%s%d", S::TIMES, std::min(maxQty(id), hand.valid ? hand.qty : 1));
        tk.run = [this, id]() { setHand(id, hand.valid ? hand.qty : 1, true); };
        m.entries.push_back(tk);
        MenuEntry tq; tq.label = S::M_TAKE_QTY; tq.enabled = !single(id); tq.reason = S::R_SINGLE;
        tq.run = [this, id]() {
            openQtyStepper(std::string(S::M_TAKE_QTY), hand.valid ? hand.qty : 1, maxQty(id), [this, id](int64_t v) { setHand(id, (int)v, true); });
        };
        m.entries.push_back(tq);
        bool fav = e->favorites && e->favorites->isFav(id);
        MenuEntry fv; fv.label = fav ? favRemoveLabel(id) : S::M_ADD_FAV; fv.destructive = fav;
        fv.enabled = itemsLoaded(); fv.reason = S::R_NO_ITEMS;
        fv.run = [this, id, fav]() { if (fav) confirmUnfav(id); else addFav(id); };
        m.entries.push_back(fv);
        if (fromFavs) {
            MenuEntry rs; rs.label = S::M_RESET_FAVS; rs.enabled = itemsLoaded(); rs.reason = S::R_NO_ITEMS;
            rs.run = [this]() { confirmResetFavs(); };
            m.entries.push_back(rs);
        }
        int row = focus[P_CATALOG] == 0 ? 0 : 1 + (focus[P_CATALOG] - 1) % CAT_ROWS;
        if (fromFavs) { int page = 0; favLocate(favPages(favOrder()), focus[P_FAVS], page, row); }
        m.anchor = { 56, LIST_Y + row * ROW_PITCH, 600, ROW_H };
        push(m);
    }
    void favsInput(uint64_t down, uint64_t nav) {
        const std::vector<Fav> L = favOrder();
        int n = (int)L.size();
        if (n == 0) return;                                    // no modulo by zero (upstream bug)
        int& f = focus[P_FAVS];
        if (f >= n) f = n - 1;
        if (nav & HidNpadButton_AnyUp) { f = (f + n - 1) % n; dirty = true; }
        if (nav & HidNpadButton_AnyDown) { f = (f + 1) % n; dirty = true; }
        if (nav & (HidNpadButton_AnyLeft | HidNpadButton_AnyRight)) {   // previous / next page
            const std::vector<std::vector<FavRow> > pages = favPages(L);
            int page = 0, row = 0;
            favLocate(pages, f, page, row);
            const int to = page + ((nav & HidNpadButton_AnyRight) ? 1 : -1);
            if (to >= 0 && to < (int)pages.size())
                for (size_t r = 0; r < pages[to].size(); r++) if (pages[to][r].item >= 0) { f = pages[to][r].item; break; }
            dirty = true;
        }
        if (down & HidNpadButton_Y) setHand(L[f].id, hand.valid ? hand.qty : 1, true);
        else if (down & HidNpadButton_A) takeMenu(L[f].id, true);
    }

    // -------------------------------- Catalog ------------------------------
    // Row 0 holds two boxes: the search field and, on its right, the collection picker
    // (left / right move between them). The rows below are the results: a search or the
    // items of a collection (item_collections.txt), both narrowed by the ZL / ZR type filter.
    static const int CAT_ROWS = ROWS - 1;                      // row 0 is the search field
    static const int SEARCH_W = 600;
    bool collectionsOn() const { return !allG.empty() && itemsLoaded(); }
    bool typesOn() const { return e->collections && e->collections->loaded(); }
    void rebuildGroups() {
        allG.clear(); userEntries.clear();
        userGroup = e && e->lists && itemsLoaded();
        if (userGroup) {
            CollectionGroup u; u.name = S::GRP_YOUR_LISTS;
            if (e->receiver) { Collection rx; rx.name = S::RX_ENTRY; u.list.push_back(rx); userEntries.push_back({ 0, "", -1 }); }
            for (const ListFile& f : e->lists->files()) {
                if (f.result != LR_OK) { Collection bad; bad.name = fmt(S::LIST_BAD_FMT, f.file.c_str()); u.list.push_back(bad); userEntries.push_back({ 2, f.file, -1 }); continue; }
                for (size_t i = 0; i < f.lists.size(); i++) {
                    Collection c; c.name = f.lists[i].name;
                    for (const ListItem& it : f.lists[i].items) c.ids.push_back(it.id);
                    u.list.push_back(c); userEntries.push_back({ 1, f.file, (int)i });
                }
            }
            if (u.list.empty()) userGroup = false; else allG.push_back(u);
        }
        if (e && e->collections && e->collections->loaded())
            for (const CollectionGroup& g : e->collections->groups()) allG.push_back(g);
        if (collG >= (int)allG.size()) collG = collC = -1;
        dirty = true;
    }
    const UserEntry* userEntry(int g, int c) const {
        if (!userGroup || g != 0 || c < 0 || c >= (int)userEntries.size()) return nullptr;
        return &userEntries[c];
    }
    const ImportedList* userList(int g, int c) const {
        const UserEntry* u = userEntry(g, c);
        if (!u || u->kind != 1) return nullptr;
        for (const ListFile& f : e->lists->files()) if (f.file == u->file && u->list < (int)f.lists.size()) return &f.lists[u->list];
        return nullptr;
    }
    // Quantity of `id` in the open catalogue.ac list (0: no list open, or not in it).
    int listQty(uint16_t id) const {
        const ImportedList* l = userList(collG, collC);
        if (l) for (const ListItem& it : l->items) if (it.id == id) return it.qty;
        return 0;
    }
    const Collection* activeCollection() const {
        if (!collectionsOn() || collG < 0) return nullptr;
        const std::vector<CollectionGroup>& G = allG;
        if (collG >= (int)G.size() || collC < 0 || collC >= (int)G[collG].list.size()) return nullptr;
        return &G[collG].list[collC];
    }
    // Applies the type filter to the current source. `fresh`: a new list, cursor on its first
    // item; otherwise the cursor stays on row 0, or on the same item when it is still shown.
    void refilter(bool fresh) {
        int& f = focus[P_CATALOG];
        const int keep = (!fresh && f > 0 && f <= (int)results.size()) ? results[f - 1] : -1;
        const bool onRow0 = !fresh && f == 0;
        results = typesOn() ? filterByType(catAll, *e->collections, typeFilter) : catAll;
        dirty = true;
        if (onRow0) return;
        f = results.empty() ? 0 : 1;
        for (size_t i = 0; keep >= 0 && i < results.size(); i++) if (results[i] == keep) { f = (int)i + 1; break; }
    }
    void drawCatalog() {
        if (browsing && collectionsOn()) { drawBrowse(); return; }
        const Collection* col = activeCollection();
        const int nAll = (int)catAll.size();
        if (!degradedBanner()) {
            std::string left;
            if (col) left = fmt(S::COLL_RESULTS_FMT, col->name.c_str(), nAll, plural(nAll));
            else if (query.empty()) left = S::SEARCH_EMPTY;
            else left = fmt(S::CTX_RESULTS_FMT, nAll, plural(nAll), query.c_str());
            if (typeFilter != TF_ALL && nAll > 0) left += fmt(S::FILTER_OF_FMT, (int)results.size());
            contextBanner(fit(fSmall, left, 860), typesOn() ? fmt(S::FILTER_FMT, S::FILTER_NAME[typeFilter]) : std::string());
        }
        int f = focus[P_CATALOG];
        const bool sf = f == 0 && !catCol, cf = f == 0 && catCol;
        SDL_Rect sr = { LIST_X, LIST_Y, SEARCH_W, ROW_H };
        fillRound(sr, 4, C::sunken);
        frameRect(sr, sf ? 3 : 2, sf ? C::selectBg : C::wood);
        textMid(fSmall, S::SEARCH_LABEL, C::textSecond, sr.x + 24, sr);
        int hw = textR(fSmall, sf ? S::SEARCH_HINT : S::SEARCH_HINT_X, C::textSecond, sr.x + sr.w - 20, sr.y + (ROW_H - fontH(fSmall)) / 2);
        textMid(fBody, fit(fBody, query, sr.w - 104 - hw - 36), C::textPrimary, sr.x + 104, sr);
        SDL_Rect cr = { LIST_X + SEARCH_W + 16, LIST_Y, LIST_W - SEARCH_W - 16, ROW_H };
        fillRound(cr, 4, cf ? C::selectBg : C::panelAlt);
        if (!cf) frameRect(cr, 2, C::wood);
        SDL_Color ci = cf ? C::selectInk : (collectionsOn() ? C::textPrimary : C::textSecond);
        int aw = textR(fBody, "\xC2\xBB", ci, cr.x + cr.w - 20, cr.y + (ROW_H - fontH(fBody)) / 2);
        int cx = cr.x + 20;
        if (col) cx += textMid(fSmall, S::COLL_LABEL, cf ? C::selectInk : C::textSecond, cx, cr) + 12;
        std::string cl = !collectionsOn() ? std::string(S::COLL_MISSING) : (col ? col->name : std::string(S::COLL_BROWSE));
        textMid(fBody, fit(fBody, cl, cr.x + cr.w - 20 - aw - 12 - cx), ci, cx, cr);
        if (!itemsLoaded()) return;
        if (!query.empty() && catAll.empty()) { emptyState(fmt(S::SEARCH_NONE_FMT, query.c_str()), S::SEARCH_EMPTY); return; }
        if (nAll > 0 && results.empty()) { emptyState(fmt(S::FILTER_NONE_FMT, S::FILTER_NAME[typeFilter]), S::FILTER_NONE_HINT); return; }
        int sel = f - 1;
        int page = sel >= 0 ? sel / CAT_ROWS : 0;
        int pages = ((int)results.size() + CAT_ROWS - 1) / CAT_ROWS;
        for (int i = page * CAT_ROWS; i < std::min((int)results.size(), page * CAT_ROWS + CAT_ROWS); i++)
            itemRow(1 + i - page * CAT_ROWS, (uint16_t)results[i], i == sel);
        pager(page, pages);
    }
    void runSearch() {
        if (!e->keyboard) return;
        std::string q = e->keyboard(S::KB_SEARCH, query.c_str());
        if (q == query) return;                                  // cancelled or unchanged: keep the list and the cursor
        query = q;
        collG = collC = -1;
        catAll = searchItems(items(), query);
        refilter(true);
    }
    // ---- Collection list (Catalog > Browse collections) ----
    struct CollRef { int g, c; };
    std::vector<CollRef> collFlat() const {
        std::vector<CollRef> out;
        if (!collectionsOn()) return out;
        const std::vector<CollectionGroup>& G = allG;
        for (size_t g = 0; g < G.size(); g++)
            for (size_t c = 0; c < G[g].list.size(); c++) out.push_back({ (int)g, (int)c });
        return out;
    }
    std::vector<std::vector<FavRow> > collPages(const std::vector<CollRef>& L) const {
        return groupedPages((int)L.size(), [&L](int i) { return L[i].g == L[i - 1].g; });
    }
    static std::string upper(const std::string& s) {
        std::string o = s;
        for (size_t i = 0; i < o.size(); i++) if (o[i] >= 'a' && o[i] <= 'z') o[i] = (char)(o[i] - 'a' + 'A');
        return o;
    }
    void openBrowse() {
        if (!itemsLoaded()) return;
        if (!collectionsOn()) { setToast(T_WARN, S::T_COLL_MISSING); return; }
        const std::vector<CollRef> L = collFlat();
        for (size_t i = 0; i < L.size(); i++) if (L[i].g == collG && L[i].c == collC) browseFocus = (int)i;
        browsing = true;
        dirty = true;
    }
    void openCollection(int g, int c) {
        if (const UserEntry* u = userEntry(g, c)) {
            if (u->kind == 0) { openReceive(); return; }
            if (u->kind == 2) { confirmDeleteListFile(u->file); return; }
        }
        collG = g; collC = c;
        query.clear();
        catAll = collectionItems(allG[g].list[c], items());
        browsing = false;
        refilter(true);
    }
    void drawBrowse() {
        const std::vector<CollRef> L = collFlat();
        const std::vector<CollectionGroup>& G = allG;
        const int f = std::max(0, std::min(browseFocus, (int)L.size() - 1));
        contextBanner(fmt(S::COLL_CTX_FMT, (int)L.size()), (userGroup && L[f].g == 0) ? S::LISTS_CREDIT : S::COLL_CREDIT);
        const std::vector<std::vector<FavRow> > pages = collPages(L);
        int page = 0, row = 0;
        favLocate(pages, f, page, row);
        for (size_t r = 0; r < pages[page].size(); r++) {
            const FavRow& fr = pages[page][r];
            const int y = LIST_Y + (int)r * ROW_PITCH;
            if (fr.item < 0) {                                     // a header is always followed by an item
                const CollectionGroup& g = G[L[pages[page][r + 1].item].g];
                fillRound({ LIST_X, y + 4, LIST_W, 32 }, 4, C::panelAlt);
                const int shown = (int)g.list.size() - ((userGroup && L[pages[page][r + 1].item].g == 0 && e->receiver) ? 1 : 0);
                std::string label = fmt("%s \xC2\xB7 %d", upper(g.name).c_str(), shown);
                if (fr.cont) label += S::COLL_GROUP_CONT;
                text(fSmall, label, C::textSecond, LIST_X + 16, y + 4 + (32 - fontH(fSmall)) / 2);
                continue;
            }
            const Collection& c = G[L[fr.item].g].list[L[fr.item].c];
            const bool foc = fr.item == f;
            SDL_Rect rr = listRow((int)r, foc, false, false);
            const int n = (int)c.ids.size();
            const UserEntry* ue = userEntry(L[fr.item].g, L[fr.item].c);
            const std::string right = !ue || ue->kind == 1 ? fmt(S::COLL_COUNT_FMT, n, plural(n)) : std::string(ue->kind == 0 ? S::RX_ENTRY_RIGHT : S::LIST_BAD_RIGHT);
            int cw = textR(fSmall, right, foc ? C::selectInk : (ue && ue->kind == 2 ? C::warnInk : C::textSecond), rr.x + rr.w - 20, rr.y + (ROW_H - fontH(fSmall)) / 2);
            textMid(fBody, fit(fBody, c.name, rr.w - 56 - cw - 40), foc ? C::selectInk : C::textPrimary, rr.x + 32, rr);
        }
        pager(page, (int)pages.size());
    }
    void browseInput(uint64_t down, uint64_t nav) {
        const std::vector<CollRef> L = collFlat();
        const int n = (int)L.size();
        if (n == 0 || (down & HidNpadButton_B)) { browsing = false; dirty = true; return; }
        int& f = browseFocus;
        if (f >= n) f = n - 1;
        if (nav & HidNpadButton_AnyUp) { f = (f + n - 1) % n; dirty = true; }
        if (nav & HidNpadButton_AnyDown) { f = (f + 1) % n; dirty = true; }
        if (nav & (HidNpadButton_AnyLeft | HidNpadButton_AnyRight)) {   // previous / next page
            const std::vector<std::vector<FavRow> > pages = collPages(L);
            int page = 0, row = 0;
            favLocate(pages, f, page, row);
            const int to = page + ((nav & HidNpadButton_AnyRight) ? 1 : -1);
            if (to >= 0 && to < (int)pages.size())
                for (size_t r = 0; r < pages[to].size(); r++) if (pages[to][r].item >= 0) { f = pages[to][r].item; break; }
            dirty = true;
        }
        if (down & HidNpadButton_Y) { openCollection(L[f].g, L[f].c); return; }
        if (down & HidNpadButton_A) {
            if (userList(L[f].g, L[f].c)) listMenu(L[f].g, L[f].c);
            else openCollection(L[f].g, L[f].c);
        }
    }

    // ---- Lists from catalogue.ac ----
    void listMenu(int g, int c) {
        const ImportedList* l = userList(g, c);
        const UserEntry* u = userEntry(g, c);
        if (!l || !u) return;
        Modal m; m.kind = Modal::MENU; m.title = l->name;
        MenuEntry op; op.label = S::M_OPEN_LIST; op.isDefault = true; op.run = [this, g, c]() { openCollection(g, c); };
        MenuEntry fl; fl.label = S::M_FILL_LIST; fl.run = [this, g, c]() { confirmListFill(g, c); };
        const std::string file = u->file;
        MenuEntry dl; dl.label = fmt(S::M_DELETE_FILE_FMT, file.c_str()); dl.destructive = true; dl.run = [this, file]() { confirmDeleteListFile(file); };
        m.entries.push_back(op); m.entries.push_back(fl); m.entries.push_back(dl);
        m.anchor = { 56, LIST_Y + ROW_PITCH, 600, ROW_H };
        push(m);
    }
    // What the list still needs once the pockets are counted (pending changes included).
    std::vector<ListItem> listNeeds(const ImportedList& l, int& already) const {
        return stillNeeded(l, e->pockets, [this](uint16_t id) { return single(id); }, already);
    }
    // Slots these items would take: each fills slots of at most its stack, in list order.
    int listSlots(const std::vector<ListItem>& need, bool& variants) const {
        int n = 0;
        variants = false;
        for (const ListItem& it : need) {
            const int cap = std::max(1, maxQty(it.id));
            n += (it.qty + cap - 1) / cap;
            variants |= single(it.id);
        }
        return n;
    }
    void confirmListFill(int g, int c) {
        if (!canEdit()) return;
        const ImportedList* l = userList(g, c);
        if (!l) return;
        int already = 0;
        const std::vector<ListItem> needs = listNeeds(*l, already);
        if (needs.empty()) { setToast(T_INFO, S::T_LFILL_DONE); return; }
        const int empty = countEmpty(e->pockets);
        if (empty == 0) { setToast(T_WARN, S::T_FULL); return; }
        bool furniture = false;
        const int need = listSlots(needs, furniture);
        Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::D_LFILL_TITLE_FMT, fit(fTitle, l->name, 420).c_str());
        const int used = std::min(empty, need);
        d.body.push_back(fmt(S::D_LFILL_BODY_FMT, used, plural(used)));
        if (already > 0) d.body.push_back(fmt(S::D_LFILL_HAVE_FMT, already, plural(already)));
        if (need > empty) d.body.push_back(fmt(S::D_LFILL_SHORT_FMT, need - empty, plural(need - empty)));
        if (furniture) d.body.push_back(S::D_LFILL_VARIANT);
        DialogButton no; no.label = S::B_NO;
        DialogButton yes; yes.label = S::B_FILL;
        yes.run = [this, g, c]() {
            const ImportedList* l2 = userList(g, c);
            if (!l2 || !canEdit()) return;
            int filled = 0, from = 1, have = 0;
            for (const ListItem& it : listNeeds(*l2, have)) {
                const int cap = std::max(1, maxQty(it.id));
                for (int left = it.qty; left > 0;) {
                    const int s = nextEmptySlot(e->pockets, from);
                    if (s < 0) break;
                    const int q = std::min(cap, left);
                    if (!placeInEmpty(e->pockets, s, it.id, placeRaw(single(it.id), q))) break;
                    filled++; left -= q; from = s;
                }
            }
            setToast(T_INFO, fmt(S::T_LFILLED_FMT, filled, plural(filled)));
        };
        d.buttons.push_back(no); d.buttons.push_back(yes);
        push(d);
    }
    void confirmDeleteListFile(const std::string& file) {
        int lists = 0;
        bool readable = false;
        for (const ListFile& f : e->lists->files()) if (f.file == file) { lists = (int)f.lists.size(); readable = f.result == LR_OK; }
        Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::D_LDEL_TITLE_FMT, file.c_str());
        d.body.push_back(readable ? fmt(S::D_LDEL_BODY_FMT, lists, plural(lists)) : std::string(S::D_LDEL_BAD));
        DialogButton no; no.label = S::B_NO;
        DialogButton yes; yes.label = S::B_DELETE; yes.destructive = true;
        yes.run = [this, file]() {
            e->lists->remove(e->listsDir, file, items(), *e->clothing);
            collG = collC = -1; catAll.clear(); results.clear();
            rebuildGroups();
            browsing = collectionsOn();
            setToast(T_INFO, S::T_LDELETED);
        };
        d.buttons.push_back(no); d.buttons.push_back(yes);
        push(d);
    }
    void openReceive(ReceiveKind kind = RK_LIST) {
        if (!e->receiver) return;
        const bool ds = kind == RK_DESIGN;
        Modal m; m.kind = Modal::RECEIVE; m.title = ds ? S::DS_RX_TITLE : S::RX_TITLE; m.rx = kind;
        bool offline = false;
        if (!e->receiver->open(m.address, m.code, offline, kind)) {
            std::string msg = offline ? (ds ? S::DS_RX_E_OFFLINE : S::RX_E_OFFLINE) : (ds ? S::DS_RX_E_START : S::RX_E_START);
            const std::string why = e->receiver->error();
            if (!offline && !why.empty()) msg += " (" + why + ")";
            showError(msg, S::RX_ERR_TITLE);
            return;
        }
        m.status = ds ? S::DS_RX_WAITING : S::RX_WAITING;
        push(m);
    }
    // A design from the page: 680 bytes in base64, kept on the SD card (nothing is placed).
    ReceiveReply receivedDesign(const std::string& text, Modal& m) {
        std::vector<uint8_t> b;
        if (!base64Decode(text, b)) return { false, S::DS_RX_NOT };
        const DesignFileResult r = checkDesignFile(b.data(), b.size());
        if (r == DF_PRO) return { false, S::DS_RX_PRO };
        if (r != DF_OK) return { false, S::DS_RX_NOT };
        if (designBlank(b.data())) return { false, S::DS_RX_BLANK };
        const std::string file = storeDesignFile(e->designsDir, b.data());
        if (file.empty()) return { false, S::DS_RX_SD };
        refreshDesignFiles();
        for (size_t i = 0; i < dfiles.size(); i++) if (dfiles[i].file == file) { focus[P_DESIGNS] = (int)i + 1; dzone = 0; }
        const std::string nm = designLabel(b.data());
        m.status = fmt(S::DS_RX_GOT_FMT, nm.c_str());
        setToast(T_OK, m.status);
        return { true, fmt(S::DS_RX_OK_FMT, nm.c_str()) };
    }
    ReceiveReply received(const std::string& text, Modal& m) {
        if (m.rx == RK_DESIGN) return receivedDesign(text, m);
        std::vector<ImportedList> got; ListStats st;
        int replaced = 0;
        const ListResult r = e->lists->add(e->listsDir, text, items(), *e->clothing, got, st, replaced);
        if (r != LR_OK) return { false, r == LR_EMPTY ? S::RX_EMPTY : r == LR_SD ? S::RX_SD : S::RX_NOT_LIST };
        std::string msg;
        if (got.size() == 1) {
            const int n = (int)got[0].items.size();
            msg = fmt(replaced ? S::RX_UPD_FMT : S::RX_OK_FMT, got[0].name.c_str(), n, plural(n));
            m.status = fmt(replaced ? S::RX_UPDATED_FMT : S::RX_GOT_FMT, got[0].name.c_str(), n, plural(n));
        } else {                                          // an export: say every list it brought
            std::string names, short_;
            for (size_t i = 0; i < got.size(); i++) {
                const int n = (int)got[i].items.size();
                if (i < 6) names += (i ? ", " : "") + fmt(S::RX_LIST_FMT, got[i].name.c_str(), n, plural(n));
                if (i < 3) short_ += (i ? ", " : "") + got[i].name;
            }
            if (got.size() > 6) names += fmt(S::RX_AND_MORE_FMT, (int)got.size() - 6);
            if (got.size() > 3) short_ += fmt(S::RX_AND_MORE_FMT, (int)got.size() - 3);
            msg = fmt(S::RX_OK_MANY_FMT, (int)got.size(), names.c_str());
            if (replaced) msg += fmt(S::RX_REPLACED_FMT, replaced, plural(replaced));
            m.status = fmt(S::RX_GOT_MANY_FMT, (int)got.size(), short_.c_str());
        }
        if (st.skipped()) msg += fmt(S::RX_SKIPPED_FMT, st.skipped(), st.skipped() == 1 ? "y" : "ies");
        rebuildGroups();
        setToast(T_OK, m.status);
        return { true, msg };
    }
    void pollReceive() {
        if (!e || !e->receiver || modals.empty() || modals.back().kind != Modal::RECEIVE) return;
        e->receiver->poll([this](const std::string& t) { return received(t, modals.back()); });
        if (e->receiver->lockedOut()) { e->receiver->close(); popModal(); showError(S::RX_LOCKED, S::RX_ERR_TITLE); }
    }
    void drawReceive(const Modal& m) {
        fill({ 0, 0, 1280, 640 }, C::veil);
        SDL_Rect r = { 240, 130, 800, 400 };
        boxFrame(r, C::wood);
        fillRound({ r.x + 3, r.y + 3, r.w - 6, 53 }, 6, C::wood);
        text(fTitle, m.title, C::selectInk, r.x + 24, r.y + 3 + (53 - fontH(fTitle)) / 2);
        text(fBody, S::RX_STEP1, C::textPrimary, r.x + 32, r.y + 80);
        SDL_Rect ar = { r.x + 32, r.y + 120, r.w - 64, 64 };
        fillRound(ar, 4, C::sunken);
        textC(fDisplay, m.address, C::inkStrong, ar);
        text(fBody, S::RX_STEP2, C::textPrimary, r.x + 32, r.y + 214);
        SDL_Rect cr = { r.x + 140, r.y + 200, 220, 64 };
        fillRound(cr, 4, C::selectBg);
        textC(fDisplay, fmt("%04d", m.code), C::selectInk, cr);
        const bool waiting = m.status == S::RX_WAITING || m.status == S::DS_RX_WAITING;
        textC(fBody, fit(fBody, m.status, r.w - 64), waiting ? C::textSecond : C::ok, { r.x + 32, r.y + 288, r.w - 64, 36 });
        text(fSmall, fit(fSmall, m.rx == RK_DESIGN ? S::DS_RX_HINT : S::RX_HINT, r.w - 64), C::textSecond, r.x + 32, r.y + 344);
    }
    void catalogInput(uint64_t down, uint64_t nav) {
        if (browsing) {
            if (collectionsOn()) { browseInput(down, nav); return; }
            browsing = false;
        }
        int& f = focus[P_CATALOG];
        if (down & (HidNpadButton_ZL | HidNpadButton_ZR)) {     // type filter: ZR next, ZL previous
            if (!itemsLoaded()) return;
            if (!typesOn()) { setToast(T_WARN, S::T_COLL_MISSING); return; }
            typeFilter = (typeFilter + ((down & HidNpadButton_ZR) ? 1 : TF_COUNT - 1)) % TF_COUNT;
            refilter(false);
            return;
        }
        int n = 1 + (int)results.size();
        if (nav & HidNpadButton_AnyUp) { f = (f + n - 1) % n; dirty = true; }
        if (nav & HidNpadButton_AnyDown) { f = (f + 1) % n; dirty = true; }
        if (f == 0 && (nav & HidNpadButton_AnyRight)) { catCol = true; dirty = true; }
        else if (f == 0 && (nav & HidNpadButton_AnyLeft)) { catCol = false; dirty = true; }
        else if ((nav & HidNpadButton_AnyRight) && f > 0) { f = std::min(n - 1, f + CAT_ROWS); dirty = true; }
        else if ((nav & HidNpadButton_AnyLeft) && f > 0) { f = std::max(1, f - CAT_ROWS); dirty = true; }
        if (down & HidNpadButton_X) { if (itemsLoaded()) runSearch(); return; }   // search from any page or row
        if (!(down & (HidNpadButton_A | HidNpadButton_Y))) return;
        if (f == 0) {
            if (catCol) openBrowse();
            else if (itemsLoaded()) runSearch();
            return;
        }
        uint16_t id = (uint16_t)results[f - 1];
        if (down & HidNpadButton_Y) { const int lq = listQty(id); setHand(id, lq > 0 ? lq : hand.valid ? hand.qty : 1, true); }
        else takeMenu(id, false);
    }

    // -------------------------------- Designs ------------------------------
    // Received designs (.acnh / .nhd on the SD card) go on the island flag or in My Designs.
    // Placing one copies 680 bytes into the decrypted main.dat (a pending change, like a slot).
    std::string targetName(int t) const { return t == DESIGN_FLAG ? std::string(S::DS_FLAG) : fmt(S::DS_SLOT_FMT, t + 1); }
    std::string designLabel(const uint8_t* d) const {
        if (!d || designBlank(d)) return S::DS_EMPTY;
        const std::string n = designName(d);
        return n.empty() ? std::string(S::DS_UNNAMED) : n;
    }
    std::string fileReason(const DesignFile& f) const {
        return f.result == DF_PRO ? S::DS_BAD_PRO : f.result == DF_NAME ? S::DS_BAD_NAME : S::DS_BAD_SIZE;
    }
    bool fileOk(int i) const { return i >= 0 && i < (int)dfiles.size() && dfiles[i].result == DF_OK; }
    void refreshDesignFiles() {
        dfiles = e->designsDir.empty() ? std::vector<DesignFile>() : loadDesignFiles(e->designsDir);
        int& f = focus[P_DESIGNS];
        f = std::max(0, std::min(f, (int)dfiles.size()));
        if (placing >= (int)dfiles.size()) placing = -1;
        dirty = true;
    }
    // A design drawn at r (any size): the 32x32 picture over a checkerboard for transparency.
    void designThumb(const uint8_t* d, SDL_Rect r) {
        if (!d || designBlank(d)) { fill(r, C::lineSoft); return; }
        const int k = std::max(2, r.w / 8);
        for (int y = 0; y < r.h; y += k) for (int x = 0; x < r.w; x += k)
            fill({ r.x + x, r.y + y, std::min(k, r.w - x), std::min(k, r.h - y) }, ((x + y) / k) % 2 ? C::sunken : C::panel);
        uint8_t px[DESIGN_W * DESIGN_H * 4];
        designRgba(d, px);
        SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, DESIGN_W, DESIGN_H);
        if (!t) return;
        SDL_UpdateTexture(t, nullptr, px, DESIGN_W * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        owned.push_back(t);
        ops.push_back({ Op::TEX, r, C::panel, t, { 0, 0, 0, 0 }, false, false });
    }
    // Zone 1: My Designs as a 10x10 grid, the island flag on its right.
    SDL_Rect targetRect(int t) const {
        if (t == DESIGN_FLAG) return { 1032, 232, 64, 64 };
        return { 656 + (t % 10) * 36, 204 + (t / 10) * 36, 32, 32 };
    }
    const uint8_t* focusedFile() const {
        const int i = placing >= 0 ? placing : focus[P_DESIGNS] - 1;
        return fileOk(i) ? dfiles[i].data.data() : nullptr;
    }
    void drawDesigns() {
        if (placing >= 0 && fileOk(placing))
            contextBanner(fmt(S::DS_PLACING_FMT, fit(fSmall, designLabel(dfiles[placing].data.data()), 400).c_str()), "", true);
        else if (!degradedBanner()) contextBanner(S::DS_BANNER);
        // Zone 0: the designs on the SD card (row 0: Receive).
        const int f = focus[P_DESIGNS], n = 1 + (int)dfiles.size(), VIS = 6;
        const int top = std::max(0, std::min(f - VIS + 1, n - VIS));
        for (int i = top; i < std::min(n, top + VIS); i++) {
            const bool foc = dzone == 0 && i == f && placing < 0;
            SDL_Rect r = doubleRow(i - top, LIST_Y, 560, foc, false);
            if (placing >= 0 && i - 1 == placing) frameRect(r, 3, C::modified);
            const SDL_Color ink = foc ? C::selectInk : C::textPrimary, ink2 = foc ? C::selectInk : C::textSecond;
            if (i == 0) {
                text(fBody, S::DS_RX_ENTRY, ink, r.x + 24, r.y + 6);
                text(fSmall, fit(fSmall, S::DS_RX_NOTE, r.w - 48), ink2, r.x + 24, r.y + 36);
                continue;
            }
            const DesignFile& df = dfiles[i - 1];
            if (df.result == DF_OK) {
                const uint8_t* d = df.data.data();
                designThumb(d, { r.x + 16, r.y + 8, 48, 48 });
                text(fBody, fit(fBody, designLabel(d), r.w - 104), ink, r.x + 80, r.y + 6);
                const std::string who = designAuthor(d).empty() ? std::string(S::DS_NO_AUTHOR) : designAuthor(d);
                text(fSmall, fit(fSmall, fmt(S::DS_BY_FMT, who.c_str(), df.file.c_str()), r.w - 104), ink2, r.x + 80, r.y + 36);
            } else {
                fill({ r.x + 16, r.y + 8, 48, 48 }, C::lineSoft);
                text(fBody, fit(fBody, df.file, r.w - 104), foc ? C::selectInk : C::disabledInk, r.x + 80, r.y + 6);
                text(fSmall, fit(fSmall, fileReason(df), r.w - 104), foc ? C::selectInk : C::warnInk, r.x + 80, r.y + 36);
            }
        }
        if (dfiles.empty()) text(fSmall, S::DS_NONE, C::disabledInk, LIST_X + 24, LIST_Y + DROW_PITCH + 22);
        if (n > VIS) textR(fSmall, fmt("%d-%d of %d", top + 1, std::min(n, top + VIS), n), C::textSecond, 616, 556);
        // Zone 1: the island.
        SDL_Rect pv = { 640, LIST_Y, 584, 392 };
        fillRound(pv, 8, C::sunken);
        if (!designsOn()) { text(fSmall, fit(fSmall, S::DS_RO, pv.w - 40), C::disabledInk, pv.x + 20, pv.y + 16); return; }
        for (int t = 0; t < DESIGN_TARGETS; t++) {
            const SDL_Rect r = targetRect(t);
            const bool foc = dzone == 1 && t == dtarget;
            if (foc) fill({ r.x - 4, r.y - 4, r.w + 8, r.h + 8 }, C::selectBg);
            designThumb(e->designs.block(t), r);
            if (designModified(dbase, e->designs, t)) fill({ r.x + r.w - 8, r.y, 8, 8 }, C::modified);
        }
        text(fSmall, S::DS_FLAG, C::textPrimary, 1032, 204);
        // The focused target, large; when placing, what goes there.
        const int t = dtarget;
        const uint8_t* cur = e->designs.block(t);
        text(fSmall, fit(fSmall, targetName(t), 180), C::textSecond, 1032, 304);
        designThumb(cur, { 1032, 334, 96, 96 });
        text(fSmall, fit(fSmall, designLabel(cur), 180), C::textPrimary, 1032, 434);
        if (dzone == 1 && placing >= 0 && fileOk(placing)) {
            text(fSmall, "\xC2\xBB", C::modifiedInk, 1032, 484);
            designThumb(dfiles[placing].data.data(), { 1056, 468, 64, 64 });
            text(fSmall, fit(fSmall, designLabel(dfiles[placing].data.data()), 180), C::modifiedInk, 1032, 536);
        } else if (designModified(dbase, e->designs, t)) {
            text(fSmall, fit(fSmall, fmt(S::DS_WAS_FMT, designLabel(baseDesign(dbase, t)).c_str()), 180), C::modifiedInk, 1032, 466);
        }
    }
    std::string designsDetail() const {
        if (dzone == 0) {
            const int i = focus[P_DESIGNS] - 1;
            if (i < 0) return S::DS_RX_NOTE;
            if (i >= (int)dfiles.size()) return std::string();
            const DesignFile& f = dfiles[i];
            if (f.result != DF_OK) return f.file + S::DOT + fileReason(f);
            const uint8_t* d = f.data.data();
            std::string s = designLabel(d) + S::DOT + f.file;
            if (!designAuthor(d).empty()) s += S::DOT + designAuthor(d);
            if (!designIsland(d).empty()) s += S::DOT + designIsland(d);
            return s;
        }
        if (!designsOn()) return std::string();
        const uint8_t* d = e->designs.block(dtarget);
        std::string s = targetName(dtarget) + S::DOT + designLabel(d);
        if (d && !designBlank(d) && !designAuthor(d).empty()) s += S::DOT + designAuthor(d);
        if (designModified(dbase, e->designs, dtarget)) s += S::DOT + fmt(S::DS_WAS_FMT, designLabel(baseDesign(dbase, dtarget)).c_str());
        return s;
    }
    bool canEditDesigns() {
        if (!canEdit()) return false;
        if (!designsOn()) { showError(S::DS_RO); return false; }
        return true;
    }
    // Puts file i at target t (RAM only). The design there now is asked about first.
    void placeFile(int i, int t, bool asked = false) {
        if (!fileOk(i) || !canEditDesigns()) return;
        const uint8_t* cur = e->designs.block(t);
        const uint8_t* want = dfiles[i].data.data();
        if (!asked && t != DESIGN_FLAG && cur && !designBlank(cur) && !designModified(dbase, e->designs, t)) {
            Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::D_DS_REPLACE_FMT, designLabel(cur).c_str(), targetName(t).c_str());
            d.body.push_back(S::D_DS_REPLACE_B1); d.body.push_back(S::D_DS_REPLACE_B2);
            DialogButton no; no.label = S::B_CANCEL;
            DialogButton save; save.label = S::B_DS_SAVE_FIRST;
            save.run = [this, i, t]() { if (saveTarget(t)) placeFile(i, t, true); };
            DialogButton yes; yes.label = S::B_REPLACE; yes.run = [this, i, t]() { placeFile(i, t, true); };
            d.buttons = { no, save, yes };
            d.safe = 0; d.focus = 2;
            push(d);
            return;
        }
        if (!placeDesign(e->designs, t, want, e->owner)) { setToast(T_ERR, S::T_DS_BAD); return; }
        const std::string nm = designLabel(e->designs.block(t));
        placing = -1; dzone = 1; dtarget = t;
        setToast(T_INFO, t == DESIGN_FLAG ? fmt(S::T_DS_FLAG_FMT, nm.c_str()) : fmt(S::T_DS_SLOT_FMT, nm.c_str(), targetName(t).c_str()));
    }
    // Saves what is at target t now (applied or not) as a file on the SD card.
    bool saveTarget(int t) {
        const uint8_t* d = designsOn() ? e->designs.block(t) : nullptr;
        if (!d || designBlank(d)) return false;
        const std::string file = storeDesignFile(e->designsDir, d);
        if (file.empty()) { setToast(T_ERR, S::T_DS_SAVE_ERR); return false; }
        refreshDesignFiles();
        setToast(T_OK, fmt(S::T_DS_SAVED_FMT, file.c_str()));
        return true;
    }
    void startPlacing(int i) {
        if (!fileOk(i) || !canEditDesigns()) return;
        placing = i; dzone = 1;
        if (dtarget == DESIGN_FLAG) {                        // start on the first empty slot
            dtarget = 0;
            for (int t = 0; t < DESIGN_SLOTS; t++) if (designBlank(e->designs.block(t))) { dtarget = t; break; }
        }
        dirty = true;
    }
    void fileMenu(int i) {
        const DesignFile& df = dfiles[i];
        Modal m; m.kind = Modal::MENU; m.title = df.result == DF_OK ? designLabel(df.data.data()) : df.file;
        const bool ok = df.result == DF_OK;
        MenuEntry fl; fl.label = S::M_DS_FLAG; fl.isDefault = true; fl.enabled = ok; fl.reason = fileReason(df);
        fl.run = [this, i]() { placeFile(i, DESIGN_FLAG); };
        MenuEntry sl; sl.label = S::M_DS_SLOT; sl.enabled = ok; sl.reason = fileReason(df);
        sl.run = [this, i]() { startPlacing(i); };
        MenuEntry dl; dl.label = S::M_DS_DELETE; dl.destructive = true;
        dl.run = [this, i]() {
            const std::string file = dfiles[i].file;
            Modal d; d.kind = Modal::DIALOG;
            d.title = fmt(S::D_DS_DEL_FMT, dfiles[i].result == DF_OK ? designLabel(dfiles[i].data.data()).c_str() : file.c_str());
            d.body.push_back(S::D_DS_DEL_BODY);
            DialogButton no; no.label = S::B_NO;
            DialogButton yes; yes.label = S::B_DELETE; yes.destructive = true;
            yes.run = [this, file]() { ::remove((e->designsDir + "/" + file).c_str()); refreshDesignFiles(); setToast(T_INFO, S::T_DS_DELETED); };
            d.buttons = { no, yes };
            push(d);
        };
        m.entries = { fl, sl, dl };
        const int top = std::max(0, std::min(focus[P_DESIGNS] - 5, (int)dfiles.size() + 1 - 6));
        m.anchor = { 56, LIST_Y + (focus[P_DESIGNS] - top) * DROW_PITCH, 560, DROW_H };
        push(m);
    }
    void targetMenu(int t) {
        Modal m; m.kind = Modal::MENU; m.title = targetName(t);
        const uint8_t* d = e->designs.block(t);
        const bool mod = designModified(dbase, e->designs, t);
        MenuEntry rv; rv.label = S::M_DS_REVERT; rv.enabled = mod; rv.reason = S::M_DS_NOCHANGE; rv.isDefault = mod;
        rv.run = [this, t]() { revertDesign(dbase, e->designs, t); setToast(T_INFO, S::T_DS_REVERTED); };
        MenuEntry sv; sv.label = S::M_DS_SAVE; sv.enabled = d && !designBlank(d); sv.reason = S::M_DS_EMPTY_R; sv.isDefault = !mod;
        sv.run = [this, t]() { saveTarget(t); };
        m.entries = { rv, sv };
        const SDL_Rect r = targetRect(t);
        m.anchor = { std::min(r.x, 760), r.y, 420, r.h };
        push(m);
    }
    void designsInput(uint64_t down, uint64_t nav) {
        int& f = focus[P_DESIGNS];
        if (dzone == 0) {
            const int n = 1 + (int)dfiles.size();
            if (nav & HidNpadButton_AnyUp) { f = (f + n - 1) % n; dirty = true; }
            if (nav & HidNpadButton_AnyDown) { f = (f + 1) % n; dirty = true; }
            if ((nav & HidNpadButton_AnyRight) && designsOn()) { dzone = 1; dirty = true; return; }
            if (down & HidNpadButton_Y) {
                if (fileOk(f - 1)) placeFile(f - 1, DESIGN_FLAG);
                else if (f > 0) setToast(T_WARN, fileReason(dfiles[f - 1]));
                return;
            }
            if (!(down & HidNpadButton_A)) return;
            if (f == 0) openReceive(RK_DESIGN); else fileMenu(f - 1);
            return;
        }
        // Zone 1: the 10x10 grid, the flag on its right.
        int& t = dtarget;
        if (t == DESIGN_FLAG) {
            if (nav & HidNpadButton_AnyLeft) { t = 9; dirty = true; }
        } else {
            const int col = t % 10, row = t / 10;
            if (nav & HidNpadButton_AnyUp) { t = ((row + 9) % 10) * 10 + col; dirty = true; }
            if (nav & HidNpadButton_AnyDown) { t = ((row + 1) % 10) * 10 + col; dirty = true; }
            if (nav & HidNpadButton_AnyRight) { t = col == 9 ? DESIGN_FLAG : t + 1; dirty = true; }
            if (nav & HidNpadButton_AnyLeft) {
                if (col > 0) t--;
                else if (placing < 0) dzone = 0;
                dirty = true;
            }
        }
        if (placing >= 0) {
            if (down & HidNpadButton_B) { dzone = 0; f = placing + 1; placing = -1; dirty = true; return; }
            if (down & (HidNpadButton_A | HidNpadButton_Y)) placeFile(placing, t);
            return;
        }
        if (down & HidNpadButton_B) { dzone = 0; dirty = true; return; }
        if (down & HidNpadButton_A) targetMenu(t);
    }

    // ----------------------------- Bells & Miles ---------------------------
    void drawMoney() {
        if (!degradedBanner()) contextBanner("Bounds as in upstream \xC2\xB7 nothing is written until Apply");
        int f = focus[P_MONEY];
        for (int i = 0; i < 4; i++) {
            bool foc = i == f, mod = valModified(base, e->vals, i);
            SDL_Rect r = doubleRow(i, LIST_Y, LIST_W, foc, mod);
            SDL_Color ink = foc ? C::selectInk : C::textPrimary;
            text(fBody, S::VAL_NAME[i], ink, r.x + 32, r.y + 6);
            bool warnW = i == 0 && e->vals[0] > WALLET_GAME_MAX;
            const bool unknown = i == 3 && e->loanUnknown;
            std::string sub = unknown ? fmt(S::LOAN_FIRST_FMT, residentName(0).c_str()) : fmt("0 \xE2\x80\x93 %s", formatThousands(valMax(i)).c_str());
            int sx = r.x + 32;
            if (warnW) {
                if (icons) { icon(IC_WARN, sx, r.y + 38); sx += 28; }
                text(fSmall, S::WALLET_WARN, foc ? C::selectInk : C::warnInk, sx, r.y + 36);
            } else text(fSmall, sub, foc ? C::selectInk : C::textSecond, sx, r.y + 36);
            std::string v = unknown ? std::string(S::DASH) : formatThousands(e->vals[i]);
            if (mod) v = formatThousands(base.vals[i]) + S::ARROW + v;
            textR(fBody, v, foc ? C::selectInk : (mod ? C::modifiedInk : C::textPrimary), r.x + r.w - 28, r.y + (DROW_H - fontH(fBody)) / 2);
        }
    }
    void openMoneyStepper(int i) {
        if (!canEdit()) return;
        Modal m; m.kind = Modal::STEPPER; m.title = S::VAL_NAME[i];
        m.value = e->vals[i]; m.original = base.vals[i]; m.minV = 0; m.maxV = valMax(i);
        m.small = 1000; m.big = 100000; m.money = true;
        m.onOk = [this, i](int64_t v) { e->vals[i] = clampVal(i, v); dirty = true; };
        push(m);
    }
    void moneyMenu(int i) {
        Modal m; m.kind = Modal::MENU; m.title = std::string(S::VAL_NAME[i]) + S::DOT + formatThousands(e->vals[i]);
        MenuEntry md; md.label = S::M_MODIFY; md.isDefault = true; md.run = [this, i]() { openMoneyStepper(i); };
        m.entries.push_back(md);
        MenuEntry ty; ty.label = S::M_TYPE_VALUE;
        ty.run = [this, i]() {
            if (!canEdit() || !e->keyboard) return;
            std::string s = e->keyboard(S::VAL_NAME[i], formatThousands(e->vals[i]).c_str());
            std::string d;
            for (size_t k = 0; k < s.size(); k++) {
                if (s[k] >= '0' && s[k] <= '9') d += s[k];
                else if (s[k] != ',' && s[k] != ' ' && s[k] != '.') { setToast(T_WARN, S::T_BAD_VALUE); return; }
            }
            if (d.empty() || d.size() > 12) { setToast(T_WARN, S::T_BAD_VALUE); return; }
            e->vals[i] = clampVal(i, (int64_t)strtoll(d.c_str(), nullptr, 10));
            dirty = true;
        };
        m.entries.push_back(ty);
        MenuEntry mx; mx.label = S::M_SET_MAX; mx.detail = formatThousands(valMax(i));
        mx.run = [this, i]() { if (canEdit()) { e->vals[i] = valMax(i); dirty = true; } };
        m.entries.push_back(mx);
        MenuEntry z; z.label = i == 3 ? S::M_PAY_LOAN : S::M_SET_ZERO;
        z.run = [this, i]() { if (canEdit()) { e->vals[i] = 0; dirty = true; } };
        m.entries.push_back(z);
        MenuEntry rv; rv.label = S::M_REVERT; rv.enabled = valModified(base, e->vals, i); rv.reason = S::R_NOT_MODIFIED;
        if (rv.enabled) rv.detail = "was " + formatThousands(base.vals[i]);
        rv.run = [this, i]() { revertVal(base, e->vals, i); setToast(T_INFO, S::T_REVERTED); };
        m.entries.push_back(rv);
        m.anchor = { 56, LIST_Y + i * DROW_PITCH, 600, DROW_H };
        push(m);
    }
    void moneyInput(uint64_t down, uint64_t nav) {
        int& f = focus[P_MONEY];
        if (nav & HidNpadButton_AnyUp) { f = (f + 3) % 4; dirty = true; }
        if (nav & HidNpadButton_AnyDown) { f = (f + 1) % 4; dirty = true; }
        if (down & HidNpadButton_Y) openMoneyStepper(f);
        else if (down & HidNpadButton_A) moneyMenu(f);
    }

    // -------------------------------- Turnips ------------------------------
    // Read-only: the week's prices as the game stored them in main.dat. Nothing here
    // can change the save; the panel has no action.
    TurnipWeek tw;
    GameDate nowDate;
    int nowWday = -1;
    bool clockOk = false;
    uint32_t turnipsAt = 0;
    void refreshTurnips() {
        tw = TurnipWeek();
        if (e->turnips) e->turnips(tw);
        nowDate = GameDate(); nowWday = -1;
        clockOk = e->clock && e->clock(nowDate, nowWday) && nowDate.valid && nowWday >= 0 && nowWday <= 6;
        turnipsAt = SDL_GetTicks();
    }
    WeekStatus weekStatus() const { return clockOk ? turnipWeekStatus(tw.saved, nowDate) : WEEK_UNKNOWN; }
    // Current price slot, only when the stored prices are this week's.
    int currentSlot() const { return weekStatus() == WEEK_CURRENT ? turnipSlotAt(nowWday, nowDate.hour) : -1; }
    std::string weekText(const GameDate& g) const {
        int y, m, d;
        civilFromDays(gameWeekStart(g), y, m, d);
        return fmt("Sun %d %s %d", d, S::MONTHS3[(m - 1) % 12], y);
    }
    std::string patternText() const {
        const char* n = turnipPatternName(tw.pattern);
        return n ? std::string(n) : fmt(S::TN_UNKNOWN_PAT, (unsigned)tw.pattern);
    }
    // Thick line made of small squares (the renderer only fills rectangles).
    void lineSeg(int x0, int y0, int x1, int y1, int t, SDL_Color c) {
        int dx = x1 - x0, dy = y1 - y0;
        int n = std::max(std::abs(dx), std::abs(dy));
        int step = std::max(1, t - 1);
        for (int i = 0; i <= n; i += step) fill({ x0 + (n ? dx * i / n : 0) - t / 2, y0 + (n ? dy * i / n : 0) - t / 2, t, t }, c);
        fill({ x1 - t / 2, y1 - t / 2, t, t }, c);
    }
    std::string turnipsDetail() const {
        if (!tw.present) return S::TN_UNSUPPORTED;
        std::string d = fmt(S::TN_DETAIL_FMT, (unsigned)tw.buy, patternText().c_str());
        int cs = currentSlot();
        if (cs >= TURNIP_FIRST_SELL) d += fmt(S::TN_DETAIL_NOW_FMT, turnipSlotName(cs), (unsigned)tw.price[cs]);
        return d;
    }
    void drawTurnips() {
        if (!tw.present) {
            if (!degradedBanner()) contextBanner(S::TN_BANNER);
            textC(fBody, S::TN_UNSUPPORTED, C::textSecond, { 56, 340, 1168, 40 });
            return;
        }
        const WeekStatus ws = weekStatus();
        if (ws == WEEK_PAST) contextBanner(fmt(S::TN_PAST_FMT, weekText(tw.saved).c_str()), "", true);
        else if (ws == WEEK_FUTURE) contextBanner(S::TN_FUTURE, "", true);
        else contextBanner(S::TN_BANNER, clockOk ? fmt(S::TN_WEEK_FMT, weekText(tw.saved).c_str()) : std::string(S::TN_NO_CLOCK));
        const TurnipStats st = turnipStats(tw);
        const int cs = currentSlot();

        // Summary card: buy price, pattern, best price.
        SDL_Rect card = { 56, 196, 600, 100 };
        fillRound(card, 4, C::sunken);
        std::string lab[3] = { S::TN_DAISY, S::TN_PATTERN,
                               st.maxSlot >= 0 ? std::string(S::TN_BEST) + S::DOT + turnipSlotName(st.maxSlot) : std::string(S::TN_BEST) };
        std::string val[3] = { fmt("%u", (unsigned)tw.buy), patternText(), st.maxSlot >= 0 ? fmt("%u", (unsigned)st.max) : std::string("-") };
        const int colX[3] = { 20, 226, 386 }, colW[3] = { 196, 150, 200 };
        for (int i = 0; i < 3; i++) {
            int x = card.x + colX[i];
            text(fSmall, fit(fSmall, lab[i], colW[i]), C::textSecond, x, card.y + 12);
            text(i == 1 ? fBody : fTitle, fit(i == 1 ? fBody : fTitle, val[i], colW[i]), C::textPrimary, x, card.y + (i == 1 ? 50 : 44));
        }
        if (tw.unusual) {
            int x = card.x + 20;
            if (icons) { icon(IC_WARN, x, card.y + 104); x += 28; }
            text(fMicro, S::TN_UNUSUAL, C::warnInk, x, card.y + 106);
        }

        // Week table: Monday..Saturday x AM / PM.
        const int ty = 332, rowH = 40, amX = 276, pmX = 466, cellW = 180;
        textC(fSmall, S::TN_AM, C::textSecond, { amX, ty - 2, cellW, 24 });
        textC(fSmall, S::TN_PM, C::textSecond, { pmX, ty - 2, cellW, 24 });
        for (int day = 1; day <= 6; day++) {
            int y = ty + 24 + (day - 1) * rowH;
            bool today = cs >= TURNIP_FIRST_SELL && cs / 2 == day;
            if (today) fillRound({ 56, y, 600, rowH - 4 }, 4, C::panelAlt);
            text(fBody, S::TN_DAYS[day], today ? C::inkStrong : C::textPrimary, 76, y + (rowH - 4 - fontH(fBody)) / 2);
            for (int half = 0; half < 2; half++) {
                int slot = 2 * day + half;
                SDL_Rect r = { half ? pmX : amX, y, cellW, rowH - 4 };
                bool cur = slot == cs, past = cs >= 0 && slot < cs, best = slot == st.maxSlot;
                if (cur) fillRound(r, 4, C::selectBg);
                SDL_Color ink = cur ? C::selectInk : past ? C::disabledInk : (tw.price[slot] > tw.buy ? C::ok : C::textPrimary);
                std::string v = fmt("%u", (unsigned)tw.price[slot]);
                int w = textWidth(fBody, v);
                int x = r.x + (r.w - w) / 2;
                text(fBody, v, ink, x, r.y + (r.h - fontH(fBody)) / 2);
                if (best) favMark(x - 28, r.y + (r.h - 20) / 2);
            }
        }

        // Week graph.
        SDL_Rect g = { 680, 196, 544, 248 };
        fillRound(g, 4, C::sunken);
        const int gx0 = g.x + 56, gx1 = g.x + g.w - 24, gy0 = g.y + 20, gy1 = g.y + g.h - 44;
        uint32_t lo = std::min(st.min, tw.buy), hi = std::max(st.max, tw.buy);
        if (hi <= lo) hi = lo + 1;
        auto py = [&](uint32_t v) { return gy1 - (int)((double)(v - lo) * (gy1 - gy0) / (double)(hi - lo)); };
        auto px = [&](int slot) { return gx0 + (slot - TURNIP_FIRST_SELL) * (gx1 - gx0) / (TURNIP_SLOTS - 1 - TURNIP_FIRST_SELL); };
        fill({ gx0, gy1 + 8, gx1 - gx0, 2 }, C::lineSoft);
        for (int x = gx0; x < gx1; x += 14) fill({ x, py(tw.buy) - 1, 8, 2 }, C::modifiedInk);   // Daisy Mae's price
        textR(fMicro, fmt("%u", (unsigned)hi), C::textSecond, gx0 - 10, gy0 - 8);
        textR(fMicro, fmt("%u", (unsigned)lo), C::textSecond, gx0 - 10, gy1 - 8);
        for (int s = TURNIP_FIRST_SELL; s + 1 < TURNIP_SLOTS; s++)
            lineSeg(px(s), py(tw.price[s]), px(s + 1), py(tw.price[s + 1]), 3, C::textPrimary);
        for (int s = TURNIP_FIRST_SELL; s < TURNIP_SLOTS; s++) {
            bool cur = s == cs;
            int k = cur ? 12 : 8;
            fill({ px(s) - k / 2, py(tw.price[s]) - k / 2, k, k }, cur ? C::selectBg : (s == st.maxSlot ? C::modified : C::textPrimary));
        }
        for (int day = 1; day <= 6; day++) {
            int cx = (px(2 * day) + px(2 * day + 1)) / 2;
            textC(fMicro, S::TN_DAYS3[day], (cs >= 0 && cs / 2 == day) ? C::inkStrong : C::textSecond, { cx - 30, gy1 + 14, 60, 20 });
        }
        text(fMicro, fit(fMicro, fmt(S::TN_STATS_FMT, (unsigned)st.min, (unsigned)st.max, st.avg), 1224 - 692), C::textSecond, 692, g.y + g.h + 8);

        // Turnips in the pockets and what they are worth.
        SDL_Rect pc = { 680, 484, 544, 108 };
        fillRound(pc, 4, C::sunken);
        TurnipHold h = turnipsInPockets(e->pockets);
        int tx = pc.x + 20;
        if (glyphsOn()) { glyph(ID_TURNIPS_100, tx, pc.y + 14); tx += 32; }
        if (h.turnips == 0) {
            std::string l1 = S::TN_NONE;
            if (h.spoiledSlots) l1 += fmt(S::TN_SPOILED_FMT, h.spoiledSlots, plural(h.spoiledSlots));
            text(fBody, l1, C::textPrimary, tx, pc.y + 10);
            text(fSmall, S::TN_NONE_HINT, C::textSecond, pc.x + 20, pc.y + 50);
            return;
        }
        std::string l1 = fmt(S::TN_HOLD_FMT, formatThousands((uint64_t)h.turnips).c_str());
        if (h.spoiledSlots) l1 += fmt(S::TN_SPOILED_FMT, h.spoiledSlots, plural(h.spoiledSlots));
        text(fBody, fit(fBody, l1, pc.x + pc.w - 20 - tx), C::textPrimary, tx, pc.y + 10);
        std::string l2, l3;
        if (ws != WEEK_CURRENT && ws != WEEK_UNKNOWN) l2 = S::TN_STALE_VALUE;
        else {
            if (cs == 0) l2 = S::TN_SUNDAY;
            else if (cs >= TURNIP_FIRST_SELL)
                l2 = fmt(S::TN_NOW_FMT, turnipSlotName(cs), (unsigned)tw.price[cs], formatThousands((uint64_t)h.turnips * tw.price[cs]).c_str());
            // Best price from now on (the whole week when the clock is unknown).
            int from = cs >= TURNIP_FIRST_SELL ? cs + 1 : TURNIP_FIRST_SELL, bs = -1;
            for (int s = from; s < TURNIP_SLOTS; s++) if (bs < 0 || tw.price[s] > tw.price[bs]) bs = s;
            if (bs < 0) l3 = S::TN_NO_BEST;
            else l3 = fmt(cs >= 0 ? S::TN_BEST_FMT : S::TN_BEST_WEEK_FMT, turnipSlotName(bs), (unsigned)tw.price[bs],
                          formatThousands((uint64_t)h.turnips * tw.price[bs]).c_str());
        }
        if (!l2.empty()) text(fSmall, fit(fSmall, l2, pc.w - 40), C::textSecond, pc.x + 20, pc.y + 48);
        if (!l3.empty()) text(fSmall, fit(fSmall, l3, pc.w - 40), C::textSecond, pc.x + 20, pc.y + 76);
    }

    // ------------------------------- Loadouts ------------------------------
    std::string loPath(int i) const { return e->sdDir + fmt("l_%d.dat", i); }
    void refreshLoadouts() {
        for (int i = 0; i < e->loadoutCount && i < 8; i++) {
            lo[i].exists = fileExists(loPath(i).c_str());
            lo[i].count = 0;
            lo[i].bad = false;
            if (lo[i].exists && loadoutRead(loPath(i).c_str(), lo[i].data, lo[i].slots)) {
                lo[i].count = countItems(imageView(lo[i].data, SLOT_MAX));
                lo[i].lastUsed = lastUsedSlot(lo[i].data);
            } else if (lo[i].exists) lo[i].bad = true;           // truncated or not a pocket snapshot
        }
    }
    void drawLoadouts() {
        if (!degradedBanner()) contextBanner("5 pocket setups on the SD card \xC2\xB7 loading one is a pending change");
        int f = focus[P_LOADOUTS];
        for (int i = 0; i < e->loadoutCount && i < 6; i++) {
            bool foc = i == f;
            SDL_Rect r = doubleRow(i, LIST_Y, 560, foc, false);
            SDL_Color ink = foc ? C::selectInk : C::textPrimary;
            text(fBody, e->loadoutNames[i], ink, r.x + 24, r.y + 6);
            text(fSmall, lo[i].bad ? std::string(S::LO_BAD) : lo[i].exists ? fmt(S::LO_SAVED_FMT, lo[i].count, lo[i].slots) : std::string(S::LO_EMPTY),
                 foc ? C::selectInk : (lo[i].bad ? C::warnInk : lo[i].exists ? C::textSecond : C::disabledInk), r.x + 24, r.y + 36);
        }
        SDL_Rect pv = { 640, LIST_Y, 584, 392 };
        fillRound(pv, 8, C::sunken);
        if (f < 0 || f >= e->loadoutCount) return;
        text(fTitle, e->loadoutNames[f], C::textPrimary, pv.x + 20, pv.y + 12);
        if (!lo[f].exists) { text(fSmall, S::LO_EMPTY, C::disabledInk, pv.x + 20, pv.y + 56); return; }
        if (lo[f].bad) { text(fSmall, S::LO_BAD, C::warnInk, pv.x + 20, pv.y + 56); return; }
        // Preview of the slots the file holds (20 or 40); 4 narrow columns for 40.
        const Pockets lv = imageView(lo[f].data, lo[f].slots);
        const int cols = lo[f].slots / 10, cw = (pv.w - 40) / cols;
        for (int s = 1; s <= lo[f].slots; s++) {
            int col = (s - 1) / 10, row = (s - 1) % 10;
            int x = pv.x + 20 + col * cw, y = pv.y + 56 + row * 32;
            SlotRec r = readSlot(lv, s);
            SDL_Color c = r.id == ID_EMPTY ? C::disabledInk : (s > e->pockets.count ? C::warnInk : C::textPrimary);
            if (cols <= 2) {
                text(fSmall, fmt("%2d", s), C::textSecond, x, y);
                glyph(r.id, x + 30, y);
                text(fSmall, fit(fSmall, slotText(lv, s), cw - 48 - nameShift()), c, x + 32 + nameShift(), y);
            } else {
                glyph(r.id, x, y);
                text(fMicro, fit(fMicro, r.id == ID_EMPTY ? std::string("\xC2\xB7") : slotText(lv, s), cw - 8 - nameShift()), c, x + nameShift(), y + 2);
            }
        }
        if (lo[f].lastUsed > e->pockets.count)
            text(fMicro, fit(fMicro, fmt(S::LO_TOO_BIG_FMT, lo[f].lastUsed, e->pockets.count), pv.w - 40), C::warnInk, pv.x + 20, pv.y + pv.h - 24);
    }
    void loadLoadout(int i) {
        if (!canEdit()) return;
        uint8_t tmp[ALL_SLOTS_BYTES]; int n = 0;
        if (!loadoutRead(loPath(i).c_str(), tmp, n)) { setToast(T_ERR, S::T_LO_BAD); return; }   // I12
        // Never a partial load: a loadout with items beyond the slots this player has is refused.
        int last = lastUsedSlot(tmp);
        if (last > e->pockets.count) { showError(fmt(S::LO_TOO_BIG_FMT, last, e->pockets.count), S::D_BLOCKED_TITLE); return; }
        const Pockets src = imageView(tmp, SLOT_MAX);
        for (int s = 1; s <= e->pockets.count; s++) memcpy(e->pockets.rec(s), src.rec(s), REC_SIZE);
        panel = P_POCKETS;
        setToast(T_INFO, fmt(S::T_LO_LOADED_FMT, e->loadoutNames[i]));
    }
    void loadoutsMenu(int i) {
        Modal m; m.kind = Modal::MENU; m.title = e->loadoutNames[i];
        MenuEntry ld; ld.label = S::M_LOAD_LO; ld.isDefault = true; ld.enabled = lo[i].exists && !lo[i].bad;
        ld.reason = lo[i].bad ? S::LO_BAD : S::LO_EMPTY;
        ld.run = [this, i]() { askLoadLoadout(i); };
        m.entries.push_back(ld);
        MenuEntry sv; sv.label = S::M_SAVE_LO;
        sv.run = [this, i]() {
            auto doSaveLo = [this, i]() {
                if (loadoutWrite(loPath(i).c_str(), e->pockets)) setToast(T_OK, fmt(S::T_LO_SAVED_FMT, e->loadoutNames[i]));
                else setToast(T_ERR, S::T_LO_WRITE);
                refreshLoadouts();
            };
            if (!lo[i].exists) { doSaveLo(); return; }
            Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::D_LO_REPLACE_FMT, e->loadoutNames[i]);
            d.body.push_back(S::D_LO_REPLACE_BODY);
            DialogButton no; no.label = S::B_NO;
            DialogButton yes; yes.label = S::B_REPLACE; yes.run = doSaveLo;
            d.buttons.push_back(no); d.buttons.push_back(yes);
            push(d);
        };
        m.entries.push_back(sv);
        MenuEntry dl; dl.label = S::M_DELETE_LO; dl.destructive = true; dl.enabled = lo[i].exists; dl.reason = S::LO_EMPTY;
        dl.run = [this, i]() {
            Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::D_LO_DEL_FMT, e->loadoutNames[i]);
            DialogButton no; no.label = S::B_NO;
            DialogButton yes; yes.label = S::B_DELETE; yes.destructive = true;
            yes.run = [this, i]() { ::remove(loPath(i).c_str()); refreshLoadouts(); setToast(T_INFO, S::T_LO_DELETED); };
            d.buttons.push_back(no); d.buttons.push_back(yes);
            push(d);
        };
        m.entries.push_back(dl);
        m.anchor = { 56, LIST_Y + i * DROW_PITCH, 560, DROW_H };
        push(m);
    }
    void askLoadLoadout(int i) {
        if (!canEdit()) return;
        if (pendingPockets(base, e->pockets) == 0) { loadLoadout(i); return; }
        Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::D_LO_LOAD_FMT, e->loadoutNames[i]);
        d.body.push_back(S::D_LO_LOAD_BODY);
        DialogButton no; no.label = S::B_CANCEL;
        DialogButton yes; yes.label = S::B_LOAD; yes.run = [this, i]() { loadLoadout(i); };
        d.buttons.push_back(no); d.buttons.push_back(yes);
        push(d);
    }
    void loadoutsInput(uint64_t down, uint64_t nav) {
        int n = std::min(e->loadoutCount, 6);
        if (n <= 0) return;
        int& f = focus[P_LOADOUTS];
        if (nav & HidNpadButton_AnyUp) { f = (f + n - 1) % n; dirty = true; }
        if (nav & HidNpadButton_AnyDown) { f = (f + 1) % n; dirty = true; }
        if (down & HidNpadButton_Y) { if (lo[f].exists) askLoadLoadout(f); }
        else if (down & HidNpadButton_A) loadoutsMenu(f);
    }

    // -------------------------------- System -------------------------------
    enum SysRow { SR_RESTORE, SR_SESSION, SR_DOCTOR, SR_RELOAD, SR_ABOUT, SR_QUIT, SR_COUNT };
    // Why a NAND action is blocked right now (empty = allowed). Invariants I5-I7, I9.
    std::string blockedReason(int row) {
        int n = pending();
        if (!e->editSupported) return viewingOther() ? S::BLOCKED_VIEW : S::BLOCKED_RO;
        if (tainted) return S::BLOCKED_TAINT;
        if (n > 0) return fmt(S::BLOCKED_FMT, n, plural(n));
        if (row == SR_RESTORE && !backupTrusted) return S::BLOCKED_TRUST;
        if (row == SR_SESSION && !sessionWritten) return S::BLOCKED_SESSION;
        return std::string();
    }
    void refreshInfo() { if (e->info) { e->info(info); infoValid = true; } }
    // True when the save on the console has a region hash that doesn't match its data: the
    // game refuses such a save. Apply and the Save Doctor both write consistent hashes.
    bool hashStale() {
        if (!ready() || !e->editSupported || !e->info) return false;
        if (!infoValid) refreshInfo();
        return info.pRegOk < info.pRegCount || info.mRegOk < info.mRegCount;
    }
    void drawSystem() {
        fillRound({ 56, 150, 1168, 40 }, 4, C::warnBg);
        int bx = 68;
        if (icons) { icon(IC_WARN, bx, 160); bx += 28; }
        text(fSmall, S::SYS_BANNER, C::warnInk, bx, 150 + (40 - fontH(fSmall)) / 2);
        const char* titles[SR_COUNT] = { S::SYS_RESTORE, S::SYS_SESSION, S::SYS_DOCTOR, S::SYS_RELOAD, S::SYS_ABOUT, S::SYS_QUIT };
        const char* subs[SR_COUNT] = { S::SYS_RESTORE_SUB, S::SYS_SESSION_SUB, S::SYS_DOCTOR_SUB, S::SYS_RELOAD_SUB, S::SYS_ABOUT_SUB, S::SYS_QUIT_SUB };
        int f = focus[P_SYSTEM];
        for (int i = 0; i < SR_COUNT; i++) {
            bool foc = i == f, danger = i <= SR_DOCTOR;
            SDL_Rect r = { LIST_X, 200 + i * 65, 600, 61 };          // 6 rows: a little tighter than doubleRow()
            fillRound(r, 4, foc ? C::selectBg : (i % 2 ? C::panelAlt : C::panel));
            std::string why = danger ? blockedReason(i) : std::string();
            SDL_Color ink = foc ? C::selectInk : (danger ? C::error : C::textPrimary);
            int w = text(fBody, titles[i], ink, r.x + 24, r.y + 3);
            if (danger) badge(S::BADGE_WRITES, C::errorBg, C::errorInk, r.x + 24 + w + 12, r.y + 6);
            if (!why.empty()) {
                text(fSmall, why, foc ? C::selectInk : C::warnInk, r.x + 24, r.y + 32);
                if (icons) icon(foc ? IC_LOCK_LIGHT : IC_LOCK, r.x + r.w - 36, r.y + 20);
            } else text(fSmall, subs[i], foc ? C::selectInk : C::textSecond, r.x + 24, r.y + 32);
        }
        // Info pane (read-only diagnostics)
        SDL_Rect pv = { 680, 204, 544, 384 };
        fillRound(pv, 8, C::sunken);
        text(fTitle, S::INFO_TITLE, C::textPrimary, pv.x + 20, pv.y + 12);
        if (!infoValid) refreshInfo();
        std::vector<std::pair<std::string, std::string>> L;
        L.push_back({ "Version", e->version });
        L.push_back({ "Save files", info.saveSizeOk ? fmt("3.0.x layout (supported) \xC2\xB7 %d pocket slots", e->pockets.count) : std::string("unexpected size (read-only)") });
        L.push_back({ "Region hashes", fmt("personal %d/%d \xC2\xB7 main %d/%d", info.pRegOk, info.pRegCount, info.mRegOk, info.mRegCount) });
        L.push_back({ "Heal fields", info.poisonAllZero ? "already 0 (no-op)" : "non-zero (zeroed on Apply)" });
        L.push_back({ "SD backup", (info.backupPersonal >= 0 && info.backupMain >= 0) ? std::string(backupTrusted ? "present" : "present, NOT trusted") : std::string("none") });
        L.push_back({ "Pre-edit backup", (info.sessionPersonal >= 0 && info.sessionMain >= 0) ? std::string(sessionWritten ? "ready (before this app's first write)" : "from an older save state") : std::string("none") });
        std::string names = fmt("%d names", (int)items().size());
        if (glyphsOn()) {
            names += fmt(" \xC2\xB7 %d pictures", e->glyphs->glyphCount());
            if (e->glyphs->ignoredLines()) names += fmt(" (%d rule%s ignored)", e->glyphs->ignoredLines(), plural(e->glyphs->ignoredLines()));
        } else names += " \xC2\xB7 no pictures";
        L.push_back({ "Items", names });
        int nf = e->favorites ? (int)e->favorites->list().size() : 0;
        std::string favs = fmt("%d", nf);
        if (e->favorites && e->favorites->missingBuiltins()) favs += fmt(" (%d built-in not found)", e->favorites->missingBuiltins());
        if (e->favorites && e->favorites->ignoredLines()) favs += fmt(" \xC2\xB7 %d line%s ignored", e->favorites->ignoredLines(), plural(e->favorites->ignoredLines()));
        L.push_back({ "Favorites", favs });
        std::string ns = e->stack ? fmt("%d items", e->stack->singleCount()) : std::string("-");
        if (e->stack && e->stack->fileIgnored()) ns += fmt(" \xC2\xB7 %d rule%s ignored", e->stack->fileIgnored(), plural(e->stack->fileIgnored()));
        L.push_back({ "1/slot", ns });
        std::string sl = (e->limits && e->limits->loaded()) ? fmt("%d items", e->limits->known()) : std::string("item_stacks.txt missing (1..99)");
        if (e->limits && e->limits->ignoredLines()) sl += fmt(" \xC2\xB7 %d line%s ignored", e->limits->ignoredLines(), plural(e->limits->ignoredLines()));
        L.push_back({ "Stack limits", sl });
        for (size_t i = 0; i < L.size(); i++) {
            int y = pv.y + 56 + (int)i * 32;
            text(fSmall, L[i].first, C::textSecond, pv.x + 20, y);
            text(fSmall, fit(fSmall, L[i].second, 340), C::textPrimary, pv.x + 184, y);
        }
    }
    void systemInput(uint64_t down, uint64_t nav) {
        int& f = focus[P_SYSTEM];
        if (nav & HidNpadButton_AnyUp) { f = (f + SR_COUNT - 1) % SR_COUNT; dirty = true; }
        if (nav & HidNpadButton_AnyDown) { f = (f + 1) % SR_COUNT; dirty = true; }
        if (!(down & HidNpadButton_A)) return;                   // Y does nothing here on purpose
        switch (f) {
            case SR_RESTORE: askRestore(false); break;
            case SR_SESSION: askRestore(true); break;
            case SR_DOCTOR: askDoctor(); break;
            case SR_RELOAD:
                if (e->reloadLists) e->reloadLists();
                rebuildGroups();
                infoValid = false;
                setToast(T_OK, S::T_RELOADED);
                if (e->favorites && e->favorites->ignoredLines())
                    setToast(T_WARN, fmt(S::T_FAV_IGNORED_FMT, e->favorites->ignoredLines(), plural(e->favorites->ignoredLines())));
                break;
            case SR_ABOUT: openAbout(); break;
            default: requestQuit(); break;
        }
    }

    // --------------------------- About and updates -------------------------
    void openAbout() {
        konami = 0;
        Modal m; m.kind = Modal::DIALOG; m.about = true; m.title = S::AB_TITLE;
        if (e->updater) { DialogButton c; c.label = S::B_CHECK; c.run = [this]() { askUpdateCheck(); }; m.buttons.push_back(c); }
        DialogButton x; x.label = S::B_CLOSE; m.buttons.push_back(x);
        m.safe = m.focus = (int)m.buttons.size() - 1;
        push(m);
    }
    void drawAbout(Modal& m) {
        fill({ 0, 0, 1280, 640 }, C::veil);
        SDL_Rect r = { 190, 104, 900, 440 };
        boxFrame(r, C::wood);
        fillRound({ r.x + 3, r.y + 3, r.w - 6, 53 }, 6, C::wood);
        text(fTitle, m.title, C::selectInk, r.x + 24, r.y + 3 + (53 - fontH(fTitle)) / 2);
        int tx = r.x + 32;
        if (author) {                                                 // 48x48 drawing shown x4: whole pixels
            fillRound({ r.x + 32, r.y + 84, 204, 204 }, 4, C::wood);
            ops.push_back({ Op::TEX, { r.x + 38, r.y + 90, 192, 192 }, C::panel, author, { 0, 0, 0, 0 }, false, false });
            textC(fBody, S::AB_AUTHOR, C::textPrimary, { r.x + 32, r.y + 294, 204, 36 });
            tx = r.x + 268;
        }
        int y = r.y + 80;
        std::string name = std::string(S::APP_TITLE) + " " + e->version + (e->label.empty() ? std::string() : S::DOT + e->label);
        if (!author) name += std::string(S::DOT) + S::AB_AUTHOR;
        text(fBody, name, C::textPrimary, tx, y); y += 34;
        text(fSmall, S::AB_URL, C::textSecond, tx, y); y += 42;
        for (int i = 0; i < 5; i++, y += 30) {
            text(fSmall, S::AB_CREDITS[i][0], C::textSecond, tx, y);
            text(fSmall, S::AB_CREDITS[i][1], C::textPrimary, tx + 152, y);
        }
        text(fSmall, S::AB_NOTE, C::textSecond, tx, y + 10);
        int x = r.x + 32;
        for (size_t i = 0; i < m.buttons.size(); i++) {
            int bw = textWidth(fBody, m.buttons[i].label) + 48;
            dialogButton({ x, r.y + r.h - 72, bw, 48 }, m.buttons[i], (int)i == m.focus);
            x += bw + 16;
        }
        const char* side = e->fromStore ? S::AB_STORE : (e->updater && e->updater->testChannel()) ? S::AB_TESTING : nullptr;
        if (side)                                                     // where Check for updates would be / what it checks
            text(fSmall, fit(fSmall, side, r.x + r.w - 24 - (x + 8)), C::textSecond, x + 8, r.y + r.h - 72 + (48 - fontH(fSmall)) / 2);
        if (konami >= 4)                                              // the code is on its way: one dot per key
            for (int i = 0; i < 10; i++) fillRound({ r.x + r.w - 24 - (10 - i) * 14, r.y + 20, 8, 8 }, 2, i < konami ? C::selectInk : C::woodMute);
    }
    // ------------------------ Developer screen (hidden) --------------------
    // ↑ ↑ ↓ ↓ ← → ← → B A in About. Returns true when the key was part of the code and must
    // not do anything else (only B right after the 8 arrows, and the final A).
    // One key per press, whatever else the controller reports with it: the d-pad and both sticks
    // count as arrows.
    static uint64_t konamiKeyOf(uint64_t down) {
        if (down & HidNpadButton_AnyUp) return HidNpadButton_Up;
        if (down & HidNpadButton_AnyDown) return HidNpadButton_Down;
        if (down & HidNpadButton_AnyLeft) return HidNpadButton_Left;
        if (down & HidNpadButton_AnyRight) return HidNpadButton_Right;
        if (down & HidNpadButton_B) return HidNpadButton_B;
        if (down & HidNpadButton_A) return HidNpadButton_A;
        return 0;
    }
    bool konamiKey(uint64_t down) {
        static const uint64_t SEQ[10] = { HidNpadButton_Up, HidNpadButton_Up, HidNpadButton_Down, HidNpadButton_Down, HidNpadButton_Left,
                                          HidNpadButton_Right, HidNpadButton_Left, HidNpadButton_Right, HidNpadButton_B, HidNpadButton_A };
        const uint64_t key = konamiKeyOf(down);
        if (!key) return false;
        const int before = konami;
        if (key == SEQ[konami]) konami++; else konami = key == SEQ[0] ? 1 : 0;
        if (konami != before) dirty = true;                          // the progress dots
        if (konami == 9) return true;
        if (konami == 10) { konami = 0; openDev(); return true; }
        return false;
    }
    void openDev(int focusAt = -1) {
        Modal m; m.kind = Modal::DIALOG; m.dev = true; m.title = S::DEV_TITLE;
        if (e->updater) {
            DialogButton t; t.label = e->updater->testChannel() ? S::DEV_TEST_ON : S::DEV_TEST_OFF;
            t.run = [this]() {
                const bool on = !e->updater->testChannel();
                e->updater->setTestChannel(on);
                setToast(T_INFO, on ? S::T_DEV_TEST_ON : S::T_DEV_TEST_OFF);
                openDev(0);                                           // labels change: show it again
            };
            m.buttons.push_back(t);
            DialogButton c; c.label = S::DEV_CHECK; c.run = [this]() { askUpdateCheck(); }; m.buttons.push_back(c);
        }
        if (e->devReport) {
            DialogButton r; r.label = S::DEV_REPORT;
            const int at = (int)m.buttons.size();
            r.run = [this, at]() { const bool ok = e->devReport(); setToast(ok ? T_OK : T_ERR, ok ? S::T_DEV_REPORT : S::T_DEV_REPORT_FAIL); openDev(at); };
            m.buttons.push_back(r);
        }
        DialogButton x; x.label = S::B_CLOSE; m.buttons.push_back(x);
        m.safe = (int)m.buttons.size() - 1;
        m.focus = focusAt >= 0 && focusAt < (int)m.buttons.size() ? focusAt : m.safe;
        if (e->devInfo) {
            std::vector<std::pair<std::string, std::string>> rows;
            e->devInfo(rows);
            for (const auto& r : rows) { m.body.push_back(r.first); m.body.push_back(r.second); }   // label, value pairs
        }
        push(m);
    }
    void drawDev(Modal& m) {
        fill({ 0, 0, 1280, 640 }, C::veil);
        SDL_Rect r = { 90, 60, 1100, 560 };
        boxFrame(r, C::wood);
        fillRound({ r.x + 3, r.y + 3, r.w - 6, 53 }, 6, C::wood);
        text(fTitle, m.title, C::selectInk, r.x + 24, r.y + 3 + (53 - fontH(fTitle)) / 2);
        int y = r.y + 72;
        for (size_t i = 0; i + 1 < m.body.size() && y < r.y + r.h - 96; i += 2, y += 30) {
            text(fSmall, m.body[i], C::textSecond, r.x + 24, y);
            text(fSmall, fit(fSmall, m.body[i + 1], r.w - 220), C::textPrimary, r.x + 190, y);
        }
        int x = r.x + 24;
        for (size_t i = 0; i < m.buttons.size(); i++) {
            int bw = textWidth(fBody, m.buttons[i].label) + 48;
            dialogButton({ x, r.y + r.h - 72, bw, 48 }, m.buttons[i], (int)i == m.focus);
            x += bw + 16;
        }
    }
    void askUpdateCheck() {
        Modal d; d.kind = Modal::DIALOG; d.title = S::U_ASK_TITLE; d.body.push_back(S::U_ASK_B1); d.body.push_back(S::U_ASK_B2);
        DialogButton no; no.label = S::B_CANCEL;
        DialogButton yes; yes.label = S::B_CONNECT;
        yes.run = [this]() {
            if (!e->updater->online()) { showError(S::U_E_OFFLINE, S::U_ERR_TITLE); return; }
            e->updater->check();
            pushProgress(S::U_CHECKING);
        };
        d.buttons.push_back(no); d.buttons.push_back(yes);
        push(d);
    }
    void pushProgress(const char* title) {
        Modal m; m.kind = Modal::PROGRESS; m.title = title; m.body.push_back(S::U_PROGRESS_HINT);
        push(m);
    }
    void drawProgress(const Modal& m) {
        fill({ 0, 0, 1280, 640 }, C::veil);
        SDL_Rect r = { 360, 230, 560, 180 };
        boxFrame(r, C::wood);
        fillRound({ r.x + 3, r.y + 3, r.w - 6, 53 }, 6, C::wood);
        text(fTitle, m.title, C::selectInk, r.x + 24, r.y + 3 + (53 - fontH(fTitle)) / 2);
        SDL_Rect bar = { r.x + 24, r.y + 84, r.w - 48, 20 };
        fillRound(bar, 4, C::sunken);
        if (m.percent > 0) fillRound({ bar.x, bar.y, std::max(12, bar.w * std::min(100, m.percent) / 100), bar.h }, 4, C::selectBg);
        if (!m.body.empty()) text(fSmall, m.body[0], C::textSecond, r.x + 24, r.y + 124);
        if (m.percent >= 0) textR(fSmall, fmt("%d %%", std::min(100, m.percent)), C::textPrimary, r.x + r.w - 24, r.y + 124);
    }
    // Follows the worker thread while a progress box is open.
    void pollUpdate() {
        if (!e || !e->updater || modals.empty() || modals.back().kind != Modal::PROGRESS) return;
        Modal& m = modals.back();
        switch (e->updater->state()) {
            case UPD_CHECKING: return;
            case UPD_DOWNLOADING: { int p = e->updater->percent(); if (p != m.percent) { m.percent = p; dirty = true; } return; }
            case UPD_PREPARING: if (m.title != S::U_PREPARING) { m.title = S::U_PREPARING; m.percent = 100; dirty = true; } return;
            default: break;
        }
        popModal();
        switch (e->updater->state()) {
            case UPD_UP_TO_DATE: showError(fmt(S::U_UPTODATE_FMT, e->version.c_str()), S::U_UPTODATE_TITLE); break;
            case UPD_AVAILABLE: showAvailable(); break;
            case UPD_READY: askInstall(); break;
            case UPD_CANCELLED: setToast(T_INFO, S::U_CANCELLED); break;
            default: showError(updateErrorText(e->updater->error()), S::U_ERR_TITLE); break;
        }
    }
    static const char* updateErrorText(UpdateError x) {
        switch (x) {
            case UE_OFFLINE: return S::U_E_OFFLINE;
            case UE_TLS: return S::U_E_TLS;
            case UE_HTTP: return S::U_E_HTTP;
            case UE_LIMIT: return S::U_E_LIMIT;
            case UE_RELEASE: return S::U_E_RELEASE;
            case UE_CHECKSUM: return S::U_E_CHECKSUM;
            case UE_PACKAGE: return S::U_E_PACKAGE;
            case UE_SD: return S::U_E_SD;
            default: return S::U_E_NETWORK;
        }
    }
    void showAvailable() {
        const ReleaseInfo& rel = e->updater->release();
        Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::U_AVAIL_FMT, rel.version.c_str());
        d.body.push_back(fmt(S::U_AVAIL_SIZE_FMT, e->version.c_str(), rel.size / 1048576.0));
        for (size_t i = 0; i < rel.highlights.size(); i++) d.body.push_back(fit(fBody, S::U_BULLET + rel.highlights[i], 660));
        DialogButton no; no.label = S::B_NOT_NOW;
        DialogButton go; go.label = S::B_DOWNLOAD;
        go.run = [this]() {
            if (!e->updater->canInstall()) { showError(S::U_PLACE, S::U_ERR_TITLE); return; }
            if (pending() > 0) { blockedDialog(S::U_PENDING); return; }
            e->updater->download();
            pushProgress(S::U_DOWNLOADING);
            modals.back().percent = 0;
        };
        d.buttons.push_back(no); d.buttons.push_back(go);
        push(d);
    }
    void askInstall() {
        Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::U_READY_TITLE_FMT, e->updater->release().version.c_str());
        d.body.push_back(S::U_READY_B1); d.body.push_back(S::U_READY_B2);
        DialogButton no; no.label = S::B_NOT_NOW; no.run = [this]() { e->updater->discard(); setToast(T_INFO, S::U_CANCELLED); };
        DialogButton go; go.label = S::B_INSTALL;
        go.run = [this]() {
            if (pending() > 0) { e->updater->discard(); blockedDialog(S::U_PENDING); return; }   // can't happen: the box is modal
            install = true; quit = true;
        };
        d.buttons.push_back(no); d.buttons.push_back(go);
        push(d);
    }
    void blockedDialog(const std::string& why) { showError(why, S::D_BLOCKED_TITLE); }
    static const char* backupText(BackupCheck c) {
        switch (c) {
            case BC_MISSING: return S::BK_MISSING;
            case BC_SIZE: return S::BK_SIZE;
            case BC_READ: return S::BK_READ;
            case BC_CORRUPT: return S::BK_CORRUPT;
            case BC_NOMEM: return S::BK_NOMEM;
            case BC_STALE_HASH: return S::BK_STALE_HASH;
            default: return "";
        }
    }
    void dangerDialog(const char* subtitle, const char* b1, const char* b2, const char* holdLabel, std::function<void()> run) {
        Modal m; m.kind = Modal::DIALOG; m.danger = true; m.title = S::DANGER_TITLE; m.subtitle = subtitle;
        m.body.push_back(b1); m.body.push_back(b2);
        DialogButton c; c.label = S::B_CANCEL;
        DialogButton h; h.label = holdLabel; h.destructive = true; h.hold = true; h.run = run;
        m.buttons.push_back(c); m.buttons.push_back(h); m.safe = 0; m.focus = 0;
        push(m);
    }
    void askRestore(bool session) {
        std::string why = blockedReason(session ? SR_SESSION : SR_RESTORE);
        if (!why.empty()) { blockedDialog(why); return; }
        BackupCheck c = e->checkBackup ? e->checkBackup(session) : BC_MISSING;           // I8
        if (c != BC_OK) { blockedDialog(backupText(c)); return; }
        if (session) dangerDialog(S::D_SESSION_SUB, S::D_SESSION_B1, S::D_SESSION_B2, S::B_HOLD_RESTORE, [this]() { runRestore(true); });
        else dangerDialog(S::D_RESTORE_SUB, S::D_RESTORE_B1, S::D_RESTORE_B2, S::B_HOLD_RESTORE, [this]() { runRestore(false); });
    }
    bool ensureSessionBackup() {
        if (!e->writeSessionBackup) return false;
        bool ok = e->writeSessionBackup();
        if (ok) { sessionWritten = true; infoValid = false; }
        return ok;
    }
    // Runs `go` once the pre-edit backup is on the SD card. If it can't be written (card
    // full...), the user decides: a rescue must not be refused for lack of SD space.
    void afterPreEditBackup(const char* body, const char* anywayLabel, std::function<void()> go) {
        if (ensureSessionBackup()) { go(); return; }
        Modal d; d.kind = Modal::DIALOG; d.title = S::D_SESSION_FAIL_TITLE; d.body.push_back(body);
        DialogButton c; c.label = S::B_CANCEL;
        DialogButton a; a.label = anywayLabel; a.destructive = true;
        a.run = [this, go]() { withWait(go); };
        d.buttons.push_back(c); d.buttons.push_back(a);
        push(d);
    }
    void restoreNow() {
        EngineResult r = e->restore();
        infoValid = false;
        if (r == ER_OK) { snapshotAll(); setToast(T_OK, S::T_RESTORED); }
        else if (r == ER_RESTORE_MISSING) showError(S::BK_MISSING);
        else if (r == ER_RESTORE_SIZE) showError(S::BK_SIZE);
        else if (r == ER_RESTORE_READ) showError(S::BK_READ);
        else showError(S::E_RESTORE_FAILED);
    }
    void runRestore(bool session) {
        withWait([this, session]() {
            if (session) {
                // The copy overwrites backup_*.dat: if it stops half-way the regular backup is a
                // mix of two states (each file valid on its own), so it must not be offered (I6).
                infoValid = false;
                if (!e->sessionToBackup || !e->sessionToBackup()) { backupTrusted = false; showError(S::E_SESSION_TO_BACKUP); return; }
                BackupCheck c = e->checkBackup(false);
                if (c != BC_OK) { backupTrusted = false; showError(backupText(c)); return; }
                backupTrusted = true;
                restoreNow();
                return;
            }
            afterPreEditBackup(S::D_SESSION_FAIL_DIRECT, S::B_RESTORE_ANYWAY, [this]() { restoreNow(); });
        });
    }
    void askDoctor() {
        std::string why = blockedReason(SR_DOCTOR);
        if (!why.empty()) { blockedDialog(why); return; }
        dangerDialog(S::D_DOCTOR_SUB, S::D_DOCTOR_B1, S::D_DOCTOR_B2, S::B_HOLD_REPAIR, [this]() {
            withWait([this]() {
                afterPreEditBackup(S::D_SESSION_FAIL_DIRECT, S::B_REPAIR_ANYWAY, [this]() {
                    EngineResult r = e->doctor();
                    infoValid = false;
                    if (r == ER_OK || r == ER_OK_NO_FORENSIC) {
                        snapshotAll();
                        showError(r == ER_OK ? S::D_REPAIRED_BODY : S::D_REPAIRED_NOFOR, S::D_REPAIRED_TITLE);
                    } else if (r == ER_HASH) {
                        showError(S::E_HASH);                        // stopped before the repair pass: nothing written
                    } else {
                        tainted = true;                              // I7: origP no longer matches the NAND
                        showError(S::E_DOCTOR_FAILED, S::D_DOCTOR_FAILED_TITLE);
                    }
                });
            });
        });
    }

    // ---------------------------- Review / Apply ---------------------------
    void buildReviewRows(Modal& m) {
        m.rows.clear();
        int np = pendingPockets(base, e->pockets), nv = pendingVals(base, e->vals), nd = pendingDesignCount();
        if (np) {
            ReviewRow h; h.kind = 0; h.target = fmt("%s \xC2\xB7 %d", S::REVIEW_GROUP_POCKETS, np); m.rows.push_back(h);
            for (int s = 1; s <= e->pockets.count; s++) if (slotModified(base, e->pockets, s)) {
                ReviewRow r; r.kind = 1; r.slot = s; r.target = fmt(S::SLOT_DETAIL_FMT, s);
                r.before = baseText(s); r.after = slotText(e->pockets, s);
                r.beforeId = baseSlot(base, s).id; r.afterId = readSlot(e->pockets, s).id;
                if (r.before == r.after) r.after += " (attributes)";
                m.rows.push_back(r);
            }
        }
        if (nv) {
            ReviewRow h; h.kind = 0; h.target = fmt("%s \xC2\xB7 %d", S::REVIEW_GROUP_MONEY, nv); m.rows.push_back(h);
            for (int i = 0; i < 4; i++) if (valModified(base, e->vals, i)) {
                ReviewRow r; r.kind = 2; r.idx = i; r.target = S::VAL_NAME[i];
                r.before = formatThousands(base.vals[i]); r.after = formatThousands(e->vals[i]);
                m.rows.push_back(r);
            }
        }
        if (nd) {
            ReviewRow h; h.kind = 0; h.target = fmt("%s \xC2\xB7 %d", S::REVIEW_GROUP_DESIGNS, nd); m.rows.push_back(h);
            for (int k = 0; k < DESIGN_TARGETS; k++) {
                const int t = k == 0 ? DESIGN_FLAG : k - 1;               // the flag first
                if (!designModified(dbase, e->designs, t)) continue;
                ReviewRow r; r.kind = 3; r.idx = t; r.target = targetName(t);
                r.before = designLabel(baseDesign(dbase, t)); r.after = designLabel(e->designs.block(t));
                m.rows.push_back(r);
            }
        }
        m.buttons.clear();
        if (np + nv + nd > 0) {
            DialogButton a; a.label = S::B_APPLY; a.run = [this]() { startApply(false); };
            DialogButton aq; aq.label = S::B_APPLY_QUIT; aq.run = [this]() { startApply(true); };
            DialogButton d; d.label = S::B_DISCARD_ALL; d.destructive = true; d.run = [this]() { askDiscard(); };
            DialogButton q; q.label = S::B_QUIT_NOAPPLY; q.run = [this]() { requestQuit(); };
            DialogButton b; b.label = S::B_BACK;
            m.buttons = { a, aq, d, q, b };
            m.safe = 4;
        } else {
            DialogButton q; q.label = S::B_QUIT; q.run = [this]() { quit = true; };
            DialogButton b; b.label = S::B_BACK;
            m.buttons = { q, b };
            m.safe = 1;
        }
        m.focus = 0;
        m.rowFocus = -1;
        m.top = 0;
    }
    void openReview() {
        Modal m; m.kind = Modal::REVIEW;
        buildReviewRows(m);
        modals.clear();
        push(m);
    }
    void drawReviewScreen(Modal& m) {
        int n = pending();
        fill({ 32, 88, 1216, 56 }, C::woodDark);
        text(fSmall, fmt(S::REVIEW_BANNER_FMT, n, plural(n)), C::woodInk, 56, 88 + (56 - fontH(fSmall)) / 2);
        if (m.rows.empty()) {
            emptyState(S::REVIEW_NONE, "");
        } else {
            const int VIS = 7;
            if (m.rowFocus >= 0) {
                if (m.rowFocus < m.top) m.top = m.rowFocus;
                if (m.rowFocus >= m.top + VIS) m.top = m.rowFocus - VIS + 1;
            }
            for (int i = m.top; i < std::min((int)m.rows.size(), m.top + VIS); i++) {
                const ReviewRow& r = m.rows[i];
                int y = 156 + (i - m.top) * ROW_PITCH;
                SDL_Rect rr = { LIST_X, y, LIST_W, ROW_H };
                if (r.kind == 0) {
                    fillRound({ LIST_X, y + 4, LIST_W, 32 }, 4, C::panelAlt);
                    text(fSmall, r.target, C::textSecond, LIST_X + 16, y + 4 + (32 - fontH(fSmall)) / 2);
                    continue;
                }
                bool foc = i == m.rowFocus;
                if (foc) fillRound(rr, 4, C::selectBg);
                fill({ rr.x, rr.y, 8, rr.h }, C::modified);
                SDL_Color ink = foc ? C::selectInk : C::textPrimary;
                textMid(fBody, r.target, ink, 80, rr);
                int sh = r.kind == 1 ? nameShift() + (glyphsOn() ? 4 : 0) : 0;   // pocket rows: room for the picture
                if (r.kind == 3) {                                   // design rows: the two pictures
                    sh = 44;
                    designThumb(baseDesign(dbase, r.idx), { 260, rr.y + 4, 32, 32 });
                    designThumb(e->designs.block(r.idx), { 680, rr.y + 4, 32, 32 });
                } else {
                    glyph(r.beforeId, 260, rr.y + 8);
                    glyph(r.afterId, 680, rr.y + 8);
                }
                textMid(fBody, fit(fBody, r.before, 360 - sh), foc ? C::selectInk : C::textSecond, 260 + sh, rr);
                textMid(fBody, "\xC2\xBB", ink, 640, rr);
                textMid(fBody, fit(fBody, r.after, 520 - sh), foc ? C::selectInk : C::modifiedInk, 680 + sh, rr);
            }
            if ((int)m.rows.size() > VIS) textR(fSmall, fmt("%d-%d of %d", m.top + 1, std::min((int)m.rows.size(), m.top + VIS), (int)m.rows.size()), C::textSecond, 1220, 466);
            text(fSmall, S::REVIEW_NOTE1, C::textPrimary, 56, 466);
            text(fSmall, S::REVIEW_NOTE2, C::textPrimary, 56, 490);
        }
        int x = 56;
        for (size_t i = 0; i < m.buttons.size(); i++) {
            const DialogButton& b = m.buttons[i];
            int w = textWidth(fBody, b.label) + 48;
            bool foc = m.rowFocus < 0 && (int)i == m.focus;
            dialogButton({ x, 528, w, 48 }, b, foc);
            x += w + 16;
        }
    }
    void reviewInput(Modal& m, uint64_t down, uint64_t nav) {
        auto selectable = [&](int i) { return i >= 0 && i < (int)m.rows.size() && m.rows[i].kind != 0; };
        if (nav & HidNpadButton_AnyUp) {
            if (m.rowFocus < 0) { int i = (int)m.rows.size() - 1; while (i >= 0 && !selectable(i)) i--; if (i >= 0) m.rowFocus = i; }
            else { int i = m.rowFocus - 1; while (i >= 0 && !selectable(i)) i--; if (i >= 0) m.rowFocus = i; }
            dirty = true;
        }
        if (nav & HidNpadButton_AnyDown) {
            if (m.rowFocus >= 0) { int i = m.rowFocus + 1; while (i < (int)m.rows.size() && !selectable(i)) i++; m.rowFocus = i < (int)m.rows.size() ? i : -1; }
            dirty = true;
        }
        if (m.rowFocus < 0) {
            int nb = (int)m.buttons.size();
            if (nav & HidNpadButton_AnyLeft) { m.focus = (m.focus + nb - 1) % nb; dirty = true; }
            if (nav & HidNpadButton_AnyRight) { m.focus = (m.focus + 1) % nb; dirty = true; }
        }
        if (down & HidNpadButton_B) { popModal(); return; }
        if (!(down & HidNpadButton_A)) return;
        if (m.rowFocus >= 0) {
            ReviewRow r = m.rows[m.rowFocus];
            const int at = m.rowFocus;
            Modal mm; mm.kind = Modal::MENU; mm.title = r.target;
            MenuEntry rv; rv.label = S::M_REVERT_CHANGE; rv.isDefault = true;
            rv.run = [this, r, at]() {
                if (r.kind == 1) revertSlot(base, e->pockets, r.slot);
                else if (r.kind == 3) revertDesign(dbase, e->designs, r.idx);
                else revertVal(base, e->vals, r.idx);
                if (modals.empty() || modals.back().kind != Modal::REVIEW) return;
                // Rebuilding puts the cursor on the first button, which is Apply. Keep it in
                // the list instead (or on the safe button): a repeated A must never write.
                Modal& rm = modals.back();
                buildReviewRows(rm);
                const int n = (int)rm.rows.size();
                int i = std::min(at, n - 1);
                while (i < n && i >= 0 && rm.rows[i].kind == 0) i++;
                if (i >= n) { i = std::min(at, n - 1); while (i >= 0 && rm.rows[i].kind == 0) i--; }
                if (i >= 0 && i < n) rm.rowFocus = i; else rm.focus = rm.safe;
            };
            MenuEntry go; go.label = r.kind == 3 ? S::M_GO_TO_DESIGN : S::M_GO_TO;
            go.run = [this, r]() {
                modals.clear();
                if (r.kind == 1) { panel = P_POCKETS; focus[P_POCKETS] = r.slot - 1; }
                else if (r.kind == 3) { panel = P_DESIGNS; dzone = 1; dtarget = r.idx; placing = -1; onPanelEnter(); }
                else { panel = P_MONEY; focus[P_MONEY] = r.idx; }
                dirty = true;
            };
            mm.entries.push_back(rv); mm.entries.push_back(go);
            mm.anchor = { 56, 156 + (m.rowFocus - m.top) * ROW_PITCH, 600, ROW_H };
            push(mm);
            return;
        }
        std::function<void()> run = m.buttons[m.focus].run;
        if (!run) { popModal(); return; }
        run();
    }
    void startApply(bool quitAfter) {
        if (!e->editSupported) { showError(roError()); return; }
        if (tainted) { showError(S::E_TAINTED); return; }
        if (pending() == 0) return;
        withWait([this, quitAfter]() {
            // The pre-edit backup (~10 MB on the SD card) runs behind the "Writing..." screen.
            afterPreEditBackup(S::D_SESSION_FAIL_BODY, S::B_APPLY_ANYWAY, [this, quitAfter]() { applyNow(quitAfter); });
        });
    }
    void applyNow(bool quitAfter) {
        EngineResult r = e->apply();                                 // one doSave() (I3)
        infoValid = false;
        switch (r) {
            case ER_OK:
                snapshotAll();              // I4: only after success
                backupTrusted = true;
                modals.clear();
                setToast(T_OK, S::T_APPLIED);
                if (quitAfter) quit = true;
                break;
            case ER_BACKUP_FAILED: backupTrusted = false; showError(S::E_BACKUP); break;   // I6
            case ER_NAND_FAILED: showError(S::E_NAND); break;
            case ER_MALLOC_FAILED: showError(S::E_MALLOC); break;
            case ER_HASH: showError(S::E_HASH); break;
            default: showError(S::E_OTHER); break;
        }
        if (!modals.empty() && modals[0].kind == Modal::REVIEW) buildReviewRows(modals[0]);
    }
    void askDiscard() {
        int n = pending();
        if (n == 0) { setToast(T_INFO, S::T_NO_CHANGES); return; }
        Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::D_DISCARD_TITLE_FMT, n, plural(n)); d.body.push_back(S::D_DISCARD_BODY);
        DialogButton no; no.label = S::B_NO;
        DialogButton yes; yes.label = S::B_YES_DISCARD; yes.destructive = true;
        yes.run = [this]() {
            discardAll(base, e->pockets, e->vals);                   // RAM only, no engine call
            if (designsOn()) discardDesigns(dbase, e->designs);
            modals.clear();
            setToast(T_INFO, S::T_DISCARDED);
        };
        d.buttons.push_back(no); d.buttons.push_back(yes);
        push(d);
    }
    void requestQuit() {
        int n = pending();
        if (n == 0) { quit = true; return; }
        Modal d; d.kind = Modal::DIALOG; d.title = fmt(S::D_QUIT_TITLE_FMT, n, plural(n)); d.body.push_back(S::D_QUIT_BODY);
        DialogButton stay; stay.label = S::B_STAY;
        DialogButton aq; aq.label = S::B_APPLY_QUIT; aq.run = [this]() { startApply(true); };
        DialogButton q; q.label = S::B_QUIT_NOAPPLY; q.destructive = true; q.run = [this]() { quit = true; };
        d.buttons.push_back(stay); d.buttons.push_back(aq); d.buttons.push_back(q);
        push(d);
    }
    void withWait(std::function<void()> op) {
        Modal w; w.kind = Modal::WAIT; w.title = S::WAIT_TITLE; w.body.push_back(S::WAIT_BODY);
        push(w);
        pendingOp = op;
        waitFrames = 0;
    }

    // -------------------------------- modals -------------------------------
    void dialogButton(SDL_Rect r, const DialogButton& b, bool foc) {
        SDL_Color bg, ink;
        if (b.destructive) {
            if (foc) { bg = C::error; ink = C::selectInk; fillRound(r, 4, bg); }
            else { fillRound(r, 4, C::error); fillRound({ r.x + 2, r.y + 2, r.w - 4, r.h - 4 }, 3, C::panel); ink = C::error; }
        } else {
            bg = foc ? C::selectBg : C::sunken; ink = foc ? C::selectInk : C::textPrimary;
            fillRound(r, 4, bg);
        }
        textC(fBody, b.label, ink, r);
    }
    void boxFrame(SDL_Rect r, SDL_Color frameC) {
        fill({ r.x + 6, r.y + 6, r.w, r.h }, C::woodDark);
        fillRound(r, 8, frameC);
        fillRound({ r.x + 3, r.y + 3, r.w - 6, r.h - 6 }, 6, C::panel);
    }
    void drawMenu(const Modal& m) {
        fill({ 0, 0, 1280, 640 }, C::veilLight);
        int n = (int)m.entries.size();
        int w = 480, h = 40 + n * 40 + 12;
        int x = (m.anchor.x + m.anchor.w / 2 < 640) ? std::min(m.anchor.x + m.anchor.w + 12, 1224 - w) : std::max(56, m.anchor.x - w - 12);
        if (m.anchor.w >= 560) x = std::min(m.anchor.x + 120, 1224 - w);
        int y = std::max(152, std::min(m.anchor.y, 592 - h));
        SDL_Rect r = { x, y, w, h };
        boxFrame(r, C::wood);
        text(fSmall, fit(fSmall, m.title, w - 32), C::textSecond, x + 16, y + (40 - fontH(fSmall)) / 2);
        fill({ x + 8, y + 38, w - 16, 2 }, C::lineSoft);
        for (int i = 0; i < n; i++) {
            const MenuEntry& en = m.entries[i];
            SDL_Rect er = { x + 8, y + 44 + i * 40, w - 16, 36 };
            bool foc = i == m.focus;
            if (foc) fillRound(er, 4, en.enabled ? C::selectBg : C::sunken);
            SDL_Color ink = !en.enabled ? C::disabledInk : (foc ? C::selectInk : (en.destructive ? C::error : C::textPrimary));
            int lw = textMid(fBody, en.label, ink, er.x + 12, er);
            int rx = er.x + er.w - 12;
            if (en.isDefault && en.enabled) { keycap("Y", rx - 32, er.y + 2, true, false); rx -= 40; }
            std::string right = en.enabled ? en.detail : en.reason;
            if (!right.empty()) {
                int maxW = rx - (er.x + 12 + lw + 16);
                if (maxW > 40) textR(fSmall, fit(fSmall, right, maxW), foc && en.enabled ? C::selectInk : (en.enabled ? C::textSecond : C::disabledInk), rx, er.y + (36 - fontH(fSmall)) / 2);
            }
        }
    }
    void drawStepper(const Modal& m) {
        fill({ 0, 0, 1280, 640 }, C::veilLight);
        SDL_Rect r = { 376, 200, 528, 256 };
        boxFrame(r, C::wood);
        fillRound({ r.x + 3, r.y + 3, r.w - 6, 50 }, 6, C::wood);
        text(fTitle, fit(fTitle, m.title, r.w - 48), C::selectInk, r.x + 24, r.y + 3 + (50 - fontH(fTitle)) / 2);
        SDL_Rect fr = { r.x + 24, r.y + 76, r.w - 48, 64 };
        fillRound(fr, 4, C::sunken);
        text(fTitle, "\xE2\x80\xB9", m.value <= m.minV ? C::disabledInk : C::textSecond, fr.x + 16, fr.y + (64 - fontH(fTitle)) / 2);
        textR(fTitle, "\xE2\x80\xBA", m.value >= m.maxV ? C::disabledInk : C::textSecond, fr.x + fr.w - 16, fr.y + (64 - fontH(fTitle)) / 2);
        std::string v = m.money ? formatThousands((uint64_t)m.value) : fmt("%s%lld", S::TIMES, (long long)m.value);
        textC(fTitle, v, m.value != m.original ? C::modifiedInk : C::textPrimary, fr);
        std::string was = m.money ? formatThousands((uint64_t)m.original) : fmt("%lld", (long long)m.original);
        std::string range = m.money ? formatThousands((uint64_t)m.minV) + " \xE2\x80\x93 " + formatThousands((uint64_t)m.maxV)
                                    : fmt("%lld \xE2\x80\x93 %lld", (long long)m.minV, (long long)m.maxV);
        text(fSmall, "was " + was + S::DOT + range, C::textSecond, r.x + 24, r.y + 156);
        text(fSmall, fit(fSmall, m.money ? S::STEP_MONEY : S::STEP_QTY, r.w - 48), C::textSecond, r.x + 24, r.y + 184);
        text(fSmall, S::STEP_ACCEL, C::textSecond, r.x + 24, r.y + 212);
    }
    void drawDialog(Modal& m) {
        if (m.about) { drawAbout(m); return; }
        if (m.dev) { drawDev(m); return; }
        fill({ 0, 0, 1280, 640 }, C::veil);
        int w = 720;
        int bodyLines = 0;
        std::vector<std::string> lines;
        for (size_t i = 0; i < m.body.size(); i++) wrap(fBody, m.body[i], w - 48, lines);
        bodyLines = (int)lines.size();
        bool hasButtons = !m.buttons.empty();
        int h = 56 + 20 + (m.subtitle.empty() ? 0 : 40) + bodyLines * 32 + 20 + (hasButtons ? 48 + 28 : 0) + (m.danger ? 14 : 0);
        SDL_Rect r = { 640 - w / 2, std::max(120, 320 - h / 2), w, h };
        SDL_Color fc = m.danger ? C::error : C::wood;
        boxFrame(r, fc);
        fillRound({ r.x + 3, r.y + 3, r.w - 6, 53 }, 6, fc);
        text(fTitle, fit(fTitle, m.title, w - 48), C::selectInk, r.x + 24, r.y + 3 + (53 - fontH(fTitle)) / 2);
        int y = r.y + 56 + 16;
        if (!m.subtitle.empty()) { text(fTitle, m.subtitle, C::textPrimary, r.x + 24, y); y += 40; }
        for (size_t i = 0; i < lines.size(); i++) { text(fBody, lines[i], C::textPrimary, r.x + 24, y); y += 32; }
        if (!hasButtons) return;
        int x = r.x + 24, by = r.y + r.h - 48 - 24 - (m.danger ? 14 : 0);
        for (size_t i = 0; i < m.buttons.size(); i++) {
            int bw = textWidth(fBody, m.buttons[i].label) + 48;
            SDL_Rect br = { x, by, bw, 48 };
            dialogButton(br, m.buttons[i], (int)i == m.focus);
            if (m.buttons[i].hold && (int)i == m.focus) {
                gaugeOn = true; gaugeRect = { br.x, br.y + br.h + 6, br.w, 8 };
            }
            x += bw + 16;
        }
    }
    void drawWait(const Modal& m) {
        fill({ 0, 0, 1280, 640 }, C::veil);
        SDL_Rect r = { 400, 250, 480, 150 };
        boxFrame(r, C::wood);
        fillRound({ r.x + 3, r.y + 3, r.w - 6, 53 }, 6, C::wood);
        text(fTitle, m.title, C::selectInk, r.x + 24, r.y + 3 + (53 - fontH(fTitle)) / 2);
        if (!m.body.empty()) text(fBody, m.body[0], C::textPrimary, r.x + 24, r.y + 80);
    }
    void wrap(TTF_Font* f, const std::string& s, int maxW, std::vector<std::string>& out) {
        std::string line, word;
        for (size_t i = 0; i <= s.size(); i++) {
            char c = i < s.size() ? s[i] : ' ';
            if (c == ' ') {
                std::string cand = line.empty() ? word : line + " " + word;
                if (!line.empty() && textWidth(f, cand) > maxW) { out.push_back(line); line = word; }
                else line = cand;
                word.clear();
            } else word += c;
        }
        if (!line.empty()) out.push_back(line);
    }
    void drawModals() {
        for (size_t i = 0; i < modals.size(); i++) {
            Modal& m = modals[i];
            switch (m.kind) {
                case Modal::MENU: drawMenu(m); break;
                case Modal::STEPPER: drawStepper(m); break;
                case Modal::DIALOG: drawDialog(m); break;
                case Modal::WAIT: drawWait(m); break;
                case Modal::PROGRESS: drawProgress(m); break;
                case Modal::RECEIVE: drawReceive(m); break;
                default: break;                                      // REVIEW is a full screen, drawn first
            }
        }
    }

    // --------------------------- status + help bar -------------------------
    void drawStatus() {
        fill({ 32, 600, 1216, 2 }, C::lineSoft);
        if (!toast.empty()) {
            SDL_Color bg = toastKind == T_OK ? C::ok : toastKind == T_WARN ? C::warn : toastKind == T_ERR ? C::error : C::wood;
            SDL_Color ink = toastKind == T_WARN ? C::inkStrong : C::selectInk;
            std::string t = fit(fSmall, toast, 1150);
            int w = textWidth(fSmall, t) + 24;
            fillRound({ 48, 604, w, 32 }, 4, bg);
            text(fSmall, t, ink, 60, 604 + (32 - fontH(fSmall)) / 2);
            return;
        }
        if (!ready() || (!modals.empty() && modals[0].kind == Modal::REVIEW)) return;
        std::string d;
        switch (panel) {
            case P_POCKETS: d = pocketsDetail(); break;
            case P_FAVS: {
                const std::vector<Fav> L = favOrder();
                if (!L.empty()) { const Fav& f = L[std::min(focus[P_FAVS], (int)L.size() - 1)];
                    d = itemName(f.id) + S::DOT + fmt("0x%04X", (unsigned)f.id) + S::DOT + (f.builtin ? "built-in favorite" : "added by you (user_favorites.txt)"); }
                break;
            }
            case P_CATALOG:
                if (browsing && collectionsOn()) {
                    const std::vector<CollRef> L = collFlat();
                    if (!L.empty()) {
                        const CollRef& r = L[std::max(0, std::min(browseFocus, (int)L.size() - 1))];
                        const CollectionGroup& g = allG[r.g];
                        const int n = (int)g.list[r.c].ids.size();
                        const UserEntry* ue = userEntry(r.g, r.c);
                        d = g.name + S::DOT + g.list[r.c].name + S::DOT
                          + (!ue || ue->kind == 1 ? fmt(S::COLL_COUNT_FMT, n, plural(n)) : std::string(ue->kind == 0 ? S::RX_ENTRY_NOTE : S::LIST_BAD_RIGHT));
                    }
                } else if (focus[P_CATALOG] > 0 && focus[P_CATALOG] <= (int)results.size()) {
                    uint16_t id = (uint16_t)results[focus[P_CATALOG] - 1];
                    d = itemName(id) + S::DOT + fmt("0x%04X", (unsigned)id);
                    std::string n = stackNote(id);
                    if (!n.empty()) d += S::DOT + n;
                }
                break;
            case P_TURNIPS: d = turnipsDetail(); break;
            case P_DESIGNS: d = designsDetail(); break;
            case P_MONEY: {
                int i = focus[P_MONEY];
                d = std::string(S::VAL_NAME[i]) + S::DOT + formatThousands(e->vals[i]);
                if (valModified(base, e->vals, i)) d += S::DOT + std::string("was ") + formatThousands(base.vals[i]);
                break;
            }
            default: break;
        }
        text(fSmall, fit(fSmall, d, 1160), C::textSecond, 56, 600 + (40 - fontH(fSmall)) / 2);
    }
    struct HelpKey { const char* cap; bool round; std::string label; bool off; bool hot; };
    void drawHelp() {
        fill({ 32, 640, 1216, 56 }, C::wood);
        std::vector<HelpKey> left, right;
        const Modal* top = modals.empty() ? nullptr : &modals.back();
        if (!ready()) {
            left.push_back({ "A", true, S::H_QUIT, false, false });
        } else if (top && top->kind == Modal::WAIT) {
            // nothing: the write is running
        } else if (top && top->kind == Modal::RECEIVE) {
            left.push_back({ "B", true, S::H_STOP, false, false });
        } else if (top && top->kind == Modal::PROGRESS) {
            left.push_back({ "B", true, S::H_CANCEL, false, false });
        } else if (top && top->kind == Modal::MENU) {
            left.push_back({ "A", true, S::H_CHOOSE, false, false });
            left.push_back({ "B", true, S::H_CLOSE, false, false });
        } else if (top && top->kind == Modal::STEPPER) {
            left.push_back({ "A", true, S::H_CONFIRM, false, false });
            left.push_back({ "B", true, S::H_CANCEL, false, false });
        } else if (top && top->kind == Modal::DIALOG) {
            bool hold = top->focus < (int)top->buttons.size() && top->buttons[top->focus].hold;
            left.push_back({ "A", true, hold ? S::H_HOLD_A : S::H_CHOOSE, false, false });
            left.push_back({ "B", true, top->about ? S::H_CLOSE : S::H_CANCEL, false, false });
        } else if (top && top->kind == Modal::REVIEW) {
            left.push_back({ "A", true, S::H_CHOOSE, false, false });
            left.push_back({ "B", true, S::H_BACK, false, false });
        } else if (panel == P_DESIGNS && placing >= 0) {
            left.push_back({ "A", true, S::H_PUT_HERE, false, false });
            left.push_back({ "B", true, S::H_CANCEL, false, false });
        } else if (panel == P_CATALOG && browsing && collectionsOn()) {
            // On one of your lists, A opens its menu and Y opens the list; elsewhere A opens.
            const std::vector<CollRef> L = collFlat();
            const int f = std::max(0, std::min(browseFocus, (int)L.size() - 1));
            if (!L.empty() && userList(L[f].g, L[f].c)) {
                left.push_back({ "A", true, S::H_ACTIONS, false, false });
                left.push_back({ "Y", true, S::H_OPEN, false, false });
            } else left.push_back({ "A", true, S::H_OPEN, false, false });
            left.push_back({ "B", true, S::H_BACK, false, false });
            right.push_back({ "L", false, "", false, false });
            right.push_back({ "R", false, S::H_PANEL, false, false });
        } else {
            std::string y;
            bool yOff = false;
            switch (panel) {
                case P_POCKETS: y = hand.valid ? S::H_PLACE : S::H_TAKE; yOff = !hand.valid && slotEmpty(e->pockets, focus[P_POCKETS] + 1); break;
                case P_FAVS: y = S::H_TAKE; yOff = e->favorites->list().empty(); break;
                case P_CATALOG: y = focus[P_CATALOG] == 0 ? (catCol ? S::H_OPEN : S::H_TYPE) : S::H_TAKE; yOff = !itemsLoaded(); break;
                case P_MONEY: y = S::H_MODIFY; break;
                case P_TURNIPS: y = "\xE2\x80\x94"; yOff = true; break;
                case P_LOADOUTS: y = S::H_LOAD; yOff = !lo[focus[P_LOADOUTS]].exists; break;
                case P_DESIGNS: y = S::H_PUT_FLAG; yOff = dzone != 0 || !fileOk(focus[P_DESIGNS] - 1) || !designsOn(); break;
                default: y = "\xE2\x80\x94"; yOff = true; break;
            }
            left.push_back({ "A", true, S::H_ACTIONS, panel == P_TURNIPS, false });
            left.push_back({ "Y", true, y, yOff, false });
            left.push_back({ "B", true, S::H_BACK, !(panel == P_DESIGNS && dzone == 1), false });
            if (panel == P_POCKETS && e->residents.size() > 1) {
                left.push_back({ "ZL", false, "", false, false });
                left.push_back({ "ZR", false, S::H_RESIDENT, false, false });
                if (viewingOther()) left.push_back({ "X", true, S::H_EDIT, false, false });
            }
            if (panel == P_CATALOG) {
                left.push_back({ "X", true, S::H_SEARCH, !itemsLoaded(), false });
                left.push_back({ "ZL", false, "", !typesOn(), false });
                left.push_back({ "ZR", false, S::H_FILTER, !typesOn(), false });
            }
            int n = pending();
            right.push_back({ "L", false, "", false, false });
            right.push_back({ "R", false, S::H_PANEL, false, false });
            right.push_back({ "+", false, n ? fmt("%s (%d)", S::H_REVIEW, n) : std::string(S::H_REVIEW), false, n > 0 });
            right.push_back({ "-", false, S::H_DISCARD, n == 0, false });
        }
        int x = 56;
        for (size_t i = 0; i < left.size(); i++) x = helpKey(left[i], x) + 28;
        int total = 0;
        for (size_t i = 0; i < right.size(); i++) total += helpKeyWidth(right[i]) + (i + 1 < right.size() ? (right[i].label.empty() ? 6 : 28) : 0);
        x = 1232 - total;
        for (size_t i = 0; i < right.size(); i++) x = helpKey(right[i], x) + (right[i].label.empty() ? 6 : 28);
    }
    int helpKeyWidth(const HelpKey& k) {
        int w = k.round ? 32 : 40;
        if (!k.label.empty()) w += 8 + textWidth(fSmall, k.label);
        return w;
    }
    int helpKey(const HelpKey& k, int x) {
        int w = helpKeyWidth(k);
        if (k.hot) fillRound({ x - 8, 648, w + 16, 40 }, 4, C::modified);
        keycap(k.cap, x, 652, k.round, k.off);
        if (!k.label.empty())
            text(fSmall, k.label, k.hot ? C::inkStrong : (k.off ? C::woodMute : C::selectInk), x + (k.round ? 32 : 40) + 8, 640 + (56 - fontH(fSmall)) / 2);
        return x + w;
    }
    void drawFatal() {
        fill({ 32, 88, 1216, 56 }, C::woodDark);
        textC(fTitle, S::FATAL_TITLE, C::textPrimary, { 56, 230, 1168, 40 });
        if (e && e->fatalError) textC(fBody, e->fatalError, C::error, { 56, 290, 1168, 34 });
        textC(fSmall, S::FATAL_HINT1, C::textSecond, { 56, 350, 1168, 28 });
        textC(fSmall, S::FATAL_HINT2, C::textSecond, { 56, 380, 1168, 28 });
    }

    // --------------------------------- input -------------------------------
    uint64_t navMask(uint64_t down, uint64_t held) {
        static const uint64_t dirs[4] = { HidNpadButton_AnyUp, HidNpadButton_AnyDown, HidNpadButton_AnyLeft, HidNpadButton_AnyRight };
        uint64_t nav = 0;
        bool any = false;
        for (int i = 0; i < 4; i++) {
            if (held & dirs[i]) {
                any = true;
                rep[i]++;
                if ((down & dirs[i]) || (rep[i] > 20 && rep[i] % 5 == 0)) nav |= dirs[i];  // upstream cadence
            } else rep[i] = 0;
        }
        holdDirFrames = any ? holdDirFrames + 1 : 0;
        return nav;
    }
    void modalInput(uint64_t down, uint64_t held, uint64_t nav) {
        Modal& m = modals.back();
        switch (m.kind) {
            case Modal::WAIT: return;
            case Modal::PROGRESS: if (down & HidNpadButton_B) e->updater->cancel(); return;   // pollUpdate() closes the box
            case Modal::RECEIVE: if (down & HidNpadButton_B) { e->receiver->close(); popModal(); } return;
            case Modal::REVIEW: reviewInput(m, down, nav); return;
            case Modal::MENU: {
                int n = (int)m.entries.size();
                if (nav & HidNpadButton_AnyUp) { m.focus = (m.focus + n - 1) % n; dirty = true; }
                if (nav & HidNpadButton_AnyDown) { m.focus = (m.focus + 1) % n; dirty = true; }
                if (down & HidNpadButton_B) { popModal(); return; }
                if (down & HidNpadButton_A) {
                    const MenuEntry& en = m.entries[m.focus];
                    if (!en.enabled) { setToast(T_INFO, en.label + ": " + en.reason); return; }
                    std::function<void()> run = en.run;
                    popModal();
                    if (run) run();
                }
                return;
            }
            case Modal::STEPPER: {
                int64_t mult = holdDirFrames > ACCEL_FRAMES ? 10 : 1;
                int64_t v = m.value;
                if (nav & HidNpadButton_AnyLeft) v -= m.small * mult;
                if (nav & HidNpadButton_AnyRight) v += m.small * mult;
                if (nav & HidNpadButton_AnyDown) v -= m.big * mult;
                if (nav & HidNpadButton_AnyUp) v += m.big * mult;
                v = std::max(m.minV, std::min(m.maxV, v));
                if (v != m.value) { m.value = v; dirty = true; }
                if (down & HidNpadButton_B) { popModal(); return; }
                if (down & HidNpadButton_A) {
                    std::function<void(int64_t)> ok = m.onOk; int64_t val = m.value;
                    popModal();
                    if (ok) ok(val);
                }
                return;
            }
            case Modal::DIALOG: {
                int n = (int)m.buttons.size();
                if (n == 0) return;
                if (m.about && konamiKey(down)) return;
                if (nav & (HidNpadButton_AnyLeft | HidNpadButton_AnyUp)) { m.focus = (m.focus + n - 1) % n; m.holdStart = 0; m.holdProgress = 0; dirty = true; }
                if (nav & (HidNpadButton_AnyRight | HidNpadButton_AnyDown)) { m.focus = (m.focus + 1) % n; m.holdStart = 0; m.holdProgress = 0; dirty = true; }
                if (down & HidNpadButton_B) {
                    std::function<void()> run = m.buttons[m.safe].run;
                    popModal();
                    if (run) run();
                    return;
                }
                const DialogButton& b = m.buttons[m.focus];
                if (b.hold) {
                    // Hold-to-confirm (replaces upstream "ZR armed, ZR again"). A must be
                    // released once after the dialog opened, then held for 1.5 s.
                    if (!(held & HidNpadButton_A)) { m.holdArmed = true; if (m.holdStart) { m.holdStart = 0; m.holdProgress = 0; } return; }
                    if (!m.holdArmed) return;
                    uint32_t now = SDL_GetTicks();
                    if (!m.holdStart) m.holdStart = now;
                    m.holdProgress = (float)(now - m.holdStart) / (float)HOLD_CONFIRM_MS;
                    if (m.holdProgress >= 1.f) {
                        std::function<void()> run = b.run;
                        popModal();
                        if (run) run();
                    }
                    return;
                }
                if (down & HidNpadButton_A) {
                    std::function<void()> run = b.run;
                    popModal();
                    if (run) run();
                }
                return;
            }
        }
    }
    // repeatTick: the first call of a frame also counts held directions towards auto-repeat;
    // the other presses of the same frame only move once each.
    void input(uint64_t down, uint64_t held, bool repeatTick = true) {
        uint64_t nav = repeatTick ? navMask(down, held)
                                  : down & (HidNpadButton_AnyUp | HidNpadButton_AnyDown | HidNpadButton_AnyLeft | HidNpadButton_AnyRight);
        if (!ready()) { if (down & (HidNpadButton_A | HidNpadButton_Plus)) quit = true; return; }
        if (!modals.empty()) { modalInput(down, held, nav); return; }
        // L / R wrap around: R on the last panel goes back to the first, and L the other way.
        if (down & HidNpadButton_L) { panel = (panel + P_COUNT - 1) % P_COUNT; onPanelEnter(); return; }
        if (down & HidNpadButton_R) { panel = (panel + 1) % P_COUNT; onPanelEnter(); return; }
        if (down & HidNpadButton_Plus) { openReview(); return; }
        if (down & HidNpadButton_Minus) { askDiscard(); return; }
        // ZL / ZR / X: no action outside the Catalog (upstream ZL = instant restore, ZR = Doctor);
        // in the Catalog, X searches and ZL / ZR change the type filter.
        switch (panel) {
            case P_POCKETS: pocketsInput(down, nav); break;
            case P_FAVS: favsInput(down, nav); break;
            case P_CATALOG: catalogInput(down, nav); break;
            case P_DESIGNS: designsInput(down, nav); break;
            case P_MONEY: moneyInput(down, nav); break;
            case P_TURNIPS: break;                              // read-only panel: nothing to do
            case P_LOADOUTS: loadoutsInput(down, nav); break;
            default: systemInput(down, nav); break;
        }
    }
    void onPanelEnter() {
        if (panel == P_LOADOUTS) refreshLoadouts();
        if (panel == P_SYSTEM) refreshInfo();
        if (panel == P_DESIGNS) refreshDesignFiles();
        if (panel != P_DESIGNS) placing = -1;
        if (panel == P_TURNIPS) refreshTurnips();
        dirty = true;
    }

    void render() {
        for (size_t i = 0; i < ops.size(); i++) {
            const Op& o = ops[i];
            if (o.kind == Op::RECT) {
                SDL_SetRenderDrawBlendMode(ren, o.c.a < 255 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
                SDL_SetRenderDrawColor(ren, o.c.r, o.c.g, o.c.b, o.c.a);
                SDL_RenderFillRect(ren, &o.r);
            } else if (o.mod) {
                SDL_SetTextureColorMod(o.t, o.c.r, o.c.g, o.c.b);
                SDL_RenderCopy(ren, o.t, o.hasSrc ? &o.src : nullptr, &o.r);
                SDL_SetTextureColorMod(o.t, 255, 255, 255);
            } else {
                SDL_RenderCopy(ren, o.t, o.hasSrc ? &o.src : nullptr, &o.r);
            }
        }
        // Hold-to-confirm gauge: the only element redrawn every frame (CHARTE 6.8).
        if (gaugeOn && !modals.empty() && modals.back().kind == Modal::DIALOG) {
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            SDL_SetRenderDrawColor(ren, C::errorBg.r, C::errorBg.g, C::errorBg.b, 255);
            SDL_RenderFillRect(ren, &gaugeRect);
            float p = std::min(1.f, modals.back().holdProgress);
            SDL_Rect g = { gaugeRect.x, gaugeRect.y, (int)(gaugeRect.w * p), gaugeRect.h };
            SDL_SetRenderDrawColor(ren, C::error.r, C::error.g, C::error.b, 255);
            if (g.w > 0) SDL_RenderFillRect(ren, &g);
        }
        SDL_RenderPresent(ren);
    }
};

// ================================== public =================================
static SDL_Texture* loadPng(SDL_Renderer* ren, const std::string& path, int* outW = nullptr, int* outH = nullptr) {
    int w = 0, h = 0, c = 0;
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &c, 4);
    if (!px) return nullptr;
    if (outW) *outW = w;
    if (outH) *outH = h;
    SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) { SDL_UpdateTexture(t, nullptr, px, w * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); }
    stbi_image_free(px);
    return t;
}

bool Ui::init(SDL_Renderer* ren, const std::string& sdDir) {
    d_ = new Impl();
    d_->ren = ren;
    d_->sdDir = sdDir;
    const std::string font = sdDir + "font.ttf";
    d_->fDisplay = TTF_OpenFont(font.c_str(), 32);
    d_->fTitle   = TTF_OpenFont(font.c_str(), 28);
    d_->fBody    = TTF_OpenFont(font.c_str(), 24);
    d_->fSmall   = TTF_OpenFont(font.c_str(), 20);
    d_->fMicro   = TTF_OpenFont(font.c_str(), 16);
    d_->appIcon  = loadPng(ren, sdDir + "icon.png");
    d_->icons    = loadPng(ren, sdDir + "ui_icons.png");      // optional, text fallbacks otherwise
    d_->author   = loadPng(ren, sdDir + "author.png");        // optional, System > About
    int gw = 0, gh = 0;
    d_->glyphTex = loadPng(ren, sdDir + "item_glyphs.png", &gw, &gh);   // optional item pictures
    d_->glyphCols = d_->glyphTex ? gw / 24 : 0;
    d_->glyphTintRows = gh >= 72;
    return d_->fBody != nullptr;
}

void Ui::splash() {
    if (!d_) return;
    Impl& d = *d_;
    d.clearOps();
    d.fill({ 0, 0, 1280, 720 }, C::bgLeaf);
    d.fill({ 32, 24, 1216, 672 }, C::panel);
    d.fill({ 32, 24, 1216, 64 }, C::wood);
    if (d.appIcon) d.ops.push_back({ Op::TEX, { 48, 32, 48, 48 }, C::panel, d.appIcon, { 0, 0, 0, 0 }, false, false });
    d.text(d.fDisplay, S::APP_TITLE, C::selectInk, 112, 24 + (64 - d.fontH(d.fDisplay)) / 2);
    d.textC(d.fTitle, S::SPLASH_TITLE, C::textPrimary, { 56, 260, 1168, 40 });
    d.textC(d.fSmall, S::SPLASH_HINT1, C::textSecond, { 56, 320, 1168, 28 });
    d.textC(d.fSmall, S::SPLASH_HINT2, C::textSecond, { 56, 350, 1168, 28 });
    d.fill({ 32, 640, 1216, 56 }, C::wood);
    d.render();
    d.render();                                  // double-buffered display: fill both buffers
    d.dirty = true;
}

void Ui::start(EngineHooks& e) {
    // Also called again to show another resident (no pending changes then): start clean.
    d_->modals.clear();
    d_->infoValid = false;
    if (d_->focus[P_POCKETS] >= e.pockets.count) d_->focus[P_POCKETS] = 0;
    d_->e = &e;
    d_->sessionWritten = e.sessionBackupKept;
    d_->placing = -1;
    if (d_->ready()) d_->snapshotAll();
    if (e.favorites && e.favorites->ignoredLines())
        d_->setToast(T_WARN, fmt(S::T_FAV_IGNORED_FMT, e.favorites->ignoredLines(), plural(e.favorites->ignoredLines())));
    d_->rebuildGroups();
    if (!e.startupNote.empty()) d_->setToast(e.startupWarn ? T_WARN : T_OK, e.startupNote);
    d_->dirty = true;
}

bool Ui::frame(uint64_t down, uint64_t held) {
    std::vector<uint64_t> presses;
    if (down) presses.push_back(down);
    return frame(presses, held);
}

bool Ui::frame(const std::vector<uint64_t>& pressesIn, uint64_t held) {
    Impl& d = *d_;
    std::vector<uint64_t> presses = pressesIn;
    // A button still held from the Homebrew Menu counts as "just pressed" on the first
    // frame: ignore the action buttons until they have all been released once.
    static const uint64_t ACTION_BUTTONS = HidNpadButton_A | HidNpadButton_B | HidNpadButton_X | HidNpadButton_Y |
                                           HidNpadButton_L | HidNpadButton_R | HidNpadButton_Plus | HidNpadButton_Minus;
    if (!d.armed) {
        if (held & ACTION_BUTTONS) { for (uint64_t& p : presses) p &= ~ACTION_BUTTONS; } else d.armed = true;
    }
    for (uint64_t p : presses) if (p) d.pressQueue.push_back(p);
    if (d.pendingOp) {
        // The "Writing..." screen was presented on the previous frame; now run the blocking call.
        if (d.waitFrames++ >= 1) {
            std::function<void()> op = d.pendingOp;
            d.pendingOp = nullptr;
            if (!d.modals.empty() && d.modals.back().kind == Modal::WAIT) d.popModal();
            op();
            d.dirty = true;
        }
    } else {
        // Each press on its own, in order. A press that starts a blocking step (the "Writing..."
        // screen) leaves the next ones for after it.
        if (d.pressQueue.empty()) d.input(0, held);
        bool first = true;
        while (!d.pressQueue.empty() && !d.pendingOp && !d.quit) {
            const uint64_t p = d.pressQueue.front();
            d.pressQueue.pop_front();
            d.input(p, held, first);
            first = false;
        }
        d.pollUpdate();
        d.pollReceive();
    }
    if (!d.toast.empty() && SDL_GetTicks() > d.toastUntil) { d.toast.clear(); d.dirty = true; }
    // The Turnips panel follows the clock (AM/PM, day change): re-read it every 30 s.
    if (d.panel == P_TURNIPS && d.ready() && d.modals.empty() && SDL_GetTicks() - d.turnipsAt > 30000) { d.refreshTurnips(); d.dirty = true; }
    if (d.dirty) { d.dirty = false; d.rebuild(); }
    d.render();
    return !d.quit;
}

bool Ui::installRequested() const { return d_ && d_->install; }

void Ui::shutdown() {
    if (!d_) return;
    d_->clearOps();
    if (d_->appIcon) SDL_DestroyTexture(d_->appIcon);
    if (d_->icons) SDL_DestroyTexture(d_->icons);
    if (d_->author) SDL_DestroyTexture(d_->author);
    if (d_->glyphTex) SDL_DestroyTexture(d_->glyphTex);
    TTF_Font* fonts[5] = { d_->fDisplay, d_->fTitle, d_->fBody, d_->fSmall, d_->fMicro };
    for (int i = 0; i < 5; i++) if (fonts[i]) TTF_CloseFont(fonts[i]);
    delete d_;
    d_ = nullptr;
}

} // namespace pp
