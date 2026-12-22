// Attachment stash -- attachments 21..100 kept outside the save, part of Attachment Tweaks (2026-12-01).
//
// A save written without the 100 slots (the plugin removed or off, or a game update the slot patch refuses) takes every
// attachment past the 20th off its car: the part stays owned, uninstalled (the user's 9 on 12-01, found in the owned list
// on 12-15). So while the slots are extended, each car's parts in the new slots (FIRST.., 243.. since 0.7.21) are copied to
// SaveGames\AttachmentStash.txt, by Net_VehicleId. When a car turns up with slots empty that its stash entry fills, those
// parts are marked installed on it again in the player's owned-parts list (own(), below) and put on the car (the player
// controller's ServerSetVehicleParts). The car on the road may drop them again; every spawn after has them, and they save.
//   - Decided once per car per session, on its second sighting with parts (2 s apart: a car still spawning has none).
//     After that the stash follows the car, so removing attachments in the garage removes them from the stash too.
//   - A restore that did not take freezes that car's entry for the session: the stash is never overwritten by the loss.
//   - The save folder is copied aside once a day before the first restore, and when the slots cannot be extended.
// shortcut: a part's ItemInventory is not stashed (a restored storage attachment comes back empty); add it if one matters.
#pragma once
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace stash {
using namespace mt;

struct TArr { uintptr_t data; int32_t num, max; };
struct FStr { const wchar_t* data; int32_t num, max; };

static std::wstring savesDir() {
    wchar_t b[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH);
    return n && n < MAX_PATH ? std::wstring(b) + L"\\MotorTown\\Saved\\SaveGames" : L"";
}

// Copies the whole SaveGames folder to SaveGames_AttachmentTweaks_<date>, once per date.
static void backupSaves(const char* why) {
    namespace fs = std::filesystem;
    std::wstring src = savesDir(); if (src.empty()) return;
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t d[32]; swprintf_s(d, L"_AttachmentTweaks_%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
    std::wstring dst = src + d;
    std::error_code ec;
    if (fs::exists(dst, ec)) return;
    fs::copy(src, dst + L".part", fs::copy_options::recursive, ec);
    if (!ec) fs::rename(dst + L".part", dst, ec);
    MT_LOG("attachment stash: saves %s to SaveGames%ls (%s)", ec ? "NOT copied" : "copied", d, why);
}

static uintptr_t fToName, strCDO;
static int oParts = -1, oVid = -1, pIn = -1, pRet = -1, eSize, eId, eKey, eSlot, eDmg, eF, eI, eS, eV;
static bool ready;
static uintptr_t fSetVeh, fGetPC, gsCDO;
static int sVeh = -1, sParts = -1;

inline bool demo();
static void resolve(uintptr_t cVeh) {
    uintptr_t sPart = api->find_object("ScriptStruct", "MTVehiclePart", "/Script/MotorTown");
    fToName = api->find_object("Function", "Conv_StringToName", "KismetStringLibrary");
    strCDO = api->find_object("KismetStringLibrary", "Default__KismetStringLibrary", "/Script/Engine");
    if (!sPart || !fToName || !strCDO) { MT_LOG("attachment stash: calls not found -- off"); return; }
    oParts = off(cVeh, "Net_Parts"); oVid = off(cVeh, "Net_VehicleId");
    pIn = off(fToName, "InString"); pRet = off(fToName, "ReturnValue");
    eSize = get<int>(sPart + L().struct_child_props + 8);
    eId = off(sPart, "ID"); eKey = off(sPart, "Key"); eSlot = off(sPart, "Slot"); eDmg = off(sPart, "Damage");
    eF = off(sPart, "FloatValues"); eI = off(sPart, "Int64Values"); eS = off(sPart, "StringValues"); eV = off(sPart, "VectorValues");
    fSetVeh = api->find_object("Function", "ServerSetVehicleParts", "MotorTownPlayerController");
    fGetPC = api->find_object("Function", "GetPlayerController", "GameplayStatics");
    gsCDO = api->find_object("GameplayStatics", "Default__GameplayStatics", "/Script/Engine");
    if (!fSetVeh || !fGetPC || !gsCDO) { MT_LOG("attachment stash: controller calls not found -- off"); return; }
    sVeh = off(fSetVeh, "Vehicle"); sParts = off(fSetVeh, "NewParts");
    int need[] = {oParts, oVid, pIn, pRet, eId, eKey, eSlot, eDmg, eF, eI, eS, eV, sVeh, sParts};
    ready = eSize > 0;
    for (int v : need) ready = ready && v >= 0;
    if (ready && !demo()) { ready = false; MT_LOG("attachment stash: self-check failed -- off"); return; }
    MT_LOG("attachment stash: %s", ready ? "attachments 21..100 are kept in SaveGames\\AttachmentStash.txt" : "layout changed -- off");
}

// One part as one line: slot id damage key nf f.. ni i.. ns s.. nv x y z ..  (strings as UTF-16 hex, "_" when empty)
static std::string toLine(uintptr_t e) {
    std::ostringstream o; o.precision(17);
    std::string key = fname(e + eKey);
    o << get<uint16_t>(e + eSlot) << ' ' << get<int64_t>(e + eId) << ' ' << get<float>(e + eDmg) << ' ' << (key.empty() ? "None" : key);
    TArr a = get<TArr>(e + eF); o << ' ' << a.num; for (int i = 0; i < a.num; i++) o << ' ' << get<float>(a.data + i * 4);
    a = get<TArr>(e + eI); o << ' ' << a.num; for (int i = 0; i < a.num; i++) o << ' ' << get<int64_t>(a.data + i * 8);
    a = get<TArr>(e + eS); o << ' ' << a.num;
    for (int i = 0; i < a.num; i++) {
        FStr s = get<FStr>(a.data + i * 16); std::string h;
        for (int c = 0; c + 1 < s.num; c++) { char x[5]; sprintf_s(x, "%04x", (unsigned)get<uint16_t>((uintptr_t)s.data + c * 2)); h += x; }
        o << ' ' << (h.empty() ? "_" : h);
    }
    a = get<TArr>(e + eV); o << ' ' << a.num; for (int i = 0; i < a.num * 3; i++) o << ' ' << get<double>(a.data + i * 8);
    return o.str();
}

// A parsed line, holding the memory its element points into until the call is done.
struct Part {
    uint16_t slot = 0; int64_t id = 0; float dmg = 0; std::string key;
    std::vector<float> f; std::vector<int64_t> i; std::vector<std::wstring> s; std::vector<FStr> sv; std::vector<double> v;
};
static bool parse(const std::string& line, Part& p) {
    std::istringstream in(line); int n;
    if (!(in >> p.slot >> p.id >> p.dmg >> p.key)) return false;
    if (!(in >> n) || n < 0 || n > 4096) return false; p.f.resize(n); for (auto& x : p.f) in >> x;
    if (!(in >> n) || n < 0 || n > 4096) return false; p.i.resize(n); for (auto& x : p.i) in >> x;
    if (!(in >> n) || n < 0 || n > 4096) return false;
    for (int k = 0; k < n; k++) {
        std::string h; in >> h; std::wstring w;
        if (h != "_") for (size_t c = 0; c + 4 <= h.size(); c += 4) w += (wchar_t)strtoul(h.substr(c, 4).c_str(), nullptr, 16);
        p.s.push_back(w);
    }
    if (!(in >> n) || n < 0 || n > 4096) return false; p.v.resize(n * 3); for (auto& x : p.v) in >> x;
    return !in.fail() && p.slot >= attslots::FIRST && p.slot < attslots::FIRST + attslots::EXTRA;
}

static std::map<int64_t, std::vector<std::string>> kept;   // vehicle id -> its parts in slots FIRST.., as lines
static bool loaded;
static std::wstring file() { return savesDir() + L"\\AttachmentStash.txt"; }
static void load() {
    loaded = true;
    FILE* fp = nullptr; if (_wfopen_s(&fp, file().c_str(), L"rb") || !fp) return;
    char buf[65536]; int64_t vid = 0; size_t n = 0;
    int shift = attslots::FIRST - 242;   // a file without "# first=" is 0.7.20's: Attachment20 was slot 242 there
    while (fgets(buf, sizeof buf, fp)) {
        std::string l(buf); while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (l.rfind("V ", 0) == 0) vid = _strtoi64(l.c_str() + 2, nullptr, 10);
        else if (l.rfind("# first=", 0) == 0) shift = attslots::FIRST - atoi(l.c_str() + 8);
        else if (l.rfind("P ", 0) == 0 && vid > 0) {   // the slot is the line's first number
            std::string p = l.substr(2); size_t sp = p.find(' ');
            if (shift && sp != std::string::npos) p = std::to_string(atoi(p.c_str()) + shift) + p.substr(sp);
            kept[vid].push_back(p); n++;
        }
    }
    fclose(fp);
    MT_LOG("attachment stash: %d cars, %d attachments past the 20th on file%s", (int)kept.size(), (int)n, shift ? " (0.7.20 slot numbers, moved to 0.7.21's)" : "");
}
static void write() {
    std::string out = "# Attachment Tweaks: attachments 21..100 per car (V vehicle id, P one part). Put back if a save lost them.\n"
                      "# first=" + std::to_string(attslots::FIRST) + "\n";   // the slot number of Attachment20 (it moved with 0.7.21)
    for (auto& [vid, ls] : kept) { out += "V " + std::to_string(vid) + "\n"; for (auto& l : ls) out += "P " + l + "\n"; }
    std::wstring tmp = file() + L".tmp";
    FILE* fp = nullptr; if (_wfopen_s(&fp, tmp.c_str(), L"wb") || !fp) return;
    bool ok = fwrite(out.data(), 1, out.size(), fp) == out.size(); ok = fclose(fp) == 0 && ok;
    if (ok) MoveFileExW(tmp.c_str(), file().c_str(), MOVEFILE_REPLACE_EXISTING);
}

static uint64_t nameOf(const std::string& s) {
    std::wstring w(s.begin(), s.end());
    unsigned char p[0x40] = {0}; FStr t{w.c_str(), (int)w.size() + 1, (int)w.size() + 1};
    memcpy(p + pIn, &t, sizeof t); api->process_event(strCDO, fToName, p);
    return get<uint64_t>((uintptr_t)p + pRet);
}

// The owned-parts list (12-15). A part on a car but missing from the player's own part list is taken off the car again
// within 2 s, natively, and is never saved. That list is native, in MTPlayerDataSubsystem (no reflected fields; read off
// the exe's add-vehicle code, 0.7.20 557d270): +0x538 TArray of vehicles (288 bytes, ID first; 0x520 on 0.7.20), +0x548 TArray
// of parts (0x530 on 0.7.20; 0.7.21 exe+5b2ed08 / 5b41c99 read it with stride 0x78 and InstalledVehicleId at +0x18), 120 bytes
// as MTPlayerDataVehiclePart (ID 0, Key 8, Slot 16, InstalledVehicleId 24, Damage 32, Float 40, Int64 56, String 72,
// Vector 88, ItemInventory 104). Checked before any write: every part on the car with a slot under FIRST must be in it with
// its ID, slot and this car's ID. Memory is the game's own (the buffer of an FString its RightPad builds), so the game can
// free or grow it later; the old buffer is left, not freed.
// shortcut: offsets are this exe's (0.7.21, 2026-12-22 build); after a game update the check fails and nothing is written.
static const int PD_PARTS = 0x548, PD_SIZE = 120, PD_ID = 0, PD_KEY = 8, PD_SLOT = 16, PD_CAR = 24, PD_DMG = 32, PD_F = 40, PD_I = 56, PD_S = 72, PD_V = 88;
static uintptr_t cPD, fPad; static int padSrc = -1, padN = -1, padRet = -1;
static uintptr_t gameAlloc(size_t bytes) {   // a block the game's allocator owns, at least `bytes` long
    if (!bytes) return 0;
    unsigned char b[0x40] = {0}; FStr none{L"", 1, 1};
    memcpy(b + padSrc, &none, sizeof none);
    int chars = (int)(bytes / 2) + 8; memcpy(b + padN, &chars, 4);
    api->process_event(strCDO, fPad, b);
    FStr r = get<FStr>((uintptr_t)b + padRet);
    return r.data && (size_t)r.max * 2 >= bytes ? (uintptr_t)r.data : 0;
}
static TArr gameArray(const void* src, int n, int elem) {
    TArr a{0, 0, 0}; if (n <= 0) return a;
    a.data = gameAlloc((size_t)n * elem); if (!a.data) return a;
    wr(a.data, src, (size_t)n * elem); a.num = a.max = n; return a;
}
static uintptr_t playerData() {
    if (!cPD) cPD = api->find_object("Class", "MTPlayerDataSubsystem", "/Script/MotorTown");
    if (!cPD) return 0;
    for (int i = 0, n = api->num_objects(); i < n; i++) {
        uintptr_t o = api->object(i);
        if (o && !isCDO(o) && classOf(o) == cPD) return o;
    }
    return 0;
}
// Adds (or re-points) the parts to the owned list; false if the list is not where it should be (nothing written then).
static bool own(uintptr_t v, int64_t vid, const TArr& cur, std::vector<Part>& add) {
    if (!fPad) {
        fPad = api->find_object("Function", "RightPad", "KismetStringLibrary");
        if (fPad) { padSrc = off(fPad, "SourceString"); padN = off(fPad, "ChCount"); padRet = off(fPad, "ReturnValue"); }
    }
    uintptr_t pd = playerData();
    if (!pd || !fPad || padSrc < 0 || padN < 0 || padRet < 0) { MT_LOG("attachment stash: owned parts list not found -- not written"); return false; }
    TArr list = get<TArr>(pd + PD_PARTS);
    if (!list.data || list.num <= 0 || list.num > 200000 || list.max < list.num) { MT_LOG("attachment stash: owned parts list looks wrong (%d/%d) -- not written", list.num, list.max); return false; }
    std::map<int64_t, int> byId;
    for (int k = 0; k < list.num; k++) byId[get<int64_t>(list.data + (size_t)k * PD_SIZE + PD_ID)] = k;
    int base = 0, found = 0;
    for (int k = 0; k < cur.num; k++) {
        uintptr_t e = cur.data + (size_t)k * eSize; uint16_t sl = get<uint16_t>(e + eSlot);
        if (sl >= attslots::FIRST) continue;
        base++;
        auto it = byId.find(get<int64_t>(e + eId));
        if (it == byId.end()) continue;
        uintptr_t o = list.data + (size_t)it->second * PD_SIZE;
        found += get<uint16_t>(o + PD_SLOT) == sl && get<int64_t>(o + PD_CAR) == vid;
    }
    if (base < 5 || found < base) { MT_LOG("attachment stash: owned parts list does not match the car (%d of %d) -- not written", found, base); return false; }
    std::vector<int> fresh; int moved = 0;
    for (int k = 0; k < (int)add.size(); k++) {
        auto it = byId.find(add[k].id);
        if (it == byId.end()) { fresh.push_back(k); continue; }
        uintptr_t o = list.data + (size_t)it->second * PD_SIZE;   // still owned, not on this car: put it back on
        wr(o + PD_CAR, &vid, 8); wr(o + PD_SLOT, &add[k].slot, 2); moved++;
    }
    if (!fresh.empty()) {
        size_t n = (size_t)list.num + fresh.size();
        uintptr_t nd = gameAlloc(n * PD_SIZE);
        if (!nd) { MT_LOG("attachment stash: no memory from the game -- not written"); return false; }
        std::vector<uint8_t> buf(n * PD_SIZE, 0);
        rd(list.data, buf.data(), (size_t)list.num * PD_SIZE);
        for (size_t j = 0; j < fresh.size(); j++) {
            Part& p = add[fresh[j]]; uint8_t* e = buf.data() + ((size_t)list.num + j) * PD_SIZE;
            uint64_t nm = nameOf(p.key);
            std::vector<FStr> ss;
            for (auto& w : p.s) {   // each string's buffer the game's too
                uintptr_t d = gameAlloc((w.size() + 1) * 2); if (!d) { MT_LOG("attachment stash: no memory from the game -- not written"); return false; }
                wr(d, w.c_str(), (w.size() + 1) * 2); ss.push_back({(const wchar_t*)d, (int)w.size() + 1, (int)w.size() + 1});
            }
            TArr f = gameArray(p.f.data(), (int)p.f.size(), 4), i = gameArray(p.i.data(), (int)p.i.size(), 8);
            TArr s = gameArray(ss.data(), (int)ss.size(), 16), vv = gameArray(p.v.data(), (int)p.v.size() / 3, 24);
            memcpy(e + PD_ID, &p.id, 8); memcpy(e + PD_KEY, &nm, 8); memcpy(e + PD_SLOT, &p.slot, 2); memcpy(e + PD_CAR, &vid, 8);
            memcpy(e + PD_DMG, &p.dmg, 4); memcpy(e + PD_F, &f, 16); memcpy(e + PD_I, &i, 16); memcpy(e + PD_S, &s, 16); memcpy(e + PD_V, &vv, 16);
        }
        wr(nd, buf.data(), buf.size());
        TArr na{nd, (int)n, (int)n};
        wr(pd + PD_PARTS, &na, 16);   // game thread: nothing reads it in between
    }
    MT_LOG("attachment stash: car %lld: %d parts added to your owned parts, %d put back on it (list %d -> %d)", vid, (int)fresh.size(), moved, list.num, list.num + (int)fresh.size());
    return true;
}

// The missing parts go back through the player controller's ServerSetVehicleParts with the car's whole list plus them
// (12-01: the vehicle's ServerSetParts and the controller's ServerUpdateVehiclePart were taken and changed nothing; this
// one brought 9 of 9 back). Existing elements are passed as they are: the call copies its argument.
static void restore(uintptr_t v, const TArr& cur, std::vector<Part>& add) {
    std::vector<uint8_t> all((size_t)(cur.num + add.size()) * eSize, 0);
    memcpy(all.data(), (void*)cur.data, (size_t)cur.num * eSize);
    for (size_t k = 0; k < add.size(); k++) {
        Part& p = add[k]; uint8_t* e = all.data() + (cur.num + k) * eSize;
        uint64_t nm = nameOf(p.key);
        p.sv.clear(); for (auto& w : p.s) p.sv.push_back({w.c_str(), (int)w.size() + 1, (int)w.size() + 1});
        TArr f{(uintptr_t)p.f.data(), (int)p.f.size(), (int)p.f.size()}, i{(uintptr_t)p.i.data(), (int)p.i.size(), (int)p.i.size()};
        TArr s{(uintptr_t)p.sv.data(), (int)p.sv.size(), (int)p.sv.size()}, vv{(uintptr_t)p.v.data(), (int)p.v.size() / 3, (int)p.v.size() / 3};
        memcpy(e + eId, &p.id, 8); memcpy(e + eKey, &nm, 8); memcpy(e + eSlot, &p.slot, 2); memcpy(e + eDmg, &p.dmg, 4);   // its own ID: an ID of 0 is refused (12-02)
        memcpy(e + eF, &f, 16); memcpy(e + eI, &i, 16); memcpy(e + eS, &s, 16); memcpy(e + eV, &vv, 16);
    }
    struct { uintptr_t context; int index; uintptr_t ret; } q = {v, 0, 0};
    api->process_event(gsCDO, fGetPC, &q);
    if (!q.ret) { MT_LOG("attachment stash: no player controller -- nothing put back"); return; }
    TArr arg{(uintptr_t)all.data(), cur.num + (int)add.size(), cur.num + (int)add.size()};
    alignas(16) unsigned char prm[0x40] = {0};
    memcpy(prm + sVeh, &v, 8); memcpy(prm + sParts, &arg, 16);   // Tag: an empty FString
    api->process_event(q.ret, fSetVeh, prm);
}

struct Seen { int64_t vid = 0; int sightings = 0; bool decided = false, tried = false, frozen = false, owned = false; };
static std::map<uintptr_t, Seen> seen;   // vehicle actor -> this session's state
static DWORD last;

// Game thread, under the plugin's lock. cars: every vehicle of the last scan. full: the 100 slots are live here.
static void pass(const std::vector<Ref>& cars, bool full) {
    DWORD now = GetTickCount();
    if (!ready || !full || now - last < 2000) return;
    last = now;
    if (!loaded) load();
    bool dirty = false;
    std::set<uintptr_t> live;
    for (auto& r : cars) {
        if (!r.ptr || api->object(r.index) != r.ptr) continue;
        uintptr_t v = r.ptr; live.insert(v);
        int64_t vid = get<int64_t>(v + oVid);
        if (vid <= 0) continue;                                  // the garage's preview copy, or not yet assigned
        TArr cur = get<TArr>(v + oParts);
        if (cur.num <= 0 || !cur.data) continue;                 // still spawning
        Seen& st = seen[v]; if (st.vid != vid) st = {vid};
        if (++st.sightings < 2 || st.frozen) continue;
        std::set<uint16_t> have; std::vector<std::string> mine;
        for (int k = 0; k < cur.num; k++) {
            uintptr_t e = cur.data + (size_t)k * eSize; uint16_t s = get<uint16_t>(e + eSlot); have.insert(s);
            if (s >= attslots::FIRST && s < attslots::FIRST + attslots::EXTRA) mine.push_back(toLine(e));
        }
        auto it = kept.find(vid);
        auto missing = [&]() {
            std::vector<Part> add; std::set<uint16_t> h = have;
            if (it != kept.end()) for (auto& l : it->second) { Part p; if (parse(l, p) && !h.count(p.slot)) { h.insert(p.slot); add.push_back(std::move(p)); } }
            return add;
        };
        if (!st.decided || st.tried) {
            st.decided = true;
            std::vector<Part> add = missing();
            if (add.empty()) {
                if (st.tried) MT_LOG("attachment stash: car %lld: all back", vid);
                st.tried = false;
            } else if (st.tried) {
                st.frozen = true;
                // 12-15: with the owned list fixed the car on the road still drops them, but every spawn after has them
                if (st.owned) MT_LOG("attachment stash: car %lld: back in your owned parts -- on the car from its next spawn", vid);
                else MT_LOG("attachment stash: car %lld: %d did not come back -- its stash is kept as it is", vid, (int)add.size());
                continue;
            } else {
                backupSaves("before putting attachments back");
                st.tried = true;
                MT_LOG("attachment stash: car %lld is missing %d attachments past the 20th -- putting them back", vid, (int)add.size());
                st.owned = own(v, vid, cur, add);
                restore(v, cur, add);
                continue;
            }
        }
        if (mine.empty()) { if (it != kept.end()) { kept.erase(it); dirty = true; } }
        else if (it == kept.end() || it->second != mine) { kept[vid] = mine; dirty = true; }
    }
    for (auto i = seen.begin(); i != seen.end();) i = live.count(i->first) ? std::next(i) : seen.erase(i);
    if (dirty) write();
}

// self-check: a line survives parse -> the fields it was made from
inline bool demo() {
    Part p; return parse("250 7 0.5 Attachment_Light_01 2 1.5 2 1 9 1 00410042 1 1 2 3", p) && p.slot == 250 && p.id == 7
        && p.key == "Attachment_Light_01" && p.f.size() == 2 && p.i[0] == 9 && p.s[0] == L"AB" && p.v.size() == 3 && p.v[2] == 3
        && !parse("12 7 0 Engine 0 0 0 0", p);
}
}  // namespace stash
