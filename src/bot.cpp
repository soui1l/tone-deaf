// The user's own Discord bot, run by paint.exe (src/paint.cpp) while it's on. ",clip clutch" in a server
// (or a DM with the bot), or "/post clutch" anywhere the app is added (servers, DMs, group chats), posts that clip.
// The clips on this PC are only for the people whose PC this is: the Discord accounts signed in to the Discord app here, and
// the bot's owner. Anyone else's / command goes to their own tone deaf, which posts their clip itself (Relay and Listen
// below). The stats, Roblox, song and GIF commands are for everyone. ",remove" empties a server, ",ping" pings
// someone over and over: only for the user (the bot's owner, or the account signed in to Discord here now). The commands that run a
// server (,ban ,purge ,ticketsetup ,giveaway ...) are in bot_server.h: for whoever has the rights for them there.
// Gateway (WebSocket) and REST over WinHTTP, both built into Windows. Clips over Discord's upload limit are shrunk by a
// short-lived "tone-deaf.exe --shrink" process, so the recorder never loads video decoders; the stats cards (,val ,dl) are
// looked up and drawn by "--card" the same way, so their downloads and drawing never stay in the recorder's memory.
#include "common.h"
#include "editor.h"
#include "library.h"
#include <winhttp.h>
#include <wincrypt.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <ctime>
#include <algorithm>
#include <array>
#include <cstring>
#include <climits>
#include <cmath>
#include <cwctype>
#include <deque>
#include <future>
#include <map>
#include <random>
#include <set>
#include "json.h"
#include "bot_fields.h"
#ifdef __linux__   // paint-server (src/server): the same bot on a server, away from the PC
#include <pango/pangocairo.h>
#include <turbojpeg.h>
#include <webp/decode.h>
constexpr bool kHosted = true;
#else
constexpr bool kHosted = false;
#endif

HRESULT SaveImage(const std::wstring& path, const uint8_t* bgra, UINT w, UINT h, UINT stride, bool jpeg, UINT max_w);   // src/image.cpp

// #define OVERWATCH   // ,ow (bot_overwatch.h): archived. Uncomment this line to bring all of it back
#ifdef OVERWATCH
#define OW(...) __VA_ARGS__
#else
#define OW(...)
#endif

namespace {

// ---------------------------------------------------------------- the clips, fresh from disk
struct Clip { std::wstring path, name, game; int64_t mtime = 0; uint64_t size = 0; double dur = 0; bool fav = false; int height = 0, fps = 0; };

std::wstring GameOf(const std::wstring& name) {   // "Roblox 3" -> "Roblox" (tao's names)
    size_t sp = name.find_last_of(L' ');
    if (sp == std::wstring::npos || sp + 1 >= name.size()) return L"";
    for (size_t i = sp + 1; i < name.size(); i++) if (!iswdigit(name[i])) return L"";
    return name.substr(0, sp);
}

// The clips folder as it is right now (a clip renamed or edited in the window counts at once), with favorites,
// games and lengths from the library. Newest first.
std::vector<Clip> Clips() {
    std::map<std::wstring, ClipInfo> lib;
    for (auto& c : Library::Get().All()) lib[Low(c.path)] = c;
    std::vector<Clip> v;
    std::function<void(const std::wstring&, int)> walk = [&](const std::wstring& dir, int depth) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            std::wstring n = fd.cFileName, p = dir + L"\\" + n;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (n != L"." && n != L".." && depth < 3) walk(p, depth + 1); continue; }
            bool img; if (!IsMediaFile(p, &img) || img) continue;
            Clip c; c.path = p; c.name = n.substr(0, n.find_last_of(L'.'));
            c.mtime = ((int64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
            c.size = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            auto it = lib.find(Low(p));
            if (it != lib.end()) { c.game = it->second.game; c.fav = it->second.fav; c.dur = it->second.duration; c.height = it->second.height; c.fps = (int)(it->second.fps + 0.5f); }
            if (c.game.empty()) c.game = GameOf(c.name);
            v.push_back(c);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    };
    if (!Library::Get().clips_root.empty()) walk(Library::Get().clips_root, 0);
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.mtime > b.mtime; });
    return v;
}

// The name a clip is uploaded under: plain letters, digits, - and _ (Discord changes anything else, and then the post's
// "attachment://name" would point at nothing).
std::string FileName(const Clip& c) {
    std::string o;
    for (wchar_t ch : c.name) if (ch < 128 && (isalnum(ch) || ch == L'-')) o += (char)ch; else if (!o.empty() && o.back() != '_') o += '_';
    while (!o.empty() && o.back() == '_') o.pop_back();
    std::wstring ext = Low(c.path.substr(c.path.find_last_of(L'.') + 1));
    return (o.empty() ? "clip" : o.substr(0, 80)) + (ext == L"mp3" ? ".mp3" : ext == L"png" ? ".png" : ext == L"gif" ? ".gif" : ".mp4");   // a song preview, a match card, a GIF, else a clip (shrunk copies are mp4 too)
}
std::wstring Dur(double s) { wchar_t b[16]; swprintf(b, 16, L"%d:%02d", (int)s / 60, (int)s % 60); return b; }
std::wstring When(int64_t ft) {
    FILETIME f{(DWORD)ft, (DWORD)(ft >> 32)}, lf; SYSTEMTIME t, now; FileTimeToLocalFileTime(&f, &lf); FileTimeToSystemTime(&lf, &t); GetLocalTime(&now);
    static const wchar_t* mon[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    wchar_t b[32];
    if (t.wYear == now.wYear && t.wMonth == now.wMonth && t.wDay == now.wDay) swprintf(b, 32, L"today %02d:%02d", t.wHour, t.wMinute);
    else swprintf(b, 32, L"%ls %d", mon[(t.wMonth + 11) % 12], t.wDay);
    return b;
}

// ---------------------------------------------------------------- status (Settings > Discord shows it)
std::mutex g_sm;
std::wstring g_status = L"Off";
void SetStatus(const std::wstring& s) { std::lock_guard<std::mutex> l(g_sm); g_status = s; }

// ---------------------------------------------------------------- one run of the bot (a new one when the token changes)
constexpr const char* kBoundary = "taoClipBot9f3a7c2e";
const wchar_t* kNames[] = {L"cmds", L"p", L"list", L"game", L"val", L"dl", OW(L"ow",) L"roblox", L"group", L"upload", L"song", L"gif", L"art", L"github", L"purge", L"remove", L"ping", L"whitelist",
                          L"ban", L"kick", L"time", L"role", L"botmsg", L"autorole", L"giveaway", L"vc", L"serverstats"};

// What else a command may be called. Short forms like ",gw" and ",vcs", and small typos, are worked out by Assume.
const std::pair<const wchar_t*, const wchar_t*> kAlso[] = {{L"commands", L"cmds"}, {L"clip", L"p"}, {L"clips", L"list"}, {L"valorant", L"val"}, {L"deadlock", L"dl"}, OW({L"overwatch", L"ow"},) {L"music", L"song"}, {L"clear", L"purge"}, {L"prune", L"purge"}, {L"c", L"purge"},
    {L"say", L"botmsg"}, {L"stats", L"serverstats"}, {L"ar", L"autorole"}, {L"wl", L"whitelist"}};   // the rest: kPaths in bot_table.h
bool Careful(const std::wstring& name) { for (auto k : {L"ban", L"kick", L"time", L"role", L"purge", L"remove", L"ping", L"whitelist", L"p"}) if (name == k) return true; return false; }   // never guessed
bool Near(const std::wstring& a, const std::wstring& b) {   // one letter wrong, missing or too many, or two swapped
    size_t i = 0, x = a.size(), y = b.size();
    while (i < x && i < y && a[i] == b[i]) i++;
    while (x > i && y > i && a[x - 1] == b[y - 1]) { x--; y--; }
    return (x - i < 2 && y - i < 2) || (x - i == 2 && y - i == 2 && a[i] == b[i + 1] && a[i + 1] == b[i]);
}
const std::vector<std::wstring>& Names();   // every command: kNames and the ones in bot_table.h
std::wstring Canon(const std::wstring& t);   // other names for them, as ours: "setlevel @x 5" -> "levels xp level @x 5"
std::wstring Assume(const std::wstring& t) {   // the command someone means, or "" when that isn't clear
    for (auto& k : Names()) if (t == k) return k;
    for (auto& x : kAlso) if (t == x.first) return x.second;
    std::wstring hit; int best = 0;
    for (const std::wstring k : kNames) if (!Careful(k) && !t.empty() && t[0] == k[0]) {
        int fits = t.size() > 2 && k.rfind(t, 0) == 0 ? 3 : t.size() > 4 && Near(t, k) ? 2 : 0;   // its beginning, or a typo
        if (!fits && t.size() > 1 && t.find_first_of(L"aeiou", 1) == std::wstring::npos) {   // some of its letters, in order: "gw"
            size_t at = 0; for (wchar_t ch : t) if (at != std::wstring::npos) { at = k.find(ch, at); if (at != std::wstring::npos) at++; }
            fits = at != std::wstring::npos;
        }
        if (fits > best) { best = fits; hit = k; } else if (fits && fits == best) hit.clear();   // two fit as well as each other
    }
    return hit;
}
std::wstring Unknown(const std::wstring& text) {   // the word in ",word ..." when it looks like a command
    size_t e = 1;
    while (e < text.size() && ((text[e] >= L'a' && text[e] <= L'z') || (text[e] >= L'A' && text[e] <= L'Z'))) e++;
    return text.empty() || text[0] != L',' || e < 3 || e > 21 || (e < text.size() && !iswspace(text[e])) ? L"" : Low(text.substr(1, e - 1));
}
std::wstring Slashed(const std::wstring& name, bool slash = true) { return name == L"p" ? slash ? L"post" : L"clip" : name; }   // what it is called as a / command, or typed: ",p" alone is ,purge (BotParse)

// The user, for what can't be undone: the bot's owner, or whoever is signed in to Discord on this PC now (the last of `here`),
// not everyone who ever was.
bool IsUser(const std::string& who, const std::string& owner, const std::vector<std::string>& here) {
    return !who.empty() && (who == owner || (!here.empty() && who == here.back()));
}

struct Song { std::wstring title, artist, album; std::string id; };   // what someone is playing on Spotify. id: the track's

struct Bot {
    std::string token, app, me, name, face, id, owner;   // me: its name with the number, name: without, face: its icon's address, id: its account's
    std::atomic<bool> stop{false}, content{true}, members{true}, presences{true};   // the last three: what Discord lets it see (Intents)
    std::mutex m;                 // ws, owner, lists
    std::condition_variable cv;   // wakes waits when stopping
    HINTERNET ses = nullptr, ws = nullptr;
    std::map<std::string, std::vector<std::wstring>> lists;   // user -> the clips of their last list, for ",clip 3"
    std::map<std::string, Song> songs;   // user -> what Discord shows them playing on Spotify
    std::set<std::string> answered;   // the friend side: interaction tokens already taken, so each /p is answered once
    std::atomic<double> limit{20.0 * 1024 * 1024};   // Discord's upload limit for everyone, 20 MiB (learned: drops to 10 MB if Discord says it's smaller)
#ifdef TD_SELFTEST
    std::function<int(const std::string& method, const std::string& path, const std::string& body, std::string* out)> fake;   // stands in for Discord
    bool closed = false, signs = false;   // with it: no Riot login; the sign-in window ends well
#endif

    void Status(const std::wstring& s) { if (!stop) SetStatus(s); }
    void Wait(int ms) {
#ifdef TD_SELFTEST
        if (fake) return;
#endif
        std::unique_lock<std::mutex> l(m); cv.wait_for(l, std::chrono::milliseconds(ms), [&] { return stop.load(); });
    }
    void Stop() { std::lock_guard<std::mutex> l(m); stop = true; if (ws) { WinHttpCloseHandle(ws); ws = nullptr; } cv.notify_all(); }
    bool Owner(const std::string& user) {
        DiscordProbeUser();   // maybe someone else just signed in here
        auto here = DiscordLocalUsers();
        std::lock_guard<std::mutex> l(m); return IsUser(user, owner, here);
    }
    bool Allowed(const std::string& user) {
        if (user.empty()) return false;
        { std::lock_guard<std::mutex> l(m); if (user == owner) return true; }
        auto mine = DiscordLocalUsers();
        if (std::find(mine.begin(), mine.end(), user) == mine.end() && DiscordProbeUser()) mine = DiscordLocalUsers();   // maybe they just signed in here
        return std::find(mine.begin(), mine.end(), user) != mine.end();
    }
    bool Send(const std::string& msg) {
        std::lock_guard<std::mutex> l(m);
        return ws && WinHttpWebSocketSend(ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (PVOID)msg.data(), (DWORD)msg.size()) == NO_ERROR;
    }

    // One HTTPS call to discord.com/api. A file is streamed between head and tail (multipart), never held in memory.
    int Rest(const char* method, const std::string& path, const std::string& body, std::string* out = nullptr,
             const std::wstring& file = L"", const std::string& tail = "", const std::string& why = "") {   // why: for the server's audit log
#ifdef TD_SELFTEST
        if (fake) return fake(method, path, body, out);
#endif
        for (int attempt = 0; attempt < 2; attempt++) {
            int code = 0; std::string resp;
            HINTERNET c = WinHttpConnect(ses, L"discord.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
            HINTERNET r = c ? WinHttpOpenRequest(c, W(method).c_str(), W("/api/v10" + path).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
            HANDLE f = file.empty() ? INVALID_HANDLE_VALUE : CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
            if (r && (file.empty() || f != INVALID_HANDLE_VALUE)) {
                WinHttpSetTimeouts(r, 15000, 15000, 120000, 120000);
                std::wstring hdr = W((token.empty() ? std::string() : "Authorization: Bot " + token + "\r\n") + "Content-Type: ") +   // no token: a friend's PC answering its own /p
                                   (file.empty() && body.rfind(std::string("--") + kBoundary, 0) != 0 ? L"application/json" : W(std::string("multipart/form-data; boundary=") + kBoundary)) + L"\r\n" +
                                   (why.empty() ? L"" : L"X-Audit-Log-Reason: " + W(why) + L"\r\n");
                uint64_t fsz = file.empty() ? 0 : FileSize(file);
                DWORD total = (DWORD)(body.size() + fsz + tail.size()), n = 0;
                bool ok = WinHttpSendRequest(r, hdr.c_str(), (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, total, 0) &&
                          (body.empty() || WinHttpWriteData(r, body.data(), (DWORD)body.size(), &n));
                if (ok && f != INVALID_HANDLE_VALUE) {
                    std::vector<char> buf(256 << 10);
                    for (DWORD got; ok && ReadFile(f, buf.data(), (DWORD)buf.size(), &got, nullptr) && got && !stop;) ok = WinHttpWriteData(r, buf.data(), got, &n);
                }
                ok = ok && (tail.empty() || WinHttpWriteData(r, tail.data(), (DWORD)tail.size(), &n)) && WinHttpReceiveResponse(r, nullptr);
                DWORD st = 0, sl = sizeof st;
                if (ok && WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &sl, WINHTTP_NO_HEADER_INDEX)) code = (int)st;
                char rb[4096];
                for (DWORD got = 0; ok && WinHttpReadData(r, rb, sizeof rb, &got) && got && resp.size() < (1 << 20);) resp.append(rb, got);
            }
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
            if (r) WinHttpCloseHandle(r);
            if (c) WinHttpCloseHandle(c);
            if (code == 429 && attempt == 0) { double s = ParseJson(resp)["retry_after"].n; Wait((int)(std::clamp(s, 0.2, 30.0) * 1000)); continue; }
            if (code >= 400) Log("bot: %s %s -> %d %s", method, path.substr(0, path.find('/', 1)).c_str(), code, resp.substr(0, 200).c_str());
            if (out) *out = resp;
            return code;
        }
        return 0;
    }

    // One of many calls in a row: waits as long as Discord asks (Rest alone gives up after one wait).
    int Patient(const char* method, const std::string& path, const std::string& body = "") {
        int code = 0;
        for (int i = 0; i < 20 && !stop && (code = Rest(method, path, body)) == 429; i++) {}
        return code;
    }

    // A GET (or a POST of JSON, or another verb) to another site: Valorant stats, Roblox, songs. to_file: the answer goes there.
    int Web(const std::string& url, std::string* out, const std::string& hdr = "", const std::string& body = "", const std::wstring& to_file = L"", const wchar_t* verb = nullptr) {
        if (out) out->clear();
#ifdef TD_SELFTEST
        if (fake) return fake("WEB", url, body, out);   // tests stay off the internet
#endif
        size_t h = url.find('/', 8);
        if (url.rfind("https://", 0) != 0 || h == std::string::npos) return 0;
        int code = 0;
        std::string host = url.substr(8, h - 8);
        INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
        bool local = host.rfind("127.0.0.1:", 0) == 0;   // the Riot Client on this PC
        if (local) { port = (INTERNET_PORT)atoi(host.c_str() + 10); host.resize(9); }
        HINTERNET c = WinHttpConnect(ses, W(host).c_str(), port, 0);
        HINTERNET r = c ? WinHttpOpenRequest(c, verb ? verb : body.empty() ? L"GET" : L"POST", W(url.substr(h)).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
        FILE* f = to_file.empty() ? nullptr : _wfopen(to_file.c_str(), L"wb");
        if (r && (to_file.empty() || f)) {
            WinHttpSetTimeouts(r, 10000, 10000, 30000, 30000);
            DWORD dec = WINHTTP_DECOMPRESSION_FLAG_ALL, st = 0, sl = sizeof st;
            WinHttpSetOption(r, WINHTTP_OPTION_DECOMPRESSION, &dec, sizeof dec);   // Valorant matches come about 10x smaller
            if (local) {   // it made its own certificate, and what's said to it stays on this PC
                DWORD own = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
                WINHTTP_PROXY_INFO direct{WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr};
                WinHttpSetOption(r, WINHTTP_OPTION_SECURITY_FLAGS, &own, sizeof own); WinHttpSetOption(r, WINHTTP_OPTION_PROXY, &direct, sizeof direct);
            }
            if (local || host.ends_with(".a.pvp.net") || host.ends_with(".riotgames.com")) { DWORD off = WINHTTP_DISABLE_REDIRECTS; WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off); }   // a Riot login never follows a link elsewhere
            std::wstring hd = W(hdr + (body.empty() ? "" : "Content-Type: application/json\r\n"));
            if (WinHttpSendRequest(r, hd.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hd.c_str(), hd.empty() ? 0 : (DWORD)-1, (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) &&
                WinHttpReceiveResponse(r, nullptr) &&
                WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &sl, WINHTTP_NO_HEADER_INDEX)) {
                code = (int)st;
                char buf[16384]; size_t total = 0;
                for (DWORD got = 0; !stop && WinHttpReadData(r, buf, sizeof buf, &got) && got && (total += got) < (32u << 20);) { if (f) fwrite(buf, 1, got, f); else if (out) out->append(buf, got); }
            }
        }
        if (f) fclose(f);
        if (r) WinHttpCloseHandle(r);
        if (c) WinHttpCloseHandle(c);
        if (code >= 400) Log("bot: %s -> %d", url.substr(0, h).c_str(), code);   // host only: never the key
        return code;
    }

    // This exe again, as a short-lived helper with its own memory. True: it finished and says it worked.
    static bool Helper(const std::wstring& args, DWORD ms) {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\" " + args;
        STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) return false;
        DWORD rc = 1;
        if (WaitForSingleObject(pi.hProcess, ms) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &rc); else TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        return rc == 0;
    }

    // A copy of a clip that fits under `bytes` (one at a time: the game comes first).
    bool Shrink(const std::wstring& in, const std::wstring& out, double bytes) {
        static std::mutex one; std::lock_guard<std::mutex> l(one);
        return Helper(L"--shrink \"" + in + L"\" \"" + out + L"\" " + std::to_wstring((long long)bytes), 300000) && FileSize(out) > 0;
    }

    // Post a clip (shrunk first if it's over the limit). json: the message so far, without its closing brace.
    bool Upload(const char* method, const std::string& path, const std::string& json, const Clip& clip, std::wstring* err) {
        for (int pass = 0; pass < 2 && !stop; pass++) {
            std::wstring file = clip.path, tmp;
            const ULONGLONG t0 = GetTickCount64();
            if (FileSize(file) > limit) {
                wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t);
                tmp = std::wstring(t) + L"tao-bot-" + std::to_wstring(GetTickCount64()) + L".mp4";
                if (!Shrink(file, tmp, limit * 0.95)) { DeleteFileW(tmp.c_str()); *err = L"couldn't make it small enough for Discord"; return false; }
                file = tmp;
            }
            std::string fname = FileName(clip), ext = fname.substr(fname.size() - 3);
            fname = Js(fname);
            std::string head = std::string("--") + kBoundary + "\r\nContent-Disposition: form-data; name=\"payload_json\"\r\nContent-Type: application/json\r\n\r\n" +
                               json + ",\"attachments\":[{\"id\":0,\"filename\":" + fname + "}]}\r\n--" + kBoundary +
                               "\r\nContent-Disposition: form-data; name=\"files[0]\"; filename=" + fname + "\r\nContent-Type: " + (ext == "mp3" ? "audio/mpeg" : ext == "png" ? "image/png" : ext == "gif" ? "image/gif" : "video/mp4") + "\r\n\r\n";
            std::string resp;
            uint64_t sent = FileSize(file);
            const ULONGLONG t1 = GetTickCount64();
            int code = Rest(method, path, head, &resp, file, std::string("\r\n--") + kBoundary + "--\r\n");
            if (!tmp.empty()) DeleteFileW(tmp.c_str());
            if (code >= 200 && code < 300) { Log("bot: posted %ls (%.1f MB; made smaller in %.1f s, sent in %.1f s)", clip.name.c_str(), sent / 1e6, tmp.empty() ? 0 : (t1 - t0) / 1e3, (GetTickCount64() - t1) / 1e3); return true; }
            if ((code == 413 || resp.find("40005") != std::string::npos) && limit > 11e6) { limit = 10e6; continue; }   // a smaller limit here
            *err = code ? L"Discord answered " + std::to_wstring(code) : L"no connection to Discord";
            return false;
        }
        if (err->empty()) *err = L"it's still too big for Discord";
        return false;
    }
};

// ---------------------------------------------------------------- replies: every answer is an embed (a card)
struct Embed { std::wstring author, icon, title, url, desc, thumb, image, footer; std::string raw, tabs, panel; std::wstring plain; std::vector<std::pair<std::wstring, std::wstring>> fields; };   // raw: already JSON (from the card helper), maybe several: {...},{...}; tabs: buttons under it, JSON too; panel: a whole message instead (PanelMsg); plain: just text, no embed
std::string EmbedJson(const Embed& e) {   // within Discord's limits (256 / 4096 characters)
    if (!e.raw.empty()) return e.raw;
    auto cut = [](const std::wstring& s, size_t n) { return Jw(s.size() > n ? s.substr(0, n - 1) + L"\u2026" : s); };
    std::string o;
    auto put = [&](const char* k, const std::string& v) { o += (o.empty() ? "\"" : ",\"") + std::string(k) + "\":" + v; };
    if (!e.author.empty()) put("author", "{\"name\":" + cut(e.author, 256) + (e.icon.empty() ? "" : ",\"icon_url\":" + Jw(e.icon)) + "}");
    if (!e.title.empty()) put("title", cut(e.title, 256));
    if (!e.url.empty()) put("url", Jw(e.url));
    if (!e.desc.empty()) put("description", cut(e.desc, 4096));
    if (!e.thumb.empty()) put("thumbnail", "{\"url\":" + Jw(e.thumb) + "}");
    if (!e.image.empty()) put("image", "{\"url\":" + Jw(e.image) + "}");
    if (!e.fields.empty()) {
        std::string f;
        for (auto& x : e.fields) f += (f.empty() ? "" : ",") + std::string("{\"inline\":true,\"name\":") + cut(x.first, 256) + ",\"value\":" + cut(x.second, 1024) + "}";
        put("fields", "[" + f + "]");
    }
    if (!e.footer.empty()) put("footer", "{\"text\":" + cut(e.footer, 2048) + "}");
    return "{" + o + "}";
}
const std::string kNoCards = ",\"flags\":4";   // Discord makes no preview boxes for the links in it
std::string Msg(const Embed& e) { if (!e.panel.empty()) return e.panel; if (!e.plain.empty()) return "{\"content\":" + Jw(e.plain.substr(0, 2000)) + ",\"embeds\":[],\"allowed_mentions\":{\"parse\":[]}" + (e.tabs.empty() ? "" : ",\"components\":" + e.tabs) + kNoCards; std::string j = EmbedJson(e); return "{\"embeds\":[" + (j == "{}" ? "" : j) + "],\"allowed_mentions\":{\"parse\":[]}" + (e.tabs.empty() ? "" : ",\"components\":" + e.tabs); }   // without its closing brace
std::string Priv(std::string m) {   // the same message (still without its closing brace) for only the person who asked
    const std::string framed = "{\"flags\":32768";
    if (m.ends_with(kNoCards)) return m.substr(0, m.size() - kNoCards.size()) + ",\"flags\":68";
    return m.rfind(framed, 0) == 0 ? m.replace(0, framed.size(), "{\"flags\":32832") : m + ",\"flags\":64";
}
const std::string kPainting = "\"content\":\"-# paint is painting\\u2026\"";   // shown while the bot works on a command (small and grey, like Discord's own "is typing", which can't say anything else)
std::string Instead(const std::string& m) { return m.rfind("{\"content\"", 0) == 0 ? m : m + ",\"content\":null"; }   // the answer in place of that: its words go
// An interface (,cmds, the set-ups, tickets, giveaways) as one framed panel: the bot's icon (only the voice panel), a title, its parts with lines between them,
// then the menus and buttons. Without its closing brace, like Msg. A message sent like this can only be changed into another panel.
struct Panel { std::wstring title; std::vector<std::wstring> parts; std::string rows; std::wstring foot, above; bool pic = false, big = false, under = false; std::string image, thumb; int color = 0xFFFFFF; };   // rows: action rows, JSON; above: text over the frame (who it pings); big: the title; under: the rows stand below the frame
std::string Safe(const Bot& b, std::string Bot::* what) { std::lock_guard<std::mutex> l(const_cast<Bot&>(b).m); return b.*what; }   // its name or icon, which Profile may be changing
std::string PanelMsg(const Bot& b, const Panel& p) {
    const std::string face = Safe(b, &Bot::face);
    size_t left = 3900;   // Discord allows 4000 characters in one message
    std::string o, line = "{\"type\":14}";
    auto put = [&](const std::string& c) { o += (o.empty() ? "" : ",") + c; };
    auto text = [&](const std::wstring& t) { std::wstring s = t.substr(0, left); left -= s.size(); return "{\"type\":10,\"content\":" + Jw(s) + "}"; };
    std::string over = p.above.empty() ? "" : text(p.above) + ",";
    if (p.pic && !face.empty()) put("{\"type\":12,\"items\":[{\"media\":{\"url\":" + Js(face) + "}}]}");
    std::wstring top = p.title.empty() ? L"" : (p.big ? L"# " : L"## ") + Md(p.title.substr(0, 200));
    for (size_t i = 0; i < std::max<size_t>(p.parts.size(), 1); i++) {
        std::wstring t = i < p.parts.size() ? p.parts[i] : L"";
        if (!i) t = top + (top.empty() || t.empty() ? L"" : L"\n") + t;
        if (t.empty() || !left) continue;
        if (i) put(line);
        put(text(t));
    }
    if (!p.thumb.empty()) put("{\"type\":12,\"items\":[{\"media\":{\"url\":" + Js(p.thumb) + "}}]}");
    if (!p.image.empty()) put("{\"type\":12,\"items\":[{\"media\":{\"url\":" + Js(p.image) + "}}]}");
    if (!p.rows.empty() && !p.under) { if (!o.empty()) put(line); put(p.rows); }
    if (!p.foot.empty() && left > 4) put(text(L"-# " + p.foot));
    return "{\"flags\":32768,\"components\":[" + over + "{\"type\":17,\"accent_color\":" + std::to_string(p.color) + ",\"components\":[" + o + "]}" + (p.under ? "," + p.rows : "") + "],\"allowed_mentions\":{\"parse\":[]}";
}
std::string Edited(const std::string& panel) { return panel + ",\"content\":null,\"embeds\":null}"; }   // a panel in place of an older message, which may still have these
std::string Oops(const std::wstring& t) { Embed e; e.desc = t; return Msg(e) + "}"; }

struct Reply { Embed e; Clip clip; bool priv = false, temp = false; };   // clip.path set: post that file (temp: delete it after); priv: only the asker sees it (/ commands)
Reply Say(const std::wstring& t) { Reply r; r.e.desc = t; r.priv = true; return r; }
std::wstring Failed(const wchar_t* what, int code) { return L"Couldn't reach " + std::wstring(what) + (code ? L" (it answered " + N(code) + L")." : std::wstring(L".")); }

// ---------------------------------------------------------------- Valorant (HenrikDev's API: a free key, pasted in Settings)
std::wstring g_valkey;   // the Valorant key, DPAPI-encrypted (under g_sm)
struct ValStats { int games = 0, wins = 0, losses = 0, k = 0, d = 0, a = 0, score = 0, rounds = 0, dmg = 0, hs = 0, shots = 0; };
struct ValRow { std::wstring map, mode, agent; std::string icon; int won = 0, lost = 0, k = 0, d = 0, a = 0; double acs = -1, hs = -1, start = 0; bool teams = false; };   // acs, hs: -1 = none (deathmatch)

// One match of the player's, counted into st. False: they're not in it.
bool ValRead(const J& m, const std::string& puuid, ValRow& r, ValStats& st) {
    const J* me = nullptr;
    for (auto& p : m["players"]["all_players"].a) if (p["puuid"].s == puuid) me = &p;
    if (!me) return false;
    const J &meta = m["metadata"], &s = (*me)["stats"];
    std::string team = (*me)["team"].s;
    for (auto& ch : team) ch = (char)tolower((unsigned char)ch);
    const J& t = m["teams"][team.c_str()];   // not there in deathmatch
    int rounds = (int)meta["rounds_played"].n;
    double shots = s["headshots"].n + s["bodyshots"].n + s["legshots"].n;
    r.map = W(meta["map"].s); r.mode = W(meta["mode"].s); r.agent = W((*me)["character"].s); r.icon = (*me)["assets"]["agent"]["small"].s;
    r.k = (int)s["kills"].n; r.d = (int)s["deaths"].n; r.a = (int)s["assists"].n; r.start = meta["game_start"].n;
    r.acs = rounds >= 2 ? s["score"].n / rounds : -1;   // deathmatch has no rounds to divide by
    r.hs = shots > 0 ? s["headshots"].n * 100 / shots : -1;
    r.teams = t.t == J::Obj;
    if (r.teams) { r.won = (int)t["rounds_won"].n; r.lost = (int)t["rounds_lost"].n; if (r.won != r.lost) (r.won > r.lost ? st.wins : st.losses)++; }
    st.games++; st.k += r.k; st.d += r.d; st.a += r.a;
    if (r.acs >= 0) { st.score += (int)s["score"].n; st.rounds += rounds; st.dmg += (int)(*me)["damage_made"].n; }
    if (shots > 0) { st.hs += (int)s["headshots"].n; st.shots += (int)shots; }
    return true;
}

// The same as text, for when there's no picture (green square "13-6 Bind, Reyna, 17/8/3, 232 ACS, 32% HS, 2 hours ago").
std::wstring ValText(const ValRow& r) {
    std::wstring res = !r.teams || r.won == r.lost ? L"\u2b1c " : r.won > r.lost ? L"\U0001F7E9 " : L"\U0001F7E5 ";
    if (r.teams) res += L"**" + N(r.won) + L"\u2013" + N(r.lost) + L"** ";
    return res + r.map + (r.mode.empty() || r.mode == L"Competitive" ? L"" : L" \u00b7 " + r.mode) + L" \u00b7 " + r.agent + L" \u00b7 **" + N(r.k) + L"/" + N(r.d) + L"/" + N(r.a) +
           L"**" + (r.acs >= 0 ? L" \u00b7 " + N(r.acs) + L" ACS" : L"") + (r.hs >= 0 ? L" \u00b7 " + N(r.hs) + L"% HS" : L"") + L" \u00b7 <t:" + N(r.start) + L":R>";
}
std::wstring Num(double v, const wchar_t* unit = L"") { return v < 0 ? std::wstring(L"\u2013") : N(v) + unit; }   // "–" when there's none
std::wstring Ago(double unix) {
    int64_t m = std::max<int64_t>(0, _time64(nullptr) - (int64_t)unix) / 60;
    return m < 60 ? N((double)m) + L"m ago" : m < 1440 ? N(m / 60.0) + L"h ago" : N(m / 1440.0) + L"d ago";
}

// Pictures and lists for the cards (agents, heroes, ranks, banners): kept in cache\web for a week, so a card is quick.
std::string Cached(Bot& b, const std::string& url) {
    if (url.empty()) return "";
    if (url.rfind("file:", 0) == 0) return ReadAll(W(url.substr(5)));   // a rank card's own background
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : url) { h ^= c; h *= 1099511628211ull; }
    wchar_t name[24]; swprintf(name, 24, L"%016llx", (unsigned long long)h);
    std::wstring dir = ExeDir() + L"\\cache\\web\\", file = dir + name;
    auto fresh = [](const FILETIME& t) {
        FILETIME now; GetSystemTimeAsFileTime(&now);
        auto n = [](const FILETIME& f) { return ((int64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; };
        return n(now) - n(t) < 7 * 864000000000LL;
    };
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &a) && a.nFileSizeLow && fresh(a.ftLastWriteTime)) return ReadAll(file);
    std::string out;
    if (b.Web(url, &out) != 200) return "";
    CreateDirectoryW((ExeDir() + L"\\cache").c_str(), nullptr); CreateDirectoryW(dir.c_str(), nullptr);
    uint64_t total = 0;
    std::vector<std::wstring> all;
    WIN32_FIND_DATAW fd;   // tidy up: a week old goes, and past 60 MB it starts over
    HANDLE f = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (!fresh(fd.ftLastWriteTime)) DeleteFileW((dir + fd.cFileName).c_str()); else { all.push_back(dir + fd.cFileName); total += fd.nFileSizeLow; }
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    if (total > (60u << 20)) for (auto& p : all) DeleteFileW(p.c_str());
    if (WriteAll(file + L".part", out)) MoveFileExW((file + L".part").c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
    return out;
}

constexpr DWRITE_FONT_WEIGHT kReg = DWRITE_FONT_WEIGHT_NORMAL, kSemi = DWRITE_FONT_WEIGHT_SEMI_BOLD, kBold = DWRITE_FONT_WEIGHT_BOLD;
constexpr DWRITE_TEXT_ALIGNMENT kLeft = DWRITE_TEXT_ALIGNMENT_LEADING, kCenter = DWRITE_TEXT_ALIGNMENT_CENTER, kRight = DWRITE_TEXT_ALIGNMENT_TRAILING;

#ifdef __linux__
#include "server/canvas.h"
#else
struct Canvas {   // a picture drawn with Direct2D, saved as PNG (the cards)
    struct Com { bool on = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); ~Com() { if (on) CoUninitialize(); } } com;   // first in, last out
    Bot& b; float w, h;
    ComPtr<IWICImagingFactory> wic; ComPtr<ID2D1Factory> d2d; ComPtr<IDWriteFactory> dw; ComPtr<IWICBitmap> bmp; ComPtr<ID2D1RenderTarget> rt; ComPtr<ID2D1SolidColorBrush> br;
    bool ok = false;
    Canvas(Bot& bot, float wd, float ht) : b(bot), w(wd), h(ht) {
        ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
             SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf())) &&
             SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf())) &&
             SUCCEEDED(wic->CreateBitmap((UINT)w, (UINT)h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp)) &&
             SUCCEEDED(d2d->CreateWicBitmapRenderTarget(bmp.Get(), D2D1::RenderTargetProperties(), &rt)) && SUCCEEDED(rt->CreateSolidColorBrush(D2D1::ColorF(0xffffff), &br));
        if (ok) { rt->BeginDraw(); rt->Clear(D2D1::ColorF(0x0e0e11)); }
    }
    void Fill(D2D1_RECT_F r, UINT32 rgb, float round = 0) {
        br->SetColor(D2D1::ColorF(rgb));
        if (round > 0) rt->FillRoundedRectangle(D2D1::RoundedRect(r, round, round), br.Get()); else rt->FillRectangle(r, br.Get());
    }
    float Text(const std::wstring& s, float size, DWRITE_FONT_WEIGHT wt, float x, float y, UINT32 rgb, float wd = 400, DWRITE_TEXT_ALIGNMENT al = kLeft, bool two = false) {   // -> its width. two: up to two lines, in smaller letters if it takes that
        ComPtr<IDWriteTextFormat> f; ComPtr<IDWriteTextLayout> l; DWRITE_TEXT_METRICS tm{};
        if (FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, wt, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &f)) ||
            FAILED(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f.Get(), wd, two ? size * 2.8f : 200, &l))) return 0;
        if (two && SUCCEEDED(l->GetMetrics(&tm)) && tm.height > size * 2.8f && size > 17) return Text(s, size - 2, wt, x, y, rgb, wd, al, true);   // a third line: smaller
        ComPtr<IDWriteInlineObject> dots; DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        dw->CreateEllipsisTrimmingSign(f.Get(), &dots); l->SetTrimming(&trim, dots.Get());   // a long name ends in "..."
        l->SetTextAlignment(al); l->SetWordWrapping(two ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        br->SetColor(D2D1::ColorF(rgb)); rt->DrawTextLayout({x, y}, l.Get(), br.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT); l->GetMetrics(&tm);
        return tm.widthIncludingTrailingWhitespace;
    }
    void Pic(const std::string& url, D2D1_RECT_F r, bool cover = false) {   // fitted into r, or cropped to fill it
        std::string bytes = Cached(b, url);
        ComPtr<IStream> st; ComPtr<IWICBitmapDecoder> dec; ComPtr<IWICBitmapFrameDecode> fr; ComPtr<IWICFormatConverter> cv; ComPtr<IWICBitmapScaler> sc; ComPtr<ID2D1Bitmap> bm;
        UINT pw = 0, ph = 0;
        if (bytes.empty()) return;
        st.Attach(SHCreateMemStream((const BYTE*)bytes.data(), (UINT)bytes.size()));
        if (!st || FAILED(wic->CreateDecoderFromStream(st.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &dec)) || FAILED(dec->GetFrame(0, &fr)) || FAILED(fr->GetSize(&pw, &ph)) || !pw || !ph ||
            FAILED(wic->CreateFormatConverter(&cv)) || FAILED(cv->Initialize(fr.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut))) return;
        float rw = r.right - r.left, rh = r.bottom - r.top, k = cover ? std::max(rw / pw, rh / ph) : std::min(rw / pw, rh / ph), dw_ = pw * k, dh = ph * k;
        IWICBitmapSource* src = cv.Get();
        if (k < 1 && SUCCEEDED(wic->CreateBitmapScaler(&sc)) && SUCCEEDED(sc->Initialize(cv.Get(), std::max(1u, (UINT)dw_), std::max(1u, (UINT)dh), WICBitmapInterpolationModeFant))) src = sc.Get();   // smooth when it gets smaller
        if (FAILED(rt->CreateBitmapFromWicBitmap(src, nullptr, &bm))) return;
        float x = r.left + (rw - dw_) / 2, y = r.top + (rh - dh) / 2;
        rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
        rt->DrawBitmap(bm.Get(), D2D1_RECT_F{x, y, x + dw_, y + dh});
        rt->PopAxisAlignedClip();
    }
    void Banner(const std::string& url, float bh) {   // a picture across the top, faded into the background
        Pic(url, {0, 0, w, bh}, true);
        ComPtr<ID2D1GradientStopCollection> gs; ComPtr<ID2D1LinearGradientBrush> fade;
        D2D1_GRADIENT_STOP stops[] = {{0, D2D1::ColorF(0x0e0e11, 0.5f)}, {1, D2D1::ColorF(0x0e0e11, 0.96f)}};
        if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 2, &gs)) &&
            SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {0, bh}), gs.Get(), &fade))) rt->FillRectangle({0, 0, w, bh}, fade.Get());
    }
    bool Save(const std::wstring& png) {
        WICRect wr{0, 0, (INT)w, (INT)h}; ComPtr<IWICBitmapLock> lk; UINT stride = 0, size = 0; BYTE* px = nullptr;
        bool done = ok && SUCCEEDED(rt->EndDraw());
        rt.Reset();   // lets go of the bitmap so it can be read
        return done && SUCCEEDED(bmp->Lock(&wr, WICBitmapLockRead, &lk)) && SUCCEEDED(lk->GetStride(&stride)) && SUCCEEDED(lk->GetDataPointer(&size, &px)) &&
               SUCCEEDED(SaveImage(png, px, (UINT)w, (UINT)h, stride, false, 0));
    }
};
#endif

// A match as a picture like the game's scoreboard: banner, result, both teams by score.
struct Seat { std::wstring name, tag, sub, v[5]; std::string icon, rank; bool me = false, mvp = false; };
struct Board { std::string banner; std::wstring result, line, score, side[2], note[2]; const wchar_t* labels[5]; std::vector<Seat> seats[2]; };
bool DrawBoard(Bot& b, const Board& d, const std::wstring& png) {
    const float Wd = 880, cols[] = {486, 586, 668, 743, 820};
    float H = 194, nx0 = 94;
    for (auto& v : d.seats) { if (!v.empty()) H += 44 + v.size() * 57 + 18; for (auto& x : v) if (!x.rank.empty()) nx0 = 120; }
    Canvas c(b, Wd, H);
    if (!c.ok) return false;
    c.Banner(d.banner, 172);
    c.Text(d.result, 44, kBold, 32, 36, 0xffffff);
    c.Text(d.line, 15, kReg, 34, 104, 0xb8b8c0, 600);
    c.Text(d.score, 56, kBold, Wd - 432, 34, 0xffffff, 400, kRight);
    float y = 194;
    for (int t = 0; t < 2; t++) {
        if (d.seats[t].empty()) continue;
        c.Fill({30, y + 8, 33, y + 30}, t ? 0xe5484d : 0xf2f2f2);
        float tw = c.Text(d.side[t], 19, kSemi, 44, y + 5, 0xffffff);
        c.Text(d.note[t], 12, kReg, 54 + tw, y + 12, 0x8a8a94);
        for (int k = 0; k < 5; k++) c.Text(d.labels[k], 11, kSemi, cols[k] - 50, y + 13, 0x8a8a94, 100, kCenter);
        y += 44;
        for (auto& x : d.seats[t]) {
            c.Fill({30, y, Wd - 30, y + 52}, x.me ? 0x27272d : 0x18181c, 8);
            if (x.me) c.Fill({30, y + 8, 33, y + 44}, 0xf2f2f2);
            c.Pic(x.icon, {42, y + 7, 80, y + 45});
            c.Pic(x.rank, {88, y + 15, 110, y + 37});
            float nx = nx0 + c.Text(x.name, 15, kSemi, nx0, y + 6, 0xffffff, 260);
            if (!x.tag.empty()) nx += c.Text(L" " + x.tag, 12, kReg, nx, y + 9, 0x8a8a94, 120);
            if (x.mvp) {
                c.Fill({nx + 6, y + 10, nx + 40, y + 25}, 0xffffff, 3);
                c.Text(L"MVP", 10, kBold, nx + 6, y + 10, 0x000000, 34, kCenter);
            }
            c.Text(x.sub, 12, kReg, nx0, y + 28, 0x8a8a94, 300);
            for (int k = 0; k < 5; k++) c.Text(x.v[k], 18, kSemi, cols[k] - 60, y + 14, 0xf2f2f2, 120, kCenter);
            y += 57;
        }
        y += 18;
    }
    return c.Save(png);
}

// A player as a picture: name, rank and banner on top, then big numbers (a profile) and rows (the last matches, or the
// agents and heroes they play most).
constexpr UINT32 kWin = 0x5fd38d, kLoss = 0xe5484d, kGrey = 0x8a8a94;
struct Tile { std::wstring label, value, sub; };
struct Line { UINT32 tone; std::string icon; std::wstring title, sub, mid, v[4], right; };
struct Sheet { std::string banner, rank; std::wstring name, tag, line, line2, heading; std::vector<Tile> tiles; const wchar_t* labels[4]; std::vector<Line> rows; };
bool DrawSheet(Bot& b, const Sheet& s, const std::wstring& png) {
    const float Wd = 880, cols[] = {470, 560, 640, 715}, tw = (Wd - 60 - 3 * 10) / 4;
    float tiles = s.tiles.empty() ? 0 : (float)((s.tiles.size() + 3) / 4) * 92 + 14;
    Canvas c(b, Wd, 146 + tiles + (s.rows.empty() ? 0 : 16 + s.rows.size() * 64.f) + 14);
    if (!c.ok) return false;
    c.Banner(s.banner, 132);
    float nw = c.Text(s.name, 30, kBold, 32, 22, 0xffffff, 560);
    c.Text(s.tag, 20, kReg, 38 + nw, 32, 0xb8b8c0, 160);
    c.Text(s.line, 15, kReg, 34, 68, 0xd0d0d6, 600);
    c.Text(s.line2, 13, kReg, 34, 92, 0x9a9aa4, 600);
    c.Pic(s.rank, {Wd - 114, 22, Wd - 32, 104});
    for (size_t i = 0; i < s.tiles.size(); i++) {
        float x = 30 + (i % 4) * (tw + 10), y = 146 + (i / 4) * 92.f;
        c.Fill({x, y, x + tw, y + 82}, 0x18181c, 8);
        c.Text(s.tiles[i].label, 11, kSemi, x + 14, y + 10, kGrey, tw - 20);
        c.Text(s.tiles[i].value, 23, kBold, x + 14, y + 25, 0xffffff, tw - 20);
        c.Text(s.tiles[i].sub, 12, kReg, x + 14, y + 57, 0x9a9aa4, tw - 20);
    }
    float y = 140 + tiles;
    if (!s.rows.empty()) {
        c.Text(s.heading, 13, kSemi, 32, y - 2, 0xd0d0d6);
        for (int k = 0; k < 4; k++) c.Text(s.labels[k], 11, kSemi, cols[k] - 50, y, kGrey, 100, kCenter);
    }
    y += 22;
    for (auto& r : s.rows) {
        c.Fill({30, y, Wd - 30, y + 58}, 0x18181c, 8);
        c.Fill({30, y + 9, 34, y + 49}, r.tone);
        c.Pic(r.icon, {46, y + 9, 86, y + 49});
        c.Text(r.title, 16, kSemi, 100, y + 9, r.tone == kGrey ? 0xffffff : r.tone, 220);
        c.Text(r.sub, 12, kReg, 100, y + 33, kGrey, r.mid.empty() ? 300 : 220);
        c.Text(r.mid, 20, kBold, 320, y + 15, 0xffffff, 100, kCenter);
        for (int k = 0; k < 4; k++) c.Text(r.v[k], 18, kSemi, cols[k] - 60, y + 16, 0xf2f2f2, 120, kCenter);
        c.Text(r.right, 13, kReg, Wd - 194, y + 20, kGrey, 150, kRight);
        y += 64;
    }
    return c.Save(png);
}
std::wstring Plain(const Sheet& s) {   // the same as text, for when there's no picture
    std::wstring o;
    for (auto& t : s.tiles) o += L"**" + t.label + L"** " + t.value + (t.sub.empty() ? L"" : L" (" + t.sub + L")") + L"\n";
    for (auto& r : s.rows) o += L"**" + r.title + L"** \u00b7 " + r.sub + L" \u00b7 " + r.v[0] + L" \u00b7 " + r.right + L"\n";
    return o;
}
// The agents or heroes someone plays most, as rows.
struct Tally { std::wstring name; std::string icon; int n = 0, w = 0, l = 0; double k = 0, d = 0, a = 0, x = 0, y = 0; };   // x / y: the last column
std::wstring Pct(double part, double all) { return all > 0 ? N(std::round(part * 100 / all)) + L"%" : L"\u2013"; }
void Most(Sheet& s, std::vector<Tally> v, const wchar_t* last, size_t rows = 3) {
    std::stable_sort(v.begin(), v.end(), [](auto& p, auto& q) { return p.n > q.n; });
    if (v.size() > rows) v.resize(rows);
    s.heading = L"Most played"; s.labels[0] = L"Matches"; s.labels[1] = L"Win rate"; s.labels[2] = L"KDA"; s.labels[3] = last;
    for (auto& t : v)
        s.rows.push_back({kGrey, t.icon, t.name, F(t.k / t.n, 1) + L" / " + F(t.d / t.n, 1) + L" / " + F(t.a / t.n, 1) + L" a match", L"",
                          {N(t.n), Pct(t.w, t.w + t.l), F((t.k + t.a) / std::max(1.0, t.d), 2), Num(t.y > 0 ? t.x / t.y : -1)}, L""});
}

// ",val match": the last match. *summary: the same in two lines of text for the embed. False: no picture (the summary may still be there).
bool MatchCard(Bot& b, const J& m, const std::string& puuid, const std::wstring& png, std::wstring* summary) {
    struct P { std::wstring name, tag, agent, sub; std::string team, icon, rank; double score, acs, k, d, a, adr, hs; bool me; };
    const J& meta = m["metadata"];
    double rounds = meta["rounds_played"].n, len = meta["game_length"].n;
    if (len > 20000) len /= 1000;   // milliseconds in some answers
    std::vector<P> all;
    std::string myteam;
    for (auto& p : m["players"]["all_players"].a) {
        const J& s = p["stats"];
        double shots = s["headshots"].n + s["bodyshots"].n + s["legshots"].n;
        int tier = (int)p["currenttier"].n;
        std::wstring agent = W(p["character"].s), rank = W(p["currenttier_patched"].s);
        all.push_back({W(p["name"].s), L"#" + W(p["tag"].s), agent, agent + (rank.empty() ? L"" : L" \u00b7 " + rank), p["team"].s, p["assets"]["agent"]["small"].s,
                       tier >= 3 ? "https://media.valorant-api.com/competitivetiers/03621f52-342b-cf4e-4f86-9350a49c6d04/" + std::to_string(tier) + "/smallicon.png" : "",
                       s["score"].n, rounds >= 2 ? s["score"].n / rounds : -1, s["kills"].n, s["deaths"].n, s["assists"].n, rounds >= 2 ? p["damage_made"].n / rounds : -1,
                       shots > 0 ? s["headshots"].n * 100 / shots : -1, p["puuid"].s == puuid});
        if (all.back().me) myteam = p["team"].s;
    }
    if (myteam.empty()) return false;
    std::stable_sort(all.begin(), all.end(), [](auto& x, auto& y) { return x.score > y.score; });
    std::string lt = myteam;
    for (auto& ch : lt) ch = (char)tolower((unsigned char)ch);
    const J& mine = m["teams"][lt.c_str()];
    bool teams = mine.t == J::Obj;   // not in deathmatch
    int won = (int)mine["rounds_won"].n, lost = (int)mine["rounds_lost"].n;
    std::wstring result = !teams ? W(meta["mode"].s) : won > lost ? L"Victory" : won < lost ? L"Defeat" : L"Draw", score = N(won) + L" \u2013 " + N(lost);
    std::vector<P> side[2];
    size_t place = 0;
    for (size_t i = 0; i < all.size(); i++) {
        if (all[i].me) place = i + 1;
        auto& v = side[!teams || all[i].team == myteam ? 0 : 1];
        if (v.size() < 10) v.push_back(all[i]);
    }
    const P& me = all[place - 1];
    std::wstring line = W(meta["map"].s) + L" \u00b7 " + W(meta["mode"].s) + L" \u00b7 " + N(len / 60) + L" min";
    *summary = L"**" + result + L"**" + (teams ? L" \u00b7 " + score : L"") + L" \u00b7 " + line + L"\n**" + N(me.k) + L"/" + N(me.d) + L"/" + N(me.a) + L"** on **" + me.agent +
               L"**" + (me.acs >= 0 ? L" \u00b7 " + N(me.acs) + L" ACS \u00b7 " + N(me.adr) + L" ADR" : L"") + (me.hs >= 0 ? L" \u00b7 " + N(me.hs) + L"% HS" : L"") +
               L" \u00b7 #" + N((double)place) + L" of " + N((double)all.size());

    Board d;
    J maps = ParseJson(Cached(b, "https://valorant-api.com/v1/maps"));
    for (auto& mp : maps["data"].a) if (_stricmp(mp["displayName"].s.c_str(), meta["map"].s.c_str()) == 0) d.banner = mp["listViewIcon"].s;
    d.result = result; d.line = line + L" \u00b7 " + Ago(meta["game_start"].n + len);
    d.side[0] = teams ? L"Your team" : L"Players"; d.side[1] = L"Enemy team";
    if (teams) { d.score = score; d.note[0] = N(won) + L" rounds"; d.note[1] = N(lost) + L" rounds"; }
    const wchar_t* labels[] = {L"ACS", L"K / D / A", L"K/D", L"ADR", L"HS%"};
    std::copy(labels, labels + 5, d.labels);
    bool mvp = false;
    for (int t = 0; t < 2; t++)
        for (auto& x : side[t]) {
            bool top = !mvp && x.score == all[0].score;   // the top score of the match
            mvp |= top;
            d.seats[t].push_back({x.name, x.tag, x.sub, {Num(x.acs), N(x.k) + L" / " + N(x.d) + L" / " + N(x.a), F(x.k / std::max(1.0, x.d), 2), Num(x.adr), Num(x.hs, L"%")}, x.icon, x.rank, x.me, top});
        }
    return DrawBoard(b, d, png);
}

// ",val shop": the shop, with a tab (a button under it) for each part. The bundles are the same for everyone. Daily skins and accessories
// are those of whoever asks: the user's are looked up here (Here), anyone else's by the tone deaf on their own PC (Relay, MyShop), where
// their Riot sign-in stays. Discord forbids a bot to ask for logins, and nobody ever gets someone else's shop.
bool Here(Bot& b, const std::string& user) { return !kHosted && b.Owner(user); }   // the bot runs on this person's own PC
bool ShopTab(const std::wstring& arg, std::wstring* tab) {   // "shop [daily|accessories|featured]": also what a button sends. No tag, so never a player
    std::wstring t = Low(Trim(arg));
    if (t.rfind(L"shop", 0) != 0 || (t.size() > 4 && t[4] != L' ')) return false;
    *tab = Trim(t.substr(4));
    return tab->empty() || *tab == L"daily" || *tab == L"accessories" || *tab == L"featured";
}
std::string Button(int style, const char* label, const std::string& id) { return "{\"type\":2,\"style\":" + std::to_string(style) + ",\"label\":\"" + label + "\",\"custom_id\":\"" + id + "\"}"; }   // 1 blue, 2 grey, 4 red
std::string Buttons(const std::string& all) { return "[{\"type\":1,\"components\":[" + all + "]}]"; }
std::string ShopTabs(const std::wstring& on) {
    std::string o;
    for (auto& x : {std::pair<const char*, const char*>{"daily", "Daily skins"}, {"accessories", "Accessories"}, {"featured", "Featured bundles"}})
        o += (o.empty() ? "" : ",") + Button(U8(on) == x.first ? 1 : 2, x.second, std::string("shop ") + x.first);
    return Buttons(o);
}
// A shop tab as one wide picture: everything in it side by side.
struct Good { std::wstring name, sub, price; std::string pic; };
bool DrawShop(Bot& b, const std::vector<Good>& v, bool art, const std::wstring& png) {   // art: the picture fills the top of its tile (bundles)
    if (png.empty() || v.empty()) return false;
    const size_t cols = std::min<size_t>(v.size(), 4), rows = (v.size() + cols - 1) / cols;
    const float Wd = 1100, gap = 14, tw = (Wd - 40 - gap * (cols - 1)) / cols, ph = art ? std::min(440.f, tw / 2) : 150, th = ph + 144;
    Canvas c(b, Wd, 40 + rows * th + (rows - 1) * gap);
    if (!c.ok) return false;
    for (size_t i = 0; i < v.size(); i++) {
        float x = 20 + (i % cols) * (tw + gap), y = 20 + (i / cols) * (th + gap);
        c.Fill({x, y, x + tw, y + th}, 0x18181c, 12);
        if (art) c.Pic(v[i].pic, {x, y, x + tw, y + ph}, true);
        else if (!v[i].pic.empty()) c.Pic(v[i].pic, {x + 14, y + 14, x + tw - 14, y + ph - 6});
        else c.Text(L"Aa", 72, kBold, x, y + 30, 0x3a3a42, tw, kCenter);   // a title: only words
        c.Text(v[i].name, 27, kSemi, x + 14, y + ph + 8, 0xffffff, tw - 28, kLeft, true);
        float pw = c.Text(v[i].price, 25, kBold, x + 14, y + th - 44, 0xffffff, tw - 28);
        c.Text(v[i].sub, 19, kReg, x + 26 + pw, y + th - 39, 0x9a9aa4, tw - 40 - pw);
    }
    return c.Save(png);
}
Reply ShopReply(Bot& b, const std::vector<Good>& v, bool art, const std::wstring& png, const wchar_t* title, const std::wstring& text) {
    Reply r;
    r.e.title = title; r.e.desc = text;
    if (DrawShop(b, v, art, png)) r.e.image = L"attachment://card.png";
    else if (!art) for (auto& g : v) r.e.desc += L"\n**" + Md(g.name) + L"** \u00b7 " + g.price + (g.sub.empty() ? L"" : L" \u00b7 " + g.sub);   // the same as text, for when there's no picture
    return r;
}
Reply ValShop(Bot& b, const J& shop, const std::wstring& png) {
    std::vector<Good> v;
    std::wstring text;
    for (auto& s : shop["data"].a) {
        if (v.size() == 8) break;
        J info = ParseJson(Cached(b, "https://valorant-api.com/v1/bundles/" + s["bundle_uuid"].s));   // its name and art (a brand new one may not be there yet)
        const std::string &name = info["data"]["displayName"].s, &more = info["data"]["displayNameSubText"].s;
        bool set = s["whole_sale_only"].b;
        std::vector<J> items = s["items"].a;
        std::stable_sort(items.begin(), items.end(), [](auto& x, auto& y) { return x["base_price"].n > y["base_price"].n; });
        Good g{name.empty() ? L"Featured bundle" : W(name + (more.empty() ? "" : " " + more)), set ? L"only as a set" : L"", N(s["bundle_price"].n) + L" VP", info["data"]["displayIcon"].s};
        text += (text.empty() ? L"**" : L"\n\n**") + Md(g.name) + L"** \u00b7 **" + g.price + L"** \u00b7 " + (set ? L"only as a set \u00b7 " : L"") + L"ends <t:" + N((double)_time64(nullptr) + s["seconds_remaining"].n) + L":R>";
        const wchar_t* sep = L"\n";
        for (auto& i : items) { text += sep + Md(W(i["name"].s)) + (set || i["base_price"].n <= 0 ? L"" : L" " + N(i["base_price"].n)); sep = L" \u00b7 "; }
        v.push_back(g);
    }
    return v.empty() ? Say(L"No featured bundles in the Valorant shop right now.") : ShopReply(b, v, true, png, L"Featured bundles", text);
}

// The user's own part of the shop. Riot has no official way to ask, so this asks its shop server the way the game does, as the user:
// with the Riot Client on this PC if it's open, else with their own sign-in to Riot's page (WebSignIn), if they made one. The login goes to
// Riot and nowhere else, and is never logged. Only the browser profile keeps the sign-in; tone deaf itself saves nothing of it.
J RiotLogin(Bot& b, bool* signed_out) {   // {accessToken, token, subject: the account's ID}; empty: the Riot Client isn't open, or (signed_out) nobody is signed in
    const wchar_t* dir = _wgetenv(L"LOCALAPPDATA");
    std::string lock = ReadAll(std::wstring(dir ? dir : L"") + L"\\Riot Games\\Riot Client\\Config\\lockfile"), out;   // there while it's open: name:pid:port:password:protocol
    std::vector<std::string> f(1);
    for (char ch : lock) if (ch == ':') f.emplace_back(); else f.back() += ch;
    if (f.size() < 5) return {};
    std::string who = "riot:" + f[3];
    char b64[256]; DWORD n = sizeof b64;
    if (!CryptBinaryToStringA((const BYTE*)who.data(), (DWORD)who.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, b64, &n)) return {};
    int code = b.Web("https://127.0.0.1:" + f[2] + "/entitlements/v1/token", &out, "Authorization: Basic " + std::string(b64, n) + "\r\n");
    *signed_out = code >= 400;   // it answers 400 at its sign-in page
    if (code != 200) return {};
    J me = ParseJson(out);
    return me["accessToken"].s.empty() || me["token"].s.empty() || me["subject"].s.empty() ? J{} : me;
}
const wchar_t kRiotAsk[] = L"https://auth.riotgames.com/authorize?redirect_uri=https%3A%2F%2Fplayvalorant.com%2Fopt_in&client_id=play-valorant-web-prod&response_type=token%20id_token&nonce=1&scope=account%20openid";
const wchar_t kRiotDone[] = L"https://playvalorant.com/opt_in#";
std::wstring RiotDir() { return ExeDir() + L"\\riot"; }   // the browser profile with the sign-in
bool RiotSaved() { return GetFileAttributesW(RiotDir().c_str()) != INVALID_FILE_ATTRIBUTES; }
bool RiotForget() {
    std::wstring dir = RiotDir() + L'\0';   // a list ends with two zeros
    for (int i = 0; i < 20 && RiotSaved(); i++) {   // its browser may still be closing
        if (i) Sleep(500);
        SHFILEOPSTRUCTW op{}; op.wFunc = FO_DELETE; op.pFrom = dir.c_str(); op.fFlags = FOF_NO_UI;
        SHFileOperationW(&op);
    }
    return !RiotSaved();
}
std::string RiotAccess(const std::wstring& end, const std::string& part = "access_token=") {   // the pass in the address Riot's page ends on; it goes into a header: nothing else gets through
    std::string u = U8(end), t;
    size_t p = u.find(part);
    if (p != std::string::npos) { p += part.size(); t = u.substr(p, u.find('&', p) - p); }
    return std::all_of(t.begin(), t.end(), [](unsigned char ch) { return isalnum(ch) || strchr("-_.~+/=", ch); }) ? t : "";
}
std::wstring RiotEnd() { return WebSignIn(kRiotAsk, kRiotDone, RiotDir(), nullptr, 25000); }   // "": nobody is signed in there any more
J RiotWeb(Bot& b, const std::wstring& end) {   // the same as RiotLogin, from the saved sign-in, with the account's name and tag
    std::string pass = RiotAccess(end), hdr = "Authorization: Bearer " + pass + "\r\n", ent, me;
    if (pass.empty() || b.Web("https://entitlements.auth.riotgames.com/api/token/v1", &ent, hdr, "{}") != 200 || b.Web("https://auth.riotgames.com/userinfo", &me, hdr) != 200) return {};
    const J who = ParseJson(me);
    const std::string token = ParseJson(ent)["entitlements_token"].s, &sub = who["sub"].s;
    return token.empty() || sub.empty() ? J{} : ParseJson("{\"accessToken\":" + Js(pass) + ",\"token\":" + Js(token) + ",\"subject\":" + Js(sub) + ",\"name\":" + Js(who["acct"]["game_name"].s) + ",\"tag\":" + Js(who["acct"]["tag_line"].s) + "}");
}
const char kNoLogin[] = "isn't open and signed in";   // in the answer when the shop needs a login: then the user is asked, privately
std::wstring Ini() { return ExeDir() + L"\\paint.ini"; }
bool RiotAsks() { return GetPrivateProfileIntW(L"Discord", L"riot_ask", 1, Ini().c_str()) != 0; }   // 0: "Don't show again"
Reply NoLogin(bool slash) {
    return Say(L"The Riot Client " + W(kNoLogin) + L" on the PC the bot runs on. Open it, then press the tab again." + (!slash && RiotAsks() ? L" Or type `/val signin` to sign in once, so it can stay closed." : L""));
}
Reply PressForYours() { return Say(L"Press a tab to see your own shop. Only you see the answer."); }   // typed: only a / command or a button can be passed on to someone's PC
const char kEnded[] = "sign-in has ended";   // in the answer when the saved one doesn't work any more
Embed SignInBox(bool ended = false) {   // on someone's own PC (MyShop); only they see it
    Embed e;
    if (RiotSaved() && !ended) {
        e.title = L"You're signed in to Riot on your PC";
        e.desc = L"`/val shop` shows your own shop while tone deaf is running there. Signing out deletes that sign-in from your PC.";
        e.tabs = Buttons(Button(1, "My daily skins", "shop daily") + "," + Button(2, "Sign in again", "riot in") + "," + Button(4, "Sign out", "riot out"));
        return e;
    }
    e.title = ended ? L"Your Riot sign-in has ended" : L"Sign in to see your own shop";
    e.desc = L"Riot's own sign-in page opens in a window **on your PC**. Tick **Stay signed in** there, so you only do this once.\n\n"
             L"Your password and the sign-in stay on your PC: this bot and Discord never get them. If a message here ever gives you a link to sign in to Riot with, don't use it. `/val signin` signs you out again.";
    e.tabs = Buttons(Button(1, "Sign in on my PC", "riot in"));
    return e;
}
Embed SignInCard(bool failed = false) {   // only the user sees it. failed: the shop just found no login
    Embed e;
    if (RiotSaved() && failed) {
        e.title = L"Your Riot sign-in has ended";
        e.desc = L"Sign in again to see your shop without the Riot Client. Tick **Stay signed in**, or it ends when the window closes.";
        e.tabs = Buttons(Button(1, "Sign in again", "riot in") + "," + Button(2, "Don't show again", "riot never"));
        return e;
    }
    if (RiotSaved()) {
        e.title = L"Your shop works without the Riot Client";
        e.desc = L"You signed in to Riot on your PC. Signing out deletes that sign-in from it.";
        e.tabs = Buttons(Button(2, "Sign in again", "riot in") + "," + Button(4, "Sign out", "riot out"));
        return e;
    }
    e.title = L"See your shop without the Riot Client?";
    e.desc = L"Sign in to Riot once, and `,val shop` works with the Riot Client closed. Riot's own sign-in page opens in a window on the PC the bot runs on. Tick **Stay signed in** there.\n\n"
             L"The bot never gets your password. The sign-in stays on that PC, encrypted, and is only used to look up your shop. `/val signin` signs you out again.";
    e.tabs = Buttons(Button(1, "Sign in once", "riot in") + "," + Button(2, "Don't show again", "riot never"));
    return e;
}
Reply MyCards(Bot& b, const J& store, bool extras, const std::wstring& png) {   // the four daily skins, or the accessories (extras)
    struct Kind { const char *id, *path; const wchar_t* name; };
    static const Kind kinds[] = {{"d5f120f8-ff8c-4aac-92ea-f2b5acbe9475", "sprays/", L"Spray"}, {"dd3bf334-87f3-40bd-b043-682a57a8dc3a", "buddies/levels/", L"Gun buddy"},
                                 {"3f296c07-64c3-494c-923b-fe692a4fa1bd", "playercards/", L"Player card"}, {"de7caa6b-adf7-4588-bbd1-143831e786c6", "playertitles/", L"Title"}};
    const J& part = store[extras ? "AccessoryStore" : "SkinsPanelLayout"];
    std::vector<Good> v;
    for (auto& x : part[extras ? "AccessoryStoreOffers" : "SingleItemStoreOffers"].a) {
        const J &o = extras ? x["Offer"] : x, &item = o["Rewards"].a.empty() ? J::None() : o["Rewards"].a[0];
        Kind k{"", extras ? "" : "weapons/skinlevels/", extras ? L"Accessory" : L""};
        if (extras) for (auto& y : kinds) if (item["ItemTypeID"].s == y.id) k = y;
        J info = *k.path ? ParseJson(Cached(b, "https://valorant-api.com/v1/" + (k.path + (extras ? item["ItemID"].s : o["OfferID"].s)))) : J{};
        const J& i = info["data"];
        std::string name = i["displayName"].s;
        if (!strcmp(k.path, "buddies/levels/")) {   // these have only an internal name ("Hypebeast2"): the buddy itself has the real one
            J all = ParseJson(Cached(b, "https://valorant-api.com/v1/buddies"));
            for (auto& y : all["data"].a) for (auto& l : y["levels"].a) if (l["uuid"].s == item["ItemID"].s) name = y["displayName"].s;
        }
        v.push_back({name.empty() ? (extras ? L"A new accessory" : L"A new skin") : W(name), k.name, o["Cost"].o.empty() ? L"" : N(o["Cost"].o[0].second.n) + (extras ? L" KC" : L" VP"),
                     i["fullTransparentIcon"].s.empty() ? i["displayIcon"].s : i["fullTransparentIcon"].s});
    }
    if (v.empty()) return Say(L"Riot's shop didn't list anything here. Try again in a minute.");
    return ShopReply(b, v, false, png, extras ? L"Accessories" : L"Daily skins",
                     L"New ones <t:" + N((double)_time64(nullptr) + part[extras ? "AccessoryStoreRemainingDurationInSeconds" : "SingleItemOffersRemainingDurationInSeconds"].n) + L":R>" + (extras ? L" \u00b7 prices in Kingdom Credits" : L""));
}
Reply ValMine(Bot& b, const J& riot, std::string region, bool extras, const std::wstring& png) {
    if (region == "latam" || region == "br") region = "na";   // they share a server
    if (region != "na" && region != "eu" && region != "ap" && region != "kr") return Say(L"Couldn't tell which region your Riot account is in.");   // it's part of the address the login goes to: nothing else gets in there
    std::string out, version;
    if (b.Web("https://valorant-api.com/v1/version", &out) == 200) version = ParseJson(out)["data"]["riotClientVersion"].s;
    int code = b.Web("https://pd." + region + ".a.pvp.net/store/v3/storefront/" + riot["subject"].s, &out,
                     "Authorization: Bearer " + riot["accessToken"].s + "\r\nX-Riot-Entitlements-JWT: " + riot["token"].s + "\r\nX-Riot-ClientVersion: " + version +
                     "\r\nX-Riot-ClientPlatform: ew0KCSJwbGF0Zm9ybVR5cGUiOiAiUEMiLA0KCSJwbGF0Zm9ybU9TIjogIldpbmRvd3MiLA0KCSJwbGF0Zm9ybU9TVmVyc2lvbiI6ICIxMC4wLjE5MDQyLjEuMjU2LjY0Yml0IiwNCgkicGxhdGZvcm1DaGlwc2V0IjogIlVua25vd24iDQp9\r\n", "{}");
    if (code == 400 || code == 401) return Say(L"Riot's shop didn't accept the login. Close the Riot Client and open it again, or sign in again with `/val signin`, then try once more.");
    if (code != 200) return Say(Failed(L"Riot's shop", code));
    return MyCards(b, ParseJson(out), extras, png);
}

// Whose shop it is: the account the Riot Client on this PC is signed in to comes first, so it isn't always the one of the saved sign-in.
Reply Whose(Reply r, const J& account, bool signed_out) {   // signed_out: the client is open with nobody signed in (changing accounts), so this is the saved one
    r.e.author = account["name"].s.empty() ? L"Valorant shop" : W(account["name"].s) + L"#" + W(account["tag"].s);
    if (signed_out) r.e.footer = L"The Riot Client is open but signed out, so this is the saved account. Sign in there, then press the tab again.";
    return r;
}

// Someone's own shop, looked up on their own PC (tone deaf's --card). No stats key there: Riot itself says the name and the region.
Reply ShopHere(Bot& b, const std::wstring& end, bool extras, const std::wstring& png) {
    if (end.empty()) return Say(L"Your Riot " + W(kEnded) + L".");
    const J riot = RiotWeb(b, end);
    if (riot.t != J::Obj) return Say(L"Riot's sign-in service didn't answer. Try again in a minute.");
    std::string out;
    b.Web("https://riot-geo.pas.si.riotgames.com/pas/v1/product/valorant", &out, "Authorization: Bearer " + riot["accessToken"].s + "\r\n", "{\"id_token\":" + Js(RiotAccess(end, "id_token=")) + "}", L"", L"PUT");
    return Whose(ValMine(b, riot, ParseJson(out)["affinities"]["live"].s, extras, png), riot, false);
}

// ",val name#tag": the last 10 matches. ",val profile name#tag": rank, peak, win rate, KDA and the rest over those matches.
// ",val match name#tag": the last match as a scoreboard. All as a picture saved to png (runs in the --card helper).
Reply Val(Bot& b, const std::wstring& arg, bool slash, const std::wstring& png) {
    std::wstring name, tag, view, tab;
    bool shop = ShopTab(arg, &tab), mine = shop && (tab == L"daily" || tab == L"accessories");
    if (!shop && !BotValId(arg, &name, &tag, &view))
        return Say(slash ? L"Type the Riot ID with its tag, like `name#1234`" : L"Type the Riot ID with its tag: `,val name#1234`, `,val profile name#1234` or `,val match name#1234`");
    std::string key;
    { std::lock_guard<std::mutex> l(g_sm); key = BotUnprotectToken(g_valkey); }
    if (key.empty()) return Say(L"Valorant stats need a free HenrikDev API key: paste it in the paint dashboard, under Bot.");
    std::string out, hdr = "Authorization: " + key + "\r\n", id = "/" + Url(name) + "/" + Url(tag), api = "https://api.henrikdev.xyz/valorant";
    J riot;
    bool signed_out = false;
    if (mine && (riot = RiotLogin(b, &signed_out)).t != J::Obj && (!RiotSaved() || (riot = RiotWeb(b, RiotEnd())).t != J::Obj)) return NoLogin(slash);
    int code = b.Web(api + (mine ? "/v1/by-puuid/account/" + riot["subject"].s : shop ? "/v2/store-featured" : "/v1/account" + id), &out, hdr);   // mine: for the region and its name
    if (code == 404 && !shop) return Say(L"No Valorant account called **" + Md(name) + L"#" + Md(tag) + L"**.");
    if (code == 401 || code == 403) return Say(L"The Valorant key doesn't work. Paste a new one in the app (Settings > Discord).");
    if (code == 429) return Say(L"Too many Valorant lookups right now. Try again in a minute.");
    if (code != 200) return Say(Failed(L"the Valorant stats service", code));
    if (mine) { J me = ParseJson(out)["data"]; return Whose(ValMine(b, riot, me["region"].s, tab == L"accessories", png), me, signed_out); }
    if (shop) return ValShop(b, ParseJson(out), png);
    J acc = ParseJson(out), mmr, ms;
    const J& a = acc["data"];
    id = "/" + a["region"].s + id;
    if (b.Web(api + "/v2/mmr" + id, &out, hdr) == 200) mmr = ParseJson(out);
    if (b.Web(api + "/v3/matches" + id + (view == L"match" ? "?size=1" : "?size=10"), &out, hdr) == 200) ms = ParseJson(out, true);   // without rounds and kills: most of the data
    out = std::string();
    const J& cur = mmr["data"]["current_data"];
    std::wstring tier = W(cur["currenttierpatched"].s), rr = tier.empty() || tier == L"Unrated" ? L"" : L" \u00b7 " + N(cur["ranking_in_tier"].n) + L" RR";
    if (tier.empty()) tier = L"Unrated";
    ValStats st;
    std::vector<ValRow> rows;
    std::wstring lines;   // the text version, if there's no picture
    for (auto& m : ms["data"].a) { ValRow row; if (ValRead(m, a["puuid"].s, row, st)) { rows.push_back(row); lines += ValText(row) + L"\n"; } }
    Reply r;
    r.e.author = W(a["name"].s) + L"#" + W(a["tag"].s) + L" \u00b7 Level " + N(a["account_level"].n);
    r.e.icon = W(a["card"]["small"].s);
    r.e.thumb = W(cur["images"]["small"].s);
    const wchar_t* pic = L"attachment://card.png";
    if (view == L"match") {
        std::wstring sum;
        if (!ms["data"].a.empty() && MatchCard(b, ms["data"].a[0], a["puuid"].s, png, &sum)) r.e.image = pic;
        r.e.desc = (sum.empty() ? L"No recent matches." : sum) + L"\nRank **" + tier + L"**" + rr;
        r.e.thumb.clear();   // the picture says it all
        return r;
    }
    Sheet s;
    s.banner = a["card"]["wide"].s; s.rank = cur["images"]["small"].s;
    s.name = W(a["name"].s); s.tag = L"#" + W(a["tag"].s);
    s.line = L"Level " + N(a["account_level"].n) + L" \u00b7 " + tier + rr;
    std::wstring wl = N(st.wins) + L"W " + N(st.losses) + L"L";
    s.line2 = L"Last " + N(st.games) + L" matches" + (view.empty() ? L" \u00b7 " + wl : L"");
    if (view.empty()) {
        r.e.desc = L"Rank **" + tier + L"**" + rr + (st.games ? L" \u00b7 " + wl + L" in the last " + N(st.games) : L"");
        const wchar_t* labels[] = {L"K / D / A", L"K/D", L"ACS", L"HS%"};
        std::copy(labels, labels + 4, s.labels);
        for (auto& x : rows) {
            UINT32 tone = !x.teams || x.won == x.lost ? kGrey : x.won > x.lost ? kWin : kLoss;
            s.rows.push_back({tone, x.icon, !x.teams ? x.mode : x.won > x.lost ? L"Victory" : x.won < x.lost ? L"Defeat" : L"Draw", x.map + (x.teams ? L" \u00b7 " + x.mode : L"") + L" \u00b7 " + x.agent,
                              x.teams ? N(x.won) + L" \u2013 " + N(x.lost) : L"", {N(x.k) + L" / " + N(x.d) + L" / " + N(x.a), F(x.k / std::max(1.0, (double)x.d), 2), Num(x.acs), Num(x.hs, L"%")}, Ago(x.start)});
        }
        if (!rows.empty() && DrawSheet(b, s, png)) { r.e.image = pic; r.e.thumb.clear(); }
        else r.e.desc += L"\n\n" + (lines.empty() ? std::wstring(L"No recent matches.") : lines);
        return r;
    }
    const J& peak = mmr["data"]["highest_rank"];
    std::wstring region = W(a["region"].s);
    for (auto& ch : region) ch = towupper(ch);
    s.line = L"Level " + N(a["account_level"].n) + (region.empty() ? L"" : L" \u00b7 " + region);
    double g = std::max(1, st.games), rd = st.rounds, d = std::max(1, st.d);
    std::wstring top = W(peak["patched_tier"].s);
    s.tiles = {{L"Rank", tier, rr.empty() ? L"" : rr.substr(3)}, {L"Peak rank", top.empty() ? L"\u2013" : top, W(peak["season"].s)},
               {L"Win rate", Pct(st.wins, st.wins + st.losses), wl}, {L"KDA", F((st.k + st.a) / d, 2), F(st.k / g, 1) + L" / " + F(st.d / g, 1) + L" / " + F(st.a / g, 1) + L" a match"},
               {L"K/D", F(st.k / d, 2), L""}, {L"ACS", Num(rd ? st.score / rd : -1), L"combat score a round"}, {L"ADR", Num(rd ? st.dmg / rd : -1), L"damage a round"}, {L"Headshots", Pct(st.hs, st.shots), L""}};
    std::vector<Tally> agents;
    for (auto& x : rows) {
        auto t = std::find_if(agents.begin(), agents.end(), [&](auto& y) { return y.name == x.agent; });
        if (t == agents.end()) { agents.push_back({x.agent, x.icon}); t = agents.end() - 1; }
        t->n++; t->k += x.k; t->d += x.d; t->a += x.a;
        if (x.teams && x.won != x.lost) (x.won > x.lost ? t->w : t->l)++;
        if (x.acs >= 0) { t->x += x.acs; t->y++; }
    }
    Most(s, agents, L"ACS");
    r.e.author.clear(); r.e.icon.clear();
    r.e.title = Md(s.name + s.tag);
    r.e.url = L"https://tracker.gg/valorant/profile/riot/" + W(Url(W(a["name"].s))) + L"%23" + W(Url(W(a["tag"].s))) + L"/overview";
    r.e.desc = L"[See the full profile on tracker.gg](" + r.e.url + L")";
    if (DrawSheet(b, s, png)) { r.e.image = pic; r.e.thumb.clear(); } else r.e.desc = Plain(s) + r.e.desc;
    return r;
}

// ---------------------------------------------------------------- Deadlock (deadlock-api.com: public, no key)
const std::string kDl = "https://api.deadlock-api.com/v1";
struct DlMatch { int hero = 0, team = 0, k = 0, d = 0, a = 0, badge = 0, mode = 0, kind = 0; double id = 0, start = 0, secs = 0, souls = 0, hits = 0; bool won = false; };
std::vector<DlMatch> DlRead(const J& h) {   // a player's match history, newest first
    std::vector<DlMatch> v;
    for (auto& m : h.a) {
        DlMatch x;
        x.id = m["match_id"].n; x.hero = (int)m["hero_id"].n; x.team = (int)m["player_team"].n; x.k = (int)m["player_kills"].n; x.d = (int)m["player_deaths"].n; x.a = (int)m["player_assists"].n;
        x.badge = (int)m["ranked_display_badge"].n; x.mode = (int)m["game_mode"].n; x.kind = (int)m["match_mode"].n;
        x.start = m["start_time"].n; x.secs = m["match_duration_s"].n; x.souls = m["net_worth"].n; x.hits = m["last_hits"].n;
        x.won = m["match_result"].t == J::Num && (int)m["match_result"].n == x.team;   // match_result: the team that won
        v.push_back(x);
    }
    std::stable_sort(v.begin(), v.end(), [](auto& p, auto& q) { return p.start > q.start; });
    return v;
}
std::wstring DlMode(int mode, int kind) {
    return mode == 4 ? L"Street Brawl" : kind == 4 ? L"Ranked" : kind == 2 ? L"Private" : kind == 3 ? L"Bots" : kind == 7 ? L"Hero Labs" : L"Standard";
}
std::wstring Souls(double v) { return v < 1000 ? N(v) : F(v / 1000, 1) + L"k"; }
Line DlLine(const DlMatch& m, const std::wstring& hero, const std::string& icon) {
    return {m.won ? kWin : kLoss, icon, m.won ? L"Victory" : L"Defeat", hero + L" \u00b7 " + DlMode(m.mode, m.kind), Dur(m.secs),
            {N(m.k) + L" / " + N(m.d) + L" / " + N(m.a), F((m.k + m.a) / std::max(1.0, (double)m.d), 2), Souls(m.souls), Num(m.secs > 0 ? m.souls * 60 / m.secs : -1)}, Ago(m.start)};
}
struct Heroes {   // names and pictures by hero id
    J all;
    explicit Heroes(Bot& b) : all(ParseJson(Cached(b, kDl + "/assets/heroes?only_active=true"))) {}
    const J& operator[](int id) const { for (auto& h : all.a) if ((int)h["id"].n == id) return h; return J::None(); }
    std::wstring Name(int id) const { auto& n = (*this)[id]["name"].s; return n.empty() ? L"Hero " + N(id) : W(n); }
    std::string Pic(int id, const char* k = "icon_image_small") const { return (*this)[id]["images"][k].s; }
};
std::wstring DlRank(const J& ranks, int badge) {   // 116 -> "Eternus 6"
    if (badge >= 10) for (auto& r : ranks.a) if ((int)r["tier"].n == badge / 10) return W(r["name"].s) + L" " + N(badge % 10);
    return L"Unranked";
}

// ",dl match": both teams of a match, like ,val match. *text: the result in a line for the embed.
bool DlMatchCard(Bot& b, const DlMatch& mine, const std::string& id, const Heroes& heroes, const J& ranks, const std::wstring& png, std::wstring* text) {
    std::string out, ids;
    char mid[24]; snprintf(mid, 24, "%.0f", mine.id);
    if (b.Web(kDl + "/matches/" + mid + "/metadata", &out) != 200) return false;
    J doc = ParseJson(out, true);
    const J& m = doc["match_info"];
    std::vector<const J*> all;
    for (auto& p : m["players"].a) { all.push_back(&p); ids += (ids.empty() ? "" : ",") + std::to_string((long long)p["account_id"].n); }
    if (all.empty()) return false;
    std::map<std::string, std::wstring> names;
    if (b.Web(kDl + "/players/steam?account_ids=" + ids, &out) == 200) for (auto& p : ParseJson(out, true).a) names[std::to_string((long long)p["account_id"].n)] = W(p["personaname"].s);
    std::stable_sort(all.begin(), all.end(), [](auto x, auto y) { return (*x)["net_worth"].n > (*y)["net_worth"].n; });
    Board d;
    d.banner = heroes.Pic(mine.hero, "background_image");
    d.result = mine.won ? L"Victory" : L"Defeat";
    d.line = DlMode(mine.mode, mine.kind) + L" \u00b7 " + Dur(mine.secs) + L" \u00b7 " + Ago(mine.start + mine.secs);
    d.side[0] = L"Your team"; d.side[1] = L"Enemy team";
    const wchar_t* labels[] = {L"Souls", L"K / D / A", L"Damage", L"Objectives", L"Healing"};
    std::copy(labels, labels + 5, d.labels);
    double kills[2] = {}, souls[2] = {};
    for (auto pp : all) {
        const J &p = *pp, &st = p["stats"].a.empty() ? J::None() : p["stats"].a.back();   // the last one: the end of the match
        std::string pid = std::to_string((long long)p["account_id"].n);
        int t = (int)p["team"].n == mine.team ? 0 : 1, hero = (int)p["hero_id"].n, badge = (int)p["player_rank_data"]["initial_display_rank"].n;
        kills[t] += p["kills"].n; souls[t] += p["net_worth"].n;
        d.seats[t].push_back({names[pid].empty() ? L"Player" : names[pid], L"", heroes.Name(hero) + (badge ? L" \u00b7 " + DlRank(ranks, badge) : L""),
                              {Souls(p["net_worth"].n), N(p["kills"].n) + L" / " + N(p["deaths"].n) + L" / " + N(p["assists"].n), Souls(st["player_damage"].n), Souls(st["boss_damage"].n), Souls(st["player_healing"].n)},
                              heroes.Pic(hero), "", pid == id, (int)p["mvp_rank"].n == 1});
    }
    d.score = N(kills[0]) + L" \u2013 " + N(kills[1]);
    for (int t = 0; t < 2; t++) d.note[t] = Souls(souls[t]) + L" souls";
    *text = L"**" + d.result + L"** \u00b7 " + d.score + L" \u00b7 " + d.line;
    return DrawBoard(b, d, png);
}

// ",dl name": the last 10 matches. ",dl profile name": rank, win rate, KDA, most played heroes, and their Statlocker page.
// ",dl match name": the last match. All as a picture saved to png (runs in the --card helper).
Reply Deadlock(Bot& b, const std::wstring& arg, bool slash, const std::wstring& png) {
    std::wstring who, view;
    if (!BotDlId(arg, &who, &view))
        return Say(slash ? L"Type a Steam name, a Steam ID or a profile link." : L"Type a Steam name, ID or profile link: `,dl name`, `,dl profile name` or `,dl match name`");
    std::string out;
    if (who.rfind(L"id/", 0) == 0) {   // steamcommunity.com/id/name: Steam's own page tells the number
        b.Web("https://steamcommunity.com/id/" + Url(who.substr(3)) + "?xml=1", &out);
        size_t p = out.find("<steamID64>");
        std::wstring nr;
        if (p == std::string::npos || !BotDlId(W(out.substr(p + 11, 17)), &nr, &view)) return Say(L"No Steam profile called **" + Md(who.substr(3)) + L"**.");
        BotDlId(arg, &who, &view);   // view again
        who = nr;
    }
    bool number = std::all_of(who.begin(), who.end(), [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; });
    int code = 0;
    J found;
    if (number && who.size() > 5 && (code = b.Web(kDl + "/players/steam?account_ids=" + U8(who), &out)) == 200) found = ParseJson(out, true);
    for (int any = 0; any < 2 && found.a.empty(); any++)   // by name: people who play now first, then anyone
        if ((code = b.Web(kDl + "/players/steam-search?limit=10&search_query=" + Url(who) + (any ? "&min_matches_played_last_30d=0" : ""), &out)) == 200) found = ParseJson(out, true);
    if (found.a.empty()) return Say(code == 200 || code == 404 ? L"No Deadlock player called **" + Md(who) + L"**. A Steam profile link always works." : Failed(L"the Deadlock stats service", code));
    const J* pl = &found.a[0];
    for (auto& p : found.a) if (Low(W(p["personaname"].s)) == Low(who)) { pl = &p; break; }   // the exact name before a similar one
    std::string id = std::to_string((long long)(*pl)["account_id"].n);
    std::wstring name = W((*pl)["personaname"].s);
    if ((code = b.Web(kDl + "/players/" + id + "/match-history", &out)) != 200) return Say(Failed(L"the Deadlock stats service", code));
    std::vector<DlMatch> v = DlRead(ParseJson(out));
    J rank;
    if (b.Web(kDl + "/players/" + id + "/rank", &out) == 200) rank = ParseJson(out);
    out = std::string();
    int badge = (int)rank["badge"].n;
    Heroes heroes(b);
    J ranks = ParseJson(Cached(b, kDl + "/assets/ranks"));
    std::wstring tier = DlRank(ranks, badge);
    Reply r;
    r.e.author = name; r.e.icon = W((*pl)["avatarmedium"].s);
    const wchar_t* pic = L"attachment://card.png";
    auto tally = [](Tally& t, const DlMatch& m) { t.n++; (m.won ? t.w : t.l)++; t.k += m.k; t.d += m.d; t.a += m.a; t.x += m.souls; t.y += m.secs / 60; };
    if (view == L"match") {
        std::wstring text;
        if (!v.empty() && DlMatchCard(b, v[0], id, heroes, ranks, png, &text)) r.e.image = pic;
        if (text.empty() && !v.empty()) { Sheet s; s.rows.push_back(DlLine(v[0], heroes.Name(v[0].hero), "")); text = Plain(s) + L"The full scoreboard isn't there yet: it can take a while after a match."; }
        r.e.desc = (v.empty() ? L"No matches yet." : text) + L"\nRank **" + tier + L"**";
        return r;
    }
    Sheet s;
    s.name = name;
    if (badge >= 10) s.rank = kDl + "/assets/ranks/" + std::to_string(badge / 10) + "/" + std::to_string(badge % 10) + "/image";
    if (view.empty()) {
        Tally t;
        for (size_t i = 0; i < v.size() && i < 10; i++) { tally(t, v[i]); s.rows.push_back(DlLine(v[i], heroes.Name(v[i].hero), heroes.Pic(v[i].hero))); }
        std::wstring wl = N(t.w) + L"W " + N(t.l) + L"L";
        const wchar_t* labels[] = {L"K / D / A", L"KDA", L"Souls", L"Souls/min"};
        std::copy(labels, labels + 4, s.labels);
        if (!v.empty()) s.banner = heroes.Pic(v[0].hero, "background_image");
        s.line = tier; s.line2 = L"Last " + N(t.n) + L" matches \u00b7 " + wl;
        r.e.desc = L"Rank **" + tier + L"**" + (t.n ? L" \u00b7 " + wl + L" in the last " + N(t.n) : L"\nNo matches yet.");
        if (t.n && DrawSheet(b, s, png)) r.e.image = pic; else r.e.desc += L"\n\n" + Plain(s);
        return r;
    }
    Tally all, last;
    double hits = 0;
    std::map<int, Tally> by;
    for (auto& m : v) {
        if (m.mode != 1 || m.kind == 2 || m.kind == 3) continue;   // real matches: no Street Brawl, private lobbies or bots
        tally(all, m); hits += m.hits;
        if (last.n < 20) tally(last, m);
        Tally& h = by[m.hero];
        if (!h.n) { h.name = heroes.Name(m.hero); h.icon = heroes.Pic(m.hero); }
        tally(h, m);
    }
    int main = 0;
    std::vector<Tally> played;
    for (auto& [hid, t] : by) { played.push_back(t); if (!main || t.n > by[main].n) main = hid; }
    double g = std::max(1, all.n), d = std::max(1.0, all.d);
    s.banner = heroes.Pic(main, "background_image");
    s.line = main ? L"Mains " + heroes.Name(main) : L"No matches yet";
    s.line2 = v.empty() ? L"" : L"Last match " + Ago(v[0].start + v[0].secs);
    s.tiles = {{L"Rank", tier, L""}, {L"Win rate", Pct(all.w, all.n), N(all.w) + L"W " + N(all.l) + L"L"}, {L"Last " + N(last.n), Pct(last.w, last.n), N(last.w) + L"W " + N(last.l) + L"L"},
               {L"Matches", N(all.n), N(all.y / 60) + L" hours"}, {L"KDA", F((all.k + all.a) / d, 2), F(all.k / g, 1) + L" / " + F(all.d / g, 1) + L" / " + F(all.a / g, 1) + L" a match"},
               {L"K/D", F(all.k / d, 2), L""}, {L"Souls", Num(all.y > 0 ? all.x / all.y : -1), L"a minute"}, {L"Last hits", N(hits / g), L"a match"}};
    Most(s, played, L"Souls/min");
    r.e.author.clear(); r.e.icon.clear();
    r.e.title = Md(name);
    r.e.url = L"https://statlocker.gg/profile/" + W(id);
    r.e.desc = L"[See the full profile on Statlocker](" + r.e.url + L")";
    if (DrawSheet(b, s, png)) r.e.image = pic; else r.e.desc = Plain(s) + r.e.desc;
    return r;
}

#ifdef OVERWATCH
#include "bot_overwatch.h"
#endif

// ",val" and ",dl", from the recorder: the --card helper looks it up and draws it (CardJob), this posts what it left.
Reply Card(const BotCmd& c, bool slash) {
    static std::mutex one; std::lock_guard<std::mutex> l(one);   // one at a time: the game comes first
    std::wstring base = TempFile(L"");
    WriteAll(base + L".req", "{\"name\":" + Jw(c.name) + ",\"arg\":" + Jw(c.arg) + ",\"slash\":" + (slash ? "true}" : "false}"));   // in a file: what people type never gets on a command line
    bool ok = Bot::Helper(L"--card \"" + base + L"\"", 90000);
    Reply r;
    r.e.raw = ReadAll(base + L".json");
    r.clip.path = base + L".png"; r.clip.name = L"card"; r.temp = true;
    DeleteFileW((base + L".req").c_str()); DeleteFileW((base + L".json").c_str());
    if (ok && !r.e.raw.empty() && r.e.raw.find("attachment://card.png") != std::string::npos && FileSize(r.clip.path)) return r;
    DeleteFileW(r.clip.path.c_str());
    r.clip = {}; r.temp = false;
    return ok && !r.e.raw.empty() ? r : Say(L"Looking that up took too long. Try again in a minute.");
}

// ---------------------------------------------------------------- Roblox, songs
constexpr const char* kGroup = "464990628";   // the community ,group and ,upload are about: "do you paint"
constexpr const wchar_t* kGroupDiscord = L"https://discord.gg/emFesHSseD";
std::wstring RobloxPic(Bot& b, const std::string& what) {   // its address, or ""
    std::string out;
    for (int i = 0; i < 3; i++) {   // a new picture can take a moment to render
        if (i) b.Wait(1500);
        b.Web("https://thumbnails.roblox.com/v1/" + what + "&size=420x420&format=Png", &out);
        const J t = ParseJson(out);
        if (!t["data"].a.empty() && t["data"].a[0]["state"].s == "Completed") return W(t["data"].a[0]["imageUrl"].s);
    }
    return L"";
}
std::wstring About(const std::string& s) {   // what someone wrote about it, without its empty lines
    std::wstring o;
    for (wchar_t ch : W(s).substr(0, 300)) if (ch != L'\r' && (ch != L'\n' || (!o.empty() && o.back() != L'\n'))) o += ch;
    return (o = Trim(o)).empty() ? L"" : Md(o) + L"\n\n";
}
Reply Group(Bot& b) {   // ,group
    std::string out;
    const int code = b.Web(std::string("https://groups.roblox.com/v1/groups/") + kGroup, &out);
    const J g = ParseJson(out);
    if (code != 200 || g["name"].s.empty()) return Say(Failed(L"Roblox", code));
    const J& own = g["owner"];
    Reply r;
    r.e.title = Md(W(g["name"].s));
    r.e.url = L"https://www.roblox.com/communities/" + W(kGroup);
    r.e.desc = About(g["description"].s) + L"[Open group](" + r.e.url + L") \u00b7 " + N(g["memberCount"].n) + (g["memberCount"].n == 1 ? L" member" : L" members") +
               (own["username"].s.empty() ? L"" : L" \u00b7 By [" + Md(W(own["displayName"].s)) + L" (@" + Md(W(own["username"].s)) + L")](https://www.roblox.com/users/" + N(own["userId"].n) + L"/profile)") + L"\n**Discord:** " + kGroupDiscord;
    r.e.image = RobloxPic(b, std::string("groups/icons?groupIds=") + kGroup);
    r.e.footer = L"Roblox";
    return r;
}
Reply Newest(Bot& b) {   // ,upload: the newest item in the group's store
    std::string out;
    const int code = b.Web(std::string("https://catalog.roblox.com/v1/search/items/details?Category=1&CreatorTargetId=") + kGroup + "&CreatorType=2&SortType=3&Limit=30", &out);   // 3: the latest first
    const J all = ParseJson(out);
    if (code != 200 || all["data"].t != J::Arr) return Say(Failed(L"Roblox", code));
    const J* x = nullptr;
    for (auto& i : all["data"].a) if (!x || i["itemCreatedUtc"].s > (*x)["itemCreatedUtc"].s) x = &i;
    if (!x) return Say(L"There's nothing in the group's store right now.");
    const std::string id = U8(N((*x)["id"].n));
    const bool bundle = (*x)["itemType"].s == "Bundle";
    const J &price = (*x)["price"], &kind = (*x)["taxonomy"];
    tm t{}; const bool dated = sscanf((*x)["itemCreatedUtc"].s.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) == 6;
    t.tm_year -= 1900; t.tm_mon--;
    Reply r;
    r.e.title = Md(W((*x)["name"].s));
    r.e.url = (bundle ? L"https://www.roblox.com/bundles/" : L"https://www.roblox.com/catalog/") + W(id);
    r.e.desc = About((*x)["description"].s) + L"[Open item](" + r.e.url + L")" + (kind.a.empty() ? L"" : L" \u00b7 " + Md(W(kind.a[0]["taxonomyName"].s))) +
               L" \u00b7 " + (price.t == J::Null ? L"Not for sale" : price.n > 0 ? N(price.n) + L" Robux" : L"Free") + (dated ? L" \u00b7 Uploaded <t:" + N((double)_mkgmtime64(&t)) + L":R>" : L"");
    r.e.image = RobloxPic(b, (bundle ? "bundles/thumbnails?bundleIds=" : "assets?assetIds=") + id);
    r.e.footer = L"Roblox";
    return r;
}
Reply Roblox(Bot& b, const std::wstring& arg) {   // avatar picture and profile link (Roblox's public API, no key)
    std::wstring name;
    for (wchar_t ch : arg) if (iswalnum(ch) || ch == L'_') name += ch;   // usernames are letters, digits and _ (drops quotes and @)
    if (name.empty()) return Say(L"Type a Roblox username: `,roblox name`");
    std::string out;
    int code = b.Web("https://users.roblox.com/v1/usernames/users", &out, "", "{\"usernames\":[" + Jw(name) + "],\"excludeBannedUsers\":false}");
    J found = ParseJson(out);
    if (found["data"].a.empty()) return Say(code == 200 ? L"No Roblox user called **" + Md(name) + L"**." : Failed(L"Roblox", code));
    const J& u = found["data"].a[0];
    std::string id = std::to_string((long long)u["id"].n);
    b.Web("https://users.roblox.com/v1/users/" + id, &out);
    J info = ParseJson(out);
    Reply r;
    r.e.image = RobloxPic(b, "users/avatar?userIds=" + id);
    std::wstring url = L"https://www.roblox.com/users/" + W(id) + L"/profile", about = W(info["description"].s);
    int y = 0, mo = 0, d = 0;
    sscanf(info["created"].s.c_str(), "%d-%d-%d", &y, &mo, &d);
    tm joined{}; joined.tm_year = y - 1900; joined.tm_mon = mo - 1; joined.tm_mday = d;
    r.e.title = Md(W(u["displayName"].s)) + L" (@" + Md(W(u["name"].s)) + L")";
    r.e.url = url;
    r.e.desc = (about.empty() ? L"" : Md(about.substr(0, 300)) + L"\n\n") + L"[Open profile](" + url + L")" +
               (y > 2000 ? L" \u00b7 Joined <t:" + N((double)_mkgmtime(&joined)) + L":D>" : L"") + (info["isBanned"].b ? L" \u00b7 Banned" : L"");
    r.e.footer = L"Roblox";
    return r;
}

// What someone is playing on Spotify: from what Discord shows about them, and for the user also from the Spotify app on this PC.
Song SongOf(const J& activities) {
    for (auto& a : activities.a) if (a["name"].s == "Spotify" && a["type"].n == 2 && !a["details"].s.empty()) {
        Song s{W(a["details"].s), W(a["state"].s), W(a["assets"]["large_text"].s), a["sync_id"].s};
        if (!std::all_of(s.id.begin(), s.id.end(), [](unsigned char ch) { return isalnum(ch) != 0; })) s.id.clear();   // it goes into an address
        return s;
    }
    return {};
}
void Hear(Bot& b, const J& presence) { Song s = SongOf(presence["activities"]); std::lock_guard<std::mutex> l(b.m); if (s.title.empty()) b.songs.erase(presence["user"]["id"].s); else b.songs[presence["user"]["id"].s] = s; }
Song SongTitle(const std::wstring& window) {   // "Artist - Song", which the Spotify app's window is called while it plays
    size_t p = window.find(L" - ");
    return p == std::wstring::npos || !p ? Song{} : Song{Trim(window.substr(p + 3)), Trim(window.substr(0, p))};
}
Song SongHere() {
    Song s;
    EnumWindows([](HWND h, LPARAM out) -> BOOL {
        wchar_t t[512], exe[MAX_PATH] = L""; DWORD pid = 0, n = MAX_PATH;
        if (!GetWindowTextW(h, t, 512) || !wcsstr(t, L" - ")) return TRUE;
        GetWindowThreadProcessId(h, &pid);
        if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) { QueryFullProcessImageNameW(p, 0, exe, &n); CloseHandle(p); }
        if (_wcsicmp(PathFindFileNameW(exe), L"Spotify.exe")) return TRUE;
        *(Song*)out = SongTitle(t);
        return ((Song*)out)->title.empty();
    }, (LPARAM)&s);
    return s;
}
Song Playing(Bot& b, const std::string& user) {
    { std::lock_guard<std::mutex> l(b.m); auto it = b.songs.find(user); if (it != b.songs.end()) return it->second; }
#ifdef TD_SELFTEST
    if (b.fake) return {};
#endif
    return b.Allowed(user) ? SongHere() : Song{};
}
Reply Music(Bot& b, const std::string& user, const std::wstring& arg) {   // a song (Deezer's public API, no key), with its 30-second preview to play in the chat. No name: what they're playing on Spotify
    std::wstring q, name, by;
    for (wchar_t ch : arg) if (ch != L'"') q += ch;
    q = Trim(q);
    Song now;
    if (q.empty()) {
        now = Playing(b, user);
        if (now.title.empty()) return Say(L"I can't see anything playing on your Spotify. Type a song instead: `,song name`\n\nTo show me yours, connect Spotify in Discord (Settings > Connections) and turn on **Display Spotify as your status**. It works in servers the bot is in.");
        name = Trim(now.title.substr(0, std::min(now.title.find(L" - ", 1), now.title.find(L" (", 1))));   // without "- Remastered 2011" and "(feat. ...)"
        by = Trim(now.artist.substr(0, now.artist.find_first_of(L";,", 1)));
        q = by + L" " + name;
    }
    std::string out;
    int code = b.Web("https://api.deezer.com/search?limit=5&q=" + Url(q), &out);
    J found = ParseJson(out), s;
    for (auto& x : found["data"].a)   // for Spotify's song only the same one: a wrong preview is worse than none
        if (s.t != J::Obj && (now.title.empty() || (Low(W(x["title"].s)).find(Low(name)) == 0 && Low(W(x["artist"]["name"].s)).find(Low(by)) != std::wstring::npos))) s = x;
    if (s.t != J::Obj && now.title.empty()) return Say(code == 200 ? L"No song found for \"" + Md(q) + L"\"." : Failed(L"the song search", code));
    std::wstring title = W(s["title"].s), artist = W(s["artist"]["name"].s), album = W(s["album"]["title"].s), link = W(s["link"].s);
    if (!now.title.empty()) { title = now.title; artist = now.artist; if (!now.album.empty()) album = now.album; }
    std::wstring find = W(Url(artist + L" " + title)), spotify = now.id.empty() ? L"https://open.spotify.com/search/" + find : L"https://open.spotify.com/track/" + W(now.id);
    Reply r;
    // text over the preview: Discord shows a message's text first, then its files, then embeds. <...>: no cards for the links
    r.e.plain = L"**" + Md(title) + L"**" + (artist.empty() ? L"" : L" by **" + Md(artist) + L"**") + (album.empty() || album == title ? L"" : L" \u00b7 " + Md(album)) + (s["duration"].n > 0 ? L" \u00b7 " + Dur(s["duration"].n) : L"") +
                L"\n[YouTube](<https://www.youtube.com/results?search_query=" + find + L">) \u00b7 [Spotify](<" + spotify + L">)" + (link.empty() ? L"" : L" \u00b7 [Deezer](<" + link + L">)");
    std::wstring mp3 = TempFile(L".mp3");
    if (!s["preview"].s.empty() && b.Web(s["preview"].s, nullptr, "", "", mp3) == 200 && FileSize(mp3) > 1000) {
        r.clip.path = mp3; r.clip.name = artist + L" - " + title; r.temp = true;
    } else DeleteFileW(mp3.c_str());
    return r;
}

// ---------------------------------------------------------------- ,gif
bool OnDiscord(const std::string& u) {   // only Discord's own copies: a message can't send this PC to other addresses
    if (u.rfind("https://", 0) != 0) return false;
    std::string h = u.substr(8, u.find('/', 8) - 8), end = ".discordapp.net";
    return h == "cdn.discordapp.com" || h == "media.discordapp.net" || (h.rfind("images-ext-", 0) == 0 && h.size() > end.size() && h.compare(h.size() - end.size(), end.size(), end) == 0);
}
struct Media { std::string url; double size = 0; };
Media FindMedia(const J& m) {   // the picture or video in a message, else in the one it replies to
    auto take = [&](const J& x) {
        const std::string& type = x["content_type"].s;
        if (type.empty() ? x["height"].n <= 0 : type.rfind("image/", 0) != 0 && type.rfind("video/", 0) != 0) return Media{};
        for (const char* k : {"url", "proxy_url"}) if (OnDiscord(x[k].s)) return Media{x[k].s, x["size"].n};
        return Media{};
    };
    std::function<Media(const J&)> parts = [&](const J& c) {   // a framed post, like the clips this bot posts
        Media r = take(c["media"]);
        for (const char* k : {"items", "components"}) for (auto& x : c[k].a) if (r.url.empty()) r = parts(x);
        return r;
    };
    Media r;
    for (auto& a : m["attachments"].a) if (r.url.empty()) r = take(a);
    for (auto& a : m["data"]["resolved"]["attachments"].o) if (r.url.empty()) r = take(a.second);   // /gif
    if (r.url.empty()) r = parts(m);
    for (auto& e : m["embeds"].a) for (const char* k : {"video", "image", "thumbnail"}) if (r.url.empty()) r = take(e[k]);
    for (auto& f : m["message_snapshots"].a) if (r.url.empty()) r = FindMedia(f["message"]);   // a forwarded message
    if (r.url.empty() && m["referenced_message"].t == J::Obj) r = FindMedia(m["referenced_message"]);
    return r;
}

Reply Gif(Bot& b, const J& d) {
    Media m = FindMedia(d);
    if (m.url.empty()) return Say(L"Attach a picture or video to `,gif`, or reply to one with `,gif`.");
    if (m.size > 32e6) return Say(L"That file is too big. The limit is 32 MB.");
    static std::mutex one;   // anyone can ask, and the game comes first: one at a time
    std::unique_lock<std::mutex> l(one, std::try_to_lock);
    if (!l) return Say(L"Still making another GIF. Try again in a moment.");
    std::string file = m.url.substr(0, m.url.find('?')), ext;
    file = file.substr(file.rfind('/') + 1);
    size_t dot = file.rfind('.');
    if (dot != std::string::npos) { ext = file.substr(dot); file.resize(dot); }
    if (ext.size() < 2 || ext.size() > 6 || !std::all_of(ext.begin() + 1, ext.end(), [](unsigned char ch) { return isalnum(ch) != 0; })) ext = ".bin";   // it goes into a file name here
    if (Low(W(ext)) == L".gif") return Say(L"That's already a GIF.");
    std::wstring in = TempFile(W(ext).c_str()), out = TempFile(L".gif");
    Reply r;
    if (int code = b.Web(m.url, nullptr, "", "", in); code != 200) r = Say(Failed(L"Discord's file server", code));
    else if (Bot::Helper(L"--gif \"" + in + L"\" \"" + out + L"\" 9500000", 300000) && FileSize(out) > 0) { r.clip.path = out; r.clip.name = W(file); r.temp = true; }   // fits the smallest upload limit
    else r = Say(L"Couldn't turn that file into a GIF.");
    DeleteFileW(in.c_str());
    if (!r.temp) DeleteFileW(out.c_str());
    return r;
}

// One of tone deaf's three startup animations, as a GIF that plays in the chat. Drawn once, then kept in cache (art2: without the empty space around it).
Reply Art(const std::wstring& arg) {
    static const wchar_t* names[] = {L"flowers", L"koi", L"eye"};
    std::random_device rnd;
    int n = (int)(rnd() % 3);
    for (int i = 0; i < 3; i++) if (Low(Trim(arg)) == names[i]) n = i;
    const std::wstring dir = ExeDir() + L"\\cache", f = dir + L"\\art2-" + names[n] + L".gif", part = f + L".part";
    static std::mutex one; std::lock_guard<std::mutex> l(one);
    if (!FileSize(f)) {
        CreateDirectoryW(dir.c_str(), nullptr);
        if (!Bot::Helper(L"--art " + std::to_wstring(n) + L" \"" + part + L"\"", 120000) || !MoveFileExW(part.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING)) return Say(L"Couldn't draw it. Try again.");
    }
    Reply r; r.clip.path = f; r.clip.name = names[n];
    return r;
}

// ---------------------------------------------------------------- answers, and ,remove and ,ping: only the user (OnMessage checks)
bool Slash(const J& d) { return !d["token"].s.empty(); }   // a / command, else a typed one
std::string Show(Bot& b, const J& d, const std::string& panel) {   // a panel as the answer (see Tell). Its message
    std::string out;
    if (Slash(d)) b.Rest("PATCH", "/webhooks/" + b.app + "/" + d["token"].s + "/messages/@original", Edited(panel), &out);
    else b.Rest("POST", "/channels/" + d["channel_id"].s + "/messages", panel + "}", &out);
    return ParseJson(out)["id"].s;
}
std::string Themed(const J& d, const std::wstring& t);   // bot_server.h
void Tell(Bot& b, const J& d, const std::wstring& t, const std::string& buttons = "[]") {     // a / command's answer, which only the user sees, else a message in the channel
    if ((int)d["message"]["flags"].n & 32768) { Panel p; p.parts = {t}; p.rows = buttons.substr(1, buttons.size() - 2); Show(b, d, PanelMsg(b, p)); return; }   // pressed on a panel, which can't become an embed
    if (Slash(d)) b.Rest("PATCH", "/webhooks/" + b.app + "/" + d["token"].s + "/messages/@original", Instead(Themed(d, t)) + ",\"components\":" + buttons + "}");
    else b.Rest("POST", "/channels/" + d["channel_id"].s + "/messages", Themed(d, t) + ",\"components\":" + buttons + "}");
}
std::wstring GiveRights(const Bot& b, const J& d) {   // the / menu offers these in every server, also where the bot isn't (or may not do this)
    return L"[Give the bot the rights here](https://discord.com/oauth2/authorize?client_id=" + W(b.app) + L"&integration_type=0&scope=bot+applications.commands&permissions=" + std::to_wstring(kBotRights) + L"&guild_id=" + W(d["guild_id"].s) + L")";
}

unsigned long long Rights(Bot& b, const J& d) {   // what the bot may do in this server
    std::string out;
    unsigned long long can = strtoull(d["app_permissions"].s.c_str(), nullptr, 10);   // a / command says so itself
    if (b.Rest("GET", "/users/@me/guilds?limit=200", "", &out) == 200) for (auto& x : ParseJson(out).a) if (x["id"].s == d["guild_id"].s) can |= strtoull(x["permissions"].s.c_str(), nullptr, 10);
    return can;
}

void Brief(Bot& b, const J& d, const std::wstring& t, int ms) {   // an answer in the channel that deletes itself
    const std::string path = "/channels/" + d["channel_id"].s + "/messages"; std::string out;
    if (b.Rest("POST", path, Oops(t), &out) != 200) return;
    b.Wait(ms);
    b.Patient("DELETE", path + "/" + ParseJson(out)["id"].s);
}
bool Hints(const J& d);   // bot_table.h: ,settings suggestions
void NoSuch(Bot& b, const J& d, const std::wstring& word) {   // Discord shows only answers to / commands to one person: this one goes again after a few seconds
    const std::string path = "/channels/" + d["channel_id"].s + "/messages"; std::string out;
    if (!Hints(d)) return;
    b.Wait(1500);
    if (b.Rest("GET", path + "?limit=10&after=" + d["id"].s, "", &out) == 200)
        for (auto& m : ParseJson(out).a) if (m["author"]["bot"].b && m["author"]["id"].s != b.id) return;   // it was for another bot that uses the comma
    std::wstring meant;
    for (auto& k : Names()) if (meant.empty() && (Near(word, k) || (word.size() > 1 && k.rfind(word, 0) == 0))) meant = k;
    std::string say = Msg(Say(L"There's no `," + word + L"`." + (meant.empty() ? L"" : L" Did you mean `," + meant + L"`?") + L" `,cmds` shows every command.").e);
    if (b.Rest("POST", path, say + ",\"message_reference\":{\"message_id\":\"" + d["id"].s + "\",\"fail_if_not_exists\":false}}", &out) != 200) return;
    b.Wait(6000);
    b.Patient("DELETE", path + "/" + ParseJson(out)["id"].s);
}

void Remove(Bot& b, const J& d, const BotCmd& c) {   // every channel and role of the user's own server (either account's). ",remove" says what would go, ",remove yes" does it
    const std::wstring yes = Slash(d) ? L"use `/remove` with `yes` in **confirm**" : L"type `,remove yes`";
    const std::string &guild = d["guild_id"].s, server = "/guilds/" + guild;
    std::string here = d["channel_id"].s, out;
    if (guild.empty()) return Tell(b, d, L"This only works in a server.");
    if (b.Rest("GET", server, "", &out) != 200) return Tell(b, d, L"The bot isn't in this server yet.\n" + GiveRights(b, d) + L", then try again.");
    J g = ParseJson(out);
    if (!b.Owner(g["owner_id"].s)) return Tell(b, d, L"This only works in a server you own.");
    bool sure = true;   // Discord answered every question about what is there
    auto channels = [&] { std::vector<std::string> v; if (b.Rest("GET", server + "/channels", "", &out) != 200) sure = false; else for (auto& x : ParseJson(out).a) v.push_back(x["id"].s); return v; };
    auto roles = [&](const J& list) {   // not @everyone (it has the server's ID), nor roles Discord manages itself: bots, boosts
        std::vector<std::pair<int, std::string>> v;
        for (auto& r : list.a) if (r["id"].s != guild && !r["managed"].b) v.push_back({(int)r["position"].n, r["id"].s});
        std::sort(v.begin(), v.end());   // lowest first: the roles the bot has its rights from go last
        return v;
    };
    auto count = [](size_t n, const wchar_t* what) { return N((double)n) + L" " + what + (n == 1 ? L"" : L"s"); };
    auto chs = channels(); auto rls = roles(g["roles"]);
    if (!sure) return Tell(b, d, L"Couldn't get the list of channels from Discord. Nothing was deleted.");
    std::wstring what = L"**" + count(chs.size(), L"channel") + L"** and **" + count(rls.size(), L"role") + L"**";
    unsigned long long can = Rights(b, d);
    if (!(can & 8) && (can & 0x10000010) != 0x10000010) {   // Administrator, or Manage Channels and Manage Roles
        Log("bot: ,remove: rights %llu here, not enough", can);
        return Tell(b, d, L"The bot's role in this server doesn't have " + std::wstring(can & 0x10 ? L"" : can & 0x10000000 ? L"**Manage Channels**" : L"**Manage Channels** and ") + (can & 0x10000000 ? L"" : L"**Manage Roles**") + L".\n" + GiveRights(b, d) + L", then try again.");
    }
    int own = INT_MAX;   // where the bot's role is in the list: it can only delete the ones below
    for (auto& r : g["roles"].a) if (!b.id.empty() && r["tags"]["bot_id"].s == b.id) own = (int)r["position"].n;
    size_t above = std::count_if(rls.begin(), rls.end(), [&](auto& r) { return r.first > own; });
    if (Low(c.arg) != L"yes")
        return Tell(b, d, L"This deletes " + what + L" in **" + Md(W(g["name"].s)) + L"**, with every message in them. It can't be undone.\n\nTo go ahead, " + yes + L"." +
                          (above ? L"\n\n" + count(above, L"role") + (above == 1 ? L" is" : L" are") + L" above the bot's own role, so it can't delete " + (above == 1 ? L"it" : L"them") + L" yet. To fix that, drag its role to the top in Server Settings > Roles first." : L""));
    Log("bot: ,remove: %d channels, %d roles", (int)chs.size(), (int)rls.size());
    for (auto& id : chs) { if (b.stop) return; b.Patient("DELETE", "/channels/" + id); }
    auto left = channels();   // what is really still there, not what the answers said
    if (std::find(left.begin(), left.end(), here) == left.end() && b.Rest("POST", server + "/channels", "{\"name\":\"general\",\"type\":0}", &out) == 201)
        here = ParseJson(out)["id"].s;   // somewhere to talk again
    for (auto& r : rls) { if (b.stop) return; b.Patient("DELETE", server + "/roles/" + r.second); }
    if (b.Rest("GET", server + "/roles", "", &out) != 200) sure = false;
    size_t rl = roles(ParseJson(out)).size();
    std::wstring t = !sure ? L"Deleted what I could, but Discord didn't say what is left." :
                     left.empty() && !rl ? L"Done: deleted " + what + L"." : L"Done, except for " + count(left.size(), L"channel") + L" and " + count(rl, L"role") + L".";
    if (!left.empty()) t += L"\nDiscord keeps the rules and updates channels while Community is on: turn it off in Server Settings, then " + yes + L" again.";
    if (rl) t += L"\nThe bot can only delete roles below its own: drag its role to the top in Server Settings > Roles, then " + yes + L" again.";
    if (here == d["channel_id"].s) Tell(b, d, t); else b.Rest("POST", "/channels/" + here + "/messages", Oops(t));   // the channel it was asked in is gone
}

// "<@id> 5", "<@&id>, 5", "@everyone 5" (typed) or "id 5" (the / command): who, and how many times (1 to 50). False: not that.
bool PingWho(const std::wstring& arg, std::string* id, int* times) {
    for (const wchar_t* all : {L"@everyone", L"@here", L"everyone", L"here"}) if (Low(arg).rfind(all, 0) == 0 && wcschr(L" ,", arg.c_str()[wcslen(all)])) {   // (a string's end counts as found)
        std::wstring n = arg.substr(wcslen(all));
        n.erase(0, n.find_first_not_of(L" ,"));
        *id = all[0] == L'@' ? U8(all) : "@" + U8(all);
        *times = n.empty() ? 0 : std::min(50, BotPurgeCount(n));
        return *times > 0;
    }
    const wchar_t* digits = L"0123456789";
    size_t a = arg.find_first_of(digits), e = arg.find_first_not_of(digits, a);
    if (a == std::wstring::npos || e == std::wstring::npos || e - a < 17 || e - a > 20) return false;
    std::wstring pre = arg.substr(0, a), n = arg.substr(e);
    if (pre == L"<@" || pre == L"<@!" || pre == L"<@&") { if (n[0] != L'>') return false; n.erase(0, 1); }
    else if (!pre.empty()) return false;
    n.erase(0, n.find_first_not_of(L" ,"));
    *id = U8(arg.substr(a, e - a));
    *times = n.empty() ? 0 : std::min(50, BotPurgeCount(n));
    return *times > 0;
}

void Ping(Bot& b, const J& d, const BotCmd& c) {   // one message per ping: Discord pings someone once per message, however often they're in it
    const std::string& guild = d["guild_id"].s;
    const bool dm = guild.empty(), app = dm && Slash(d) && d["context"].n != 1;   // app: a DM or group chat. The bot isn't in it: it can only add to its answer, 5 messages per command (Discord's limit)
    std::string id, out;
    int times = 0, done = 0;
    if (!PingWho(c.arg, &id, &times)) return Tell(b, d, L"`,ping @someone 5` pings a person or a role 5 times (50 at most). `,ping @everyone 5` pings the whole server.");
    if (id[0] == '@' && dm) return Tell(b, d, L"Pinging everyone only works in a server.");
    bool role = false, open = false;   // open: anyone may ping that role
    if (!dm) {
        if (b.Rest("GET", "/guilds/" + guild + "/roles", "", &out) != 200) return Tell(b, d, L"The bot isn't in this server yet.\n" + GiveRights(b, d) + L", then try again.");
        if (id == guild) id = "@everyone";   // picked in the / command
        if (id[0] == '@') role = true;
        for (auto& r : ParseJson(out).a) if (r["id"].s == id) { role = true; open = r["mentionable"].b; }
        if (role && !open && !(Rights(b, d) & 0x20008))   // Administrator, or Mention Everyone: without it the message shows the role but pings no one
            return Tell(b, d, std::wstring(L"The bot can't ping ") + (id[0] == '@' ? L"everyone" : L"that role") + L": it lacks **Mention @everyone, @here, and All Roles**.\n" + GiveRights(b, d) + (id[0] == '@' ? L"." : L", or turn on \"Allow anyone to @mention this role\" in the role's settings."));
    }
    if (app) Tell(b, d, L"Pinging...");   // the first message after "thinking..." would take its place, and only the user would see it
    const int now = app ? std::min(times, 5) : times;
    std::string msg = "{\"content\":\"<@" + std::string(role ? "&" : "") + id + ">\",\"allowed_mentions\":{\"parse\":[],\"" + (role ? "roles" : "users") + "\":[\"" + id + "\"]}}";
    if (id[0] == '@') msg = "{\"content\":\"" + id + "\",\"allowed_mentions\":{\"parse\":[\"everyone\"]}}";
    std::string to = app ? "/webhooks/" + b.app + "/" + d["token"].s : "/channels/" + d["channel_id"].s + "/messages";
    for (; done < now && !b.stop; done++) if (b.Patient("POST", to, msg) != 200) break;   // Discord sets the pace: about one a second
    Log("bot: ,ping sent %d of %d", done, times);
    if (b.stop) return;
    if (done < now) return Tell(b, d, L"Sent " + N(done) + L" of " + N(times) + L" pings, then Discord refused." + (dm ? L"" : L" The bot may lack **Send Messages** in this channel.\n" + GiveRights(b, d) + L", then try again."));
    if (done < times) return Tell(b, d, L"Pinged " + N(done) + L" times, " + N(times - done) + L" to go. In DMs and group chats Discord lets an app send 5 at a time.",
                                  Buttons(Button(1, ("Ping " + std::to_string(std::min(5, times - done)) + " more").c_str(), "ping " + id + " " + std::to_string(times - done))));
    if (Slash(d)) Tell(b, d, L"Pinged " + N(done) + (done == 1 ? L" time." : L" times."));   // typed: the pings are the answer
}

using ServerCmd = void (*)(Bot&, const J&, const BotCmd&);
void Whitelist(Bot& b, const J& d, const BotCmd& c);   // bot_server.h
ServerCmd ForUser(const BotCmd& c) { return c.name == L"remove" ? Remove : c.name == L"ping" ? Ping : c.name == L"whitelist" ? Whitelist : nullptr; }   // only for the user (Bot::Owner)

#include "bot_server.h"

// ---------------------------------------------------------------- ,cmds
struct Doc { const wchar_t *module; std::wstring name; const wchar_t *args, *what, *sub = L""; bool part = false; };   // module "": only shown when the owner asks for it by name. sub: what a / command needs there ("val history"). part: a line over it
const Doc kDocs[] = {
    {L"Clips", L"cmds", L"", L"every command"}, {L"Clips", L"p", L"name", L"post a clip (no name: your newest)"}, {L"Clips", L"list", L"words", L"find clips, then `,clip 2`"}, {L"Clips", L"game", L"name", L"your newest clip from a game"},
    {L"Other", L"val", L"name#tag", L"last 10 Valorant matches", L"history"}, {L"Other", L"val", L"profile name#tag", L"rank, win rate, KDA"}, {L"Other", L"val", L"match name#tag", L"scoreboard of the last match"},
    {L"Other", L"val", L"shop", L"your daily skins and accessories, and the featured bundles"}, {L"Other", L"dl", L"name", L"last 10 Deadlock matches (Steam name, ID or profile link)", L"history"},
    {L"Other", L"dl", L"profile name", L"rank, win rate, heroes"}, {L"Other", L"dl", L"match name", L"both teams of the last match"},
    OW({L"Other", L"ow", L"name#1234", L"Overwatch ranks, win rate, KDA (BattleTag, Steam name or profile link)", L"profile"},
       {L"Other", L"ow", L"comp name#1234", L"the same, competitive only"}, {L"Other", L"ow", L"heroes name#1234", L"most played heroes"},)
    {L"Other", L"roblox", L"name", L"avatar and profile link"}, {L"Other", L"group", L"", L"the Roblox group **do you paint**"}, {L"Other", L"upload", L"", L"the newest item in the group's store"},
    {L"Other", L"song", L"name", L"a song with a preview to play (no name: what you're playing on Spotify)", L"", true}, {L"Other", L"gif", L"", L"a picture or video as a GIF: attach it, or reply to one"},
    {L"Other", L"art", L"", L"an ASCII animation: `flowers`, `koi` or `eye` (nothing: a random one)"}, {L"Other", L"github", L"", L"the app on GitHub"},
    {L"Server", L"ban", L"@someone reason", L"ban someone"}, {L"Server", L"kick", L"@someone reason", L"kick someone"}, {L"Server", L"time", L"@someone 10m reason", L"time someone out (no time: until a mod removes it; `off` ends it)"},
    {L"Server", L"role", L"name role", L"give someone a role: type both names, no ping needed (for everyone; a role with mod rights needs **Manage Roles**)"}, {L"Server", L"purge", L"50", L"delete the last 50 messages here (no number: the last 500). `,c` and `,p` do the same"},
    {L"Server", L"serverstats", L"", L"everything about this server"},
    {L"Server", L"botmsg", L"text", L"a message as the bot, with up to 3 pictures"}, {L"Server", L"botmsg", L"embed text", L"the same in a frame"},
    {L"", L"ping", L"@someone 5", L"ping a person, a role or @everyone 5 times (50 at most; in DMs and group chats use `/ping`)"}, {L"", L"remove", L"", L"delete every channel and role in your server (asks first)"},
    {L"", L"whitelist", L"", L"the servers the bot stays in. It leaves any other by itself"}, {L"", L"whitelist", L"add ID or invite", L"let anyone add the bot to that server"}, {L"", L"whitelist", L"remove ID or invite", L"take a server off the list, and leave it"},
    {L"", L"val", L"signin", L"sign in to Riot on your PC to see your own shop, or sign out (only with `/`)"}};
struct Module { const wchar_t *name, *what; };
const Module kModules[] = {{L"Clips", L"Your clips, and this list"}, {L"Server", L"Bans, purge, giveaways, tickets, voice channels"}, {L"Moderation", L"Warnings, cases, jail, locking and cleaning up channels"},
    {L"Roles", L"Making and giving roles, button roles, booster roles, who is who"}, {L"Setup", L"Welcome, logs, starboard, embeds, emojis, access and more"}, {L"Protection", L"Filters, antinuke, antiraid, appeals, bait channel"}, {L"Community", L"Levels, streaks, birthdays, confessions, suggestions and more"}, {L"Other", L"Valorant, Deadlock, " OW(L"Overwatch, ") L"Roblox, songs, GIFs, ASCII art"}};
const std::vector<Doc>& Docs() {   // kDocs, and the ones in bot_manage.h
    static const auto* all = [] {
        auto* v = new std::vector<Doc>(std::begin(kDocs), std::end(kDocs));
        for (auto& x : kMore) {
            std::wstring* what = new std::wstring(x.what); const auto& subs = Subs(x);   // never freed: made once
            std::vector<std::string> parts; for (auto& s : subs) if (const std::string one = s.name.substr(0, s.name.find(' ')); !one.empty() && std::find(parts.begin(), parts.end(), one) == parts.end()) parts.push_back(one);
            for (size_t i = 0; i < parts.size() && i < 5; i++) *what += (i ? L" `" : L": `") + W(parts[i]) + L"`";
            if (parts.size() > 5) *what += L" +" + N((double)parts.size() - 5);   // ,cmds name shows them all
            v->push_back({x.module, x.name, subs[0].name.empty() ? (new std::wstring(ArgText(subs[0])))->c_str() : L"", what->c_str()});
        }
        return v;
    }();
    return *all;
}
// Home, one module, or one command (about), with a menu to go to another. me: the bot's owner is asking.
std::string CmdsPanel(const Bot& b, bool me, bool slash, const std::wstring& module, const std::wstring& about = L"", const std::string& part = "") {
    const std::wstring pre = slash ? L"/" : L",";
    auto at = [&](const std::wstring& n) { return (slash && !More(n) ? L"/" : L",") + Slashed(n, slash); };   // most are only typed
    Panel p;
    std::set<std::wstring> names; std::vector<std::wstring> lines; std::wstring right;
    std::vector<std::string> o{Ob({{"label", "\"Home\""}, {"value", "\"Home\""}, {"default", module == L"Home" ? "true" : ""}})};
    for (auto& m : kModules) o.push_back(Ob({{"label", Jw(m.name)}, {"value", Jw(m.name)}, {"description", Jw(m.what)}, {"default", module == m.name ? "true" : ""}}));
    for (auto& x : Docs()) {
        if (*x.module) names.insert(x.name);
        if (about.empty() ? !*x.module || module != x.module : about != x.name || (!*x.module && !me)) continue;
        std::wstring args = std::wstring(slash && *x.sub ? x.sub + std::wstring(L" ") : L"") + x.args;
        if (lines.empty() || (x.part && about.empty())) lines.push_back(L""); else lines.back() += L"\n";
        lines.back() += L"`" + at(x.name) + (args.empty() ? L"" : L" ") + args + L"` " + x.what;
        if (auto s = InServer(x.name); s && s->need && !about.empty()) right = s->right;
    }
    if (!about.empty() && More(about)) lines = {Usage(about, L",", part)};
    if (lines.empty()) {
        p.title = W(Safe(b, &Bot::name)) + L" help";
        p.parts = {L"Clips, game stats, moderation, giveaways, tickets and voice channels, all in one bot.",
                   L"`>_` **Prefix** `,`\n`{}` **Commands** `" + N((double)names.size()) + L"`\n`[]` **Modules** `" + N((double)std::size(kModules)) + L"`"};
    } else {
        p.title = about.empty() ? module : at(about);
        p.parts = lines;
        if (!right.empty()) p.parts.push_back(L"Needs the **" + right + L"** right in the server.");
    }
    p.rows = Row(Ob({{"type", "3"}, {"custom_id", slash ? "\"cmds slash\"" : "\"cmds typed\""}, {"options", Ar(o)}}));
    p.foot = L"`?` Use `" + pre + L"cmds (command)` for details on a specific command";
    return PanelMsg(b, p);
}

// ---------------------------------------------------------------- commands
bool SignsIn(const BotCmd& c) { return c.name == L"val" && Low(Trim(c.arg)) == L"signin"; }
Reply Do(Bot& b, const std::string& user, const BotCmd& c, bool slash) {
    std::wstring pre = slash ? L"/" : L",";
    auto card = [&](const BotCmd& q) {
#ifdef TD_SELFTEST
        if (b.fake) return b.closed && q.arg != L"shop featured" ? NoLogin(slash) : Say(q.arg);
#endif
        return Card(q, slash);
    };
    std::wstring tab;
    if (SignsIn(c)) return Say(L"Type `/val signin`, with the /: that one only you can see.");
    if (c.name == L"val" && ShopTab(c.arg, &tab)) {   // the bundles are for everyone; the first two tabs are the user's own shop, so only the user's
        const bool me = Here(b, user);
        if (tab.empty()) tab = me ? L"daily" : L"featured";
        Reply r = me || tab == L"featured" ? card({L"val", L"shop " + tab}) : PressForYours();
        r.e.tabs = ShopTabs(tab);
        return r;
    }
    if (c.name == L"val" || c.name == L"dl" OW(|| c.name == L"ow")) return card(c);
    if (c.name == L"roblox") return Roblox(b, c.arg);
    if (c.name == L"group") return Group(b);
    if (c.name == L"upload") return Newest(b);
    if (c.name == L"song") return Music(b, user, c.arg);
    if (c.name == L"art") return Art(c.arg);
    if (c.name == L"github") {
        Reply r;
        r.e.title = L"GitHub"; r.e.url = kGetUrl; r.e.desc = L"The app behind the clips: instant replay for your games.\n[Download the newest version](" + std::wstring(kGetUrl) + L"/releases/latest)";
        r.e.image = L"https://opengraph.githubassets.com/1/soui1l/tone-deaf";   // GitHub's own card for it
        return r;
    }
    if (c.name == L"cmds") {
        std::wstring about = Low(Trim(c.arg)), module = L"Home"; std::string part;
        const bool me = b.Owner(user);
        if (!about.empty()) about = Canon(about.substr(about.find_first_not_of(L"`,/ ") == std::wstring::npos ? 0 : about.find_first_not_of(L"`,/ ")));
        if (!about.empty()) {   // ",cmds gw", ",cmds ,ban @someone", "/cmds server ban"
            const Doc* x = nullptr; std::wstring word;   // then maybe a part: ",cmds ticket panel"
            for (wchar_t ch : about + L" ") {
                if (!wcschr(L"`,/ ", ch)) { word += ch; continue; }
                if (x && part.empty() && More(x->name)) for (auto& s : Subs(*More(x->name))) if (!word.empty() && s.name.substr(0, s.name.find(' ')) == U8(word)) part = U8(word);
                if (!x && !word.empty()) { const std::wstring name = Assume(word); for (auto& y : Docs()) if (!x && y.name == name && (me || *y.module)) x = &y; }
                word.clear();
            }
            if (!x) return Say(L"There's no `" + pre + Md(about.substr(0, 40)) + L"`. `" + pre + L"cmds` shows every command.");
            module = x->module; about = x->name;
        }
        Reply r = Say(L""); r.e.panel = CmdsPanel(b, me, slash, module, about, part);
        return r;
    }
    std::vector<Clip> v = Clips();
    Reply r;
    auto post = [&](const Clip& x) { r.clip = x; return r; };   // only the video: no embed
    auto list = [&](std::vector<Clip> m, const std::wstring& title) {
        if (m.size() > 10) m.resize(10);
        std::vector<std::wstring> paths;
        r = Say(L"");
        r.e.title = title;
        for (size_t i = 0; i < m.size(); i++) {
            paths.push_back(m[i].path);
            r.e.desc += N((double)i + 1) + L". **" + Md(m[i].name) + L"**" + (m[i].game.empty() ? L"" : L" \u00b7 " + Md(m[i].game)) +
                        (m[i].dur > 0 ? L" \u00b7 " + Dur(m[i].dur) : L"") + L" \u00b7 " + When(m[i].mtime) + L"\n";
        }
        { std::lock_guard<std::mutex> l(b.m); b.lists[user] = paths; }
        r.e.footer = L"Post one with " + pre + Slashed(L"p", slash) + L" 1";
        return r;
    };
    auto best = [&](const std::wstring& q) -> const Clip* {
        if (!q.empty() && q.size() <= 2 && std::all_of(q.begin(), q.end(), [](wchar_t ch) { return iswdigit(ch) != 0; })) {   // "3": from their last list
            std::lock_guard<std::mutex> l(b.m);
            auto& ls = b.lists[user];
            size_t i = _wtoi(q.c_str());
            if (i >= 1 && i <= ls.size()) for (auto& x : v) if (x.path == ls[i - 1]) return &x;
        }
        const Clip* top = nullptr; int ts = 0;
        for (auto& x : v) { int s = BotScore(x.name, q); if (s > ts) { ts = s; top = &x; } }   // ties: the newest (v is newest first)
        return top;
    };
    if (v.empty()) return Say(L"No clips yet. Press your save-replay hotkey in a game first.");
    if (c.name == L"p") {
        if (c.arg.empty()) return post(v[0]);
        if (auto x = best(c.arg)) return post(*x);
        return Say(L"No clip matches \"" + Md(c.arg) + L"\". Try `" + pre + L"list " + c.arg + L"`");
    }
    if (c.name == L"list") {
        std::vector<Clip> m;
        for (auto& x : v) if (c.arg.empty() || BotScore(x.name, c.arg) >= 400) m.push_back(x);   // whole words, not loose letters
        if (m.empty()) return Say(L"No clips match \"" + Md(c.arg) + L"\".");
        return list(m, c.arg.empty() ? L"Your newest clips" : L"Clips matching \"" + Md(c.arg) + L"\"");
    }
    if (c.name == L"game") {
        std::vector<Clip> m;
        int ts = 0;
        for (auto& x : v) ts = std::max(ts, BotScore(x.game, c.arg));
        for (auto& x : v) if (c.arg.empty() || (ts > 0 && BotScore(x.game, c.arg) == ts)) m.push_back(x);
        if (m.empty()) return Say(L"No clips from a game called \"" + Md(c.arg) + L"\".");
        return post(m[0]);
    }
    return Say(L"Unknown command. Try `" + pre + L"cmds`");
}

bool ReadInteraction(const J& d, std::string* user, BotCmd* c) {
    *user = d["member"]["user"]["id"].s;
    if (user->empty()) *user = d["user"]["id"].s;
    c->name = W(d["data"]["name"].s); c->arg.clear();
    if (c->name == L"post") c->name = L"p";
    if (c->name == L"ticketsetup" || c->name == L"vcsetup") { c->name.resize(c->name.size() - 5); c->arg = L"setup"; return !user->empty(); }   // typed: ",ticket setup"
    if (auto x = More(c->name)) { c->arg = Ordered(d, *x); return !user->empty(); }
    std::wstring view;   // /val's and /dl's subcommand
    for (auto& o : d["data"]["options"].a) {   // one text option, maybe inside a subcommand, or text and a number (/ping): the number goes last
        if (o["type"].n == 1) { view = W(o["name"].s); for (auto& s : o["options"].a) c->arg = Trim(OptText(s["value"])); }
        else if (o["value"].t == J::Num) c->arg = Trim(c->arg + L" " + N(o["value"].n));
        else c->arg = Trim(W(o["value"].s) + L" " + c->arg);
    }
    if (!view.empty() && view != L"history") c->arg = view + L" " + c->arg;
    return !user->empty() && !c->name.empty();
}

std::string Choices(const J& d) {   // autocomplete: clips (or games) as the user types
    std::wstring typed, field;
    for (auto& o : d["data"]["options"].a) if (o["focused"].b) { typed = W(o["value"].s); field = W(o["name"].s); }
    std::vector<Clip> v = Clips();
    std::vector<std::pair<int, std::wstring>> m;   // score, label
    std::map<std::wstring, bool> seen;
    for (auto& x : v) {
        std::wstring label = field == L"game" ? x.game : x.name;
        int s = BotScore(label, typed);
        if (label.empty() || !s || seen[Low(label)]) continue;
        seen[Low(label)] = true;
        m.push_back({s, label.substr(0, 100)});
    }
    std::stable_sort(m.begin(), m.end(), [](auto& a, auto& c) { return a.first > c.first; });   // best first, then newest
    std::string o = "[";
    for (size_t i = 0; i < m.size() && i < 25; i++) o += (i ? "," : "") + std::string("{\"name\":") + Jw(m[i].second) + ",\"value\":" + Jw(m[i].second) + "}";
    return o + "]";
}

bool Slow(const BotCmd& c) { return c.name == L"val" || c.name == L"dl" OW(|| c.name == L"ow") || c.name == L"roblox" || c.name == L"group" || c.name == L"upload" || c.name == L"song" || c.name == L"gif" || c.name == L"art" || c.name == L"github" || c.name == L"serverstats"; }   // asks other sites: can take a few seconds
Reply Bare(Bot& b, Reply r) {   // an answer as normal text with its picture under it, not in an embed's box (the user wants none on what the commands send)
    if (!r.e.panel.empty() || !r.e.plain.empty()) return r;
    std::wstring t, pic;
    auto line = [&](const std::wstring& s) { if (!s.empty()) t += (t.empty() ? L"" : L"\n") + s; };
    for (auto& x : ParseJson("[" + EmbedJson(r.e) + "]").a) {
        const std::wstring title = W(x["title"].s), url = W(x["url"].s), desc = Trim(W(x["description"].s));
        if (!x["author"]["name"].s.empty()) line(L"**" + Md(W(x["author"]["name"].s)) + L"**");
        if (!title.empty()) line(url.empty() || desc.find(url) != std::wstring::npos ? L"**" + title + L"**" : L"**[" + title + L"](" + url + L")**");
        line(desc);
        for (auto& f : x["fields"].a) {
            std::wstring v = W(f["value"].s);
            for (size_t i; (i = v.find(L'\n')) != std::wstring::npos;) v.replace(i, 1, L" \u00b7 ");
            line(L"**" + W(f["name"].s) + L":** " + v);
        }
        if (!x["footer"]["text"].s.empty()) line(L"-# " + W(x["footer"]["text"].s));
        if (pic.empty()) pic = W(x["image"]["url"].s);
    }
    r.e.plain = t;
    if (r.clip.path.empty() && pic.rfind(L"https://", 0) == 0) {   // on another site: only an embed can show it from there, so it goes along as a file
        std::wstring f = TempFile(pic.find(L".gif") != std::wstring::npos ? L".gif" : L".png");
        if (b.Web(U8(pic), nullptr, "", "", f) == 200 && FileSize(f)) { r.clip.path = f; r.clip.name = L"picture"; r.temp = true; } else DeleteFileW(f.c_str());
    }
    return r;
}
Reply Answer(Bot& b, const J& d, const std::string& user, const BotCmd& c) { return Bare(b, c.name == L"gif" ? Gif(b, d) : c.name == L"serverstats" ? Stats(b, d) : Do(b, user, c, Slash(d))); }
bool ClipsHere() { return !Library::Get().clips_root.empty(); }   // not on a server: there, even the owner's /post goes to tone deaf on their PC
bool OwnerOnly(const BotCmd& c) { return c.name == L"p" || c.name == L"list" || c.name == L"game"; }      // about the clips on a PC: only for the person whose PC it is

// ---------------------------------------------------------------- friends' clips and Valorant shop: their /p and /val shop, answered by their own tone deaf
// The bot passes the command on through ntfy.sh (not stored there: "Cache: no"), on a topic made from the Discord account that
// typed it. The tone deaf on that person's PC listens on the topic of the account signed in to Discord there, so there is
// nothing to link. It answers with the interaction's own token: the clip goes from their PC straight to Discord.
// Anyone can work out a topic and send to it, so the friend's side believes nothing it hears: Discord itself has to say that the
// command is this PC's person's and still unanswered (BotRelayOk), and it only ever posts to this app's interactions.
// ponytail: whoever listens on someone's topic can answer their /p instead (never get their clips). Closing that needs a
// key per person, confirmed once in Discord.
std::string Topic(const std::string& user) {
    std::string s = "tone deaf clips " + user, o = "td";
    BYTE h[32]; DWORD n = sizeof h;
    if (user.empty() || !CryptHashCertificate2(L"SHA256", 0, nullptr, (const BYTE*)s.data(), (DWORD)s.size(), h, &n)) return "";
    for (int i = 0; i < 16; i++) { char b[3]; snprintf(b, 3, "%02x", h[i]); o += b; }
    return o;
}
bool TokenOk(const std::string& t) {   // it becomes part of an address: nothing that could lead to another one
    return !t.empty() && t.size() < 1000 && std::all_of(t.begin(), t.end(), [](unsigned char ch) { return isalnum(ch) || ch == '-' || ch == '_' || ch == '='; });
}
bool Answered(const J& m) { return !m["content"].s.empty() || !m["embeds"].a.empty() || !m["attachments"].a.empty() || !m["components"].a.empty(); }

bool PassOn(Bot& b, const std::string& user, const BotCmd& c, const std::string& token) {
    std::string out, ask = "{\"token\":" + Js(token) + ",\"cmd\":" + Jw(c.name) + ",\"arg\":" + Jw(c.arg.substr(0, 200)) + "}";   // ntfy takes 4 KB
    return b.Web("https://ntfy.sh/" + Topic(user), &out, "Cache: no\r\nFirebase: no\r\n", ask) == 200;
}
bool Taken(Bot& b, const std::string& edit) { std::string out; return b.stop || (b.Rest("GET", edit, "", &out) == 200 && Answered(ParseJson(out))); }   // their PC has answered
void Relay(std::shared_ptr<Bot> b, const std::string& user, const BotCmd& c, const std::string& token) {   // the bot's side
    std::string edit = "/webhooks/" + b->app + "/" + token + "/messages/@original";
    if (!PassOn(*b, user, c, token)) {
        b->Rest("PATCH", edit, Oops(L"Couldn't pass that on to your PC right now. Try again in a minute."));
        return;
    }
    b->Wait(15000);   // their PC says "Uploading..." within a few seconds
    if (Taken(*b, edit)) return;
    const std::wstring app = L"[the app](" + std::wstring(kGetUrl) + L") running on your PC", there = L", with this Discord account signed in to the Discord app there.";
    b->Rest("PATCH", edit, Oops(c.name == L"val" ? L"No answer from tone deaf on your PC. Your own shop is looked up there, so your Riot sign-in never leaves it. You need the newest version of " + app + there + L"\n**Featured bundles** works without it."
                                                 : L"No answer from the app on your PC. This posts your own clips, so you need " + app + there));
}

bool SignInWindow(Bot& b) {
#ifdef TD_SELFTEST
    if (b.fake) return b.signs;
#endif
    return b.Helper(L"--riot", 12 * 60000);
}
std::mutex g_signing;   // one sign-in window at a time
bool OwnShop(const BotCmd& c) { std::wstring tab; return SignsIn(c) || (c.name == L"val" && (c.arg == L"riot in" || c.arg == L"riot out" || (ShopTab(c.arg, &tab) && tab != L"featured"))); }   // what goes to someone's own PC
void MyShop(Bot& b, const BotCmd& c, const std::string& edit) {   // the friend's side: this PC's person wants their own Valorant shop, or signs in or out
    auto say = [&](const Embed& e) { b.Rest("PATCH", edit, Msg(e) + (e.tabs.empty() ? ",\"components\":[]}" : "}")); };
    std::wstring tab, err;
    ShopTab(c.arg, &tab);
    if (tab.empty()) tab = L"daily";
    if (c.arg == L"riot out") return say(Say(RiotForget() ? L"Signed out: the sign-in is deleted from your PC." : L"Couldn't delete the sign-in yet. Try again in a minute.").e);
    if (c.arg == L"riot in") {
        std::unique_lock<std::mutex> l(g_signing, std::try_to_lock);
        if (!l) return say(Say(L"The sign-in window is already open on your PC.").e);
        if (!WebSignInHere()) return say(Say(L"This needs Microsoft Edge WebView2 on your PC (Windows 11 has it built in).").e);
        say(Say(L"A window with Riot's sign-in page is opening on your PC. Tick **Stay signed in** there. Your shop shows up here when you're done.").e);
        const bool had = RiotSaved(), ok = SignInWindow(b);
        if (!ok && !had) RiotForget();
        if (!ok) { Embed e = SignInBox(true); e.title = L"The window closed before you were signed in"; return say(e); }
    } else if (SignsIn(c) || !RiotSaved()) return say(SignInBox());
    else say(Say(L"Looking up your shop...").e);   // at once: the bot is waiting to hear from this PC
    auto look = [&](const BotCmd& q) {
#ifdef TD_SELFTEST
        if (b.fake) return Say(b.closed ? W(kEnded) : q.name + L" " + q.arg);
#endif
        return Card(q, true);
    };
    Reply r = look({L"shop", tab});
    if (c.arg == L"riot in" && Msg(r.e).find(kEnded) != std::string::npos) { b.Wait(3000); r = look({L"shop", tab}); }   // the sign-in window's browser may still be closing
    if (Msg(r.e).find(kEnded) != std::string::npos) return say(SignInBox(true));
    r.e.tabs = ShopTabs(tab);
    r = Bare(b, r);
    if (r.clip.path.empty() || !b.Upload("PATCH", edit, Msg(r.e), r.clip, &err)) say(r.clip.path.empty() ? r.e : Say(L"Couldn't post your shop: " + err).e);
    if (r.temp) DeleteFileW(r.clip.path.c_str());
}
void OnRelay(std::shared_ptr<Bot> b, J ask) {   // the friend's side: a /p or a /val shop for this PC's person
    BotCmd c{W(ask["cmd"].s), W(ask["arg"].s)};
    const std::string &token = ask["token"].s, edit = "/webhooks/" + b->app + "/" + token + "/messages/@original";
    if ((!OwnerOnly(c) && !OwnShop(c)) || !TokenOk(token)) return;
    { std::lock_guard<std::mutex> l(b->m); if (!b->answered.insert(token).second) return; }
    DiscordProbeUser();   // maybe someone else just signed in here
    auto mine = DiscordLocalUsers();
    std::string out;
    if (mine.empty() || b->Rest("GET", edit, "", &out) != 200 || !BotRelayOk(out, mine.back())) { Log("bot: ignored a command that isn't from this PC's Discord account"); return; }
    Log("bot: /%ls from this PC's Discord account", c.name.c_str());
    if (OwnShop(c)) return MyShop(*b, c, edit);
    Reply r = Bare(*b, Do(*b, mine.back(), c, true));
    std::string msg = Msg(r.e);
    if (r.clip.path.empty()) { b->Rest("PATCH", edit, msg + "}"); return; }
    Embed wait; wait.desc = L"Uploading " + Md(r.clip.name) + L"...";   // shows at once: the bot is waiting to hear from this PC
    b->Rest("PATCH", edit, Msg(wait) + "}");
    std::wstring err;
    if (!b->Upload("PATCH", edit, msg, r.clip, &err)) b->Rest("PATCH", edit, Oops(L"Couldn't post " + Md(r.clip.name) + L": " + err));
}

// The friend's side: one long request to ntfy.sh that hears the bot's messages as they come (a line of JSON each,
// keepalives every 45 s). Reconnects with a growing pause. b->ws holds the open request, so Stop() can cut it.
void Listen(std::shared_ptr<Bot> b) {
    b->ses = WinHttpOpen(L"tone deaf", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    for (int backoff = 2; !b->stop;) {
        DiscordProbeUser();
        auto mine = DiscordLocalUsers();
        if (mine.empty()) { b->Status(L"Open the Discord app on this PC, so tone deaf knows which account is yours."); b->Wait(20000); continue; }
        const std::string me = mine.back();   // the account signed in last: others who once used this PC don't get its clips
        HINTERNET c = WinHttpConnect(b->ses, L"ntfy.sh", INTERNET_DEFAULT_HTTPS_PORT, 0);
        HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", W("/" + Topic(me) + "/json").c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
        { std::lock_guard<std::mutex> l(b->m); if (b->stop && r) { WinHttpCloseHandle(r); r = nullptr; } b->ws = r; }
        DWORD st = 0, sl = sizeof st;
        bool up = r && WinHttpSetTimeouts(r, 10000, 10000, 10000, 100000) && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
                  WinHttpReceiveResponse(r, nullptr) && WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &sl, WINHTTP_NO_HEADER_INDEX) && st == 200;
        if (up) { Log("bot: waiting for this PC's /post"); b->Status(L"Ready. In Discord, /post and a clip name posts one of the clips on this PC, and /val shop shows your own shop. Only you can."); backoff = 2; }
        std::string buf;
        for (DWORD n = 0; up && !b->stop && WinHttpQueryDataAvailable(r, &n) && n;) {
            size_t at = buf.size(); DWORD got = 0;
            buf.resize(at + n);
            if (!WinHttpReadData(r, buf.data() + at, n, &got)) break;
            buf.resize(at + got);
            for (size_t nl; (nl = buf.find('\n')) != std::string::npos; buf.erase(0, nl + 1)) {
                J e = ParseJson(buf.substr(0, nl));
                if (e["event"].s == "message") std::thread(OnRelay, b, ParseJson(e["message"].s)).detach();
            }
            if (buf.size() > 65536) buf.clear();
            DiscordProbeUser();
            if (DiscordLocalUsers().back() != me) break;   // another account signed in here: listen for that one
        }
        { std::lock_guard<std::mutex> l(b->m); if (b->ws) { WinHttpCloseHandle(b->ws); b->ws = nullptr; } }
        if (c) WinHttpCloseHandle(c);
        if (b->stop) break;
        if (!up) b->Status(L"Can't reach ntfy.sh, which passes on your /post. Trying again...");
        b->Wait(backoff * 1000);
        backoff = std::min(60, backoff * 2);
    }
    if (b->ses) WinHttpCloseHandle(b->ses);
}

void RiotButton(Bot& b, const std::wstring& what, const std::string& cb, const std::string& edit) {   // a button on SignInCard
    auto say = [](const wchar_t* t) { return Msg(Say(t).e) + ",\"components\":[]}"; };   // its buttons go
    auto now = [&](const wchar_t* t) { b.Rest("POST", cb, "{\"type\":7,\"data\":" + say(t) + "}"); };
    if (what == L"riot never") { WritePrivateProfileStringW(L"Discord", L"riot_ask", L"0", Ini().c_str()); now(L"Okay, I won't ask again. If you change your mind: `/val signin`"); return; }
    std::unique_lock<std::mutex> l(g_signing, std::try_to_lock);
    if (!l) { now(L"The sign-in window is already open on your PC."); return; }
    if (what == L"riot out") {
        b.Rest("POST", cb, "{\"type\":6}");
        b.Rest("PATCH", edit, say(RiotForget() ? L"Signed out: the sign-in is deleted from your PC." : L"Couldn't delete the sign-in yet. Try again in a minute."));
        return;
    }
    if (!WebSignInHere()) { now(L"This needs Microsoft Edge WebView2 on your PC (Windows 11 has it built in)."); return; }
    now(L"A window with Riot's sign-in page is opening on your PC. Tick **Stay signed in** there. This message changes when you're done.");
    bool had = RiotSaved(), ok = SignInWindow(b);
    if (!ok && !had) RiotForget();
    b.Rest("PATCH", edit, say(ok ? L"**You're signed in.** Your shop works without the Riot Client now: press a tab on it, or type `,val shop`." : L"The window closed before you were signed in. `/val signin` opens it again."));
}
void OnInteraction(std::shared_ptr<Bot> b, J d) {
    std::string cb = "/interactions/" + d["id"].s + "/" + d["token"].s + "/callback", user;
    BotCmd c;
    bool read = ReadInteraction(d, &user, &c);
    int type = (int)d["type"].n;
    std::string edit = "/webhooks/" + b->app + "/" + d["token"].s + "/messages/@original";
    auto show = [&](const Reply& r) {   // the answer, in place of "paint is painting" or of the message with the button
        std::string msg = Instead(Msg(r.e));
        std::wstring err;
        if (r.clip.path.empty()) b->Rest("PATCH", edit, msg + (type == 3 ? ",\"attachments\":[]}" : "}"));   // the last tab's picture goes
        else if (!b->Upload("PATCH", edit, msg, r.clip, &err)) b->Rest("PATCH", edit, Instead(Msg(Say(L"Couldn't post " + Md(r.clip.name) + L": " + err).e)) + "}");
        if (r.temp) DeleteFileW(r.clip.path.c_str());
        if (msg.find(kNoLogin) != std::string::npos && b->Owner(user) && RiotAsks()) b->Rest("POST", "/webhooks/" + b->app + "/" + d["token"].s, Msg(SignInCard(true)) + ",\"flags\":64}");   // only the user sees this one
    };
    if (const std::string& id = d["data"]["custom_id"].s; type == 3 && id.rfind("cmds ", 0) == 0) {   // the menu under ,cmds
        b->Rest("POST", cb, "{\"type\":7,\"data\":" + Edited(CmdsPanel(*b, b->Owner(user), id == "cmds slash", d["data"]["values"].a.empty() ? L"Home" : W(d["data"]["values"].a[0].s))) + "}");
        return;
    }
    if ((type == 3 || type == 5) && Press(*b, d)) return;   // tickets, giveaways, voice channels (bot_server.h)
    if (type == 3) {   // a button: a tab under ",val shop" (the same message, with that tab's cards), one of SignInCard's, or the rest of a /ping
        std::wstring tab;
        c = {L"val", W(d["data"]["custom_id"].s)};
        bool riot = c.arg == L"riot in" || c.arg == L"riot out" || c.arg == L"riot never";
        bool ping = c.arg.rfind(L"ping ", 0) == 0;
        if (!riot && !ping && !ShopTab(c.arg, &tab)) return;
        if (!ping && tab != L"featured" && c.arg != L"riot never" && !Here(*b, user)) {   // their own shop or sign-in: their own PC does it, and only they see it. The message it's under stays
            b->Rest("POST", cb, "{\"type\":5,\"data\":{\"flags\":64}}");
            Relay(b, user, c, d["token"].s);
            return;
        }
        if ((riot || ping) && !b->Owner(user)) { b->Rest("POST", cb, "{\"type\":4,\"data\":" + Priv(Msg(Say(L"Only the bot's owner can use this button.").e)) + "}}"); return; }
        if (riot) RiotButton(*b, c.arg, cb, edit);
        else if (ping) { b->Rest("POST", cb, "{\"type\":6}"); Ping(*b, d, {L"ping", c.arg.substr(5)}); }
        else {   // 6: "got it", the cards change once they're looked up. Under someone else's shop: a new message only this person sees
            const J& m = d["message"]; const std::string &asked = m["interaction_metadata"]["user"]["id"].s, &whose = asked.empty() ? m["referenced_message"]["author"]["id"].s : asked;
            b->Rest("POST", cb, whose.empty() || whose == user ? "{\"type\":6}" : "{\"type\":5,\"data\":{\"flags\":64}}");
            show(Bare(*b, Do(*b, user, c, true)));
        }
        return;
    }
    if (!read) return;
    // /val, /dl, /roblox, /song and /cmds: anyone. Suggestions are this PC's clip names, so never for others.
    bool ok = (type != 4 && !OwnerOnly(c)) || (ClipsHere() && b->Allowed(user)), slow = Slow(c);
    if (type == 4) { b->Rest("POST", cb, "{\"type\":8,\"data\":{\"choices\":" + (ok ? Choices(d) : std::string("[]")) + "}}"); return; }
    if (type != 2) return;
    if (const std::wstring no = Blocked(*b, d, c.name, SubOf(c)); !no.empty()) return Whisper(*b, d, no);
    if (auto act = ForUser(c)) {
        Hush(*b, d);
        if (b->Owner(user)) act(*b, d, c); else Tell(*b, d, L"Only the bot's owner can use this.");
        return;
    }
    if (auto s = InServer(c.name)) return RunServer(*b, d, c, *s);
    if (SignsIn(c)) {
        if (Here(*b, user)) { b->Rest("POST", cb, "{\"type\":4,\"data\":" + Msg(SignInCard()) + ",\"flags\":64}}"); return; }
        b->Rest("POST", cb, "{\"type\":5,\"data\":{\"flags\":64}}");
        Relay(b, user, c, d["token"].s);
        return;
    }
    if (std::wstring tab; c.name == L"val" && ShopTab(c.arg, &tab) && !Here(*b, user)) {   // their own daily skins, if their PC answers. The bundles are made meanwhile, for everyone else
        b->Rest("POST", cb, "{\"type\":5}");
        const bool sent = PassOn(*b, user, {L"val", L"shop daily"}, d["token"].s);
        const Reply r = Answer(*b, d, user, c);
        for (int i = 0; sent && i < 4; i++) { if (Taken(*b, edit)) { if (r.temp) DeleteFileW(r.clip.path.c_str()); return; } b->Wait(1000); }
        return show(r);
    }
    if (!ok) {   // someone else's clips: their own tone deaf answers (a list: only they see it), but only a command that says nothing yet (BotRelayOk), so "thinking..."
        b->Rest("POST", cb, c.name == L"list" ? "{\"type\":5,\"data\":{\"flags\":64}}" : "{\"type\":5}");
        Relay(b, user, c, d["token"].s);
        return;
    }
    const std::string wait = "{\"type\":4,\"data\":{" + kPainting + "}}";
    if (slow) b->Rest("POST", cb, wait);   // Discord wants an answer within 3 s: this, then the card
    Reply r = Answer(*b, d, user, c);
    if (r.clip.path.empty() && !slow) { b->Rest("POST", cb, "{\"type\":4,\"data\":" + (r.priv ? Priv(Msg(r.e)) : Msg(r.e)) + "}}"); return; }
    if (!slow) b->Rest("POST", cb, wait);   // while the clip uploads (Discord waits up to 15 minutes)
    show(r);
}
void OnMessage(std::shared_ptr<Bot> b, J d, BotCmd c) {
    const std::string &channel = d["channel_id"].s, &id = d["id"].s, &user = d["author"]["id"].s;
    if (c.name != L"vc" && Tidy(*b, d)) return;
    if (c.name.empty()) { if (!c.arg.empty()) NoSuch(*b, d, c.arg); return; }   // no name: not a command, or one there isn't
    if (const std::wstring no = Blocked(*b, d, c.name, SubOf(c)); !no.empty()) return Brief(*b, d, no, 6000);
    if (auto act = ForUser(c)) { if (b->Owner(user)) act(*b, d, c); return; }   // anyone else's: stay quiet
    if (auto s = InServer(c.name)) return RunServer(*b, d, c, *s);
    if (OwnerOnly(c) && !b->Allowed(user)) return;   // someone else's ",p": the same (",val" and the rest: anyone)
    if (OwnerOnly(c) && !ClipsHere()) return Brief(*b, d, L"Your clips are on your PC. `/post`, `/list` and `/game` get them from there while it's on.", 15000);
    std::string path = "/channels/" + channel + "/messages";
    std::string note;   // "paint is painting", while it looks things up or uploads (the rest answers at once); 4096: no notification
    if ((Slow(c) || c.name == L"p" || c.name == L"game") && b->Rest("POST", path, "{" + kPainting + ",\"flags\":4096}", &note) == 200) note = ParseJson(note)["id"].s; else note.clear();
    Reply r = Answer(*b, d, user, c);
    std::string to = ",\"message_reference\":{\"message_id\":\"" + id + "\",\"fail_if_not_exists\":false}", msg = Msg(r.e) + to;
    std::wstring err;
    if (r.clip.path.empty()) b->Rest("POST", path, msg + "}");
    else if (!b->Upload("POST", path, msg, r.clip, &err)) b->Rest("POST", path, Oops(L"Couldn't post " + Md(r.clip.name) + L": " + err));
    if (r.temp) DeleteFileW(r.clip.path.c_str());
    if (!note.empty()) b->Patient("DELETE", path + "/" + note);   // the answer is there
}

std::string Commands() {   // the / commands: in servers, the bot's DMs and group chats; for server and user installs
    auto opt = [](const char* n, const char* d, bool req, bool ac = true) {
        return std::string("{\"type\":3,\"name\":\"") + n + "\",\"description\":\"" + d + "\",\"required\":" + (req ? "true" : "false") + ",\"autocomplete\":" + (ac ? "true" : "false") + "}";
    };
    auto sub = [&](const char* n, const char* d, const char* who = "Riot ID with its tag, like name#1234") {   // /val history, /val profile, /val match: their own entries in Discord's list
        return std::string("{\"type\":1,\"name\":\"") + n + "\",\"description\":\"" + d + "\",\"options\":[" + opt("player", who, true, false) + "]}";
    };
    const char* steam = "Steam name, Steam ID or profile link"; OW(const char* btag = "BattleTag like Name#1234, Steam name or Steam profile link";)
    auto sub1 = [](const char* n, const char* d) { return std::string("{\"type\":1,\"name\":\"") + n + "\",\"description\":\"" + d + "\",\"options\":[]}"; };
    auto sub2 = [&](const char* n, const char* d) { return std::string("{\"type\":1,\"name\":\"") + n + "\",\"description\":\"" + d + "\",\"options\":[" + opt("server", "Its ID, or an invite to it", true, false) + "]}"; };
    auto cmd = [](const char* n, const char* d, const std::string& o) { return std::string("{\"type\":1,\"name\":\"") + n + "\",\"description\":\"" + d + "\",\"integration_types\":[0,1],\"contexts\":[0,1,2],\"options\":[" + o + "]}"; };
    return "[" + cmd("cmds", "What the bot can do", opt("command", "More about one command, like ban", false, false)) + "," +
           cmd("post", "Post one of my clips", opt("clip", "Clip name, or a number from /list", false)) + "," +
           cmd("list", "Find my clips", opt("words", "Words in the clip name", false, false)) + "," +
           cmd("game", "Post my newest clip from a game", opt("game", "Game", true)) + "," +
           cmd("val", "Valorant stats", sub("history", "Last 10 matches") + "," + sub("profile", "Rank, win rate, KDA and more") + "," + sub("match", "Scoreboard of the last match") + "," +
                                        sub1("shop", "Your daily skins and accessories, and the featured bundles") + "," + sub1("signin", "Sign in to Riot on your PC to see your own shop, or sign out")) + "," +
           cmd("dl", "Deadlock stats", sub("history", "Last 10 matches", steam) + "," + sub("profile", "Rank, win rate, heroes and more", steam) + "," + sub("match", "Both teams of the last match", steam)) + "," +
           OW(cmd("ow", "Overwatch stats", sub("profile", "Ranks, win rate, KDA and more", btag) + "," + sub("comp", "The same, competitive only", btag) + "," + sub("heroes", "The 10 most played heroes", btag)) + "," +)
           cmd("roblox", "A Roblox avatar and profile link", opt("username", "Roblox username", true, false)) + "," +
           cmd("group", "The Roblox group do you paint", "") + "," +
           cmd("upload", "The newest item in the group's store", "") + "," +
           cmd("song", "A song with a preview. Empty: what you're playing on Spotify", opt("name", "Song name. Empty: what you're playing on Spotify", false, false)) + "," +
           cmd("gif", "Turn a picture or video into a GIF", "{\"type\":11,\"name\":\"file\",\"description\":\"Picture or video, up to 32 MB (videos: the first 30 seconds)\",\"required\":true}") + "," +
           cmd("art", "One of three ASCII animations", "{\"type\":3,\"name\":\"which\",\"description\":\"Empty: a random one\",\"choices\":[{\"name\":\"flowers\",\"value\":\"flowers\"},{\"name\":\"koi\",\"value\":\"koi\"},{\"name\":\"eye\",\"value\":\"eye\"}]}") + "," +
           cmd("github", "The app on GitHub", "") + "," +
           cmd("ping", "Ping a person, a role or everyone many times (bot owner only)", "{\"type\":9,\"name\":\"who\",\"description\":\"A person, a role or @everyone\",\"required\":true},{\"type\":4,\"name\":\"amount\",\"description\":\"How many pings, 1 to 50\",\"required\":true,\"min_value\":1,\"max_value\":50}") + "," +
           // only for the bot's owner: Discord can hide it from everyone but administrators, and ForUser refuses the rest. In servers and in the bot's DMs
           "{\"type\":1,\"name\":\"whitelist\",\"description\":\"The servers the bot stays in (bot owner only)\",\"integration_types\":[0],\"contexts\":[0,1],\"default_member_permissions\":" + Num64(kAdmin) + ",\"options\":[" +
           sub1("list", "Which servers are on it") + "," + sub2("add", "Let anyone add the bot to a server") + "," + sub2("remove", "Take a server off it, and leave it") + "]}" +
           ServerSlash() + "]";
}

// "Add App" on the bot's profile: Discord's own setting for it adds only the / commands to a server, and the bot never joins.
// The change that makes it add the bot too, with all the rights its commands need, or "" when it already does. Discord may
// replace the whole setting, so what is there for user installs goes back in as it was.
std::string InstallFix(const J& app) {
    const J& all = app["integration_types_config"];
    if (all["0"].t != J::Obj) return "";   // server installs are off, or Discord didn't say
    std::string o;
    for (auto& kv : all.o) {
        if (kv.second.t != J::Obj) continue;
        const J& p = kv.second["oauth2_install_params"];
        unsigned long long rights = strtoull(p["permissions"].s.c_str(), nullptr, 10);
        std::string scopes;
        bool bot = false;
        for (auto& s : p["scopes"].a) { bot |= s.s == "bot"; scopes += (scopes.empty() ? "" : ",") + Js(s.s); }
        if (kv.first == "0") {
            if (bot && (rights & kBotRights) == kBotRights) return "";
            if (!bot) scopes += scopes.empty() ? "\"applications.commands\",\"bot\"" : ",\"bot\"";
            rights |= kBotRights;
        }
        o += (o.empty() ? "" : ",") + Js(kv.first) + ":" + (scopes.empty() ? "{}" : "{\"oauth2_install_params\":{\"scopes\":[" + scopes + "],\"permissions\":\"" + std::to_string(rights) + "\"}}");
    }
    return "{\"integration_types_config\":{" + o + "}}";
}

void Me(Bot& b, const J& u) {   // its own account, as Discord tells it
    const std::string &disc = u["discriminator"].s, &pic = u["avatar"].s;
    std::lock_guard<std::mutex> l(b.m);
    if (b.id != u["id"].s) b.id = u["id"].s;
    b.name = u["username"].s;
    b.me = b.name + (disc.empty() || disc == "0" ? "" : "#" + disc);
    b.face = pic.empty() ? "" : "https://cdn.discordapp.com/avatars/" + b.id + "/" + pic + ".png?size=512";
}
void Online(Bot& b) { b.Status(L"Online as " + W(b.me) + (b.content ? L". Try ,clip in a server or /post in any chat." : L". ,clip needs Message Content (Developer Portal > Bot); /post works.")); }
// Changes to the bot's own profile (name, icon, banner, bio) that wait in bot-profile.txt next to the exe, one "/users/@me {json}" or
// "/applications/@me {json}" a line. Each is sent once; what Discord refuses stays for the next connection.
void Profile(Bot& b, const std::wstring& file) {
    const std::string all = ReadAll(file) + "\n"; std::string left, out;
    if (all.size() < 2) return;
    for (size_t a = 0, e; (e = all.find('\n', a)) != std::string::npos; a = e + 1) {
        const std::string line = all.substr(a, e - a), path = line.substr(0, line.find(' '));
        if (path != "/users/@me" && path != "/applications/@me") continue;
        const std::string body = line.substr(std::min(line.size(), path.size() + 1));
        const J what = ParseJson(body);
        if (what.o.empty()) continue;
        int code = b.Rest("PATCH", path, body, &out);
        Log("bot: profile, %s: %d", what.o[0].first.c_str(), code);
        if (code != 200) left += line + "\n"; else if (path == "/users/@me") Me(b, ParseJson(out));
    }
    if (left.empty()) DeleteFileW(file.c_str()); else WriteAll(file, left);
}

void OnReady(std::shared_ptr<Bot> b) {   // who owns the bot (always allowed), the / commands, and that it can be added to servers
    std::string r;
    if (b->Rest("GET", "/oauth2/applications/@me", "", &r) == 200) {
        J a = ParseJson(r);
        std::string owner = a["team"].t == J::Obj ? a["team"]["owner_user_id"].s : a["owner"]["id"].s;
        std::lock_guard<std::mutex> l(b->m); b->owner = owner;
    }
    if (DiscordLocalUsers().empty()) DiscordProbeUser();   // who's signed in to Discord on this PC
    Profile(*b, ExeDir() + L"\\bot-profile.txt");
    Online(*b);
    std::string cmds = Commands();
    if (b->Rest("PUT", "/applications/" + b->app + "/commands", cmds) == 400) {   // User Install is off for this app: servers only
        const std::string all = "\"integration_types\":[0,1],\"contexts\":[0,1,2]";
        for (size_t p; (p = cmds.find(all)) != std::string::npos;) cmds.replace(p, all.size(), "\"integration_types\":[0],\"contexts\":[0,1]");
        if (b->Rest("PUT", "/applications/" + b->app + "/commands", cmds) < 300)
            b->Status(BotStatus() + L" For DMs and group chats, turn on User Install (Developer Portal > Installation).");
    }
    if (b->Rest("GET", "/applications/@me", "", &r) != 200) return;
    std::string fix = InstallFix(ParseJson(r));
    if (!fix.empty()) Log("bot: \"Add App\" now adds the bot with all its rights: %d", b->Rest("PATCH", "/applications/@me", fix));
}

bool Recv(HINTERNET ws, std::string* msg, USHORT* close) {
    msg->clear();
    char buf[16384];
    for (;;) {
        DWORD n = 0; WINHTTP_WEB_SOCKET_BUFFER_TYPE t;
        if (WinHttpWebSocketReceive(ws, buf, sizeof buf, &n, &t) != NO_ERROR) return false;
        if (t == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) { char why[128]; DWORD wl = 0; WinHttpWebSocketQueryCloseStatus(ws, close, why, sizeof why, &wl); return false; }
        msg->append(buf, n);
        if (t == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE || t == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) return true;
        if (msg->size() > (8u << 20)) return false;
    }
}

// ,autorole needs Discord's "Server Members Intent", typed commands "Message Content Intent" and ,song "Presence Intent": all can be turned on from here,
// so nobody has to go to the Developer Portal for them. False: no answer from Discord yet.
bool Intents(Bot& b) {
    std::string out;
    if (b.Rest("GET", "/applications/@me", "", &out) != 200) return false;
    const unsigned long long have = (unsigned long long)ParseJson(out)["flags"].n, want = have | (have & (3 << 12) ? 0 : 1 << 13) | (have & (3 << 14) ? 0 : 1 << 15) | (have & (3 << 18) ? 0 : 1 << 19);
    if (want != have) Log("bot: turned on what it may see: %d", b.Rest("PATCH", "/applications/@me", "{\"flags\":" + std::to_string(want) + "}"));
    return true;
}

void Run(std::shared_ptr<Bot> b) {
    b->ses = WinHttpOpen(L"DiscordBot (https://github.com/soui1l/TAO, 1)", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    int backoff = 2;
    bool asked = false, ticking = false;
    while (!b->stop) {
        b->Status(L"Connecting to Discord...");
        if (!asked) asked = Intents(*b);
        HINTERNET c = WinHttpConnect(b->ses, L"gateway.discord.gg", INTERNET_DEFAULT_HTTPS_PORT, 0);
        HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", L"/?v=10&encoding=json", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
        HINTERNET ws = nullptr;
        if (r && WinHttpSetOption(r, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
            WinHttpReceiveResponse(r, nullptr))
            ws = WinHttpWebSocketCompleteUpgrade(r, 0);
        if (r) WinHttpCloseHandle(r);
        USHORT closed = 0;
        if (ws) {
            { std::lock_guard<std::mutex> l(b->m); if (b->stop) WinHttpCloseHandle(ws); else b->ws = ws; }
            std::atomic<int64_t> seq{-1};
            std::atomic<bool> acked{true}, alive{true};
            std::thread hb;
            std::string msg;
            while (!b->stop && Recv(ws, &msg, &closed)) {
                J m = ParseJson(msg);
                if (m["s"].t == J::Num) seq = (int64_t)m["s"].n;
                int op = (int)m["op"].n;
                if (op == 10 && !hb.joinable()) {   // hello: start heartbeats, then say who we are
                    int every = (int)m["d"]["heartbeat_interval"].n;
                    hb = std::thread([b, every, &seq, &acked, &alive] {
                        auto nap = [&](int ms) { std::unique_lock<std::mutex> l(b->m); b->cv.wait_for(l, std::chrono::milliseconds(ms), [&] { return b->stop || !alive; }); };
                        nap(every / 3);
                        while (!b->stop && alive) {
                            if (!acked) { Log("bot: Discord stopped answering, reconnecting"); std::lock_guard<std::mutex> l(b->m); if (b->ws) { WinHttpCloseHandle(b->ws); b->ws = nullptr; } break; }
                            acked = false;
                            b->Send("{\"op\":1,\"d\":" + (seq < 0 ? std::string("null") : std::to_string(seq.load())) + "}");
                            nap(std::max(1000, every));
                        }
                    });
                    int intents = 1 | (b->members ? 1 << 1 : 0) | (1 << 2) | (1 << 6) | (1 << 7) | (b->presences ? 1 << 8 : 0) | (1 << 9) | (1 << 10) | (1 << 12) | (b->content ? 1 << 15 : 0);   // servers and channels, people joining, bans and the audit log, invites, voice, what people play, server messages, reactions, DMs, message text
                    b->Send("{\"op\":2,\"d\":{\"token\":" + Js(b->token) + ",\"intents\":" + std::to_string(intents) + ",\"large_threshold\":250,\"properties\":{\"os\":\"windows\",\"browser\":\"tao\",\"device\":\"tao\"},"
                            "\"presence\":{\"since\":null,\"activities\":[{\"name\":\"Custom Status\",\"type\":4,\"state\":\"xoxo\"}],\"status\":\"online\",\"afk\":false}}}");
                } else if (op == 11) acked = true;
                else if (op == 1) b->Send("{\"op\":1,\"d\":" + std::to_string(seq.load()) + "}");
                else if (op == 7 || op == 9) break;   // Discord asks for a fresh connection
                else if (op == 0) {
                    const std::string& t = m["t"].s;
                    const J& d = m["d"];
                    if (t == "READY") {
                        Me(*b, d["user"]);
                        b->app = d["application"]["id"].s;
                        backoff = 2;
                        Log("bot: online as %s, in %d servers%s", b->me.c_str(), (int)d["guilds"].a.size(), b->content ? "" : " (Message Content off: / commands only)");
                        Online(*b);
                        OnEvent(b, t, d);
                        std::thread(OnReady, b).detach();
                        if (!ticking) std::thread([b] { while (!b->stop) { Tick(*b, UnixNow()); b->Wait(5000); } }).detach();   // giveaways, long time-outs
                        ticking = true;
                    } else if (t == "MESSAGE_CREATE") {
                        if (Seen(b, d)) continue;   // a bot's, or one the server doesn't want
                        BotCmd cmd;
                        if (const std::wstring said = Typed(d); !BotParse(said, &cmd)) cmd = {L"", Unknown(said)};
                        if (!cmd.name.empty() || !cmd.arg.empty() || AtPanel(d)) std::thread(OnMessage, b, d, cmd).detach();
                    } else if (t == "INTERACTION_CREATE") std::thread(OnInteraction, b, d).detach();
                    else OnEvent(b, t, d);
                }
            }
            alive = false;
            { std::lock_guard<std::mutex> l(b->m); if (b->ws) { WinHttpCloseHandle(b->ws); b->ws = nullptr; } b->cv.notify_all(); }
            if (hb.joinable()) hb.join();
        }
        if (c) WinHttpCloseHandle(c);
        if (b->stop) break;
        if (closed == 4004) { b->Status(L"That token doesn't work. Copy a new one: Developer Portal > Bot > Reset Token."); Log("bot: token refused"); break; }
        if (closed == 4014 && b->presences) { b->presences = false; Log("bot: Presence is off in the Developer Portal: ,song sees Spotify only on this PC"); continue; }
        if (closed == 4014 && b->members) { b->members = false; Log("bot: Server Members is off in the Developer Portal: no ,autorole"); continue; }
        if (closed == 4014 && b->content) { b->content = false; Log("bot: Message Content is off in the Developer Portal: / commands only"); continue; }
        if (closed >= 4010 && closed <= 4014) { b->Status(L"Discord refused the bot (code " + std::to_wstring(closed) + L")."); Log("bot: refused %d", closed); break; }
        b->Status(L"Can't reach Discord. Trying again...");
        b->Wait(backoff * 1000);
        backoff = std::min(60, backoff * 2);
    }
    if (b->ses) WinHttpCloseHandle(b->ses);
}

struct Ctl { std::mutex m; std::shared_ptr<Bot> run; bool on = false; std::wstring blob; };
Ctl& C() { static Ctl* c = new Ctl; return *c; }   // never destroyed: bot threads are detached
Ctl& R() { static Ctl* c = new Ctl; return *c; }   // the friend side (Listen)
}  // namespace

// ---------------------------------------------------------------- public
void BotUpdate(bool on, const std::wstring& blob, const std::wstring& val_blob) {
    { std::lock_guard<std::mutex> l(g_sm); g_valkey = val_blob; }   // ,val reads it when it runs: no restart
    Ctl& c = C();
    std::lock_guard<std::mutex> l(c.m);
    if (on == c.on && blob == c.blob) return;
    c.on = on; c.blob = blob;
    if (c.run) { c.run->Stop(); c.run.reset(); }
    if (!on) { SetStatus(L"Off"); return; }
    std::string token = BotUnprotectToken(blob);
    if (token.empty()) { SetStatus(L"No token yet: paste the bot's token below."); return; }
    auto b = std::make_shared<Bot>();
    b->token = token;
    c.run = b;
    std::thread(Run, b).detach();
}

void RelayUpdate(bool on) {   // the friend side: listen while it's on
    Ctl& c = R();
    std::lock_guard<std::mutex> l(c.m);
    if (on == c.on) return;
    c.on = on;
    if (c.run) { c.run->Stop(); c.run.reset(); }
    if (!on) return;
    c.run = std::make_shared<Bot>();   // no token: it only answers interactions
    c.run->app = DiscordAppId();
    std::thread(Listen, c.run).detach();
}
bool BotRelayOk(const std::string& message_json, const std::string& me) {
    J m = ParseJson(message_json);
    const std::string &now = m["interaction_metadata"]["user"]["id"].s, &old = m["interaction"]["user"]["id"].s;   // old: its name before
    return !me.empty() && (now.empty() ? old : now) == me && !Answered(m);
}

void BotSetStatus(const std::wstring& s) { SetStatus(s); }
std::wstring BotStatus() { std::lock_guard<std::mutex> l(g_sm); return g_status; }
bool BotOnline() { return BotStatus().rfind(L"Online as ", 0) == 0; }   // Online() says that

std::string BotDash(const std::string& request) {
    std::shared_ptr<Bot> b; { std::lock_guard<std::mutex> l(C().m); b = C().run; }
    return !b || !BotOnline() ? "{\"error\":" + Jw(BotStatus()) + "}" : Dash(*b, ParseJson(request));
}
#ifdef _WIN32
void BotServe(const std::wstring& pipe) {   // Windows lets only this account (and administrators) write to it, and nobody over the network. ponytail: one at a time; the dashboard is the only one that asks
    HANDLE p = CreateNamedPipeW(pipe.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 1 << 16, 1 << 16, 0, nullptr);
    if (p == INVALID_HANDLE_VALUE) { Log("bot: no pipe for the dashboard (%lu)", GetLastError()); return; }
    for (;; DisconnectNamedPipe(p)) {
        if (!ConnectNamedPipe(p, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) { Sleep(100); continue; }
        std::string q; char buf[16384]; DWORD n = 0; BOOL all;
        while (!(all = ReadFile(p, buf, sizeof buf, &n, nullptr)) && GetLastError() == ERROR_MORE_DATA && q.size() < (1 << 20)) q.append(buf, n);
        if (!all) continue;
        q.append(buf, n);
        const std::string a = BotDash(q);
        if (WriteFile(p, a.data(), (DWORD)a.size(), &n, nullptr)) FlushFileBuffers(p);
    }
}
#endif

bool BotParse(const std::wstring& text, BotCmd* out) {
    std::wstring t = Trim(text);
    if (t.size() < 2 || t[0] != L',') return false;
    t = L"," + Canon(t.substr(1));
    size_t sp = t.find_first_of(L" \t\n");
    std::wstring name = Low(t.substr(1, sp == std::wstring::npos ? std::wstring::npos : sp - 1));
    const std::wstring arg = sp == std::wstring::npos ? L"" : Trim(t.substr(sp + 1));
    name = name == L"p" && Purges(arg) ? L"purge" : Assume(name);   // ",p 50" is ,purge 50, ",p clutch" still posts that clip
    if (name.empty()) return false;
    out->name = name; out->arg = arg;
    return true;
}

int BotPurgeCount(const std::wstring& arg) {
    if (arg.empty()) return 500;
    if (arg.size() > 9 || !std::all_of(arg.begin(), arg.end(), [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; })) return 0;
    return std::min(500, _wtoi(arg.c_str()));
}
bool BotBulkOk(const std::string& id, const std::string& now_id) {   // an ID starts with the time it was made, in ms: Discord deletes in bulk up to 14 days back (an hour less, to be safe)
    auto ms = [](const std::string& s) { return (long long)(strtoull(s.c_str(), nullptr, 10) >> 22); };
    return ms(now_id) - ms(id) < (14 * 24 - 1) * 3600000LL;
}

int BotScore(const std::wstring& name, const std::wstring& query) {
    std::wstring n = Low(name), q = Low(Trim(query));
    if (q.empty()) return 1;
    if (n.empty()) return 0;
    if (n == q) return 1000;
    if (n.rfind(q, 0) == 0) return 800;
    if (n.find(q) != std::wstring::npos) return 600;
    bool all = true;
    for (size_t p = 0; p < q.size();) {   // every word somewhere in the name
        size_t e = q.find(L' ', p); if (e == std::wstring::npos) e = q.size();
        if (e > p && n.find(q.substr(p, e - p)) == std::wstring::npos) all = false;
        p = e + 1;
    }
    if (all) return 400;
    size_t i = 0;
    for (wchar_t ch : n) if (i < q.size() && ch == q[i]) i++;   // the letters in order: "rgc2" -> "roblox game client 2"
    return i == q.size() ? 200 : 0;
}

bool BotReadInteraction(const std::string& json, std::wstring* user, BotCmd* c) {
    std::string u;
    bool ok = ReadInteraction(ParseJson(json), &u, c);
    *user = W(u);
    return ok;
}

static std::wstring TakeView(const std::wstring& arg, std::wstring* view, std::initializer_list<std::wstring> views = {L"profile", L"match"}) {   // "profile name" -> name, and view = profile
    std::wstring t;
    for (wchar_t ch : arg) if (ch != L'"' && ch != L'\u201c' && ch != L'\u201d') t += ch;
    t = Trim(t);
    view->clear();
    for (auto& w : views)
        if (Low(t.substr(0, w.size())) == w && (t.size() == w.size() || t[w.size()] == L' ')) { *view = w; return Trim(t.substr(w.size())); }
    return t;
}
static bool SteamWho(std::wstring t, std::wstring* who) {   // a Steam name, any kind of Steam ID, or a profile link -> name, account number or "id/custom-link-name"
    if (t.rfind(L"[U:1:", 0) == 0) t = t.substr(5, t.find(L']') - 5);
    size_t at = std::wstring::npos;
    for (const wchar_t* k : {L"/profiles/", L"/profile/", L"/id/"}) if (at == std::wstring::npos && (at = t.find(k)) != std::wstring::npos) {
        bool custom = k[1] == L'i';
        t = t.substr(at + wcslen(k));
        t = (custom ? L"id/" : L"") + t.substr(0, t.find_first_of(L"/?# "));
    }
    if (t.size() == 17 && t.rfind(L"7656119", 0) == 0 && std::all_of(t.begin(), t.end(), [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; }))   // SteamID64 -> account number
        t = std::to_wstring(_wcstoui64(t.c_str(), nullptr, 10) - 76561197960265728ull);
    *who = t;
    return !t.empty() && t != L"id/" && t.size() <= 64;
}
bool BotDlId(const std::wstring& arg, std::wstring* who, std::wstring* view) { return SteamWho(TakeView(arg, view), who); }
bool BotOwId(const std::wstring& arg, std::wstring* who, std::wstring* view) { return SteamWho(TakeView(arg, view, {L"profile", L"comp", L"heroes"}), who); }   // a BattleTag stays as it is

bool BotValId(const std::wstring& arg, std::wstring* name, std::wstring* tag, std::wstring* view) {   // [profile|match] "name#tag" (quotes optional)
    std::wstring t = TakeView(arg, view);
    size_t h = t.rfind(L'#');
    if (h == std::wstring::npos) return false;
    *name = Trim(t.substr(0, h)); *tag = Trim(t.substr(h + 1));
    return !name->empty() && !tag->empty();
}
std::wstring BotValLine(const std::string& match_json, const std::string& puuid) { ValStats st; ValRow r; return ValRead(ParseJson(match_json, true), puuid, r, st) ? ValText(r) : L""; }

std::wstring BotDlLine(const std::string& history_json) {
    auto v = DlRead(ParseJson(history_json));
    if (v.empty()) return L"";
    Sheet s; s.rows.push_back(DlLine(v[0], L"Haze", ""));
    return Plain(s);
}

// paint.exe --card <base>: one ",val" or ",dl" (asked in base.req): the answer goes to base.json, its picture to base.png.
int BotRiotSignIn() { return RiotAccess(WebSignIn(kRiotAsk, kRiotDone, RiotDir(), L"Sign in to Riot", 10 * 60000)).empty() ? 1 : 0; }   // paint.exe --riot; 0 = signed in
static bool DrawRank(Bot& b, const J& q, const std::wstring& png) {   // ,rank, a level-up, and ,levels graph (RankCard in bot_social.h asks)
    const UINT32 tone = (UINT32)q["color"].n; const std::string bg = q["bg"].s.empty() ? "" : "file:" + q["bg"].s;
    if (q["what"].s == "graph") {   // how many people are at each level
        Canvas c(b, 1000, 460); if (!c.ok) return false; const auto& v = q["bars"].a; double most = 1; for (auto& x : v) if (x.a.size() > 1) most = std::max(most, x.a[1].n);
        c.Text(L"People at each level", 30, DWRITE_FONT_WEIGHT_BOLD, 40, 26, 0xffffff, 900); const float w = 920.f / std::max<size_t>(v.size(), 8);
        for (size_t i = 0; i < v.size(); i++) if (v[i].a.size() > 1) { const float h = (float)(v[i].a[1].n / most) * 280, x = 40 + i * w; c.Fill({x, 400 - h, x + std::max(2.f, w - 6), 400}, tone, 4); if (w > 26) { c.Text(N(v[i].a[1].n), 15, DWRITE_FONT_WEIGHT_NORMAL, x, 376 - h, 0xb8b8c0, w - 6, DWRITE_TEXT_ALIGNMENT_CENTER); c.Text(N(v[i].a[0].n), 15, DWRITE_FONT_WEIGHT_NORMAL, x, 408, 0x8a8a94, w - 6, DWRITE_TEXT_ALIGNMENT_CENTER); } }
        return c.Save(png);
    }
    Canvas c(b, 934, 282); if (!c.ok) return false;
    if (!bg.empty()) c.Banner(bg, 282);
    if (!q["avatar"].s.empty()) c.Pic(q["avatar"].s, {41, 51, 221, 231}, true); else c.Fill({41, 51, 221, 231}, tone, 12);
    if (!q["icon"].s.empty()) c.Pic(q["icon"].s, {858, 30, 906, 78}, true);
    c.Text(W(q["name"].s), 38, DWRITE_FONT_WEIGHT_BOLD, 256, 54, 0xffffff, 560); c.Text(L"@" + W(q["user"].s), 20, DWRITE_FONT_WEIGHT_NORMAL, 258, 104, 0x9a9aa4, 560);
    const bool up = q["what"].s == "up"; c.Text(up ? L"Level " + N(q["level"].n) + L"!" : L"Level " + N(q["level"].n) + (q["rank"].n ? L"   #" + N(q["rank"].n) : L""), 28, DWRITE_FONT_WEIGHT_SEMI_BOLD, 256, 146, tone, 380);
    c.Text(N(q["xp"].n) + L" / " + N(q["to"].n) + L" XP", 20, DWRITE_FONT_WEIGHT_NORMAL, 500, 154, 0xb8b8c0, 392, DWRITE_TEXT_ALIGNMENT_TRAILING);
    const double part = std::clamp((q["xp"].n - q["from"].n) / std::max(1.0, q["to"].n - q["from"].n), 0.0, 1.0);
    c.Fill({256, 196, 892, 226}, 0x26262c, 15); c.Fill({256, 196, 256 + std::max(30.f, (float)(636 * part)), 226}, tone, 15);
    return c.Save(png);
}
int BotCard(const std::wstring& base, const std::wstring& valorant_key_blob) {
    J q = ParseJson(ReadAll(base + L".req"));
    std::wstring name = W(q["name"].s), arg = W(q["arg"].s);
    g_valkey = valorant_key_blob;
    Bot b;
    b.ses = WinHttpOpen(L"tone deaf", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (b.ses && name == L"rank") { const bool ok = DrawRank(b, ParseJson(U8(arg)), base + L".png"); WinHttpCloseHandle(b.ses); return ok && WriteAll(base + L".json", "{\"image\":{\"url\":\"attachment://card.png\"}}") ? 0 : 3; }
    if (!b.ses || (name != L"val" && name != L"dl" && name != L"shop" OW(&& name != L"ow"))) return 2;
    Reply r = name == L"shop" ? ShopHere(b, RiotEnd(), arg == L"accessories", base + L".png") : (name == L"val" ? Val : OW(name == L"ow" ? Overwatch :) Deadlock)(b, arg, q["slash"].b, base + L".png");
    WinHttpCloseHandle(b.ses);
    return WriteAll(base + L".json", EmbedJson(r.e)) ? 0 : 3;
}

#ifdef TD_SELFTEST
// bot_server.h against a pretend server: who may do what to whom, tickets, giveaways, voice channels, and which servers the bot stays in.
// What Discord's documentation says it answers 400 to: "" = fine, else what's wrong.
static std::string BadCommands(const J& all) {
    auto len = [](const J& x) { return W(x.s).size(); };
    if (all.t != J::Arr || all.a.empty() || all.a.size() > 100) return "the list isn't 1 to 100 commands";
    std::vector<std::string> names; size_t total = 0; std::string bad;
    std::function<void(const J&, const std::string&, int)> look = [&](const J& c, const std::string& at, int deep) {
        const std::string me = at + "/" + c["name"].s; const int type = (int)c["type"].n;
        auto no = [&](const char* why) { if (bad.empty()) bad = me + ": " + why; };
        if (c.t != J::Obj || c["name"].s.empty() || len(c["name"]) > 32 || c["name"].s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") != std::string::npos) no("name");
        if (!len(c["description"]) || len(c["description"]) > 100) no("description");
        total += len(c["name"]) + len(c["description"]);
        if (deep && (type < 1 || type > 11)) no("option type");
        if (c["options"].a.size() > 25 || c["choices"].a.size() > 25) no("over 25 options");
        if (c["choices"].a.size() && c["autocomplete"].b) no("choices and suggestions at once");
        for (auto& x : c["choices"].a) if (!len(x["name"]) || len(x["name"]) > 100 || !len(x["value"])) no("choice");
        bool optional = false, subs = false, plain = false; std::vector<std::string> mine;
        for (auto& o : c["options"].a) {
            (o["type"].n <= 2 ? subs : plain) = true;
            if (o["required"].b && optional) no("a required option after an optional one");
            optional |= !o["required"].b;
            if (std::find(mine.begin(), mine.end(), o["name"].s) != mine.end()) no("two options with one name");
            mine.push_back(o["name"].s); look(o, me, deep + 1);
        }
        for (auto& o : c["options"].a) if (o["type"].n <= 2 && (deep > 1 || (deep && (type == 1 || o["type"].n == 2)))) no("groups too deep");
        if (type == 2 && deep && mine.empty()) no("an empty group");
        if (subs && plain) no("subcommands next to options");
        if (total > 8000) no("over 8000 characters");
    };
    for (auto& c : all.a) {
        total = 0; look(c, "", 0);
        if (std::find(names.begin(), names.end(), c["name"].s) != names.end()) return "two commands called " + c["name"].s;
        names.push_back(c["name"].s);
        if (const J& need = c["default_member_permissions"]; need.t != J::Null && need.t != J::Str) return c["name"].s + ": its rights must be text";
    }
    return bad;
}
static std::string BadMessage(const J& m, bool modal) {
    auto len = [](const J& x) { return W(x.s).size(); };
    auto over = [&](const J& x, size_t most) { return x.t != J::Null && (!len(x) || len(x) > most); };   // there, but empty or too long
    std::vector<std::string> ids;
    auto part = [&](const J& c) -> std::string {   // a button, a menu or a text box
        const int type = (int)c["type"].n; const std::string& id = c["custom_id"].s;
        if (type == 2 && c["style"].n == 5) return c["url"].s.empty() || !id.empty() || !len(c["label"]) || len(c["label"]) > 80 ? "link button" : "";
        if (id.empty() || id.size() > 100 || std::find(ids.begin(), ids.end(), id) != ids.end()) return "custom_id " + id;
        ids.push_back(id);
        if (type == 2) return c["style"].n < 1 || c["style"].n > 4 || (!len(c["label"]) && c["emoji"].t != J::Obj) || len(c["label"]) > 80 ? "button " + id : "";
        if (type == 4) return !modal || c["style"].n < 1 || c["style"].n > 2 || over(c["placeholder"], 100) || over(c["value"], 4000) || c["max_length"].n > 4000 || c["min_length"].n > 4000 || c["label"].t != J::Null ? "text box " + id : "";
        if (type != 3 && (type < 5 || type > 8)) return "component " + std::to_string(type);
        if (over(c["placeholder"], 150) || c["max_values"].n > 25 || (c["max_values"].t == J::Num && c["min_values"].n > c["max_values"].n)) return "menu " + id;
        if (!modal && c["required"].t != J::Null) return "a menu in a message can't be required: " + id;
        if (type == 3 && (c["options"].a.empty() || c["options"].a.size() > 25)) return "menu choices " + id;
        for (auto& o : c["options"].a) if (!len(o["label"]) || len(o["label"]) > 100 || o["value"].s.empty() || o["value"].s.size() > 100 || over(o["description"], 100)) return "menu choice " + o["label"].s;
        return "";
    };
    if (modal && (!len(m["title"]) || len(m["title"]) > 45 || m["custom_id"].s.empty() || m["custom_id"].s.size() > 100 || m["components"].a.empty())) return "pop-up title or custom_id";
    if ((int)m["flags"].n & 32768) {   // a framed panel (Components V2)
        size_t count = 0, chars = 0;
        std::function<std::string(const J&, bool)> look = [&](const J& c, bool in) -> std::string {
            count++;
            const auto& all = c["components"].a; std::string bad;
            switch ((int)c["type"].n) {
                case 1: if (all.empty() || all.size() > 5) return "row";
                    for (auto& x : all) { count++; if (x["type"].n != 2 && all.size() > 1) return "a menu next to something else"; if (bad.empty()) bad = part(x); }
                    return bad;
                case 10: chars += len(c["content"]); return len(c["content"]) ? "" : "an empty text";
                case 12: if (c["items"].a.empty() || c["items"].a.size() > 10) return "pictures";
                    for (auto& x : c["items"].a) if (x["media"]["url"].s.rfind("https://", 0) != 0) return "a picture's address";
                    return "";
                case 14: return "";
                case 17: if (in || all.empty()) return "a frame"; for (auto& x : all) if (bad.empty()) bad = look(x, true); return bad;
            }
            return "component " + std::to_string((int)c["type"].n);
        };
        if (m["content"].t != J::Null || m["embeds"].t != J::Null) return "text or embeds next to a framed panel";
        if (m["components"].a.empty()) return "an empty panel";
        for (auto& c : m["components"].a) if (std::string bad = look(c, false); !bad.empty()) return bad;
        return count > 40 ? "over 40 components" : chars > 4000 ? "over 4000 characters" : "";
    }
    if (m["components"].a.size() > 5) return "over 5 rows";
    for (auto& row : m["components"].a) {
        std::string bad;
        if (modal) { if (row["type"].n != 18 || !len(row["label"]) || len(row["label"]) > 45 || over(row["description"], 100)) return "label " + row["label"].s; bad = part(row["component"]); }
        else {
            const auto& in = row["components"].a;
            if (row["type"].n != 1 || in.empty() || in.size() > 5) return "row";
            for (auto& c : in) { if (c["type"].n != 2 && in.size() > 1) return "a menu next to something else"; if (bad.empty()) bad = part(c); }
        }
        if (!bad.empty()) return bad;
    }
    if (len(m["content"]) > 2000) return "over 2000 characters";
    if (m["embeds"].a.size() > 10) return "over 10 embeds";
    size_t total = 0;
    for (auto& e : m["embeds"].a) {
        if (over(e["title"], 256) || len(e["description"]) > 4096 || e["fields"].a.size() > 25 || len(e["footer"]["text"]) > 2048 || len(e["author"]["name"]) > 256) return "embed " + e["title"].s;
        total += len(e["title"]) + len(e["description"]) + len(e["footer"]["text"]) + len(e["author"]["name"]);
        for (auto& f : e["fields"].a) { if (!len(f["name"]) || len(f["name"]) > 256 || !len(f["value"]) || len(f["value"]) > 1024) return "field " + f["name"].s; total += len(f["name"]) + len(f["value"]); }
    }
    return total > 6000 ? "over 6000 characters of embeds" : "";
}

#include "../tests/known_commands.h"
// What other bots have and this one can't: it hangs on something only they run, or that this bot doesn't have at all. Everything else on their lists has to work.
static const struct { const char *name, *why; } kWont[] = {
    {"chatbot", "an AI, which needs a paid key"}, {"config fun chatbot", "an AI"}, {"ticket resolve", "an AI"}, {"discovery", "their own website's server list"}, {"config server discovery", "their website"}, {"bump", "their website's list; ,bumpreminder is for Disboard"}, {"appeal slug", "their website; here it's a button in a DM"}, {"appeal idlookup", "their website"},
    {"language", "this bot only speaks English"}, {"config server language", "the same"}, {"persona", "ready-made ways their bot talks; ,customize and ,invoke change ours"}, {"config server persona", "the same"}, {"sync", "game accounts linked on their website"}, {"settings accounts", "the same"}, {"config utility linkedaccounts", "the same"}, {"level coins", "there's no money game here"},
    {"settings musicpanel", "there's no music player here"}, {"config utility music", "the same"}, {"config utility musicpanel", "the same"}, {"settings dj", "the same"}, {"settings autoplay", "the same"}, {"settings disablecustomfms", "there's no Last.fm here"}, {"config utility lastfm", "the same"}, {"settings googlesafetylevel", "there's no Google search here"}, {"settings premiumrole", "their paid plan"},
    {"customize style", "Discord has no documented way for a bot"}, {"config customize namestyle", "the same"}, {"config server replytheme", "their themes; ,customize theme is ours"}, {"config roleplay", "there are no roleplay commands here"}, {"config fun roleplay", "the same"}, {"config fun brainrotlock", "a joke command, not a server one"}, {"config fun uwulock", "the same"}, {"config fun lockstudio", "the same"},
    {"levels import", "reads other bots' websites"}, {"config moderation analytics", "from another of their categories"}, {"config moderation approvals", "the same"}, {"config moderation denyperm", "the same"}, {"config moderation protect", "the same"}, {"config security verification", "the same"}, {"config security verificationgg", "their website"}, {"config server churnwatch", "from another of their categories"}, {"config server wrappedawards", "the same"},
    {"config socials feeds", "the same"}, {"config utility sets", "the same"}, {"config utility workflows", "the same"}};
static const char* Wont(const std::string& p) { for (auto& w : kWont) if (p == w.name || p.rfind(std::string(w.name) + " ", 0) == 0) return w.why; return nullptr; }
// Every command on the two lists: read when it's typed. what: for a list of them all (PAINT_CMDS). "" = all there
static std::string CoverageTest(std::string* what) {
    std::string bad; int good = 0, not_here = 0, wrong = 0;
    for (const char* list : {kTheirsA, kTheirsB, kTheirsC}) for (auto& l : Split(W(list), L'\n')) {
        const std::string p = U8(l); if (const char* why = Wont(p)) { not_here++; if (what) *what += p + "\t-\t" + why + "\n"; continue; }
        BotCmd c; std::string sub, no; if (!BotParse(L"," + l, &c)) no = "isn't a command"; const Extra* x = More(c.name); std::wstring rest = c.arg;
        if (no.empty() && x) {
            sub = Route(*x, rest); const bool named = Canon(l) != l || Canon(l) == l;
            if (sub == "??") no = "has no such part"; if (sub == "?") sub.clear(); else if (sub[0] == '?' && sub != "??") { const std::string g = sub.substr(1); for (auto& y : Subs(*x)) if (y.name.rfind(g + " ", 0) == 0) { sub = y.name; break; } }   // the command by itself: shows its parts
            if (c.name == L"config") { if (!rest.empty() && Feature(rest).empty()) no = "isn't a feature"; rest.clear(); } if (c.name == L"invoke") rest.clear(); (void)named;
            static const wchar_t* fine[] = {L"off", L"on", L"reset", L"view", L"dm", L"all", L"open", L"closed", L"claimed", L"mine", L"quiet", L"waiting", L"user", L"toggle", L"clown", L"invites", L"massmention", L"spoilers", L"links", L"emoji", L"musicfiles", L"spam", L"caps"}; if (no.empty() && !rest.empty() && std::none_of(std::begin(fine), std::end(fine), [&](auto w) { return rest == w; })) no = "leaves \"" + U8(rest) + "\" over";
        } else if (no.empty()) { static const wchar_t* kinds = L" bots humans links files images embeds webhooks stickers mentions activity emoji emotes reactions contains startswith endswith after before between upto "; if (!rest.empty() && !(c.name == L"purge" && std::wstring(kinds).find(L" " + rest + L" ") != std::wstring::npos) && c.name != L"cmds") no = "leaves \"" + U8(rest) + "\" over"; }
        if (no.empty()) { good++; if (what) *what += p + "\t," + U8(c.name) + (sub.empty() ? "" : " " + sub) + (rest.empty() ? "" : " " + U8(rest)) + "\n"; } else if (++wrong < 60) bad += "\n  ," + p + " " + no;
    }
    Log("bot: of the other bots' commands %d work here and %d can't", good, not_here); return wrong ? std::to_string(wrong) + " missing:" + bad : "";
}
// The commands in kMore, in BotAdminTest's pretend server.
template <class Type, class Press, class Inter, class Did, class Text>
static std::string ManageTest(std::shared_ptr<Bot> b, std::vector<std::string>& calls, std::map<std::string, J>& chans, std::map<std::string, std::vector<std::string>>& people, Type type, Press press, Inter inter, Did did, Text text) {
    const std::string G = "900000000000000000", boss = "100000000000000010", mod = "100000000000000011", bob = "100000000000000012", ann = "100000000000000013", rMod = "200000000000000003", rLow = "200000000000000001",
                      here = "300000000000000001", at_bob = "<@" + bob + ">", member = "/guilds/" + G + "/members/", bans = "/guilds/" + G + "/bans/";
    auto conf = [&](const std::string& k) { return U8(Conf(G, k)); };
    const int64_t now = UnixNow(); std::string fails;
#define BAD fails = fails + "\n  " +   // every check is made, so one run shows all that is wrong
    // rights: nobody without them gets past the door, whatever they type
    for (auto& x : kMore) for (auto& s : Subs(x)) {
        const Right& r = RightOf(s.right); if (s.right ? !r.bit : !x.need) continue; const size_t sp = s.name.find(' '); const std::string leaf = "{\"type\":1,\"name\":" + Js(sp == std::string::npos ? s.name : s.name.substr(sp + 1)) + ",\"options\":[]}";
        inter(2, "{\"name\":" + Jw(x.name) + ",\"options\":[" + (s.name.empty() ? "" : sp == std::string::npos ? leaf : "{\"type\":2,\"name\":" + Js(s.name.substr(0, sp)) + ",\"options\":[" + leaf + "]}") + "]}", bob);
        if (text().find("You need the **") != 0) BAD "someone without the right could use /" + U8(x.name) + " " + s.name + ": " + text();
        for (auto& c : calls) if (c.rfind("GET ", 0) != 0 && c.find("/callback") == std::string::npos && c.find("/webhooks/") == std::string::npos) BAD "/" + U8(x.name) + " " + s.name + " did something without the right: " + c;
    }
    // every spec reads back in its own order, however Discord sends it, and fits in ,cmds
    for (auto& x : kMore) for (auto& s : Subs(x)) {
        std::string o; std::wstring want = W(s.name); int n = 0;
        for (auto& a : s.args) { const std::string v = "v" + std::to_string(n++); if (a.type != 11) want += (a.bar ? L" | " : L" ") + W(v); o = "{\"type\":3,\"name\":" + Js(a.name) + ",\"value\":" + Js(v) + "}" + (o.empty() ? "" : ",") + o; }
        const size_t sp = s.name.find(' '); const std::string leaf = "{\"type\":1,\"name\":" + Js(sp == std::string::npos ? s.name : s.name.substr(sp + 1)) + ",\"options\":[" + o + "]}", opts = s.name.empty() ? o : sp == std::string::npos ? leaf : "{\"type\":2,\"name\":" + Js(s.name.substr(0, sp)) + ",\"options\":[" + leaf + "]}"; std::string u; BotCmd c;
        if (!ReadInteraction(ParseJson("{\"user\":{\"id\":\"1\"},\"data\":{\"name\":" + Jw(x.name) + ",\"options\":[" + opts + "]}}"), &u, &c) || c.arg != Trim(want)) BAD "/" + U8(x.name) + " is read as " + U8(c.arg) + ", not " + U8(want);
    }
    for (auto& m : kModules) { size_t n = 0; for (auto& x : kMore) if (!wcscmp(x.module, m.name)) { n++; if (CmdsPanel(*b, true, false, m.name).find("`," + U8(x.name)) == std::string::npos) BAD ",cmds " + U8(m.name) + " is cut off before " + U8(x.name); } (void)n; }
    { std::string all; const bool list = GetEnvironmentVariableW(L"PAINT_CMDS", nullptr, 0) != 0; const std::string no = CoverageTest(list ? &all : nullptr); if (list) WriteAll(ExeDir() + L"\\theirs.txt", all); if (!no.empty()) BAD no; }
    // warnings and cases
    Mem().conf.clear();
    type(",warn " + at_bob + " spam", mod); if (text() != "Warned " + at_bob + " (case 1, 1 warning): spam" || conf("case:000001").find("\"what\":\"Warning\"") == std::string::npos) BAD ",warn: " + text();
    type(",warn <@" + ann + "> x", mod); if (!conf("case:000002").empty()) BAD "a mod could warn someone above them";
    SetConf(G, "warn.limit", L"2"); type(",warn " + at_bob, mod); if (!did("PATCH " + member + bob + " {\"communication_disabled_until\":\"20")) BAD "two warnings aren't a time-out: " + text();
    type(",case reason 1 \"quoted\" \\ text", mod); type(",case view 1", mod); if (text().find("\"quoted\"") == std::string::npos || text().find("Warning") == std::string::npos) BAD ",case reason: " + text();
    type(",note " + at_bob + " watch", mod); type(",history " + at_bob, mod); if (text().find("Note") == std::string::npos || text().find("Time-out") == std::string::npos) BAD ",history: " + text();
    type(",warnings " + at_bob, mod); if (text().find("Note") != std::string::npos || text().find("Warning") == std::string::npos) BAD ",warnings: " + text();
    type(",case clear " + at_bob, mod); if (conf("case:000001").empty()) BAD "a mod without Manage Server could clear cases";
    type(",case clear " + at_bob, boss); if (!conf("case:000001").empty()) BAD ",case clear: " + text();
    // bans
    type(",tempban " + at_bob + " soon x", mod); if (did("PUT /guilds")) BAD ",tempban without a time banned";
    type(",tempban " + at_bob + " 1h x", mod); if (!did("PUT " + bans + bob) || atoll(conf("ban:" + bob).c_str()) < now + 3500) BAD ",tempban: " + text();
    calls.clear(); MoreTick(*b, now); if (did("DELETE " + bans)) BAD "a ban ended too early";
    MoreTick(*b, now + 3700); if (!did("DELETE " + bans + bob) || !conf("ban:" + bob).empty()) BAD "a ban didn't end";
    type(",softban " + at_bob, mod); if (!did("PUT " + bans + bob + " {\"delete_message_seconds\":86400}") || !did("DELETE " + bans + bob)) BAD ",softban: " + text();
    type(",hardban " + at_bob, mod); calls.clear(); OnEvent(b, "GUILD_BAN_REMOVE", ParseJson("{\"guild_id\":\"" + G + "\",\"user\":{\"id\":\"" + bob + "\"}}")); if (!did("PUT " + bans + bob)) BAD "a hardban could be lifted by hand";
    type(",unban " + bob, mod); calls.clear(); OnEvent(b, "GUILD_BAN_REMOVE", ParseJson("{\"guild_id\":\"" + G + "\",\"user\":{\"id\":\"" + bob + "\"}}")); if (did("PUT ")) BAD ",unban didn't end a hardban";
    // channels: only this server's, and unlocking all leaves what wasn't locked
    chans["300000000000000055"] = ParseJson("{\"raw\":\"[]\"}");
    type(",lock", boss); if (!did("PATCH /channels/" + here) || conf("lock:" + here).empty()) BAD ",lock: " + text();
    type(",lock", boss); if (text().find("already") == std::string::npos) BAD ",lock twice: " + text();
    type(",unlock", boss); if (!conf("lock:" + here).empty() || text().find("open again") == std::string::npos) BAD ",unlock: " + text();
    type(",unlock all", boss); if (did("PATCH ")) BAD ",unlock all opened a channel it never locked";
    type(",slowmode 10", boss); if (!did("{\"rate_limit_per_user\":10}")) BAD ",slowmode 10: " + text();
    type(",slowmode 7h", boss); if (did("PATCH ")) BAD ",slowmode took 7 hours";
    type(",lock <#400000000000000099>", boss); if (did("PATCH ") || text().find("isn't in this server") == std::string::npos) BAD ",lock took a channel it can't see: " + text();
    // ,purge with a filter takes only those
    for (auto& [t, id] : {std::pair<std::string, const char*>{"bots 100", "3"}, {"humans 100", "2+1"}, {"links 100", "2"}, {"contains word", "1"}, {at_bob + " 100", "2"}, {"nonsense 100", ""}, {"contains", ""}}) {
        type(",purge " + t, boss); std::string gone; for (const char* m : {"3", "2", "1"}) if (did("DELETE /channels/" + here + "/messages/" + m) || (did("bulk-delete") && did("\"" + std::string(m) + "\""))) gone += (gone.empty() ? "" : "+") + std::string(m);
        if (gone != id) BAD ",purge " + t + " deleted " + gone + ": " + text();
    }
    inter(2, "{\"name\":\"purge\",\"options\":[{\"name\":\"only\",\"type\":3,\"value\":\"bots\"},{\"name\":\"amount\",\"type\":4,\"value\":100}]}", boss); if (!did("/messages/3") || did("DELETE /channels/" + here + "/messages/2") || did("bulk")) BAD "/purge only bots: " + text();
    // jail: the roles go and come back
    type(",jail " + at_bob, mod); if (!did("POST /guilds/" + G + "/roles") || conf("jail:" + bob) != "=" + rLow + ",") BAD ",jail: " + text() + " " + conf("jail:" + bob);
    type(",unjail " + at_bob, mod); if (!did("PATCH " + member + bob + " {\"roles\":[\"" + rLow + "\"]}") || !conf("jail:" + bob).empty()) BAD ",unjail: " + text();
    // roles: never one above theirs, never mod rights from a button
    type(",roles create Red #ff0000", mod); if (!did("{\"name\":\"Red\",\"color\":16711680,\"permissions\":\"0\"}")) BAD ",roles create: " + text();
    type(",roles delete High", mod); if (text().find("same as your highest") == std::string::npos) BAD "a mod could delete a role above theirs: " + text();
    type(",roles delete Member", mod); if (did("DELETE ")) BAD ",roles delete didn't ask first";
    press("mg role " + rLow, bob); if (did("DELETE ")) BAD "someone else could press the delete button";
    press("mg role 200000000000000005", mod); if (did("DELETE ")) BAD "a made-up button deleted a role above theirs";
    press("mg role " + rLow, mod); if (!did("DELETE /guilds/" + G + "/roles/" + rLow)) BAD "the delete button does nothing";
    type(",roles rename Member | New name", mod); if (!did("/roles/" + rLow + " {\"name\":\"New name\"}")) BAD ",roles rename: " + text();
    type(",temprole " + at_bob + " 1h Member", mod); calls.clear(); MoreTick(*b, now + 3700); if (!did("DELETE " + member + bob + "/roles/" + rLow)) BAD "a role for an hour stayed";
    type(",buttonrole Pick | Mod", boss); if (did("rr " + rMod)) BAD "a button gives a role with mod rights";
    type(",buttonrole Pick | Member | Top", boss); if (did("rr ")) BAD "a button for a role above the bot's"; type(",buttonrole Pick | Member", boss); if (!did("rr " + rLow)) BAD ",buttonrole: " + text();
    press("rr " + rMod, bob); if (did("PUT ")) BAD "a role button gave mod rights";
    press("rr " + rLow, bob); if (!did("DELETE " + member + bob + "/roles/" + rLow)) BAD "a second press doesn't take the role";
    // settings, by command and from the dashboard
    for (const char* t : {",welcome channel <#400000000000000099>", ",welcome channel nowhere", ",settings warnings 99", ",settings dm maybe", ",antinuke punish hug", ",prefix a b"}) { const auto was = Mem().conf[G]; type(t, boss); if (Mem().conf[G] != was) BAD std::string("took ") + t; }
    type(",welcome channel <#" + here + ">", boss); if (conf("welcome.channel") != here) BAD ",welcome channel: " + text();
    type(",welcome text Hi {user} \\n{name}", boss); calls.clear(); OnEvent(b, "GUILD_MEMBER_ADD", ParseJson("{\"guild_id\":\"" + G + "\",\"user\":{\"id\":\"" + bob + "\",\"username\":\"{user}\"}}")); if (!did("\"content\":\"Hi " + at_bob + " \\u000a{user}\"")) BAD "the welcome message: " + (calls.empty() ? "" : calls.back());
    type(",antinuke on", ann); if (ConfOn(G, "antinuke")) BAD "an administrator who isn't the owner could change antinuke";
    type(",antinuke on", boss); if (!ConfOn(G, "antinuke")) BAD ",antinuke on: " + text();
    // filters are AutoMod rules: ours follow the settings, the server's own stay as they are
    type(",filter add badword", boss); if (conf("filter.words") != "badword" || !did("\"keyword_filter\":[\"badword\"]") || !did("DELETE /guilds/" + G + "/auto-moderation/rules/9") || did("rules/8")) BAD ",filter add: " + text();
    type(",filter links on", boss); if (!did("PATCH /guilds/" + G + "/auto-moderation/rules/9") || !did("https?://")) BAD ",filter links on: " + text();
    type(",filter remove BADWORD", boss); if (!conf("filter.words").empty()) BAD ",filter remove: " + text();
    auto audit = [&](const std::string& who, int act) { OnEvent(b, "GUILD_AUDIT_LOG_ENTRY_CREATE", ParseJson("{\"guild_id\":\"" + G + "\",\"user_id\":\"" + who + "\",\"target_id\":\"5\",\"action_type\":" + std::to_string(act) + "}")); };
    calls.clear(); audit(mod, 12); audit(mod, 12); if (did("DELETE ")) BAD "antinuke stepped in too early";
    audit(mod, 12); if (!did("DELETE " + member + mod + "/roles/" + rMod)) BAD "antinuke didn't step in";
    calls.clear(); for (int i = 0; i < 5; i++) audit(boss, 12); if (did("DELETE ")) BAD "antinuke went for the owner";
    type(",antinuke trust <@" + mod + ">", boss); calls.clear(); for (int i = 0; i < 5; i++) audit(mod, 12); if (did("DELETE ")) BAD "antinuke went for someone trusted";
    auto joins = [&](const std::string& who) { OnEvent(b, "GUILD_MEMBER_ADD", ParseJson("{\"guild_id\":\"" + G + "\",\"user\":{\"id\":\"" + who + "\",\"username\":\"x\"}}")); };
    SetConf(G, "raid.joins", L"3"); calls.clear(); joins(bob); joins(bob); if (did("DELETE ")) BAD "two people are a raid"; joins(bob); if (!did("DELETE " + member + bob)) BAD "a raid wasn't stopped"; SetConf(G, "raid.joins", L"0");
    // messages
    auto says = [&](const std::string& who, const std::string& t, const std::string& more = "") { return Seen(b, ParseJson("{\"id\":\"77\",\"type\":0,\"guild_id\":\"" + G + "\",\"channel_id\":\"" + here + "\",\"content\":" + Js(t) + ",\"member\":{\"roles\":" + Ids(people[who]) + "},\"author\":{\"id\":\"" + who + "\",\"username\":\"n\"}" + more + "}")); };
    type(",autoresponder add ip | play.example.com", boss); calls.clear(); says(bob, "a ship"); if (did("play.example")) BAD "an answer to part of a word"; says(bob, "What's the IP?"); if (!did("play.example.com")) BAD "no answer to a word";
    SetConf(G, "filter.caps", L"1"); calls.clear(); says(bob, "STOP SHOUTING AT ME"); if (!did("DELETE /channels/" + here + "/messages/77")) BAD "capitals stayed"; calls.clear(); says(boss, "STOP SHOUTING AT ME"); if (did("DELETE ")) BAD "a mod's capitals went";
    says(bob, "secret"); OnEvent(b, "MESSAGE_DELETE", ParseJson("{\"id\":\"77\",\"guild_id\":\"" + G + "\",\"channel_id\":\"" + here + "\"}")); type(",snipe", boss); if (text().find("secret") == std::string::npos) BAD ",snipe: " + text();
    type(",honeypot add <#" + here + ">", boss); calls.clear(); if (!says(boss, "x") || did("PUT ")) BAD "the bait channel took a mod"; says(bob, "x"); if (!did("PUT " + bans + bob) || !did("DELETE " + bans + bob)) BAD "the bait channel does nothing"; type(",honeypot remove <#" + here + ">", boss);
    SetConf(G, "prefix", L"!"); if (Typed(ParseJson("{\"guild_id\":\"" + G + "\",\"content\":\"!ban x\"}")) != L",ban x" || Typed(ParseJson("{\"guild_id\":\"" + G + "\",\"content\":\"! hello\"}")) != L"! hello") BAD "another prefix";
    type(",alias add bonk ban", boss); if (Typed(ParseJson("{\"guild_id\":\"" + G + "\",\"content\":\",bonk x\"}")) != L",ban x") BAD ",alias: " + text(); type(",alias add ban kick", boss); if (!conf("alias:ban").empty()) BAD "an alias took a command's name";
    type(",access off kick", boss); type(",kick " + at_bob, mod); if (did("DELETE " + member)) BAD "a command that's off still works"; type(",access on kick", boss);
    type(",access only kick High", boss); type(",kick " + at_bob, mod); if (did("DELETE " + member)) BAD "a command for one role works for others"; type(",restrict reset kick", boss); type(",kick " + at_bob, mod); if (!did("DELETE " + member + bob)) BAD ",restrict reset: " + text();
    // things that run by themselves
    type(",stickymessage set Read the rules", boss); calls.clear(); MoreTick(*b, now); if (!did("\"content\":\"Read the rules\"") || conf("stuck:" + here).empty()) BAD "a sticky message didn't come"; calls.clear(); MoreTick(*b, now); if (did("Read the rules")) BAD "a sticky message came again without a reason";
    says(bob, "hi"); const std::string stuck = conf("stuck:" + here); calls.clear(); MoreTick(*b, now); if (!did("DELETE /channels/" + here + "/messages/" + stuck) || !did("Read the rules")) BAD "a sticky message didn't move down"; type(",stickymessage off", boss);
    type(",timer add 1m x", boss); if (!conf("timer:" + here).empty()) BAD "a timer every minute"; type(",timer add 1h Drink water", boss); calls.clear(); MoreTick(*b, now); if (did("Drink")) BAD "a timer was early"; MoreTick(*b, now + 3700); if (!did("\"content\":\"Drink water\"")) BAD "a timer didn't go off"; calls.clear(); MoreTick(*b, now + 3705); if (did("Drink")) BAD "a timer went off twice"; type(",timer remove", boss);
    type(",levels on", boss); type(",levels role 1 Member", boss); if (conf("lvl:001") != rLow) BAD ",levels role: " + text(); type(",level add Mod 1", boss); if (conf("lvl:001") != rLow) BAD "chatting could give mod rights";
    SetConf(G, "xp:" + ann, L"99"); calls.clear(); says(ann, "hi"); if (!did("PUT " + member + ann + "/roles/" + rLow)) BAD "no role at level 1"; const std::string xp = conf("xp:" + ann); says(ann, "hi"); if (conf("xp:" + ann) != xp) BAD "XP twice within a minute"; type(",rank", ann); if (text().find("level **1**") == std::string::npos) BAD ",rank: " + text();
    type(",suggest more cats", bob); if (text().find("off here") == std::string::npos) BAD ",suggest without a channel: " + text(); SetConf(G, "suggest.channel", W(here)); type(",suggest More cats", bob); const auto ideas = Under(G, "sug:"); if (ideas.size() != 1 || !did("More cats")) BAD ",suggest: " + text();
    const std::string idea = "{\"id\":\"5\",\"flags\":32768}"; press("sg yes 1", bob, idea); if (did("Approved")) BAD "someone approved their own suggestion"; press("sg yes 1", boss, idea); if (!did("More cats") || !did("**Approved** by")) BAD "approving a suggestion";
    type(",starboard set <#300000000000000055>", boss); auto star = [&](const char* e) { calls.clear(); OnEvent(b, "MESSAGE_REACTION_ADD", ParseJson("{\"guild_id\":\"" + G + "\",\"channel_id\":\"" + here + "\",\"message_id\":\"88\",\"emoji\":{\"name\":\"" + e + "\"}}")); };
    star("x"); if (did("POST ")) BAD "any reaction is a star"; star("\u2b50"); if (!did("POST /channels/300000000000000055/messages")) BAD "the starboard stays empty"; star("\u2b50"); if (did("POST ") || !did("PATCH /channels/300000000000000055/messages/")) BAD "the same message is on the starboard twice";
    type(",counter add members", boss); if (Under(G, "count:").size() != 1) BAD ",counter: " + text();
    type(",backup save", ann); if (text().find("Only the owner") != 0) BAD "someone else could save a backup"; type(",backup save", boss); if (text().find("Saved 1 roles") != 0) BAD ",backup save: " + text();
    WriteAll(BackupFile(G, 1), "{\"at\":1,\"roles\":[{\"id\":\"" + rLow + "\",\"name\":\"Member\"},{\"id\":\"299999999999999999\",\"name\":\"Lost\",\"permissions\":\"0\"}],\"channels\":[{\"id\":\"6\",\"name\":\"old-chat\",\"type\":0,\"position\":1,\"parent_id\":\"5\"},{\"id\":\"5\",\"name\":\"attic\",\"type\":4,\"position\":2}]}");
    press("mg backup 1", ann); if (did("POST /guilds/")) BAD "someone else could load a backup"; press("mg backup 1", boss); if (!did("{\"name\":\"Lost\"") || did("\"name\":\"Member\"") || !did("\"name\":\"attic\",\"type\":4") || !did("\"name\":\"old-chat\",\"type\":0,\"position\":1,\"parent_id\":\"4")) BAD "loading a backup"; DeleteFileW(BackupFile(G, 1).c_str());
    if (GetEnvironmentVariableW(L"PAINT_CMDS", nullptr, 0)) for (auto& m : kModules) { std::string t; std::function<void(const J&)> all = [&](const J& x) { t += x["content"].s + "\n"; for (auto& y : x["components"].a) all(y); }; all(ParseJson(CmdsPanel(*b, true, false, m.name) + "}")); Log("%s", t.substr(0, 1000).c_str()); WriteAll(ExeDir() + L"\\cmds-" + m.name + L".txt", t); }
    // the dashboard
    auto dash = [&](const std::string& what, const std::string& key = "", const std::string& value = "", const std::string& id = "900000000000000000") { calls.clear(); return ParseJson(Dash(*b, ParseJson("{\"do\":\"" + what + "\",\"id\":" + Js(id) + ",\"key\":" + Js(key) + ",\"value\":" + Js(value) + "}"))); };
    const J all = dash("server"); if (all["values"]["welcome.channel"].s != here || all["roles"].a.size() != 5 || all["commands"].a.size() != Names().size() - 4 || all["values"].o.size() != std::size(kFields)) BAD "what the dashboard gets";
    { SetConf(G, "day:" + std::to_string(DayNow() - 40), L"9 9 9"); SetConf(G, "day:" + std::to_string(DayNow() - 2), L"7 1 0"); SetConf(G, "day:" + std::to_string(DayNow()), L""); { std::lock_guard<std::mutex> l(Days().m); Days().now.clear(); }
      const std::string by = "\"guild_id\":\"" + G + "\",\"channel_id\":\"" + here + "\",\"id\":\"5\",\"content\":\"hi\""; Seen(b, ParseJson("{" + by + ",\"author\":{\"id\":\"" + bob + "\"}}")); Seen(b, ParseJson("{" + by + ",\"author\":{\"id\":\"" + bob + "\",\"bot\":true}}")); OnEvent(b, "GUILD_MEMBER_REMOVE", ParseJson("{\"guild_id\":\"" + G + "\",\"user\":{\"id\":\"" + ann + "\",\"username\":\"x\"}}"));
      const J d2 = dash("server"); std::string days; for (auto& x : d2["days"].a) for (auto& y : x.a) days += std::to_string((int)y.n) + " "; if (days != "-2 7 1 0 0 1 0 1 " || !Conf(G, "day:" + std::to_string(DayNow() - 40)).empty() || d2["made"]["Voice"].t != J::Num) BAD "the numbers for the charts: " + days; }
    for (const char* id : {"", "1", "../../users/@me", "90000000000000000/x"}) if (dash("server", "", "", id)["error"].s.empty() || !calls.empty()) BAD std::string("the dashboard's server ID goes to Discord unchecked: ") + id;
    if (dash("set", "log.mod", here)["value"].s != here || conf("log.mod") != here || dash("set", "log.mod", "400000000000000099")["error"].s.empty() || conf("log.mod") != here) BAD "a channel from the dashboard";
    if (dash("set", "autorole", rLow)["value"].s != rLow || Mem().autorole[G] != rLow || dash("set", "autorole", "200000000000000009")["error"].s.empty()) BAD "the dashboard's role for new members";
    if (dash("set", "jail:1", "x")["error"].s.empty() || dash("drop", "jail.role")["error"].s.empty() || dash("drop", "auto:ip")["error"].s.size() || !conf("auto:ip").empty()) BAD "the dashboard changes what it shouldn't";
    // what the newer parts do by themselves, one after the other
    { const auto kept = Mem().conf; const auto channels = chans; const std::string other = "300000000000000055", gone = "DELETE /channels/", roles = "/roles/" + rLow, star = "\xE2\xAD\x90", link = "https://discord.com/channels/" + G + "/" + here + "/"; const std::string when = std::to_string(now);
      auto ev = [&](const char* t, const std::string& more) { calls.clear(); OnEvent(b, t, ParseJson("{\"guild_id\":\"" + G + "\"," + more + "}")); };
      auto user = [&](const std::string& u) { return "\"user\":{\"id\":\"" + u + "\",\"username\":\"n\",\"avatar\":\"a\"}"; };
      auto box = [](const char* id, const char* v) { return std::string("{\"type\":18,\"component\":{\"type\":4,\"custom_id\":\"") + id + "\",\"value\":\"" + v + "\"}}"; };
      auto on = [&](const std::string& id) { return "{\"id\":\"" + id + "\",\"flags\":32768,\"components\":[]}"; };   // the message a button is under
      Mem().tickets.clear(); Mem().desks.clear(); Mem().gives.clear(); Mem().done_gives.clear();
      for (auto k : {"raid.joins", "raid.age", "raid.avatar", "filter.caps", "levels", "jail.role"}) SetConf(G, k, L""); chans["rich"] = {}; chans[other] = chans[here];
      // counters: only a channel the bot made goes with it
      type(",counter set <#" + other + "> members", boss); type(",counter remove <#" + other + ">", boss); if (did(gone + other) || !conf("count:" + other).empty()) BAD ",counter remove deleted someone's own channel: " + text();
      type(",counter add bots", boss); { std::string id; for (auto& x : Under(G, "count:")) if (x.second == L"bots") id = x.first; type(",counter remove <#" + id + ">", boss); if (id.empty() || !did(gone + id)) BAD ",counter remove left its channel: " + text(); }
      type(",logs ignore " + at_bob + " <#" + here + ">", boss); if (text().find("One at a time") == std::string::npos || !conf("nolog:" + bob).empty()) BAD "two targets at once: " + text();
      // roles from reactions and buttons
      type(",reactionrole add " + link + "600000000000000088 " + star + " Member", boss); const std::string react = "\"user_id\":\"" + bob + "\",\"channel_id\":\"" + here + "\",\"message_id\":\"600000000000000088\",\"member\":{\"roles\":[]},\"emoji\":{\"name\":\"" + star + "\"}";
      ev("MESSAGE_REACTION_ADD", react); if (!did("PUT " + member + bob + roles)) BAD ",reactionrole gives nothing: " + text(); ev("MESSAGE_REACTION_REMOVE", react); if (!did("DELETE " + member + bob + roles)) BAD ",reactionrole takes nothing";
      type(",reactionrole add " + link + "600000000000000088 x Mod", boss); if (Under(G, "rx:").size() != 1) BAD "a reaction could give mod rights: " + text();
      press("rr " + rLow, ann, on("5")); if (!did("PUT " + member + ann + roles)) BAD "a role button gives nothing"; press("rr " + rLow, bob, on("5")); if (!did("DELETE " + member + bob + roles)) BAD "a role button takes nothing"; press("rr " + rMod, bob, on("5")); if (did("PUT ")) BAD "a button gave mod rights";
      SetConf(G, "keep:" + bob + ":" + rLow, L"1"); ev("GUILD_MEMBER_ADD", user(bob)); if (!did("PUT " + member + bob + roles)) BAD "a sticky role didn't come back";
      type(",vanity set gg/paint", boss); type(",vanity role add Member", boss); ev("PRESENCE_UPDATE", user(ann) + ",\"status\":\"online\",\"activities\":[{\"type\":4,\"state\":\"join gg/paint now\"}]"); if (!did("PUT " + member + ann + roles)) BAD "no role for the text in a status"; ev("PRESENCE_UPDATE", user(ann) + ",\"status\":\"online\",\"activities\":[]"); if (!did("DELETE " + member + ann + roles)) BAD "the role for a status stayed";
      type(",badge on", boss); type(",badge role add Member", boss); ev("GUILD_MEMBER_UPDATE", user(ann).substr(0, user(ann).size() - 1) + ",\"primary_guild\":{\"identity_enabled\":true,\"identity_guild_id\":\"" + G + "\"}},\"roles\":[]"); if (!did("PUT " + member + ann + roles)) BAD "no role for the server tag: " + text();
      type(",boosterrole setup on", boss); type(",boosterrole create #ff8800 Mine", ann); if (!did("POST /guilds/" + G + "/roles") || conf("br:" + ann).empty()) BAD ",boosterrole: " + text(); chans.erase("rich"); type(",boosterrole create #ff8800 Mine", bob); if (did("POST /guilds/" + G + "/roles")) BAD "a booster role for someone who doesn't boost"; chans["rich"] = {};
      type(",boosts channel <#" + here + ">", boss); type(",settings award add Member", boss); calls.clear(); Seen(b, ParseJson("{\"id\":\"77\",\"type\":8,\"guild_id\":\"" + G + "\",\"channel_id\":\"" + here + "\",\"author\":{\"id\":\"" + bob + "\",\"username\":\"n\"}}")); if (!did("POST /channels/" + here + "/messages") || !did("PUT " + member + bob + roles)) BAD "a boost goes by without a word";
      type(",access fake add <@&" + rLow + "> ban members", mod); if (!conf("fake:" + rLow).empty()) BAD "someone other than the owner gave rights with the bot"; type(",unban 100000000000000099", bob); if (did("DELETE " + bans)) BAD "an unban without the right"; type(",access fake add <@&" + rLow + "> ban members", boss); type(",unban 100000000000000099", bob); if (!did("DELETE " + bans + "100000000000000099")) BAD ",access fake does nothing: " + text(); type(",access fake reset", boss);
      // tickets with a panel, options and a form
      type(",ticket panel create help Need help?", boss); type(",ticket option add help billing Billing", boss); type(",ticket option support help billing Mod", boss); type(",ticket form create app Billing form", boss); type(",ticket form fieldadd app short What's wrong?", boss); type(",ticket option form help billing app", boss); type(",ticket panel send help", boss);
      if (Mem().desks.size() != 1) BAD ",ticket panel send: " + text(); else { const std::string panel = Mem().desks.begin()->first; press("tk open 0", bob, on(panel)); if (!did("tk form 0 " + panel) || !did("What's wrong?") || !Mem().tickets.empty()) BAD "a ticket's form didn't open: " + text();
          inter(5, "{\"custom_id\":\"tk form 0 " + panel + "\",\"components\":[" + box("q1", "My card") + "]}", bob, on(panel)); if (Mem().tickets.size() != 1) BAD "a filled-in form opened no ticket: " + text(); else { const std::string t = Mem().tickets.begin()->first; if (!did("My card") || Mem().tickets[t].user != bob || Mem().tickets[t].mods != std::vector<std::string>{rMod}) BAD "what a ticket says or who answers it";
              inter(2, "{\"name\":\"ticket\",\"options\":[{\"type\":1,\"name\":\"requestclose\",\"options\":[]}]}", mod, "", t); if (!did("tk done") || !did("tk stay")) BAD ",ticket requestclose: " + text(); people["100000000000000014"] = {}; press("tk done", "100000000000000014", on("5"), t); people.erase("100000000000000014"); if (!Mem().tickets.count(t)) BAD "someone else agreed to close a ticket";
              SetConf(G, "tickets.keep", L"1"); press("tk done", bob, on("5"), t); if (!chans.count(t) || conf("tk:" + t + ":shut").empty()) BAD "a ticket that should stay was deleted"; inter(2, "{\"name\":\"ticket\",\"options\":[{\"type\":1,\"name\":\"reopen\"}]}", mod, "", t); if (!conf("tk:" + t + ":shut").empty()) BAD ",ticket reopen: " + text();
              SetConf(G, "tickets.keep", L""); press("tk yes", mod, on("5"), t); if (chans.count(t) || !Mem().tickets.empty()) BAD "a closed ticket stayed"; }
          type(",ticket staff blacklist " + at_bob, boss); inter(5, "{\"custom_id\":\"tk form 0 " + panel + "\",\"components\":[" + box("q1", "x") + "]}", bob, on(panel)); if (!Mem().tickets.empty()) BAD "someone on the blacklist opened a ticket"; }
      // giveaways: who may enter, and a prize nobody claims
      type(",giveaway start <#" + here + "> 1h 1 Nitro", boss); if (Mem().gives.size() != 1) BAD ",giveaway start: " + text(); else { const std::string id = Mem().gives.begin()->first; type(",giveaway edit minlevel " + link + id + " 5", boss); press("ga in", bob, on(id)); if (!Mem().gives[id].in.empty() || text().find("level") == std::string::npos) BAD "a level too low still enters: " + text();
          SetConf(G, "xp:" + bob, L"99999"); press("ga in", bob, on(id)); if (Mem().gives[id].in.size() != 1) BAD "nobody can enter: " + text(); Mem().gives[id].in.push_back(ann); type(",giveaway claimtime 1h", boss); Mem().gives[id].ends = now; calls.clear(); Draw(*b, now); if (!did("gc in " + id)) BAD "a prize without a Claim button";
          const std::string won = conf("claim:" + id).find(bob) != std::string::npos ? bob : ann, lost = won == bob ? ann : bob; press("gc in " + id, lost, on("5")); if (conf("claim:" + id).empty()) BAD "someone else claimed the prize"; MoreTick(*b, now + 3700); if (!Mem().gives.count(id) || Mem().gives[id].in != std::vector<std::string>{lost}) BAD "nobody else is drawn for a prize that wasn't claimed"; calls.clear(); Draw(*b, now + 3700); press("gc in " + id, lost, on("5")); if (!conf("claim:" + id).empty()) BAD "a prize can't be claimed: " + text(); }
      // confessions: the channel never shows who
      type(",confessions on <#" + here + ">", boss); inter(2, "{\"name\":\"confessions\",\"options\":[{\"type\":1,\"name\":\"send\",\"options\":[{\"type\":3,\"name\":\"text\",\"value\":\"I ate it\"}]}]}", bob); { bool shown = false, who = false; for (auto& c : calls) if (c.rfind("POST /channels/", 0) == 0) { shown = shown || c.find("I ate it") != std::string::npos; who = who || c.find(bob) != std::string::npos; } if (!shown || who) BAD "a confession " + std::string(who ? "shows who wrote it" : "didn't come"); }
      type(",confess I drank it", bob); if (!did(gone + here + "/messages/7")) BAD "a typed confession stays with its author's name"; type(",confessions author 1", bob); if (text().find(bob) != std::string::npos) BAD "anyone can see who confessed"; type(",confessions block 1", boss); type(",confess again", bob); if (did("again\"")) BAD "someone who's blocked confessed";
      // counting, streaks, away, words to watch, reminders
      type(",counting on <#" + here + ">", boss); calls.clear(); says(bob, "1"); if (conf("cnt.now") != "1") BAD "counting doesn't count"; says(ann, "2"); says(bob, "7"); if (!conf("cnt.now").empty()) BAD "a wrong number is fine"; type(",counting off", boss);
      SetConf(G, "streaks", L"1"); SetConf(G, "streak:" + bob, L"3 " + std::to_wstring(now / 86400 - 1) + L" 3 0 0"); says(bob, "hi"); if (conf("streak:" + bob).rfind("4 ", 0) != 0) BAD "a streak didn't grow: " + conf("streak:" + bob);
      type(",afk asleep", ann); calls.clear(); says(bob, "hey", ",\"mentions\":[{\"id\":\"" + ann + "\"}]"); if (!did("is away")) BAD "nobody hears that someone is away"; calls.clear(); says(ann, "back"); if (!did("Welcome back") || !conf("afk:" + ann).empty()) BAD "someone stays away";
      type(",highlight add pizza", ann); calls.clear(); says(bob, "pizzas"); if (did("/users/@me/channels")) BAD "a DM for part of a word"; says(bob, "Pizza time"); if (!did("/users/@me/channels") || !did("Pizza time")) BAD "no DM for a word"; 
      type(",remind 1h Drink tea", bob); calls.clear(); MoreTick(*b, now + 100); if (did("Drink tea")) BAD "a reminder was early"; MoreTick(*b, now + 3700); if (!did("Drink tea")) BAD "a reminder didn't come: " + text();
      // who invited whom
      type(",invites on", boss); ev("INVITE_CREATE", "\"code\":\"abc\",\"uses\":0,\"inviter\":{\"id\":\"" + bob + "\"}"); ev("GUILD_MEMBER_ADD", user(ann)); if (conf("inv:" + ann) != bob + " abc ok") BAD "the bot doesn't know who invited someone: " + conf("inv:" + ann); ev("GUILD_MEMBER_REMOVE", user(ann)); if (conf("inv:" + ann) != bob + " abc left") BAD "someone who left still counts";
      // a ban appeal, from the DM to the unban
      type(",appeal on <#" + here + ">", boss); type(",ban " + at_bob + " spam", mod); if (!did("ap ask " + G)) BAD "a ban's DM has no Appeal button"; press("ap ask " + G, bob); if (!did("ap send " + G)) BAD "an appeal's form didn't open"; { const auto ask = Under(G, "apform:"); inter(5, "{\"custom_id\":\"ap send " + G + "\",\"components\":[" + box(("q" + (ask.empty() ? "1" : ask[0].first)).c_str(), "Sorry") + "]}", bob); } if (!did("Sorry") || conf("ap:" + bob).empty()) BAD "an appeal wasn't sent: " + text();
      SetConf(G, "appeal.unban", L"1"); press("ap yes " + bob, bob, on("5")); if (did("DELETE " + bans)) BAD "someone accepted their own appeal"; press("ap yes " + bob, mod, on("5")); if (!did("DELETE " + bans + bob)) BAD "an accepted appeal didn't unban";
      // better links, quotes, own reactions, emptying by itself
      type(",reposter on", boss); calls.clear(); says(bob, "look https://x.com/a/status/12"); if (!did("https://fxtwitter.com/a/status/12")) BAD "a link wasn't posted better"; type(",settings quote on", boss); calls.clear(); says(ann, link + "600000000000000088"); if (!did("hello") || !did("POST /channels/" + here + "/messages")) BAD "a message link isn't quoted";
      type(",reaction noself toggle on", boss); ev("MESSAGE_REACTION_ADD", react + ",\"message_author_id\":\"" + bob + "\""); if (!did("/reactions/")) BAD "a reaction to their own message stayed";
      type(",nuke add 1h <#" + other + ">", boss); calls.clear(); MoreTick(*b, now + 100); if (did(gone + other)) BAD "a channel was emptied early"; MoreTick(*b, now + 3700); if (!did(gone + other) || Under(G, "nuke:").size() != 1) BAD "a channel wasn't emptied, or only once";
      Mem().conf = kept; chans = channels; Mem().tickets.clear(); Mem().desks.clear(); Mem().gives.clear(); Mem().done_gives.clear(); }
    // every part of every command, typed and as a / command, with something sensible for each argument: it has to answer, and to understand what it got
    { std::string all, last_link = "https://discord.com/channels/" + G + "/" + here + "/600000000000000089"; const auto kept = Mem().conf; const auto channels = chans; const auto hubs = Mem().hubs; int ran = 0;
      auto value = [&](const Extra& x, const std::string& sub, const ArgSpec& a) -> std::string {
          static const std::map<std::string, std::string> own = {{"info timediff first", "100000000000000010"}, {"info timediff second", "200000000000000001"}, {"channel slowmode time", "10s"}, {"remind add text", "take a break"}, {"webhook send id", "700000000000000001"}, {"webhook delete id", "700000000000000001"}, {"webhook lock id", "700000000000000001"}, {"webhook unlock id", "700000000000000001"}, {"ticket reply name", "thing"}, {"emoji remove emoji", "<:hi:500000000000000001>"}, {"emoji rename emoji", "<:hi:500000000000000001>"}, {"emoji removemany emojis", "<:hi:500000000000000001> <a:ho:500000000000000002>"}, {"emoji addmany emojis", "<:hi:500000000000000001> <a:ho:500000000000000002>"}, {"emoji big emoji", "<:hi:500000000000000001>"}, {"emoji info message", "https://discord.com/channels/900000000000000000/300000000000000001/600000000000000088"}, {"emoji steal message", "https://discord.com/channels/900000000000000000/300000000000000001/600000000000000088"}, {"webhook edit message", "https://discord.com/channels/900000000000000000/300000000000000001/600000000000000088"}, {"levels xp event times", "2"}, {"levels multiplier add times", "1.5"}, {"giveaway setmax times", "3"}, {"autothread archive time", "1d"}, {"access fake add rights", "ban members"}, {"access fake remove rights", "ban members"}, {"antinuke ban text", "5 ban"}, {"antinuke kick text", "off"}, {"antinuke channel text", "4"}, {"antinuke role text", "on"}, {"antinuke emoji text", "on"}, {"antinuke webhook text", "2 kick"}, {"confessions theme text", "#ff8800"}, {"prefix set prefix", "!"}, {"prefix self prefix", "?"}, {"unban who", "100000000000000099"}, {"ticket automation add what", "24h"}, {"ticket automation add do", "close"}, {"ticket transfer option", "Support"}, {"config feature", "welcome"}, {"invoke set text", "{user} is gone: {reason}"}, {"info invite code", "abc"}, {"custom rename to", "othername"}, {"case proof remove which", "1"}, {"alias removeall command", "ban"}, {"alias add command", "ban"}, {"appeal form remove question", "hello there"}, {"ticket set case number", "1"}, {"filter allow site", "example.com"}, {"levels board title text", "Top"}};
          if (auto it = own.find(U8(x.name) + (sub.empty() ? "" : " " + sub) + " " + a.name); it != own.end()) { if (it->second[0] != '?' || it->second.size() < 2) return it->second; const auto v = Under(G, it->second.substr(1)); return v.empty() ? "<#" + here + ">" : "<#" + v[0].first + ">"; }
          if (!a.picks.empty()) return a.picks[0] == "off" && a.picks.size() == 1 ? "" : a.picks[0]; if (a.type == 6 || a.type == 9) return at_bob; if (a.type == 8) return "<@&" + rLow + ">"; if (a.type == 7) return "<#" + here + ">"; if (a.type == 4) return a.name == "number" && std::string(x.spec).find("Show a case") != std::string::npos ? "1" : "2"; if (a.type == 11) return "";
          static const std::map<std::string, std::string> by = {{"time", "1h"}, {"color", "#ff8800"}, {"second", "#0088ff"}, {"emoji", "\xF0\x9F\x98\x80"}, {"emoji1", "\xF0\x9F\x98\x80"}, {"emoji2", "\xF0\x9F\x98\x83"}, {"emoji3", "\xF0\x9F\x98\x84"}, {"emojis", "\xF0\x9F\x98\x80 \xF0\x9F\x98\x83"}, {"up", "\xF0\x9F\x91\x8D"}, {"down", "\xF0\x9F\x91\x8E"}, {"code", "{embed}$v{title: Hi}$v{description: {user}}"}, {"trigger", "ip"}, {"word", "wordy"}, {"command", "kick"}, {"name", "thing"}, {"to", "other"}, {"date", "24 December"}, {"panel", "help"}, {"option", "billing"}, {"form", "app"}, {"label", "Billing"}, {"look", "blue Get it"}, {"link", ""}, {"answer1", "a"}, {"answer2", "b"}, {"answer3", ""}, {"answer4", ""}, {"answer5", ""}, {"event", "mod"}, {"pattern", "ab+c"}};
          if (a.name == "message") return last_link; auto it = by.find(a.name); return it == by.end() ? "hello there" : it->second; };
      static const char* asks[] = {"soundboard add"};   // wants a sound, not a picture
      for (bool slash : {false, true}) for (auto& x : kMore) {
          const std::map<std::string, std::wstring> had = {{"case:000001", L"{\"what\":\"Warning\",\"user\":\"" + W(bob) + L"\",\"mod\":\"" + W(boss) + L"\",\"why\":\"x\",\"at\":1,\"proof\":[\"a\",\"b\"]}"}, {"case:000002", L"{\"what\":\"Note\",\"user\":\"" + W(bob) + L"\",\"mod\":\"" + W(boss) + L"\",\"why\":\"n\",\"at\":1}"}, {"auto:ip", L"x"}, {"alias:wordy", L"ban"}, {"custom:thing", L"x"}, {"sticky:" + here, L"x"}, {"img:" + here, L"1"}, {"timer:" + here, L"3600 1 x"}, {"nuke:" + here, L"3600 9999999999 x"}, {"pfp:" + here, L"1800 9999999999 cats"}, {"tag:thing", L"{\"by\":\"1\",\"text\":\"x\"}"}, {"embed:thing", L"hi"}, {"react:wordy", L"\U0001F600 "}, {"reactby:wordy", W(bob)}, {"prev:wordy", L"\U0001F600 "}, {"prevby:wordy", W(bob)}, {"reactch:" + here, L"\U0001F600 "},
              {"sug:00002", L"{\"user\":\"" + W(bob) + L"\",\"text\":\"cats\",\"ch\":\"" + W(here) + L"\",\"msg\":\"5\"}"}, {"con:000002", W(bob + " " + here + " 5")}, {"rem:9999999999:" + boss, W(here) + L" tea"}, {"rem:9999999998:" + boss, W(here) + L" milk"}, {"hl:" + boss + ":wordy", L"1"}, {"athread:" + here, L"all"}, {"pub:" + here, L"1"}, {"bait:" + here, L"kick"}, {"trust:" + bob, L"1"}, {"admin:" + bob, L"1"}, {"letin:" + bob, L"1"}, {"xp:" + bob, L"450"}, {"xp:" + boss, L"120"}, {"vxp:" + bob, L"9"}, {"lvl:002", W(rLow)}, {"mile:2", L"1"}, {"mult:" + here, L"2"}, {"streak:" + boss, std::to_wstring(3) + L" " + std::to_wstring(UnixNow() / 86400) + L" 9 4 1 0"}, {"cnt:" + bob, L"5 1"}, {"jar:" + bob, L"3"}, {"bday:" + bob, L"12-24"}, {"inv:" + bob, W(ann) + L" abc ok"}, {"left:" + bob, W(rLow) + L","}, {"names:" + bob, L"5 oldname"}, {"gname:5", L"Old"}, {"lostboost:" + bob, L"5"}, {"keep:" + bob + ":" + rLow, L"1"}, {"temp:" + bob + ":" + rLow, L"9999999999"}, {"nick:" + bob, L"Bobby"}, {"hard:" + bob, L"1"}, {"ban:" + bob, L"9999999999"}, {"arole:" + rLow, L"everyone"}, {"rx:600000000000000089:\xF0\x9F\x98\x80", W(rLow) + L" " + W(here) + L" \U0001F600"}, {"br:" + boss, W(rLow)}, {"brs:" + rLow + ":" + bob, L"1"}, {"award:" + rLow, L"1"}, {"brno:wordy", L"1"}, {"board:\xE2\xAD\x90", L"{\"ch\":\"" + W(here) + L"\",\"need\":3,\"show\":\"\u2b50\"}"}, {"board:\xF0\x9F\x98\x80", L"{\"ch\":\"" + W(here) + L"\",\"need\":3,\"show\":\"\U0001F600\"}"}, {"board:\xF0\x9F\xA4\xA1", L"{\"ch\":\"" + W(here) + L"\",\"need\":3,\"show\":\"\U0001F921\"}"},
              {"paged:600000000000000089", W(here) + L" 1"}, {"page:600000000000000089:001", L"one"}, {"page:600000000000000089:002", L"two"}, {"page:600000000000000089:003", L"three"}, {"off:all:kick", L"1"}, {"only:kick:" + rLow, L"1"}, {"pass:kick:" + bob, L"1"}, {"noev:all:logs", L"1"}, {"nomod:all:clips", L"1"}, {"fake:" + rLow, L"Ban Members"}, {"ignore:" + bob, W(at_bob)}, {"f:links:" + here, L"ban 2"}, {"free:all:" + rLow, L"1"}, {"pts:" + bob, L"4"}, {"regex:ab+c", L"1"}, {"say:warn:dm", L"x"}, {"apform:1", L"hello there"}, {"ap:" + bob, L"5 open 5"}, {"pl:000002", L"{\"who\":\"" + W(bob) + L"\",\"guild\":\"5\",\"name\":\"S\",\"at\":5,\"xp\":10}"}, {"pchan:" + here, L"1"}, {"pman:" + bob, W(at_bob)}, {"prole:2", W(rLow)}, {"gpre:thing", L"x"}, {"tp:help", L"{\"title\":\"T\",\"text\":\"x\",\"cat\":\"5\"}"}, {"to:help:billing", L"{\"label\":\"Billing\",\"roles\":[\"" + W(rMod) + L"\"]}"}, {"tf:app", L"{\"title\":\"A\",\"fields\":[{\"label\":\"q\"},{\"label\":\"r\"}]}"}, {"tkr:thing", L"x"}, {"tka:thing", L"{\"when\":\"open\",\"what\":\"\",\"do\":\"x\"}"}, {"tkh:000001", L"{\"user\":\"" + W(bob) + L"\",\"kind\":\"Support\",\"by\":\"" + W(boss) + L"\",\"open\":1700000000,\"end\":" + std::to_wstring(UnixNow()) + L",\"why\":\"\"}"}, {"tktrain:" + bob, W(at_bob)}, {"tk:" + here + ":shut", std::wstring(L"")}, {"live:text", W(here) + L" 5"}, {"rbtn:600000000000000089", W(here)}, {"rmenu:600000000000000089", W(here)}, {"brole:" + rLow, L"1"}, {"vrole:" + rLow, L"1"}, {"count:300000000000000055", L"members"}, {"watch:" + here, L"1"}, {"staff:" + rLow, L"1"}, {"conno:wordy", L"1"}, {"concat:thing", W(here)}, {"afkm:" + boss, L"someone"}, {"noselfok:" + bob, W(at_bob)}, {"backup:2", L"5 thing"}, {"mute.role", W(rLow)}, {"antinuke", L"1"}};
          for (auto& s : Subs(x)) {
              Mem().conf = kept; chans = channels; chans["rich"] = {}; Mem().hubs = hubs; Mem().hubs[G].channel = here; if (std::wstring(x.name) == L"channel" && s.name.rfind("thread", 0) == 0) chans["thread"] = {}; Mem().conf[G]["case:000001"] = L"{\"what\":\"Warning\",\"user\":\"" + W(bob) + L"\",\"mod\":\"" + W(boss) + L"\",\"why\":\"x\",\"at\":1}"; Mem().conf[G]["levels"] = Mem().conf[G]["streaks"] = Mem().conf[G]["confess"] = Mem().conf[G]["booster"] = Mem().conf[G]["invites"] = L"1"; Mem().conf[G]["confess.channel"] = Mem().conf[G]["suggest.channel"] = Mem().conf[G]["pins.channel"] = W(here);
              { Ticket t; t.guild = G; t.user = bob; t.kind = L"Support"; t.mods = {rMod}; Mem().tickets.clear(); if (std::wstring(x.name) == L"ticket") Mem().tickets[here] = t; Desk k; k.guild = G; k.category = "5"; k.mods = {rMod}; k.kinds = {{L"Support", L""}}; k.channel = here; Mem().desks.clear(); Mem().desks["600000000000000050"] = k; Give v; v.guild = G; v.channel = here; v.host = boss; v.prize = L"x"; v.ends = UnixNow() + 9999; Mem().gives.clear(); Mem().gives["600000000000000089"] = v; Mem().done_gives.clear(); Mem().done_gives["600000000000000089"] = v; Mem().voice[G + " " + boss] = Mem().voice[G + " " + bob] = here; Mem().rooms[here] = {G, boss}; }
              for (auto& h : had) if (!h.second.empty()) Mem().conf[G][h.first] = h.second; WriteAll(BackupFile(G, 2), "{\"at\":5,\"roles\":[],\"channels\":[]}"); if (std::wstring(x.name) == L"ticket" && s.name == "reopen") Mem().conf[G]["tk:" + here + ":shut"] = L"1";
              std::string typed = "," + U8(x.name) + (s.name.empty() ? "" : " " + s.name), opts; const std::string at = U8(x.name) + (s.name.empty() ? "" : " " + s.name);
              const ArgSpec* before = nullptr; for (auto& a : s.args) { const bool other = before && before->type == 9 && !before->must && a.type == 7 && !a.must; before = &a; if (other) continue; const std::string v = value(x, s.name, a); if (v.empty()) continue; typed += (a.bar ? " | " : " ") + v; std::string id = v; if (a.type >= 6 && id.rfind("<", 0) == 0) { id.erase(0, id.find_first_of("0123456789")); id.pop_back(); } opts += (opts.empty() ? "" : ",") + std::string("{\"type\":") + std::to_string(a.type) + ",\"name\":" + Js(a.name) + ",\"value\":" + (a.type == 4 ? id : Js(id)) + "}"; }
              const size_t sp = s.name.find(' '); const std::string leaf = "{\"type\":1,\"name\":" + Js(sp == std::string::npos ? s.name : s.name.substr(sp + 1)) + ",\"options\":[" + opts + "]}";
              const std::string pic = "{\"id\":\"1\",\"url\":\"https://cdn.discordapp.com/attachments/1/2/a.png\",\"filename\":\"a.png\",\"content_type\":\"image/png\",\"size\":99}"; const bool file = std::any_of(s.args.begin(), s.args.end(), [](auto& a) { return a.type == 11; }); const std::string files = file ? ",\"attachments\":[" + pic + "]" : "";
              if (slash) inter(2, "{\"name\":" + Jw(x.name) + (file ? ",\"resolved\":{\"attachments\":{\"1\":" + pic + "}}" : "") + ",\"options\":[" + (s.name.empty() ? opts : sp == std::string::npos ? leaf : "{\"type\":2,\"name\":" + Js(s.name.substr(0, sp)) + ",\"options\":[" + leaf + "]}") + "]}", boss); else type(typed, boss, files);
              ran++; const std::string t = text(); bool sent = !t.empty(); for (auto& c : calls) sent = sent || c.rfind("POST ", 0) == 0 || c.rfind("PATCH ", 0) == 0 || c.rfind("DELETE ", 0) == 0; const bool asked = std::any_of(std::begin(asks), std::end(asks), [&](auto a) { return at == a; });
              all += (slash ? "/" : "") + typed + "\n    " + t.substr(0, 400) + "\n"; if (!sent) BAD (slash ? "/" : "") + typed + " says nothing"; if (const std::string u = U8(Usage(x.name, L",", s.name)); !asked && t.rfind(u.substr(0, u.find('`', 1) + 1), 0) == 0) BAD (slash ? "/" : "") + typed + " wasn't understood: " + t.substr(0, 160); } }
      Mem().conf = kept; chans = channels; Mem().hubs = hubs; Mem().tickets.clear(); Mem().desks.clear(); Mem().gives.clear(); Mem().done_gives.clear(); Mem().rooms.clear(); DeleteFileW(BackupFile(G, 2).c_str()); DeleteFileW(BackupFile(G, 3).c_str()); Log("bot: ran %d parts of commands", ran); if (GetEnvironmentVariableW(L"PAINT_CMDS", nullptr, 0)) { WriteAll(ExeDir() + L"\\ran.txt", all); std::string list; for (auto& x : kMore) for (auto& s : Subs(x)) list += U8(x.name) + "\t" + s.name + "\t" + U8(ArgText(s)) + "\t" + (s.about.empty() ? U8(x.what) : s.about) + "\t" + U8(x.module) + "\t" + (s.right || x.need ? U8(s.right ? RightOf(s.right).name : x.right) : "") + "\n"; WriteAll(ExeDir() + L"\\usage.txt", list); } }
    // and it's all there after a restart
    SetConf(G, "goodbye.text", L"\"a\" \\ \u00e9\n"); const auto was = Mem().conf; Mem().conf.clear(); Mem().loaded = false; { Kept k; } if (Mem().conf[G] != was.at(G)) BAD "settings change when they're saved";
    return fails;
#undef BAD
}
static std::string BotAdminTest() {
    const std::string G = "900000000000000000", boss = "100000000000000010", mod = "100000000000000011", bob = "100000000000000012", ann = "100000000000000013", bot = "100000000000000077",
                      rMod = "200000000000000003", rHigh = "200000000000000005", rLow = "200000000000000001", rTop = "200000000000000009";
    std::map<std::string, std::vector<std::string>> people{{boss, {}}, {mod, {rMod}}, {bob, {rLow}}, {ann, {rHigh}}, {bot, {"200000000000000007"}}};
    std::map<std::string, J> chans; std::vector<std::string> calls; std::string mute = "null", adder = boss; bool no_list = false; int next = 0, refuse = 0; J last, at_once; std::string list = "[{\"type\":0},{\"type\":2}]", there;   // there: the messages in a channel
     std::string bad = BadCommands(ParseJson(Commands()));
    if (!bad.empty()) return "Discord would refuse the / commands: " + bad;
    const std::string first = "300000000000000001";
    chans[first] = ParseJson("{\"guild_id\":\"" + G + "\"}");
    auto b = std::make_shared<Bot>();
    b->app = "1"; b->id = bot; b->owner = boss; b->name = "paint"; b->face = "https://cdn.discordapp.com/avatars/1/a.png";
    Mem().file = TempFile(L".json"); Mem().loaded = true;
    b->fake = [&](const std::string& method, const std::string& path, const std::string& body, std::string* out) {
        const std::string last_part = path.substr(path.rfind('/') + 1), id = "40000000000000000" + std::to_string(++next % 10);
        calls.push_back(method + " " + path + " " + body);
        auto say = [&](const std::string& s) { if (out) *out = s; };
        if (method != "GET" && bad.empty() && (last_part == "callback" || path.find("/messages") != std::string::npos || path.rfind("/webhooks/", 0) == 0)) {
            const J sent = ParseJson(body); const bool answer = last_part == "callback";
            if (bad = BadMessage(answer ? sent["data"] : sent, answer && sent["type"].n == 9); !bad.empty()) bad += " in " + body.substr(0, 600);
        }
        if (last_part == "callback") { J a = ParseJson(body); at_once = a; last = a["data"]; return 204; }
        if (path.rfind("/webhooks/", 0) == 0) { if (method == "DELETE") return 204; last = ParseJson(body); say("{\"id\":\"66\"}"); return 200; }
        if (chans.count("rich")) {   // while every part of every command is tried: a server that has everything
            const std::string hook = "{\"id\":\"700000000000000001\",\"type\":1,\"name\":\"hook\",\"token\":\"tok\",\"channel_id\":\"300000000000000001\",\"guild_id\":\"" + G + "\"}", msg = "{\"id\":\"600000000000000088\",\"author\":{\"id\":\"" + bob + "\",\"username\":\"b\"},\"content\":\"<:hi:500000000000000001> hello\"}";
            auto ends = [&](const char* e) { return path.substr(0, path.find('?')).ends_with(e); };
            if (method == "WEB") { say("\x89PNG\r\n\x1a\n" + path); return 200; }
            if (method == "GET" && ends("/webhooks")) { say("[" + hook + "]"); return 200; } if (method == "POST" && ends("/webhooks")) { say(hook); return 200; }
            if (method == "GET" && ends("/messages/pins")) { say("{\"items\":[{\"message\":" + msg + "}],\"has_more\":false}"); return 200; }
            if (method == "GET" && ends("/messages")) { say("[" + msg + "]"); return 200; }
            if (method == "GET" && ends("/messages/600000000000000088")) { say(msg.substr(0, msg.size() - 1) + ",\"webhook_id\":\"700000000000000001\"}"); return 200; }
            if (method == "GET" && ends("/emojis")) { say("[{\"id\":\"500000000000000001\",\"name\":\"hi\"},{\"id\":\"500000000000000002\",\"name\":\"ho\",\"animated\":true}]"); return 200; }
            if (method == "GET" && ends("/stickers")) { say("[{\"id\":\"500000000000000003\",\"name\":\"thing\",\"format_type\":1}]"); return 200; }
            if (method == "GET" && ends("/soundboard-sounds")) { say("{\"items\":[{\"sound_id\":\"500000000000000004\",\"name\":\"thing\"}]}"); return 200; }
            if (method == "GET" && ends("/invites")) { say("[{\"code\":\"abc\",\"uses\":3,\"inviter\":{\"id\":\"" + bob + "\",\"username\":\"b\"},\"channel\":{\"id\":\"300000000000000001\"}}]"); return 200; }
            if (method == "GET" && path.rfind("/invites/", 0) == 0) { say("{\"code\":\"abc\",\"guild\":{\"id\":\"" + G + "\",\"name\":\"S\"},\"channel\":{\"id\":\"300000000000000001\",\"name\":\"x\"},\"inviter\":{\"id\":\"" + bob + "\",\"username\":\"b\"},\"approximate_member_count\":5}"); return 200; }
            if (method == "GET" && path.find("/bans/") != std::string::npos) { say("{\"reason\":\"spam\"}"); return 200; }
            if (method == "GET" && ends("/bans")) { say("[{\"user\":{\"id\":\"100000000000000099\",\"username\":\"gone\"},\"reason\":\"y\"}]"); return 200; }
            if (method == "GET" && path.rfind("/users/", 0) == 0) { say("{\"id\":\"" + last_part + "\",\"username\":\"b\",\"avatar\":\"aaa\",\"banner\":\"bbb\"}"); return 200; }
            if (method == "GET" && ends("/members")) { say(path.find("after=0") == std::string::npos ? "[]" : "[{\"user\":{\"id\":\"" + bob + "\",\"username\":\"b\"},\"roles\":[\"" + rLow + "\"],\"joined_at\":\"2024-01-01T00:00:00+00:00\",\"premium_since\":\"2024-02-01T00:00:00+00:00\"},{\"user\":{\"id\":\"" + bot + "\",\"username\":\"paint\",\"bot\":true},\"roles\":[],\"joined_at\":\"2024-01-02T00:00:00+00:00\"}]"); return 200; }
            if (method == "GET" && path.find("/members/1") != std::string::npos && people.count(last_part)) { say("{\"user\":{\"id\":\"" + last_part + "\",\"username\":\"b\",\"avatar\":\"aaa\"},\"avatar\":\"gaa\",\"banner\":\"gbb\",\"joined_at\":\"2024-01-01T00:00:00+00:00\",\"premium_since\":\"2024-02-01T00:00:00+00:00\",\"roles\":" + Ids(people[last_part]) + "}"); return 200; }
            if (method == "POST" && (ends("/emojis") || ends("/stickers") || ends("/soundboard-sounds") || ends("/threads"))) { say("{\"id\":\"500000000000000005\"}"); return 201; }
        }
        if (method == "GET" && path == "/guilds/" + G + "/channels") { say(list); return 200; }
        if (method == "GET" && !there.empty() && path.find("/messages?limit=50") != std::string::npos) { say(there); return 200; }
        if (method == "GET" && (path == "/guilds/" + G || path == "/guilds/" + G + "?with_counts=true")) {
            auto role = [](const std::string& i, int pos, unsigned long long can, const char* name, bool managed = false) { return "{\"id\":\"" + i + "\",\"position\":" + std::to_string(pos) + ",\"permissions\":\"" + std::to_string(can) + "\",\"name\":\"" + name + "\",\"managed\":" + (managed ? "true}" : "false}"); };
            say((chans.count("rich") ? "{\"vanity_url_code\":\"paint\",\"banner\":\"bn\",\"splash\":\"sp\",\"premium_tier\":3,\"premium_subscription_count\":9,\"approximate_member_count\":5,\"features\":[\"ROLE_ICONS\",\"BANNER\",\"INVITE_SPLASH\"]," : "{") + ("\"id\":\"" + G) + "\",\"name\":\"S\",\"icon\":\"abc\",\"owner_id\":\"" + boss + "\",\"roles\":[" + role(G, 0, 1024, "@everyone") + "," + role(rLow, 1, 0, "Member") + "," + role(rMod, 3, kBan | kKick | kTimeOut | kRoles, "Mod") + "," + role(rHigh, 5, kAdmin, "High") + "," + role("200000000000000007", 7, kAdmin, "Bot", true) + "," + role(rTop, 9, 0, "Top") + "]}");
            return 200;
        }
        if (method == "GET" && (path.ends_with("/messages?limit=100&before=7") || path.ends_with("/messages?limit=100&before=8"))) { say("[{\"id\":\"3\",\"author\":{\"id\":\"5\",\"bot\":true},\"content\":\"x\"},{\"id\":\"2\",\"author\":{\"id\":\"" + bob + "\"},\"content\":\"see http://x.y\"},{\"id\":\"1\",\"author\":{\"id\":\"" + ann + "\"},\"content\":\"a plain Word\"}]"); return 200; }
        if (method == "GET" && path.ends_with("/auto-moderation/rules")) { say("[{\"id\":\"9\",\"name\":\"paint: links\"},{\"id\":\"8\",\"name\":\"theirs\"}]"); return 200; }
        if (method == "GET" && path.ends_with("/messages/600000000000000089")) { say("{\"id\":\"600000000000000089\",\"author\":{\"id\":\"" + bot + "\",\"username\":\"paint\"},\"content\":\"\",\"embeds\":[{\"title\":\"a\"}],\"components\":[{\"type\":1,\"components\":[{\"type\":2,\"style\":2,\"label\":\"x\",\"custom_id\":\"rr 200000000000000001\"}]},{\"type\":1,\"components\":[{\"type\":3,\"custom_id\":\"rm pick\",\"max_values\":1,\"options\":[{\"label\":\"M\",\"value\":\"200000000000000001\"},{\"label\":\"N\",\"value\":\"200000000000000002\"}]}]}]}"); return 200; }
        if (method == "GET" && path.ends_with("/messages/88")) { say("{\"id\":\"88\",\"content\":\"lol\",\"author\":{\"username\":\"bob\"},\"reactions\":[{\"count\":3,\"emoji\":{\"name\":\"\u2b50\"}}]}"); return 200; }
        if (method == "GET" && path == "/guilds/" + G + "/roles") { say("[{\"id\":\"" + rLow + "\",\"name\":\"Member\"},{\"id\":\"299999999999999999\",\"name\":\"Lost\",\"position\":2,\"permissions\":\"0\"}]"); return 200; }
        if (method == "GET" && path.find("/audit-logs") != std::string::npos) { say("{\"audit_log_entries\":[{\"target_id\":\"" + bot + "\",\"user_id\":\"" + adder + "\"},{\"target_id\":\"" + bot + "\",\"user_id\":\"" + boss + "\"}]}"); return 200; }
        if (method == "GET" && (path.find("/members?") != std::string::npos || path.find("/members/search?") != std::string::npos)) {   // everyone: bob is "Do You Paint", the mod calls themselves "ann"
            if (no_list && path.find("/members?") != std::string::npos) return 403;
            auto one = [](const std::string& i, const char* user, const char* shown, const char* nick) { return "{\"user\":{\"id\":\"" + i + "\",\"username\":\"" + user + "\",\"global_name\":" + shown + "},\"nick\":" + nick + "}"; };
            say("[" + one(bob, "bob.1", "\"Do You Paint\"", "null") + "," + one(ann, "ann", "null", "\"Bobcat\"") + "," + one(mod, "zed", "null", "\"ann\"") + "]"); return 200;
        }
        if (method == "GET" && path.find("/members/") != std::string::npos) { auto it = people.find(last_part); if (it == people.end()) return 404; say("{\"roles\":" + Ids(it->second) + ",\"communication_disabled_until\":" + mute + "}"); return 200; }
        if (refuse && method != "GET" && last_part != "messages") return refuse;
        if (method == "GET" && path.rfind("/channels/", 0) == 0) { auto it = chans.find(last_part); if (it == chans.end()) return 404; say("{\"type\":" + std::string(chans.count("thread") ? "11" : "0") + ",\"id\":\"" + last_part + "\",\"guild_id\":\"" + G + "\",\"parent_id\":\"5\",\"user_limit\":0,\"name\":\"x\",\"permission_overwrites\":" + it->second["raw"].s + (it->second["raw"].s.empty() ? "[]}" : "}")); return 200; }
        if (method == "POST" && last_part == "channels") { J c; J raw; raw.t = J::Str; J o = ParseJson(body); size_t at = body.find("\"permission_overwrites\":"); raw.s = body.substr(at + 24, body.find(']', at) - at - 23); c.t = J::Obj; c.o.push_back({"raw", raw}); chans[id] = c; say("{\"id\":\"" + id + "\"}"); return 201; }
        if (method == "PATCH" && path.rfind("/channels/", 0) == 0 && path.find("/messages/") == std::string::npos) { if (size_t at = body.find("\"permission_overwrites\":"); at != std::string::npos) { J raw; raw.t = J::Str; raw.s = body.substr(at + 24, body.rfind(']') - at - 23); chans[last_part].t = J::Obj; chans[last_part].o = {{"raw", raw}}; } return 200; }
        if (method == "DELETE" && path.rfind("/channels/", 0) == 0 && path.find("/messages/") == std::string::npos) return chans.erase(last_part) ? 200 : 404;
        if (method == "POST" && last_part == "roles") { say("{\"id\":\"200000000000000002\"}"); return 200; }
        if (method == "POST" && last_part == "messages") { last = ParseJson(body); say("{\"id\":\"" + id + "\"}"); return 200; }
        if (method == "PATCH" && path.find("/messages/") != std::string::npos) { last = ParseJson(body); return 200; }
        return 204;
    };
    auto who = [&](const std::string& u) { return "\"member\":{\"roles\":" + Ids(people[u]) + ",\"user\":{\"id\":\"" + u + "\",\"username\":\"name" + u.substr(16) + "\"}}"; };
    std::function<void(const J&, std::string*, std::vector<J>*)> walk = [&](const J& c, std::string* t, std::vector<J>* v) {
        if (t && c["type"].n == 10) *t += (t->empty() ? "" : "\n") + c["content"].s;
        if (v && !c["custom_id"].s.empty()) v->push_back(c);
        for (auto& x : c["components"].a) walk(x, t, v);
    };
    auto text = [&] { if (!last["embeds"].a.empty()) return last["embeds"].a[0]["description"].s; std::string t = last["content"].s; walk(last, &t, nullptr); return t; };
    auto menus = [&] { std::vector<J> v; for (auto& x : last["components"].a) walk(x, nullptr, &v); return v; };   // every button and menu in the last message
    auto did = [&](const std::string& what) { return std::any_of(calls.begin(), calls.end(), [&](auto& c) { return c.find(what) != std::string::npos; }); };
    auto type = [&](const std::string& t, const std::string& u, const std::string& more = "") {
        calls.clear(); last = {}; BotCmd c;
        if (BotParse(W(t), &c)) OnMessage(b, ParseJson("{\"id\":\"7\",\"channel_id\":\"" + first + "\",\"guild_id\":\"" + G + "\"," + who(u) + ",\"author\":{\"id\":\"" + u + "\",\"username\":\"n\"}" + more + "}"), c);
    };
    auto inter = [&](int kind, const std::string& data, const std::string& u, const std::string& message = "", const std::string& channel = "300000000000000001") {
        calls.clear(); last = {}; at_once = {};
        OnInteraction(b, ParseJson("{\"type\":" + std::to_string(kind) + ",\"token\":\"t\",\"id\":\"8\",\"channel_id\":\"" + channel + "\",\"guild_id\":\"" + G + "\"," + who(u) + ",\"data\":" + data + (message.empty() ? "" : ",\"message\":" + message) + "}"));
    };
    auto press = [&](const std::string& id, const std::string& u, const std::string& message = "", const std::string& channel = "300000000000000001") { inter(3, "{\"custom_id\":\"" + id + "\"}", u, message, channel); };
    const std::string at_bob = "<@" + bob + ">", at_ann = "<@" + ann + ">", members = "/guilds/" + G + "/members/";

    // times
    auto time = [](const wchar_t* t, double secs, const wchar_t* rest) { std::wstring s = t; return TakeTime(s) == secs && s == rest; };
    if (!time(L"10m spam", 600, L"spam") || !time(L"1h30m", 5400, L"") || !time(L"2 days x", 172800, L"x") || !time(L"10", 600, L"") || !time(L"1h 30m go", 5400, L"go") || !time(L"spam 5", 0, L"spam 5") || !time(L"10x", -1, L"10x") || !time(L"0m", -1, L"")) return "reads times wrong";
    if (Span(5400) != L"1 hour 30 minutes" || Span(86400) != L"1 day") return "says times wrong: " + U8(Span(5400));

    // who may do what, to whom
    type(",ban " + at_bob, bob); if (did("/bans/") || text().find("Ban Members") == std::string::npos) return "someone without the right could ban: " + text();
    type(",ban " + at_ann + " x", mod); if (did("/bans/") || text().find("above") == std::string::npos) return "a mod could ban someone above them: " + text();
    type(",ban <@" + boss + ">", ann); if (did("/bans/")) return "someone could ban the owner";
    type(",ban <@" + mod + ">", mod); if (did("/bans/")) return "someone could ban themselves";
    type(",ban " + at_bob + " spam *x*", mod); if (!did("PUT /guilds/" + G + "/bans/" + bob) || text() != "Banned " + at_bob + ": spam \\*x\\*") return ",ban: " + text();
    type(",ban 100000000000000099", mod); if (!did("/bans/100000000000000099")) return ",ban with the ID of someone who isn't here";
    type(",ban <@&" + rLow + ">", mod); if (did("/bans/")) return ",ban took a role";
    type(",kick " + at_bob, mod); if (!did("DELETE " + members + bob) || text() != "Kicked " + at_bob + ".") return ",kick: " + text();
    inter(2, "{\"name\":\"kick\",\"options\":[{\"name\":\"reason\",\"type\":3,\"value\":\"why\"},{\"name\":\"user\",\"type\":6,\"value\":\"" + bob + "\"}]}", mod); if (!did("DELETE " + members + bob) || text() != "Kicked " + at_bob + ": why") return "/kick with the reason first: " + text();
    refuse = 403; type(",kick " + at_bob, mod); refuse = 0; if (text().find("client_id=1&") == std::string::npos) return ",kick refused: " + text();

    // time-outs
    type(",time " + at_bob + " 10m spam", mod); if (!did("PATCH " + members + bob + " {\"communication_disabled_until\":\"20") || text() != "Timed out " + at_bob + " for 10 minutes: spam" || !Mem().mutes.empty()) return ",time 10m: " + text();
    type(",time " + at_bob, mod); if (text() != "Timed out " + at_bob + " until a mod removes it." || Mem().mutes.size() != 1 || Mem().mutes[0].end) return ",time without a time: " + text();
    for (const char* bad : {"ten minutes", "10x"}) { inter(2, "{\"name\":\"time\",\"options\":[{\"name\":\"user\",\"type\":6,\"value\":\"" + bob + "\"},{\"name\":\"time\",\"type\":3,\"value\":\"" + bad + "\"}]}", mod); if (did("PATCH " + members)) return "/time took " + std::string(bad); }
    int64_t now = UnixNow(); mute = "\"2030-01-01T00:00:00Z\"";
    calls.clear(); Renew(*b, now); if (did("PATCH")) return "renewed a time-out too early";
    Renew(*b, now + 10 * 86400); if (!did("PATCH " + members + bob) || Mem().mutes[0].until < now + 36 * 86400) return "a time-out without an end wasn't renewed";
    mute = "null"; calls.clear(); Renew(*b, now + 20 * 86400); if (did("PATCH") || !Mem().mutes.empty()) return "a time-out came back after a mod removed it";
    type(",time " + at_bob + " 8w", mod); if (Mem().mutes.size() != 1 || !Mem().mutes[0].end) return ",time 8w isn't renewed";
    type(",time " + at_bob + " off", mod); if (!did("\"communication_disabled_until\":null") || !Mem().mutes.empty()) return ",time off: " + text();

    // roles
    type(",role " + at_bob + " <@&" + rLow + ">", mod); if (!did("PUT " + members + bob + "/roles/" + rLow)) return ",role: " + text();
    type(",role " + at_bob + " member", mod); if (!did("/roles/" + rLow)) return ",role by name: " + text();
    for (auto& r : {rMod, rHigh, rTop, std::string("200000000000000007"), G}) { type(",role <@" + mod + "> <@&" + r + ">", mod); if (did("PUT ")) return "a mod could hand out " + r; }
    type(",role " + at_bob + " <@&" + rTop + ">", boss); if (did("PUT ") || text().find("above the bot") == std::string::npos) return ",role above the bot's: " + text();
    // a typed name instead of a ping: a display name with spaces, a username (before someone's nickname), the start of one. Two that fit: it asks
    for (bool only_search : {false, true}) {
        no_list = only_search;
        for (const char* n : {"do you paint", "@Do You Paint", "bob.1", "do", "bob."}) { type(std::string(",role ") + n + " member", mod); if (!did("PUT " + members + bob + "/roles/" + rLow)) return std::string(",role with the name ") + n + ": " + text(); }
        type(",role ann Member", mod); if (!did("PUT " + members + ann + "/roles/" + rLow)) return ",role took a nickname over a username: " + text();
    }
    no_list = false;
    type(",role bob Member", mod); if (did("PUT ") || text().find("`bob.1`, `ann`") == std::string::npos) return ",role with a name that fits two people: " + text();
    type(",role nobody Member", mod); if (did("PUT ") || text().find("Nobody here") != 0) return ",role with an unknown name: " + text();
    type(",role Member", mod); if (did("PUT ") || text().find("`,role name Member`") != 0) return ",role without a person: " + text();
    type(",ban do you paint being rude", mod); if (!did("PUT /guilds/" + G + "/bans/" + bob) || text() != "Banned " + at_bob + ": being rude") return ",ban with a name: " + text();
    for (const char* n : {"do", "bob", "do you", "ann", "being rude"}) { type(std::string(",ban ") + n, mod); if (did("PUT ")) return std::string(",ban guessed who ") + n + " is"; }   // ann: found, but above the mod
    type(",time do you paint 10m", mod); if (text().find("Timed out " + at_bob + " for 10 minutes") != 0) return ",time with a name: " + text();
    // everyone may, but not a role with mod rights
    type(",role " + at_bob + " Member", bob); if (!did("PUT " + members + bob + "/roles/" + rLow)) return ",role isn't for everyone: " + text();
    for (auto& r : {rMod, rHigh, rTop, std::string("200000000000000007"), G}) { type(",role " + at_bob + " <@&" + r + ">", bob); if (did("PUT ")) return "someone without Manage Roles could hand out " + r; }
    type(",role " + at_bob + " mod", bob); if (did("PUT ") || text().find("mod rights") == std::string::npos) return "someone made themselves a mod: " + text();
    for (const char* n : {"mem", "@member", "MEMBER"}) { type(",role " + at_bob + " " + n, mod); if (!did("/roles/" + rLow)) return ",role by a typed name: " + text(); }
    type(",role " + at_bob + " m", mod); if (did("PUT ") || text().find("**Member**, **Mod**") == std::string::npos) return ",role with a name that fits two: " + text();
    type(",role " + at_bob + " mbr", mod); if (did("PUT ") || text().find("no such role") == std::string::npos) return ",role guessed: " + text();
    type(",autorole", bob); if (last["components"].a.size()) return "someone without the right got the ,autorole menu";
    type(",autorole", mod); if (menus().size() != 1 || menus()[0]["type"].n != 6 || last["components"].a[0]["components"].a[0]["type"].n != 10) return "no menu for ,autorole, or a picture";
    auto set = [&](const std::string& r, const std::string& u) { inter(3, "{\"custom_id\":\"ar set\",\"values\":[\"" + r + "\"]}", u); };
    set(rLow, bob); set(rHigh, mod); if (!Mem().autorole.empty()) return "someone could set a role above theirs for everyone who joins";
    set(rLow, mod); calls.clear(); OnEvent(b, "GUILD_MEMBER_ADD", ParseJson("{\"guild_id\":\"" + G + "\",\"user\":{\"id\":\"55\"}}")); if (!did("PUT " + members + "55/roles/" + rLow)) return "no role for someone who joined";
    press("ar off", mod); calls.clear(); OnEvent(b, "GUILD_MEMBER_ADD", ParseJson("{\"guild_id\":\"" + G + "\",\"user\":{\"id\":\"55\"}}")); if (did("PUT")) return "a role after ,autorole was turned off";

    // a giveaway, from the typed command to the winner
    { Panel t; t.title = L"a *b*_c \\ `d` | >e"; if (TitleOf(ParseJson(PanelMsg(*b, t) + "}")) != t.title) return "a title with special characters changes"; }
    auto field = [](const std::string& id, const std::string& value) { return "{\"type\":18,\"component\":{\"custom_id\":\"" + id + "\"," + value + "}}"; };
    auto choose = [&](const std::string& id, const std::string& values, const std::string& u, const std::string& m) { inter(3, "{\"custom_id\":\"" + id + "\",\"values\":[" + values + "]}", u, m); };
    auto ids = [&] { std::string o; for (auto& x : menus()) o += x["custom_id"].s + (x["disabled"].b ? "-|" : "|"); return o; };
    type(",giveaway x", mod); if (last["components"].a.size() || !Mem().give_drafts.empty()) return "someone without Manage Server could start a giveaway";
    type(",gw", boss); if (ids() != "ga prize|ga menu channel|ga menu role|ga menu host|ga menu dm|ga start-|ga cancel|" || Mem().give_drafts.size() != 1) return "the giveaway panel: " + ids();
    if (text().find("**Ends** 1 day after Start \u00b7 **Winners** 1\n**Channel** <#" + first + "> \u00b7 **Pings** nobody\n**Hosted by** not shown \u00b7 **If you win, DM** not shown") == std::string::npos) return "the giveaway panel doesn't start with this channel, and nobody shown: " + text();
    std::string msg = "{\"id\":\"" + Mem().give_drafts.begin()->first + "\",\"flags\":32768}";
    for (const std::string s : {"channel", "host", "dm", "role"}) {   // each button opens its own menu and shuts it again, and changes nothing
        press("ga menu " + s, boss, msg); if (menus().size() != 8 || menus().back()["custom_id"].s != "ga set " + s || ids().find("ga menu|") == std::string::npos) return "opening a menu in the giveaway panel: " + ids();
        press("ga menu", boss, msg); if (menus().size() != 7 || ids().find("ga menu " + s + "|") == std::string::npos) return "shutting a menu in the giveaway panel: " + ids();
    }
    press("ga menu host", bob, msg); if (at_once["type"].n != 4) return "someone else could open the giveaway's menus";
    press("ga start", boss, msg); if (!Mem().gives.empty()) return "a giveaway without a prize";
    press("ga prize", bob, msg); if (at_once["type"].n == 9) return "someone else could set the prize";
    press("ga prize", boss, msg); if (at_once["type"].n != 9 || last["components"].a.size() != 3) return "no questions for the prize, time and winners";
    auto fill = [&](const std::string& time, const std::string& many) { inter(5, "{\"custom_id\":\"ga text\",\"components\":[" + field("prize", "\"value\":\"100 robux\"") + "," + field("time", "\"value\":" + Js(time)) + "," + field("winners", "\"value\":" + Js(many)) + "]}", boss, msg); };
    fill("soon", "none"); { const GiveDraft& x = Mem().give_drafts.begin()->second; if (x.secs != 86400 || x.winners != 1 || text().find("time doesn't work") == std::string::npos || text().find("1 to 20") == std::string::npos) return "a time and number that can't be read: " + text(); }
    if (GiveTime(L"1d 12h") != 129600 || GiveTime(L"30") != 1800 || GiveTime(L"2 weeks") != 1209600 || GiveTime(L"5s") != 60 || GiveTime(L"9999d") != kLongest || GiveTime(Span(129600)) != 129600 || GiveTime(L"<t:" + std::to_wstring(UnixNow() + 500) + L":R>") < kMoment ||
        GiveTime(L"<t:1700000000:R>") || GiveTime(L"") || GiveTime(L"6h please") || GiveTime(L"-5")) return "reads a giveaway's time wrong";
    fill("1h", "2"); if (at_once["type"].n != 7 || text().find("**Prize** 100 robux") == std::string::npos || ids().find("ga start|") == std::string::npos) return "the prize: " + text();
    choose("ga set role", Js(rTop), bob, msg); if (!Mem().give_drafts.begin()->second.role.empty() || at_once["type"].n != 4) return "someone else could change the giveaway";
    choose("ga set role", Js(rLow), boss, msg); choose("ga set host", Js(boss), boss, msg); choose("ga set dm", Js(ann), boss, msg);
    press("ga menu dm", boss, msg); if (Mem().give_drafts.begin()->second.dm != ann || Mem().give_drafts.begin()->second.role != rLow) return "opening a menu lost what was picked"; choose("ga set dm", "", boss, msg); if (menus().size() != 7) return "the menu stays open after picking";
    { const GiveDraft& x = Mem().give_drafts.begin()->second; if (x.role != rLow || x.secs != 3600 || x.winners != 2 || !x.dm.empty() || x.host != boss || x.prize != L"100 robux" || x.channel != first) return "the menus in the giveaway panel"; }
    press("ga start", bob, msg); if (!Mem().gives.empty()) return "someone else could start the giveaway";
    refuse = 0; press("ga start", boss, msg); if (Mem().gives.size() != 1 || !did("\"roles\":[\"" + rLow + "\"]") || !did("DELETE /webhooks/1/t/messages/@original") || !Mem().give_drafts.empty()) return "the giveaway didn't start: " + text();
    {   // the post: a big prize, when it ends, the winners, who hosts only when picked; the entries only on the button, under the frame
        Give g = Mem().gives.begin()->second; const std::string t = std::to_string(g.ends);
        auto post = [&](const std::wstring* won) { last = ParseJson(GiveMsg(*b, g, won) + "}"); return text(); };
        const std::string top = "# 100 robux\n**Ends:** <t:" + t + ":R> (<t:" + t + ":f>)\n**Winners:** 2";
        if (post(nullptr) != top + "\n**Hosted by:** <@" + boss + ">") return "the giveaway post: " + text();
        g.dm = ann; if (post(nullptr) != top + "\n**Hosted by:** <@" + boss + ">\n**If you win:** DM <@" + ann + ">") return "the giveaway post with who to DM: " + text();
        g.dm = g.host = ""; g.in = {bob, ann}; if (post(nullptr) != top) return "the giveaway post shows who hosts: " + text();
        const J& row = last["components"].a.back(); if (row["type"].n != 1 || row["components"].a[0]["label"].s != "Enter (2)" || row["components"].a[0]["emoji"]["name"].s != "\xF0\x9F\x8E\x89") return "the giveaway's button: " + row["components"].a[0]["label"].s;
        const std::wstring who = L"X"; if (post(&who).find("**Ended:** <t:" + t) == std::string::npos || text().find("**Winners:** X") == std::string::npos || ids() != "ga in-|" || menus()[0]["label"].s != "2 entries") return "a giveaway post that's over: " + text() + ids();
        if (std::string bad = BadMessage(last, false); !bad.empty()) return "a giveaway post that's over: " + bad;
    }
    press("ga start", boss, msg); if (Mem().gives.size() != 1 || text().find("run out") == std::string::npos) return "started twice: " + text();
    type(",giveaway a *big* prize", boss); if (Mem().give_drafts.begin()->second.prize != L"a *big* prize" || ids().find("ga start|") == std::string::npos) return ",giveaway with the prize: " + text();
    press("ga cancel", boss, "{\"id\":\"" + Mem().give_drafts.begin()->first + "\"}"); if (!Mem().give_drafts.empty() || Mem().gives.size() != 1) return "cancelling a giveaway";
    inter(2, "{\"name\":\"giveaway\",\"options\":[{\"name\":\"prize\",\"type\":3,\"value\":\"7\"}]}", boss); if (!Mem().give_drafts.count("66") || Mem().give_drafts["66"].prize != L"7" || at_once["data"]["flags"].n != 64 || ids().empty()) return "/giveaway: " + text();
    Mem().give_drafts.clear();
    const std::string gid = Mem().gives.begin()->first, on = "{\"id\":\"" + gid + "\",\"flags\":32768,\"components\":[{\"type\":10,\"content\":\"@everyone\"}]}";
    press("ga in", bob, on);
    { bool kept = std::any_of(calls.begin(), calls.end(), [](auto& c) { return c.find("/callback") != std::string::npos && c.find("{\"type\":10,\"content\":\"@everyone\"}") != std::string::npos && c.find("\"parse\":[]") != std::string::npos; }); if (!kept) return "entering a giveaway drops its ping line, or pings again"; }
    press("ga in", ann, on); press("ga in", ann, on); if (Mem().gives[gid].in != std::vector<std::string>{bob}) return "entering and leaving a giveaway";
    { std::string kept = ReadAll(Mem().file); Mem().gives.clear(); Mem().loaded = false; Kept k; if (k->gives[gid].in.size() != 1 || k->gives[gid].prize != L"100 robux" || ParseJson(kept).t != J::Obj) return "the giveaway was lost in a restart"; }
    calls.clear(); Draw(*b, now); if (Mem().gives.empty()) return "drawn too early";
    Draw(*b, now + 3700); if (!Mem().gives.empty() || last["content"].s.find("Congratulations " + at_bob + "! You won **100 robux**.") != 0 || last["content"].s.find("DM") != std::string::npos) return "the draw: " + last["content"].s;
    press("ga in", bob, on); if (text() != "This giveaway is over.") return "a giveaway that's over: " + text();

    // tickets
    inter(2, "{\"name\":\"ticketsetup\"}", boss); if (Mem().desk_drafts.empty()) return "/ticketsetup: " + text(); Mem().desk_drafts.clear();
    type(",ticketsetup", mod); if (!Mem().desk_drafts.empty()) return "someone else could set up tickets";
    type(",ts", boss); if (ids() != "tk menu channel|tk menu mods|tk menu kinds|tk write|tk post-|tk cancel|" || Mem().desk_drafts.size() != 1) return "the ticket set-up: " + ids();
    msg = "{\"id\":\"" + Mem().desk_drafts.begin()->first + "\",\"flags\":32768}";
    for (const std::string s : {"channel", "mods", "kinds"}) { press("tk menu " + s, boss, msg); if (menus().size() != 7 || menus().back()["custom_id"].s != "tk set " + s) return "opening a menu in the ticket set-up: " + ids(); }
    if (menus().back()["options"].a.size() != std::size(kDeskKinds) || Mem().desk_drafts.begin()->second.kinds.size() != 2) return "the ticket options";
    press("tk menu", boss, msg); if (menus().size() != 6) return "shutting a menu in the ticket set-up: " + ids();

    choose("tk set kinds", "\"Bug\",\"Support\"", mod, msg); if (Mem().desk_drafts.begin()->second.kinds[0].first != L"Support") return "someone else could change the ticket set-up";
    choose("tk set kinds", "\"Bug\",\"Support\"", boss, msg); if (Mem().desk_drafts.begin()->second.kinds != Kinds{{L"Bug", L"Something doesn't work"}, {L"Support", L"Questions and help"}}) return "the ticket options menu";
    choose("tk set mods", Js(rMod), boss, msg); if (ids().find("tk post|") == std::string::npos) return "the ticket set-up can't be posted: " + ids();
    press("tk write", boss, msg); if (at_once["type"].n != 9 || last["components"].a.size() != 3) return "no pop-up for the ticket texts";
    auto write = [&](const std::string& kinds) { inter(5, "{\"custom_id\":\"tk text\",\"components\":[" + field("title", "\"value\":\"Help\"") + "," + field("text", "\"value\":\"Hi\"") + "," + field("kinds", "\"value\":\"" + kinds + "\"") + "]}", boss, msg); };
    write("a\\nb\\nc\\nd\\ne\\nf"); if (Mem().desk_drafts.begin()->second.kinds.size() != 2 || text().find("Type 1 to 5") == std::string::npos) return "a ticket panel with 6 options";
    write("Support | Questions\\n\\n Report "); if (Mem().desk_drafts.begin()->second.kinds != Kinds{{L"Support", L"Questions"}, {L"Report", L""}}) return "ticket options of their own";
    press("tk post", boss, msg); if (Mem().desks.size() != 1 || !Mem().desk_drafts.empty() || Mem().desks.begin()->second.kinds.size() != 2 || Mem().desks.begin()->second.mods != std::vector<std::string>{rMod}) return "the ticket panel: " + text();
    const std::string panel = "{\"id\":\"" + Mem().desks.begin()->first + "\"}";
    if (std::none_of(calls.begin(), calls.end(), [](auto& c) { return c.find("## Help\\u000aHi\"") != std::string::npos && c.find("\"**Support**\\u000aQuestions\"") != std::string::npos && c.find("\"tk open 1\"") != std::string::npos; })) return "the ticket panel's text";
    press("tk open 0", bob, panel); if (Mem().tickets.size() != 1) return "no ticket: " + text();
    const std::string ticket = Mem().tickets.begin()->first;
    auto ov = ReadOvers(ParseJson("{\"permission_overwrites\":" + chans[ticket]["raw"].s + "}"));
    if (ov.size() != 4 || !(ov[0].deny & kSee) || ov[0].id != G || ov[1].id != bob || ov[2].id != bot || ov[3].id != rMod || !(ov[1].allow & ov[3].allow & kSee)) return "who sees a ticket: " + chans[ticket]["raw"].s;
    press("tk open 0", bob, panel); if (Mem().tickets.size() != 1) return "two tickets for one person";
    const std::string inside = "{\"id\":\"1\",\"flags\":32768,\"components\":[{\"type\":10,\"content\":\"hello mods\"}]}";
    press("tk claim", bob, inside, ticket); if (!Mem().tickets[ticket].by.empty()) return "someone who isn't a mod claimed a ticket";
    press("tk claim", mod, inside, ticket); if (Mem().tickets[ticket].by != mod || text().find("hello mods\n## Support\nQuestions\n") != 0 || text().find("**Claimed by** <@" + mod + ">") == std::string::npos) return "claiming a ticket: " + text();
    people["100000000000000014"] = {}; press("tk close", "100000000000000014", inside, ticket); press("tk yes", "100000000000000014", inside, ticket); if (!chans.count(ticket)) return "someone else closed a ticket";
    press("tk close", bob, inside, ticket); if (!chans.count(ticket) || menus().empty()) return "closed a ticket without asking";
    press("tk yes", bob, inside, ticket); if (chans.count(ticket) || !Mem().tickets.empty()) return "a closed ticket wasn't deleted";

    // reaction roles: picked in a panel, posted, and then a reaction gives the role
    Mem().react_drafts.clear(); auto picked = [&] { return Mem().react_drafts.empty() ? Kinds{} : Mem().react_drafts.begin()->second.kinds; }; const std::wstring one = L"1\uFE0F\u20E3", star = L"\u2b50";
    type(",reactrole setup", bob); if (!Mem().react_drafts.empty()) return "someone without Manage Roles could set up reaction roles";
    for (const char* t : {",reactrolesetup", ",reactionrole setup", ",reactrole"}) { Mem().react_drafts.clear(); type(t, boss); if (ids() != "rs menu channel|rs menu roles|rs write|rs post-|rs cancel|" || Mem().react_drafts.size() != 1) return std::string(t) + ": " + ids() + text(); }
    msg = "{\"id\":\"" + Mem().react_drafts.begin()->first + "\",\"flags\":32768}";
    for (const std::string s : {"channel", "roles"}) { press("rs menu " + s, boss, msg); if (menus().size() != 6 || menus().back()["custom_id"].s != "rs set " + s) return "opening a menu in the reaction role set-up: " + ids(); }
    choose("rs set roles", Js(rLow), bob, msg); if (!picked().empty()) return "someone else could change the reaction role set-up";
    choose("rs set roles", Js(rMod), boss, msg); if (!picked().empty() || text().find("mod rights") == std::string::npos) return "a reaction for a role with mod rights: " + text();
    choose("rs set roles", Js(rTop), boss, msg); if (!picked().empty() || text().find("above the bot") == std::string::npos) return "a reaction for a role above the bot's: " + text();
    choose("rs set roles", Js(rLow), boss, msg); if (picked() != Kinds{{one, W(rLow)}} || ids().find("rs post|") == std::string::npos) return "picking a role for a reaction: " + ids() + text();
    press("rs menu roles", boss, msg); if (picked().size() != 1 || menus().back()["default_values"].a.size() != 1) return "opening the roles menu lost what was picked";
    press("rs write", boss, msg); if (at_once["type"].n != 9 || last["components"].a.size() != 3 || last["components"].a[2]["component"]["value"].s != U8(one) + " Member") return "no pop-up for the reaction role texts";
    auto roles_as = [&](const std::string& t) { inter(5, "{\"custom_id\":\"rs text\",\"components\":[" + field("title", "\"value\":\"Colours\"") + "," + field("text", "\"value\":\"\"") + "," + field("roles", "\"value\":" + Js(t)) + "]}", boss, msg); };
    for (const std::string t : {std::string("Member"), U8(star), U8(star) + " nothing", U8(star) + " Mod", U8(star) + " Member\n" + U8(star) + " Member"}) { roles_as(t); if (picked() != Kinds{{one, W(rLow)}} || text().find("from before are still there") == std::string::npos) return "reaction roles took \"" + t + "\": " + text(); }
    roles_as(U8(star) + " member\n"); if (picked() != Kinds{{star, W(rLow)}} || Mem().react_drafts.begin()->second.title != L"Colours") return "an emoji of their own for a role: " + text();
    choose("rs set roles", Js(rLow), boss, msg); if (picked() != Kinds{{star, W(rLow)}}) return "picking the roles again lost an emoji";
    refuse = 400; press("rs post", boss, msg); refuse = 0; if (!Under(G, "rx:").empty() || !did("DELETE /channels/" + first + "/messages/") || Mem().react_drafts.size() != 1 || text().find("can't use " + U8(star)) == std::string::npos) return "an emoji Discord doesn't take: " + text();
    press("rs post", boss, msg); if (Under(G, "rx:").size() != 1 || !Mem().react_drafts.empty() || !did("/reactions/" + EmojiPath(star) + "/@me") || !did("## Colours") || !did("DELETE /webhooks/1/t/messages/@original")) return "the reaction roles weren't posted: " + text();
    { const std::string at = Under(G, "rx:")[0].first, react = "{\"guild_id\":\"" + G + "\",\"user_id\":\"" + bob + "\",\"channel_id\":\"" + first + "\",\"message_id\":\"" + at.substr(0, at.find(':')) + "\",\"member\":{\"roles\":[]},\"emoji\":{\"name\":\"" + U8(star) + "\"}}";
      calls.clear(); OnEvent(b, "MESSAGE_REACTION_ADD", ParseJson(react)); if (!did("PUT " + members + bob + "/roles/" + rLow)) return "a reaction under the posted panel gives nothing"; calls.clear(); OnEvent(b, "MESSAGE_REACTION_REMOVE", ParseJson(react)); if (!did("DELETE " + members + bob + "/roles/" + rLow)) return "taking it back keeps the role"; SetConf(G, "rx:" + at, L""); }
    type(",reactrole", boss); press("rs cancel", boss, "{\"id\":\"" + Mem().react_drafts.begin()->first + "\"}"); if (!Mem().react_drafts.empty()) return "cancelling reaction roles";

    // people's own voice channels
    type(",vcsetup", mod); if (!Mem().hubs.empty()) return "someone without Manage Channels set up voice channels";
    type(",vcsetup", boss); if (Mem().hubs.size() != 1) return ",vcsetup: " + text(); if (!did("avatars/1/a.png")) return "the voice panel lost its picture";
    const std::string hub = Mem().hubs[G].channel;
    auto voice = [&](const std::string& u, const std::string& ch) { calls.clear(); OnEvent(b, "VOICE_STATE_UPDATE", ParseJson("{\"guild_id\":\"" + G + "\",\"user_id\":\"" + u + "\",\"channel_id\":" + (ch.empty() ? "null" : Js(ch)) + "," + who(u) + "}")); };
    voice(bob, hub); if (Mem().rooms.size() != 1 || !did("name12's channel")) return "no channel for someone who joined";
    const std::string room = Mem().rooms.begin()->first;
    voice(bob, room); voice(ann, room); if (Mem().rooms.size() != 1) return "the channel didn't stay";
    auto state = [&] { return ReadOvers(ParseJson("{\"permission_overwrites\":" + chans[room]["raw"].s + "}")); };
    auto shut = [&](unsigned long long bit) { auto v = state(); return (OverFor(v, G, 0).deny & bit) != 0 && !(OverFor(v, bob, 1).deny & bit) && (OverFor(v, bot, 1).allow & bit); };
    press("vc lock", ann); if (shut(kConnect)) return "someone else could lock the channel";
    press("vc lock", bob); if (!shut(kConnect) || shut(kSee)) return "locking: " + text();
    type(",vc hide", bob); if (!shut(kSee)) return ",vc hide: " + text();
    inter(2, "{\"name\":\"vc\",\"options\":[{\"type\":1,\"name\":\"permit\",\"options\":[{\"name\":\"user\",\"type\":6,\"value\":\"" + mod + "\"}]}]}", bob); { auto v = state(); if ((OverFor(v, mod, 1).allow & (kSee | kConnect)) != (kSee | kConnect)) return "/vc permit: " + text(); }
    press("vc unlock", bob); press("vc reveal", bob); { auto v = state(); if (OverFor(v, G, 0).deny) return "unlocking: " + text(); }
    inter(2, "{\"name\":\"vc\",\"options\":[{\"type\":1,\"name\":\"limit\",\"options\":[{\"name\":\"people\",\"type\":4,\"value\":5}]}]}", bob); if (!did("{\"user_limit\":5}")) return "/vc limit 5: " + text();
    type(",vc rename my place", bob); if (!did("{\"name\":\"my place\"}")) return ",vc rename: " + text();
    press("vc claim", ann); if (Mem().rooms[room].owner != bob) return "claimed while the owner was there";
    voice(bob, ""); press("vc claim", ann); if (Mem().rooms[room].owner != ann || !chans.count(room)) return "claiming: " + text();
    voice(bob, room); type(",vc transfer " + at_bob, ann); if (Mem().rooms[room].owner != bob) return ",vc transfer: " + text();
    type(",vc permit ann", bob); if (text().find(at_ann + " can join now.") != 0) return ",vc permit with a name: " + text();
    voice(bob, ""); voice(ann, ""); if (chans.count(room) || !Mem().rooms.empty()) return "an empty channel stayed";

    // typed ,vc commands and their answers go again, and so does anything else in the panel's channel
    const std::string inter_ch = Mem().hubs[G].panel, gone = "DELETE /channels/" + first + "/messages/";
    if (inter_ch.empty() || inter_ch == hub) return "the panel's channel wasn't kept";
    type(",vc info", bob); if (!did(gone + "7 ") || std::count_if(calls.begin(), calls.end(), [&](auto& c) { return c.find(gone) == 0; }) != 2) return "a typed ,vc or its answer stayed";
    type(",vc nonsense", bob); if (!did(gone + "7 ")) return "a wrong ,vc stayed";
    auto at_panel = [&](const char* t, const std::string& u) { calls.clear(); BotCmd c; if (!BotParse(W(t), &c)) c = {}; const J d = ParseJson("{\"id\":\"7\",\"channel_id\":\"" + inter_ch + "\",\"guild_id\":\"" + G + "\"," + who(u) + ",\"author\":{\"id\":\"" + u + "\"}}"); if (!AtPanel(d)) return false; OnMessage(b, d, c); return did("DELETE /channels/" + inter_ch + "/messages/7 "); };
    if (!at_panel("hello", bob) || !at_panel(",cmds", bob) || did("POST ")) return "other messages stay in the panel's channel";
    if (at_panel("hello", boss)) return "deleted a message of someone who may delete messages";
    if (!at_panel(",vc info", boss)) return "a ,vc in the panel's channel stayed";
    // a panel from an older version: found, changed, and its channel opened for typing
    for (const char* was : {"\"embeds\":[{\"title\":\"Your voice channel\"}]", "\"flags\":32768,\"components\":[{\"type\":17,\"components\":[{\"type\":10,\"content\":\"## Your voice channel\\nJoin\"}]}]"}) {
        Mem().hubs[G].panel.clear();
        list = "[{\"id\":\"31\",\"type\":0,\"parent_id\":\"other\"},{\"id\":\"32\",\"type\":0,\"parent_id\":\"" + Mem().hubs[G].category + "\",\"permission_overwrites\":[{\"id\":\"" + G + "\",\"type\":0,\"allow\":\"0\",\"deny\":\"2112\"}]}]";
        there = "[{\"id\":\"41\",\"author\":{\"id\":\"" + bob + "\"}," + was + "},{\"id\":\"42\",\"author\":{\"id\":\"" + bot + "\"}," + was + "}]";
        calls.clear(); OnEvent(b, "GUILD_CREATE", ParseJson("{\"id\":\"" + G + "\",\"owner_id\":\"" + boss + "\"}"));
        if (Mem().hubs[G].panel != "32" || !did("PATCH /channels/32/messages/42 ") || did("/messages/41") || !did("PATCH /channels/32 {\"permission_overwrites\":[{\"id\":\"" + G + "\",\"type\":0,\"allow\":\"0\",\"deny\":\"64\"}]}")) return "an older voice panel wasn't brought up to date";
    }
    calls.clear(); OnEvent(b, "GUILD_CREATE", ParseJson("{\"id\":\"" + G + "\",\"owner_id\":\"" + boss + "\"}")); if (did("/messages/42")) return "changes the voice panel on every connection";
    { Mem().hubs[G].channel = first; type(",vcsetup", boss); if (!did("/messages/42") || text().find("<#32> is up to date") == std::string::npos) return ",vcsetup again: " + text(); }
    list = "[{\"type\":0},{\"type\":2}]"; there.clear();

    // a message as the bot
    type(",botmsg hello <@&1> @everyone", mod); if (did("\"content\"")) return "someone without Manage Server could speak as the bot";
    type(",botmsg trainings\nsoon", boss); if (last["content"].s != "trainings\nsoon" || !did("DELETE /channels/" + first + "/messages/7")) return ",botmsg: " + last["content"].s;
    type(",botmsg embed **Rules**\nbe kind", boss); if (!last["content"].s.empty() || text() != "**Rules**\nbe kind" || last["embeds"].a[0]["title"].t != J::Null) return ",botmsg embed: " + text();
    type(",botmsg embedded", boss); if (last["content"].s != "embedded") return ",botmsg took a word that starts with embed for the option";
    inter(2, "{\"name\":\"botmsg\",\"options\":[{\"name\":\"message\",\"type\":3,\"value\":\"hey\"},{\"name\":\"embed\",\"type\":5,\"value\":true}]}", boss); if (!did("\"embeds\":[{\"description\":\"hey\"}]") || did("\"content\":\"hey\"")) return "/botmsg with embed";
    inter(2, "{\"name\":\"botmsg\",\"options\":[{\"name\":\"message\",\"type\":3,\"value\":\"hey\"}]}", boss); if (!did("\"content\":\"hey\"")) return "/botmsg without embed";
    type(",botmsg hi @everyone <@&1>", boss); if (last["content"].s != "hi @everyone <@&1>" || !did("\"allowed_mentions\":{\"parse\":[]}")) return ",botmsg pings a second time";   // the typed message already did
    inter(2, "{\"name\":\"botmsg\",\"options\":[{\"name\":\"message\",\"type\":3,\"value\":\"hi @everyone\"}]}", boss); if (!did("\"parse\":[\"users\",\"roles\",\"everyone\"]")) return "/botmsg doesn't ping everyone";

    // ,purge: whoever may delete messages there
    for (auto& u : {bob, mod}) { type(",purge 3", u); if (did("limit=") || text().find("Manage Messages") == std::string::npos) return "someone who may not delete messages could ,purge: " + text(); }
    for (auto& u : {ann, boss}) { type(",purge 3", u); if (!did("limit=")) return "someone who may delete messages couldn't ,purge: " + text(); }

    // the whole channel at once
    const std::string full = "300000000000000002"; chans[full] = ParseJson("{\"guild_id\":\"" + G + "\"}");
    for (const char* k : {"pg ask", "pg yes"}) { press(k, mod, "{\"id\":\"1\"}", full); if (!chans.count(full) || text().find("Manage Channels") == std::string::npos) return "someone without the right could empty a channel: " + text(); }
    press("pg ask", boss, "{\"id\":\"1\"}", full); if (!chans.count(full) || ids() != "pg yes|" || last["flags"].n != 64) return "emptied a channel without asking: " + text();
    Mem().tickets[full] = {}; press("pg yes", boss, "{\"id\":\"1\"}", full); Mem().tickets.erase(full); if (!chans.count(full)) return "emptied a ticket";
    press("pg yes", boss, "{\"id\":\"1\"}", full); if (chans.count(full) || !did("POST /guilds/" + G + "/channels {\"name\":\"x\"") || text().find("Emptied by") != 0) return "emptying a channel: " + text();

    // a command that isn't there: said once, and gone again. Not when another bot answers
    calls.clear(); last = {}; OnMessage(b, ParseJson("{\"id\":\"7\",\"channel_id\":\"" + first + "\",\"guild_id\":\"" + G + "\",\"author\":{\"id\":\"" + bob + "\"}}"), {L"", L"kik"});
    if (text().find("There's no `,kik`. Did you mean `,kick`?") != 0 || !did("DELETE /channels/" + first + "/messages/") || did("DELETE " + members)) return "an unknown command: " + text();

    // the bot's own role gets its name
    calls.clear(); OnEvent(b, "GUILD_CREATE", ParseJson("{\"id\":\"1\",\"owner_id\":\"" + boss + "\",\"roles\":[{\"id\":\"2\",\"name\":\"old\",\"tags\":{\"bot_id\":\"" + bot + "\"}},{\"id\":\"3\",\"name\":\"old\"}]}"));
    if (!did("PATCH /guilds/1/roles/2 {\"name\":\"paint\"}") || did("/roles/3")) return "the bot's role";

    // the list of commands
    for (auto& m : kModules) for (bool slash : {false, true}) if (bad.empty()) bad = BadMessage(ParseJson(CmdsPanel(*b, true, slash, m.name) + "}"), false);
    type(",cmds", bob); if (text().find("## paint help\n") != 0 || menus().size() != 1 || last["components"].a[0]["accent_color"].n != 16777215) return ",cmds: " + text();
    { std::string o; const J menu = menus()[0]; for (auto& x : menu["options"].a) o += x["value"].s + "|"; if (o != "Home|Clips|Server|Moderation|Roles|Setup|Protection|Community|Other|") return "the menu under ,cmds: " + o; }
    type(",cmds ,ban", bob); if (text().find("## ,ban\n`,ban @someone reason`") != 0 || text().find("Ban Members") == std::string::npos) return ",cmds ban: " + text();
    type(",cmds ping", bob); if (text().find("@someone") != std::string::npos) return "others see how ,ping works: " + text();
    type(",cmds nothing", bob); if (text().find("There's no") != 0) return ",cmds nothing: " + text();
    inter(3, "{\"custom_id\":\"cmds typed\",\"values\":[\"Server\"]}", bob, "{\"id\":\"1\",\"flags\":32768}"); if (at_once["type"].n != 7 || text().find("## Server\n`,ban @someone reason`") != 0) return "the menu under ,cmds: " + text();

    // ,song without a name: what Discord shows them playing on Spotify, or the Spotify app's window
    OnEvent(b, "PRESENCE_UPDATE", ParseJson(R"({"user":{"id":")" + bob + R"("},"activities":[{"name":"Custom Status","type":4,"state":"hi"},{"name":"Spotify","type":2,"details":"Song - Remastered","state":"A; B","sync_id":"4uLU6hMCjMI75M1A2tKUQC","assets":{"large_text":"Album","large_image":"spotify:ab67616d0000b273"}}]})"));
    { Song s = Playing(*b, bob); if (s.title != L"Song - Remastered" || s.artist != L"A; B" || s.album != L"Album" || s.id != "4uLU6hMCjMI75M1A2tKUQC") return "what someone plays on Spotify"; }
    OnEvent(b, "PRESENCE_UPDATE", ParseJson("{\"user\":{\"id\":\"" + bob + "\"},\"activities\":[]}"));
    if (!Playing(*b, bob).title.empty() || Msg(Music(*b, bob, L"").e).find("anything playing") == std::string::npos) return "a song that was stopped";
    if (SongOf(ParseJson(R"([{"name":"Spotify","type":2,"details":"x","sync_id":"a/../b","assets":{"large_image":"spotify:x?y"}}])")).id.size() || SongTitle(L"Daft Punk - One More Time").title != L"One More Time" || SongTitle(L"Spotify Premium").title.size()) return "reads a Spotify song wrong";

    {   // ,group and ,upload, from what Roblox answers
        const auto was = b->fake; int code = 200; std::string items, state = "Completed", asked;
        b->fake = [&](const std::string&, const std::string& path, const std::string&, std::string* out) {
            if (!out) return 404;   // the picture itself: not here
            asked = path.find("thumbnails") != std::string::npos ? path : asked;
            *out = path.find("thumbnails") != std::string::npos ? "{\"data\":[{\"state\":\"" + state + "\",\"imageUrl\":\"https://tr.rbxcdn.com/x\"}]}" : path.find("catalog.") != std::string::npos ? "{\"data\":[" + items + "]}" :
                   R"({"name":"do you paint","description":"paint\r\n\r\n\r\n//","memberCount":8,"owner":{"userId":1031857960,"username":"a_b","displayName":"C"}})";
            return code;
        };
        auto say = [&](const wchar_t* typed) { BotCmd c; return BotParse(typed, &c) ? Do(*b, bob, c, false) : Reply{}; };
        auto item = [](const char* name, const char* id, const char* at, const char* more) { return std::string("{\"name\":\"") + name + "\",\"id\":" + id + ",\"itemType\":\"Asset\",\"itemCreatedUtc\":\"" + at + "\"" + more + "}"; };
        std::string no;
        Reply r = say(L",group");
        if (Bare(*b, r).e.plain != L"**do you paint**\npaint\n//\n\n[Open group](https://www.roblox.com/communities/464990628) \u00b7 8 members \u00b7 By [C (@a\\_b)](https://www.roblox.com/users/1031857960/profile)\n**Discord:** https://discord.gg/emFesHSseD\n-# Roblox" || r.e.image != L"https://tr.rbxcdn.com/x" || r.priv) no = ",group: " + U8(Bare(*b, r).e.plain);
        items = item("old", "5", "2026-12-26T01:00:00.5Z", ",\"price\":9") + "," + item("<3", "70928120203287", "2026-12-27T20:25:26.017Z", ",\"description\":\"lol\",\"price\":7,\"taxonomy\":[{\"taxonomyName\":\"Classic Shirts\"}]") + "," + item("older", "6", "2026-12-25T01:00:00Z", "");
        r = say(L",upload");
        if (Bare(*b, r).e.plain != L"**<3**\nlol\n\n[Open item](https://www.roblox.com/catalog/70928120203287) \u00b7 Classic Shirts \u00b7 7 Robux \u00b7 Uploaded <t:1798403126:R>\n-# Roblox" || r.e.image != L"https://tr.rbxcdn.com/x" || asked.find("assets?assetIds=70928120203287&") == std::string::npos) no = ",upload: " + U8(Bare(*b, r).e.plain);
        items = item("x", "5", "", ",\"price\":0"); state = "Pending"; r = say(L",upload"); if (r.e.desc != L"[Open item](https://www.roblox.com/catalog/5) \u00b7 Free" || !r.e.image.empty()) no = "a free item without a picture yet: " + U8(r.e.desc);
        items = item("x", "5", "", ""); if (say(L",upload").e.desc.find(L"Not for sale") == std::wstring::npos) no = "an item that isn't for sale";
        items.clear(); if (say(L",upload").e.desc.find(L"nothing in the group's store") == std::wstring::npos) no = "an empty store";
        code = 429; for (auto c : {L",group", L",upload"}) if (say(c).e.desc.find(L"it answered 429") == std::wstring::npos) no = U8(c) + " when Roblox refuses";
        b->fake = was; if (!no.empty()) return no;
    }

    // changes to its own profile: each once, what is refused stays
    { const std::wstring f = TempFile(L".txt"); WriteAll(f, "/users/@me {\"username\":\"paint\"}\r\n/guilds/1 {\"name\":\"x\"}\n/applications/@me {\"description\":\"\"}\n/users/@me {\"banner\":null}\n"); calls.clear();
      Profile(*b, f); const std::string left = ReadAll(f); DeleteFileW(f.c_str());
      if (calls.size() != 3 || calls[2] != "PATCH /users/@me {\"banner\":null}" || calls[0] != "PATCH /users/@me {\"username\":\"paint\"}" + std::string(calls[0].back() == '\r' ? "\r" : "") || left.find("/users/@me") != 0 || left.find("description") == std::string::npos || left.find("guilds") != std::string::npos) return "the profile file: " + left; }
    type(",botmsg x", boss, ",\"attachments\":[{\"content_type\":\"image/png\",\"size\":5,\"url\":\"https://example.com/x.png\"}]"); if (did("\"content\"")) return ",botmsg opened a file from elsewhere";
    type(",serverstats", bob);
    const std::string stats = last["content"].s;
    if (stats.find("**S**\n**Owner:** <@") != 0 || stats.find("\n**Channels:** 2 in all \u00b7 1 text \u00b7 1 voice\n**Roles:** 5\n") == std::string::npos || !last["embeds"].a.empty() || last["flags"].n != 4) return ",serverstats: " + stats;
    if (stats.find(":** \n") != std::string::npos) return ",serverstats: a line says nothing: " + stats;

    // which servers it stays in
    auto join = [&](const char* id, const std::string& owner) { calls.clear(); OnEvent(b, "GUILD_CREATE", ParseJson("{\"id\":\"" + std::string(id) + "\",\"owner_id\":\"" + owner + "\"}")); return did("DELETE /users/@me/guilds/" + std::string(id)); };
    Mem().known = false; Mem().guilds.clear();
    OnEvent(b, "READY", ParseJson("{\"guilds\":[{\"id\":\"1\"}]}"));
    adder = bob;
    if (join("1", bob)) return "left a server it was already in";
    if (!join("2", bob) || Mem().guilds.count("2")) return "stayed in a server someone else added it to";
    if (join("3", boss) || !Mem().guilds.count("3")) return "left the user's own server";
    adder = boss; if (join("4", bob)) return "left a server the user added it to";
    b->owner.clear(); if (join("5", bob)) return "left a server before it knew who the user is";
    b->owner = boss; adder = bob;
    {   // ,whitelist: by ID or invite; only the user's; off the list = it leaves
        const std::string away = "900000000000000055", here = "900000000000000056"; const auto was = b->fake; std::string pub = "true"; Mem().guilds.insert(here);
        b->fake = [&](const std::string& m, const std::string& path, const std::string& body, std::string* out) {
            if (path.rfind("/users/@me/guilds?", 0) == 0) { calls.push_back(m + " " + path); *out = "[{\"id\":\"" + here + "\",\"name\":\"Our *place*\"}]"; return 200; }
            if (path.rfind("/invites/", 0) == 0) { calls.push_back(m + " " + path); *out = path == "/invites/abC-1" ? "{\"guild\":{\"id\":\"" + away + "\",\"name\":\"Far\"}}" : "{}"; return path == "/invites/abC-1" ? 200 : 404; }
            if (path == "/applications/@me" && m == "GET") { *out = "{\"bot_public\":" + pub + "}"; return 200; }
            return was(m, path, body, out);
        };
        std::string no; auto listed = [&](const std::string& id) { return Mem().guilds.count(id) != 0; };
        type(",whitelist add " + away, bob); if (listed(away) || !calls.empty()) no = "someone else could whitelist a server";
        type(",whitelist add " + away, boss); if (!listed(away) || text().find("`" + away + "` is whitelisted") != 0 || text().find("&guild_id=" + away + ")") == std::string::npos || text().find("Public Bot") != std::string::npos) no = ",whitelist add: " + text();
        if (join(away.c_str(), bob) || !listed(away)) no = "left a whitelisted server someone else added it to";
        OnEvent(b, "GUILD_DELETE", ParseJson("{\"id\":\"" + away + "\"}")); if (!listed(away)) no = "forgot a whitelisted server when it was removed there";
        type(",wl remove https://discord.gg/abC-1", boss); if (listed(away) || did("DELETE /users/@me/guilds/") || text() != "**Far** isn't whitelisted any more.") no = ",wl remove with an invite: " + text();
        if (!join(away.c_str(), bob)) no = "stayed in a server that isn't whitelisted any more";
        pub = "false"; type(",whitelist https://discord.com/invite/abC-1?event=1", boss); if (!listed(away) || text().find("**Far** is whitelisted") != 0 || text().find("Only you can add it for now") == std::string::npos) no = ",whitelist with an invite: " + text();
        type(",whitelist", boss); if (text().find("**Our \\*place\\*** `" + here + "`") == std::string::npos || text().find("`" + away + "` (the bot isn't in it)") == std::string::npos) no = ",whitelist: " + text();
        type(",whitelist remove " + here, boss); if (listed(here) || !did("DELETE /users/@me/guilds/" + here) || text().find("so the bot leaves it now") == std::string::npos) no = ",whitelist remove: " + text();
        for (const char* bad : {",whitelist add hello", ",whitelist add https://example.com/abC-1", ",whitelist add https://discord.gg/no", ",whitelist add https://discord.gg/a%2F..", ",whitelist remove"}) { const auto before = Mem().guilds; type(bad, boss); if (Mem().guilds != before || did("DELETE")) no = std::string("took ") + bad; }
        auto slash = [&](const std::string& part, const std::string& value, const std::string& who) { inter(2, "{\"name\":\"whitelist\",\"options\":[{\"type\":1,\"name\":\"" + part + "\",\"options\":[" + (value.empty() ? "" : "{\"type\":3,\"name\":\"server\",\"value\":\"" + value + "\"}") + "]}]}", who); };   // only its user sees the answer
        Mem().guilds.erase(away); Mem().guilds.insert(here); for (const auto& who : {bob, mod, ann}) for (const char* part : {"add", "remove", "list"}) { slash(part, part[0] == 'l' ? "" : part[0] == 'a' ? away : here, who); if (listed(away) || !listed(here) || did("DELETE") || text().find("Only the bot's owner") == std::string::npos || text().find(here) != std::string::npos) no = std::string("someone else could use /whitelist ") + part + ": " + text(); }
        slash("add", away, boss); if (!listed(away) || text().find("is whitelisted") == std::string::npos || at_once["data"]["flags"].n != 64) no = "/whitelist add: " + text();
        slash("list", "", boss); if (text().find("`" + here + "`") == std::string::npos || at_once["data"]["flags"].n != 64) no = "/whitelist list: " + text();
        slash("remove", "https://discord.gg/abC-1", boss); if (listed(away) || text() != "**Far** isn't whitelisted any more.") no = "/whitelist remove: " + text();
        b->fake = was; if (!no.empty()) return no;
    }
    if (std::string no = ManageTest(b, calls, chans, people, type, press, inter, did, text); !no.empty()) { DeleteFileW(Mem().file.c_str()); return no; }
    DeleteFileW(Mem().file.c_str());
    return bad.empty() ? "" : "Discord would refuse: " + bad;
}

// ,purge, ,remove, ,ping and what ,gif picks, against a pretend Discord that keeps count. "" = all as it should be, else what went wrong.
std::string BotServerTest() {
    auto id = [](double days_ago, int n) { return std::to_string(((unsigned long long)((4000 - days_ago) * 86400000.0) << 22) + n); };
    const std::string cmd = id(0, 1);
    std::vector<std::string> msgs, chans, roles;   // msgs: newest first
    std::string said, owner_id = "me", perms = "268435472";
    std::string told; int bulk = 0, single = 0, posted = 0, answer = 0; bool made = false, hidden = false;
    J sent, at_once, asked;   // the last message, what a / command or button answers right away, the message after that only the user sees
    std::vector<std::string> pings;
    std::string file; bool painting = false; int painted = 0;   // "paint is painting" is still there; how often it was
    bool waiting = false; int extra = 0;   // "thinking..." is still there; messages added to one answer
    J passed; bool taken = false;   // what went to someone's own PC, and whether it answered
    auto b = std::make_shared<Bot>();
    auto drop = [](std::vector<std::string>& v, const std::string& x) { auto it = std::find(v.begin(), v.end(), x); if (it == v.end()) return false; v.erase(it); return true; };
    b->fake = [&](const std::string& method, const std::string& path, const std::string& body, std::string* out) {
        std::string last = path.substr(path.rfind('/') + 1), o = "[";
        if (method == "WEB" && path.rfind("https://ntfy.sh/", 0) == 0) { passed = ParseJson(body); return 200; }
        if (method == "GET" && last == "@original") { *out = taken ? "{\"content\":\"their PC\"}" : "{}"; return 200; }
        if (body.rfind(std::string("--") + kBoundary, 0) == 0) { file = method + body; painting = painting && method != "PATCH"; return 200; }   // a clip
        if (body.find(kPainting) != std::string::npos) { painted++; painting = true; if (last == "messages") { *out = "{\"id\":\"9\"}"; return 200; } }
        else if (method == "PATCH" && painting) painting = body.find("\"content\":null") == std::string::npos && body.rfind("{\"content\"", 0) != 0;   // the answer took its place
        if (method == "DELETE" && last == "9") { painting = said.empty(); return 204; }   // only once the answer is there
        if (method == "POST" && path == "/webhooks/" + b->app + "/t") {
            if (body.find("\"content\"") == std::string::npos) { asked = ParseJson(body); return 200; }
            if (waiting) { waiting = false; return 200; }   // it took the place of "thinking...": nobody else sees it
            if (++extra > 5) return 400;
            pings.push_back(body); return 200;
        }
        if (last == "callback") { J a = ParseJson(body); at_once = a["data"]; waiting = a["type"].n == 5; extra = 0; hidden = (int)a["data"]["flags"].n & 64; answer = (int)a["type"].n; return 204; }
        auto words = [&] { return sent["embeds"].a.empty() ? sent["content"].s : sent["embeds"].a[0]["description"].s; };
        if (method == "PATCH") { waiting = false; sent = ParseJson(body); said = words(); return 200; }
        if (method == "POST" && last == "messages") posted++;
        auto item = [&](const std::string& s) { o += (o.size() > 1 ? "," : "") + s; };
        if (method == "GET" && path.rfind("/channels/", 0) == 0) {
            size_t max = atoi(path.c_str() + path.find("limit=") + 6), n = 0; std::string before = path.substr(path.find("before=") + 7);
            for (auto& m : msgs) if (strtoull(m.c_str(), nullptr, 10) < strtoull(before.c_str(), nullptr, 10) && n++ < max) item("{\"id\":\"" + m + "\"}");
            *out = o + "]"; return 200;
        }
        if (last == "bulk-delete") {
            J ids = ParseJson(body)["messages"];
            if (ids.a.size() < 2 || ids.a.size() > 100) return 400;
            for (auto& x : ids.a) if (!BotBulkOk(x.s, cmd)) return 400;
            for (auto& x : ids.a) drop(msgs, x.s);
            bulk++; return 204;
        }
        if (method == "POST" && last == "messages" && body.find("\"content\"") != std::string::npos && body.find("\"embeds\"") == std::string::npos) { sent = ParseJson(body); pings.push_back(body); return pings.size() > 40 ? 403 : 200; }
        if (method == "POST" && last == "messages") { sent = ParseJson(body); said = words(); told += said + (sent["components"].a.empty() ? "|" : "|" + sent["components"].a[0]["components"].a[0]["custom_id"].s + "|"); if (out) *out = "{\"id\":\"5\"}"; return 200; }
        if (method == "POST" && last == "channels") { made = true; chans.push_back("new"); *out = "{\"id\":\"new\"}"; return 201; }
        if (method == "DELETE" && path.find("/messages/") != std::string::npos) { if (drop(msgs, last)) single++; return 204; }
        if (method == "DELETE" && path.rfind("/channels/", 0) == 0) return last == "rules" ? 400 : drop(chans, last) ? 200 : 404;
        if (method == "DELETE") return last == "top" ? 403 : drop(roles, last) ? 204 : 404;
        if (last == "guilds?limit=200") { *out = "[{\"id\":\"g\",\"permissions\":\"" + perms + "\"}]"; return 200; }
        if (last == "channels") { for (auto& x : chans) item("{\"id\":\"" + x + "\"}"); *out = o + "]"; return 200; }
        for (auto& x : roles) item("{\"id\":\"" + x + "\",\"position\":" + (x == "top" ? "9" : "1") + ",\"managed\":" + (x == "bot" ? "true,\"tags\":{\"bot_id\":\"77\"}" : "false") + "}");
        *out = last == "roles" ? o + "]" : "{\"name\":\"S\",\"owner_id\":\"" + owner_id + "\",\"roles\":" + o + "]}"; return 200;
    };
    auto type = [&](const wchar_t* text, const char* who) {
        said.clear();
        BotCmd c;
        if (BotParse(text, &c)) OnMessage(b, ParseJson("{\"id\":\"" + cmd + "\",\"channel_id\":\"a\",\"guild_id\":\"g\",\"author\":{\"id\":\"" + who + "\"}}"), c);
    };
    auto reset = [&] { msgs.clear(); for (int i = 0; i < 620; i++) msgs.push_back(id(i < 250 ? 1 + i / 1000.0 : 20 + i / 1000.0, 0)); chans = {"a", "b", "c"}; roles = {"g", "bot", "r1", "r2"}; bulk = single = 0; made = false; };
    reset();
    type(L",remove yes", "me"); type(L",remove yes", "");
    if (msgs.size() != 620 || chans.size() != 3 || !said.empty()) return "worked before the owner was known";
    if (!IsUser("main", "alt", {"old", "main"}) || !IsUser("alt", "alt", {"old", "main"}) || IsUser("old", "alt", {"old", "main"}) || IsUser("x", "alt", {}) || IsUser("", "", {""})) return "wrong idea of who the user is";
    b->owner = "me";
    type(L",purge", "friend"); if (msgs.size() != 620 || said.find("**Manage Messages**") == std::string::npos) return "someone without the right could ,purge: " + said;
    type(L",remove", "friend"); type(L",remove yes", "friend");
    if (msgs.size() != 620 || chans.size() != 3 || roles.size() != 4 || !said.empty()) return "someone else could use them";
    type(L",purge all", "me");
    if (msgs.size() != 620) return ",purge with a wrong number deleted something";
    type(L",remove", "me");
    if (chans.size() != 3 || roles.size() != 4 || said.find("**3 channels** and **2 roles**") == std::string::npos) return ",remove didn't ask first: " + said;
    owner_id = "other"; type(L",remove yes", "me"); owner_id = "me";
    if (chans.size() != 3 || roles.size() != 4) return ",remove worked in someone else's server";
    perms = "16"; type(L",remove yes", "me"); perms = "268435472";
    if (chans.size() != 3 || roles.size() != 4) return ",remove started without the rights to finish";
    type(L",purge 3", "me");
    if (msgs.size() != 617 || msgs[0] != id(1 + 3 / 1000.0, 0)) return ",purge 3 left " + std::to_string(msgs.size());
    reset(); told.clear(); type(L",clear", "me");
    if (told.find("Deleted 251 messages. 249 more are over two weeks old.") != 0 || told.find("|pg ask|") == std::string::npos) return ",purge doesn't say why the rest is slow: " + told;
    if (msgs.size() != 120 || bulk != 3 || single != 250 || said != "Deleted 500 messages.") return ",purge left " + std::to_string(msgs.size()) + ", bulk " + std::to_string(bulk) + ", single " + std::to_string(single) + ": " + said;
    type(L",remove YES", "me");
    if (!made || chans != std::vector<std::string>{"new"} || roles != std::vector<std::string>{"g", "bot"} || said.find("Done: deleted") != 0) return ",remove yes: " + said;
    reset(); chans.push_back("rules"); roles.push_back("top"); b->id = "77"; type(L",remove", "me");
    if (chans.size() != 4 || said.find("1 role is above the bot's own role") == std::string::npos) return ",remove didn't warn about a role above the bot's: " + said;
    type(L",remove yes", "me");
    if (chans.size() != 2 || roles.size() != 3 || said.find("except for 1 channel and 1 role.") == std::string::npos) return ",remove yes with leftovers: " + said;
    auto slash = [&](const char* name, const char* value, const char* who) {
        said.clear(); hidden = false; posted = 0;
        OnInteraction(b, ParseJson(std::string("{\"type\":2,\"token\":\"t\",\"id\":\"") + cmd + "\",\"channel_id\":\"a\",\"guild_id\":\"g\",\"member\":{\"user\":{\"id\":\"" + who + "\"}},\"data\":{\"name\":\"" + name +
                                   "\",\"options\":[" + (*value ? std::string(!strcmp(name, "purge") ? "{\"name\":\"amount\",\"type\":3,\"value\":" : "{\"name\":\"x\",\"type\":3,\"value\":") + value + "}" : "") + "]}}"));
    };
    reset(); slash("purge", "", "friend"); slash("remove", "\"yes\"", "friend");
    if (msgs.size() != 620 || chans.size() != 3 || roles.size() != 4 || !hidden || posted) return "someone else could use the / versions";
    b->app = "77"; perms = "0"; slash("remove", "\"yes\"", "me"); perms = "268435472";
    if (chans.size() != 3 || said.find("**Manage Channels** and **Manage Roles**.") == std::string::npos || said.find("client_id=77&") == std::string::npos || said.find("&permissions=1099798146206&guild_id=g)") == std::string::npos) return "/remove without rights: " + said;
    slash("purge", "3", "me");
    if (msgs.size() != 617 || !hidden || posted || said != "Deleted 3 messages.") return "/purge 3 left " + std::to_string(msgs.size()) + ": " + said;
    slash("remove", "", "me");
    if (chans.size() != 3 || roles.size() != 4 || !hidden || posted || said.find("**3 channels** and **2 roles**") == std::string::npos) return "/remove didn't ask first: " + said;
    slash("remove", "\"yes\"", "me");
    if (chans != std::vector<std::string>{"new"} || roles != std::vector<std::string>{"g", "bot"} || posted != 1 || said.find("Done: deleted") != 0) return "/remove yes: " + said;
    const std::string who = "100000000000000001", team = "100000000000000002", to_who = "{\"content\":\"<@" + who + ">\",\"allowed_mentions\":{\"parse\":[],\"users\":[\"" + who + "\"]}}",
                      to_team = "{\"content\":\"<@&" + team + ">\",\"allowed_mentions\":{\"parse\":[],\"roles\":[\"" + team + "\"]}}";
    auto pinged = [&](size_t n, const std::string& msg) { bool ok = pings.size() == n && std::all_of(pings.begin(), pings.end(), [&](auto& p) { return p == msg; }); pings.clear(); return ok; };
    reset(); roles.push_back(team);
    type(L",ping <@100000000000000001> 5", "friend"); slash("ping", ("\"" + who + "\"},{\"type\":4,\"value\":5").c_str(), "friend");
    if (!pinged(0, "")) return "someone else could use ,ping";
    for (const wchar_t* bad : {L",ping", L",ping <@100000000000000001>", L",ping <@100000000000000001> 0", L",ping <@100000000000000001> x", L",ping bob 5", L",ping @everyone", L",ping everyonex 5", L",ping <#100000000000000001> 5", L",ping 5"}) { type(bad, "me"); if (!pinged(0, "") || said.find(",ping @someone 5") == std::string::npos) return "read as a ping: " + U8(bad); }
    type(L",ping <@100000000000000001>, 5", "me"); if (!pinged(5, to_who) || !said.empty()) return ",ping someone 5: " + said;
    type(L",ping <@!100000000000000001> 2", "me"); if (!pinged(2, to_who)) return ",ping with an old-style mention";
    type(L",ping <@&100000000000000002> 3", "me"); if (!pinged(0, "") || said.find("All Roles**") == std::string::npos) return ",ping pinged a role it can't: " + said;
    perms = "131072";
    type(L",ping <@&100000000000000002> 3", "me"); if (!pinged(3, to_team)) return ",ping a role 3 times: " + said;
    slash("ping", ("\"" + team + "\"},{\"type\":4,\"value\":4").c_str(), "me"); if (!pinged(4, to_team) || !hidden || said != "Pinged 4 times.") return "/ping a role 4 times: " + said;
    slash("ping", ("4},{\"type\":9,\"value\":\"" + who + "\"").c_str(), "me"); if (!pinged(4, to_who) || said != "Pinged 4 times.") return "/ping with the amount first: " + said;
    type(L",ping <@100000000000000001> 999", "me"); if (!pinged(41, to_who) || said.find("Sent 40 of 50") != 0) return ",ping didn't stop when refused, or at 50: " + said;
    const std::string to_all = R"({"content":"@everyone","allowed_mentions":{"parse":["everyone"]}})", to_here = R"({"content":"@here","allowed_mentions":{"parse":["everyone"]}})";
    type(L",ping @everyone 7", "me"); if (!pinged(7, to_all) || !said.empty()) return ",ping @everyone 7: " + said;
    type(L",ping here, 2", "me"); if (!pinged(2, to_here)) return ",ping here, 2: " + said;
    type(L",ping @everyone 7", "friend"); if (!pinged(0, "")) return "someone else could ping everyone";
    perms = "268435472"; type(L",ping @everyone 7", "me"); if (!pinged(0, "") || said.find("can't ping everyone") == std::string::npos) return ",ping @everyone without the right: " + said;
    roles.clear();   // a DM or group chat: no server, and the bot isn't in it
    auto dm = [&](int type, const std::string& data, const char* user, int where) {
        said.clear(); sent = {}; hidden = false; answer = 0;
        OnInteraction(b, ParseJson("{\"type\":" + std::to_string(type) + ",\"token\":\"t\",\"id\":\"" + cmd + "\",\"channel_id\":\"a\",\"context\":" + std::to_string(where) + ",\"user\":{\"id\":\"" + user + "\"},\"data\":" + data + "}"));
    };
    auto ping_dm = [&](int n, const char* user, int where = 2) { dm(2, "{\"name\":\"ping\",\"options\":[{\"type\":9,\"value\":\"" + who + "\"},{\"type\":4,\"value\":" + std::to_string(n) + "}]}", user, where); };
    auto more = [&] { return sent["components"].a.empty() ? std::string() : sent["components"].a[0]["components"].a[0]["custom_id"].s; };
    ping_dm(3, "friend"); if (!pinged(0, "") || !hidden) return "someone else could use /ping in a group chat";
    ping_dm(3, "me"); if (!pinged(3, to_who) || !hidden || said != "Pinged 3 times." || !more().empty()) return "/ping in a group chat: " + said;
    ping_dm(12, "me"); if (!pinged(5, to_who) || said.find("Pinged 5 times, 7 to go.") != 0 || more() != "ping " + who + " 7") return "/ping 12 in a group chat: " + said + " " + more();
    dm(3, "{\"custom_id\":\"" + more() + "\"}", "friend", 2); if (!pinged(0, "") || answer != 4 || !hidden) return "someone else could press \"Ping more\"";
    dm(3, "{\"custom_id\":\"ping " + who + " 7\"}", "me", 2); if (!pinged(5, to_who) || answer != 6 || more() != "ping " + who + " 2") return "\"Ping 5 more\": " + said + " " + more();
    dm(3, "{\"custom_id\":\"" + more() + "\"}", "me", 2); if (!pinged(2, to_who) || said != "Pinged 2 times." || !more().empty()) return "\"Ping 2 more\": " + said + " " + more();
    ping_dm(12, "me", 1); if (!pinged(12, to_who) || said != "Pinged 12 times.") return "/ping in a DM with the bot: " + said;
    reset(); dm(2, "{\"name\":\"purge\",\"options\":[]}", "me", 2); if (msgs.size() != 620 || !hidden || said.find("**Shift**") == std::string::npos) return "/purge in a group chat: " + said;
    J list = ParseJson(Commands());
    std::string menu, parts; for (auto& x : list.a) { menu += x["name"].s + " "; if (x["name"].s == "vc" || x["name"].s == "giveaway" || x["name"].s == "autorole") for (auto& y : x["options"].a) parts += y["name"].s + " "; }
    if (menu != "cmds post list game val dl " OW("ow ") "roblox group upload song gif art github ping whitelist ban kick time role purge botmsg serverstats remove ticketsetup vcsetup autorole giveaway vc " || parts != "prize lock unlock hide reveal limit rename permit transfer claim info delete ") return "the / menu: " + menu + "| " + parts;
    for (auto& x : list.a) {   // server commands only in servers, and hidden from people without the right for them; the rest everywhere
        const std::wstring n = W(x["name"].s); const ServerDo* s = InServer(n); const bool server = s || n == L"remove" || n == L"serverstats";
        const bool mine = n == L"whitelist"; if (x["integration_types"].a.size() != (server || mine ? 1 : 2) || x["contexts"].a.size() != (server ? 1 : mine ? 2 : 3)) return "/" + x["name"].s + " shows in the wrong places";
        const unsigned long long need = n == L"remove" || mine ? kAdmin : s ? s->need : 0;
        if (x["default_member_permissions"].s != (need ? std::to_string(need) : "")) return "/" + x["name"].s + " is shown to the wrong people";
    }
    for (auto& x : list.a) {   // each is read as the command it's named after
        std::string by; BotCmd c; const std::string n = x["name"].s; const bool ok = ReadInteraction(ParseJson("{\"user\":{\"id\":\"me\"},\"data\":{\"name\":\"" + n + "\",\"options\":[{\"type\":3,\"name\":\"x\",\"value\":\"y\"}]}}"), &by, &c);
        if (!ok || U8(Slashed(c.name)) + (n.ends_with("setup") ? "setup" : "") != n || (c.arg != L"y" && !More(c.name)) || (n.ends_with("setup") && c.arg != L"setup") || by != "me") return "read as something else: /" + n + " " + U8(c.name + L" " + c.arg);
    }
    { J d = ParseJson(R"({"user":{"id":"me"},"data":{"name":"val","options":[{"type":1,"name":"profile","options":[{"type":3,"name":"player","value":"a#b"}]}]}})"); std::string by; BotCmd c; if (!ReadInteraction(d, &by, &c) || c.name != L"val" || Trim(c.arg) != L"profile a#b") return "/val profile is read as " + U8(c.name + L" " + c.arg); }
    // short names, other names and typos. Nothing that deletes, bans or pings is ever guessed
    for (auto& [t, k] : std::initializer_list<std::pair<const wchar_t*, const wchar_t*>>{{L"gw", L"giveaway"}, {L"vcs", L"vc"}, {L"ts", L"ticket"}, {L"ar", L"autorole"}, {L"ss", L"serverstats"}, {L"bm", L"botmsg"}, {L"rbx", L"roblox"}, {L"group", L"group"}, {L"upload", L"upload"}, {L"wl", L"whitelist"}, {L"whitelist", L"whitelist"}, {L"whitelst", L""}, {L"gh", L"github"}, {L"sg", L"song"}, {L"cmd", L"cmds"},
        {L"giveway", L"giveaway"}, {L"giveawya", L"giveaway"}, {L"ticket", L"ticket"}, {L"tickets", L"ticket"}, {L"help", L"cmds"}, {L"wrn", L""}, {L"tempbn", L""}, {L"unbn", L""}, {L"clear", L"purge"}, {L"mute", L"mute"}, {L"timeout", L"time"}, {L"setlevel", L"levels"}, {L"voicemaster", L"vc"}, {L"valorant", L"val"}, {L"vc", L"vc"}, {L"ban", L"ban"}, {L"art", L"art"}, {L"c", L"purge"}, {L"C 50", L"purge"}, {L"p", L"purge"}, {L"p 50", L"purge"}, {L"P bots 20", L"purge"}, {L"p contains x", L"purge"}, {L"p <@100000000000000001> 5", L"purge"}, {L"p clutch", L"p"}, {L"p 2024 ace", L"p"}, {L"p botsy", L"p"}, {L"clip", L"p"}, {L"clip 2", L"p"}, {L"purge x", L"purge"},
        {L"bn", L""}, {L"bna", L""}, {L"kik", L""}, {L"kck", L""}, {L"purg", L""}, {L"prg", L""}, {L"remov", L""}, {L"rm", L""}, {L"pin", L"channel"}, {L"pong", L""}, {L"rol", L""}, {L"tme", L""}, {L"lol", L""}, {L"hello", L""}, {L"a", L""}, {L"", L""}})
        if (BotCmd c; (BotParse(L"," + std::wstring(t), &c) ? c.name : L"") != k) return "," + U8(t) + " is read as \"" + U8(c.name) + "\"";
    if (Unknown(L",hello there") != L"hello" || Unknown(L",Foo") != L"foo" || !Unknown(L", hello").empty() || !Unknown(L",x").empty() || !Unknown(L",5 more").empty() || !Unknown(L"hey ,foo").empty() || !Unknown(L",well, no").empty() || !Unknown(L"").empty()) return "takes ordinary text for a command";
    auto fix = [](const std::string& cfg) { return InstallFix(ParseJson("{\"integration_types_config\":" + cfg + "}")); };
    const std::string cmds_only = R"({"oauth2_install_params":{"scopes":["applications.commands"],"permissions":"0"}})", both = R"({"oauth2_install_params":{"scopes":["applications.commands","bot"],"permissions":"1099798146206"}})", basic = R"({"oauth2_install_params":{"scopes":["applications.commands","bot"],"permissions":"117760"}})";
    if (fix("{\"0\":" + cmds_only + ",\"1\":" + cmds_only + "}") != "{\"integration_types_config\":{\"0\":" + both + ",\"1\":" + cmds_only + "}}") return "Add App: " + fix("{\"0\":" + cmds_only + ",\"1\":" + cmds_only + "}");
    if (fix("{\"0\":" + basic + "}") != "{\"integration_types_config\":{\"0\":" + both + "}}") return "Add App: basic rights stayed";
    if (fix("{\"0\":{},\"1\":{}}") != "{\"integration_types_config\":{\"0\":" + both + ",\"1\":{}}}" || !fix("{\"0\":" + both + ",\"1\":" + cmds_only + "}").empty() || !fix("{\"1\":{}}").empty() || !InstallFix(J{}).empty()) return "Add App: changed what it shouldn't";
    std::string u;
    BotCmd vs;
    if (!ReadInteraction(ParseJson(R"({"user":{"id":"me"},"data":{"name":"val","options":[{"type":1,"name":"shop"}]}})"), &u, &vs) || Low(Trim(vs.arg)) != L"shop") return "/val shop isn't read as the shop";
    Embed shop = ValShop(*b, ParseJson(R"({"data":[{"bundle_uuid":"none","bundle_price":5100,"seconds_remaining":60,"items":[{"name":"A Card","base_price":375},{"name":"A Vandal","base_price":1775}]},)"
                                       R"({"bundle_uuid":"none","bundle_price":900,"whole_sale_only":true,"seconds_remaining":60,"items":[{"name":"B Buddy","base_price":475}]}]})"), L"").e;
    if (shop.title != L"Featured bundles" || shop.desc.find(L"**Featured bundle** \u00b7 **5100 VP** \u00b7 ends <t:") != 0 || shop.desc.find(L":R>\nA Vandal 1775 \u00b7 A Card 375\n\n**") == std::wstring::npos ||
        shop.desc.find(L"only as a set") == std::wstring::npos || shop.desc.find(L"475") != std::wstring::npos) return ",val shop: " + U8(shop.desc);
    if (ValShop(*b, J{}, L"").e.desc.empty()) return ",val shop says nothing when there are no bundles";
    auto on = [&] { std::string o; for (auto& x : sent["components"].a.empty() ? sent["components"].a : sent["components"].a[0]["components"].a) o += x["custom_id"].s + (x["style"].n == 1 ? "*|" : "|"); return o; };
    auto press = [&](const char* tab, const char* who) {
        said.clear(); sent = {}; hidden = false; answer = 0;
        OnInteraction(b, ParseJson(std::string("{\"type\":3,\"token\":\"t\",\"id\":\"1\",\"member\":{\"user\":{\"id\":\"") + who + "\"}},\"data\":{\"component_type\":2,\"custom_id\":\"" + tab + "\"}}"));
    };
    painted = 0; painting = false;
    for (auto& t : {std::pair{L",val shop", std::string("shop featured")}, std::pair{L",val  SHOP  Accessories ", U8(PressForYours().e.desc)}}) { type(t.first, "friend"); if (said != t.second || on().empty()) return "someone else's ,val shop: " + said; }   // the owner's own shop is never anyone else's answer
    if (painted != 2 || painting) return "typed: \"paint is painting\" " + std::to_string(painted) + (painting ? " times, and it stayed" : " times");
    {   // a clip goes out as just the video
        const std::wstring dir = TempFile(L"-clips"), was = Library::Get().clips_root;
        CreateDirectoryW(dir.c_str(), nullptr); WriteAll(dir + L"\\nice ace.mp4", "x"); Library::Get().clips_root = dir;
        auto plain = [&](const char* how) { return file.rfind(how, 0) == 0 && file.find("\"embeds\":[],") != std::string::npos && file.find("\"components\"") == std::string::npos && file.find("filename=\"nice_ace.mp4\"") != std::string::npos; };
        type(L",p nice", "me"); const bool typed = plain("POST") && painted == 3; file.clear();
        slash("post", "\"nice\"", "me"); const bool slashed = plain("PATCH") && painted == 4 && !painting;
        slash("list", "", "me"); const bool listed = at_once["embeds"].a.empty() && at_once["content"].s.find("1. **nice ace**") != std::string::npos && at_once["flags"].n == 68;   // 68: only for them, no preview boxes
        Library::Get().clips_root = was; DeleteFileW((dir + L"\\nice ace.mp4").c_str()); RemoveDirectoryW(dir.c_str());
        if (!typed || !slashed) return std::string(typed ? "/post" : ",p") + " isn't just the video: " + file.substr(0, 600);
        if (!listed) return "/list isn't normal text: " + at_once["content"].s;
        Reply r; r.e.author = L"a_b"; r.e.title = L"T"; r.e.url = L"https://x.y/"; r.e.desc = L"[more](https://z.y/)\n"; r.e.fields = {{L"F", L"1\n2"}}; r.e.footer = L"end"; r.e.image = L"attachment://card.png";
        if (r = Bare(*b, r); r.e.plain != L"**a\\_b**\n**[T](https://x.y/)**\n[more](https://z.y/)\n**F:** 1 \u00b7 2\n-# end") return "an answer as normal text: " + U8(r.e.plain);
        painted = 2;
    }
    type(L",cmds", "me"); if (painted != 2) return ",cmds answers at once, but said \"paint is painting\"";
    slash("val", "\"shop\"", "friend");
    if (said != "shop featured" || on().empty() || answer != 5 || hidden || passed["cmd"].s != "val" || passed["arg"].s != "shop daily") return "someone else's /val shop: " + said + " " + passed["arg"].s;
    taken = true; slash("val", "\"shop\"", "friend"); taken = false;
    if (!said.empty() || answer != 5) return "someone else's /val shop, answered by their own PC, was written over: " + said;
    passed = {}; slash("val", "\"shop\"", "me");
    if (kHosted) { if (said != "shop featured" || answer != 5 || passed["arg"].s != "shop daily") return "on a server, the user's /val shop isn't passed on to their PC: " + said; painted++; answer = 4; }   // there it's like anyone else's
    else if (said != "shop daily" || passed.t == J::Obj) return "the user's /val shop: " + said;
    if (painted != 3 || painting || answer != 4) return "/val shop: \"paint is painting\" is missing or stayed";
    slash("purge", "", "friend"); if (painted != 4 || painting || !hidden) return "/purge: \"paint is painting\" is missing, stayed, or others saw it";
    press("shop featured", "friend");
    if (said != "shop featured" || answer != 6 || on() != "shop daily|shop accessories|shop featured*|") return "someone else pressing the tabs: " + said;
    type(L",val shop", "me");
    if (kHosted ? said != "shop featured" : said != "shop daily" || on() != "shop daily*|shop accessories|shop featured|") return ",val shop for the user: " + said + " " + on();
    passed = {}; press("shop accessories", "me");
    if (kHosted) { if (answer != 5 || !hidden || passed["arg"].s != "shop accessories") return "on a server, the user's accessories tab isn't passed on to their PC: " + said; }
    else if (said != "shop accessories" || answer != 6 || on() != "shop daily|shop accessories*|shop featured|") return "the accessories tab: " + said + " " + on();
    for (const char* tab : {"shop", "shop daily", "shop accessories", "riot in", "riot out"}) for (bool there : {false, true}) {   // passed on to their own PC, also under the owner's shop: only they see the answer, and the message stays
        passed = {}; taken = there; press(tab, "friend"); taken = false;
        if (answer != 5 || !hidden || passed["arg"].s != tab || (there ? !said.empty() : said.find("No answer from tone deaf on your PC") != 0)) return "someone else pressing \"" + std::string(tab) + "\": " + said + " " + passed["arg"].s;
    }
    for (const char* asked_by : {"\"interaction_metadata\":{\"user\":{\"id\":\"friend\"}}", "\"referenced_message\":{\"author\":{\"id\":\"friend\"}}"}) for (const char* who : {"me", "friend"}) {   // a tab under someone else's answer never replaces it
        said.clear(); sent = {}; hidden = false; answer = 0;
        OnInteraction(b, ParseJson(std::string("{\"type\":3,\"token\":\"t\",\"id\":\"1\",\"message\":{") + asked_by + "},\"member\":{\"user\":{\"id\":\"" + who + "\"}},\"data\":{\"component_type\":2,\"custom_id\":\"shop featured\"}}"));
        const bool own = !strcmp(who, "friend"); if (said != "shop featured" || answer != (own ? 6 : 5) || hidden == own) return "a tab under someone else's shop: " + said + " " + std::to_string(answer);
    }
    for (auto& [arg, yes] : std::initializer_list<std::pair<const wchar_t*, bool>>{{L"shop", true}, {L"shop daily", true}, {L"shop accessories", true}, {L"signin", true}, {L"riot in", true}, {L"riot out", true}, {L"riot never", false}, {L"shop featured", false}, {L"a#b", false}, {L"", false}}) if (OwnShop({L"val", arg}) != yes || OwnShop({L"dl", arg})) return "someone's PC takes the wrong commands: " + U8(arg);
    {   // the shop on someone's own PC: name and region from Riot itself, the login only to Riot
        Bot r; std::string asked_for; bool ent = true;
        r.fake = [&](const std::string&, const std::string& path, const std::string& body, std::string* out) {
            asked_for += path + body + "\n"; auto is = [&](const char* s) { return path.rfind(s, 0) == 0; };
            if (is("https://entitlements.auth.riotgames.com/")) { *out = "{\"entitlements_token\":\"e\"}"; return ent ? 200 : 500; }
            if (is("https://auth.riotgames.com/userinfo")) { *out = R"({"sub":"u-1","acct":{"game_name":"a_b","tag_line":"EUW"}})"; return 200; }
            if (is("https://riot-geo.pas.si.riotgames.com/")) { *out = R"({"token":"x","affinities":{"pbe":"pbe","live":"eu"}})"; return 200; }
            if (is("https://pd.eu.a.pvp.net/store/v3/storefront/u-1")) { *out = R"({"SkinsPanelLayout":{"SingleItemStoreOffers":[{"OfferID":"none","Cost":{"v":1775}}],"SingleItemOffersRemainingDurationInSeconds":60}})"; return 200; }
            *out = "{}"; return 200;
        };
        const std::wstring end = L"https://playvalorant.com/opt_in#access_token=a.B-1&scope=account&id_token=i.D_2&token_type=Bearer";
        const std::wstring t = Bare(r, ShopHere(r, end, false, L"")).e.plain;
        if (t.find(L"**a\\_b#EUW**\n**Daily skins**\nNew ones <t:") != 0 || t.find(L"1775 VP") == std::wstring::npos || asked_for.find("valorant{\"id_token\":\"i.D_2\"}") == std::string::npos) return "the shop on someone's own PC: " + U8(t) + " " + asked_for;
        ent = false; asked_for.clear();
        if (ShopHere(r, end, false, L"").e.desc.find(L"didn't answer") == std::wstring::npos || asked_for.find("pvp.net") != std::string::npos) return "asked for a shop without a login: " + asked_for;
        if (ShopHere(r, L"", false, L"").e.desc.find(W(kEnded)) == std::wstring::npos) return "a sign-in that ended on someone's own PC isn't noticed";
    }
    press("something else", "me");
    if (!said.empty() || answer) return "an unknown button did something";
    const J store = ParseJson(R"({"SkinsPanelLayout":{"SingleItemStoreOffers":[{"OfferID":"none","Cost":{"85ad13f7":1775}},{"OfferID":"none","Cost":{"85ad13f7":2175}}],"SingleItemOffersRemainingDurationInSeconds":60},)"
                              R"("AccessoryStore":{"AccessoryStoreOffers":[{"Offer":{"OfferID":"x","Cost":{"85ca954a":4000},"Rewards":[{"ItemTypeID":"d5f120f8-ff8c-4aac-92ea-f2b5acbe9475","ItemID":"none","Quantity":1}]}},{"Offer":{"Cost":{"85ca954a":5000},"Rewards":[{"ItemTypeID":"new"}]}}],"AccessoryStoreRemainingDurationInSeconds":60}})");
    shop = MyCards(*b, store, false, L"").e;
    if (shop.desc.find(L"New ones <t:") != 0 || shop.desc.find(L":R>\n**A new skin** \u00b7 1775 VP\n**A new skin** \u00b7 2175 VP") == std::wstring::npos || MyCards(*b, J{}, false, L"").e.desc.empty()) return "daily skins: " + U8(shop.desc);
    shop = MyCards(*b, store, true, L"").e;
    if (shop.desc.find(L"\n**A new accessory** \u00b7 4000 KC \u00b7 Spray\n**A new accessory** \u00b7 5000 KC \u00b7 Accessory") == std::wstring::npos) return "accessories: " + U8(shop.desc);
    for (bool out : {false, true}) {   // whose shop it is stands above it, and that it's the saved one while the Riot Client is signed out
        const std::wstring t = Bare(*b, Whose(MyCards(*b, store, false, L""), ParseJson(R"({"name":"a_b","tag":"NA1"})"), out)).e.plain;
        if (t.find(L"**a\\_b#NA1**\n**Daily skins**\nNew ones <t:") != 0 || (t.find(L"\n-# The Riot Client is open but signed out") != std::wstring::npos) != out) return "whose shop it is: " + U8(t);
    }
    if (Whose({}, J{}, false).e.author.empty()) return "a shop without a name says nothing";
    for (const char* bad : {"", "x.example/", "na.example"}) if (ValMine(*b, J{}, bad, false, L"").e.desc.find(L"region") == std::wstring::npos) return "the Riot login could go to " + std::string(bad);
    if (RiotAccess(L"https://playvalorant.com/opt_in#access_token=a.B-1_c&x=1") != "a.B-1_c" || !RiotAccess(L"https://playvalorant.com/opt_in#error=no").empty() || !RiotAccess(L"x#access_token=a\r\nHost: b&").empty()) return "reads the wrong thing from Riot's page";
    if (!kHosted && !RiotSaved()) {   // signing in to Riot once (never on a copy that has a real sign-in)
        const wchar_t* key = L"riot_ask"; const std::wstring ini = Ini();
        auto has = [](const J& m) { std::string o; for (auto& row : m["components"].a) for (auto& x : row["components"].a) o += x["custom_id"].s + "|"; return o; };
        auto shows = [&](const J& m, const char* t) { return m["embeds"].a.size() == 1 && m["embeds"].a[0]["description"].s.find(t) != std::string::npos; };
        WritePrivateProfileStringW(L"Discord", key, nullptr, ini.c_str());
        b->closed = true; asked = {};
        slash("val", "\"shop\"", "friend");
        if (said != "shop featured" || asked.t == J::Obj) return "someone else was asked to sign in on the owner's PC: " + said;
        slash("val", "\"shop\"", "me");
        if (said.find(kNoLogin) == std::string::npos || asked["flags"].n != 64 || has(asked) != "riot in|riot never|") return "no private prompt after /val shop: " + said + " " + has(asked);
        asked = {}; type(L",val shop", "me");
        if (asked.t == J::Obj || said.find("`/val signin`") == std::string::npos) return "a typed ,val shop: " + said;
        press("shop accessories", "me");
        if (has(asked) != "riot in|riot never|" || sent["attachments"].t != J::Arr || !sent["attachments"].a.empty()) return "no private prompt after a tab, or the last picture stayed";
        passed = {}; press("riot in", "friend");
        if (answer != 5 || !hidden || passed["arg"].s != "riot in") return "someone else could sign in on the user's PC";
        press("riot never", "friend"); if (answer != 4 || !hidden || !said.empty()) return "someone else could press \"Don't show again\"";
        press("riot in", "me");
        if (answer != 7 || !shows(at_once, "Stay signed in") || said.find("window closed") == std::string::npos || !has(sent).empty()) return "closing the sign-in window: " + said;
        b->signs = true; press("riot in", "me");
        if (said.find("You're signed in") == std::string::npos) return "signing in: " + said;
        press("riot never", "me"); asked = {}; slash("val", "\"shop\"", "me");
        if (asked.t == J::Obj) return "asked again after \"Don't show again\"";
        type(L",val shop", "me");
        if (said.find("signin") != std::string::npos) return "still mentions signing in after \"Don't show again\"";
        WritePrivateProfileStringW(L"Discord", key, nullptr, ini.c_str());
        slash("val", "\"signin\"", "friend");
        if (!hidden || answer != 5 || passed["arg"].s != "signin") return "someone else's /val signin isn't passed on to their PC: " + passed["arg"].s;
        slash("val", "\"signin\"", "me");
        if (!hidden || answer != 4 || has(at_once) != "riot in|riot never|") return "/val signin: " + has(at_once);
        type(L",val signin", "me");
        if (said.find("`/val signin`") == std::string::npos) return ",val signin: " + said;
        {   // someone's own PC (MyShop): not signed in, the window closed, signed in, ended, signed out
            const std::string at = "/webhooks/" + b->app + "/t/messages/@original";
            auto mine = [&](const wchar_t* arg) { said.clear(); sent = {}; MyShop(*b, {L"val", arg}, at); return has(sent); };
            auto title = [&] { return sent["embeds"].a.empty() ? std::string() : sent["embeds"].a[0]["title"].s; };
            b->closed = b->signs = false;
            if (mine(L"shop daily") != "riot in|" || title() != "Sign in to see your own shop" || !shows(sent, "on your PC") || mine(L"signin") != "riot in|") return "the sign-in box: " + title() + " " + said;
            if (mine(L"riot in") != "riot in|" || title().find("window closed") == std::string::npos || RiotSaved()) return "the sign-in window closed on someone's own PC: " + title();
            b->signs = true;
            if (mine(L"riot in") != "shop daily|shop accessories|shop featured|" || said != "shop daily") return "signing in on someone's own PC: " + said + " " + has(sent);
            CreateDirectoryW(RiotDir().c_str(), nullptr); WriteAll(RiotDir() + L"\\x", "x");
            if (mine(L"shop accessories") != "shop daily|shop accessories|shop featured|" || said != "shop accessories") return "someone's own accessories: " + said;
            if (mine(L"signin") != "shop daily|riot in|riot out|") return "/val signin on someone's own PC when signed in: " + has(sent);
            b->closed = true;
            if (mine(L"shop") != "riot in|" || title() != "Your Riot sign-in has ended") return "a sign-in that ended on someone's own PC: " + title();
            if (!mine(L"riot out").empty() || RiotSaved() || said.find("Signed out") != 0) return "signing out on someone's own PC: " + said;
        }
        CreateDirectoryW(RiotDir().c_str(), nullptr); WriteAll(RiotDir() + L"\\x", "x");
        slash("val", "\"signin\"", "me");
        if (has(at_once) != "riot in|riot out|") return "/val signin when signed in: " + has(at_once);
        asked = {}; slash("val", "\"shop\"", "me");
        if (has(asked) != "riot in|riot never|" || asked["embeds"].a[0]["title"].s.find("has ended") == std::string::npos) return "a sign-in that ran out: " + has(asked);
        press("riot out", "me");
        if (RiotSaved() || said.find("Signed out") != 0) return "signing out left the sign-in on the PC: " + said;
        b->closed = b->signs = false;
    }
    for (auto& x : Docs()) if (*x.module && std::none_of(std::begin(kModules), std::end(kModules), [&](auto& m) { return !wcscmp(m.name, x.module); })) return "in no part of ,cmds: " + U8(x.name);
    std::string help;
    for (auto& m : kModules) help += CmdsPanel(*b, true, false, m.name);
    for (auto& k : Names()) if (const std::string at = U8(Slashed(k, false)); (help.find("`," + at) == std::string::npos) != (k == L"ping" || k == L"remove" || k == L"whitelist") || CmdsPanel(*b, true, false, L"", k).find("## ," + at) == std::string::npos) return "missing in ,cmds, or shown to everyone: " + U8(k);
    for (auto& x : kMore) {   // every part is in its help, or in the help of its group
        if (std::string bad = BadMessage(ParseJson(CmdsPanel(*b, true, true, L"", x.name) + "}"), false); !bad.empty()) return ",cmds " + U8(x.name) + ": " + bad;
        for (auto& s : Subs(x)) if (const std::string one = s.name.substr(0, s.name.find(' ')), line = "`," + U8(x.name) + " " + s.name; !one.empty() && U8(Usage(x.name)).find(line) == std::string::npos) { BotCmd c{L"cmds", std::wstring(x.name) + L" " + W(one)}; if (U8(Usage(x.name)).find("`,cmds " + U8(c.arg) + "`") == std::string::npos || W(Do(*b, "me", c, false).e.panel).find(W(line)) == std::wstring::npos) return "in no help: " + line; }
    }
    if (const std::string s = CmdsPanel(*b, true, true, L"Other") + CmdsPanel(*b, true, true, L"Roles"); s.find("`/upload`") == std::string::npos || s.find("`/roblox name`") == std::string::npos || s.find("`,reactionrole") == std::string::npos || s.find("`/reactionrole") != std::string::npos) return "/cmds shows typed commands with a /, or the others without";
    if (std::string bad = BotAdminTest(); !bad.empty()) return bad;
    auto pick = [](const char* json) { return FindMedia(ParseJson(json)).url; };
    if (pick(R"({"token":"t","data":{"name":"gif","options":[{"type":11,"name":"file","value":"7"}],"resolved":{"attachments":{"7":{"content_type":"video/mp4","url":"https://cdn.discordapp.com/ephemeral-attachments/1/7/a.mp4"}}}}})") != "https://cdn.discordapp.com/ephemeral-attachments/1/7/a.mp4") return "/gif: attachment";
    if (pick(R"({"attachments":[{"content_type":"text/plain","url":"https://cdn.discordapp.com/a.txt"},{"content_type":"video/mp4","url":"https://cdn.discordapp.com/a.mp4"}],"referenced_message":{"attachments":[{"content_type":"image/png","url":"https://cdn.discordapp.com/b.png"}]}})") != "https://cdn.discordapp.com/a.mp4") return ",gif: attachment";
    if (pick(R"({"attachments":[],"referenced_message":{"components":[{"type":17,"components":[{"type":10},{"type":12,"items":[{"media":{"content_type":"video/mp4","url":"https://cdn.discordapp.com/c.mp4"}}]}]}]}})") != "https://cdn.discordapp.com/c.mp4") return ",gif: reply to a clip";
    if (pick(R"({"embeds":[{"image":{"url":"https://example.com/x.png","proxy_url":"https://images-ext-1.discordapp.net/x.png","height":5}}]})") != "https://images-ext-1.discordapp.net/x.png") return ",gif: linked picture";
    for (const char* bad : {"https://example.com/x.png", "http://cdn.discordapp.com/x.png", "https://cdn.discordapp.com@example.com/x.png", "https://cdn.discordapp.com.example.com/x.png", "https://images-ext-1.example.com/x.png"})
        if (!pick(("{\"attachments\":[{\"content_type\":\"image/png\",\"url\":\"" + std::string(bad) + "\"}]}").c_str()).empty()) return ",gif would open " + std::string(bad);
    return "";
}
#endif

// ---------------------------------------------------------------- for the updater (src/update.cpp): same HTTPS and JSON code
int WebGet(const std::string& url, std::string* out) {
    Bot b;
    b.ses = WinHttpOpen(L"tone deaf", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    int code = b.ses ? b.Web(url, out) : 0;
    if (b.ses) WinHttpCloseHandle(b.ses);
    return code;
}
bool ReadRelease(const std::string& json, std::wstring* version, std::string* url, std::string* sha256) {
    J r = ParseJson(json);
    std::string tag = r["tag_name"].s;
    if (tag.empty() || tag[0] != 'v') return false;
    for (auto& a : r["assets"].a) {
        std::string dig = a["digest"].s;
        if (a["name"].s != "tone-deaf-setup.exe" || dig.rfind("sha256:", 0) != 0 || dig.size() != 71) continue;   // no checksum: don't trust it
        *version = W(tag.substr(1)); *url = a["browser_download_url"].s; *sha256 = dig.substr(7);
        return url->rfind("https://github.com/soui1l/tone-deaf/releases/download/", 0) == 0;
    }
    return false;
}

#ifdef _WIN32
// TAO.exe --shrink <in> <out> <bytes>: a copy that fits, same as the editor's "Under 20 MB" (retries once if it overshoots).
int ShrinkClip(const std::wstring& in, const std::wstring& out, double limit) {
    SourceInfo si;
    if (limit < 1e5 || !ProbeSource(in, &si) || si.duration <= 0 || si.width <= 0) return 2;
    ExportSettings xs = CompressSettings(si.duration, si.width & ~1, si.height & ~1, si.fps, FileSize(in) * 8.0 / si.duration / 1000, limit);
    xs.path = out; xs.direct = true;
    Project p; p.segs.push_back({in, 0, si.duration, 1});
    for (int pass = 0; pass < 2; pass++) {
        auto job = StartExport(p, xs);
        while (!job->done) Sleep(10);
        if (job->failed && xs.direct) { xs.direct = false; pass--; continue; }   // not on this graphics card, or not this clip: the slower way
        if (job->failed) return 3;
        uint64_t sz = FileSize(out);
        if (sz && sz <= limit) return 0;
        xs.kbps = std::max(150, (int)(xs.kbps * limit * 0.9 / std::max<uint64_t>(sz, 1)));
    }
    return 4;
}
#endif
