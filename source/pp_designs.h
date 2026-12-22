// ============================================================================
// ACNH Power Pockets - custom designs (My Designs and the island flag).
//
// Pure C++, no libnx / SDL. Like pp::Pockets, this module only gets POINTERS to
// decrypted bytes from main.cpp; it never sees a file, the crypto or the hashes.
// Placing a design copies one 0x2A8-byte block into those bytes (a pending change):
// the untouched engine writes them with the rest of the buffer on Apply, after
// main.cpp has recomputed the region hashes (as for the pockets).
//
// Layout of save revision 3.0.x, from NHSE (MainSaveOffsets30.cs, DesignPattern.cs):
//   main.dat + 0x1E3958 : 100 normal designs, 0x2A8 bytes each
//   main.dat + 0x1F42F8 : 100 PRO designs, 0x8A8 bytes each (never touched)
//   main.dat + 0x22A498 : the island flag (one normal design, a copy), right after the PRO designs
//                         (NHSE: PatternFlag = PatternsPRO + 100 * DesignPatternPRO.SIZE)
//   main.dat + 0x97D390 : 100 "edited" bytes, one per normal design (NHSE writes 0)
//   personal.dat + 0xC248 : the player's identity (island 24 bytes, player at +0x1C, 24 bytes)
// Design block: 0x10 name (20 UTF-16LE chars), 0x38 island id + name, 0x54 player id + name,
// 0x70 usage word, 0x78 palette (15 x RGB), 0xA5 pixels (32x32, 4 bits, low nibble first,
// 15 = transparent). The same 680 bytes are the .acnh (ACPatterns) and .nhd (NHSE) files.
// ============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace pp {

static const uint32_t DESIGN_SIZE          = 0x2A8;      // 680: one normal design, also the .acnh / .nhd file
static const uint32_t DESIGN_PRO_SIZE      = 0x8A8;      // 2216: a PRO design (not handled)
static const int      DESIGN_SLOTS         = 100;
static const int      DESIGN_FLAG          = DESIGN_SLOTS;   // target index of the island flag
static const int      DESIGN_TARGETS       = DESIGN_SLOTS + 1;
static const uint32_t DESIGNS_OFF_30       = 0x1E3958;   // main.dat
static const uint32_t DESIGNS_PRO_OFF_30   = DESIGNS_OFF_30 + DESIGN_SLOTS * DESIGN_SIZE;            // 0x1F42F8
static const uint32_t DESIGN_FLAG_OFF_30   = 0x22A498;   // main.dat
static_assert(DESIGNS_PRO_OFF_30 == 0x1F42F8, "PRO designs follow the 100 normal ones");
static_assert(DESIGN_FLAG_OFF_30 == DESIGNS_PRO_OFF_30 + DESIGN_SLOTS * DESIGN_PRO_SIZE, "the flag follows the 100 PRO designs");
static const uint32_t DESIGN_EDITED_OFF_30 = 0x97D390;   // main.dat
static const uint32_t PERSONAL_ID_OFF_30   = 0xC248;     // personal.dat
static const int      DESIGN_W = 32, DESIGN_H = 32, DESIGN_COLORS = 15, DESIGN_CLEAR = 15;
static const int      DESIGN_NAME_CHARS    = 20;
static const uint32_t DESIGN_NAME_OFF = 0x10, DESIGN_TOWN_OFF = 0x38, DESIGN_PLAYER_OFF = 0x54, DESIGN_USAGE_OFF = 0x70,
                      DESIGN_PALETTE_OFF = 0x78, DESIGN_PIXELS_OFF = 0xA5, DESIGN_TYPE_OFF = 0x2A5;
static const int      DESIGN_ID_BYTES = 24;              // 4-byte id + 10 UTF-16 chars (island, then player)
static const uint32_t USAGE_OPAQUE = 0xEE00, USAGE_CLEAR = 0xEE02;   // NHSE's known values for normal designs

// Owner identity, as the game stores it in personal.dat at PERSONAL_ID_OFF_30.
struct DesignOwner {
    uint8_t town[DESIGN_ID_BYTES] = { 0 };
    uint8_t player[DESIGN_ID_BYTES] = { 0 };
    bool valid = false;
};
// Reads the identity block of a decrypted personal.dat (read only).
DesignOwner ownerFromPersonal(const uint8_t* personal, size_t size);

// Where the designs live in the working buffer. Empty (all null) = no designs on this save.
struct Designs {
    uint8_t* slots = nullptr;   // 100 x DESIGN_SIZE
    uint8_t* flag = nullptr;    // DESIGN_SIZE
    uint8_t* edited = nullptr;  // 100 bytes
    Designs() {}
    Designs(uint8_t* s, uint8_t* f, uint8_t* e) : slots(s), flag(f), edited(e) {}
    bool valid() const { return slots && flag && edited; }
    uint8_t* block(int t) const { return !valid() || t < 0 || t > DESIGN_FLAG ? nullptr : t == DESIGN_FLAG ? flag : slots + (size_t)t * DESIGN_SIZE; }
};

// ---- reading one block (680 bytes) ----
std::string designName(const uint8_t* d);                // UTF-8, "" if none
std::string designAuthor(const uint8_t* d);              // player name, UTF-8
std::string designIsland(const uint8_t* d);              // island name, UTF-8
int      designPixel(const uint8_t* d, int x, int y);    // 0..15 (15 = transparent)
void     designSetPixel(uint8_t* d, int x, int y, int v);
uint32_t designColor(const uint8_t* d, int i);           // 0xRRGGBB, i in 0..14
bool     designHasClear(const uint8_t* d);
// A slot the game never used: no name and every pixel and colour zero.
bool     designBlank(const uint8_t* d);
// 32x32 RGBA (4 bytes per pixel, row by row; transparent = alpha 0).
void     designRgba(const uint8_t* d, uint8_t out[DESIGN_W * DESIGN_H * 4]);
bool     sameOwner(const uint8_t* d, const DesignOwner& o);

// ---- files ----
enum DesignFileResult { DF_OK, DF_SIZE, DF_PRO, DF_NAME };
// Checks a received or loaded file: exactly 680 bytes and a readable name (every 4-bit pixel
// value is valid: 0..14 a colour, 15 transparent).
DesignFileResult checkDesignFile(const uint8_t* data, size_t size);
// Makes a valid file usable like NHSE does on import: the usage word follows the transparency
// when it is not one of the known values, and the 3 trailing bytes are a plain design (0).
void normalizeDesign(uint8_t* d);
// The design becomes the player's own (NHSE ChangeOrigins): island and player identity.
void setDesignOwner(uint8_t* d, const DesignOwner& o);

// base64 (the page sends the 680 bytes as text). False on any invalid character or length.
bool base64Decode(const std::string& in, std::vector<uint8_t>& out);
std::string base64Encode(const uint8_t* data, size_t size);
// "My star!" -> "My star!.acnh" without the characters a FAT file name can't have; never empty.
std::string designFileName(const std::string& name);

// ---- the designs folder on the SD card (received designs, designs saved from the island) ----
static const int DESIGN_FILES_MAX = 300;
struct DesignFile {
    std::string file;                 // "Star.acnh"
    std::vector<uint8_t> data;        // the file's bytes (680 when result is DF_OK)
    DesignFileResult result = DF_SIZE;
};
// Every .acnh / .nhd file of dir, sorted by name (at most DESIGN_FILES_MAX). Never writes.
std::vector<DesignFile> loadDesignFiles(const std::string& dir);
// Writes a checked, non-blank design as "<name>.acnh" in dir (made if missing), or "<name> (2).acnh"...
// when another design has that file; the very same bytes already there: that file, unwritten.
// Returns the file name, "" when the SD card refused it.
std::string storeDesignFile(const std::string& dir, const uint8_t* d);

// ---- pending changes (like Base for the pockets) ----
struct DesignBase {
    std::vector<uint8_t> blocks;    // DESIGN_TARGETS x DESIGN_SIZE, the console state
    std::vector<uint8_t> edited;    // DESIGN_SLOTS
    bool valid = false;
};
void snapshotDesigns(DesignBase& b, const Designs& d);
bool designModified(const DesignBase& b, const Designs& d, int t);
int  pendingDesigns(const DesignBase& b, const Designs& d);
const uint8_t* baseDesign(const DesignBase& b, int t);
void revertDesign(const DesignBase& b, const Designs& d, int t);
void discardDesigns(const DesignBase& b, const Designs& d);
// Puts a design (a checked 680-byte file) at a target: the block, made the owner's, and for
// a My Designs slot its "edited" byte set to 0 as NHSE does. RAM only. False if impossible.
bool placeDesign(const Designs& d, int t, const uint8_t* file, const DesignOwner& owner);

} // namespace pp
