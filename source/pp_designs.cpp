// ACNH Power Pockets - custom designs. See pp_designs.h.
#include "pp_designs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include <dirent.h>
#include <sys/stat.h>

namespace pp {

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static void wr32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

// UTF-16LE (at most `chars` units, stops at 0) to UTF-8. `ok` turns false on a lone surrogate
// or a control character (those are skipped in the result).
static std::string utf16(const uint8_t* s, int chars, bool* ok = nullptr) {
    std::string out;
    if (ok) *ok = true;
    for (int i = 0; i < chars; i++) {
        uint32_t c = rd16(s + 2 * i);
        if (c == 0) break;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < chars) {
            uint32_t lo = rd16(s + 2 * i + 2);
            if (lo >= 0xDC00 && lo <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i++; }
            else { if (ok) *ok = false; continue; }
        } else if (c >= 0xD800 && c <= 0xDFFF) { if (ok) *ok = false; continue; }
        if (c < 0x20 || (c >= 0x7F && c < 0xA0)) { if (ok) *ok = false; continue; }
        if (c < 0x80) out += (char)c;
        else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
        else { out += (char)(0xF0 | (c >> 18)); out += (char)(0x80 | ((c >> 12) & 0x3F)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
    }
    return out;
}

DesignOwner ownerFromPersonal(const uint8_t* personal, size_t size) {
    DesignOwner o;
    if (!personal || size < PERSONAL_ID_OFF_30 + 0x1C + DESIGN_ID_BYTES) return o;
    memcpy(o.town, personal + PERSONAL_ID_OFF_30, DESIGN_ID_BYTES);
    memcpy(o.player, personal + PERSONAL_ID_OFF_30 + 0x1C, DESIGN_ID_BYTES);
    for (int i = 0; i < DESIGN_ID_BYTES; i++) if (o.town[i] || o.player[i]) o.valid = true;   // an all-zero block is no identity
    return o;
}

std::string designName(const uint8_t* d) { return d ? utf16(d + DESIGN_NAME_OFF, DESIGN_NAME_CHARS) : std::string(); }
std::string designAuthor(const uint8_t* d) { return d ? utf16(d + DESIGN_PLAYER_OFF + 4, 10) : std::string(); }
std::string designIsland(const uint8_t* d) { return d ? utf16(d + DESIGN_TOWN_OFF + 4, 10) : std::string(); }

int designPixel(const uint8_t* d, int x, int y) {
    if (!d || x < 0 || y < 0 || x >= DESIGN_W || y >= DESIGN_H) return DESIGN_CLEAR;
    const int i = y * DESIGN_W + x;
    const uint8_t b = d[DESIGN_PIXELS_OFF + i / 2];
    return (i & 1) ? (b >> 4) : (b & 0x0F);
}
void designSetPixel(uint8_t* d, int x, int y, int v) {
    if (!d || x < 0 || y < 0 || x >= DESIGN_W || y >= DESIGN_H) return;
    const int i = y * DESIGN_W + x;
    uint8_t& b = d[DESIGN_PIXELS_OFF + i / 2];
    b = (i & 1) ? (uint8_t)((b & 0x0F) | ((v & 0x0F) << 4)) : (uint8_t)((b & 0xF0) | (v & 0x0F));
}
uint32_t designColor(const uint8_t* d, int i) {
    if (!d || i < 0 || i >= DESIGN_COLORS) return 0;
    const uint8_t* c = d + DESIGN_PALETTE_OFF + i * 3;
    return ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
}
bool designHasClear(const uint8_t* d) {
    for (int y = 0; y < DESIGN_H; y++) for (int x = 0; x < DESIGN_W; x++) if (designPixel(d, x, y) == DESIGN_CLEAR) return true;
    return false;
}
bool designBlank(const uint8_t* d) {
    if (!d) return true;
    for (uint32_t i = DESIGN_NAME_OFF; i < DESIGN_NAME_OFF + DESIGN_NAME_CHARS * 2; i++) if (d[i]) return false;
    for (uint32_t i = DESIGN_PALETTE_OFF; i < DESIGN_TYPE_OFF; i++) if (d[i]) return false;
    return true;
}
void designRgba(const uint8_t* d, uint8_t out[DESIGN_W * DESIGN_H * 4]) {
    for (int y = 0; y < DESIGN_H; y++)
        for (int x = 0; x < DESIGN_W; x++) {
            uint8_t* p = out + (y * DESIGN_W + x) * 4;
            const int v = designPixel(d, x, y);
            if (v == DESIGN_CLEAR) { p[0] = p[1] = p[2] = p[3] = 0; continue; }
            const uint32_t c = designColor(d, v);
            p[0] = (uint8_t)(c >> 16); p[1] = (uint8_t)(c >> 8); p[2] = (uint8_t)c; p[3] = 255;
        }
}
bool sameOwner(const uint8_t* d, const DesignOwner& o) {
    return d && o.valid && memcmp(d + DESIGN_TOWN_OFF, o.town, DESIGN_ID_BYTES) == 0 && memcmp(d + DESIGN_PLAYER_OFF, o.player, DESIGN_ID_BYTES) == 0;
}

DesignFileResult checkDesignFile(const uint8_t* data, size_t size) {
    if (size == DESIGN_PRO_SIZE) return DF_PRO;
    if (!data || size != DESIGN_SIZE) return DF_SIZE;
    bool ok = true;
    utf16(data + DESIGN_NAME_OFF, DESIGN_NAME_CHARS, &ok);
    return ok ? DF_OK : DF_NAME;
}
void normalizeDesign(uint8_t* d) {
    if (!d) return;
    const uint32_t u = rd32(d + DESIGN_USAGE_OFF);
    if (u != USAGE_OPAQUE && u != USAGE_CLEAR) wr32(d + DESIGN_USAGE_OFF, designHasClear(d) ? USAGE_CLEAR : USAGE_OPAQUE);
    d[DESIGN_TYPE_OFF] = 0; d[DESIGN_TYPE_OFF + 1] = 0; d[DESIGN_TYPE_OFF + 2] = 0;
}
void setDesignOwner(uint8_t* d, const DesignOwner& o) {
    if (!d || !o.valid) return;
    memcpy(d + DESIGN_TOWN_OFF, o.town, DESIGN_ID_BYTES);
    memcpy(d + DESIGN_PLAYER_OFF, o.player, DESIGN_ID_BYTES);
}

static int b64val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}
bool base64Decode(const std::string& in, std::vector<uint8_t>& out) {
    out.clear();
    std::string s;
    for (char c : in) if (c != '\r' && c != '\n' && c != ' ' && c != '\t') s += c;
    while (!s.empty() && s.back() == '=') s.pop_back();
    if (s.size() % 4 == 1) return false;
    uint32_t acc = 0; int bits = 0;
    for (char c : s) {
        const int v = b64val(c);
        if (v < 0) { out.clear(); return false; }
        acc = (acc << 6) | (uint32_t)v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((uint8_t)(acc >> bits)); }
    }
    return true;
}
std::string base64Encode(const uint8_t* data, size_t size) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < size; i += 3) {
        uint32_t v = (uint32_t)data[i] << 16;
        if (i + 1 < size) v |= (uint32_t)data[i + 1] << 8;
        if (i + 2 < size) v |= data[i + 2];
        out += T[(v >> 18) & 63]; out += T[(v >> 12) & 63];
        out += i + 1 < size ? T[(v >> 6) & 63] : '=';
        out += i + 2 < size ? T[v & 63] : '=';
    }
    return out;
}
std::string designFileName(const std::string& name) {
    std::string s;
    for (unsigned char c : name) {
        if (c < 0x20 || strchr("\\/:*?\"<>|", c)) continue;
        s += (char)c;
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    while (!s.empty() && (s[0] == ' ' || s[0] == '.')) s.erase(0, 1);
    if (s.empty()) s = "design";
    return s + ".acnh";
}

void snapshotDesigns(DesignBase& b, const Designs& d) {
    b.valid = d.valid();
    if (!b.valid) { b.blocks.clear(); b.edited.clear(); return; }
    b.blocks.resize((size_t)DESIGN_TARGETS * DESIGN_SIZE);
    for (int t = 0; t < DESIGN_TARGETS; t++) memcpy(b.blocks.data() + (size_t)t * DESIGN_SIZE, d.block(t), DESIGN_SIZE);
    b.edited.assign(d.edited, d.edited + DESIGN_SLOTS);
}
const uint8_t* baseDesign(const DesignBase& b, int t) {
    return b.valid && t >= 0 && t < DESIGN_TARGETS ? b.blocks.data() + (size_t)t * DESIGN_SIZE : nullptr;
}
bool designModified(const DesignBase& b, const Designs& d, int t) {
    const uint8_t* cur = d.block(t);
    const uint8_t* was = baseDesign(b, t);
    if (!cur || !was) return false;
    if (memcmp(cur, was, DESIGN_SIZE) != 0) return true;
    return t < DESIGN_SLOTS && d.edited[t] != b.edited[t];
}
int pendingDesigns(const DesignBase& b, const Designs& d) {
    int n = 0;
    for (int t = 0; t < DESIGN_TARGETS; t++) if (designModified(b, d, t)) n++;
    return n;
}
void revertDesign(const DesignBase& b, const Designs& d, int t) {
    uint8_t* cur = d.block(t);
    const uint8_t* was = baseDesign(b, t);
    if (!cur || !was) return;
    memcpy(cur, was, DESIGN_SIZE);
    if (t < DESIGN_SLOTS) d.edited[t] = b.edited[t];
}
void discardDesigns(const DesignBase& b, const Designs& d) {
    for (int t = 0; t < DESIGN_TARGETS; t++) revertDesign(b, d, t);
}
bool placeDesign(const Designs& d, int t, const uint8_t* file, const DesignOwner& owner) {
    uint8_t* dst = d.block(t);
    if (!dst || !file || checkDesignFile(file, DESIGN_SIZE) != DF_OK) return false;
    uint8_t tmp[DESIGN_SIZE];
    memcpy(tmp, file, DESIGN_SIZE);
    normalizeDesign(tmp);
    setDesignOwner(tmp, owner);
    memcpy(dst, tmp, DESIGN_SIZE);
    if (t < DESIGN_SLOTS) d.edited[t] = 0;
    return true;
}

// ---- the designs folder ----
static bool designExt(const std::string& n) {
    if (n.size() < 6 || n[0] == '.') return false;
    std::string e = n.substr(n.size() - 5);
    for (char& c : e) c = (char)tolower((unsigned char)c);
    return e == ".acnh" || (e.substr(1) == ".nhd");
}
static bool readSmall(const std::string& path, std::vector<uint8_t>& out) {
    out.clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t buf[DESIGN_PRO_SIZE + 1];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    out.assign(buf, buf + n);
    return true;
}
std::vector<DesignFile> loadDesignFiles(const std::string& dir) {
    std::vector<DesignFile> files;
    DIR* d = opendir(dir.c_str());
    if (!d) return files;
    std::vector<std::string> names;
    while (struct dirent* e = readdir(d)) if (designExt(e->d_name)) names.push_back(e->d_name);
    closedir(d);
    std::sort(names.begin(), names.end());
    if ((int)names.size() > DESIGN_FILES_MAX) names.resize(DESIGN_FILES_MAX);
    for (const std::string& n : names) {
        DesignFile f;
        f.file = n;
        if (readSmall(dir + "/" + n, f.data)) f.result = checkDesignFile(f.data.data(), f.data.size());
        files.push_back(f);
    }
    return files;
}
std::string storeDesignFile(const std::string& dir, const uint8_t* d) {
    if (!d || checkDesignFile(d, DESIGN_SIZE) != DF_OK || designBlank(d)) return std::string();
    struct stat st;
    if (stat(dir.c_str(), &st) != 0 && mkdir(dir.c_str(), 0777) != 0) return std::string();
    const std::string full = designFileName(designName(d));             // "<name>.acnh"
    const std::string stem = full.substr(0, full.size() - 5);
    for (int k = 1; k < 100; k++) {
        const std::string file = k == 1 ? full : stem + " (" + std::to_string(k) + ").acnh";
        const std::string path = dir + "/" + file;
        std::vector<uint8_t> had;
        if (readSmall(path, had)) {
            if (had.size() == DESIGN_SIZE && memcmp(had.data(), d, DESIGN_SIZE) == 0) return file;
            continue;                                                 // another design: next name
        }
        const std::string tmp = path + ".tmp";
        FILE* f = fopen(tmp.c_str(), "wb");
        if (!f) return std::string();
        bool ok = fwrite(d, 1, DESIGN_SIZE, f) == DESIGN_SIZE;
        ok = fclose(f) == 0 && ok;
        ok = ok && ::rename(tmp.c_str(), path.c_str()) == 0;
        if (!ok) { ::remove(tmp.c_str()); return std::string(); }
        return file;
    }
    return std::string();
}

} // namespace pp
