// Storage box attachments: how much they hold and weigh (2026-12-25). Shared: Attachment Tweaks (slots, weight on wheels)
// and Boater Town's anchor.hpp (weight on boats, applied there as a force).
//
// The user: "you cannot carry thousands of items with you ... they need space, the mesh". So a box holds by its real size, and
// weighs itself and what is in it. Self-check: attachment_cargo.hpp's.
#pragma once
#include <cmath>
#include <cwchar>

namespace attbox {
// slots and kg at scale 1. The toolboxes are the game's own (its parts of these meshes); the rest are More Attachments' and hold
// 15 slots a cubic metre. opens: the side that must stay free, as in insideOf (1 = the mesh's +X, where a cabinet's doors are,
// 5 = the top, a lid); 0: any one side.
struct Box { const wchar_t* item; int slots, opens; double kg; };
static const Box kBoxes[] = {{L"Attachment_Inventory_01", 5, 0, 10}, {L"Attachment_Inventory_02", 5, 0, 10}, {L"Attachment_Inventory_Small_01", 2, 0, 3},
#include "attachment_box_list.inc"
};
static const int kMostSlots = 200;                         // a cabinet wall scaled up: more is sent to every player
static int mostSlots = kMostSlots;                         // 64, the game's own limit, if liftSlotLimit (attachment_storage.hpp) could not lift it
static const Box* boxOf(const wchar_t* item) {
    for (auto& b : kBoxes) if (!_wcsicmp(item, b.item)) return &b;
    return nullptr;
}
static double volume(double scale) { return scale > 0.01 && scale < 100 ? scale * scale * scale : 1; }   // of scale 1; no scale saved: 1
static double grown(const double s[3]) {                   // weight against scale 1: made smaller like something solid, larger like a shell
    const double v = std::fabs(s[0] * s[1] * s[2]);
    return v < 1 ? v : std::pow(v, 2.0 / 3);
}
// used: the last slot with something in it, counted from 1. A list is never cut below it: the items would be gone.
static int slotsFor(const Box& b, double scale, int used) {
    const double n = std::floor(b.slots * volume(scale) + 0.01);
    const int fits = n < 1 ? 1 : n > mostSlots ? mostSlots : (int)n;
    return fits > used ? fits : used;
}
}  // namespace attbox

#ifndef CARGO_RACKS_TEST
#include <map>
#include <mutex>
#include "../include/mt_plugin.hpp"
namespace attbox {
using namespace mt;
static const float kNoWeight = 1;                          // kg: half of the game's items, every tool among them, say 0

static float itemKg(uint64_t key) {                        // MTItemRow.MassKg, off the game's Items table
    static std::mutex m; static std::map<uint64_t, float> kg; static ULONGLONG read;
    std::lock_guard<std::mutex> g(m);
    auto it = kg.find(key);
    if (kg.empty() && (!read || GetTickCount64() - read > 60000)) {   // walks every object: once, or again while the table is not loaded
        read = GetTickCount64();
        const uintptr_t t = api->find_object("CompositeDataTable", "Items", "/Game/DataAsset/Items/Items")   /* 25 Dec: never nullptr -- the loader compares the outer's name with == and a null string is a null read (the world-load crash) */, sRow = api->find_object("ScriptStruct", "MTItemRow", "/Script/MotorTown");
        const int oKg = sRow ? off(sRow, "MassKg") : -1; int rs = -1;
        for (int x = 0x28; t && x <= 0x48 && rs < 0; x += 8) if (get<uintptr_t>(t + x) == sRow) rs = x;   // RowStruct, then RowMap: 24 bytes an element
        const uintptr_t el = rs < 0 || oKg < 0 ? 0 : get<uintptr_t>(t + rs + 8);
        for (int i = 0, n = el ? get<int>(t + rs + 16) : 0; i < n && i < 100000; i++)
            if (const uintptr_t row = get<uintptr_t>(el + 24ull * i + 8)) { const float v = get<float>(row + oKg); kg[get<uint64_t>(el + 24ull * i)] = v > 0 && v < 1e5f ? v : kNoWeight; }
        MT_LOG("storage boxes: %d items' weights read", (int)kg.size());
        it = kg.find(key);
    }
    return it == kg.end() ? kNoWeight : it->second;
}
struct Offs { int parts, partSlot, child, slot, floats, items, size; bool ok; };
static const Offs& offs() {
    static const Offs o = [] {
        const uintptr_t v = api->find_object("Class", "MTVehicle", "/Script/MotorTown"), a = api->find_object("Class", "MTVehicleAttachmentPartComponent", "/Script/MotorTown"),
                        p = api->find_object("ScriptStruct", "MTVehiclePart", "/Script/MotorTown");
        Offs o{};
        if (!v || !a || !p) return o;
        o = {off(v, "Net_Parts"), off(a, "Net_PartSlot"), off(a, "ChildActor"), off(p, "Slot"), off(p, "FloatValues"), off(p, "ItemInventory"), get<int>(p + L().struct_child_props + 8), false};
        o.ok = o.parts > 0 && o.partSlot > 0 && o.child > 0 && o.slot >= 0 && o.floats > 0 && o.items > 0 && o.size > 0;
        return o;
    }();
    return o;
}
static double scaleOf(uintptr_t part) {                    // as saved: the second of the part's FloatValues; 0 if it is not there
    const uintptr_t f = get<uintptr_t>(part + offs().floats);
    const double v = f && get<int>(part + offs().floats + 8) > 1 ? get<float>(f + 4) : 0;
    return v > 0.01 && v < 100 ? v : 0;
}
static int usedSlots(uintptr_t part) {                     // MTItemInventorySlot: Key 8, NumStack 4
    const uintptr_t s = get<uintptr_t>(part + offs().items); int used = 0;
    for (int i = 0, n = s ? get<int>(part + offs().items + 8) : 0; i < n && i < 1024; i++) if (get<int>(s + 12ull * i + 8) > 0) used = i + 1;
    return used;
}
static uint64_t nameFor(const wchar_t* s) {                // game thread
    static const uintptr_t cdo = api->find_object("KismetStringLibrary", "Default__KismetStringLibrary", "/Script/Engine"), fn = api->find_object("Function", "Conv_StringToName", "KismetStringLibrary");
    static const int in = fn ? off(fn, "InString") : -1, ret = fn ? off(fn, "ReturnValue") : -1;   // case matters
    if (!cdo || in < 0 || ret < 0) return 0;
    struct { const wchar_t* d; int n, max; } str{s, (int)wcslen(s) + 1, (int)wcslen(s) + 1};
    unsigned char p[0x40] = {0}; uint64_t out = 0;
    memcpy(p + in, &str, sizeof str);
    api->process_event(cdo, fn, p);
    memcpy(&out, p + ret, 8);
    return out;
}
// comp = a MTVehicleAttachmentPartComponent on veh. The box and everything in it, kg; -1: not a storage box. Game thread.
static double boxKg(uintptr_t veh, uintptr_t comp) {
    const Offs& o = offs();
    const uintptr_t child = o.ok ? get<uintptr_t>(comp + o.child) : 0;
    if (!child) return -1;
    const std::string cn = objName(classOf(child));        // the class is the item's name + _C
    const Box* b = boxOf(std::wstring(cn.begin(), cn.end() - (cn.size() > 2 ? 2 : 0)).c_str());
    if (!b) return -1;
    const uintptr_t d = get<uintptr_t>(veh + o.parts); const int slot = get<uint16_t>(comp + o.partSlot);
    for (int i = 0, n = d ? get<int>(veh + o.parts + 8) : 0; i < n && i < 1024; i++) {
        const uintptr_t p = d + (uintptr_t)o.size * i;
        if (get<uint16_t>(p + o.slot) != slot) continue;
        double kg = b->kg * volume(scaleOf(p));
        const uintptr_t s = get<uintptr_t>(p + o.items);
        for (int k = 0, m = s ? get<int>(p + o.items + 8) : 0; k < m && k < 1024; k++)
            if (const int num = get<int>(s + 12ull * k + 8); num > 0) kg += (double)num * itemKg(get<uint64_t>(s + 12ull * k));
        return kg;
    }
    return b->kg;                                          // on the vehicle, not in its parts list yet
}
// Any attachment, kg: a storage box with what is in it, else its item's MassKg by its size. s = its mesh's scale. Game thread.
static double attKg(uintptr_t veh, uintptr_t comp, const double s[3]) {
    const double box = boxKg(veh, comp);
    if (box >= 0) return box;
    const uintptr_t child = offs().ok ? get<uintptr_t>(comp + offs().child) : 0;
    if (!child) return 0;
    static std::map<std::string, uint64_t> keys;
    const std::string cn = objName(classOf(child));
    auto k = keys.find(cn);
    if (k == keys.end()) k = keys.emplace(cn, nameFor(std::wstring(cn.begin(), cn.end() - (cn.size() > 2 ? 2 : 0)).c_str())).first;
    return itemKg(k->second) * grown(s);
}
}  // namespace attbox
#endif
