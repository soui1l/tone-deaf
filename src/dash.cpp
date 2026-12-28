// paint's dashboard: a program of its own (paint-dashboard.exe, src/dashmain.cpp), or paint.exe --dashboard. It needs neither tone deaf nor the bot on this PC.
// It asks the bot (Dash in bot_manage.h) over a pipe when that runs on this PC, else over HTTPS with a key (src/server), and never signs in to Discord itself. The settings pages are drawn from the table in
// bot_fields.h, so a new setting shows up here by itself. Only the Bot page works while the bot is off: that one is paint.ini.
#include "json.h"
#include "bot_fields.h"
#include "ui/ui.h"
#include <bcrypt.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>
#include <winhttp.h>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <thread>

HRESULT SaveImage(const std::wstring& path, const uint8_t* bgra, UINT w, UINT h, UINT stride, bool jpeg, UINT max_w);   // src/image.cpp

namespace {
using namespace ui;
Ui g;
HWND g_wnd = nullptr;
struct Named { std::string id; std::wstring name; int at = 0; };
struct Server { std::string id, icon; std::wstring name; int members = 0, online = 0; bool used = false; };   // used: something is set up there
struct Entry { std::string kind, at; std::wstring what; };
struct CaseRow { int n; std::wstring what, name, why; std::string user; int64_t at; };
struct Cmd { std::wstring name; bool off; };
struct {
    std::vector<Server> servers; int server = -1;
    bool loaded = false;            // the lists below are this server's
    std::vector<Named> channels, roles;
    std::map<std::string, std::wstring> values;
    std::vector<Entry> lists; std::vector<CaseRow> cases; std::vector<Cmd> commands;
    std::array<std::array<int, 3>, 14> days{}; bool counted = false;   // messages, joins, leaves: the last 14 days, today last
    std::map<std::string, int> made;                                  // page -> what was made for it in Discord (ticket panels, voice channels)
    std::wstring status = L"Off", error, find, find_server;
    int page = 0; float scroll = 0, tall = 0;
    BotConfig bot;                  // on this PC
    std::string host, key;          // on a server: "https://name.apps.bot-hosting.cloud", and what it wants to hear before it answers
    std::wstring address, version; int memory = 0; bool saving = false, joining = false;
} s;
constexpr wchar_t kPeople = 0xE716, kChart = 0xE9D2, kWifi = 0xE701, kTicket = 0xE897;   // more of Windows' icon font
const struct { const wchar_t* name; wchar_t glyph; const wchar_t* about; } kPages[] = {
    {L"Overview", icon::Home, L"What's going on in this server."}, {L"Welcome", icon::Chat, L"What happens when someone joins, leaves or boosts."}, {L"Moderation", icon::Shield, L"How warnings and punishments work."}, {L"Logs", icon::List, L"Pick a channel for what you want to see."},
    {L"Filters", icon::Filter, L"What can't be written. Discord's own AutoMod does most of it, also while the bot is off."}, {L"Protection", icon::Lock, L"Against mods who go rogue, raids and spam bots."}, {L"Community", icon::Star, L"Suggestions, confessions, birthdays, counting, bumps and more."},
    {L"Levels", kChart, L"XP for writing and talking, and what a level-up looks like."}, {L"Tickets", kTicket, L"Panels and their buttons are made in Discord: ,ticket setup"}, {L"Voice", icon::Audio, L"Voice channels people make for themselves."},
    {L"Commands", icon::Keyboard, L"Turn off what this server doesn't need."}, {L"Lists", icon::Tag, L"What was set up with commands. New ones are made in Discord."}, {L"Cases", icon::Clock, L"The newest 200 things mods and the bot did."}, {L"Bot", icon::Settings, L"The bot itself, for every server."}, {L"Servers", icon::Grid, L"Pick one to look after."}};
enum { kOverview, kCommands = 10, kListsPage, kCases, kBot, kServers };

std::wstring Tone() { return NextDoor(ExeDir(), L"tone-deaf"); }
bool There(const std::wstring& f) { return GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES; }
std::wstring Paint() { return There(ExeDir() + L"\\paint.exe") ? ExeDir() : NextDoor(ExeDir(), L"paint"); }   // the bot on this PC, if there is one
std::wstring Ini() { return Paint() + L"\\paint.ini"; }
std::wstring Own() { return ExeDir() + L"\\dashboard.ini"; }   // which server, and its key (encrypted for this Windows user)
bool Hosted() { return !s.host.empty(); }
bool On() { return Hosted() || s.bot.on; }
void LoadHost() { wchar_t v[4096]; GetPrivateProfileStringW(L"Server", L"address", L"", v, 4096, Own().c_str()); s.host = U8(v); GetPrivateProfileStringW(L"Server", L"key", L"", v, 4096, Own().c_str()); s.key = BotUnprotectToken(v); }
void SaveHost() { WritePrivateProfileStringW(L"Server", L"address", W(s.host).c_str(), Own().c_str()); WritePrivateProfileStringW(L"Server", L"key", s.key.empty() ? L"" : BotProtectToken(W(s.key)).c_str(), Own().c_str()); }
std::wstring Pipe() { return BotPipe(Tone()); }
void Redraw() { InvalidateRect(g_wnd, nullptr, FALSE); }
bool Online() { return s.status.rfind(L"Online as ", 0) == 0; }

// ---------------------------------------------------------------- asking the bot, off the window's thread
struct Answer { std::function<void(const J&)> then; std::string text; };
#ifdef TD_SELFTEST
std::function<std::string(const std::string&)> g_fake;   // stands in for the bot
#endif
std::string Request(const std::wstring& pipe, std::string q) {
    std::string out(4 << 20, '\0'); DWORD n = 0;
    if (!CallNamedPipeW(pipe.c_str(), q.data(), (DWORD)q.size(), out.data(), (DWORD)out.size(), &n, 15000)) return GetLastError() == ERROR_FILE_NOT_FOUND ? "{\"error\":\"The bot isn't running.\"}" : "{\"error\":\"The bot didn't answer. Try again.\"}";
    out.resize(n); return out;
}
std::string Http(const std::string& host, const std::string& path, const std::wstring& head, const std::string* body, DWORD* code) {   // HTTPS only, and never on to another address, so nobody else gets a key
    bool safe = true; std::string at = host.substr(8), out; INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT; DWORD size = sizeof *code; *code = 0;
#ifdef TD_SELFTEST
    if (host.rfind("http://127.0.0.1:", 0) == 0) { safe = false; at = "127.0.0.1"; port = (INTERNET_PORT)atoi(host.c_str() + 17); }   // a test server on this PC
#endif
    HINTERNET ses = WinHttpOpen(L"paint dashboard", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), c = ses ? WinHttpConnect(ses, W(at).c_str(), port, 0) : nullptr;
    HINTERNET r = c ? WinHttpOpenRequest(c, body ? L"POST" : L"GET", W(path).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, safe ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (r) {
        DWORD off = WINHTTP_DISABLE_REDIRECTS; WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off); WinHttpSetTimeouts(r, 8000, 8000, 15000, 25000); const DWORD n = body ? (DWORD)body->size() : 0;
        if (WinHttpSendRequest(r, head.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : head.c_str(), head.empty() ? 0 : (DWORD)-1, body ? (void*)body->data() : nullptr, n, n, 0) && WinHttpReceiveResponse(r, nullptr) && WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, code, &size, nullptr)) {
            char b[16384]; for (DWORD got = 0; WinHttpReadData(r, b, sizeof b, &got) && got && out.size() < (8u << 20);) out.append(b, got);
        }
    }
    for (HINTERNET h : {r, c, ses}) if (h) WinHttpCloseHandle(h);
    return out;
}
std::string Post(const std::string& host, const std::string& key, const std::string& q) {   // a question for the bot on a server
    DWORD code = 0; const std::string out = Http(host, "/", L"Content-Type: application/json\r\nAuthorization: Bearer " + W(key) + L"\r\n", &q, &code);
    return (code == 200 || code == 401) && ParseJson(out).t == J::Obj ? out : code ? "{\"error\":\"The server answers, but not with paint (" + std::to_string(code) + "). Is it started?\"}"
         : "{\"error\":\"The server didn't answer. Is it running? On Bot-Hosting the free plan has to be renewed every 4 days.\"}";
}
void Ask(const std::string& q, std::function<void(const J&)> then) {
#ifdef TD_SELFTEST
    if (g_fake) return then(ParseJson(g_fake(q)));
#endif
    std::thread([q, then, pipe = Pipe(), host = s.host, key = s.key] {
        auto* a = new Answer{then, host.empty() ? Request(pipe, q) : Post(host, key, q)};
        if (!PostMessageW(g_wnd, WM_APP, 0, (LPARAM)a)) delete a;
    }).detach();
}
std::string Q(const char* what, const std::string& key = "", const std::wstring& value = L"") {   // about the server that's picked
    return std::string("{\"do\":\"") + what + "\",\"id\":" + Js(s.server < 0 ? "" : s.servers[s.server].id) + ",\"key\":" + Js(key) + ",\"value\":" + Jw(value) + "}";
}
// The servers' pictures, from Discord, kept in cache next to the exe. soft: the same one a few pixels wide, so it blurs when it's drawn large.
struct Face { ComPtr<ID2D1Bitmap1> icon, soft; };
std::map<std::string, Face> g_faces;
void ShowIcon(const std::string& id, const std::wstring& file) { Face f{g.LoadBitmap(file, 128), g.LoadBitmap(file, 6)}; if (f.icon && f.soft) g_faces[id] = f; else DeleteFileW(file.c_str()); }
void LoadIcons() {
#ifdef TD_SELFTEST
    if (g_fake) return;
#endif
    for (auto& x : s.servers) {
        if (g_faces.count(x.id) || x.icon.empty() || x.id.find_first_not_of("0123456789") != std::string::npos || x.icon.find_first_not_of("abcdef0123456789_") != std::string::npos) continue;
        const std::wstring dir = ExeDir() + L"\\cache", file = dir + L"\\" + W(x.id + "-" + x.icon) + L".png"; if (There(file)) { ShowIcon(x.id, file); continue; }
        std::thread([id = x.id, icon = x.icon, dir, file] {
            DWORD code = 0; const std::string raw = Http("https://cdn.discordapp.com", "/icons/" + id + "/" + icon + ".png?size=128", L"", nullptr, &code); CreateDirectoryW(dir.c_str(), nullptr); if (code != 200 || !WriteAll(file, raw)) return;
            auto* a = new Answer{[id, file](const J&) { ShowIcon(id, file); }, "{}"}; if (!PostMessageW(g_wnd, WM_APP, 0, (LPARAM)a)) delete a;
        }).detach();
    }
}
void LoadServer() {
    s.loaded = false; s.error.clear();
    if (s.server < 0) return;
    Ask(Q("server"), [id = s.servers[s.server].id](const J& a) {
        if (s.server < 0 || s.servers[s.server].id != id) return;   // another one was picked meanwhile
        if (!a["error"].s.empty()) { s.error = W(a["error"].s); return; }
        s.channels.clear(); s.roles.clear(); s.values.clear(); s.lists.clear(); s.cases.clear(); s.commands.clear();
        for (auto& x : a["channels"].a) s.channels.push_back({x["id"].s, W(x["name"].s), (int)x["at"].n});
        for (auto& x : a["roles"].a) s.roles.push_back({x["id"].s, W(x["name"].s), (int)x["at"].n});
        std::stable_sort(s.channels.begin(), s.channels.end(), [](auto& x, auto& y) { return x.at < y.at; });
        std::stable_sort(s.roles.begin(), s.roles.end(), [](auto& x, auto& y) { return x.at > y.at; });
        for (auto& x : a["values"].o) s.values[x.first] = W(x.second.s);
        s.days = {}; s.counted = a["days"].t == J::Arr; for (auto& x : a["days"].a) if (x.a.size() == 4 && x.a[0].n > -14 && x.a[0].n <= 0) for (size_t i = 0; i < 3; i++) s.days[(size_t)(13 + x.a[0].n)][i] = (int)x.a[i + 1].n;
        s.made.clear(); for (auto& x : a["made"].o) s.made[x.first] = (int)x.second.n;
        for (auto& x : a["lists"].a) s.lists.push_back({x["kind"].s, x["at"].s, W(x["what"].s)});
        for (auto& x : a["cases"].a) s.cases.push_back({(int)x["n"].n, W(x["what"].s), W(x["name"].s), W(x["why"].s), x["user"].s, (int64_t)x["at"].n});
        for (auto& x : a["commands"].a) s.commands.push_back({W(x["name"].s), x["off"].b});
        s.loaded = true;
    });
}
void LoadServers() {
    Ask("{\"do\":\"servers\"}", [](const J& a) {
        if (!a["error"].s.empty()) { s.error = W(a["error"].s); return; }
        const std::string was = s.server < 0 ? "" : s.servers[s.server].id; s.servers.clear(); s.server = -1; s.error.clear();
        for (auto& x : a["servers"].a) s.servers.push_back({x["id"].s, x["icon"].s, W(x["name"].s), (int)x["members"].n, (int)x["online"].n, x["used"].b}); LoadIcons();
        for (size_t i = 0; i < s.servers.size(); i++) if (s.servers[i].id == was) s.server = (int)i;
        if (s.server < 0 && !s.servers.empty()) s.server = 0;
        if (s.server < 0) s.error = L"The bot isn't in a server yet. Bot > Add to a server puts it in one."; else LoadServer();
    });
}
void Set(const std::string& key, const std::wstring& value) {   // shown at once; put back if the bot says no
    const std::wstring was = s.values[key]; s.values[key] = value;
    Ask(Q("set", key, value), [key, was, id = s.servers[s.server].id](const J& a) {
        if (s.server < 0 || s.servers[s.server].id != id) return;
        if (a["error"].s.empty()) { s.values[key] = W(a["value"].s); g.Toast(L"Saved"); return; }
        s.values[key] = was;
        std::wstring t = W(a["error"].s); std::erase(t, L'*'); std::erase(t, L'`'); g.Toast(t.substr(0, t.find(L'\n')), true);
    });
}
void Drop(const std::string& key) { Ask(Q("drop", key), [](const J& a) { if (a["error"].s.empty()) { g.Toast(L"Removed"); LoadServer(); } else g.Toast(W(a["error"].s), true); }); }

void Now(const std::wstring& now) {   // the bot's own line about how it is
    if (now == s.status) return;
    const bool was = Online(); s.status = now;
    if (Online() && !was) LoadServers(); else if (!Online()) { s.loaded = false; s.servers.clear(); s.server = -1; s.error.clear(); }
    Redraw();
}
void Poll() {   // on this PC: shared memory, the same line tone deaf shows. A server is asked every 6 seconds
    std::wstring now;
    if (Hosted()) {
        static ULONGLONG next = 0; static bool asking = false; if (asking || GetTickCount64() < next) return; asking = true;
        return Ask("{\"do\":\"status\"}", [host = s.host](const J& a) { asking = false; next = GetTickCount64() + 6000; if (host != s.host) return; s.version = W(a["version"].s); s.memory = (int)a["memory"].n; Now(W(a["error"].s.empty() ? a["status"].s : a["error"].s)); });
    }
    if (HANDLE map = OpenFileMappingW(FILE_MAP_READ, FALSE, BotName(Tone(), L".status").c_str())) {
        if (auto* t = (const wchar_t*)MapViewOfFile(map, FILE_MAP_READ, 0, 0, 512)) { now.assign(t, wcsnlen(t, 255)); UnmapViewOfFile(t); }
        CloseHandle(map);
    }
    s.bot = LoadBot(Ini());
    if (now.empty()) now = !There(Paint() + L"\\paint.exe") ? L"There's no bot on this PC. Bot > Connect finds one on a server." : !s.bot.on ? L"Off" : s.bot.token.empty() ? L"No token yet: Bot > Paste token." : L"Starting...";
    Now(now);
}
void StartBot() { ShellExecuteW(nullptr, L"open", (Paint() + L"\\paint.exe").c_str(), nullptr, Paint().c_str(), SW_SHOWNORMAL); }   // does nothing when it runs already

// ---------------------------------------------------------------- drawing
Theme Violet() {   // near-black blue with one violet, soft corners
    Theme t; t.bg = Hex(0x07070F); t.side = Hex(0x0B0B17); t.card = Hex(0x10101E); t.card2 = Hex(0x191A2D); t.hover = Hex(0x222340); t.line = Hex(0x24253F); t.text = Hex(0xF3F3FB); t.sub = Hex(0x9A9CBB); t.faint = Hex(0x666988);
    t.accent = Hex(0x6D5DFC); t.accent2 = Hex(0xA99CFF); t.ok = Hex(0x2FD69B); t.warn = Hex(0xF7BE4B); t.danger = Hex(0xFF5D77); t.round = 1; return t;
}
#ifdef TD_SELFTEST
std::map<std::wstring, Rect> g_spots;   // where the tests click
void Spot(const std::wstring& name, Rect r) { g_spots[name] = r; }
#else
void Spot(const std::wstring&, Rect) {}
#endif
void Glow(float x, float y, float rad, Color c) {   // a soft light behind everything
    ComPtr<ID2D1GradientStopCollection> sc; ComPtr<ID2D1RadialGradientBrush> b; const D2D1_GRADIENT_STOP st[] = {{0, {c.r, c.g, c.b, c.a}}, {0.5f, {c.r, c.g, c.b, c.a * 0.35f}}, {1, {c.r, c.g, c.b, 0}}};
    if (SUCCEEDED(g.Dc()->CreateGradientStopCollection(st, 3, &sc)) && SUCCEEDED(g.Dc()->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties({x, y}, {0, 0}, rad, rad), sc.Get(), &b))) g.Dc()->FillEllipse({{x, y}, rad, rad}, b.Get());
}
void Card(Rect r, float lit = 0) { g.Fill(r, Mix(g.th.card, g.th.card2, lit), 14); g.Stroke(r, Mix(g.th.line, g.th.accent, lit * 0.6f), 14); }
void Badge(Rect r, wchar_t glyph, Color c) { g.Fill(r, Alpha(c, 0.15f), 10); g.Icon(r, glyph, c, kIconSmall); }
bool Pill(uint64_t id, Rect r, const std::wstring& label, Color c) {   // a filled button in its own colour
    const bool hv = g.Hover(r); if (hv) g.hand = true; const float t = g.Anim(id, hv ? 1.f : 0.f, 16); g.Fill(hv && g.down ? r.Inset(1) : r, Mix(c, Hex(0xFFFFFF), 0.15f * t), 9); g.Text(r, label, kSmallBold, OnColor(c), kCenter); return hv && g.pressed;
}
void Spark(Rect r, const std::vector<float>& v, Color c) {   // a rounded line through the values, with its shade below
    float lo = *std::min_element(v.begin(), v.end()), hi = *std::max_element(v.begin(), v.end()); if (hi - lo < 1) { lo -= 0.5f; hi += 0.5f; }
    auto at = [&](int i) { return r.B() - 2 - (v[(size_t)std::clamp(i, 0, (int)v.size() - 1)] - lo) / (hi - lo) * (r.h - 6); }; std::vector<D2D1_POINT_2F> pts; const float step = r.w / (v.size() - 1);
    for (int i = 0; i + 1 < (int)v.size(); i++) for (int k = 0; k < 8; k++) { const float t = k / 8.f, a = at(i - 1), b = at(i), d = at(i + 1), e = at(i + 2); pts.push_back({r.x + (i + t) * step, std::clamp(b + 0.5f * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a))), r.y, r.B())}); }
    pts.push_back({r.R(), at((int)v.size() - 1)}); g.Polyline(pts, c, 1.8f, true, r.B()); g.Circle(r.R(), pts.back().y, 3, c);
}
struct Block { float x, y, w, top; bool any = false; };   // a card of rows. Its height is only known at the end, so it's drawn as tall as it was the last time
std::map<std::pair<int, int>, float> g_tall;
std::pair<int, int> Same(const Block& k) { return {s.page * 10000 + (int)k.top, (int)k.x}; }
Block Begin(float x, float y, float w) { Block k{x, y, w, y}; if (auto it = g_tall.find(Same(k)); it != g_tall.end()) Card({x, y, w, it->second}); return k; }
Rect RowAt(Block& k, const std::wstring& label, const std::wstring& about, float ctl = 300, wchar_t glyph = 0, Color tone = {}) {   // label left, room for a control right
    const float in = glyph ? 52.f : 0.f, tw = k.w - ctl - 60 - in, ah = about.empty() ? 0 : g.TextHeight(about, kSmall, tw), h = std::max(60.f, 36 + ah + (about.empty() ? 0 : 4));
    if (k.any) g.Line(k.x + 20, k.y, k.x + k.w - 20, k.y, Alpha(g.th.line, 0.8f));
    k.any = true;
    const float ty = k.y + (h - 20 - (about.empty() ? 0 : ah + 2)) / 2; if (glyph) Badge({k.x + 20, k.y + (h - 36) / 2, 36, 36}, glyph, tone);
    g.Text({k.x + 20 + in, ty, tw, 20}, label, kBodyBold, g.th.text);
    if (!about.empty()) g.Text({k.x + 20 + in, ty + 22, tw, ah + 2}, about, kSmall, g.th.sub, kLeft, false, true);
    Rect r{k.x + k.w - 20 - ctl, k.y + (h - 34) / 2, ctl, 34};
    k.y += h; return r;
}
float End(Block& k) { float& was = g_tall[Same(k)]; if (std::abs(was - (k.y - k.top)) > 0.5f) { was = k.y - k.top; g.RequestFrame(0); } return k.y + 22; }
int Find(const std::vector<Named>& v, const std::string& id) { for (size_t i = 0; i < v.size(); i++) if (v[i].id == id) return (int)i; return -1; }
std::wstring ChanName(const std::string& id) { const int i = Find(s.channels, id); return i < 0 ? W(id) : L"#" + s.channels[i].name; }
std::wstring RoleName(const std::string& id) { const int i = Find(s.roles, id); return i < 0 ? W(id) : s.roles[i].name; }
void Pick(uint64_t id, Rect r, const std::string& key, const std::vector<Named>& from, const wchar_t* mark) {   // a channel or a role
    std::vector<std::wstring> items{L"Off"}; for (auto& x : from) items.push_back(mark + x.name);
    const std::string now = U8(s.values[key]); int at = now.empty() ? 0 : Find(from, now) + 1;
    if (!at && !now.empty()) items[0] = L"(deleted)";
    if (g.Dropdown(id, r, items, &at)) Set(key, at ? W(from[at - 1].id) : L"");
}
float Fields(const wchar_t* page, float x, float y, float w) {
    Block k = Begin(x, y, w);
    for (auto& f : kFields) {
        if (wcscmp(f.page, page)) continue;
        const Rect r = RowAt(k, f.label, f.about, f.kind == 't' ? 40 : f.kind == 'n' ? 90 : 300); const uint64_t id = Ui::Id(W(f.key).c_str()); std::wstring v = s.values[f.key];
        if (f.kind == 't') { Spot(W(f.key), {r.Right(40).x, r.y + 6, 40, 22}); bool on = v == L"1"; if (g.Toggle(id, r.Right(40), &on)) Set(f.key, on ? L"1" : L"0"); }
        else if (f.kind == 'c') Pick(id, r, f.key, s.channels, L"# ");
        else if (f.kind == 'r') Pick(id, r, f.key, s.roles, L"");
        else if (f.kind == 'p') {
            std::vector<std::wstring> all; for (const wchar_t* a = f.pick; *a;) { const wchar_t* e = wcschr(a, L','); all.push_back(e ? std::wstring(a, e) : a); a = e ? e + 1 : a + wcslen(a); }
            int at = (int)(std::find(all.begin(), all.end(), v) - all.begin());
            if (g.Dropdown(id, r, all, &at)) Set(f.key, all[at]);
        } else if (g.TextInput(id, r, &v, f.kind == 'n' ? L"0" : *f.def ? f.def : L"Off", true)) Set(f.key, v);
    }
    return End(k);
}
// Which pages are in use: some have one switch for all of it (it's in the sidebar too), the rest count what was changed from how it starts.
const char* Master(int page) { return page == 1 ? "welcome" : page == 5 ? "antinuke" : page == 7 ? "levels" : nullptr; }
int Used(int page) {
    if (const char* m = Master(page)) return s.values[m] == L"1";
    int n = 0; for (auto& f : kFields) if (!wcscmp(f.page, kPages[page].name)) { const std::wstring& v = s.values[f.key]; n += !v.empty() && v != L"0" && v != f.def; }
    if (auto it = s.made.find(U8(kPages[page].name)); it != s.made.end()) n += it->second;
    return n;
}
std::wstring Since(int64_t t) {
    const int64_t d = std::max<int64_t>(0, _time64(nullptr) - t); auto n = [](int64_t v, const wchar_t* one) { return std::to_wstring(v) + L" " + one + (v == 1 ? L" ago" : L"s ago"); };
    return d < 60 ? L"just now" : d < 3600 ? std::to_wstring(d / 60) + L" min ago" : d < 86400 ? n(d / 3600, L"hour") : n(d / 86400, L"day");
}
std::pair<wchar_t, Color> CaseLook(const std::wstring& what) {
    const std::wstring w = Low(what); auto has = [&](const wchar_t* t) { return w.find(t) != std::wstring::npos; };
    if (has(L"unban") || has(L"let") || has(L"unmute")) return {icon::Undo, g.th.ok}; if (has(L"ban") || has(L"kick") || has(L"antinuke")) return {icon::Shield, g.th.danger};
    if (has(L"warn")) return {icon::Warning, g.th.warn}; if (has(L"time") || has(L"mute") || has(L"jail")) return {icon::Clock, g.th.warn}; return {icon::Text, g.th.accent2};
}
std::wstring Date(int64_t t) { tm m{}; _localtime64_s(&m, &t); wchar_t b[40]; wcsftime(b, 40, L"%d %b %Y, %H:%M", &m); return b; }
float CaseList(float x, float y, float w, size_t most, bool brief = false) {   // brief: as news on the overview
    Block k = Begin(x, y, w);
    if (s.cases.empty()) RowAt(k, L"Nothing yet", L"Warnings, time-outs, kicks and bans show up here.", 20, icon::Check, g.th.ok);
    for (size_t i = 0; i < s.cases.size() && i < most; i++) {
        const CaseRow& c = s.cases[i]; const auto [glyph, tone] = CaseLook(c.what); const std::wstring who = c.name.empty() ? W(c.user) : c.name;
        const Rect r = RowAt(k, brief ? c.what + L"  \u00b7  " + who : L"#" + std::to_wstring(c.n) + L"  " + c.what + L"  \u00b7  " + who, (brief ? Since(c.at) : Date(c.at)) + (c.why.empty() ? L"" : L"  \u00b7  " + c.why), 40, glyph, tone);
        if (brief) g.Icon(r.Right(30), icon::Check, g.th.ok, kIconSmall);
        else if (g.IconButton(Ui::Id(L"case", c.n), r.Right(34), icon::Delete, L"Remove this case")) g.ShowModal({L"Remove case #" + std::to_wstring(c.n) + L"?", L"It only goes from the history. A ban or time-out stays.", L"Remove", L"Cancel", true, [n = c.n] { Drop("case:" + std::to_string(n)); }});
    }
    return End(k);
}
void GoTo(int page) { s.page = page; s.scroll = 0; g.focus = 0; }
bool Lit(uint64_t id, Rect r, float* t) { const bool hv = g.Hover(r); if (hv) g.hand = true; *t = g.Anim(id, hv ? 1.f : 0.f, 14); return hv && g.pressed; }
float Heading(float x, float y, float w, const std::wstring& t) { g.Text({x, y, w, 24}, t, kHeading, g.th.text); return y + 36; }
float Overview(float x, float y, float w) {
    const Server& v = s.servers[s.server]; const float gap = 16, tw = (w - 3 * gap) / 4; std::vector<float> msgs, cases(14, 0.f), people(14, (float)v.members);
    for (auto& d : s.days) msgs.push_back((float)d[0]); for (int i = 12; i >= 0; i--) people[(size_t)i] = people[(size_t)i + 1] - s.days[(size_t)i + 1][1] + s.days[(size_t)i + 1][2];   // back from today's number
    const int64_t now = _time64(nullptr); int week = 0; for (auto& c : s.cases) { const int64_t ago = (now - c.at) / 86400; if (ago >= 0 && ago < 14) cases[(size_t)(13 - ago)]++; week += ago < 7; }
    struct { const wchar_t* name; wchar_t glyph; Color tone; std::wstring value, sub; const std::vector<float>* line; } top[] = {
        {L"Members", kPeople, g.th.accent2, std::to_wstring(v.members), s.days[13][1] ? L"+" + std::to_wstring(s.days[13][1]) + L" today" : L"in the server", &people},
        {L"Online", kWifi, g.th.ok, std::to_wstring(v.online), std::to_wstring(v.members ? v.online * 100 / v.members : 0) + L"% of all", nullptr},
        {L"Messages", icon::Chat, Hex(0x4DA3FF), s.counted ? std::to_wstring(s.days[13][0]) : L"\u2013", s.counted ? L"today" : L"needs a newer bot", &msgs},
        {L"Cases", icon::Shield, g.th.warn, std::to_wstring(week), L"in 7 days", &cases}};
    y = Heading(x, y, w, L"Server health");
    for (int i = 0; i < 4; i++) {
        const Rect r{x + i * (tw + gap), y, tw, 142}; const auto& c = top[i]; Card(r); Badge({r.x + 16, r.y + 16, 36, 36}, c.glyph, c.tone);
        g.Text({r.x + 62, r.y + 15, r.w - 74, 18}, c.name, kBodyBold, g.th.text); g.Text({r.x + 62, r.y + 34, r.w - 74, 18}, c.sub, kSmall, g.th.sub); g.Text({r.x + 16, r.y + 60, r.w - 32, 34}, c.value, kBig, g.th.text);
        const Rect line{r.x + 16, r.y + 100, r.w - 34, 28}; if (c.line) Spark(line, *c.line, c.tone); else { g.Fill({line.x, line.y + 12, line.w, 8}, g.th.card2, 4); g.Fill({line.x, line.y + 12, std::max(8.f, line.w * std::min(1.f, v.members ? (float)v.online / v.members : 0)), 8}, c.tone, 4); }
    }
    y += 142 + 28;
    const bool two = w > 760; const float left = two ? (w - gap) * 0.66f : w, right = two ? w - gap - left : w, start = y; const int cols = left > 560 ? 3 : 2; const float cw = (left - (cols - 1) * 12) / cols;
    y = Heading(x, y, left, L"Modules");
    for (int i = 1; i <= 9; i++) {
        const Rect r{x + (i - 1) % cols * (cw + 12), y + (i - 1) / cols * 88, cw, 76}; float t; const int n = Used(i); const bool go = Lit(Ui::Id(L"module", i), r, &t); Card(r, t); Badge({r.x + 14, r.y + 20, 36, 36}, kPages[i].glyph, n ? g.th.accent2 : g.th.faint);
        g.Text({r.x + 60, r.y + 18, r.w - 84, 20}, kPages[i].name, kBodyBold, g.th.text); g.Text({r.x + 60, r.y + 39, r.w - 70, 18}, Master(i) ? n ? L"On" : L"Off" : n ? std::to_wstring(n) + L" set up" : L"Not set up", kSmall, g.th.sub); g.Circle(r.R() - 16, r.y + 18, 4, n ? g.th.ok : g.th.faint);
        if (go) GoTo(i);
    }
    y += (9 + cols - 1) / cols * 88 - 12; const float below = y + 28; if (two) y = start; else y = below;
    const float rx = two ? x + left + gap : x; y = Heading(rx, y, right, L"Automation"); auto count = [](std::initializer_list<const char*> kinds) { int n = 0; for (auto& e : s.lists) for (auto k : kinds) n += e.kind == k; return n; };
    struct { const wchar_t *name, *what; wchar_t glyph; int n, page; } autos[] = {{L"Automatic answers", L"To words people write", icon::Chat, count({"auto", "react"}), kListsPage}, {L"Timers", L"Messages every so often", icon::Clock, count({"timer"}), kListsPage}, {L"Counters", L"Channels that show a number", icon::Speed, count({"count"}), kListsPage}, {L"Auto-moderation", L"What can't be written", icon::Filter, Used(4), 4}};
    const float rh = two ? (252.f - 0) / 4 : 63; Card({rx, y, right, rh * 4});
    for (auto& a : autos) {
        const Rect r{rx, y, right, rh}; float t; const bool go = Lit(Ui::Id(a.name), r, &t); if (t > 0) g.Fill(r.Inset(5), Alpha(g.th.hover, t * 0.7f), 10); Badge({r.x + 14, r.y + (rh - 34) / 2, 34, 34}, a.glyph, g.th.accent2);
        g.Text({r.x + 58, r.y + rh / 2 - 19, r.w - 116, 18}, a.name, kBodyBold, g.th.text); g.Text({r.x + 58, r.y + rh / 2, r.w - 116, 18}, a.what, kSmall, g.th.sub); g.Text({r.R() - 64, r.y, 30, r.h}, std::to_wstring(a.n), kBodyBold, a.n ? g.th.accent2 : g.th.faint, kRight); g.Icon({r.R() - 32, r.y, 22, r.h}, icon::FrameFwd, g.th.faint, kIconSmall);
        if (go) GoTo(a.page); y += rh;
    }
    y = std::max(below, y + 28); y = Heading(x, y, w, L"Latest activity"); if (!s.cases.empty() && g.Button(Ui::Id(L"all-cases"), {x + w - 96, y - 42, 96, 32}, L"See all")) GoTo(kCases);
    return CaseList(x, y, w, 5, true);
}
Color Hue(const std::string& id) {   // a server without a picture gets a colour of its own
    uint32_t h = 2166136261u; for (char c : id) { h ^= (unsigned char)c; h *= 16777619u; } static const uint32_t all[] = {0x6D5DFC, 0x3E8BFF, 0x12B5A6, 0xE0569B, 0xF0883E, 0x9B5CF6}; return Hex(all[h % 6]);
}
void ServerFace(Rect r, const Server& v) {
    if (auto it = g_faces.find(v.id); it != g_faces.end()) return g.Image(r, it->second.icon.Get(), 1, true, r.w / 2);
    g.Circle(r.x + r.w / 2, r.y + r.h / 2, r.w / 2, Mix(Hue(v.id), Hex(0), 0.25f)); g.Text(r, v.name.empty() ? L"?" : std::wstring(1, towupper(v.name[0])), r.w > 40 ? kHeading : kSmallBold, Hex(0xFFFFFF), kCenter);
}
std::wstring AddLink();
void Browse(const std::wstring& url);
float Servers(float x, float y, float w) {
    g.TextInput(Ui::Id(L"find-server"), {x, y, 300, 36}, &s.find_server, L"Filter servers"); g.Icon({x + 268, y, 24, 36}, icon::Search, g.th.faint, kIconSmall); y += 56;
    const float gap = 16; const int cols = std::max(2, (int)((w + gap) / (210 + gap))); const float cw = (w - (cols - 1) * gap) / cols, ch = 172, top = 100; int i = 0;
    for (size_t n = 0; n <= s.servers.size(); n++) {
        const bool add = n == s.servers.size(); if (!add && Low(s.servers[n].name).find(Low(s.find_server)) == std::wstring::npos) continue;
        const Rect r{x + i % cols * (cw + gap), y + i / cols * (ch + gap), cw, ch}; i++; float t; const bool go = Lit(Ui::Id(L"server-card", n), r, &t);
        if (add) { g.Fill(r, Alpha(g.th.card, 0.6f), 14); g.Stroke(r, Mix(g.th.line, g.th.accent, t), 14); g.Circle(r.x + cw / 2, r.y + 62, 26, Alpha(g.th.accent, 0.16f + 0.1f * t)); g.Icon({r.x + cw / 2 - 20, r.y + 42, 40, 40}, icon::Add, g.th.accent2); g.Text({r.x + 10, r.y + 104, cw - 20, 20}, L"Add to a server", kBodyBold, g.th.text, kCenter); g.Text({r.x + 10, r.y + 126, cw - 20, 18}, L"Opens Discord", kSmall, g.th.sub, kCenter); if (go) Browse(AddLink()); continue; }
        const Server& v = s.servers[n]; const bool here = (int)n == s.server; Spot(L"server " + v.name, r); Card(r, t);
        const Rect banner{r.x + 1, r.y + 1, cw - 2, top + 14}; if (auto it = g_faces.find(v.id); it != g_faces.end()) g.Image(banner, it->second.soft.Get(), 0.85f, true, 13); else g.Gradient(banner, Hue(v.id), Mix(Hue(v.id), g.th.bg, 0.6f), 13, true);
        g.Gradient({r.x + 1, r.y + 20, cw - 2, top - 20}, Alpha(g.th.card, 0), Mix(g.th.card, g.th.card2, t), 0, true); g.Fill({r.x + 1, r.y + top - 1, cw - 2, 17}, Mix(g.th.card, g.th.card2, t));
        const float rad = 30 + 2 * t; g.Circle(r.x + cw / 2, r.y + 54, rad + 4, Hex(0xFFFFFF, 0.92f)); ServerFace({r.x + cw / 2 - rad, r.y + 54 - rad, rad * 2, rad * 2}, v);
        g.Text({r.x + 16, r.y + 112, cw - 104, 20}, v.name, kBodyBold, g.th.text); g.Text({r.x + 16, r.y + 134, cw - 104, 18}, std::to_wstring(v.members) + (v.members == 1 ? L" member" : L" members"), kSmall, g.th.sub);
        Pill(Ui::Id(L"go", n), {r.R() - 82, r.y + 117, 66, 32}, v.used ? L"Open" : L"Set up", v.used ? g.th.ok : g.th.warn); if (here) g.Stroke(r, g.th.accent, 14, 2);
        if (go) { if (!here) { s.server = (int)n; LoadServer(); } GoTo(kOverview); }
    }
    return y + (i + cols - 1) / cols * (ch + gap);
}
float Commands(float x, float y, float w) {
    g.TextInput(Ui::Id(L"find"), {x, y, 300, 36}, &s.find, L"Find a command"); g.Icon({x + 268, y, 24, 36}, icon::Search, g.th.faint, kIconSmall); y += 56;
    const int cols = std::max(2, (int)((w + 12) / 212)); const float cw = (w - (cols - 1) * 12) / cols; int i = 0;
    for (auto& c : s.commands) {
        if (c.name.find(Low(s.find)) == std::wstring::npos) continue;
        const Rect r{x + i % cols * (cw + 12), y + i / cols * 60, cw, 48}; bool on = !c.off; i++; Card(r);
        g.Text({r.x + 16, r.y, r.w - 76, r.h}, L"," + c.name, kBodyBold, c.off ? g.th.faint : g.th.text);
        if (g.Toggle(Ui::Id(c.name.c_str(), 7), {r.R() - 54, r.y, 40, r.h}, &on)) { c.off = !on; Set("off:all:" + U8(c.name), on ? L"" : L"1"); }
    }
    return y + (i + cols - 1) / cols * 60 + 20;
}
float Lists(float x, float y, float w) {
    static const std::pair<const char*, const wchar_t*> kinds[] = {{"auto", L"Answers to words"}, {"sticky", L"Sticky messages"}, {"timer", L"Timers"}, {"img", L"Picture channels"}, {"count", L"Counters"}, {"lvl", L"Level roles"}, {"keep", L"Sticky roles"}, {"nick", L"Kept nicknames"}, {"alias", L"Aliases"}, {"only", L"Commands for one role"}, {"trust", L"Trusted by antinuke"}, {"ignore", L"Ignored"}, {"custom", L"Own commands"}, {"bait", L"Bait channels"}, {"react", L"Reactions to words"}, {"tag", L"Tags"}};
    bool any = false;
    for (auto& [kind, title] : kinds) {
        bool first = true; Block k{};
        for (auto& e : s.lists) {
            if (e.kind != kind) continue;
            if (first) { g.Text({x, y, w, 24}, title, kHeading, g.th.text); k = Begin(x, y + 36, w); first = false; any = true; }
            const size_t c = e.at.find(':'); std::wstring at = W(e.at), what = e.what; const std::string t = kind;
            if (t == "sticky" || t == "timer" || t == "img" || t == "count" || t == "bait") at = ChanName(e.at);
            if (t == "lvl") { at = L"Level " + at; what = RoleName(U8(what)); }
            if (t == "only") { at = L"," + at; what = RoleName(U8(what)); }
            if (t == "alias") { at = L"," + at; what = L"," + what; } if (t == "custom") at = L"," + at; if (t == "tag") what = W(ParseJson(e.what.empty() ? "{}" : U8(e.what))["text"].s);
            if (t == "keep" && c != std::string::npos) { at = L"Member " + W(e.at.substr(0, c)); what = RoleName(e.at.substr(c + 1)); }
            if (t == "nick" || t == "trust" || t == "ignore") at = (Find(s.channels, e.at) < 0 ? L"Member " : L"Channel ") + W(e.at);
            if (t == "timer") { const size_t a = what.find(L' '), b = what.find(L' ', a + 1); if (b != std::wstring::npos) what = L"Every " + std::to_wstring(_wtoi(what.c_str()) / 60) + L" min: " + what.substr(b + 1); }
            if (t == "img" || t == "trust" || t == "ignore") what.clear();
            const Rect r = RowAt(k, at, what, 100);
            if (g.Button(Ui::Id(W(e.kind + ":" + e.at).c_str()), r, L"Remove")) { Drop(e.kind + ":" + e.at); break; }
        }
        if (!first) y = End(k);
    }
    if (!any) { g.Text({x, y, w, 60}, L"Nothing yet. In Discord: ,autoresponder  ,stickymessage  ,timer  ,counter  ,stickyrole  ,alias", kBody, g.th.sub, kLeft, false, true); y += 60; }
    return y;
}
void Browse(const std::wstring& url) { ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
std::wstring Clip() {
    std::wstring t; if (!OpenClipboard(nullptr)) return t;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto p = (const wchar_t*)GlobalLock(h)) { t = Trim(p); GlobalUnlock(h); }
    CloseClipboard(); return t;
}
void Secret(Rect r, const wchar_t* id, std::wstring& field, bool (*fits)(const std::wstring&), const wchar_t* none) {   // from the clipboard, encrypted, and off the clipboard again. Never shown
    if (g.Button(Ui::Id(id), {r.x, r.y, 142, r.h}, L"Paste")) {
        std::wstring t = Clip(), blob = fits(t) ? BotProtectToken(t) : L"";
        if (blob.empty()) g.Toast(none, true);
        else { field = blob; SaveBot(Ini(), s.bot); if (OpenClipboard(nullptr)) { EmptyClipboard(); CloseClipboard(); } g.Toast(L"Saved, and cleared from the clipboard"); if (s.bot.on) StartBot(); }
        SecureZeroMemory(t.data(), t.size() * sizeof(wchar_t));
    }
    if (g.Button(Ui::Id(id, 1), {r.x + 150, r.y, 150, r.h}, L"Remove", 0, false, !field.empty()))
        g.ShowModal({L"Remove it?", L"It has to be copied again to use it later.", L"Remove", L"Cancel", true, [&field] { field.clear(); SaveBot(Ini(), s.bot); }});
}
std::wstring Version() {   // from the exe itself: only its resources are built with -DPAINT
    static const std::wstring v = [] {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::vector<BYTE> b(GetFileVersionInfoSizeW(exe, nullptr)); VS_FIXEDFILEINFO* f = nullptr; UINT n = 0;
        if (b.empty() || !GetFileVersionInfoW(exe, 0, (DWORD)b.size(), b.data()) || !VerQueryValueW(b.data(), L"\\", (void**)&f, &n)) return std::wstring();
        return std::to_wstring(HIWORD(f->dwFileVersionMS)) + L"." + std::to_wstring(LOWORD(f->dwFileVersionMS)) + L"." + std::to_wstring(HIWORD(f->dwFileVersionLS));
    }();
    return v;
}
// ---------------------------------------------------------------- moving the bot to a server (src/server), so it stays online without this PC
// This PC's time zone the way Linux writes it: "<-06>6<-05>,M3.2.0/2,M11.1.0/2". Reminders and birthdays keep to it there.
std::string Zone(const DYNAMIC_TIME_ZONE_INFORMATION& z) {
    auto name = [](LONG bias) { char b[24]; const LONG a = std::abs(bias); snprintf(b, sizeof b, a % 60 ? "<%c%02ld%02ld>" : "<%c%02ld>", bias > 0 ? '-' : '+', a / 60, a % 60); return std::string(b); };
    auto off = [](LONG bias) { char b[24]; const LONG a = std::abs(bias); snprintf(b, sizeof b, a % 60 ? "%s%ld:%02ld" : "%s%ld", bias < 0 ? "-" : "", a / 60, a % 60); return std::string(b); };
    auto day = [](const SYSTEMTIME& t) { char b[48]; snprintf(b, sizeof b, t.wMinute ? ",M%d.%d.%d/%d:%02d" : ",M%d.%d.%d/%d", t.wMonth, t.wDay, t.wDayOfWeek, t.wHour, t.wMinute); return std::string(b); };
    const LONG std_ = z.Bias + z.StandardBias, dst = z.Bias + z.DaylightBias; std::string o = name(std_) + off(std_);
    return z.StandardDate.wMonth && z.DaylightDate.wMonth ? o + name(dst) + off(dst) + day(z.DaylightDate) + day(z.StandardDate) : o;
}
std::string NewKey() { BYTE b[32]; std::string o; if (BCryptGenRandom(nullptr, b, sizeof b, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return o; for (BYTE c : b) { char h[3]; snprintf(h, 3, "%02x", c); o += h; } return o; }
bool RunHidden(std::wstring cmd, DWORD ms) {
    STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; DWORD rc = 1; if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
    if (WaitForSingleObject(pi.hProcess, ms) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &rc); else TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); return !rc;
}
std::wstring Package() { return ExeDir() + L"\\uninstall.exe"; }   // the installer keeps the server's program in itself, and a copy of it stays here to uninstall
bool HasPackage() { static const bool has = [] { const HMODULE m = LoadLibraryExW(Package().c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE); const bool h = m && FindResourceW(m, MAKEINTRESOURCEW(2), (LPCWSTR)RT_RCDATA); if (m) FreeLibrary(m); return h; }(); return has; }
// The server's program with this bot in it, as one zip: its token and key, what it remembers, and the pictures it needs. What went wrong, or "".
std::wstring SaveServer(const std::wstring& package, const std::wstring& paint, const std::string& key, const std::wstring& zip) {
    namespace fs = std::filesystem; std::error_code e; const BotConfig bot = LoadBot(paint + L"\\paint.ini"); std::string token = BotUnprotectToken(bot.token), val = BotUnprotectToken(bot.val_key);
    if (token.empty()) return L"The bot on this PC has no token yet."; if (key.size() < 32) return L"Windows couldn't make a key. Try again.";
    const HMODULE m = LoadLibraryExW(package.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE); const HRSRC r = m ? FindResourceW(m, MAKEINTRESOURCEW(2), (LPCWSTR)RT_RCDATA) : nullptr; if (!r) { if (m) FreeLibrary(m); return L"The server's files are missing. Install the dashboard again."; }
    const std::wstring dir = TempFile(L""), base = dir + L".zip"; bool ok = WriteAll(base, std::string((const char*)LockResource(LoadResource(m, r)), SizeofResource(m, r))); FreeLibrary(m); fs::create_directories(dir, e);
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); const std::wstring tar = L"\"" + std::wstring(sys) + L"\\tar.exe\" ";
    ok = ok && RunHidden(tar + L"-xf \"" + base + L"\" -C \"" + dir + L"\"", 120000) && There(dir + L"\\start.sh");
    if (ok) {
        DYNAMIC_TIME_ZONE_INFORMATION z{}; GetDynamicTimeZoneInformation(&z);
        ok = WriteAll(dir + L"\\paint.ini", "[Server]\ntoken=" + token + "\nvalorant_key=" + val + "\nkey=" + key + "\ntz=" + Zone(z) + "\n");
        if (There(paint + L"\\bot.json")) ok = ok && CopyFileW((paint + L"\\bot.json").c_str(), (dir + L"\\bot.json").c_str(), FALSE);   // giveaways, tickets, settings, levels
        for (auto d : {L"\\cards", L"\\backups"}) if (There(paint + d)) { fs::copy(paint + d, dir + d, fs::copy_options::recursive, e); ok = ok && !e; }
        fs::create_directories(dir + L"\\cache", e); int n = 0;
        for (auto a : {L"flowers", L"koi", L"eye"}) {   // ,art is drawn on this PC
            const std::wstring f = std::wstring(L"\\cache\\art2-") + a + L".gif", from = paint + f; const std::wstring draw = L"\"" + paint + L"\\paint.exe\" --art " + std::to_wstring(n++) + L" \"" + dir + f + L"\"";
            if (!There(from) || !CopyFileW(from.c_str(), (dir + f).c_str(), FALSE)) RunHidden(draw, 120000);
        }
        DeleteFileW(zip.c_str()); ok = ok && RunHidden(tar + L"-a -cf \"" + zip + L"\" -C \"" + dir + L"\" .", 180000) && There(zip);
    }
    SecureZeroMemory(token.data(), token.size()); SecureZeroMemory(val.data(), val.size()); fs::remove_all(dir, e); DeleteFileW(base.c_str());
    return ok ? L"" : L"The files couldn't be saved. Is the disk full?";
}
void Save() {
    PWSTR p = nullptr; if (SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &p)) return; const std::wstring zip = std::wstring(p) + L"\\paint-server.zip"; CoTaskMemFree(p);
    if (s.key.empty()) { s.key = NewKey(); SaveHost(); }
    s.saving = true;
    std::thread([zip, key = s.key] {
        const std::wstring bad = SaveServer(Package(), Paint(), key, zip);
        auto* a = new Answer{[zip](const J& x) { s.saving = false; if (!x["error"].s.empty()) return g.Toast(W(x["error"].s), true); g.Toast(L"Saved as paint-server.zip in Downloads"); ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + zip + L"\"").c_str(), nullptr, SW_SHOWNORMAL); }, "{\"error\":" + Jw(bad) + "}"};
        if (!PostMessageW(g_wnd, WM_APP, 0, (LPARAM)a)) delete a;
    }).detach();
}
std::string Address(const std::wstring& typed) {   // "name.apps.bot-hosting.cloud/" -> "https://name.apps.bot-hosting.cloud", or ""
    std::string t = U8(Low(Trim(typed))); if (t.rfind("https://", 0) == 0) t.erase(0, 8); t = t.substr(0, t.find('/'));
    return t.find('.') == std::string::npos || t.size() > 200 || t.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-.") != std::string::npos ? "" : "https://" + t;
}
void Join() {   // the bot on this PC goes off as soon as the one on the server is online: two at once would answer everything twice
    const std::string host = Address(s.address); if (host.empty()) return g.Toast(L"That isn't an address. It looks like https://name.apps.bot-hosting.cloud", true); if (s.key.empty()) return g.Toast(L"Save the server files first: the key is made then", true);
    s.joining = true;
    auto then = [host](const J& a) {
        s.joining = false; if (!a["error"].s.empty() || a["status"].t != J::Str) return g.Toast(W(a["error"].s.empty() ? "That isn't paint" : a["error"].s), true);
        if (a["status"].s.rfind("Online as ", 0)) return g.Toast(L"It answers, but isn't online yet: " + W(a["status"].s), true);
        s.host = host; s.address.clear(); SaveHost(); if (s.bot.on) { s.bot.on = false; SaveBot(Ini(), s.bot); } s.status.clear(); Now(W(a["status"].s)); g.Toast(L"Connected. The bot runs on the server now");
    };
#ifdef TD_SELFTEST
    if (g_fake) return then(ParseJson(g_fake(host)));
#endif
    std::thread([host, key = s.key, then] { auto* a = new Answer{then, Post(host, key, "{\"do\":\"status\"}")}; if (!PostMessageW(g_wnd, WM_APP, 0, (LPARAM)a)) delete a; }).detach();
}
float ServerRows(float x, float y, float w) {   // under the Bot page while the bot is on this PC
    y = Heading(x, y, w, L"Run it without this PC"); Block k = Begin(x, y, w); Rect r{};
    if (HasPackage() && !s.bot.token.empty()) {
        r = RowAt(k, L"1. Save the server files", L"One zip in Downloads with the bot, its settings and its token. Don't share it, and delete it once it's uploaded.", 150);
        if (g.Button(Ui::Id(L"save"), r, s.saving ? L"Saving..." : L"Save", 0, true, !s.saving)) Save();
        r = RowAt(k, L"2. Upload it", L"At Bot-Hosting (free): a new deployment, type C++, with the zip. Start it, then press Activate domains under Domains. If it doesn't start: Startup, Override, sh start.sh", 150);
        if (g.Button(Ui::Id(L"hosting"), r, L"Open")) Browse(L"https://bot-hosting.net/");
    }
    r = RowAt(k, HasPackage() && !s.bot.token.empty() ? L"3. Connect" : L"Connect", L"Paste the address from Domains. This PC's bot goes off once the other one is online.", 420);
    g.TextInput(Ui::Id(L"address"), {r.x, r.y, 300, r.h}, &s.address, L"https://name.apps.bot-hosting.cloud"); if (g.Button(Ui::Id(L"join"), {r.x + 310, r.y, 110, r.h}, s.joining ? L"Asking..." : L"Connect", 0, true, !s.joining && !s.address.empty())) Join();
    return End(k);
}
float BotPage(float x, float y, float w) {
    const std::wstring app = W(DiscordAppId()), add = L"https://discord.com/oauth2/authorize?client_id=" + app;
    Block k = Begin(x, y, w);
    Rect r{};
    if (Hosted()) {
        RowAt(k, L"Bot", s.status + (s.version.empty() ? L"" : L"  \u00b7  paint " + s.version + L", " + std::to_wstring(s.memory) + L" MB"), 40);
        r = RowAt(k, L"Server", W(s.host), 150);
        if (g.Button(Ui::Id(L"leave"), r, L"Disconnect")) g.ShowModal({L"Disconnect from the server?", L"The bot keeps running there. To use the one on this PC again, stop that one first: two at once answer everything twice.", L"Disconnect", L"Cancel", true, [] { s.host.clear(); SaveHost(); Poll(); }});
        r = RowAt(k, L"Renew the free plan", L"Every 4 days, by hand: Billing > Renew. It opens 3 days before the end. Without it the bot stops, and 3 days later its files go.", 150);
        if (g.Button(Ui::Id(L"renew"), r, L"Open")) Browse(L"https://bot-hosting.net/");
        if (There(Paint() + L"\\uninstall.exe") && Paint() != ExeDir()) { r = RowAt(k, L"paint on this PC", L"It's off. Without it, tone deaf answers /post, /list and /game with the clips on this PC.", 150); if (g.Button(Ui::Id(L"gone"), r, L"Remove")) ShellExecuteW(nullptr, L"open", (Paint() + L"\\uninstall.exe").c_str(), L"/uninstall", nullptr, SW_SHOWNORMAL); }
    }
    else if (There(Paint() + L"\\paint.exe")) {
    r = RowAt(k, L"Bot", s.status, 40);
    if (bool on = s.bot.on; g.Toggle(Ui::Id(L"on"), r.Right(40), &on)) { s.bot.on = on; SaveBot(Ini(), s.bot); if (on) StartBot(); Poll(); }
    r = RowAt(k, L"Bot token", s.bot.token.empty() ? L"Developer Portal > Bot > Reset Token, copy it, then press Paste." : L"Saved and encrypted for this Windows account.");
    Secret(r, L"token", s.bot.token, [](const std::wstring& t) { return t.size() >= 50 && t.size() <= 120 && std::count(t.begin(), t.end(), L'.') == 2 && std::all_of(t.begin(), t.end(), [](wchar_t c) { return iswalnum(c) || c == L'.' || c == L'_' || c == L'-'; }); }, L"There's no bot token on the clipboard");
    r = RowAt(k, L"Valorant key", s.bot.val_key.empty() ? L"For ,val: a free HenrikDev key that starts with HDEV-." : L"Saved and encrypted.");
    Secret(r, L"val", s.bot.val_key, [](const std::wstring& t) { return t.rfind(L"HDEV-", 0) == 0 && t.size() < 80 && std::all_of(t.begin(), t.end(), [](wchar_t c) { return iswalnum(c) || c == L'-'; }); }, L"There's no HenrikDev key on the clipboard");
    }
    r = RowAt(k, L"Add the bot", L"To a server, or to your account for the / commands in any chat.");
    if (g.Button(Ui::Id(L"add"), {r.x, r.y, 142, r.h}, L"Add to a server")) Browse(AddLink());
    if (g.Button(Ui::Id(L"apps"), {r.x + 150, r.y, 150, r.h}, L"Add to my apps")) Browse(add + L"&scope=applications.commands&integration_type=1");
    r = RowAt(k, L"Developer Portal", L"The bot's own page at Discord.");
    if (g.Button(Ui::Id(L"portal"), {r.x + 150, r.y, 150, r.h}, L"Open")) Browse(L"https://discord.com/developers/applications/" + app + L"/bot");
    y = End(k); if (!Hosted()) y = ServerRows(x, y + 10, w);
    g.Text({x, y, w, 18}, (There(ExeDir() + L"\\paint.exe") ? L"paint " : L"paint dashboard ") + Version(), kSmall, g.th.faint);
    return y + 30;
}

std::wstring AddLink() { return L"https://discord.com/oauth2/authorize?client_id=" + W(DiscordAppId()) + L"&integration_type=0&scope=bot+applications.commands&permissions=" + std::to_wstring(kBotRights); }
constexpr float kSide = 244, kTop = 96;
void Sidebar(float h) {
    g.Fill({0, 0, kSide, h}, Alpha(g.th.side, 0.82f)); g.Line(kSide - 0.5f, 0, kSide - 0.5f, h, g.th.line);
    g.Gradient({20, 20, 34, 34}, g.th.accent, g.th.accent2, 10, true); g.Icon({20, 20, 34, 34}, icon::Color, Hex(0xFFFFFF), kIconSmall); g.Text({64, 20, 60, 34}, L"paint", kHeading, g.th.text); g.Text({64 + g.TextWidth(L"paint", kHeading) + 5, 20, 80, 34}, L"bot", kHeading, g.th.accent2);
    static const int order[] = {kServers, kOverview, -1, 1, 2, 3, 4, 5, 6, 7, 8, 9, -2, kCommands, kListsPage, kCases, kBot}; const bool promo = !Hosted() && h > 800; const float step = std::clamp((h - 72 - 2 * 28 - (promo ? 138.f : 50.f)) / 15, 28.f, 38.f); float y = 72;
    for (int i : order) {
        if (i < 0) { g.Text({24, y + 8, kSide - 48, 18}, i == -1 ? L"MODULES" : L"MANAGE", kSmallBold, g.th.faint); y += 28; continue; }
        const Rect r{12, y, kSide - 24, step - 3}; const bool on = s.page == i, hv = g.Hover(r); const float t = g.Anim(Ui::Id(L"nav", i), hv && !on ? 1.f : 0.f); y += step; Spot(kPages[i].name, r);
        const char* m = Master(i); const Rect sw{r.R() - 48, r.y, 40, r.h}; const bool onsw = m && s.loaded && g.Hover(sw);
        if (on) g.Gradient(r, g.th.accent, Mix(g.th.accent, g.th.accent2, 0.45f), 10); else if (t > 0) g.Fill(r, Alpha(g.th.hover, 0.6f * t), 10);
        if (hv) g.hand = true; const Color c = on ? Hex(0xFFFFFF) : Mix(g.th.sub, g.th.text, t);
        g.Icon({r.x + 10, r.y, 20, r.h}, kPages[i].glyph, on ? c : Mix(g.th.accent2, g.th.sub, 0.5f), kIconSmall); g.Text({r.x + 42, r.y, r.w - 96, r.h}, kPages[i].name, on ? kBodyBold : kBody, c);
        if (hv && g.pressed && !on && !onsw) GoTo(i);
        if (i >= 1 && i <= 9 && s.loaded) {
            if (!m) g.Circle(r.R() - 28, r.y + r.h / 2, 3.5f, Used(i) ? g.th.ok : on ? Hex(0xFFFFFF, 0.4f) : g.th.line);
            else { bool v = s.values[m] == L"1"; if (on) g.Fill({sw.x - 2, sw.y + sw.h / 2 - 13, 44, 26}, Alpha(g.th.bg, 0.35f), 13); if (onsw) g.Tooltip(i == 5 ? L"Antinuke" : kPages[i].name + std::wstring(L" on or off")); if (g.Toggle(Ui::Id(L"master", i), sw, &v)) Set(m, v ? L"1" : L"0"); }
        }
    }
    if (promo) {   // the bot on this PC goes off with it: the way out
        const Rect r{12, h - 130, kSide - 24, 80}; float t; const bool go = Lit(Ui::Id(L"promo"), r, &t); g.Gradient(r, Hex(0x12A67C), Hex(0x2FD69B), 14); if (t > 0) g.Fill(r, Hex(0xFFFFFF, 0.08f * t), 14);
        g.Icon({r.x + 12, r.y + 20, 36, 40}, icon::Network, Hex(0x04271C)); g.Text({r.x + 56, r.y + 18, r.w - 64, 20}, L"Always online", kBodyBold, Hex(0x04271C)); g.Text({r.x + 56, r.y + 39, r.w - 64, 20}, L"Run it without this PC", kSmall, Hex(0x04271C)); if (go) { GoTo(kBot); s.scroll = 9999; }
    }
    g.Circle(26, h - 24, 4, Online() ? g.th.ok : On() ? g.th.warn : g.th.faint);
    g.Text({40, h - 34, kSide - 52, 20}, Online() ? Hosted() ? L"Online, on a server" : L"Online, on this PC" : On() ? L"Not online" : L"Off", kSmall, g.th.sub);
}
void TopBar(float x, float w) {
    const auto& p = kPages[s.page]; const float chip = 220;
    float rx = x + w;
    if (s.page != kServers && s.server >= 0) {   // which server this is, and the others
        const Rect r{rx - chip, 28, chip, 42}; std::vector<std::wstring> names; for (auto& v : s.servers) names.push_back(v.name); int at = s.server;
        if (g.Dropdown(Ui::Id(L"server"), r, {names.begin(), names.end()}, &at) && at != s.server) { s.server = at; s.scroll = 0; g.focus = 0; LoadServer(); }
        rx -= chip + 40; ServerFace({rx, 31, 36, 36}, s.servers[s.server]); rx -= 12;
    }
    if (Online()) { const Rect a{rx - 38, 32, 34, 34}; if (g.IconButton(Ui::Id(L"again"), a, icon::Refresh, L"Look again")) LoadServers(); rx = a.x - 8; }
    const std::wstring t = Online() ? L"Bot online" : On() ? L"Not online" : L"Bot off"; const float tw = g.TextWidth(t, kSmallBold) + 36; const Rect c{rx - tw, 35, tw, 28}; const Color tone = Online() ? g.th.ok : On() ? g.th.warn : g.th.faint; g.Fill(c, Alpha(tone, 0.12f), 14); g.Circle(c.x + 15, c.y + 14, 4, tone); g.Text({c.x + 26, c.y, tw - 30, c.h}, t, kSmallBold, tone);
    const float room = c.x - x - 16; g.Text({x, 24, room, 34}, s.page == kServers ? L"Select a server" : p.name, kTitle, g.th.text); g.Text({x, 60, room, 18}, p.about, kSmall, g.th.sub);
}
void Render() {
    if (!g.BeginFrame()) { g.ClearInput(); return; }
    const float W_ = g.Width(), H = g.Height(), w = std::min(W_ - kSide - 72, 1180.f), x = kSide + std::max(36.f, (W_ - kSide - w) / 2); const auto& p = kPages[s.page];
    Glow(W_ - 120, 40, 620, Alpha(g.th.accent, 0.20f)); Glow(kSide + 60, H + 80, 520, Alpha(g.th.accent, 0.10f));
    Sidebar(H); TopBar(x, w);
    const Rect area{kSide, kTop, W_ - kSide, H - kTop};
    if (g.Hover(area) && g.wheel) s.scroll -= g.wheel * 70;
    s.scroll = std::clamp(s.scroll, 0.f, std::max(0.f, s.tall - area.h));
    g.PushClip(area); g.PushOffset(0, area.y - s.scroll);
    float y = 8;
    if (s.page == kBot) y = BotPage(x, y, w);
    else if (s.page == kServers && Online() && !s.servers.empty()) y = Servers(x, y, w);
    else if (!s.loaded) {
        const bool wait = Online() && s.error.empty(); const std::wstring t = !s.error.empty() ? s.error : wait ? L"Asking the bot..." : !On() && s.status == L"Off" ? L"The bot is off. Turn it on to manage its servers." : s.status;
        const Rect r{x, y, w, wait ? 80.f : 132.f}; Card(r); Badge({r.x + 20, r.y + 22, 36, 36}, wait ? icon::Clock : icon::Info, wait ? g.th.accent2 : g.th.warn); g.Text({r.x + 72, r.y + 20, w - 92, 40}, t, kBody, g.th.text, kLeft, true, true);
        if (!wait && g.Button(Ui::Id(L"go"), {r.x + 72, r.y + 78, 150, 34}, Online() ? L"Try again" : L"Open Bot", 0, true)) { if (Online()) LoadServers(); else GoTo(kBot); }
        y = r.B() + 20;
    }
    else if (s.page == kOverview) y = Overview(x, y, w);
    else if (s.page == kCommands) y = Commands(x, y, w);
    else if (s.page == kListsPage) y = Lists(x, y, w);
    else if (s.page == kCases) y = CaseList(x, y, w, 200);
    else y = Fields(p.name, x, y, w);
    g.PopOffset(); g.PopClip();
    s.tall = y + 12;
    if (s.tall > area.h) { const float bar = area.h * area.h / s.tall; g.Fill({W_ - 9, area.y + (area.h - bar) * s.scroll / (s.tall - area.h), 5, bar}, Alpha(g.th.accent2, 0.35f), 3); }
    g.EndFrame(); g.ClearInput();
    if (const int ms = g.NextFrameMs(); ms >= 0) SetTimer(g_wnd, 1, std::max(1, ms), nullptr);
}

LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto mouse = [&] { const float k = 96.f / std::max(1.f, g.Dpi()); g.mx = GET_X_LPARAM(l) * k; g.my = GET_Y_LPARAM(l) * k; Redraw(); };
    auto held = [&] { g.ctrl = GetKeyState(VK_CONTROL) & 0x8000; g.shift = GetKeyState(VK_SHIFT) & 0x8000; };
    switch (m) {
    case WM_MOUSEMOVE: { mouse(); TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); return 0; }
    case WM_MOUSELEAVE: if (!g.down) { g.mx = g.my = -1; Redraw(); } return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: mouse(); g.down = g.pressed = true; SetCapture(h); return 0;
    case WM_LBUTTONUP: mouse(); g.down = false; g.released = true; ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: if ((HWND)l != h) g.down = false; return 0;
    case WM_MOUSEWHEEL: g.wheel += GET_WHEEL_DELTA_WPARAM(w) / 120.f; Redraw(); return 0;
    case WM_KEYDOWN: g.keys.push_back((UINT)w); held(); Redraw(); return 0;
    case WM_KEYUP: held(); return 0;
    case WM_CHAR: if (w >= 32) { g.chars.push_back((wchar_t)w); Redraw(); } return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(LoadCursorW(nullptr, g.hand ? IDC_HAND : IDC_ARROW)); return TRUE; } break;
    case WM_SIZE: g.Resize(); Redraw(); return 0;
    case WM_DPICHANGED: { const RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); g.Resize(); return 0; }
    case WM_GETMINMAXINFO: { const float k = GetDpiForWindow(h) / 96.f; ((MINMAXINFO*)l)->ptMinTrackSize = {(LONG)(1000 * k), (LONG)(680 * k)}; return 0; }
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); Render(); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: if (w == 1) { KillTimer(h, 1); Redraw(); } else if (!IsIconic(h)) Poll(); return 0;
    case WM_APP: { std::unique_ptr<Answer> a((Answer*)l); a->then(ParseJson(a->text)); Redraw(); return 0; }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
bool Open(bool show) {
    const std::wstring name = DashClass(ExeDir()); HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{sizeof wc}; wc.style = CS_DBLCLKS; wc.lpfnWndProc = Proc; wc.hInstance = inst; wc.lpszClassName = name.c_str(); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1)); wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);
    POINT pt; GetCursorPos(&pt); MONITORINFO mi{sizeof mi}; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY), &mi); const RECT& a = mi.rcWork;
    g_wnd = CreateWindowExW(0, name.c_str(), L"paint", WS_OVERLAPPEDWINDOW, a.left, a.top, 1180, 800, nullptr, nullptr, inst, nullptr);
    if (!g_wnd) return false;
    if (show) { const float k = GetDpiForWindow(g_wnd) / 96.f; const int cw = std::min<int>(1320 * k, a.right - a.left - 40), ch = std::min<int>(860 * k, a.bottom - a.top - 40); SetWindowPos(g_wnd, nullptr, (a.left + a.right - cw) / 2, (a.top + a.bottom - ch) / 2, cw, ch, SWP_NOZORDER | SWP_NOACTIVATE); }
    BOOL dark = TRUE; DwmSetWindowAttribute(g_wnd, 20 /* dark title bar */, &dark, sizeof dark);
    const COLORREF bar = RGB(0x0B, 0x0B, 0x17); DwmSetWindowAttribute(g_wnd, 35 /* its colour: the window's own */, &bar, sizeof bar);
    if (!g.Init(g_wnd)) return false;
    g.th = Violet(); g.SetHeadFont(1); return true;
}
}  // namespace

int Dashboard() {
    if (HWND there = FindWindowW(DashClass(ExeDir()).c_str(), nullptr)) { if (IsIconic(there)) ShowWindow(there, SW_RESTORE); SetForegroundWindow(there); return 0; }
    LoadHost(); s.page = kServers;
    if (!Open(true)) { MessageBoxW(nullptr, L"The dashboard couldn't start its graphics. Update the graphics driver and try again.", L"paint", MB_ICONERROR); return 1; }
    Poll();
    SetTimer(g_wnd, 2, 1500, nullptr);
    ShowWindow(g_wnd, SW_SHOW); SetForegroundWindow(g_wnd);
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) { TranslateMessage(&m); DispatchMessageW(&m); }
    g_faces.clear(); g.Shutdown();
    return 0;
}

#ifdef TD_SELFTEST
// Every page in a window that is never shown, as pictures in dir, with a made-up server; then a few clicks, and what they send. The pipe is tried for real. "" = passed.
std::string DashTest(const std::wstring& dir) {
    const std::wstring pipe = Pipe() + L".test";
    std::thread([pipe] { BotServe(pipe); }).detach();
    for (int i = 0; i < 50 && !WaitNamedPipeW(pipe.c_str(), 100); i++) Sleep(20);
    if (const std::string a = Request(pipe, "{\"do\":\"servers\",\"value\":\"" + std::string(100000, 'x') + "\"}"); W(ParseJson(a)["error"].s).empty()) return "the pipe: " + a.substr(0, 200);
    if (Request(pipe, "not json").find("error") == std::string::npos) return "the pipe took nonsense";

    std::vector<std::string> sent; bool refuse = false;
    const std::string server = R"({"days":[[-13,40,1,0],[-12,64,2,0],[-11,52,0,1],[-10,90,3,0],[-9,120,1,1],[-8,84,0,0],[-7,70,2,0],[-6,110,4,1],[-5,160,2,0],[-4,140,1,0],[-3,95,0,2],[-2,130,3,0],[-1,180,5,0],[0,146,2,0]],"made":{"Tickets":1,"Voice":0},"id":"900000000000000001","roles":[{"id":"200000000000000001","name":"Member","at":1},{"id":"200000000000000002","name":"Moderator","at":5}],"channels":[{"id":"300000000000000002","name":"mod-log","at":2},{"id":"300000000000000001","name":"general","at":1}],
        "values":{"welcome.channel":"300000000000000001","welcome.text":"Welcome to **{server}**, {user}!","goodbye.text":"**{name}** left.","log.mod":"300000000000000002","filter.invites":"1","filter.mentions":"5","antinuke":"1","antinuke.limit":"3","antinuke.punish":"strip","raid.joins":"0","raid.age":"0","raid.action":"kick","star.count":"3","star.emoji":"\u2b50","snipe":"1","warn.limit":"0","log.voice":"300000000000000009"},
        "cases":[{"n":12,"what":"Ban","user":"100000000000000012","name":"spammer","mod":"1","why":"posting the same link in every channel","at":1766600000},{"n":11,"what":"Warning","user":"100000000000000013","name":"ann","mod":"1","why":"","at":1766500000}],
        "lists":[{"kind":"auto","at":"ip","what":"The address is play.example.com"},{"kind":"timer","at":"300000000000000001","what":"7200 1766700000 Read the rules"},{"kind":"tag","at":"rules","what":"{\"by\":\"1\",\"text\":\"Be nice\"}"},{"kind":"bait","at":"300000000000000001","what":"softban"},{"kind":"custom","at":"site","what":"example.com"},{"kind":"lvl","at":"5","what":"200000000000000001"},{"kind":"keep","at":"100000000000000013:200000000000000001","what":"1"}],
        "commands":[{"name":"ban"},{"name":"kick"},{"name":"warn"},{"name":"song","off":true},{"name":"autoresponder"},{"name":"leaderboard"}]})";
    g_fake = [&](const std::string& q) -> std::string {
        sent.push_back(q); const J a = ParseJson(q);
        if (a["do"].s == "servers") return R"({"servers":[{"id":"900000000000000001","name":"Test server","members":128,"online":41,"icon":"a","used":true},{"id":"900000000000000002","name":"Night shift","members":1204,"online":310,"used":true},{"id":"900000000000000003","name":"The long name of a server","members":12,"online":3,"icon":"b"},{"id":"900000000000000004","name":"Clips","members":56,"online":9}]})";
        return a["do"].s == "server" ? server : refuse ? R"({"error":"That's a number from **0** to 50."})" : "{\"value\":" + Js(a["value"].s) + "}";
    };
    {   // moving to a server: the time zone, the address, the zip
        DYNAMIC_TIME_ZONE_INFORMATION z{}; z.Bias = 360; z.DaylightBias = -60; z.StandardDate = {0, 11, 0, 1, 2}; z.DaylightDate = {0, 3, 0, 2, 2};
        if (Zone(z) != "<-06>6<-05>5,M3.2.0/2,M11.1.0/2") return "the time zone: " + Zone(z); z = {}; z.Bias = -330; if (Zone(z) != "<+0530>-5:30") return "a time zone without summer time: " + Zone(z);
        if (Address(L" Name-1.apps.bot-hosting.cloud/x ") != "https://name-1.apps.bot-hosting.cloud" || Address(L"https://a.b") != "https://a.b" || !Address(L"http://a.b").empty() || !Address(L"nothing").empty() || !Address(L"a.b@evil.com").empty() || !Address(L"a.b:80").empty()) return "reads an address wrong";
        if (NewKey().size() != 64 || NewKey() == NewKey()) return "a key that isn't random";
        if (HasPackage()) {
            namespace fs = std::filesystem; std::error_code e; const std::wstring at = TempFile(L""), paint = at + L"\\paint", zip = at + L"\\out.zip", in = at + L"\\in"; for (auto d : {paint + L"\\cards", paint + L"\\cache", in}) fs::create_directories(d, e);
            SaveBot(paint + L"\\paint.ini", {true, BotProtectToken(L"MTU4.abc.def"), L""}); WriteAll(paint + L"\\bot.json", "{\"guilds\":[\"1\"]}"); WriteAll(paint + L"\\cards\\1.img", "x"); for (auto a : {L"flowers", L"koi", L"eye"}) WriteAll(paint + L"\\cache\\art2-" + a + L".gif", "GIF");
            const std::wstring no = SaveServer(Package(), paint, std::string(64, 'k'), zip); wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); RunHidden(L"\"" + std::wstring(sys) + L"\\tar.exe\" -xf \"" + zip + L"\" -C \"" + in + L"\"", 60000);
            const std::string ini = ReadAll(in + L"\\paint.ini"); const bool ok = no.empty() && ini.rfind("[Server]\ntoken=MTU4.abc.def\nvalorant_key=\nkey=" + std::string(64, 'k') + "\ntz=<", 0) == 0 && ReadAll(in + L"\\bot.json").find("\"1\"") != std::string::npos && There(in + L"\\cards\\1.img") && There(in + L"\\cache\\art2-koi.gif") && There(in + L"\\start.sh") && There(in + L"\\paint-server") && There(in + L"\\lib\\ca.pem");
            if (const wchar_t* keep = _wgetenv(L"PAINT_TEST_ZIP")) CopyFileW(zip.c_str(), keep, FALSE);   // to try it on a real Linux
            fs::remove_all(at, e); if (!ok) return "the server files: " + U8(no) + " " + ini.substr(0, 60);
        }
    }
    if (_wgetenv(L"PAINT_TEST_SERVER")) {   // src/server, running with that zip in a Linux machine on this PC
        const std::string at = U8(_wgetenv(L"PAINT_TEST_SERVER")), key(64, 'k'); const J a = ParseJson(Post(at, key, "{\"do\":\"status\"}"));
        if (a["version"].s.empty() || a["memory"].n < 5 || a["status"].s.find("token doesn't work") == std::string::npos) return "the server's status: " + a["status"].s + a["error"].s;
        if (ParseJson(Post(at, std::string(64, 'x'), "{\"do\":\"status\"}"))["error"].s.find("key") == std::string::npos) return "the server takes any key";
        if (ParseJson(Post(at, key, "{\"do\":\"servers\",\"value\":\"" + std::string(200000, 'x') + "\"}"))["error"].s.empty()) return "a long question to the server";
        if (const std::string e = ParseJson(Post("https://example.com", key, "{}"))["error"].s; e.find("not with paint (") == std::string::npos) return "another site over HTTPS: " + e;
        if (const std::string e = ParseJson(Post("https://nothing.invalid", key, "{}"))["error"].s; e.find("didn't answer") == std::string::npos) return "no such site: " + e;
    }
    if (!Open(false)) return "no window";
    auto frames = [&](int n) { for (int i = 0; i < n; i++) { for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m); Render(); Sleep(16); } };
    auto shoot = [&](const std::wstring& name) { frames(4); g.capture_next = true; Render(); if (g.captured.empty()) return false; SaveImage(dir + L"\\" + name + L".png", g.captured.data(), g.captured_w, g.captured_h, g.captured_w * 4, false, 0); g.captured.clear(); return true; };
    auto click = [&](float x, float y) { g.mx = x; g.my = y; g.pressed = g.down = true; Render(); g.down = false; g.released = true; Render(); frames(2); };
    g.th.motion = 0;
    s.status = L"Off"; if (!shoot(L"off")) return "no picture";
    s.status = L"Online as paint."; s.bot.on = true; LoadServers();
    for (int n : {1, 3}) {   // made-up pictures for two of them
        std::vector<uint8_t> px(64 * 64 * 4); for (int i = 0; i < 64 * 64; i++) { const int a = i % 64, b = i / 64; const bool in = (a - 32) * (a - 32) + (b - 32) * (b - 32) < 300; px[i * 4] = (uint8_t)(n == 1 ? 210 : 40 + b); px[i * 4 + 1] = (uint8_t)(in ? 230 : n == 1 ? 60 + a : 120); px[i * 4 + 2] = (uint8_t)(in ? 250 : n == 1 ? 40 + b * 2 : 220); px[i * 4 + 3] = 255; }
        const std::wstring f = TempFile(L".png"); SaveImage(f, px.data(), 64, 64, 256, false, 0); ShowIcon("90000000000000000" + std::to_string(n), f); DeleteFileW(f.c_str());
    }
    if (g_faces.size() != 2 || s.servers.size() != 4 || !s.servers[0].used || s.servers[2].used || s.days[13][0] != 146 || s.days[0][1] != 1 || !s.counted || s.made["Tickets"] != 1) return "the pictures or the numbers weren't read";
    if (!s.loaded || s.channels.size() != 2 || s.channels[0].name != L"general" || s.values["antinuke"] != L"1") return "the server wasn't read";
    for (int i = 0; i < (int)std::size(kPages); i++) { s.page = i; s.scroll = 0; shoot(std::to_wstring(i) + L"-" + Low(kPages[i].name)); g.mx = g.my = -1; }
    // the first toggle on Filters is Block invites, which is on. A click turns it off, and it stays on when the bot says no
    s.page = 4; s.scroll = 0; frames(3); auto mid = [](const wchar_t* name, bool in_page) { const Rect r = g_spots[name]; return std::pair{r.x + r.w / 2, r.y + r.h / 2 + (in_page ? kTop - s.scroll : 0)}; }; const auto [tx, ty] = mid(L"filter.invites", true);
    sent.clear(); click(tx, ty); if (sent.size() != 1 || sent[0] != R"({"do":"set","id":"900000000000000001","key":"filter.invites","value":"0"})" || s.values["filter.invites"] != L"0") return "a toggle sends " + (sent.empty() ? "nothing" : sent[0]);
    refuse = true; click(tx, ty); if (s.values["filter.invites"] != L"0") return "a refused change stayed"; refuse = false;
    // typing in a box is only sent when it's done
    s.page = 1; sent.clear(); g.focus = Ui::Id(L"autonick"); g.chars = L"x"; Render(); if (!sent.empty()) return "a box sends while someone types";
    g.keys = {VK_RETURN}; Render(); if (sent.size() != 1 || sent[0].find("\"autonick\",\"value\":\"x\"") == std::string::npos) return "Enter doesn't send the text";
    s.page = 0; frames(3); { const auto [x, y] = mid(L"Cases", false); click(x, y); } if (s.page != kCases) return "the sidebar doesn't change the page";
    { const Rect r = g_spots[L"Levels"]; sent.clear(); click(r.R() - 28, r.y + r.h / 2); if (s.page != kCases || sent.size() != 1 || sent[0].find("\"key\":\"levels\"") == std::string::npos) return "the switch in the sidebar sends " + (sent.empty() ? "nothing" : sent[0]); }
    s.page = kServers; frames(3); { const auto [x, y] = mid(L"server Clips", true); sent.clear(); click(x, y - 60); } if (s.page != kOverview || s.server != 3 || sent.empty() || sent[0].find("900000000000000004") == std::string::npos) return "picking a server"; s.server = 0; LoadServer();
    s.page = kServers; s.find_server = L"night"; if (!shoot(L"servers-found")) return "no picture"; s.find_server.clear();
    // a server: it says no, isn't online yet, then connects
    s.page = kBot; s.bot = {true, L"dpapi:made-up", L""}; s.key = std::string(64, 'k'); std::string reply; const auto usual = g_fake; g_fake = [&](const std::string& q) { sent.push_back(q); return q.rfind("https://", 0) == 0 || q.find("\"status\"") != std::string::npos ? reply : usual(q); };
    const std::string was_host = s.host; s.host.clear(); if (!shoot(L"bot-here")) return "no picture"; frames(400); s.scroll = 9999; if (!shoot(L"bot-here-more")) return "no picture"; s.scroll = 0; s.bot = {};
    s.address = L"x.apps.bot-hosting.cloud"; reply = R"({"error":"That key isn't this bot's."})"; Join(); if (Hosted()) return "connected with the wrong key";
    reply = R"({"status":"Connecting to Discord..."})"; Join(); if (Hosted()) return "connected to a bot that isn't online";
    DeleteFileW(Own().c_str()); reply = R"({"status":"Online as paint.","version":"1.3.0","memory":24})"; Join(); if (s.host != "https://x.apps.bot-hosting.cloud" || !Online() || !s.address.empty()) return "didn't connect to a server";
    s.host.clear(); const std::string key = s.key; s.key.clear(); LoadHost(); if (s.host != "https://x.apps.bot-hosting.cloud" || s.key != key || ReadAll(Own()).find("kkkk") != std::string::npos) return "forgets the server, or keeps its key in the open"; DeleteFileW(Own().c_str());
    s.version = L"1.3.0"; s.memory = 24; if (!shoot(L"bot-server")) return "no picture"; s.host = was_host;
    s.host.clear(); s.bot = {true, L"dpapi:made-up", L""}; frames(420); g.test_dpi = 96; g.Resize();   // as large as it opens
    for (int i : {(int)kOverview, (int)kServers, 1, (int)kCommands, (int)kListsPage, (int)kCases, (int)kBot}) { s.page = i; s.scroll = 0; g.mx = g.my = -1; if (!shoot(L"wide-" + Low(kPages[i].name))) return "no picture"; }
    s.bot = {}; s.host = was_host; g.test_dpi = 0;
    g_faces.clear(); DestroyWindow(g_wnd); g.Shutdown();
    return "";
}
#endif
