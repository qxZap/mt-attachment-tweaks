// Your own text on a bus destination sign (2026-12-24, the user: "make those actually print your custom text").
// Included by attachment_tweaks.cpp. The game draws one route text per vehicle and shows it on every sign's screen
// slot (M_WidgetRender, parameter Texture). A sign with a text of its own gets the game's own screen widget drawn by a
// WidgetComponent, tiny and hidden inside the sign, and that picture on its screen. Empty text: the route again.
//
// Typed in the placement window, under COPY / PASTE, which carry it too. Kept like the lights: in more_attachments.ini,
// and on the car as one customisation entry named QXT<part slot>X<value>, for other players. The value is the text,
// UTF-8 in hex, after an N when this sign is no bus license ("BUS LICENSE: OFF", decoration only).
#ifndef ATTACHMENT_SIGNS_HPP
#define ATTACHMENT_SIGNS_HPP
#include <string>
#include <windows.h>
namespace signs {
static const size_t kMost = 40;                            // characters
static std::wstring clean(std::wstring t) {
    for (auto& c : t) if (c < 32) c = L' ';
    if (t.size() > kMost) t.resize(kMost);
    if (!t.empty() && t.back() >= 0xD800 && t.back() < 0xDC00) t.pop_back();   // half an emoji
    while (!t.empty() && t.back() == L' ') t.pop_back();
    return t;
}
static std::string hexOf(const std::wstring& t) {
    char u[kMost * 4 + 1]; std::string h;
    const int n = t.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, t.c_str(), (int)t.size(), u, sizeof u, nullptr, nullptr);
    for (int i = 0; i < n; i++) { char b[3]; sprintf_s(b, "%02X", (unsigned char)u[i]); h += b; }
    return h;
}
static std::wstring textFrom(const std::string& h) {       // from the car, so from anyone: anything odd is no text
    std::string u;
    if (h.size() % 2 || h.size() > kMost * 8) return L"";
    for (size_t i = 0; i < h.size(); i += 2) {
        if (!isxdigit((unsigned char)h[i]) || !isxdigit((unsigned char)h[i + 1])) return L"";
        u += (char)strtol(h.substr(i, 2).c_str(), nullptr, 16);
    }
    wchar_t w[kMost * 4 + 1];
    const int n = u.empty() ? 0 : MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, u.c_str(), (int)u.size(), w, kMost * 4);
    return clean(std::wstring(w, n > 0 ? n : 0));
}
static bool isPlain(const std::string& value) { return !value.empty() && (value[0] == 'N' || value[0] == 'n'); }   // a name's case can change
static std::string valueOf(const std::wstring& t, bool plain) { return (plain ? "N" : "") + hexOf(t); }
static std::wstring textIn(const std::string& value) { return textFrom(isPlain(value) ? value.substr(1) : value); }
static bool entryOf(const std::string& name, int& slot, std::string& hex) {
    int at = 0;
    if (sscanf_s(name.c_str(), "QXT%dX%n", &slot, &at) != 1 || !at) return false;
    hex = name.substr(at);
    return true;
}
}  // namespace signs
#ifdef SIGNS_TEST
#include <cassert>
int main() {
    using namespace signs;
    for (std::wstring t : {L"42 Gara de Nord", L"", L"\x015Eos. Unirii \x2192", L"\xD83D\xDE8C", L"A \"B\" = C"}) assert(textFrom(hexOf(t)) == t);
    assert(clean(std::wstring(60, L'x')).size() == kMost && clean(L"a\r\nb  ") == L"a  b");
    assert(clean(std::wstring(39, L'x') + L"\xD83D\xDE8C").size() == 39);
    std::wstring full(kMost, L'\x20AC'); assert(textFrom(hexOf(full)) == full);
    assert(textFrom("4") == L"" && textFrom("ZZ") == L"" && textFrom("FF") == L"" && textFrom(std::string(1000, '4')) == L"");
    int s = 0; std::string h;
    assert(entryOf("QXT217X4142", s, h) && s == 217 && h == "4142" && entryOf("QXT3X", s, h) && h.empty());
    assert(!entryOf("QXA217S0M1L", s, h) && !entryOf("QXT217", s, h) && !entryOf("Body", s, h));
    assert(entryOf("QXT217X" + valueOf(L"AB", true), s, h) && isPlain(h) && textIn(h) == L"AB" && textIn(valueOf(L"AB", false)) == L"AB");
    assert(isPlain(valueOf(L"", true)) && textIn("N") == L"" && !isPlain("") && !isPlain(valueOf(L"AB", false)) && valueOf(L"", false).empty());
    puts("ok"); return 0;
}
#else
namespace signs {
struct Call {                                              // one engine function, its parameters by name
    uintptr_t fn; bool ok; alignas(16) unsigned char p[0x140] = {0};
    explicit Call(uintptr_t f) : fn(f), ok(f != 0) {}
    template <class V> Call& in(const char* name, const V& v) {
        const int o = ok ? off(fn, name) : -1;
        if (o < 0 || o + sizeof v > sizeof p) ok = false; else memcpy(p + o, &v, sizeof v);
        return *this;
    }
    template <class V = uintptr_t> V on(uintptr_t obj) {   // V{} when a name was missing
        V v{};
        if (!ok || !obj) return v;
        api->process_event(obj, fn, p);
        const int o = off(fn, "ReturnValue");
        if (o >= 0) memcpy(&v, p + o, sizeof v);
        return v;
    }
    void run(uintptr_t obj) { if (ok && obj) api->process_event(obj, fn, p); }
};
struct Sign {
    Ref comp, actor, draw, words, skin, route, before;     // the part, its blueprint; our drawing and widget; our material; the game's route picture and material
    int slot = -1, at = -1;                                // the part slot; the screen's material index
    std::string key, onCar;                                // empty key: not on a registered vehicle
    std::wstring text, drawn;
    bool plain = false;                                    // no bus license from this one
    uintptr_t shows = 0;                                   // the picture our material was last given
    DWORD drawTill = 0, sendAt = 0;
    int looks = 0;                                         // times our picture was read back since the text changed; -1: it has letters
};
static std::map<uintptr_t, Sign> all;                      // under `lock`, as everything here: the part's component -> state
static struct { std::string cls; int slot = -1; std::wstring text; bool plain = false; DWORD until = 0; } typedText;   // for the part Save makes anew
static uintptr_t cScreen, cDraw, cMid, cTarget, cField, cSearch, fAddComp, fFinish, fSlotIndex, fGetMat, fSetMat, fMakeMid, fBase, fGetTex, fSetTex, fCopy,
    fDrawSize, fWidget, fOffscreen, fManual, fRedraw, fPicture, fSolid, fShadow, fGetText, fPutText, fHint, cRender, fRead, fInterval, fSetInterval;
static int oChild = -1, oWords = -1, oNext = -1, oField = -1, oX = -1, oY = -1;
static bool ready;
static Ref title, box, field, licence;                     // in the placement window
static uintptr_t shownFor;
static std::wstring inBox;
static bool boxPlain;

static bool isSign(uintptr_t comp) {
    const uintptr_t child = comp ? get<uintptr_t>(comp + oChild) : 0;
    return child && !objName(classOf(child)).compare(0, 19, "BusDestinationSign_");
}
static uintptr_t carOf(uintptr_t comp) { const uintptr_t v = outerOf(comp); return v && api->is_a(classOf(v), cVeh) ? v : 0; }

static std::string readCar(uintptr_t car, int slot) {
    const uintptr_t d = oCustom < 0 ? 0 : get<uintptr_t>(car + oCustom + cColors);
    const int n = d ? get<int>(car + oCustom + cColors + 8) : 0;
    for (int i = 0; i < n && i < 200; i++) {
        int s; std::string hex;
        if (entryOf(fname(d + (uintptr_t)i * cSize + cSlot), s, hex) && s == slot) return hex;
    }
    return "";
}
static void writeCar(uintptr_t car, int slot, const std::string& hex) {
    static unsigned char list[0x40 * 220];
    if (oCustom < 0 || cSize > 0x40) return;
    const uintptr_t d = get<uintptr_t>(car + oCustom + cColors);
    const int n = get<int>(car + oCustom + cColors + 8); int have = 0;
    if (n > 200) return;
    for (int i = 0; d && i < n; i++) {
        const uintptr_t e = d + (uintptr_t)i * cSize; int s; std::string h;
        if (entryOf(fname(e + cSlot), s, h) && s == slot) continue;
        rd(e, list + (uintptr_t)have++ * cSize, cSize);
    }
    if (!hex.empty()) {
        const uint64_t name = nameOf(("QXT" + std::to_string(slot) + "X" + hex).c_str());
        const uint32_t color = 0xFF000000u;
        unsigned char* e = list + (uintptr_t)have++ * cSize;
        memset(e, 0, cSize); memcpy(e + cSlot, &name, 8); memcpy(e + cColor, &color, 4);
    }
    sendCar(car, list, have);
}

// For the taxi and bus licenses; reads the car alone, as that runs outside `lock`.
static bool plainOn(uintptr_t car, uintptr_t comp) { return ready && isPlain(readCar(car, get<uint16_t>(comp + oSlot))); }

static void keep(Sign& s, const std::wstring& text, bool plain) {   // in the ini now, on the car a second after the last letter
    s.text = text; s.plain = plain;
    s.sendAt = GetTickCount() | 1;
    const std::string v = valueOf(text, plain), h = v.empty() ? "-" : v;   // "-": emptied, which is not the same as never set
    if (!g_client) iniSet(L"more_attachments.ini", std::wstring(s.key.begin(), s.key.end()).c_str(), L"SignText", std::wstring(h.begin(), h.end()).c_str(), true);
}
static void bind(Sign& s) {
    const uintptr_t car = carOf(s.comp.ptr);
    if (!car || get<long long>(car + oVehId) <= 0) return;  // the garage's preview copy: writing into one crashed the game
    char k[96];
    const std::string cls = objName(classOf(s.actor.ptr));
    s.slot = get<uint16_t>(s.comp.ptr + oSlot);
    sprintf_s(k, "veh%lld_slot%d_%s", get<long long>(car + oVehId), s.slot, cls.c_str());
    s.key = k;
    s.onCar = readCar(car, s.slot);
    // On someone's server only the car counts: vehicle ids there are not the ones of the own world in the ini.
    const std::wstring ini = g_client ? L"" : iniGet(L"more_attachments.ini", std::wstring(s.key.begin(), s.key.end()).c_str(), L"SignText");
    const std::string value = ini == L"-" ? "" : ini.empty() ? s.onCar : std::string(ini.begin(), ini.end());
    s.text = textIn(value); s.plain = isPlain(value);
    const char* from = !ini.empty() ? "from the ini" : s.onCar.empty() ? "none" : "from the car";
    if (typedText.until && (int)(typedText.until - GetTickCount()) > 0 && typedText.cls == cls && typedText.slot == s.slot) {
        if (typedText.text != s.text || typedText.plain != s.plain) { keep(s, typedText.text, typedText.plain); from = "just typed"; }
        typedText.until = 0;
    } else if (!g_client && valueOf(s.text, s.plain) != s.onCar) s.sendAt = GetTickCount() | 1;
    MT_LOG("sign %s: text %s (%d characters)%s", k, from, (int)s.text.size(), s.plain ? ", no bus license" : "");
}

static void draw(Sign& s, DWORD now) {
    const uintptr_t mesh = cargo::meshOf(s.actor.ptr), car = carOf(s.comp.ptr);
    if (!mesh || !car) return;
    if (s.at < 0) for (const char* n : {"BusExternalScreen_Wide", "BusExternalScreen"}) if (s.at < 0) s.at = Call(fSlotIndex).in("MaterialSlotName", nameOf(n)).on<int>(mesh);
    if (s.at < 0) return;
    static const uint64_t tex = nameOf("Texture");
    // Read back every time: the game puts its route picture on whatever material the screen has, ours included.
    auto give = [&](uintptr_t picture) {
        const uintptr_t cur = Call(fGetTex).in("ParameterName", tex).on(s.skin.ptr);
        if (cur == picture) { s.shows = picture; return; }
        if (cur && cur != s.shows && api->is_a(classOf(cur), cTarget)) {
            s.route = refOf(cur);
            static int said; if (s.shows && said++ < 20) MT_LOG("sign %s: the game put its route back, own text again", s.key.c_str());
        }
        Call(fSetTex).in("ParameterName", tex).in("Value", picture).run(s.skin.ptr);
        s.shows = picture;
    };
    const uintptr_t mat = Call(fGetMat).in("ElementIndex", s.at).on(mesh);
    if (s.text.empty()) {                                  // the game's own material back, or its route picture in ours
        if (!mat || mat != s.skin.ptr) return;
        if (alive(s.before)) Call(fSetMat).in("ElementIndex", s.at).in("Material", s.before.ptr).run(mesh);
        else if (alive(s.route)) give(s.route.ptr);
        return;
    }
    const bool ours = mat && mat == s.skin.ptr && alive(s.skin);
    uintptr_t base = 0;
    if (!ours) {
        base = mat ? Call(fBase).on(mat) : 0;
        if (!base || objName(base) != "M_WidgetRender") return;   // the placement window's red and green
        const uintptr_t t = api->is_a(classOf(mat), cMid) ? Call(fGetTex).in("ParameterName", tex).on(mat) : 0;
        if (t && api->is_a(classOf(t), cTarget)) s.route = refOf(t);
        s.before = refOf(mat);
    }
    if (!alive(s.draw) || !alive(s.words)) {
        if (!cScreen) cScreen = api->find_object("WidgetBlueprintGeneratedClass", "W_BusExternalScreen_C", "/Game/UI/InGame/Bus/W_BusExternalScreen");
        if (!cScreen) return;
        if (oWords < 0) { oWords = off(cScreen, "RouteTextBlock"); oNext = off(cScreen, "NextStopSizeBox"); }
        struct { uintptr_t context, cls, player, ret; } made = {car, cScreen, 0, 0};
        api->process_event(widgetCDO, fCreate, &made);
        const cargo::T tiny{{0, 0, 0, 1}, {0, 0, 0}, 0, {0.001, 0.001, 0.001}, 0};
        const uint8_t yes = 1, no = 0;
        const uintptr_t c = made.ret ? Call(fAddComp).in("Class", cDraw).in("RelativeTransform", tiny).in("bDeferredFinish", yes).on(s.actor.ptr) : 0;
        if (!c || oWords < 0) return;
        const double size[2] = {alive(s.route) ? (double)get<int>(s.route.ptr + oX) : 512, alive(s.route) ? (double)get<int>(s.route.ptr + oY) : 128};
        Call(fSolid).in("NewType", no).run(c);
        Call(fShadow).in("NewCastShadow", no).run(c);
        Call(fFinish).in("Component", c).in("RelativeTransform", tiny).run(s.actor.ptr);
        Call(fDrawSize).in("Size", size).run(c);
        Call(fOffscreen).in("bWantTickWhenOffscreen", yes).run(c);
        Call(fManual).in("bUseManualRedraw", yes).run(c);
        Call(fWidget).in("Widget", made.ret).run(c);
        if (const uintptr_t next = oNext >= 0 ? get<uintptr_t>(made.ret + oNext) : 0) { uint8_t gone = 1; api->process_event(next, fSetVis, &gone); }
        s.draw = refOf(c); s.words = refOf(made.ret); s.drawn.clear();
        MT_LOG("sign %s: drawing %.0f x %.0f", s.key.c_str(), size[0], size[1]);
    }
    if (s.drawn != s.text) {
        unsigned char p[0x40] = {0};
        textOf(s.text.c_str(), p);
        if (const uintptr_t block = get<uintptr_t>(s.words.ptr + oWords)) api->process_event(block, fSetText, p + pToRet);
        s.drawn = s.text; s.drawTill = now + 3000; s.looks = 0;   // a letter's shape can arrive a few frames after it is first asked for
    }
    if ((int)(s.drawTill - now) > 0) Call(fRedraw).run(s.draw.ptr);
    const uintptr_t picture = Call(fPicture).on(s.draw.ptr);
    if (!picture) return;                                  // not drawn yet
    if (!ours) {
        if (alive(s.skin)) Call(fSetMat).in("ElementIndex", s.at).in("Material", s.skin.ptr).run(mesh);
        else {
            const uintptr_t made = Call(fMakeMid).in("ElementIndex", s.at).in("SourceMaterial", base).on(mesh);
            if (!made) return;
            if (api->is_a(classOf(mat), cMid)) Call(fCopy).in("Source", mat).run(made);
            s.skin = refOf(made); s.shows = 0;
            MT_LOG("sign %s: own text on the screen, material slot %d", s.key.c_str(), s.at);
        }
    }
    give(picture);
    if ((int)(s.drawTill - now) > 0 || s.looks < 0 || s.looks >= 6 || !cRender || !fRead) return;
    // Look at the picture itself (25 Dec: the log said "on the screen", the sign was empty): empty, draw it again.
    alignas(16) static unsigned char p[0x40];              // kept: the engine empties and reuses the result array in it
    memcpy(p + off(fRead, "WorldContextObject"), &car, 8); memcpy(p + off(fRead, "TextureRenderTarget"), &picture, 8);
    api->process_event(cRender, fRead, p);
    const uintptr_t out = (uintptr_t)p + off(fRead, "OutSamples"), px = get<uintptr_t>(out); const int n = get<int>(out + 8);
    int lit = 0;
    for (int i = 0; px && i < n && i < 4096 * 1024; i++) { const uint32_t c = get<uint32_t>(px + 4ull * i); lit += ((c >> 16) & 255) + ((c >> 8) & 255) + (c & 255) > 150; }
    const float every = Call(fInterval).on<float>(s.draw.ptr);
    MT_LOG("sign %s: %d of %d pixels lit, drawn every %.2f s%s", s.key.c_str(), lit, n, every, lit >= 20 ? "" : ": empty, drawing it again");
    if (lit >= 20) { s.looks = -1; return; }
    s.looks++;
    if (every > 0) Call(fSetInterval).in("TickInterval", 0.f).run(s.draw.ptr);
    if (const uintptr_t block = get<uintptr_t>(s.words.ptr + oWords)) {
        unsigned char q[0x40] = {0};
        textOf(s.text.c_str(), q);
        api->process_event(block, fSetText, q + pToRet);
    }
    s.drawTill = now + 3000;
}

static Sign* known(uintptr_t comp) {
    if (!isSign(comp)) return nullptr;
    Sign& s = all[comp];
    const uintptr_t actor = get<uintptr_t>(comp + oChild);
    if (s.actor.ptr != actor || !alive(s.actor)) { s = Sign(); s.comp = refOf(comp); s.actor = refOf(actor); }
    if (s.key.empty()) bind(s);
    return &s;
}

// ---- in the placement window ----
static const wchar_t* const kLicence[2] = {L"BUS LICENSE: ON", L"BUS LICENSE: OFF"};   // [plain]
static void build(uintptr_t window, uintptr_t into) {
    title = {}; box = {}; field = {}; licence = {}; shownFor = 0;
    if (!ready) return;
    if (!cSearch) cSearch = api->find_object("WidgetBlueprintGeneratedClass", "W_StringSearchBox_C", "/Game/UI/Component/W_StringSearchBox");
    if (!cSearch) { MT_LOG("sign text: the game's text box is not loaded, no field"); return; }
    title = refOf(addTitle(window, into, L"Sign Text"));
    struct { uintptr_t context, cls, player, ret; } c = {window, cSearch, 0, 0};
    api->process_event(widgetCDO, fCreate, &c);
    const uintptr_t f = c.ret ? get<uintptr_t>(c.ret + oField) : 0;
    if (!f) return;
    struct { uintptr_t content, slot; } add = {c.ret, 0};
    api->process_event(into, fAddChild, &add);
    float pad[4] = {0, 4, 0, 4};
    if (add.slot) api->process_event(add.slot, fPadding, pad);
    box = refOf(c.ret); field = refOf(f);
    const int icon = off(cSearch, "SearchIcon"); uint8_t gone = 1;
    if (const uintptr_t i = icon >= 0 ? get<uintptr_t>(c.ret + icon) : 0) api->process_event(i, fSetVis, &gone);
    licence = refOf(addTool(window, into, kLicence[0]));
}
static void put(const std::wstring& t) {
    unsigned char p[0x40] = {0};
    textOf(t.c_str(), p);
    api->process_event(field.ptr, fPutText, p + pToRet);
    inBox = t;
}
// shortcut: each read leaves the game's copy of the string behind (some 20 bytes, 4 times a second, only while a sign is being placed).
static std::wstring typed() {
    unsigned char g[0x40] = {0}, p[0x60] = {0};
    api->process_event(field.ptr, fGetText, g);
    memcpy(p + oInText, g, oRet - oInText);
    api->process_event(textCDO, fToStr, p);
    uintptr_t d; int n; memcpy(&d, p + oRet, 8); memcpy(&n, p + oRet + 8, 4);
    std::wstring w(d && n > 1 && n < 4096 ? n - 1 : 0, L' ');
    if (!w.empty() && !rd(d, &w[0], w.size() * 2)) w.clear();
    return clean(w);
}
static void took(uintptr_t part, const std::wstring& t, bool plain) {
    typedText.cls = objName(classOf(get<uintptr_t>(part + oChild))); typedText.slot = get<uint16_t>(part + oSlot); typedText.text = t; typedText.plain = plain;
    typedText.until = (GetTickCount() + 20000) | 1;
    Sign* s = known(part);
    if (s && !s->key.empty() && (s->text != t || s->plain != plain)) keep(*s, t, plain);
}
static uintptr_t placingSign() {                           // the sign in the placement window, with our field there for it
    const uintptr_t part = placing.ptr && alive(field) ? get<uintptr_t>(placing.ptr + oPlaceAttachment) : 0;
    return part && api->is_a(classOf(part), cAttComp) && isSign(part) ? part : 0;
}
static void window(DWORD now) {
    static DWORD at; static uintptr_t labelled;
    if (!placing.ptr || !alive(field)) { shownFor = 0; return; }
    const uintptr_t part = placingSign();
    uint8_t vis = part ? 0 : 1, shown = part ? 4 : 1;      // Visible / SelfHitTestInvisible, Collapsed
    if (alive(title)) api->process_event(title.ptr, fSetVis, &shown);
    if (alive(box)) api->process_event(box.ptr, fSetVis, &vis);
    if (alive(licence)) api->process_event(licence.ptr, fSetVis, &vis);
    if (!part) { shownFor = 0; return; }
    if (part != shownFor) {
        shownFor = part; labelled = 0;
        Sign* s = known(part);
        const uintptr_t car = carOf(part);
        const std::string value = s && !s->key.empty() ? valueOf(s->text, s->plain) : car ? readCar(car, get<uint16_t>(part + oSlot)) : "";
        put(textIn(value)); boxPlain = isPlain(value);
        MT_LOG("sign text: field for %s, slot %d, %d characters", objName(classOf(get<uintptr_t>(part + oChild))).c_str(), get<uint16_t>(part + oSlot), (int)inBox.size());
    }
    if ((int)(now - at) < 250) return;
    at = now;
    if (labelled != field.ptr) {                           // the box sets its own hint as it is built
        unsigned char p[0x40] = {0};
        textOf(L"Empty: shows the route", p);
        api->process_event(field.ptr, fHint, p + pToRet);
        if (alive(title)) labelTitle(title.ptr, L"Sign Text");
        labelled = field.ptr;
    }
    if (alive(licence)) labelTool(licence.ptr, kLicence[boxPlain]);
    const std::wstring t = typed();
    if (t != inBox) { inBox = t; took(part, t, boxPlain); }
    else if (typedText.until) typedText.until = (now + 20000) | 1;   // counts from when the window closes
}
static std::wstring forCopy() { return placingSign() ? inBox : L""; }
static bool copyPlain() { return placingSign() && boxPlain; }
static void paste(const std::wstring& t, bool plain) { if (const uintptr_t part = placingSign()) { put(clean(t)); boxPlain = plain; took(part, inBox, plain); } }
static bool click(const std::string& label) {              // the license button
    if (label != "BUS LICENSE: ON" && label != "BUS LICENSE: OFF") return false;
    if (const uintptr_t part = placingSign()) {
        boxPlain = !boxPlain; took(part, inBox, boxPlain);
        if (alive(licence)) labelTool(licence.ptr, kLicence[boxPlain]);
        MT_LOG("sign text: bus license %s", boxPlain ? "off" : "on");
    }
    return true;
}

static void pass(DWORD now) {
    if (!ready) return;
    window(now);
    static DWORD at;
    if ((int)(now - at) < 250) return;
    at = now;
    for (auto& r : extras::cars) {                         // signs put on since
        const uintptr_t d = alive(r) ? get<uintptr_t>(r.ptr + oAttParts) : 0; const int n = d ? get<int>(r.ptr + oAttParts + 8) : 0;
        for (int i = 0; i < n && i < 1024; i++) known(get<uintptr_t>(d + 8ull * i));
    }
    for (auto it = all.begin(); it != all.end();) {
        Sign& s = it->second;
        if (!alive(s.comp) || !alive(s.actor) || get<uintptr_t>(s.comp.ptr + oChild) != s.actor.ptr) { it = all.erase(it); continue; }
        ++it;
        if (s.key.empty()) bind(s);
        if (s.key.empty()) continue;
        const uintptr_t car = carOf(s.comp.ptr);
        if (!car) continue;
        const std::string there = readCar(car, s.slot);
        if (s.sendAt) {
            if (now - s.sendAt > 1000) { s.sendAt = 0; if (const std::string v = valueOf(s.text, s.plain); there != v) writeCar(car, s.slot, v); }
        } else if (there != s.onCar) { s.text = textIn(there); s.plain = isPlain(there); }   // its owner changed it
        if (there != s.onCar) MT_LOG("sign %s: the car now carries %d characters (saved with it, seen by others)", s.key.c_str(), (int)textIn(there).size());
        s.onCar = there;
        draw(s, now);
    }
}

static void resolve() {
    auto fn = [](const char* n, const char* c) { return api->find_object("Function", n, c); };
    cDraw = api->find_object("Class", "WidgetComponent", "/Script/UMG");
    cMid = api->find_object("Class", "MaterialInstanceDynamic", "/Script/Engine");
    cTarget = api->find_object("Class", "TextureRenderTarget2D", "/Script/Engine");
    cField = api->find_object("Class", "StringSearchBoxWidget", "/Script/MotorTown");
    fAddComp = fn("AddComponentByClass", "Actor"); fFinish = fn("FinishAddComponent", "Actor");
    fSlotIndex = fn("GetMaterialIndex", "PrimitiveComponent"); fGetMat = fn("GetMaterial", "PrimitiveComponent"); fSetMat = fn("SetMaterial", "PrimitiveComponent");
    fMakeMid = fn("CreateDynamicMaterialInstance", "PrimitiveComponent"); fBase = fn("GetBaseMaterial", "MaterialInterface");
    fGetTex = fn("K2_GetTextureParameterValue", "MaterialInstanceDynamic"); fSetTex = fn("SetTextureParameterValue", "MaterialInstanceDynamic");
    fCopy = fn("K2_CopyMaterialInstanceParameters", "MaterialInstanceDynamic");
    fDrawSize = fn("SetDrawSize", "WidgetComponent"); fWidget = fn("SetWidget", "WidgetComponent"); fOffscreen = fn("SetTickWhenOffscreen", "WidgetComponent");
    fManual = fn("SetManuallyRedraw", "WidgetComponent"); fRedraw = fn("RequestRenderUpdate", "WidgetComponent"); fPicture = fn("GetRenderTarget", "WidgetComponent");
    fSolid = fn("SetCollisionEnabled", "PrimitiveComponent"); fShadow = fn("SetCastShadow", "PrimitiveComponent");
    fGetText = fn("GetText", "EditableTextBox"); fPutText = fn("SetText", "EditableTextBox"); fHint = fn("SetHintText", "EditableTextBox");
    cRender = api->find_object("KismetRenderingLibrary", "Default__KismetRenderingLibrary", "/Script/Engine"); fRead = fn("ReadRenderTarget", "KismetRenderingLibrary");
    fInterval = fn("GetComponentTickInterval", "ActorComponent"); fSetInterval = fn("SetComponentTickInterval", "ActorComponent");
    if (fRead && (off(fRead, "WorldContextObject") < 0 || off(fRead, "TextureRenderTarget") < 0 || off(fRead, "OutSamples") < 0)) fRead = 0;
    if (!cRender || !fRead) MT_LOG("sign text: the picture cannot be read back, no check");
    oChild = off(cAttComp, "ChildActor"); oField = cField ? off(cField, "SearchTextBox") : -1;
    oX = cTarget ? off(cTarget, "SizeX") : -1; oY = cTarget ? off(cTarget, "SizeY") : -1;
    ready = cPlace && oAttParts >= 0 && pNameIn >= 0 && pNameRet >= 0 && cDraw && cMid && cTarget && oChild >= 0 && oField >= 0 && oX >= 0 && oY >= 0;
    int at = 0;
    for (uintptr_t f : {fAddComp, fFinish, fSlotIndex, fGetMat, fSetMat, fMakeMid, fBase, fGetTex, fSetTex, fCopy, fDrawSize, fWidget, fOffscreen, fManual, fRedraw,
                        fPicture, fSolid, fShadow, fGetText, fPutText, fHint}) { if (!f) { MT_LOG("sign text: engine function %d of this list not found", at); ready = false; } at++; }
    struct { uintptr_t f; const char* n; } names[] = {{fSlotIndex, "MaterialSlotName"}, {fMakeMid, "SourceMaterial"}, {fGetTex, "ParameterName"}, {fSetTex, "Value"},
        {fCopy, "Source"}, {fDrawSize, "Size"}, {fWidget, "Widget"}, {fOffscreen, "bWantTickWhenOffscreen"}, {fManual, "bUseManualRedraw"}, {fSetMat, "Material"},
        {fSolid, "NewType"}, {fShadow, "NewCastShadow"}, {fAddComp, "RelativeTransform"}, {fFinish, "Component"}};
    for (auto& e : names) if (e.f && off(e.f, e.n) < 0) { MT_LOG("sign text: %s not found", e.n); ready = false; }
    MT_LOG("text on bus destination signs: %s", ready ? "ready" : "OFF: engine names not found");
}
}  // namespace signs
#endif
#endif
