// What win.h promises, on Linux: files, time, short jobs, HTTPS and the WebSocket (libcurl), SHA-256 (OpenSSL).
#include "win.h"
#include <atomic>
#include <cerrno>
#include <chrono>
#include <curl/curl.h>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <fnmatch.h>
#include <map>
#include <memory>
#include <mutex>
#include <openssl/evp.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>
extern char** environ;

// ---------------------------------------------------------------- text
int MultiByteToWideChar(UINT, DWORD, const char* s, int n, wchar_t* out, int size) {
    int o = 0; const auto* p = (const unsigned char*)s; const auto* e = p + n;
    while (p < e) {
        uint32_t c = *p++; int more = c < 0x80 ? 0 : c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 ? 1 : -1;
        if (more < 0 || c >= 0xF5) c = 0xFFFD;
        else if (more) { c &= 0x3F >> more; for (; more && p < e && (*p & 0xC0) == 0x80; more--) c = c << 6 | (*p++ & 0x3F); if (more || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) c = 0xFFFD; }
        if (out) { if (o >= size) return 0; out[o] = (wchar_t)c; }
        o++;
    }
    return o;
}
int WideCharToMultiByte(UINT, DWORD, const wchar_t* w, int n, char* out, int size, const char*, BOOL*) {
    int o = 0; if (n < 0) n = (int)wcslen(w) + 1;
    for (int i = 0; i < n; i++) {
        uint32_t c = (uint32_t)w[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && (uint32_t)w[i + 1] >= 0xDC00 && (uint32_t)w[i + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + ((uint32_t)w[++i] - 0xDC00);   // halves, from a text written for Windows
        if (c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) c = 0xFFFD;
        char b[4]; int k = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        if (k == 1) b[0] = (char)c; else { for (int j = k - 1; j > 0; j--) { b[j] = (char)(0x80 | (c & 0x3F)); c >>= 6; } b[0] = (char)((0xF00 >> k) | c); }
        if (out) { if (o + k > size) return 0; memcpy(out + o, b, k); }
        o += k;
    }
    return o;
}
static std::string U(const wchar_t* w) { std::string s(WideCharToMultiByte(0, 0, w, (int)wcslen(w), nullptr, 0, nullptr, nullptr), '\0'); WideCharToMultiByte(0, 0, w, (int)wcslen(w), s.data(), (int)s.size(), nullptr, nullptr); return s; }
static std::wstring Wd(const std::string& s) { std::wstring w(MultiByteToWideChar(0, 0, s.data(), (int)s.size(), nullptr, 0), L'\0'); MultiByteToWideChar(0, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
static thread_local DWORD t_err = 0;
static BOOL Did(bool ok) { if (!ok) t_err = (DWORD)errno; return ok; }
DWORD GetLastError() { return t_err; }
static DWORD Put(const std::wstring& v, wchar_t* out, DWORD size) { if (!out || !size) return (DWORD)v.size() + 1; const size_t n = std::min<size_t>(v.size(), size - 1); wmemcpy(out, v.data(), n); out[n] = 0; return (DWORD)n; }
const wchar_t* _wgetenv(const wchar_t* name) { static std::mutex m; static std::map<std::wstring, std::wstring> all; const char* v = getenv(U(name).c_str()); if (!v) return nullptr; std::lock_guard<std::mutex> l(m); return (all[name] = Wd(v)).c_str(); }
DWORD GetEnvironmentVariableW(const wchar_t* name, wchar_t* out, DWORD size) { const char* v = getenv(U(name).c_str()); return v ? Put(Wd(v), out, size) : 0; }

// ---------------------------------------------------------------- time. A FILETIME counts 100 ns from 1601
static int64_t Ticks(int64_t sec, int64_t nsec) { return (sec + 11644473600LL) * 10000000 + nsec / 100; }
static FILETIME Ft(int64_t t) { return {(DWORD)t, (DWORD)(t >> 32)}; }
static int64_t T(const FILETIME& f) { return ((int64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; }
void GetLocalTime(SYSTEMTIME* o) { timespec n; clock_gettime(CLOCK_REALTIME, &n); tm t; localtime_r(&n.tv_sec, &t); *o = {(WORD)(t.tm_year + 1900), (WORD)(t.tm_mon + 1), (WORD)t.tm_wday, (WORD)t.tm_mday, (WORD)t.tm_hour, (WORD)t.tm_min, (WORD)t.tm_sec, (WORD)(n.tv_nsec / 1000000)}; }
void GetSystemTimeAsFileTime(FILETIME* t) { timespec n; clock_gettime(CLOCK_REALTIME, &n); *t = Ft(Ticks(n.tv_sec, n.tv_nsec)); }
BOOL FileTimeToLocalFileTime(const FILETIME* in, FILETIME* out) { const time_t s = T(*in) / 10000000 - 11644473600LL; tm t; localtime_r(&s, &t); *out = Ft(T(*in) + t.tm_gmtoff * 10000000LL); return TRUE; }
BOOL FileTimeToSystemTime(const FILETIME* in, SYSTEMTIME* o) { const time_t s = T(*in) / 10000000 - 11644473600LL; tm t; gmtime_r(&s, &t); *o = {(WORD)(t.tm_year + 1900), (WORD)(t.tm_mon + 1), (WORD)t.tm_wday, (WORD)t.tm_mday, (WORD)t.tm_hour, (WORD)t.tm_min, (WORD)t.tm_sec, (WORD)(T(*in) / 10000 % 1000)}; return TRUE; }
ULONGLONG GetTickCount64() { timespec n; clock_gettime(CLOCK_MONOTONIC, &n); return (ULONGLONG)n.tv_sec * 1000 + n.tv_nsec / 1000000; }
void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// ---------------------------------------------------------------- files
std::string Path(const wchar_t* p) { std::string s = U(p); for (char& c : s) if (c == '\\') c = '/'; return s; }
FILE* _wfopen(const wchar_t* p, const wchar_t* mode) { FILE* f = fopen(Path(p).c_str(), (U(mode) + "e").c_str()); Did(f != nullptr); return f; }
BOOL DeleteFileW(const wchar_t* p) { return Did(!unlink(Path(p).c_str())); }
BOOL RemoveDirectoryW(const wchar_t* p) { return Did(!rmdir(Path(p).c_str())); }
BOOL MoveFileExW(const wchar_t* from, const wchar_t* to, DWORD) { return Did(!rename(Path(from).c_str(), Path(to).c_str())); }
BOOL CopyFileW(const wchar_t* from, const wchar_t* to, BOOL there) { std::error_code e; return std::filesystem::copy_file(Path(from), Path(to), there ? std::filesystem::copy_options::none : std::filesystem::copy_options::overwrite_existing, e) && !e; }
BOOL CreateDirectoryW(const wchar_t* p, void*) { return Did(!mkdir(Path(p).c_str(), 0700)); }
static bool Stat(const std::string& p, WIN32_FILE_ATTRIBUTE_DATA* o) {
    struct stat s; if (stat(p.c_str(), &s)) return Did(false);
    const FILETIME t = Ft(Ticks(s.st_mtim.tv_sec, s.st_mtim.tv_nsec)); *o = {S_ISDIR(s.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, t, t, t, (DWORD)((uint64_t)s.st_size >> 32), (DWORD)s.st_size}; return true;
}
DWORD GetFileAttributesW(const wchar_t* p) { WIN32_FILE_ATTRIBUTE_DATA a; return Stat(Path(p), &a) ? a.dwFileAttributes : INVALID_FILE_ATTRIBUTES; }
BOOL GetFileAttributesExW(const wchar_t* p, int, void* out) { return Stat(Path(p), (WIN32_FILE_ATTRIBUTE_DATA*)out); }
struct Find { DIR* d; std::string dir, what; };
BOOL FindNextFileW(HANDLE h, WIN32_FIND_DATAW* o) {
    auto* f = (Find*)h;
    while (dirent* e = readdir(f->d)) {
        WIN32_FILE_ATTRIBUTE_DATA a; if (fnmatch(f->what.c_str(), e->d_name, FNM_CASEFOLD) || !Stat(f->dir + e->d_name, &a)) continue;
        *o = {a.dwFileAttributes, a.ftLastWriteTime, a.nFileSizeHigh, a.nFileSizeLow, {}}; Put(Wd(e->d_name), o->cFileName, 256); return TRUE;
    }
    return FALSE;
}
BOOL FindClose(HANDLE h) { auto* f = (Find*)h; closedir(f->d); delete f; return TRUE; }
HANDLE FindFirstFileW(const wchar_t* pattern, WIN32_FIND_DATAW* o) {
    const std::string p = Path(pattern); const size_t cut = p.rfind('/') + 1; DIR* d = opendir(cut ? p.substr(0, cut).c_str() : "."); if (!d) { Did(false); return INVALID_HANDLE_VALUE; }
    auto* f = new Find{d, p.substr(0, cut), p.substr(cut)}; if (FindNextFileW(f, o)) return f; FindClose(f); return INVALID_HANDLE_VALUE;
}
struct Handle { int fd = -1; pid_t pid = 0; bool ended = false; DWORD code = 0; };
HANDLE CreateFileW(const wchar_t* p, DWORD, DWORD, void*, DWORD, DWORD, void*) { const int fd = open(Path(p).c_str(), O_RDONLY | O_CLOEXEC); if (fd < 0) { Did(false); return INVALID_HANDLE_VALUE; } return new Handle{fd}; }
BOOL ReadFile(HANDLE h, void* to, DWORD n, DWORD* got, void*) { const ssize_t r = read(((Handle*)h)->fd, to, n); *got = r < 0 ? 0 : (DWORD)r; return Did(r >= 0); }
BOOL CloseHandle(HANDLE h) { if (!h || h == INVALID_HANDLE_VALUE) return FALSE; auto* x = (Handle*)h; if (x->fd >= 0) close(x->fd); delete x; return TRUE; }
static std::string Home() { if (const char* h = getenv("PAINT_HOME")) return h; char b[4096]; const ssize_t n = readlink("/proc/self/exe", b, sizeof b); std::string s(b, n > 0 ? n : 0); return s.substr(0, s.rfind('/')); }
DWORD GetTempPathW(DWORD size, wchar_t* out) { const char* t = getenv("TMPDIR"); std::wstring s = Wd(t && *t ? t : "/tmp"); if (s.back() != L'/') s += L'/'; return Put(s, out, size); }
DWORD GetModuleFileNameW(void*, wchar_t* out, DWORD size) { std::wstring s = Wd(Home() + "/paint-server"); for (auto& c : s) if (c == L'/') c = L'\\'; return Put(s, out, size); }

// ---------------------------------------------------------------- paint.ini
static std::mutex g_ini;
static std::string TrimA(std::string s) { s.erase(0, s.find_first_not_of(" \t\r\n")); s.erase(s.find_last_not_of(" \t\r\n") + 1); return s; }
static std::vector<std::string> Rows(const std::string& file) { std::vector<std::string> v; if (FILE* f = fopen(file.c_str(), "re")) { std::string s; for (int c; (c = fgetc(f)) != EOF;) if (c == '\n') { v.push_back(s); s.clear(); } else s += (char)c; if (!s.empty()) v.push_back(s); fclose(f); } return v; }
static bool Is(const std::string& row, const std::string& key) { const size_t e = row.find('='); return e != std::string::npos && !strcasecmp(TrimA(row.substr(0, e)).c_str(), key.c_str()); }
DWORD GetPrivateProfileStringW(const wchar_t* section, const wchar_t* key, const wchar_t* def, wchar_t* out, DWORD size, const wchar_t* file) {
    std::lock_guard<std::mutex> l(g_ini); const std::string in = "[" + U(section) + "]", k = U(key); bool here = false;
    for (auto& r : Rows(Path(file))) { const std::string t = TrimA(r); if (!t.empty() && t[0] == '[') here = !strcasecmp(t.c_str(), in.c_str()); else if (here && Is(r, k)) return Put(Wd(TrimA(r.substr(r.find('=') + 1))), out, size); }
    return Put(def ? def : L"", out, size);
}
UINT GetPrivateProfileIntW(const wchar_t* section, const wchar_t* key, int def, const wchar_t* file) { wchar_t v[32]; return GetPrivateProfileStringW(section, key, L"", v, 32, file) ? (UINT)_wtoi(v) : (UINT)def; }
BOOL WritePrivateProfileStringW(const wchar_t* section, const wchar_t* key, const wchar_t* value, const wchar_t* file) {
    std::lock_guard<std::mutex> l(g_ini); const std::string p = Path(file), in = "[" + U(section) + "]", k = U(key), row = value ? k + "=" + U(value) : ""; auto v = Rows(p); size_t at = 0;
    while (at < v.size() && strcasecmp(TrimA(v[at]).c_str(), in.c_str())) at++;
    if (at == v.size()) { if (!value) return TRUE; v.push_back(in); v.push_back(row); }
    else { size_t i = ++at; while (i < v.size() && TrimA(v[i])[0] != '[' && !Is(v[i], k)) i++; const bool found = i < v.size() && Is(v[i], k); if (found && value) v[i] = row; else if (found) v.erase(v.begin() + i); else if (value) v.insert(v.begin() + at, row); }
    FILE* f = fopen((p + ".part").c_str(), "we"); if (!f) return Did(false); bool ok = true; for (auto& r : v) ok = fprintf(f, "%s\n", r.c_str()) > 0 && ok; ok = !fclose(f) && ok; chmod((p + ".part").c_str(), 0600);
    return Did(ok && !rename((p + ".part").c_str(), p.c_str()));
}

// ---------------------------------------------------------------- the short jobs
BOOL CreateProcessW(const wchar_t*, wchar_t* cmd, void*, void*, BOOL, DWORD, void*, const wchar_t*, STARTUPINFOW*, PROCESS_INFORMATION* pi) {
    std::vector<std::string> a; std::string s = U(cmd), w; bool quoted = false, any = false;
    for (char c : s + " ") if (c == '"') { quoted = !quoted; any = true; } else if (c == ' ' && !quoted) { if (any) a.push_back(w); w.clear(); any = false; } else { w += c; any = true; }
    if (a.empty()) return FALSE;
    const char* start = getenv("PAINT_START"); a[0] = start ? start : Path(Wd(a[0]).c_str());   // start.sh: this program with the libraries it came with
    std::vector<char*> v; for (auto& x : a) v.push_back(x.data()); v.push_back(nullptr); pid_t pid;
    if (const int e = posix_spawn(&pid, v[0], nullptr, nullptr, v.data(), environ)) { t_err = (DWORD)e; return FALSE; }
    setpriority(PRIO_PROCESS, (id_t)pid, 10); *pi = {new Handle{-1, pid}, nullptr, (DWORD)pid, 0}; return TRUE;
}
DWORD WaitForSingleObject(HANDLE h, DWORD ms) {
    auto* x = (Handle*)h; const ULONGLONG end = GetTickCount64() + ms;
    for (;;) { int st = 0; if (x->ended || waitpid(x->pid, &st, WNOHANG) != 0) { if (!x->ended) { x->ended = true; x->code = WIFEXITED(st) ? (DWORD)WEXITSTATUS(st) : 1; } return WAIT_OBJECT_0; } if (GetTickCount64() >= end) return WAIT_TIMEOUT; Sleep(20); }
}
BOOL GetExitCodeProcess(HANDLE h, DWORD* code) { *code = ((Handle*)h)->code; return TRUE; }
BOOL TerminateProcess(HANDLE h, UINT) { auto* x = (Handle*)h; if (!x->ended) { kill(x->pid, SIGKILL); WaitForSingleObject(h, 5000); } return TRUE; }

// ---------------------------------------------------------------- base64, SHA-256
static BOOL From64(const std::string& in, BYTE* out, DWORD* size) {
    std::string o; uint32_t b = 0; int n = 0;
    for (unsigned char c : in) { const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; if (v < 0) { if (c == '=' || isspace(c)) continue; return FALSE; } b = b << 6 | (uint32_t)v; if ((n += 6) >= 8) { n -= 8; o += (char)(b >> n & 255); } }
    if (out) { if (*size < o.size()) return FALSE; memcpy(out, o.data(), o.size()); } *size = (DWORD)o.size(); return TRUE;
}
static std::string To64(const BYTE* p, DWORD n) { std::string o(4 * ((n + 2) / 3) + 1, '\0'); o.resize((size_t)EVP_EncodeBlock((BYTE*)o.data(), p, (int)n)); return o; }
BOOL CryptStringToBinaryW(const wchar_t* s, DWORD n, DWORD, BYTE* out, DWORD* size, DWORD*, DWORD*) { return From64(U(n ? std::wstring(s, n).c_str() : s), out, size); }
BOOL CryptStringToBinaryA(const char* s, DWORD n, DWORD, BYTE* out, DWORD* size, DWORD*, DWORD*) { return From64(n ? std::string(s, n) : std::string(s), out, size); }
template <class C> static BOOL Give(const std::string& o, C* out, DWORD* size) { if (!out) { *size = (DWORD)o.size() + 1; return TRUE; } if (*size < o.size() + 1) return FALSE; std::copy(o.begin(), o.end(), out); out[o.size()] = 0; *size = (DWORD)o.size(); return TRUE; }
BOOL CryptBinaryToStringW(const BYTE* p, DWORD n, DWORD, wchar_t* out, DWORD* size) { return Give(To64(p, n), out, size); }
BOOL CryptBinaryToStringA(const BYTE* p, DWORD n, DWORD, char* out, DWORD* size) { return Give(To64(p, n), out, size); }
static BOOL Same(DATA_BLOB* in, DATA_BLOB* out) { out->cbData = in->cbData; out->pbData = (BYTE*)malloc(in->cbData + 1); memcpy(out->pbData, in->pbData, in->cbData); return TRUE; }
BOOL CryptProtectData(DATA_BLOB* in, const wchar_t*, void*, void*, void*, DWORD, DATA_BLOB* out) { return Same(in, out); }
BOOL CryptUnprotectData(DATA_BLOB* in, void*, void*, void*, void*, DWORD, DATA_BLOB* out) { return Same(in, out); }
BOOL CryptHashCertificate2(const wchar_t*, DWORD, void*, const BYTE* p, DWORD n, BYTE* out, DWORD* size) { unsigned k = 0; return *size >= 32 && EVP_Digest(p, n, out, &k, EVP_sha256(), nullptr) && (*size = k); }

// ---------------------------------------------------------------- HTTPS. A handle is a number, so using one that another thread just closed is an error and not a crash, as on Windows
struct Session { std::string agent; std::mutex m; std::vector<CURL*> idle; ~Session() { for (CURL* c : idle) curl_easy_cleanup(c); } };   // idle: their connections stay open for the next request
struct Net {
    std::shared_ptr<Session> ses; std::string host; INTERNET_PORT port = 443;
    std::string verb, path, headers, body, answer; size_t at = 0; int connect = 15000, receive = 60000; bool follow = true, insecure = false, ws = false; long code = 0;
    CURL* c = nullptr; std::mutex m; std::atomic<bool> shut{false}; curl_socket_t sock = -1; USHORT status = 0;   // a WebSocket
    ~Net() { if (c) curl_easy_cleanup(c); }
};
static std::mutex g_nm; static std::map<uintptr_t, std::shared_ptr<Net>> g_nets; static uintptr_t g_next = 1;
static HINTERNET Keep(std::shared_ptr<Net> n) { std::lock_guard<std::mutex> l(g_nm); g_nets[g_next] = std::move(n); return (HINTERNET)g_next++; }
static std::shared_ptr<Net> At(HINTERNET h) { std::lock_guard<std::mutex> l(g_nm); auto it = g_nets.find((uintptr_t)h); return it == g_nets.end() ? nullptr : it->second; }
HINTERNET WinHttpOpen(const wchar_t* agent, DWORD, const wchar_t*, const wchar_t*, DWORD) { static const CURLcode once = curl_global_init(CURL_GLOBAL_DEFAULT); (void)once; auto n = std::make_shared<Net>(); n->ses = std::make_shared<Session>(); n->ses->agent = U(agent); return Keep(n); }
HINTERNET WinHttpConnect(HINTERNET ses, const wchar_t* host, INTERNET_PORT port, DWORD) { auto s = At(ses); if (!s) return nullptr; auto n = std::make_shared<Net>(); n->ses = s->ses; n->host = U(host); n->port = port; return Keep(n); }
HINTERNET WinHttpOpenRequest(HINTERNET con, const wchar_t* verb, const wchar_t* path, const wchar_t*, const wchar_t*, const wchar_t**, DWORD) { auto c = At(con); if (!c) return nullptr; auto n = std::make_shared<Net>(); n->ses = c->ses; n->host = c->host; n->port = c->port; n->verb = U(verb); n->path = U(path); return Keep(n); }
BOOL WinHttpSetTimeouts(HINTERNET h, int, int connect, int, int receive) { auto n = At(h); if (!n) return FALSE; n->connect = connect; n->receive = receive; return TRUE; }
BOOL WinHttpSetOption(HINTERNET h, DWORD option, void*, DWORD) { auto n = At(h); if (!n) return FALSE; if (option == WINHTTP_OPTION_SECURITY_FLAGS) n->insecure = true; if (option == WINHTTP_OPTION_DISABLE_FEATURE) n->follow = false; if (option == WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET) n->ws = true; return TRUE; }
BOOL WinHttpSendRequest(HINTERNET h, const wchar_t* headers, DWORD, void* body, DWORD size, DWORD total, DWORD_PTR) { auto n = At(h); if (!n) return FALSE; if (headers) n->headers = U(headers); n->body.reserve(total); n->body.assign((const char*)body, body ? size : 0); return TRUE; }
BOOL WinHttpWriteData(HINTERNET h, const void* p, DWORD size, DWORD* done) { auto n = At(h); if (!n) return FALSE; n->body.append((const char*)p, size); *done = size; return TRUE; }   // ponytail: a file is held in memory while it goes out; here that's a card or a GIF, 9.5 MB at most
static size_t Take(char* p, size_t, size_t k, void* to) { auto* n = (Net*)to; if (n->answer.size() + k > (33u << 20)) return 0; n->answer.append(p, k); return k; }
BOOL WinHttpReceiveResponse(HINTERNET h, void*) {
    auto n = At(h); if (!n) return FALSE; CURL* c = nullptr;
    { std::lock_guard<std::mutex> l(n->ses->m); if (!n->ws && !n->ses->idle.empty()) { c = n->ses->idle.back(); n->ses->idle.pop_back(); } }
    if (!c && !(c = curl_easy_init())) return FALSE;
    curl_easy_reset(c); curl_slist* hd = curl_slist_append(nullptr, "Expect:"); const std::string& s = n->headers;
    for (size_t a = 0; a < s.size();) { const size_t e = std::min(s.find("\r\n", a), s.size()); if (e > a) hd = curl_slist_append(hd, s.substr(a, e - a).c_str()); a = e + 2; }
    curl_easy_setopt(c, CURLOPT_URL, ((n->ws ? "wss://" : "https://") + n->host + (n->port == 443 ? "" : ":" + std::to_string(n->port)) + n->path).c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, n->ses->agent.c_str()); curl_easy_setopt(c, CURLOPT_HTTPHEADER, hd); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L); curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, (long)n->connect); curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, n->ws ? "wss" : "https"); curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");
    if (const char* ca = getenv("PAINT_CA")) curl_easy_setopt(c, CURLOPT_CAINFO, ca);
    if (n->insecure) { curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L); curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L); }
    CURLcode rc;
    if (n->ws) { curl_easy_setopt(c, CURLOPT_CONNECT_ONLY, 2L); rc = curl_easy_perform(c); }
    else {
        curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, ""); curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, n->follow ? 1L : 0L); curl_easy_setopt(c, CURLOPT_MAXREDIRS, 10L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, (long)std::max(1, n->receive / 1000));
        if (n->verb != "GET") { curl_easy_setopt(c, CURLOPT_POSTFIELDS, n->body.data()); curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)n->body.size()); curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, n->verb.c_str()); }
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, Take); curl_easy_setopt(c, CURLOPT_WRITEDATA, n.get()); n->answer.clear(); n->at = 0; rc = curl_easy_perform(c);
    }
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &n->code); curl_easy_setopt(c, CURLOPT_HTTPHEADER, nullptr); curl_slist_free_all(hd); n->body = {};
    if (n->ws) { n->c = c; curl_easy_getinfo(c, CURLINFO_ACTIVESOCKET, &n->sock); return rc == CURLE_OK && n->code == 101; }
    { std::lock_guard<std::mutex> l(n->ses->m); if (rc == CURLE_OK && n->ses->idle.size() < 6) { n->ses->idle.push_back(c); c = nullptr; } } if (c) curl_easy_cleanup(c);
    return rc == CURLE_OK;
}
BOOL WinHttpQueryHeaders(HINTERNET h, DWORD, const wchar_t*, void* out, DWORD*, DWORD*) { auto n = At(h); if (!n) return FALSE; *(DWORD*)out = (DWORD)n->code; return TRUE; }   // only ever asked for the status code
BOOL WinHttpQueryDataAvailable(HINTERNET h, DWORD* k) { auto n = At(h); if (!n) return FALSE; *k = (DWORD)(n->answer.size() - n->at); return TRUE; }
BOOL WinHttpReadData(HINTERNET h, void* to, DWORD size, DWORD* got) { auto n = At(h); if (!n) return FALSE; *got = (DWORD)std::min<size_t>(size, n->answer.size() - n->at); memcpy(to, n->answer.data() + n->at, *got); n->at += *got; return TRUE; }
BOOL WinHttpCloseHandle(HINTERNET h) {
    std::shared_ptr<Net> n; { std::lock_guard<std::mutex> l(g_nm); auto it = g_nets.find((uintptr_t)h); if (it == g_nets.end()) return FALSE; n = it->second; g_nets.erase(it); }
    n->shut = true; if (n->ws && n->sock >= 0) shutdown(n->sock, SHUT_RDWR);   // whoever is waiting on it wakes up
    return TRUE;
}

// ---------------------------------------------------------------- the WebSocket: one thread listens, others send, and curl wants one at a time
HINTERNET WinHttpWebSocketCompleteUpgrade(HINTERNET h, DWORD_PTR) { auto r = At(h); if (!r || !r->c) return nullptr; auto n = std::make_shared<Net>(); n->ses = r->ses; n->ws = true; std::swap(n->c, r->c); std::swap(n->sock, r->sock); return Keep(n); }
static bool Ready(Net& n, short what, int ms) { pollfd p{n.sock, what, 0}; poll(&p, 1, ms); return !n.shut; }
DWORD WinHttpWebSocketSend(HINTERNET h, WINHTTP_WEB_SOCKET_BUFFER_TYPE, void* p, DWORD size) {
    auto n = At(h); if (!n) return 1; size_t at = 0; const ULONGLONG end = GetTickCount64() + 15000;
    while (at < size) {
        size_t k = 0; CURLcode rc; { std::lock_guard<std::mutex> l(n->m); rc = curl_ws_send(n->c, (const char*)p + at, size - at, &k, 0, CURLWS_TEXT); } at += k;
        if (rc != CURLE_OK && rc != CURLE_AGAIN) return 1; if (at < size && (GetTickCount64() > end || !Ready(*n, POLLOUT, 200))) return 1;
    }
    return NO_ERROR;
}
DWORD WinHttpWebSocketReceive(HINTERNET h, void* to, DWORD size, DWORD* got, WINHTTP_WEB_SOCKET_BUFFER_TYPE* type) {
    auto n = At(h); if (!n) return 1;
    while (!n->shut) {
        size_t k = 0; const curl_ws_frame* f = nullptr; int flags = 0; curl_off_t left = 0; CURLcode rc;
        { std::lock_guard<std::mutex> l(n->m); rc = curl_ws_recv(n->c, to, size, &k, &f); if (f) { flags = f->flags; left = f->bytesleft; } }
        if (rc == CURLE_AGAIN) { if (!Ready(*n, POLLIN, 1000)) return 1; continue; }
        if (rc != CURLE_OK || !f) return 1;
        if (flags & CURLWS_CLOSE) { if (k >= 2) n->status = (USHORT)(((BYTE*)to)[0] << 8 | ((BYTE*)to)[1]); *got = 0; *type = WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE; return NO_ERROR; }
        if (flags & (CURLWS_PING | CURLWS_PONG)) continue;   // curl answers those itself
        *got = (DWORD)k; *type = left || (flags & CURLWS_CONT) ? WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE : WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE; return NO_ERROR;
    }
    return 1;
}
DWORD WinHttpWebSocketQueryCloseStatus(HINTERNET h, USHORT* status, void*, DWORD, DWORD* got) { auto n = At(h); if (!n) return 1; *status = n->status; *got = 0; return NO_ERROR; }
