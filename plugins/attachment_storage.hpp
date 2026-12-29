// Toolbox and cabinet attachments hold items (2026-12-25), part of Attachment Tweaks; included by attachment_cargo.hpp, inside its namespace.
//
// The user: "utility boxes have no purpose as attachments ... you could literally put items inside of them". The meshes are
// the game's own storage parts and Boater Town's cabinets; how much each holds is in attachment_box.hpp. Every part on a vehicle already carries an
// item list that is saved, sent to players and moved by the game (ServerMoveVehiclePartInventory asks only for that list);
// its length comes from the part's row, and all attachments share one row (DefaultAttachment, 0 slots). So:
//   1. exe+6203040 (a part is prepared, on spawn and on every change): the list gets our box's length.
//   2. exe+5c7d790 (use on a vehicle part): a part with slots opens the game's storage window, an attachment without opens
//      its placement window. A box now opens; with Shift held it is placed, as before.
//   3. The same function looks for the vehicle as the owner of the mesh; an attachment is an actor of its own, on the vehicle.
// Without the plugin the items stay in the save: a row without slots leaves the list alone.
// A box with items in it cannot be uninstalled in the placement window: the part goes, and its list with it.
// shortcut: a box in slots 21..100 put back by attachment_stash.hpp comes back empty; stash ItemInventory if that happens.

static int oStrings, oItems, oWUninstall, oNumSlots;
static uintptr_t (*ownerOfClass)(uintptr_t actor, uintptr_t cls);
static uintptr_t fEnable;

static int slotsOfPart(uintptr_t row, uintptr_t part) {    // any thread the game prepares parts on: reads only
    const int own = row ? get<int>(row + oNumSlots) : 0;
    const uintptr_t s = get<uintptr_t>(part + oStrings);
    if (own > 0 || get<uint16_t>(part + oSlot) < 217 || !s || get<int>(part + oStrings + 8) < 1) return own;
    const wchar_t* item = get<const wchar_t*>(s); const int n = get<int>(s + 8);
    const Box* b = item && n > 1 ? boxOf(item) : nullptr;
    return b ? attbox::slotsFor(*b, attbox::scaleOf(part), attbox::usedSlots(part)) : 0;
}
static uintptr_t partOf(uintptr_t veh, uint16_t slot) {
    const uintptr_t d = get<uintptr_t>(veh + oParts); const int n = get<int>(veh + oParts + 8);
    for (int i = 0; d && i < n && i < 1024; i++) if (get<uint16_t>(d + (uintptr_t)partSize * i + oSlot) == slot) return d + (uintptr_t)partSize * i;
    return 0;
}
// part = the game's interface pointer: +8 its component, +28h its slot
static bool opensStorage(uintptr_t row, uintptr_t part) {
    if (row && get<int>(row + oNumSlots) > 0) return true;
    const uintptr_t vt = get<uintptr_t>(part), comp = ((uintptr_t (*)(uintptr_t))get<uintptr_t>(vt + 8))(part);
    if (!comp || !api->is_a(classOf(comp), cAtt) || GetAsyncKeyState(VK_SHIFT) < 0) return false;
    const uintptr_t veh = outerOf(comp), p = veh && api->is_a(classOf(veh), cVeh) ? partOf(veh, ((uint16_t (*)(uintptr_t))get<uintptr_t>(vt + 0x28))(part)) : 0;
    const bool open = p && get<int>(p + oItems + 8) > 0;
    if (open) MT_LOG("%s: storage opened, %d slots", objName(classOf(veh)).c_str(), get<int>(p + oItems + 8));
    else MT_LOG("%s: storage not opened: part %s, item name %d, slots %d, the box should have %d", veh ? objName(classOf(veh)).c_str() : "no vehicle",
        p ? "found" : "missing", p ? get<int>(p + oStrings + 8) : 0, p ? get<int>(p + oItems + 8) : 0, p ? slotsOfPart(row, p) : 0);
    return open;
}
static uintptr_t vehicleOf(uintptr_t comp) {               // the vehicle a mesh belongs to, or the one its attachment sits on
    const uintptr_t owner = get<uintptr_t>(comp + 0xe0), v = owner ? ownerOfClass(owner, cVeh) : 0;
    return v && api->is_a(classOf(v), cVeh) ? v : 0;
}
static int itemsIn(uintptr_t veh, uintptr_t att) {
    const uintptr_t p = partOf(veh, get<uint16_t>(att + oPartSlot)), s = p ? get<uintptr_t>(p + oItems) : 0; int k = 0;
    for (int i = 0, n = s ? get<int>(p + oItems + 8) : 0; i < n && i < 1024; i++) k += get<int>(s + 12ull * i + 8) > 0;   // MTItemInventorySlot: Key 8, NumStack 4
    return k;
}
static const Box* boxOfActor(uintptr_t child) {
    const std::string cn = objName(classOf(child));
    return boxOf(std::wstring(cn.begin(), cn.end() - (cn.size() > 2 ? 2 : 0)).c_str());   // the class is the item's name + _C
}
static void guardUninstall(uintptr_t window, uintptr_t veh, uintptr_t att, bool box) {   // every frame the placement window is open
    if (!fEnable || oWUninstall < 0) return;
    static bool off_; static uintptr_t of;
    if (of != window) { of = window; off_ = false; }
    const bool full = box && itemsIn(veh, att) > 0;
    if (full == off_) return;
    off_ = full;
    if (const uintptr_t b = get<uintptr_t>(window + oWUninstall)) {
        unsigned char p[16] = {0}; p[off(fEnable, "bInIsEnabled")] = !full;
        api->process_event(b, fEnable, p);
        MT_LOG("storage box %s", full ? "has items in it: Uninstall is off" : "is empty: Uninstall is on");
    }
}

// The game refuses a vehicle ("Failed to load"), and changes to its parts, when a part's list is longer than 64: a cabinet
// wall has 82, a scaled box up to 200 (the user's Raton, 26 Dec 2026). Six copies of cmp count,40h; jle ok; lea rdx,L"InventoryCount":
// each jle becomes a jmp. The game's 32 KB limit on a part stays (200 slots are about 5 KB of it).
// shortcut: a server without this plugin still refuses these vehicles.
static bool liftSlotLimit() {
    static const struct { const char* sig; int jle; } at[] = {   // 0.7.21, exe+
        {"83 79 70 40 7E 09 48 8D 15 ? ? ? ? EB 88", 4}, {"83 79 60 40 7E 09 48 8D 15 ? ? ? ? EB 88", 4},   // 5c391b4, 5c393e4: a part, saved and sent
        {"4C 63 67 60 41 83 FC 40 7E 27 48 8D 15 ? ? ? ? 48 8D 4D F7", 8}, {"48 63 77 60 83 FE 40 7E 27 48 8D 15 ? ? ? ? 48 8D 4D B0", 7},   // 5cc67b7, 5cd2205
        {"48 63 47 60 83 F8 40 7E 26 48 8D 15 ? ? ? ? 48 8D 4D 07", 7}, {"4C 63 67 60 41 83 FC 40 7E 27 48 8D 15 ? ? ? ? 48 8D 4D C8", 8}};  // 61a2503, 61ab477
    uintptr_t j[6]; int n = 0;
    for (auto& a : at) {
        auto h = find_sig(a.sig);
        if (h.size() != 1) continue;
        const uintptr_t p = h[0] + a.jle, lea = p + 2;     // 48 8D 15 rel32
        if (!wcscmp((const wchar_t*)(lea + 7 + get<int>(lea + 3)), L"InventoryCount")) j[n++] = p;
    }
    if (n != 6) return false;
    const uint8_t jmp = 0xEB; int done = 0;
    for (uintptr_t p : j) done += api->patch_bytes(p, &jmp, 1) != 0;
    return done == 6;
}

static bool storageDetour() {
    if (!liftSlotLimit()) attbox::mostSlots = 64;
    MT_LOG("storage boxes: %s", attbox::mostSlots > 64 ? "the game's 64 slots a part lifted" : "the game's 64 slots a part NOT lifted: boxes stop at 64");
    const uintptr_t sPart = api->find_object("ScriptStruct", "MTVehiclePart", "/Script/MotorTown"), cWin = api->find_object("Class", "AttachmentPlacementWidget", "/Script/MotorTown");
    fEnable = api->find_object("Function", "SetIsEnabled", "Widget");
    oStrings = sPart ? off(sPart, "StringValues") : -1; oItems = sPart ? off(sPart, "ItemInventory") : -1;
    oWUninstall = cWin ? off(cWin, "UninstallButton") : -1;
    if (oStrings < 0 || oItems < 0 || oParts <= 0 || oSlot < 0 || partSize <= 0 || oPartSlot < 0) return false;
    if (!fEnable || off(fEnable, "bInIsEnabled") < 0 || oWUninstall < 0 || !attbox::offs().ok) return false;   // no guard, no storage
    // test rbx,rbx; je; mov edx,[rbx+NumSlots]; test edx,edx; jle; lea rcx,[r14+ItemInventory]; call SetNum
    auto size = find_sig("48 85 DB 74 13 8B 93 ? ? 00 00 85 D2 7E 09 49 8D 4E ? E8");
    // cmp [rax+NumSlots],0; jle placement; cmp byte [rip],0; mov rcx,[r14+UI class]
    auto use = find_sig("83 B8 ? ? 00 00 00 0F 8E ? ? 00 00 80 3D ? ? ? ? 00 49 8B 8E ? ? 00 00");
    // mov rdx,rax; call ownerOfClass; mov rdi,rax; test; je -- in the same function, before it; mov rcx,r15; movzx ebx,ax; call vehicleOf -- after it
    if (size.size() != 1 || use.size() != 1 || get<uint8_t>(size[0] + 18) != oItems || get<int>(size[0] + 7) != get<int>(use[0] + 2)) return false;
    const uintptr_t find = use[0] - 0x9f, call = use[0] + 0x82;
    if (get<uint8_t>(find) != 0xE8 || get<uint32_t>(call - 6) != 0x0fcf8b49 || get<uint8_t>(call) != 0xE8) return false;
    oNumSlots = get<int>(use[0] + 2);
    ownerOfClass = (uintptr_t (*)(uintptr_t, uintptr_t))(find + 5 + get<int>(find + 1));
    uint8_t* s = nullptr;                                  // by the exe, so a 5-byte jump reaches it
    const uintptr_t base = api->module_base();
    for (uintptr_t p = (base & ~(uintptr_t)0xFFFF) - 0x10000; !s && base - p < 0x70000000; p -= 0x10000) s = (uint8_t*)VirtualAlloc((void*)p, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!s) return false;
    uint8_t* p = s;
    auto put = [&](std::initializer_list<int> x) { for (int y : x) *p++ = (uint8_t)y; };
    auto put64 = [&](uintptr_t v) { memcpy(p, &v, 8); p += 8; };
    auto jumpTo = [&](uintptr_t to) { put({0xFF, 0x25, 0, 0, 0, 0}); put64(to); };
    // all three sit between calls of the game's own: the stack is aligned, its first 20h bytes are call space
    const uint8_t* s1 = p;
    put({0x48, 0x8B, 0xCB, 0x49, 0x8B, 0xD6, 0x48, 0xB8}); put64((uintptr_t)&slotsOfPart);   // mov rcx,rbx; mov rdx,r14
    put({0xFF, 0xD0, 0x8B, 0xD0, 0x85, 0xD2, 0x7E, 14});   // call rax; mov edx,eax; test edx,edx; jle +14
    jumpTo(size[0] + 15); jumpTo(size[0] + 24);
    const uint8_t* s2 = p;
    put({0x48, 0x8B, 0xC8, 0x48, 0x8B, 0xD3, 0x48, 0xB8}); put64((uintptr_t)&opensStorage);  // mov rcx,rax; mov rdx,rbx
    put({0xFF, 0xD0, 0x84, 0xC0, 0x74, 14});               // call rax; test al,al; je +14
    jumpTo(use[0] + 13); jumpTo(use[0] + 13 + get<int>(use[0] + 9));
    const uint8_t* s3 = p;
    jumpTo((uintptr_t)&vehicleOf);
    FlushInstructionCache(GetCurrentProcess(), s, p - s);
    auto patch = [](uintptr_t at, uint8_t op, const uint8_t* to, int len) {
        uint8_t j[16]; memset(j, 0x90, sizeof j); j[0] = op;
        const int32_t r = (int32_t)((intptr_t)to - (intptr_t)(at + 5)); memcpy(j + 1, &r, 4);
        return api->patch_bytes(at, j, len) != 0; };
    // the vehicle lookup first (same answer for the game's own parts), then opening, then the slots that make it happen
    return patch(call, 0xE8, s3, 5) && patch(use[0], 0xE9, s2, 13) && patch(size[0], 0xE9, s1, 15);
}
