// Roof rack attachments hold cargo, part of Attachment Tweaks (24 Dec 2026, the user: MoreAttachments' roof racks).
//
// A roof rack attachment is only a mesh. The game gives its own roof rack PARTS a cargo space in one function
// (exe+0x61b3c30 on 0.7.21): a MTVehicleCargoSpaceComponent on the vehicle's Mesh, registered, replicated, its scale the
// rack's size / 100 and its box 50 x 50 x 50, unlimited height. This does the same where a rack attachment sits, on the
// machine that runs the world; the component replicates by itself. Not added to Net_RoofRackParts: that list looks its
// sizes up in a vehicle part row, which an attachment does not have.
//
// A vehicle loaded from a save gets its attachments, its saved cargo space contents and then its cargo in one go
// (exe+0x5ce1a10), and cargo whose space is missing is dropped. So the space is also made at the start of the middle step
// (exe+0x618d7f0), before the cargo is put back.
//
// More Attachments' own racks (attachment_rack_list.inc) state theirs. Two racks are the game's own meshes, so the cargo area is the one of the game's part, in the mesh's frame. The mesh, not
// the attachment component, is what carries the scale set in the placement window (24 Dec: the component always reads 1).
//
// The rack needs a floor of its own (the user, same day: cargo went through a scaled rack). An attachment's mesh is query only: it
// can be aimed at, but nothing rests on it, and at normal size the vehicle's roof did the job. So an invisible box lies right
// under the cargo area, welded to the body by the engine (auto weld), solid for cargo only and 1 kg.
//
// Fuel tank attachments (the user, same day): each adds litres to the vehicle's tank. The game's "apply the parts"
// (exe+0x615f7d0, on every spawn and part change) sets the capacity in use to FuelTankCapacityInLiter + every part's
// FuelLiter; the attachments' litres are added right after it. Fuel is kept in litres, so a new tank starts empty.
// A tank needs room (the user, same day): the placement window's check (exe+0x5e78530) only wants a part to touch the
// vehicle. For a tank, points spread through it are tested too, and with more than [FuelTanks] MaxInside % of them in the
// vehicle or its attachments the spot is not allowed: red, Save greyed. Tanks already saved are left alone.
// A tank weighs where it sits (the user, same day): 0.2 kg a litre empty (the game's FuelTank_01: 100 L, 20 kg) and 0.8 kg a
// litre of the fuel in it, all tanks draining evenly. The game counts neither attachments nor fuel. Its mass and centre of mass
// (exe+0x61de980) take an extra mass and that mass x its distance from the base centre; ours is added there for the call.
// A storage box weighs too, with what is in it (attachment_box.hpp). Boats are left out: Arini's anchor.hpp weighs their attachments.
//
// A bus or taxi sign attachment makes the vehicle a bus or a taxi, without the licence part (the user, same day). The
// game's licence step (in exe+0x615e7b0, on every "apply the parts") looks the part in the licence slot up and hands it to
// "make it a taxi" and "make it a bus". With that slot empty and a sign on the vehicle, those get a stand-in part with a
// licence's key instead. Nothing is added to the vehicle's parts, so nothing of it is saved; taking the sign off undoes it.
// Placing or removing an attachment does not apply the parts, so the tick runs the step again when a vehicle's signs changed.
// Self-check: cl /DCARGO_RACKS_TEST /Tp plugins\attachment_cargo.hpp
#pragma once
#include <cmath>
#include <map>
#include <mutex>
#include <tuple>
#include "../include/mt_plugin.hpp"
#include "attachment_box.hpp"

namespace cargo {
using namespace mt;
using attbox::Box; using attbox::boxOf;

struct Rack { const char* cls; double at[3], size[3]; };   // cm, centre of the area
static const Rack kRacks[] = {   // the part row's CargoSpaceLocation and CargoSpaceSize
    {"Attachment_RoofrackBongo_01_C", {-14, 0, 281}, {284, 119, 150}},
    {"Attachment_RoofrackMuhan_01_C", {-99.66, 0, 256}, {182, 120, 100}},
#include "attachment_rack_list.inc"
};

struct Tank { const char* cls; double litres; };           // at scale 1; a scaled tank holds litres x its volume
static const Tank kTanks[] = {
    {"Attachment_FuelTank_01_C", 100},                     // the mesh of the game's part FuelTank_01, which holds 100
    {"Attachment_SR_Fuel_Tank_01_C", 40},                  // its box is 41 % of that one's
};
static double kgOf(double litres, double fuelShare) { return litres * (0.2 + 0.8 * (fuelShare < 0 ? 0 : fuelShare > 1 ? 1 : fuelShare)); }
static double litresOf(const Tank& t, const double s[3]) { return t.litres * std::fabs(s[0] * s[1] * s[2]); }

static double halton(int i, int base) {                    // point i of an even spread over 0..1
    double f = 1, v = 0;
    for (; i > 0; i /= base) { f /= base; v += f * (i % base); }
    return v;
}
static const int kPoints = 200;

struct Q { double x, y, z, w; };
struct T { Q q; double t[3], pad, s[3], pad2; };           // FTransform
static_assert(sizeof(T) == 96, "FTransform");
static void rot(const Q& q, const double v[3], double o[3]) {
    double tx = 2 * (q.y * v[2] - q.z * v[1]), ty = 2 * (q.z * v[0] - q.x * v[2]), tz = 2 * (q.x * v[1] - q.y * v[0]);
    o[0] = v[0] + q.w * tx + q.y * tz - q.z * ty;
    o[1] = v[1] + q.w * ty + q.z * tx - q.x * tz;
    o[2] = v[2] + q.w * tz + q.x * ty - q.y * tx;
}
static Q mul(const Q& a, const Q& b) {                     // b first, then a
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
// The rack's cargo area in the body's frame, from both world transforms.
static bool areaOn(const T& body, const T& rack, const Rack& r, T& out) {
    for (int i = 0; i < 3; i++) if (std::fabs(body.s[i]) < 1e-3 || std::fabs(rack.s[i]) < 1e-3) return false;
    Q inv{-body.q.x, -body.q.y, -body.q.z, body.q.w};
    double off[3], w[3], d[3], l[3];
    for (int i = 0; i < 3; i++) off[i] = r.at[i] * rack.s[i];
    rot(rack.q, off, w);
    for (int i = 0; i < 3; i++) d[i] = rack.t[i] + w[i] - body.t[i];
    rot(inv, d, l);
    out = {};
    out.q = mul(inv, rack.q);
    for (int i = 0; i < 3; i++) { out.t[i] = l[i] / body.s[i]; out.s[i] = r.size[i] / 100 * std::fabs(rack.s[i]) / body.s[i]; }
    return true;
}
// While a vehicle loads or is moved, its body can be in place before its parts are: the distance between the two is then
// kilometres, and a solid box put there blows the body's bounds up (Arini's aircraft, 29 Dec 2026: 11.4 km, 1 fps).
// shortcut: parts less than 30 m behind pass; read the part's place on the vehicle every time if that ever shows
static bool near_(const T& at, double most) { for (double v : at.t) if (!(std::fabs(v) < most)) return false; return true; }
// Where the mesh belongs: the body's place, the attachment's own place on the body, the mesh's place on the attachment.
static T putBack(const T& body, const T& onBody, const T& part, const T& mesh) {
    const Q inv{-part.q.x, -part.q.y, -part.q.z, part.q.w};
    double d[3], l[3], p[3], w[3];
    for (int i = 0; i < 3; i++) d[i] = mesh.t[i] - part.t[i];
    rot(inv, d, l); rot(onBody.q, l, p);
    for (int i = 0; i < 3; i++) p[i] += onBody.t[i];
    rot(body.q, p, w);
    T o = mesh;
    for (int i = 0; i < 3; i++) o.t[i] = body.t[i] + w[i];
    o.q = mul(body.q, mul(onBody.q, mul(inv, mesh.q)));
    return o;
}
// The floor box under a cargo area, in the body's frame: its top is the area's bottom.
static const double kFloor = 5;                            // half its thickness, cm
static T floorOf(const T& area) {
    const double down[3] = {0, 0, -(50 * area.s[2] + kFloor)};
    double d[3];
    rot(area.q, down, d);
    T f = area;
    for (int i = 0; i < 3; i++) { f.t[i] += d[i]; f.s[i] = 1; }
    return f;
}
enum Sign { NO_SIGN, BUS_SIGN, TAXI_SIGN };
static Sign signOf(const std::string& key) {               // an attachment's class name
    if (!key.compare(0, 19, "BusDestinationSign_")) return BUS_SIGN;    // the game's own
    return !key.compare(0, 24, "Attachment_TaxiRoofSign_") ? TAXI_SIGN : NO_SIGN;
}
#ifdef CARGO_RACKS_TEST
}
#include <cassert>
using namespace cargo;
int main() {
    assert(boxOf(L"Attachment_Inventory_01")->slots == 5 && boxOf(L"attachment_cabinetwall_01")->slots == 82 && boxOf(L"Attachment_Cabinet_01")->opens == 1 && !boxOf(L"Attachment_Inventory_0") && !boxOf(L"Attachment_Cabinet_01_C"));
    const Box& wall = *boxOf(L"Attachment_CabinetWall_01"); const Box& tool = *boxOf(L"Attachment_Inventory_01");
    assert(attbox::slotsFor(wall, 1, 0) == 82 && attbox::slotsFor(wall, 0, 0) == 82 && attbox::slotsFor(wall, 0.5, 0) == 10 && attbox::slotsFor(wall, 3, 0) == attbox::kMostSlots);
    assert(attbox::slotsFor(tool, 1, 0) == 5 && attbox::slotsFor(tool, 0.3, 0) == 1 && attbox::slotsFor(wall, 0.5, 40) == 40);   // items are never cut off
    assert(attbox::volume(0.5) == 0.125 && attbox::volume(0) == 1);
    const double half[3] = {0.5, 0.5, 0.5}, eight[3] = {8, 8, 8}, one[3] = {-1, 1, 1};
    assert(attbox::grown(half) == 0.125 && std::fabs(attbox::grown(eight) - 64) < 1e-9 && attbox::grown(one) == 1);
    for (auto& x : attbox::kBoxes) assert(x.slots >= 2 && x.slots <= attbox::kMostSlots && x.kg > 0 && x.opens >= 0 && x.opens <= 5);
    assert(boxOf(L"Attachment_Chest_02")->opens == 5 && boxOf(L"Attachment_Shelf_02")->slots == 32);
    const double h = std::sqrt(0.5);
    T body{{0, 0, h, h}, {1000, 2000, 300}, 0, {1, 1, 1}, 0};              // a car turned 90 degrees
    T rack = body; rack.t[2] += 150; rack.t[1] += 40;                     // 150 up, 40 ahead of it (its X is world Y)
    T o; assert(areaOn(body, rack, kRacks[1], o));
    assert(std::fabs(o.t[0] + 59.66) < 1e-6 && std::fabs(o.t[1]) < 1e-6 && std::fabs(o.t[2] - 406) < 1e-6);
    assert(std::fabs(o.q.w - 1) < 1e-9 && std::fabs(o.s[0] - 1.82) < 1e-9);
    rack.q = mul(rack.q, Q{0, 0, h, h}); rack.s[0] = rack.s[1] = rack.s[2] = 0.5;   // the rack turned on the car, half size
    assert(areaOn(body, rack, kRacks[0], o));
    assert(std::fabs(o.q.z - h) < 1e-9 && std::fabs(o.s[0] - 1.42) < 1e-9 && std::fabs(o.t[2] - 290.5) < 1e-6);
    T fl = floorOf(o);                                     // half size: the area's bottom is 290.5 - 37.5
    assert(std::fabs(fl.t[2] + kFloor - 253) < 1e-6 && std::fabs(fl.t[0] - o.t[0]) < 1e-6 && fl.s[2] == 1);
    T side = o; side.q = {h, 0, 0, h};                     // a rack on its side: the floor is beside it, not below
    fl = floorOf(side); assert(std::fabs(fl.t[2] - o.t[2]) < 1e-6 && std::fabs(std::fabs(fl.t[1] - o.t[1]) - 42.5) < 1e-6);
    {   // the body is at its place, the attachment and its mesh still 11 km away: the area comes out where it does with all three in place
        const T on{{0, h, 0, h}, {-20, 5, 150}, 0, {1, 1, 1}, 0}, inPart{{h, 0, 0, h}, {3, -7, 11}, 0, {0.5, 0.5, 0.5}, 0};
        auto over = [](const T& a, const T& b) { T r = b; double w[3]; rot(a.q, b.t, w); for (int i = 0; i < 3; i++) r.t[i] = a.t[i] + w[i]; r.q = mul(a.q, b.q); return r; };
        const T part = over(body, on), mesh = over(part, inPart), old{{0, 0, 0, 1}, {1.1e6, -5e4, 900}, 0, {1, 1, 1}, 0}, late = over(old, on), lateMesh = over(late, inPart);
        T right, wrong, back;
        assert(areaOn(body, mesh, kRacks[0], right) && near_(right, 3000) && areaOn(body, lateMesh, kRacks[0], wrong) && !near_(wrong, 3000));
        assert(areaOn(body, putBack(body, on, late, lateMesh), kRacks[0], back) && near_(back, 3000));
        for (int i = 0; i < 3; i++) assert(std::fabs(back.t[i] - right.t[i]) < 1e-6 && std::fabs(back.s[i] - right.s[i]) < 1e-9);
        assert(std::fabs(std::fabs(back.q.x * right.q.x + back.q.y * right.q.y + back.q.z * right.q.z + back.q.w * right.q.w) - 1) < 1e-9);
        T nan = right; nan.t[1] = NAN; assert(!near_(nan, 3000));
    }
    T flat = body; flat.s[1] = 0; assert(!areaOn(flat, rack, kRacks[0], o));
    const double twice[3] = {2, 2, 2}, mirrored[3] = {-0.5, 1, 1};
    assert(litresOf(kTanks[0], twice) == 800 && litresOf(kTanks[1], mirrored) == 20);
    assert(kgOf(100, 0) == 20 && std::fabs(kgOf(100, 1) - 100) < 1e-9 && std::fabs(kgOf(425, 0.5) - 255) < 1e-9 && kgOf(100, 7) == kgOf(100, 1));
    int slab = 0, corner = 0;                              // a tank 10 % into a wall, and half into a corner each way
    for (int i = 1; i <= kPoints; i++) { slab += halton(i, 2) < 0.1; corner += halton(i, 2) < 0.5 && halton(i, 3) < 0.5 && halton(i, 5) < 0.5; }
    assert(std::abs(slab - 20) <= 2 && std::abs(corner - 25) <= 3);
    assert(signOf("BusDestinationSign_A_C") == BUS_SIGN && signOf("Attachment_TaxiRoofSign_02_C") == TAXI_SIGN);
    assert(signOf("Attachment_Vista_Bonnet_01") == NO_SIGN && signOf("BusDestination_C") == NO_SIGN && signOf("") == NO_SIGN);
    puts("ok"); return 0;
}
#else

struct Ref { uintptr_t o; int i; };
static Ref refOf(uintptr_t o) { return {o, o ? get<int>(o + L().obj_index, -1) : -1}; }
static bool alive(const Ref& r) { return r.o && r.i >= 0 && api->object(r.i) == r.o; }
struct Fitted { Ref rack, veh, space, floor; T at; };
static std::vector<Fitted> fitted;                         // game thread only
static std::mutex lock;
static std::vector<std::pair<Ref, const Rack*>> seen;      // under lock: filled by the scan, taken by the tick
static std::vector<Ref> seenSigns, seenAll;                // the same, for bus and taxi signs, and for every attachment
static volatile LONG queued;

static uintptr_t cAtt, cVeh, cSpace, fAdd, fFinish, fAttach, fRepl, fWorld, fOnParent, fDestroy;
static int oRole, oMesh, oChild, oCargos, oExtent, oUnlimited, oSpaces, oAtts;
static void (*setExtent)(uintptr_t, const double*);        // UMTVehicleCargoSpaceComponent: Net_BoxExtent, the box, its rep notify

static bool worldOf(uintptr_t comp, T& t, uintptr_t fn = 0) {   // fn: fOnParent for its place on what it is attached to
    if (!fn) fn = fWorld;
    alignas(16) unsigned char p[0x80] = {0};
    api->process_event(comp, fn, p);
    memcpy(&t, p + off(fn, "ReturnValue"), sizeof t);
    double n = t.q.x * t.q.x + t.q.y * t.q.y + t.q.z * t.q.z + t.q.w * t.q.w;
    return n > 0.98 && n < 1.02;
}
// A component on the vehicle's body; `before` runs on it before the engine registers it.
template <class F> static uintptr_t addPart(uintptr_t veh, uintptr_t body, uintptr_t cls, const T& at, F before) {
    alignas(16) unsigned char p[0x140] = {0}, a[0x40] = {0}, f[0x140] = {0};
    memcpy(p + off(fAdd, "Class"), &cls, 8);
    p[off(fAdd, "bManualAttachment")] = 1;
    memcpy(p + off(fAdd, "RelativeTransform"), &at, sizeof at);
    p[off(fAdd, "bDeferredFinish")] = 1;
    api->process_event(veh, fAdd, p);
    uintptr_t c = 0;
    memcpy(&c, p + off(fAdd, "ReturnValue"), 8);
    if (!c) return 0;
    memcpy(a + off(fAttach, "Parent"), &body, 8);          // the three rules stay 0: KeepRelative
    api->process_event(c, fAttach, a);
    before(c);
    memcpy(f + off(fFinish, "Component"), &c, 8);
    f[off(fFinish, "bManualAttachment")] = 1;
    memcpy(f + off(fFinish, "RelativeTransform"), &at, sizeof at);
    api->process_event(veh, fFinish, f);
    return c;
}
static uintptr_t cBox, fExtent, fEnabled, fType, fAll, fOne, fMass, fOverlaps;   // 0: racks have no floor
static uintptr_t addFloor(uintptr_t veh, uintptr_t body, const T& area) {
    if (!cBox) return 0;
    return addPart(veh, body, cBox, floorOf(area), [&](uintptr_t c) {
        const uint8_t PHYSICS_ONLY = 2, VEHICLE = 6, CARGO = 16, BLOCK = 2;
        auto call = [&](uintptr_t fn, std::initializer_list<std::pair<const char*, uint8_t>> v) {
            alignas(16) unsigned char p[0x20] = {0};
            for (auto& [n, x] : v) p[off(fn, n)] = x;
            api->process_event(c, fn, p);
        };
        alignas(16) unsigned char e[0x20] = {0}, m[0x20] = {0};
        const double box[3] = {50 * area.s[0], 50 * area.s[1], kFloor};
        memcpy(e + off(fExtent, "InBoxExtent"), box, 24);
        api->process_event(c, fExtent, e);
        call(fEnabled, {{"NewType", PHYSICS_ONLY}});
        call(fType, {{"Channel", VEHICLE}});               // what cargo already collides with
        call(fAll, {{"NewResponse", 0}});
        call(fOne, {{"Channel", CARGO}, {"NewResponse", BLOCK}});
        call(fOverlaps, {{"bInGenerateOverlapEvents", 0}});
        const float kg = 1;
        memcpy(m + off(fMass, "MassInKg"), &kg, 4);
        m[off(fMass, "bOverrideMass")] = 1;
        api->process_event(c, fMass, m);
    });
}
static uintptr_t addSpace(uintptr_t veh, uintptr_t body, const T& at) {
    const uintptr_t c = addPart(veh, body, cSpace, at, [](uintptr_t) {});
    if (!c) return 0;
    unsigned char on[0x10] = {1};
    api->process_event(c, fRepl, on);
    alignas(16) const double box[4] = {50, 50, 50, 0};
    setExtent(c, box);
    const uint8_t yes = 1;
    wr(c + oUnlimited, &yes, 1);                           // shortcut: not marked dirty for replication; add if a guest sees a low ceiling
    return c;
}
static void drop(Fitted& f) {
    for (const Ref& r : {f.space, f.floor}) {
        if (!alive(r)) continue;
        unsigned char p[0x10] = {0};
        memcpy(p, &r.o, 8);                                // K2_DestroyComponent(Object): the caller itself
        api->process_event(r.o, fDestroy, p);
    }
}
static bool listed(uintptr_t veh, uintptr_t c) {
    uintptr_t d = get<uintptr_t>(veh + oSpaces); int n = get<int>(veh + oSpaces + 8);
    for (int i = 0; d && i < n && i < 64; i++) if (get<uintptr_t>(d + 8ull * i) == c) return true;
    return false;
}

static uintptr_t meshOf(uintptr_t actor) {                 // the attachment blueprint's own mesh component
    const int o = off(classOf(actor), "Mesh");
    return o >= 0 ? get<uintptr_t>(actor + o) : 0;
}
static const Rack* rackOf(uintptr_t comp) {
    uintptr_t child = get<uintptr_t>(comp + oChild);
    if (!child) return nullptr;
    std::string cn = objName(classOf(child));
    for (auto& r : kRacks) if (cn == r.cls) return &r;
    return nullptr;
}
static double savedScale(uintptr_t veh, uintptr_t comp);
static void fit(const Ref& r, const Rack* kind, bool loading = false) {          // game thread: the rack gets its space, or a new one where it was moved to
    if (!alive(r)) return;
    uintptr_t veh = outerOf(r.o);
    if (!veh || !api->is_a(classOf(veh), cVeh) || get<uint8_t>(veh + oRole) != 3) return;   // ROLE_Authority
    uintptr_t body = get<uintptr_t>(veh + oMesh);
    const uintptr_t child = get<uintptr_t>(r.o + oChild), mesh = child ? meshOf(child) : 0;
    T tb, tr, at;
    if (!body || !mesh || !worldOf(body, tb) || !worldOf(mesh, tr)) return;
    const double saved = loading ? savedScale(veh, r.o) : 0;   // while loading, the scale may not have reached the mesh yet
    if (saved > 0) tr.s[0] = tr.s[1] = tr.s[2] = saved;
    if (!areaOn(tb, tr, *kind, at)) return;
    const double most = isBoatVehicle(veh) ? 30000 : 3000;   // cm
    if (!near_(at, most)) {                                // the next look, 1.5 s on, finds it in place; a loading vehicle's cargo cannot wait
        T tc, on;
        const bool back = loading && fOnParent && worldOf(r.o, tc) && worldOf(r.o, on, fOnParent) && areaOn(tb, putBack(tb, on, tc, tr), *kind, at) && near_(at, most);
        static int said;
        if (said++ < 20) MT_LOG("%s on %s: the vehicle is in place before the rack is: %s", kind->cls, objName(classOf(veh)).c_str(), back ? "its place on the vehicle is used" : loading ? "NO cargo space, its cargo is lost" : "looked at again later");
        if (!back) return;
    }
    Fitted* have = nullptr;
    for (auto& f : fitted) if (f.rack.o == r.o && f.rack.i == r.i && alive(f.space)) have = &f;
    if (have) {
        double moved = 0;
        for (int i = 0; i < 3; i++) moved += std::fabs(have->at.t[i] - at.t[i]) + 100 * std::fabs(have->at.s[i] - at.s[i]);
        double same = std::fabs(have->at.q.x * at.q.x + have->at.q.y * at.q.y + have->at.q.z * at.q.z + have->at.q.w * at.q.w);
        if ((moved < 2 && same > 0.9999) || get<int>(have->space.o + oCargos + 8) > 0) return;   // loaded: it stays until it is empty
        drop(*have);
    }
    uintptr_t c = addSpace(veh, body, at);
    if (!c) { MT_LOG("%s: the game made no cargo space", objName(classOf(veh)).c_str()); return; }
    const uintptr_t under = addFloor(veh, body, at);
    Fitted f{r, refOf(veh), refOf(c), refOf(under), at};
    if (have) *have = f; else fitted.push_back(f);
    MT_LOG("%s on %s: cargo space at %.0f %.0f %.0f, %.0f x %.0f x %.0f cm, %s the vehicle's list (%d spaces), %s", kind->cls, objName(classOf(veh)).c_str(),
           at.t[0], at.t[1], at.t[2], at.s[0] * 100, at.s[1] * 100, at.s[2] * 100, listed(veh, c) ? "in" : "NOT IN", get<int>(veh + oSpaces + 8), under ? "solid floor" : "NO FLOOR");
}

static void checkLitres();
static void checkWeight(const std::vector<Ref>&);
static void checkSigns(const std::vector<Ref>&);
static void tick(void*) {
    InterlockedExchange(&queued, 0);
    std::vector<std::pair<Ref, const Rack*>> now;
    std::vector<Ref> signs, boxes;
    { std::lock_guard<std::mutex> g(lock); now.swap(seen); signs.swap(seenSigns); boxes.swap(seenAll); }
    for (size_t i = 0; i < fitted.size();) {               // the rack or the car is gone
        Fitted& f = fitted[i];
        if (alive(f.rack) && alive(f.veh) && alive(f.space)) { i++; continue; }
        if (alive(f.veh)) {
            if (alive(f.space)) MT_LOG("rack taken off: its cargo space goes (%d cargo on it)", get<int>(f.space.o + oCargos + 8));
            drop(f);
        }
        fitted.erase(fitted.begin() + i);
    }
    for (auto& [r, kind] : now) fit(r, kind);
    checkLitres();
    checkWeight(boxes);
    checkSigns(signs);
}

// The game's "put the saved contents back into the cargo spaces": the vehicle, its saved spaces {index, type, volume}.
static void (*restoreSpaces)(uintptr_t, uintptr_t);
static void onRestore(uintptr_t veh, uintptr_t saved) {
    uintptr_t d = get<uintptr_t>(veh + oAtts); int n = get<int>(veh + oAtts + 8), had = get<int>(veh + oSpaces + 8);
    for (int i = 0; d && i < n && i < 1024; i++) {
        uintptr_t c = get<uintptr_t>(d + 8ull * i);
        const Rack* k = c && api->is_a(classOf(c), cAtt) ? rackOf(c) : nullptr;
        if (k) fit(refOf(c), k, true);
    }
    int want = get<int>(saved + 8), have = get<int>(veh + oSpaces + 8);
    if (have > had || want > have) MT_LOG("%s loaded: %d cargo spaces saved, %d there (%d from racks)%s", objName(classOf(veh)).c_str(), want, have, have - had,
                                          want > have ? " -- cargo of the missing ones is lost" : "");
    restoreSpaces(veh, saved);
}
// Sends a game function to ours; `original` still runs the game's. `head` bytes: whole instructions, none position dependent.
static bool hook(uintptr_t fn, size_t head, uintptr_t mine, uintptr_t& original) {
    auto* t = (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) return false;
    unsigned char jmp[14] = {0xFF, 0x25, 0, 0, 0, 0};
    const uintptr_t back = fn + head;
    memcpy(t, (void*)fn, head); memcpy(jmp + 6, &back, 8); memcpy(t + head, jmp, 14);
    original = (uintptr_t)t;
    memcpy(jmp + 6, &mine, 8);
    return api->patch_bytes(fn, jmp, sizeof jmp) != 0;
}
static bool detour() {
    auto hits = find_sig("48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B 1A 48 8B F9 48 63 42 08 48 8D 14 40 48 8D 34 93 48 3B DE 74 33 48 63 03 85 C0 78 23 3B 87");
    if (hits.size() != 1 || get<int>(hits[0] + 47) != oSpaces + 8) return false;   // cmp eax, [rdi + CargoSpaces.Num]
    return hook(hits[0], 15, (uintptr_t)&onRestore, (uintptr_t&)restoreSpaces);   // its first four instructions
}

// The game's "apply the parts to the vehicle".
static void (*applyParts)(uintptr_t);
static int oCap;                                           // the capacity in use, after FuelTankCapacityInLiter; not a reflected field
static const Tank* tankOf(uintptr_t actor) {
    std::string cn = objName(classOf(actor));
    for (auto& k : kTanks) if (cn == k.cls) return &k;
    return nullptr;
}
// The scale as saved: the second of the part's FloatValues (seen: {0, 1} on unscaled parts); 0 if it is not there.
static int oParts, oPartSlot, oSlot, oFloats, partSize;
static double savedScale(uintptr_t veh, uintptr_t comp) {
    if (oParts < 0 || oPartSlot < 0 || oSlot < 0 || oFloats < 0 || partSize <= 0) return 0;
    const uintptr_t d = get<uintptr_t>(veh + oParts); const int n = get<int>(veh + oParts + 8), slot = get<uint16_t>(comp + oPartSlot);
    for (int i = 0; d && i < n && i < 1024; i++) {
        const uintptr_t e = d + (uintptr_t)partSize * i, f = get<uintptr_t>(e + oFloats);
        if (get<uint16_t>(e + oSlot) != slot) continue;
        const double v = f && get<int>(e + oFloats + 8) > 1 ? get<float>(f + 4) : 0;
        return v > 0.01 && v < 100 ? v : 0;
    }
    return 0;
}
static double tankLitres(uintptr_t veh, bool applying, int& tanks, std::string& how) {
    const uintptr_t d = get<uintptr_t>(veh + oAtts); const int n = get<int>(veh + oAtts + 8);
    double add = 0;
    for (int i = 0; d && i < n && i < 1024; i++) {
        const uintptr_t c = get<uintptr_t>(d + 8ull * i), child = c && api->is_a(classOf(c), cAtt) ? get<uintptr_t>(c + oChild) : 0;
        const Tank* k = child ? tankOf(child) : nullptr;
        const uintptr_t mesh = k ? meshOf(child) : 0;
        T t;
        if (!mesh || !worldOf(mesh, t)) continue;
        const double saved = savedScale(veh, c), one[3] = {saved, saved, saved};
        add += applying && saved > 0 ? litresOf(*k, one) : litresOf(*k, t.s); tanks++;
        char b[64]; sprintf_s(b, " [scale seen %.2f, saved %.2f]", t.s[0], saved); how += b;
    }
    return add;
}
struct Fuelled { Ref veh; float own; ULONGLONG when; };                    // the vehicle's own litres, as the game last set them
static std::vector<Fuelled> fuelled;                       // game thread only
static void setLitres(uintptr_t veh, float own, bool applying) {
    int tanks = 0; std::string how;
    const double add = tankLitres(veh, applying, tanks, how);
    const float cap = own + (float)add;
    if (std::fabs(get<float>(veh + oCap) - cap) < 0.5f) return;
    wr(veh + oCap, &cap, 4);
    MT_LOG("%s: %d fuel tank attachments, %.0f + %.0f = %.0f litres%s%s", objName(classOf(veh)).c_str(), tanks, own, add, cap, how.c_str(), applying ? "" : ", corrected");
}
static void onApply(uintptr_t veh) {
    applyParts(veh);
    if (get<uint8_t>(veh + oRole) != 3) return;            // shortcut: a guest's gauge ends at the vehicle's own tank; drop this line once servers are tested
    for (size_t i = 0; i < fuelled.size();) if (fuelled[i].veh.o == veh || !alive(fuelled[i].veh)) fuelled.erase(fuelled.begin() + i); else i++;
    int tanks = 0; std::string how;
    tankLitres(veh, true, tanks, how);
    if (!tanks) return;
    const float own = get<float>(veh + oCap);
    fuelled.push_back({refOf(veh), own, GetTickCount64()});
    setLitres(veh, own, true);
}
// What is seen decides: the scale can reach the mesh after the parts are applied.
static void checkLitres() { for (auto& f : fuelled) if (alive(f.veh)) setLitres(f.veh.o, f.own, false); }
static bool fuelDetour() {
    auto cap = find_sig("8B 83 ? ? 00 00 89 83 ? ? 00 00 48 8B 8B ? ? 00 00 48 63 83 ? ? 00 00 48 6B D0 78 48 03 D1 48 3B CA 74 2A 48 8B 41 68");
    auto fn = find_sig("48 89 5C 24 20 55 56 57 41 56 41 57 48 8D AC 24 70 FE FF FF 48 81 EC 90 02 00 00 48 8B 05 ? ? ? ? 48 33 C4 48 89 85 60 01 00 00 B2 02");
    if (cap.size() != 1 || fn.size() != 1 || cap[0] - fn[0] > 0x1000 || get<int>(cap[0] + 2) != off(cVeh, "FuelTankCapacityInLiter")) return false;
    oCap = get<int>(cap[0] + 8);
    const uintptr_t sPart = api->find_object("ScriptStruct", "MTVehiclePart", "/Script/MotorTown");
    oParts = off(cVeh, "Net_Parts"); oPartSlot = off(cAtt, "Net_PartSlot");
    oSlot = sPart ? off(sPart, "Slot") : -1; oFloats = sPart ? off(sPart, "FloatValues") : -1;
    partSize = sPart ? get<int>(sPart + L().struct_child_props + 8) : 0;
    return hook(fn[0], 20, (uintptr_t)&onApply, (uintptr_t&)applyParts);           // its first seven instructions
}

// ---- a box holds items ----
#include "attachment_storage.hpp"

// ---- a tank needs room, and a box needs room to open ----
static uintptr_t fOverlap, fBounds, sysCDO, cMeshes;
static int oWAtt, oWVeh, oWBad;                            // the placement window: the part, the vehicle, "not allowed here"

// % of the tank inside the vehicle's or another attachment's collision; -1: could not be measured.
// side 1..4: the space in front of that upright face instead (kOpen deep), for a lid or door.
static const double kOpen = 35;                            // cm: a cabinet door is that wide
static double insideOf(uintptr_t tank, uintptr_t mesh, uintptr_t veh, int side = 0) {
    T t;
    alignas(16) unsigned char b[0x40] = {0};
    if (!worldOf(mesh, t)) return -1;
    api->process_event(mesh, fBounds, b);
    double lo[3], hi[3];
    memcpy(lo, b + off(fBounds, "Min"), 24); memcpy(hi, b + off(fBounds, "Max"), 24);
    if (hi[0] <= lo[0]) return -1;
    if (side) {
        const int a = (side - 1) / 2; const double deep = kOpen / (std::fabs(t.s[a]) > 0.01 ? std::fabs(t.s[a]) : 0.01);
        if (side % 2) { lo[a] = hi[a]; hi[a] += deep; } else { hi[a] = lo[a]; lo[a] -= deep; }
    }
    static uint8_t types[24];                              // every object type: vehicles have their own
    for (int i = 0; i < 24; i++) types[i] = (uint8_t)i;
    struct Arr { const void* d; int n, max; } all{types, 24, 24}, skip{&tank, 1, 1};
    alignas(16) static unsigned char p[0x100];             // kept: the engine empties and reuses the result array in it
    memcpy(p + off(fOverlap, "WorldContextObject"), &veh, 8);
    memcpy(p + off(fOverlap, "ObjectTypes"), &all, 16);
    memcpy(p + off(fOverlap, "ComponentClassFilter"), &cMeshes, 8);   // meshes only: cargo areas and triggers are not in the way
    memcpy(p + off(fOverlap, "ActorsToIgnore"), &skip, 16);
    const float radius = 0.5f;
    memcpy(p + off(fOverlap, "SphereRadius"), &radius, 4);
    const uintptr_t atts = get<uintptr_t>(veh + oAtts); const int n = get<int>(veh + oAtts + 8);
    int in = 0;
    for (int i = 1; i <= kPoints; i++) {
        const double u[3] = {halton(i, 2), halton(i, 3), halton(i, 5)};
        double l[3], w[3];
        for (int k = 0; k < 3; k++) l[k] = (lo[k] + u[k] * (hi[k] - lo[k])) * t.s[k];
        rot(t.q, l, w);
        for (int k = 0; k < 3; k++) w[k] += t.t[k];
        memcpy(p + off(fOverlap, "SpherePos"), w, 24);
        api->process_event(sysCDO, fOverlap, p);
        const uintptr_t hits = (uintptr_t)p + off(fOverlap, "OutComponents"), hd = get<uintptr_t>(hits); const int hn = get<int>(hits + 8);
        bool hit = false;
        for (int h = 0; hd && h < hn && h < 64 && !hit; h++) {
            const uintptr_t c = get<uintptr_t>(hd + 8ull * h), who = c ? outerOf(c) : 0;
            hit = who == veh;
            for (int a = 0; who && atts && a < n && a < 1024 && !hit; a++) { const uintptr_t ac = get<uintptr_t>(atts + 8ull * a); hit = ac && get<uintptr_t>(ac + oChild) == who; }
        }
        in += hit;
    }
    // shortcut: the points fill the mesh's box, not its outline; and "inside" is what the game's collision shapes say it is
    return 100.0 * in / kPoints;
}
static void onJudge(uintptr_t window) {                    // every frame the window is open, after the game's own verdict
    const uintptr_t part = get<uintptr_t>(window + oWAtt), veh = get<uintptr_t>(window + oWVeh), child = part && api->is_a(classOf(part), cAtt) ? get<uintptr_t>(part + oChild) : 0;
    if (!child || !veh || (guardUninstall(window, veh, part, boxOfActor(child) != nullptr), get<uint8_t>(window + oWBad)) || (!tankOf(child) && !boxOfActor(child))) return;
    const uintptr_t mesh = meshOf(child);
    const Box* box = boxOfActor(child);
    static T last; static uintptr_t lastTank; static double inside, shut; static DWORD at; static int limit = 10, said = -1;
    if (!at || GetTickCount() - at > 2000) { at = GetTickCount() | 1; limit = iniInt(L"attachment_tweaks.ini", L"FuelTanks", L"MaxInside", 10); }
    T t;
    if (!mesh || !worldOf(mesh, t)) return;
    if (child != lastTank || memcmp(&t.q, &last.q, 32) || memcmp(t.t, last.t, 24) || memcmp(t.s, last.s, 24)) {
        if (child != lastTank) said = -1;
        inside = insideOf(child, mesh, veh); last = t; lastTank = child;
        shut = 0;
        if (box && box->opens) shut = insideOf(child, mesh, veh, box->opens);
        else if (box) { shut = 100; for (int s = 1; s <= 4 && shut > 25; s++) shut = (std::min)(shut, insideOf(child, mesh, veh, s)); }
    }
    const int bad = inside > limit || shut > 25;
    if (bad != said) { said = bad; MT_LOG("%s: %.1f %% inside, %d allowed, the side it opens to %.0f %% blocked: %s", box ? "storage box" : "fuel tank", inside, limit, shut, bad ? "no room (red)" : "fits"); }
    if (bad) { const uint8_t yes = 1; wr(window + oWBad, &yes, 1); }
}
// ---- a tank weighs ----
static void (*updateMass)(uintptr_t);                      // the game's: parts and people into the body's mass and centre of mass
static uintptr_t fCom;
static int oExtra, oExtraAt, oBody, oNudge, oFuel;
struct Weighed { Ref veh; double kg, at[3]; ULONGLONG when; };   // what the last calculation used
static std::vector<Weighed> weighed;                       // game thread only

// Every attachment's weight ([Weight] Attachments, percent; fuel tanks always count) and its centre, from the vehicle's centre of mass without any parts, in the body's frame.
static bool tankWeight(uintptr_t veh, double& kg, double at[3]) {
    kg = at[0] = at[1] = at[2] = 0;
    const uintptr_t d = get<uintptr_t>(veh + oAtts), body = get<uintptr_t>(veh + oBody); const int n = get<int>(veh + oAtts + 8);
    const float cap = get<float>(veh + oCap), fuel = get<float>(veh + oFuel);
    static double share = 1; static DWORD read;
    if (!read || GetTickCount() - read > 2000) { read = GetTickCount() | 1; share = (std::max)(0, (std::min)(1000, iniInt(L"attachment_tweaks.ini", L"Weight", L"Attachments", 100))) / 100.0; }
    T tb; bool based = false; double base[3] = {0};
    for (int i = 0; d && body && i < n && i < 1024; i++) {
        const uintptr_t c = get<uintptr_t>(d + 8ull * i), child = c && api->is_a(classOf(c), cAtt) ? get<uintptr_t>(c + oChild) : 0;
        const Tank* k = child ? tankOf(child) : nullptr;
        const uintptr_t mesh = child ? meshOf(child) : 0;
        T t;
        if (!mesh || !worldOf(mesh, t)) continue;
        if (!based) {
            if (!worldOf(body, tb)) return false;
            unsigned char p[0x40] = {0};                   // GetCenterOfMass(BoneName None): world, the nudge of the last calculation in it
            double com[3], nudge[3], v[3];
            api->process_event(body, fCom, p);
            memcpy(com, p + off(fCom, "ReturnValue"), 24);
            for (int a = 0; a < 3; a++) { v[a] = com[a] - tb.t[a]; nudge[a] = get<double>(body + oNudge + 8 * a); }
            rot({-tb.q.x, -tb.q.y, -tb.q.z, tb.q.w}, v, base);
            for (int a = 0; a < 3; a++) base[a] -= nudge[a];
            based = true;
        }
        unsigned char b[0x40] = {0};
        double lo[3], hi[3], mid[3], w[3], l[3];
        api->process_event(mesh, fBounds, b);
        memcpy(lo, b + off(fBounds, "Min"), 24); memcpy(hi, b + off(fBounds, "Max"), 24);
        for (int a = 0; a < 3; a++) mid[a] = (lo[a] + hi[a]) / 2 * t.s[a];
        rot(t.q, mid, w);
        for (int a = 0; a < 3; a++) w[a] += t.t[a] - tb.t[a];
        rot({-tb.q.x, -tb.q.y, -tb.q.z, tb.q.w}, w, l);
        const double m = k ? kgOf(litresOf(*k, t.s), cap > 1 ? fuel / cap : 0) : attbox::attKg(veh, c, t.s) * share;
        for (int a = 0; a < 3; a++) at[a] += m * (l[a] - base[a]);
        kg += m;
    }
    if (kg <= 0) return false;
    for (int a = 0; a < 3; a++) { at[a] /= kg; if (!(std::fabs(at[a]) < 3000)) return false; }   // 30 m off: the body is not in place yet
    return true;
}
static void onMass(uintptr_t veh) {
    double kg, at[3];
    if (get<uint8_t>(veh + oRole) != 3 || isBoatVehicle(veh) || !tankWeight(veh, kg, at)) {
        updateMass(veh);
        for (auto& w : weighed) if (w.veh.o == veh) w.kg = 0;
        return;
    }
    const float extra = get<float>(veh + oExtra), more = extra + (float)kg;
    double was[3], now[3];
    for (int a = 0; a < 3; a++) { was[a] = get<double>(veh + oExtraAt + 8 * a); now[a] = was[a] + kg * (at[a] - get<double>(veh + oExtraAt + 0x20 + 8 * a)); }
    wr(veh + oExtra, &more, 4); wr(veh + oExtraAt, now, 24);
    updateMass(veh);
    wr(veh + oExtra, &extra, 4); wr(veh + oExtraAt, was, 24);
    Weighed* e = nullptr;
    for (size_t i = 0; i < weighed.size();) if (!alive(weighed[i].veh)) weighed.erase(weighed.begin() + i); else i++;
    for (auto& w : weighed) if (w.veh.o == veh) e = &w;
    if (!e) { weighed.push_back({refOf(veh), -1000}); e = &weighed.back(); }
    if (std::fabs(e->kg - kg) > 20) MT_LOG("%s: attachments weigh %.0f kg (%.0f litres of fuel on board), %.0f %.0f %.0f cm from the vehicle's centre", objName(classOf(veh)).c_str(), kg, get<float>(veh + oFuel), at[0], at[1], at[2]);
    e->kg = kg; memcpy(e->at, at, 24); e->when = GetTickCount64();
}
static void checkWeight(const std::vector<Ref>& boxes) {   // fuel burnt or filled, items put in or taken out, or a part whose size or place arrived late
    if (!updateMass) return;
    static std::vector<Fuelled> boxed;                     // the vehicles with an attachment; `own` is not used
    for (size_t i = 0; i < boxed.size();) if (!alive(boxed[i].veh)) boxed.erase(boxed.begin() + i); else i++;
    for (const Ref& c : boxes) {
        const uintptr_t veh = alive(c) ? outerOf(c.o) : 0;
        bool known = !veh || !api->is_a(classOf(veh), cVeh) || get<uint8_t>(veh + oRole) != 3;
        for (auto& b : boxed) known |= b.veh.o == veh;
        if (!known) boxed.push_back({refOf(veh), 0, GetTickCount64()});
    }
    std::vector<Fuelled> all = fuelled;
    for (auto& b : boxed) { bool had = false; for (auto& f : fuelled) had |= f.veh.o == b.veh.o; if (!had) all.push_back(b); }
    for (auto& f : all) {
        double kg = 0, at[3];
        if (!alive(f.veh) || GetTickCount64() - f.when < 3000 || isBoatVehicle(f.veh.o)) continue;   // 3 s: not while the parts are being rebuilt
        const bool any = tankWeight(f.veh.o, kg, at);
        const Weighed* e = nullptr;
        for (auto& w : weighed) if (w.veh.o == f.veh.o && alive(w.veh)) e = &w;
        if (!any) { if (kg <= 0 && e && e->kg > 0) onMass(f.veh.o); continue; }   // the last one was taken off
        double moved = 0;
        for (int a = 0; e && a < 3; a++) moved += std::fabs(at[a] - e->at[a]);
        if (e && std::fabs(e->kg - kg) < 5 && moved < 5) continue;
        if (e && GetTickCount64() - e->when < 3000) continue;
        onMass(f.veh.o);
    }
}
static bool massDetour() {
    const uintptr_t cPrim = api->find_object("Class", "PrimitiveComponent", "/Script/Engine"), sBody = api->find_object("ScriptStruct", "BodyInstance", "/Script/Engine"),
                    sState = api->find_object("ScriptStruct", "MTVehicleState", "/Script/MotorTown");
    fCom = api->find_object("Function", "GetCenterOfMass", "PrimitiveComponent");
    if (!cPrim || !sBody || !sState || !fCom || !fBounds || !applyParts || off(fCom, "ReturnValue") < 0) return false;
    const int bi = off(cPrim, "BodyInstance"), nu = off(sBody, "COMNudge"), st = off(cVeh, "NetLC_VehicleState"), fu = off(sState, "Fuel");
    oBody = off(cVeh, "RootBody");
    if (bi < 0 || nu < 0 || st < 0 || fu < 0 || oBody < 0) return false;
    oNudge = bi + nu; oFuel = st + fu;
    auto fn = find_sig("40 55 57 48 8D 6C 24 A8 48 81 EC 58 01 00 00 48 8B 05 ? ? ? ? 48 33 C4 48 89 45 C0 80 B9 ? ? 00 00 00 48 8B F9 0F");
    auto ex = find_sig("0F 2F 87 ? ? 00 00 73 ? 48 8B 87 ? ? 00 00 0F 28 C6 F2 0F 59 87 ? ? 00 00");   // extra mass > 0: its offset x mass goes into the nudge
    if (fn.size() != 1 || ex.size() != 1 || ex[0] - fn[0] > 0x1000 || get<int>(ex[0] + 12) != oMesh) return false;
    oExtra = get<int>(ex[0] + 3); oExtraAt = get<int>(ex[0] + 23);
    return hook(fn[0], 15, (uintptr_t)&onMass, (uintptr_t&)updateMass);
}
static bool roomDetour() {
    const uintptr_t cWin = api->find_object("Class", "AttachmentPlacementWidget", "/Script/MotorTown");
    fOverlap = api->find_object("Function", "SphereOverlapComponents", "KismetSystemLibrary");
    fBounds = api->find_object("Function", "GetLocalBounds", "StaticMeshComponent");
    sysCDO = api->find_object("KismetSystemLibrary", "Default__KismetSystemLibrary", "/Script/Engine");
    cMeshes = api->find_object("Class", "MeshComponent", "/Script/Engine");
    if (!cWin || !fOverlap || !fBounds || !sysCDO || !cMeshes) return false;
    oWAtt = off(cWin, "Attachment"); oWVeh = off(cWin, "Vehicle");
    for (auto n : {"WorldContextObject", "SpherePos", "SphereRadius", "ObjectTypes", "ComponentClassFilter", "ActorsToIgnore", "OutComponents"}) if (off(fOverlap, n) < 0) return false;
    // cmp byte [rsi+bad],0; mov r12,[rsp+..]; je; the loops over the parts are done, the colour and the Save button come next
    auto m = find_sig("80 BE ? ? 00 00 00 4C 8B A4 24 ? ? 00 00 74 37 48 8B CE E8 ? ? ? ? 48 85 C0 74 3B");
    if (m.size() != 1 || oWAtt < 0 || oWVeh < 0 || off(fBounds, "Min") < 0 || off(fBounds, "Max") < 0) return false;
    oWBad = get<int>(m[0] + 2);
    auto* t = (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) return false;
    // sub rsp,20h; mov rcx,rsi; mov rax,onJudge; call rax; add rsp,20h; the 15 bytes replaced; jmp back
    unsigned char call[] = {0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xCE, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20};
    unsigned char jmp[14] = {0xFF, 0x25, 0, 0, 0, 0};
    const uintptr_t mine = (uintptr_t)&onJudge, back = m[0] + 15, stub = (uintptr_t)t;
    memcpy(call + 9, &mine, 8);
    memcpy(t, call, sizeof call); memcpy(t + sizeof call, (void*)m[0], 15);
    memcpy(jmp + 6, &back, 8); memcpy(t + sizeof call + 15, jmp, 14);
    memcpy(jmp + 6, &stub, 8);
    return api->patch_bytes(m[0], jmp, sizeof jmp) != 0;
}

// ---- a bus or taxi sign is a licence ----
static uintptr_t (*findPart)(uintptr_t veh, int slot);     // the part in a slot, or an empty one
static void (*applyTaxi)(uintptr_t veh, uintptr_t part);
static void (*applyBus)(uintptr_t veh, uintptr_t part);
static void (*menuAdd)(uintptr_t list, const unsigned char* id);     // the vehicle's Tab menu, a list of EMTVehicleExControl: add once / remove
static void (*menuDrop)(uintptr_t list, const unsigned char* id);
static int oKey, oMenu, oTaxi, oBus;
static uint64_t busKey, taxiKey;                           // FNames of the licences standing in; the bike's taxi licence has no roof sign of its own
using attbox::nameFor;
static const int PLAIN_BIT = 1 << 7;                       // a sign that is decoration only: still watched, it can become a license again
static int signsOn(uintptr_t veh) {                        // bit 1 << Sign for each kind on the vehicle; in the parts list every attachment is "DefaultAttachment"
    int bits = 0;
    const uintptr_t d = get<uintptr_t>(veh + oAtts); const int n = get<int>(veh + oAtts + 8);
    for (int i = 0; d && i < n && i < 1024; i++) {
        const uintptr_t c = get<uintptr_t>(d + 8ull * i), child = c && api->is_a(classOf(c), cAtt) ? get<uintptr_t>(c + oChild) : 0;
        if (const Sign k = child ? signOf(objName(classOf(child))) : NO_SIGN) bits |= k == BUS_SIGN && signs::plainOn(veh, c) ? PLAIN_BIT : 1 << k;
    }
    return bits;
}
static std::vector<std::pair<Ref, int>> signed_;           // game thread only: vehicles whose licences stand on signs, and which
static void onLicences(uintptr_t veh) {                    // in place of the game's two steps, taxi then bus
    const uintptr_t taxi = findPart(veh, 0xb2), bus = findPart(veh, 0xb3);
    const int signs = signsOn(veh);
    for (size_t i = 0; i < signed_.size();) if (signed_[i].first.o == veh || !alive(signed_[i].first)) signed_.erase(signed_.begin() + i); else i++;
    if (signs) signed_.push_back({refOf(veh), signs});
    alignas(16) unsigned char stand[0x100] = {0};
    auto give = [&](Sign sign, uintptr_t part, uint64_t& key, const wchar_t* licence, uint16_t slot, void (*apply)(uintptr_t, uintptr_t), const char* what) {
        if (!(signs & 1 << sign) || get<uint64_t>(part + oKey)) { apply(veh, part); return; }
        if (!key) key = nameFor(licence);
        memset(stand, 0, sizeof stand); memcpy(stand + oKey, &key, 8); memcpy(stand + oSlot, &slot, 2);
        apply(veh, key ? (uintptr_t)stand : part);
        MT_LOG("%s has a %s sign: it is a %s now", objName(classOf(veh)).c_str(), what, what);
    };
    give(TAXI_SIGN, taxi, taxiKey, L"TaxiLicense_Bike", 0xb2, applyTaxi, "taxi");
    give(BUS_SIGN, bus, busKey, L"BusLicense0", 0xb3, applyBus, "bus");
    // the game fills the menu once, at spawn, seconds before the attachments are there
    for (auto [at, id] : {std::pair{oTaxi, (unsigned char)13}, {oBus, (unsigned char)16}}) (get<uintptr_t>(veh + at) ? menuAdd : menuDrop)(veh + oMenu, &id);
}
static void checkSigns(const std::vector<Ref>& comps) {    // a sign put on or taken off since the licences were last applied
    if (!findPart) return;
    std::vector<uintptr_t> again;
    for (auto& [v, had] : signed_) if (alive(v) && signsOn(v.o) != had) again.push_back(v.o);
    for (const Ref& c : comps) {
        const uintptr_t veh = alive(c) ? outerOf(c.o) : 0;
        if (!veh || !api->is_a(classOf(veh), cVeh) || !signsOn(veh)) continue;
        bool known = false;
        for (auto& [v, had] : signed_) known |= v.o == veh && alive(v);
        for (uintptr_t v : again) known |= v == veh;
        if (!known) again.push_back(veh);
    }
    for (uintptr_t v : again) { MT_LOG("%s: its bus and taxi signs changed", objName(classOf(v)).c_str()); onLicences(v); }
}
static bool signDetour() {
    const uintptr_t sPart = api->find_object("ScriptStruct", "MTVehiclePart", "/Script/MotorTown");
    oKey = sPart ? off(sPart, "Key") : -1;
    if (oKey < 0 || oParts <= 0 || oSlot < 0 || partSize <= 0 || partSize > 0x100) return false;
    oMenu = off(cVeh, "ExControls"); oTaxi = off(cVeh, "TaxiComponent"); oBus = off(cVeh, "Net_BusComponent");
    auto a = find_sig("48 8D 9F ? ? 00 00 C6 44 24 30 01 48 8B CB 48 8D 54 24 30 E8 ? ? ? ? 48 8D 54 24 30 C6 44 24 30 11");   // Info, then Company, go into the menu
    auto r = find_sig("48 8D 54 24 20 C6 44 24 20 0D 48 8B CF E8 ? ? ? ? 48 83 BB");                                               // no taxi component: Taxi leaves it
    if (oMenu <= 0 || oTaxi <= 0 || oBus <= 0 || a.size() != 1 || r.size() != 1 || get<int>(a[0] + 3) != oMenu) return false;
    menuAdd = (void (*)(uintptr_t, const unsigned char*))(a[0] + 25 + get<int>(a[0] + 21));
    menuDrop = (void (*)(uintptr_t, const unsigned char*))(r[0] + 18 + get<int>(r[0] + 14));
    // mov edx,TaxiLicense; ..; call findPart; mov rdx,rax; mov rcx,rdi; call applyTaxi; mov edx,BusLicense; ..the same
    auto m = find_sig("BA B2 00 00 00 F3 0F 11 87 ? ? 00 00 48 8B CF E8 ? ? ? ? 48 8B D0 48 8B CF E8 ? ? ? ? BA B3 00 00 00 48 8B CF E8 ? ? ? ? 48 8B D0 48 8B CF E8");
    if (m.size() != 1) return false;
    auto called = [&](int at) { return m[0] + at + 5 + get<int>(m[0] + at + 1); };
    if (called(16) != called(40)) return false;
    findPart = (uintptr_t (*)(uintptr_t, int))called(16); applyTaxi = (void (*)(uintptr_t, uintptr_t))called(27); applyBus = (void (*)(uintptr_t, uintptr_t))called(51);
    // the 40 bytes from the first call to the end of the last: mov rcx,rdi; mov rax,onLicences; call rax; jmp to their end
    unsigned char c[40]; memset(c, 0x90, sizeof c);
    const unsigned char code[] = {0x48, 0x8B, 0xCF, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0, 0xEB, 40 - 17};
    const uintptr_t mine = (uintptr_t)&onLicences;
    memcpy(c, code, sizeof code); memcpy(c + 5, &mine, 8);
    return api->patch_bytes(m[0] + 16, c, sizeof c) != 0;
}

static DWORD WINAPI run(LPVOID) {
    if (!api->wait_engine(INFINITE)) return 0;
    cAtt = api->find_object("Class", "MTVehicleAttachmentPartComponent", "/Script/MotorTown");
    cVeh = api->find_object("Class", "MTVehicle", "/Script/MotorTown");
    cSpace = api->find_object("Class", "MTVehicleCargoSpaceComponent", "/Script/MotorTown");
    fAdd = api->find_object("Function", "AddComponentByClass", "Actor");
    fFinish = api->find_object("Function", "FinishAddComponent", "Actor");
    fAttach = api->find_object("Function", "K2_AttachToComponent", "SceneComponent");
    fWorld = api->find_object("Function", "K2_GetComponentToWorld", "SceneComponent");
    fOnParent = api->find_object("Function", "GetRelativeTransform", "SceneComponent");
    if (fOnParent && off(fOnParent, "ReturnValue") < 0) fOnParent = 0;
    fRepl = api->find_object("Function", "SetIsReplicated", "ActorComponent");
    fDestroy = api->find_object("Function", "K2_DestroyComponent", "ActorComponent");
    if (!cAtt || !cVeh || !cSpace || !fAdd || !fFinish || !fAttach || !fWorld || !fRepl || !fDestroy) { MT_LOG("roof rack cargo FAILED: engine names not found -- racks hold nothing"); return 0; }
    oRole = off(cVeh, "Role"); oMesh = off(cVeh, "Mesh"); oSpaces = off(cVeh, "CargoSpaces"); oChild = off(cAtt, "ChildActor"); oAtts = off(cVeh, "AttachmentPartsComponents");
    oCargos = off(cSpace, "Net_Cargos"); oExtent = off(cSpace, "Net_BoxExtent"); oUnlimited = off(cSpace, "bUnlimitedHeight");
    auto fn = find_sig("48 89 5C 24 08 57 48 83 EC 40 48 8B D9 48 8B FA 48 8B 89 E0 00 00 00 E8 ? ? ? ? 84 C0 74 70 0F 10 07 48 8B 53 30");
    int ext = fn.size() == 1 ? get<int>(fn[0] + 0x33) : 0;  // movups [rbx+Net_BoxExtent]
    if (oRole < 0 || oMesh < 0 || oSpaces < 0 || oChild < 0 || oAtts < 0 || oCargos < 0 || oExtent < 0 || oUnlimited < 0 || ext != oExtent) {
        MT_LOG("roof rack cargo FAILED: this game version's cargo code is not the one known (%d matches, %x / %x) -- racks hold nothing", (int)fn.size(), ext, oExtent); return 0; }
    for (auto& [f, n] : {std::pair{fAdd, "Class"}, {fAdd, "bManualAttachment"}, {fAdd, "RelativeTransform"}, {fAdd, "bDeferredFinish"}, {fAdd, "ReturnValue"},
                         {fFinish, "Component"}, {fFinish, "bManualAttachment"}, {fFinish, "RelativeTransform"}, {fAttach, "Parent"}, {fWorld, "ReturnValue"}})
        if (off(f, n) < 0) { MT_LOG("roof rack cargo FAILED: %s has no %s -- racks hold nothing", objName(f).c_str(), n); return 0; }
    setExtent = (void (*)(uintptr_t, const double*))fn[0];
    cBox = api->find_object("Class", "BoxComponent", "/Script/Engine");
    for (auto& [f, cls, name, args] : std::initializer_list<std::tuple<uintptr_t*, const char*, const char*, std::vector<const char*>>>{
             {&fExtent, "BoxComponent", "SetBoxExtent", {"InBoxExtent"}}, {&fEnabled, "PrimitiveComponent", "SetCollisionEnabled", {"NewType"}},
             {&fType, "PrimitiveComponent", "SetCollisionObjectType", {"Channel"}}, {&fAll, "PrimitiveComponent", "SetCollisionResponseToAllChannels", {"NewResponse"}},
             {&fOne, "PrimitiveComponent", "SetCollisionResponseToChannel", {"Channel", "NewResponse"}},
             {&fOverlaps, "PrimitiveComponent", "SetGenerateOverlapEvents", {"bInGenerateOverlapEvents"}},
             {&fMass, "PrimitiveComponent", "SetMassOverrideInKg", {"MassInKg", "bOverrideMass"}}}) {
        *f = api->find_object("Function", name, cls);
        for (auto a : args) if (!*f || off(*f, a) < 0) { if (cBox) MT_LOG("racks have no solid floor: %s not found", name); cBox = 0; }
    }
    MT_LOG("roof rack cargo ready%s", detour() ? "" : ", but the game's load code was not recognised: cargo on a rack is lost on reload");
    MT_LOG("fuel tank attachments %s", fuelDetour() ? "ready" : "OFF: the game's tank code was not recognised");
    MT_LOG("toolbox and cabinet attachments hold items: %s", storageDetour() ? "on (use opens the box, Shift + use places it)" : "OFF: the game's storage code was not recognised");
    MT_LOG("fuel tanks and boxes need room: %s", roomDetour() ? "on ([FuelTanks] MaxInside, read live)" : "OFF: the placement check was not recognised");
    MT_LOG("attachments weigh: %s", massDetour() ? "on" : "OFF: the game's weight code was not recognised");
    MT_LOG("bus and taxi signs work as licences: %s", signDetour() ? "on" : "OFF: the game's licence code was not recognised");
    std::map<uintptr_t, bool> isAtt;                       // class -> a vehicle attachment component
    for (;; Sleep(1500)) {
        if (api->stopping()) return 0;
        if (!api->game_thread_ready()) continue;
        std::vector<std::pair<Ref, const Rack*>> f;
        std::vector<Ref> s, b;
        for (int i = 0, n = api->num_objects(); i < n; i++) {
            uintptr_t o = api->object(i), k = o ? classOf(o) : 0;
            if (!k) continue;
            auto it = isAtt.find(k);
            if (it == isAtt.end()) it = isAtt.emplace(k, api->is_a(k, cAtt) != 0).first;
            if (!it->second || isCDO(o)) continue;
            const uintptr_t child = get<uintptr_t>(o + oChild);
            if (child) b.push_back({o, i});                // every attachment weighs
            if (const Rack* k = rackOf(o)) f.push_back({{o, i}, k});
            else if (child && signOf(objName(classOf(child)))) s.push_back({o, i});
        }
        { std::lock_guard<std::mutex> g(lock); seen.swap(f); seenSigns.swap(s); seenAll.swap(b); }
        if (!InterlockedCompareExchange(&queued, 1, 0) && !api->run_on_game_thread(tick, nullptr)) InterlockedExchange(&queued, 0);
    }
}

static void start() {
    if (api->size < offsetof(MtApi, module_base) + sizeof(void*) || !api->patch_bytes || !api->module_base) { MT_LOG("roof rack cargo: loader too old -- racks hold nothing"); return; }
    CloseHandle(CreateThread(nullptr, 0, run, nullptr, 0, nullptr));
}
}  // namespace cargo
#endif
