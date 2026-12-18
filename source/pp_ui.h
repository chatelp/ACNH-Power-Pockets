// ============================================================================
// ACNH Power Pockets - panel UI (SDL2 + SDL_ttf), see docs/ux/UX_SPEC.md and
// docs/design/CHARTE.md.
//
// The UI never calls the save engine directly. main.cpp hands it an
// EngineHooks struct: pointers to the working data it may edit (the 160-byte
// pocket buffer and g_vals) and lambdas wrapping the untouched engine
// (doSave, restore block, Doctor block). Every NAND write goes through those
// three hooks only (invariant I13).
// ============================================================================
#pragma once

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "pp_model.h"
#include "pp_update.h"
#include "pp_lists.h"
#include "pp_receive.h"
#include "pp_designs.h"

namespace pp {

// Result of the read-only check of a pair of backup files (invariant I8).
enum BackupCheck { BC_OK, BC_MISSING, BC_SIZE, BC_READ, BC_CORRUPT, BC_NOMEM, BC_STALE_HASH };

struct InfoData {
    // Save
    bool   saveSizeOk = false;
    long   personalSize = 0, mainSize = 0;
    int    pRegOk = 0, pRegCount = 0, mRegOk = 0, mRegCount = 0;
    bool   poisonAllZero = false;
    // SD files
    long   backupPersonal = -1, backupMain = -1;
    long   sessionPersonal = -1, sessionMain = -1;
};

// Update service, implemented by main.cpp (worker thread + network). It knows nothing of
// the save. Everything starts from a button; nothing runs on its own.
class Updater {
public:
    virtual ~Updater() {}
    virtual bool online() = 0;            // is the console already connected? (never connects it)
    virtual bool canInstall() = 0;        // this .nro is the one a release would replace
    virtual void check() = 0;             // then poll state()
    virtual void download() = 0;
    virtual void cancel() = 0;
    virtual void discard() = 0;           // forget a package that won't be installed
    virtual UpdateState state() = 0;
    virtual int percent() = 0;
    virtual UpdateError error() = 0;
    virtual const ReleaseInfo& release() = 0;
    // Developer screen: test builds from their own repository (see UpdateChannel). Kept on the SD card.
    virtual bool testChannel() = 0;
    virtual void setTestChannel(bool on) = 0;     // only while nothing runs
};

// "Receive a list" or "Receive a design" over the local network (main.cpp: sockets +
// ReceiveServer). Open only while its screen is shown. It knows nothing of the save.
enum ReceiveKind { RK_LIST, RK_DESIGN };
class Receiver {
public:
    virtual ~Receiver() {}
    // The page served is the list page or the design page. Never turns Wi-Fi on.
    virtual bool open(std::string& address, int& code, bool& offline, ReceiveKind kind) = 0;
    virtual void close() = 0;
    virtual void poll(const std::function<ReceiveReply(const std::string&)>& onText) = 0;
    virtual bool lockedOut() = 0;
    virtual std::string error() { return std::string(); }   // why open() failed, for the error message
};

struct EngineHooks {
    // ---- Working data the UI may edit (invariant I1) ----
    Pockets   pockets;                    // slots 1..20 at personal + 0x37CA8, bag slots 21..40 at 0x37BF0 (decrypted)
    uint32_t* vals = nullptr;             // g_vals[4]

    // ---- Context ----
    const std::vector<Item>* items = nullptr;
    Favorites*  favorites = nullptr;
    StackRules* stack = nullptr;
    StackLimits* limits = nullptr;        // optional game stack limits (item_stacks.txt), for System > Info
    GlyphMap*   glyphs = nullptr;         // optional item pictures (item_glyphs.txt)
    ItemCollections* collections = nullptr;   // optional Catalog collections and item types (item_collections.txt)
    bool saveReady = false;               // the 4 save files were read and decrypted
    bool editSupported = false;           // invariant I9 (known save layout)
    bool sessionBackupKept = false;       // a pre-edit backup of this very save state is already on the SD card
    const char* fatalError = nullptr;     // shown instead of the panels when !saveReady
    const char* const* loadoutNames = nullptr;
    int loadoutCount = 0;
    std::string sdDir;                    // "sdmc:/switch/acnh_power_pockets/"
    std::string version;
    Updater* updater = nullptr;           // optional: System > About > Check for updates
    bool fromStore = false;               // installed by the Homebrew App Store: About says to update it there
    std::string commit;                   // the commit this build comes from ("dev" for a local build)
    std::string label;                    // test builds only: "test-6", shown next to the version
    // ---- Developer screen (code in About): read-only diagnostics ----
    std::function<void(std::vector<std::pair<std::string, std::string>>&)> devInfo;
    std::function<bool()> devReport;      // writes the same lines to dev_report.txt on the SD card
    // ---- Other residents of the island: shown read-only, nothing of theirs is ever written ----
    struct Resident { int dir; std::string name; };        // dir: N of the save's VillagerN folder
    std::vector<Resident> residents;      // every resident found, Villager0 first; fewer than 2: no choice
    int resident = 0;                     // dir of the resident shown
    int editing = 0;                      // dir of the resident the engine reads and writes (chosen at launch)
    std::function<void(int dir)> selectResident;   // main.cpp shows that resident after this frame
    std::function<void(int dir)> editResident;     // main.cpp restarts the app on that resident (the UI quits)
    bool loanUnknown = false;             // the house loan isn't this resident's: shown as a dash
    ImportedLists* lists = nullptr;       // optional: catalogue.ac lists (Catalog > Your lists)
    const ClothingIds* clothing = nullptr;
    std::string listsDir;                 // sdmc:/switch/acnh_power_pockets/lists
    Receiver* receiver = nullptr;         // optional: Catalog > Your lists > Receive, Designs > Receive
    // ---- Custom designs: pointers into the decrypted main.dat, like the pockets (invariant I1) ----
    Designs designs;                      // empty unless the save layout is known (editSupported)
    DesignOwner owner;                    // the player (personal.dat): a design put on the island becomes theirs
    std::string designsDir;               // sdmc:/switch/acnh_power_pockets/designs
    std::string startupNote;              // toast shown at launch (result of an update)
    bool startupWarn = false;

    // ---- Engine wrappers (defined in main.cpp, engine code untouched) ----
    std::function<EngineResult()> apply;               // sync (I2) + doSave()
    std::function<EngineResult()> restore;             // verbatim upstream restore block
    std::function<EngineResult()> doctor;              // verbatim upstream Doctor block
    std::function<BackupCheck(bool session)> checkBackup;   // read-only validation
    std::function<bool()> writeSessionBackup;          // SD only: pre-edit backup, origP/origM -> session_*.dat (kept if already there)
    std::function<bool()> sessionToBackup;             // SD only: session_* -> backup_*
    std::function<void(InfoData&)> info;               // read-only diagnostics
    std::function<std::string(const char* guide, const char* initial)> keyboard;
    std::function<void()> reloadLists;                 // favorites + nonstackable.txt
    // ---- Read-only views (never write anything) ----
    std::function<bool(TurnipWeek&)> turnips;          // Stalk Market of the loaded main.dat
    std::function<bool(GameDate& now, int& weekday)> clock;   // console clock, weekday 0 = Sunday
};

class Ui {
public:
    // Returns false when font.ttf can't be loaded (nothing could be drawn).
    bool init(SDL_Renderer* ren, const std::string& sdDir);
    void shutdown();
    // Draws and presents one "Reading the save" frame; call before the blocking load.
    void splash();
    // Call once after the save is loaded: takes the Base snapshot.
    void start(EngineHooks& e);
    // The user chose "Install and restart": main.cpp installs once everything is closed.
    bool installRequested() const;
    // One frame: input, logic, render. Returns false when the app must quit.
    bool frame(uint64_t down, uint64_t held);
    // The same with every press since the last frame, oldest first (several presses of one
    // button between two frames each count). Drawn once, after all of them.
    bool frame(const std::vector<uint64_t>& presses, uint64_t held);

    struct Impl;
private:
    Impl* d_ = nullptr;
};

} // namespace pp
