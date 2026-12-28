// paint on a Linux server, so the bot stays online while the PC is off. The same bot (bot.cpp), without what only a PC has: clips, the Riot Client, Spotify's window.
//   paint-server                         the bot, and an answer to the dashboard on SERVER_PORT (plain HTTP: the host puts HTTPS in front of it)
//   paint-server --card <base>           one stats card, like paint.exe
//   paint-server --gif <in> <out> <n>    a picture or video as a GIF under n bytes, with the small ffmpeg next to it
// Everything of its own is in PAINT_HOME: paint.ini ([Server] token, valorant_key, key, tz), bot.json, cache/, paint.log. start.sh sets that up.
#include "library.h"
#include "json.h"
#include "../version.h"
#include <arpa/inet.h>
#include <clocale>
#include <cmath>
#include <malloc.h>
#include <netinet/in.h>
#include <openssl/crypto.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;

// ---------------------------------------------------------------- what the shared files ask of a PC. There is none here
Library& Library::Get() { static Library l; return l; }
std::vector<ClipInfo> Library::All() { return {}; }
bool IsMediaFile(const std::wstring& p, bool* img) { if (img) *img = false; return Low(p).ends_with(L".mp4"); }   // for the self-test
std::vector<std::string> DiscordLocalUsers() { return {}; }   // so "the user" is the bot's owner, as Discord says
bool DiscordProbeUser() { return false; }
const char* DiscordAppId() { return ""; }   // only for passing on /post, which is tone deaf's side
bool WebSignInHere() { return false; }
std::wstring WebSignIn(const std::wstring&, const std::wstring&, const std::wstring&, const wchar_t*, DWORD) { return L""; }

namespace {
std::string Setting(const wchar_t* key, const char* env) {
    if (const char* v = getenv(env); v && *v) return v;
    wchar_t v[4096]; GetPrivateProfileStringW(L"Server", key, L"", v, 4096, (ExeDir() + L"\\paint.ini").c_str()); return U8(v);
}

// ---------------------------------------------------------------- ,gif. Two passes: the colours first, then the frames, so they're never all in memory
int Ffmpeg(std::vector<std::string> a) {
    a.insert(a.begin(), {U8(ExeDir()) + "\\ffmpeg", "-v", "error", "-nostdin", "-y", "-threads", "1", "-protocol_whitelist", "file"}); for (char& c : a[0]) if (c == '\\') c = '/';
    std::vector<char*> v; for (auto& x : a) v.push_back(x.data()); v.push_back(nullptr); pid_t p; int st = 1;
    return posix_spawn(&p, v[0], nullptr, nullptr, v.data(), environ) || waitpid(p, &st, 0) != p || !WIFEXITED(st) ? 1 : WEXITSTATUS(st);
}
}  // namespace
int MakeGif(const std::wstring& in, const std::wstring& out, double limit) {
    const std::string from = Path(in.c_str()), to = Path(out.c_str()), pal = to + ".png"; char h[12]{}; if (FILE* f = fopen(from.c_str(), "rb")) { (void)!fread(h, 1, 12, f); fclose(f); }
    const bool still = !memcmp(h, "\x89PNG", 4) || !memcmp(h, "\xFF\xD8", 2) || !memcmp(h + 8, "WEBP", 4); int side = still ? 1280 : 480, rc = 3;
    for (int pass = 0; pass < 6 && rc == 3; pass++) {
        const std::string n = std::to_string(side), size = std::string(still ? "" : "fps=12,") + "scale='min(" + n + ",iw)':'min(" + n + ",ih)':force_original_aspect_ratio=decrease"; std::vector<std::string> a, len = still ? std::vector<std::string>{} : std::vector<std::string>{"-t", "30"};
        a = len; a.insert(a.end(), {"-i", from, "-vf", size + ",palettegen", "-frames:v", "1", "-update", "1", pal}); if (Ffmpeg(a)) { rc = 2; break; }
        a = len; a.insert(a.end(), {"-i", from, "-i", pal, "-lavfi", size + "[x];[x][1:v]paletteuse"}); if (still) a.insert(a.end(), {"-frames:v", "1"}); a.insert(a.end(), {"-loop", "0", "-f", "gif", to}); if (Ffmpeg(a)) { rc = 2; break; }
        const double got = (double)FileSize(out); if (got > 0 && got <= limit) rc = 0; else side = (int)(side * std::clamp(std::sqrt(limit / std::max(got, 1.0)) * 0.93, 0.3, 0.93));
    }
    unlink(pal.c_str()); return rc;
}

// ---------------------------------------------------------------- the dashboard's questions: POST /, "Authorization: Bearer <key>", one JSON question and answer (BotDash)
namespace {
std::string g_key; std::atomic<int> g_busy{0}; std::atomic<bool> g_quit{false};
bool KeyOk(const std::string& k) { return g_key.size() >= 32 && k.size() == g_key.size() && !CRYPTO_memcmp(k.data(), g_key.data(), k.size()); }
int Memory() { int kb = 0; if (FILE* f = fopen("/proc/self/status", "r")) { char l[200]; while (fgets(l, sizeof l, f)) if (sscanf(l, "VmRSS: %d", &kb) == 1) break; fclose(f); } return kb / 1024; }
std::string Asked(const std::string& q) {
    if (ParseJson(q)["do"].s != "status") return BotDash(q);
    return "{\"status\":" + Jw(BotStatus()) + ",\"version\":\"" TD_VERSION_STR "\",\"memory\":" + std::to_string(Memory()) + "}";
}
void Serve(int s) {
    timeval t{10, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
    std::string in; char b[8192]; size_t head; const ULONGLONG end = GetTickCount64() + 15000;
    auto more = [&] { const ssize_t n = GetTickCount64() < end ? recv(s, b, sizeof b, 0) : 0; if (n > 0) in.append(b, (size_t)n); return n > 0; };
    while ((head = in.find("\r\n\r\n")) == std::string::npos && in.size() < 16384 && more()) {}
    int code = 400; std::string out = "{\"error\":\"That isn't a question for the bot.\"}";
    if (head != std::string::npos) {
        std::string key; size_t size = 0; for (size_t a = in.find("\r\n") + 2; a < head + 2;) { const size_t e = in.find("\r\n", a); const std::string l = in.substr(a, e - a); if (!strncasecmp(l.c_str(), "authorization: bearer ", 22)) key = l.substr(22); if (!strncasecmp(l.c_str(), "content-length:", 15)) size = strtoul(l.c_str() + 15, nullptr, 10); a = e + 2; }
        if (in.rfind("GET ", 0) == 0) { code = 200; out = "{\"paint\":\"here\"}"; }   // for the host's own checks: says nothing about the bot
        else if (in.rfind("POST ", 0) == 0 && !KeyOk(key)) { Sleep(1000); code = 401; out = "{\"error\":\"That key isn't this bot's.\"}"; }   // the wait makes guessing hopeless
        else if (in.rfind("POST ", 0) == 0 && size <= (1u << 20)) { while (in.size() < head + 4 + size && more()) {} if (in.size() == head + 4 + size) { code = 200; out = Asked(in.substr(head + 4)); } }
    }
    out = "HTTP/1.1 " + std::to_string(code) + (code == 200 ? " OK" : code == 401 ? " Unauthorized" : " Bad Request") + "\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " + std::to_string(out.size()) + "\r\n\r\n" + out;
    for (size_t a = 0; a < out.size();) { const ssize_t n = send(s, out.data() + a, out.size() - a, MSG_NOSIGNAL); if (n <= 0) break; a += (size_t)n; }
    close(s); g_busy--;
}
void Listen(int port) {
    const int l = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1; setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (l < 0 || bind(l, (sockaddr*)&a, sizeof a) || listen(l, 16)) { Log("server: can't listen on port %d: %s", port, strerror(errno)); return; }
    Log("server: the dashboard can reach it on port %d", port);
    for (;;) { const int s = accept4(l, nullptr, nullptr, SOCK_CLOEXEC); if (s < 0) { Sleep(100); continue; } if (g_busy >= 8) { close(s); continue; } g_busy++; std::thread(Serve, s).detach(); }
}
}  // namespace

int main(int argc, char** argv) {
    mallopt(M_ARENA_MAX, 2);   // threads share their memory: this has to fit in 256 MB with a card or a GIF being made
    setlocale(LC_ALL, "C.UTF-8"); signal(SIGPIPE, SIG_IGN); LogName(L"paint");
    if (const std::string tz = Setting(L"tz", "PAINT_TZ"); !tz.empty()) { setenv("TZ", tz.c_str(), 1); tzset(); }   // the owner's own time, for reminders and birthdays
    const std::string mode = argc > 1 ? argv[1] : "", val = Setting(L"valorant_key", "VALORANT_KEY"); const std::wstring val_blob = val.empty() ? L"" : BotProtectToken(W(val));
#ifdef TD_SELFTEST
    if (mode == "--selftest-bot" && argc > 2) { const std::string bad = BotServerTest(); WriteAll(W(argv[2]), bad.empty() ? "PASS\n" : "FAIL " + bad + "\n"); return bad.empty() ? 0 : 1; }
#endif
    if (mode == "--card" && argc > 2) return BotCard(W(argv[2]), val_blob);
    if (mode == "--gif" && argc > 4) return MakeGif(W(argv[2]), W(argv[3]), atof(argv[4]));
    if (!mode.empty()) return 2;
    const std::string token = Setting(L"token", "DISCORD_TOKEN"); g_key = Setting(L"key", "PAINT_KEY");
    if (token.empty()) { fprintf(stderr, "No token: paint.ini is missing next to start.sh. The dashboard makes it (Bot > Save server files).\n"); return 1; }
    for (int s : {SIGTERM, SIGINT}) signal(s, [](int) { g_quit = true; });
    const char* port = getenv("SERVER_PORT"); if (port && atoi(port) > 0) std::thread(Listen, atoi(port)).detach();
    BotUpdate(true, BotProtectToken(W(token)), val_blob);
    std::wstring said; for (; !g_quit; Sleep(500)) if (const std::wstring now = BotStatus(); now != said) { said = now; printf("%s\n", U8(now).c_str()); fflush(stdout); }   // the host's console shows it
    BotUpdate(false, L"", L""); Sleep(500); Log("bot: process exit"); _exit(0);
}
