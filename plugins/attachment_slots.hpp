// Attachment slots -- 100 attachments per vehicle instead of 20, part of Attachment Tweaks (2026-11-28; 40 tested by
// the user the same day, kept through a save and reload; raised to 100 at their request).
//
// The cap is the slot enum: EMTVehiclePartSlot has Attachment0..19 (217..236), then AttachmentMax and the horn /
// hitch / beeper / siren slots (238..241; Siren is new in 0.7.21), so new slots cannot sit next to the old ones. They
// go at the end: Attachment20..99 = 243..322, _MAX 323 (on 0.7.20 they were 242..321). Slots are uint16 everywhere
// (tables, Net_Parts, RPCs), so they fit. Saves store slots by name, so the move is invisible to them.
//
//   1. The enum's Names array (UEnum+0x40, TPair<FName,int64>) gets the 20 names, in a block the game's allocator
//      owns (an FString RightPad builds), before a save loads: a save stores the slot by name.
//   2. The game asks "is this an attachment slot" as (slot - 217) <= 19, inlined 23 times (found by scanning for
//      cmp r16,0x13 after a subtract of 217). Each compare + branch becomes a jump to a stub by the exe that also
//      takes FIRST..FIRST+79. The subtracted value is dead after every one of them (checked), so only the branch matters.
//   3. Four loops walk Attachment0..AttachmentMax (the free-slot finder, the garage's attachment list, its first
//      attachment, one more): at 237 they jump to FIRST and run to FIRST + EXTRA.
// Every site is found by a byte pattern and its shape checked before anything is written; if one site is missing or
// ambiguous, nothing is patched (the game keeps its 20) and the log says so.
// shortcut: 100 slots in single player and when hosting; on someone else's server 33 (setFull, below),
// since the wire size has to match the server's. Players joining YOUR session need this plugin too.
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "../include/mt_plugin.hpp"

namespace stash { static void backupSaves(const char* why); }  // attachment_stash.hpp

namespace attslots {
using namespace mt;

struct FStr { const wchar_t* data; int num, max; };
static const int MAXV = 242;            // vanilla EMTVehiclePartSlot_MAX (0.7.21, read from the exe's reflection table); also its index
static const int FIRST = MAXV + 1, EXTRA = 80;
static_assert(FIRST + EXTRA > 256 && FIRST + EXTRA < 512, "setFull swaps only the low byte of the finder's end");
static_assert(FIRST + EXTRA - 1 - 217 <= 127, "the stubs compare slot - 217 as a signed byte");

// Each site is found by a pattern (jump and RIP displacements wildcarded) that matched exactly once in the
// 2026-11-16 exe (re-derived for 0.7.21 on 2026-12-22 where marked), at an offset into it. A check's pattern starts at the mov of 217 when it is close, else at the
// subtract, so it can only match a real attachment check. Branch targets are read from the live bytes. After a game
// update: if any pattern does not match exactly once, nothing is patched; tools/attachment_slot_sigs.py finds the sites again and prints new patterns.
struct Site { const char* sig; int off; };
static const Site CHECKS[] = {
    {"B8 D9 00 00 00 F3 0F 10 0D ?? ?? ?? ?? 0F B7 D5 66 2B D0 0F 1F 80 00 00 00 00 66 83 FA 13 77 ??", 26},  // 2026-11-16 exe+550fe00
    {"0F B7 C3 66 41 2B C6 66 83 F8 13 0F 87 ?? ?? ?? ?? 48 8B 4D", 7},  // 0.7.21 exe+5b58cef (2026-11-16 exe+557ff17)
    {"66 41 2B C6 66 83 F8 13 0F 87 ?? ?? ?? ?? 85 C9 0F 84 ?? ?? ?? ??", 4},  // 2026-11-16 exe+558fd96
    {"B9 D9 00 00 00 44 0F B7 C5 66 44 2B C1 66 41 83 F8 13 77 ??", 13},  // 2026-11-16 exe+5691ca7
    {"B9 D9 00 00 00 66 2B C1 66 83 F8 13 0F 87 ?? ?? ?? ?? 48 8B CF E8", 8},  // 0.7.21 exe+5c7d927 (2026-11-16 exe+56a6377)
    {"66 41 2B C6 66 83 F8 13 0F 87 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? BA 01 00 00 00", 4},  // 2026-11-16 exe+57d7b60
    {"B9 D9 00 00 00 0F B7 C2 66 2B C1 66 83 F8 13 0F 86 ?? ?? ?? ??", 11},  // 2026-11-16 exe+5915e54
    {"B8 D9 00 00 00 45 0F B7 EE 66 44 2B E8 66 41 83 FD 13 77 ??", 13},  // 2026-11-16 exe+5928ac4
    {"41 B8 D9 00 00 00 0F B7 C2 66 41 2B C0 66 83 F8 13 76 ??", 13},  // 2026-11-16 exe+5937722
    {"0F B7 03 66 41 2B C7 66 83 F8 13 0F 86 ?? ?? ?? ??", 7},  // 0.7.21 exe+5f73da7 (2026-11-16 exe+5940398)
    {"BA D9 00 00 00 0F B7 C1 66 2B C2 66 83 F8 13 76 ??", 11},  // 2026-11-16 exe+5abb19f
    {"B9 D9 00 00 00 0F B7 C2 66 2B C1 4D 8B F1 44 0F B7 E2 66 83 F8 13 0F 87 ?? ?? ?? ??", 18},  // 2026-11-16 exe+5ad7c04
    {"B9 D9 00 00 00 0F B7 C2 66 2B C1 66 83 F8 13 0F 87 ?? ?? ?? ??", 11},  // 2026-11-16 exe+5ad84a1
    {"41 B8 D9 00 00 00 48 8D 4B 28 0F B7 C5 8D 56 01 66 41 2B C0 66 83 F8 13 77 ??", 20},  // 2026-11-16 exe+5ad8d03
    {"B9 D9 00 00 00 49 8B E9 66 2B C1 4D 8B F0 0F B7 FA 66 83 F8 13 0F 87 ?? ?? ?? ??", 17},  // 2026-11-16 exe+5ae85e4
    {"B8 D9 00 00 00 48 8B 4F 38 44 0F B7 D3 66 44 2B D0 66 41 83 FA 13 76 ??", 17},  // 2026-11-16 exe+5ae8ca8
    {"B8 D9 00 00 00 0F B7 EB 66 2B E8 66 83 FD 13 77 ??", 11},  // 2026-11-16 exe+5af10fa
    {"BA D9 00 00 00 0F B7 CE 66 2B CA 66 83 F9 13 77 ??", 11},  // 0.7.21 exe+61ae18c (2026-11-16 exe+5af588b)
    {"B8 D9 00 00 00 66 44 2B C0 66 41 83 F8 13 0F 87 ?? ?? ?? ??", 9},  // 2026-11-16 exe+5af8803
    {"B9 D9 00 00 00 66 44 2B C1 66 41 83 F8 13 77 ??", 9},  // 2026-11-16 exe+5b45187
    {"66 2B C6 66 83 F8 13 77 ??", 3},  // 2026-11-16 exe+5b452d1
    {"66 41 2B C5 66 83 F8 13 77 ??", 4},  // 2026-11-16 exe+5b453cc
    {"FF D2 B9 D9 00 00 00 66 2B C1 66 83 F8 13 0F 87 ?? ?? ?? ?? 48 85 FF", 10},  // 0.7.21 exe+6206571 (2026-11-16 exe+5b48501)
};
// inc reg (+ inc r15 at one), cmp reg,0xed, jl top / jge out
static const Site LOOPS[] = {
    {"FF C7 81 FF ED 00 00 00 7C ??", 0},  // 2026-11-16 exe+585b914 (garage: first attachment)
    {"FF C7 49 FF C7 81 FF ED 00 00 00 0F 8C ?? ?? ?? ??", 0},  // 2026-11-16 exe+586153e (garage: the list)
    {"FF C3 81 FB ED 00 00 00 7C ??", 0},  // 2026-11-16 exe+5aaa40d
    {"FF C7 81 FF ED 00 00 00 7D ??", 0},  // 2026-11-16 exe+558fd25 (free-slot finder)
};
// The garage list labels an attachment "#%d" with slot - 216 (lea r8d,[rdi-0xd8]): 243 would read #27.
static const Site LABEL = {"44 8D 87 28 FF FF FF", 0};
static const uint8_t LABEL_BYTES[] = {0x44, 0x8D, 0x87, 0x28, 0xFF, 0xFF, 0xFF};

// All patterns in one pass over .text (find_sig would take a pass each).
static std::vector<std::vector<uintptr_t>> scan(const std::vector<const char*>& pats) {
    std::vector<std::vector<int>> ps;
    for (auto pattern : pats) {
        std::vector<int> pat;  // -1 = wildcard
        for (const char* p = pattern; *p;) {
            if (*p == ' ') { p++; continue; }
            if (*p == '?') { pat.push_back(-1); while (*p == '?') p++; continue; }
            pat.push_back((int)strtoul(std::string(p, 2).c_str(), nullptr, 16)); p += 2;
        }
        ps.push_back(pat);
    }
    std::vector<std::vector<uintptr_t>> hits(ps.size());
    std::vector<std::vector<int>> byFirst(256);
    for (int k = 0; k < (int)ps.size(); k++) byFirst[ps[k][0]].push_back(k);   // every pattern starts with a fixed byte
    auto base = (const uint8_t*)api->module_base();
    auto nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int s = 0; s < nt->FileHeader.NumberOfSections; s++, sec++) {
        if (memcmp(sec->Name, ".text", 6) != 0) continue;
        const uint8_t* lo = base + sec->VirtualAddress; size_t n = sec->Misc.VirtualSize;
        for (size_t i = 0; i < n; i++)
            for (int k : byFirst[lo[i]]) {
                auto& pat = ps[k]; size_t m = pat.size(), j = 1;
                if (i + m > n) continue;
                while (j < m && (pat[j] < 0 || lo[i + j] == pat[j])) j++;
                if (j == m) hits[k].push_back((uintptr_t)(lo + i));
            }
    }
    return hits;
}

// A check: cmp r16,0x13 (66 [REX] 83 F8+r 13), then ja / jbe, short or near.
struct Check { uintptr_t at; std::vector<uint8_t> cmp; size_t len; bool isJa; uintptr_t target; };
static bool readCheck(uintptr_t at, Check& c) {
    uint8_t b[16]; if (!rd(at, b, sizeof b)) return false;
    size_t k = (b[1] >= 0x40 && b[1] <= 0x4F) ? 2 : 1, n = k + 3;
    if (b[0] != 0x66 || b[k] != 0x83 || (b[k + 1] & 0xF8) != 0xF8 || b[k + 2] != 0x13) return false;
    c.at = at; c.cmp.assign(b, b + n);
    const uint8_t* j = b + n;
    if (j[0] == 0x77 || j[0] == 0x76) { c.isJa = j[0] == 0x77; c.len = n + 2; c.target = at + n + 2 + (int8_t)j[1]; }
    else if (j[0] == 0x0F && (j[1] == 0x87 || j[1] == 0x86)) { int32_t r; memcpy(&r, j + 2, 4); c.isJa = j[1] == 0x87; c.len = n + 6; c.target = at + n + 6 + r; }
    else return false;
    return true;
}
// A loop step: inc r32 (FF C0+r) [inc r15 (49 FF C7)], cmp r32,237 (81 F8+r ED 00 00 00), jl / jge short or near.
struct LoopSite { uintptr_t at; int reg; bool r15; bool isJl; size_t len; uintptr_t target, next; };
static bool readLoop(uintptr_t at, LoopSite& l) {
    uint8_t b[24]; if (!rd(at, b, sizeof b)) return false;
    if (b[0] != 0xFF || (b[1] & 0xF8) != 0xC0) return false;
    l.at = at; l.reg = b[1] & 7; size_t i = 2;
    l.r15 = b[2] == 0x49 && b[3] == 0xFF && b[4] == 0xC7; if (l.r15) i += 3;
    if (b[i] != 0x81 || b[i + 1] != (0xF8 | l.reg) || b[i + 2] != 0xED || b[i + 3] || b[i + 4] || b[i + 5]) return false;
    i += 6;
    if (b[i] == 0x7C || b[i] == 0x7D) { l.isJl = b[i] == 0x7C; l.len = i + 2; l.target = at + i + 2 + (int8_t)b[i + 1]; }
    else if (b[i] == 0x0F && (b[i + 1] == 0x8C || b[i + 1] == 0x8D)) { int32_t r; memcpy(&r, b + i + 2, 4); l.isJl = b[i + 1] == 0x8C; l.len = i + 6; l.target = at + i + 6 + r; }
    else return false;
    l.next = at + l.len;
    return true;
}

// UEnum::GetMaxEnumValue, whole start of it: movsxd rax,[rcx+48]; test eax,eax; jne; ... (12-26 exe+1b291f0)
static const char* MAX_SIG = "48 63 41 48 85 C0 75 03 33 C0 C3 F6 41 51 01 4C 8B C8 4C 8B 41 40 74 3A";
static volatile uintptr_t g_wireEnum;   // the slot enum while others are in the session: its max then reads vanilla's
static bool g_maxHook;
static uint8_t* g_finderEnd;            // the free-slot finder's last slot + 1 (low byte: 0x43 = 323, 0x00 = 256)

// Code by the exe (a rel32 jump reaches +-2 GB).
static uint8_t* g_code; static size_t g_used;
static uint8_t* nearBlock(uintptr_t base) {
    for (uintptr_t p = (base & ~(uintptr_t)0xFFFF) - 0x10000; base - p < 0x70000000; p -= 0x10000)
        if (auto s = (uint8_t*)VirtualAlloc((void*)p, 0x4000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) return s;
    return nullptr;
}
struct Emit {
    uint8_t* p;
    void b(std::initializer_list<uint8_t> v) { for (uint8_t x : v) *p++ = x; }
    void raw(const std::vector<uint8_t>& v) { memcpy(p, v.data(), v.size()); p += v.size(); }
    void jmpAbs(uintptr_t to) { b({0xFF, 0x25, 0, 0, 0, 0}); memcpy(p, &to, 8); p += 8; }
    void jccAbs(uint8_t cc, uintptr_t to) { b({(uint8_t)(0x70 | (cc ^ 1)), 14}); jmpAbs(to); }   // short over the far jump
};
enum { CC_B = 2, CC_BE = 6, CC_A = 7, CC_L = 0xc, CC_GE = 0xd };

static bool jumpTo(uintptr_t at, size_t len, uint8_t* stub) {
    std::vector<uint8_t> j(len, 0x90);
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(at + 5));
    j[0] = 0xE9; memcpy(&j[1], &rel, 4);
    return api->patch_bytes(at, j.data(), (int)len) != 0;
}

static int patchCode() {
    uintptr_t mb = api->module_base();
    std::vector<const char*> pats;
    for (auto& c : CHECKS) pats.push_back(c.sig);
    for (auto& l : LOOPS) pats.push_back(l.sig);
    pats.push_back(LABEL.sig);
    pats.push_back(MAX_SIG);
    auto hits = scan(pats);
    auto maxHits = hits.back(); hits.pop_back();   // not one of the sites that must all be there: see setFull
    int nc = (int)(sizeof CHECKS / sizeof *CHECKS), nl = (int)(sizeof LOOPS / sizeof *LOOPS);
    int bad = 0;   // every site is logged, so one launch shows all that moved
    for (int k = 0; k < (int)hits.size(); k++) {
        const char* kind = k < nc ? "check" : k < nc + nl ? "loop" : "label";
        int idx = k < nc ? k : k < nc + nl ? k - nc : 0;
        if (hits[k].size() == 1) MT_LOG("attachment slots: %s %d at exe+%llx", kind, idx, (unsigned long long)(hits[k][0] - mb));
        else { MT_LOG("attachment slots: %s %d matched %d times, not once", kind, idx, (int)hits[k].size()); bad++; }
    }
    if (bad) { MT_LOG("attachment slots: %d sites not found -- nothing patched (a game update? new patterns needed)", bad); return 0; }
    std::vector<Check> checks(nc); std::vector<LoopSite> loops(nl);
    for (int k = 0; k < nc; k++) if (!readCheck(hits[k][0] + CHECKS[k].off, checks[k])) { MT_LOG("attachment slots: check %d is not a slot check -- nothing patched", k); return 0; }
    for (int k = 0; k < nl; k++) if (!readLoop(hits[nc + k][0] + LOOPS[k].off, loops[k])) { MT_LOG("attachment slots: loop %d is not a slot loop -- nothing patched", k); return 0; }
    uintptr_t label = hits[nc + nl][0] + LABEL.off;
    uint8_t lb[7]; if (!rd(label, lb, 7) || memcmp(lb, LABEL_BYTES, 7)) { MT_LOG("attachment slots: the label is not the label -- nothing patched"); return 0; }
    if (!(g_code = nearBlock(mb))) { MT_LOG("no memory by the exe -- nothing patched"); return 0; }
    Emit e{g_code};
    int n = 0;
    for (auto& c : checks) {
        auto& cmp = c.cmp;
        uintptr_t at = c.at, fall = at + c.len, tgt = c.target;
        uintptr_t in = c.isJa ? fall : tgt, out = c.isJa ? tgt : fall;
        uint8_t* stub = e.p;
        auto lo = cmp; lo.back() = (uint8_t)(FIRST - 217); auto hi = cmp; hi.back() = (uint8_t)(FIRST + EXTRA - 1 - 217);
        e.raw(cmp); e.jccAbs(CC_BE, in);        // 217..236 as before
        e.raw(lo); e.jccAbs(CC_B, out);         // 237..242: not an attachment
        e.raw(hi); e.jccAbs(CC_A, out);         // past the last new slot
        e.jmpAbs(in);
        if (jumpTo(at, c.len, stub)) n++;
    }
    for (auto& l : loops) {
        uintptr_t at = l.at;
        uint8_t* stub = e.p;
        uint8_t r = (uint8_t)l.reg;
        e.b({0xFF, (uint8_t)(0xC0 | r)});                         // inc reg32
        if (l.r15) e.b({0x49, 0xFF, 0xC7});                       // inc r15
        e.b({0x81, (uint8_t)(0xF8 | r), 0xED, 0, 0, 0});          // cmp reg, 237
        e.b({0x75, (uint8_t)(l.r15 ? 11 : 5)});                   // jne over the jump to FIRST
        e.b({(uint8_t)(0xB8 | r), FIRST, 0, 0, 0});               // mov reg, FIRST
        if (l.r15) e.b({0x41, 0xBF, FIRST, 0, 0, 0});             // mov r15d, FIRST
        e.b({0x81, (uint8_t)(0xF8 | r)}); int32_t end = FIRST + EXTRA; memcpy(e.p, &end, 4);   // cmp reg, FIRST + EXTRA
        if (&l == &loops.back()) g_finderEnd = e.p;
        e.p += 4;
        e.jccAbs(l.isJl ? CC_L : CC_GE, l.target); e.jmpAbs(l.next);
        if (jumpTo(at, l.len, stub)) n++;
    }
    {   // the label: slot - 216, and FIRST - 237 less from FIRST on, so the new ones read #21..#100
        uint8_t* stub = e.p;
        e.raw(std::vector<uint8_t>(LABEL_BYTES, LABEL_BYTES + 7));                                   // lea r8d,[rdi-0xd8]
        e.b({0x81, 0xFF, FIRST, 0, 0, 0});                         // cmp edi, FIRST
        e.b({0x72, 4});                                            // jb over
        e.b({0x41, 0x83, 0xE8, FIRST - 237});                      // sub r8d, FIRST - 237
        e.jmpAbs(label + 7);
        if (jumpTo(label, 7, stub)) n++;
    }
    if (maxHits.size() == 1) {   // the enum's max: vanilla's for g_wireEnum
        uintptr_t at = maxHits[0], var = (uintptr_t)&g_wireEnum;
        uint8_t* stub = e.p;
        e.b({0x48, 0xB8}); memcpy(e.p, &var, 8); e.p += 8;         // mov rax, &g_wireEnum
        e.b({0x48, 0x3B, 0x08, 0x75, 6});                          // cmp rcx, [rax]; jne over
        e.b({0xB8, MAXV, 0, 0, 0, 0xC3});                          // mov eax, MAXV; ret
        e.b({0x48, 0x63, 0x41, 0x48, 0x85, 0xC0});                 // the 6 bytes the jump replaces
        e.jmpAbs(at + 6);
        g_maxHook = jumpTo(at, 6, stub);
    }
    MT_LOG("attachment slots: network width %s", g_maxHook ? "held at the game's own" : "function not found -- 20 slots while others are in the session");
    FlushInstructionCache(GetCurrentProcess(), g_code, e.p - g_code);
    return n;
}

// 2026-12-01: joining someone else's server lost the connection in the loading screen. Every part slot is replicated
// as an EnumProperty of this enum, and the engine sends one with CeilLogTwo(max value) bits: 8 for vanilla's 242, 9 for
// our 323, so from the first vehicle on the client read the server's stream out of step. While this client is
// connected to a server (a net driver holding a ServerConnection; the connection's CleanUp clears it on leaving), the
// enum is put back as vanilla has it, 20 slots; out of it, 100 again. The same while hosting with anyone joined (the
// wire must match theirs), automatic, no setting.
// 2026-12-26: a save written on a server lost every attachment past the 20th that way (it stores the slot's name, and the
// names were gone). Now the names stay and only the enum's max, which the width comes from, reads vanilla's. 8 bits carry
// slots up to 255, so the free-slot finder stops there meanwhile: 33 attachments.
// shortcut: a car that already has more than 33 still sends slots 256.. cut to 8 bits, as before.
// The swap is only the fallback, for a game update that moves the function.
static uintptr_t g_en, g_oldData, g_newData;
static int32_t g_old[2], g_new[2];
static volatile bool g_full = true;
static void setFull(bool full) {   // any thread: two writes, each order keeps every state in between readable
    if (!g_en || !g_newData || full == g_full) return;
    if (g_maxHook) {
        g_wireEnum = full ? 0 : g_en;
        *g_finderEnd = full ? (uint8_t)(FIRST + EXTRA) : 0;
        g_full = full;
        MT_LOG("attachment slots: %s", full ? "100 again (alone)" : "33 while others are in the session (sent the way the game's own 20 are), all names kept for saves");
        return;
    }
    if (!full) {
        int32_t keep[2] = {g_old[0], g_new[1]};
        wr(g_en + 0x48, keep, 8);                                   // first MAXV + 1 of the new block: max MAXV, 8 bits
        wr(g_en + 0x40, &g_oldData, 8);
        wr(g_en + 0x48, g_old, 8);
    } else {
        int32_t keep[2] = {g_old[0], g_new[1]};
        wr(g_en + 0x48, keep, 8);
        wr(g_en + 0x40, &g_newData, 8);
        wr(g_en + 0x48, g_new, 8);
    }
    g_full = full;
    MT_LOG("attachment slots: %s", full ? "100 again (alone)" : "20 while others are in the session (their game knows 20: more would break the network data)");
}

static volatile bool g_enumDone;
static void extendEnum(void*) {
    g_enumDone = true;
    uintptr_t en = api->find_object("Enum", "EMTVehiclePartSlot", "/Script/MotorTown");
    uintptr_t fToName = api->find_object("Function", "Conv_StringToName", "KismetStringLibrary");
    uintptr_t fPad = api->find_object("Function", "RightPad", "KismetStringLibrary");
    uintptr_t cdo = api->find_object("KismetStringLibrary", "Default__KismetStringLibrary", "/Script/Engine");
    if (!en || !fToName || !fPad || !cdo) { MT_LOG("attachment slots: enum not found (%d %d %d %d)", !!en, !!fToName, !!fPad, !!cdo); return; }
    uintptr_t data = get<uintptr_t>(en + 0x40); int num = get<int32_t>(en + 0x48);
    if (num != MAXV + 1 || get<int64_t>(data + MAXV * 16 + 8) != MAXV || fname(data + 236 * 16) != "EMTVehiclePartSlot::Attachment19") { MT_LOG("attachment slots: enum not the layout this was written for (num %d) -- left alone", num); stash::backupSaves("the slots could not be extended"); return; }
    int total = MAXV + EXTRA + 1;                                  // the old entries without _MAX, the new ones, _MAX
    // A block the game's allocator owns: the buffer of a padded FString it builds, dropped, not freed.
    unsigned char b[0x40] = {0};
    FStr none{L"", 1, 1};
    memcpy(b + off(fPad, "SourceString"), &none, sizeof none);
    int chars = total * 16 / 2 + 8; memcpy(b + off(fPad, "ChCount"), &chars, 4);
    api->process_event(cdo, fPad, b);
    uintptr_t nd = get<uintptr_t>((uintptr_t)b + off(fPad, "ReturnValue"));
    if (!nd || get<int32_t>((uintptr_t)b + off(fPad, "ReturnValue") + 12) * 2 < total * 16) { MT_LOG("attachment slots: enum no block from the game"); return; }
    std::vector<uint8_t> all((size_t)total * 16);
    rd(data, all.data(), MAXV * 16);                                // everything up to _MAX
    for (int i = 0; i < EXTRA; i++) {
        std::wstring s = L"EMTVehiclePartSlot::Attachment" + std::to_wstring(20 + i);
        unsigned char p[0x40] = {0};
        FStr t{s.c_str(), (int)s.size() + 1, (int)s.size() + 1};
        memcpy(p + off(fToName, "InString"), &t, sizeof t);
        api->process_event(cdo, fToName, p);
        memcpy(&all[(MAXV + i) * 16], p + off(fToName, "ReturnValue"), 8);
        int64_t v = FIRST + i; memcpy(&all[(MAXV + i) * 16 + 8], &v, 8);
    }
    rd(data + MAXV * 16, &all[(MAXV + EXTRA) * 16], 8);              // _MAX keeps its name
    int64_t mx = FIRST + EXTRA; memcpy(&all[(MAXV + EXTRA) * 16 + 8], &mx, 8);
    wr(nd, all.data(), all.size());
    rd(en + 0x48, g_old, 8); g_oldData = data;                      // vanilla's, for setFull
    wr(en + 0x40, &nd, 8);                                          // then the pointer, then count and capacity together
    int32_t nm[2] = {total, total}; wr(en + 0x48, nm, 8);
    g_new[0] = g_new[1] = total; g_newData = nd; g_en = en;
    MT_LOG("attachment slots: enum %d entries, %s = %lld .. %s = %lld, %s = %lld", total, fname(nd + MAXV * 16).c_str(), get<int64_t>(nd + MAXV * 16 + 8),
           fname(nd + (MAXV - 1 + EXTRA) * 16).c_str(), get<int64_t>(nd + (MAXV - 1 + EXTRA) * 16 + 8), fname(nd + (MAXV + EXTRA) * 16).c_str(), get<int64_t>(nd + (MAXV + EXTRA) * 16 + 8));
}

static DWORD WINAPI slotsRun(LPVOID) {
    if (!api->wait_engine(600000)) return 0;
    int n = patchCode();
    MT_LOG("attachment slots: %d of %d sites patched", n, (int)(sizeof CHECKS / sizeof *CHECKS + sizeof LOOPS / sizeof *LOOPS) + 1);
    if (!n) { stash::backupSaves("the slots could not be extended: a save written now keeps 20"); return 0; }
    while (!api->game_thread_ready()) Sleep(100);
    api->run_on_game_thread(extendEnum, nullptr);
    return 0;
}

// Started from Attachment Tweaks' PluginInit. Needs api v6+ (patch_bytes, module_base): an older loader skips it.
inline void start() {
    if (api->size < offsetof(MtApi, module_base) + sizeof(void*) || !api->patch_bytes || !api->module_base) { MT_LOG("attachment slots: loader too old -- 20 slots"); stash::backupSaves("the slots could not be extended"); return; }
    CloseHandle(CreateThread(nullptr, 0, slotsRun, nullptr, 0, nullptr));
}
}  // namespace attslots
