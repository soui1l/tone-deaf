// paint.exe: the clip bot as a program of its own, so updating it never closes tone deaf while it records, and updating tone deaf leaves
// the bot online. It's made of the same source files as tone deaf (build.ps1); only this one, its version and its installer are its own.
// tone deaf is in the folder next door (..\tone-deaf). From there it reads the clips folder, library.db (never written) and who is signed in
// to Discord on this PC. Everything of its own is next to paint.exe: paint.ini, bot.json, riot\, cache\, paint.log, bot-profile.txt.
//   paint.exe                              the bot, until it's turned off (in its dashboard) or its installer needs the exe
//   paint.exe --shrink <in> <out> <bytes>  a copy of a clip under Discord's upload limit
//   paint.exe --gif <in> <out> <bytes>     a picture or video as a GIF under that size
//   paint.exe --card <base>                one stats card (,val ,dl), asked in base.req, answered in base.json + base.png
//   paint.exe --art <0-2> <out>            one of tone deaf's startup animations as a GIF (,art)
//   paint.exe --dashboard                  its window (dash.cpp): "paint bot" in the Start menu. Another process, so the bot stays small
//   paint.exe --riot                       sign in to Riot once, for the user's own Valorant shop
#include "app.h"
#include "library.h"
#include <algorithm>
#include <filesystem>
#include <thread>

// The shared files call these when tone deaf's window is open. There is none here.
bool AppReady() { return false; }
App& TheApp() { ExitProcess(1); }
void App::Notify(const std::wstring&, const std::wstring&) {}
bool MainWindowOpen() { return false; }
void MainWindowRefresh() {}
void MainWindowThumbChanged(const std::wstring&) {}

namespace {
constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kOldRun = L"tone deaf bot";   // the start-up entry from when the bot was part of tone deaf
#ifdef TD_SELFTEST
constexpr const wchar_t* kRun = L"paint (test copy)";   // never the installed one's
#else
constexpr const wchar_t* kRun = L"paint";
#endif

std::wstring Tone() { return NextDoor(ExeDir(), L"tone-deaf"); }
std::wstring Name(const wchar_t* what) { return BotName(Tone(), what); }
bool There(const std::wstring& f) { return GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES; }
std::wstring Get(const std::wstring& ini, const wchar_t* key, const wchar_t* section = L"Discord") {
    wchar_t v[4096]; GetPrivateProfileStringW(section, key, L"", v, 4096, ini.c_str()); return v;
}
std::wstring RunEntry(const wchar_t* name) {
    wchar_t v[MAX_PATH + 40] = L""; DWORD n = sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, name, RRF_RT_REG_SZ, nullptr, v, &n) ? L"" : v;
}
void AtSignIn(bool on) {   // starts with Windows while it's on, whether tone deaf does or not
    const std::wstring me = L"\"" + ExeDir() + L"\\paint.exe\"", now = RunEntry(kRun);
    if (on && now != me) RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRun, REG_SZ, me.c_str(), (DWORD)((me.size() + 1) * sizeof(wchar_t)));
    if (!on && now == me) RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRun);
}

// The clips folder tone deaf uses, the way LoadSettings finds it. That one also writes the file, which is tone deaf's to do.
std::wstring ClipsFolder() {
    const std::wstring ini = Tone() + L"\\tone-deaf.ini";
    std::wstring d = Get(ini, L"output_dir", L"Clips");
    if (d.empty()) d = Get(ini, L"output_dir", L"General");
    PWSTR p = nullptr;
    if (d.empty() && SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &p))) d = std::wstring(p) + L"\\tone deaf";
    CoTaskMemFree(p);
    return d;
}

// ---------------------------------------------------------------- moving in: up to 0.3.17 the bot was part of tone deaf, with its things in that folder
constexpr const wchar_t* kKeys[] = {L"clip_bot", L"clip_bot_token", L"valorant_key", L"riot_ask"};   // the token and the key stay encrypted all the way

// Copies them, once. The bot in tone deaf has closed by now, so nothing changes under it, and this one isn't online yet. False: try again.
bool Move(const std::wstring& from, const std::wstring& to, bool with_riot) {
    namespace fs = std::filesystem;
    const std::wstring old = from + L"\\tone-deaf.ini", ini = to + L"\\paint.ini";
    if (!Get(ini, L"moved").empty()) return true;
    for (const wchar_t* f : {L"\\bot.json", L"\\bot-profile.txt"}) {
        const std::wstring part = to + f + L".part";   // whole or not at all
        if (There(from + f) && (!CopyFileW((from + f).c_str(), part.c_str(), FALSE) || !MoveFileExW(part.c_str(), (to + f).c_str(), MOVEFILE_REPLACE_EXISTING))) { Log("move: couldn't copy %ls (%lu)", f + 1, GetLastError()); return false; }
    }
    if (with_riot && There(from + L"\\riot") && !There(to + L"\\riot")) {   // a browser profile. Its browser may still be closing
        std::error_code e, gone; const fs::path part = to + L"\\riot.part";
        fs::remove_all(part, gone);
        fs::copy(from + L"\\riot", part, fs::copy_options::recursive, e);
        if (!e) fs::rename(part, to + L"\\riot", e);
        if (e) { Log("move: couldn't copy the Riot sign-in (%d)", e.value()); fs::remove_all(part, gone); return false; }
    }
    for (auto k : kKeys) {
        const std::wstring v = Get(old, k);
        if (v.empty() || !Get(ini, k).empty()) continue;
        if (!WritePrivateProfileStringW(L"Discord", k, v.c_str(), ini.c_str()) || Get(ini, k) != v) { Log("move: couldn't write paint.ini (%lu)", GetLastError()); return false; }
    }
    if (!WritePrivateProfileStringW(L"Discord", L"moved", L"1", ini.c_str())) return false;
    Log("move: done");
    return true;
}

// The bot has been online from here for a while: the originals go, each only when its copy is here. Also when a tone deaf from before
// the split writes its settings back.
void Tidy(const std::wstring& from, const std::wstring& to) {
    std::error_code e;
    const std::wstring old = from + L"\\tone-deaf.ini", ini = to + L"\\paint.ini";
    for (auto k : kKeys) if (!Get(old, k).empty() && !Get(ini, k).empty()) WritePrivateProfileStringW(L"Discord", k, nullptr, old.c_str());
    if (There(to + L"\\bot.json")) DeleteFileW((from + L"\\bot.json").c_str());
    DeleteFileW((from + L"\\bot-profile.txt").c_str());   // the copy goes by itself once Discord has it
    if (There(to + L"\\riot")) std::filesystem::remove_all(from + L"\\riot", e);
    if (!_wcsicmp(RunEntry(kOldRun).c_str(), (L"\"" + from + L"\\tone-deaf.exe\" --bot").c_str())) RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kOldRun);
}

// ---------------------------------------------------------------- the bot
int64_t Changed(const std::wstring& f) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    return GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fa) ? ((int64_t)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime : 0;
}
int RunBot() {
    HANDLE quit = CreateEventW(nullptr, TRUE, FALSE, Name(L".paint").c_str());   // set by the installer
    if (!quit || GetLastError() == ERROR_ALREADY_EXISTS) return 0;   // paint is running already
    // Whoever holds the lock is the bot, so there are never two online. The one inside tone deaf (0.3.15 to 0.3.17) uses the same lock: it's asked to
    // close, and as long as this handle is open, that tone deaf doesn't start another.
    HANDLE lock = CreateMutexW(nullptr, FALSE, Name(L"").c_str());
    if (!lock) return 1;
    for (int n = 0;; n++) {
        if (HANDLE q = OpenEventW(EVENT_MODIFY_STATE, FALSE, Name(L".quit").c_str())) { SetEvent(q); CloseHandle(q); }
        const HANDLE any[] = {quit, lock};
        const DWORD w = WaitForMultipleObjects(2, any, FALSE, 1000);
        if (w == WAIT_OBJECT_0) return 0;
        if (w == WAIT_OBJECT_0 + 1 || w == WAIT_ABANDONED_0 + 1) break;
        if (!n) Log("bot: waiting for the one inside tone deaf to close");
    }
    HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 512, Name(L".status").c_str());
    auto* told = map ? (wchar_t*)MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, 512) : nullptr;
    for (int n = 0; !Move(Tone(), ExeDir(), n < 15); n++)   // half a minute for the Riot sign-in; without it, the bot asks for it again
        if (n > 20 || WaitForSingleObject(quit, 2000) == WAIT_OBJECT_0) return 1;   // never online without its giveaways and tickets
    RegisterApplicationRestart(nullptr, RESTART_NO_PATCH | RESTART_NO_REBOOT);   // Windows starts it again after a crash
    std::thread([] { BotServe(BotPipe(Tone())); }).detach();   // the dashboard
    const std::wstring ini = ExeDir() + L"\\paint.ini", tone = Tone() + L"\\tone-deaf.ini", db = Tone() + L"\\library.db";
    int64_t ini_time = Changed(ini), tone_time = Changed(tone), db_time = Changed(db);
    BotConfig c = LoadBot(ini);
    Library& lib = Library::Get();
    lib.Read(Tone(), ClipsFolder());
    bool status = Get(tone, L"rich_presence") != L"0";   // tone deaf shows the Discord status
    bool closing = false;
    for (int n = 0, off = 0, online = 0; !closing; n++) {
        if (int64_t t = Changed(ini); t != ini_time) { ini_time = t; c = LoadBot(ini); }
        const bool tone_changed = Changed(tone) != tone_time;
        if (tone_changed) { tone_time = Changed(tone); lib.clips_root = ClipsFolder(); status = Get(tone, L"rich_presence") != L"0"; }
        if (int64_t t = Changed(db); t != db_time) { db_time = t; lib.Reload(); }
        if (c.on && !c.token.empty()) off = 0;
        else if (++off > 1) break;   // twice in a row: the file could have been half written
        else ini_time = 0;
        HANDLE rec = OpenMutexW(SYNCHRONIZE, FALSE, (L"Local\\" + CopyName(Tone())).c_str());
        DiscordStatusElsewhere(rec && status);
        if (rec) CloseHandle(rec);
        if (!off) { AtSignIn(true); BotUpdate(true, c.token, c.val_key); }
        if (told) { wcsncpy(told, BotStatus().c_str(), 255); told[255] = 0; }
        if (BotOnline()) online++;
        if (online == 30 || (online > 30 && tone_changed)) Tidy(Tone(), ExeDir());   // a minute online: it works from here
        if (n == 15) SetProcessWorkingSetSizeEx(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1, 0);   // start-up memory goes back to Windows
        closing = WaitForSingleObject(quit, 2000) == WAIT_OBJECT_0;
    }
    if (!closing) AtSignIn(false);   // turned off, not just closed for an update
    BotUpdate(false, L"", L"");
    Sleep(200);   // lets it say goodbye to Discord
    Log("bot: process exit");
    return 0;
}

#ifdef TD_SELFTEST
// paint's own process next to a made-up tone deaf from before the split: it waits for the bot in there, moves in, is alone, closes for an
// update, stays off when it's turned off, and only then the originals go. The token is made up too (Discord refuses it). Needs an empty folder next door.
std::string BotProcessTest() {
    namespace fs = std::filesystem;
    const std::wstring from = Tone(), to = ExeDir(), old = from + L"\\tone-deaf.ini", ini = to + L"\\paint.ini";
    if (There(from + L"\\tone-deaf.exe")) return "there's a tone deaf next door: run this from a folder of its own";
    std::error_code e;
    auto put = [](const std::wstring& f, const std::string& s) { FILE* h = _wfopen(f.c_str(), L"wb"); if (h) { fwrite(s.data(), 1, s.size(), h); fclose(h); } };
    auto read = [](const std::wstring& f) { std::string s; if (FILE* h = _wfopen(f.c_str(), L"rb")) { char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, h)) > 0;) s.append(b, n); fclose(h); } return s; };
    auto until = [](int ms, auto&& f) { for (int i = 0; i < ms / 100; i++) { if (f()) return true; Sleep(100); } return false; };
    auto start = [&] {
        std::wstring cmd = L"\"" + to + L"\\paint.exe\"";
        STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, to.c_str(), &si, &pi)) CloseHandle(pi.hThread);
        return pi.hProcess;
    };
    auto ended = [](HANDLE p, int ms) { return WaitForSingleObject(p, ms) == WAIT_OBJECT_0; };
    auto close = [] { if (HANDLE q = OpenEventW(EVENT_MODIFY_STATE, FALSE, Name(L".paint").c_str())) { SetEvent(q); CloseHandle(q); } };
    auto says = [] {
        std::wstring s;
        HANDLE map = OpenFileMappingW(FILE_MAP_READ, FALSE, Name(L".status").c_str());
        if (auto* t = map ? (const wchar_t*)MapViewOfFile(map, FILE_MAP_READ, 0, 0, 512) : nullptr) { s.assign(t, wcsnlen(t, 255)); UnmapViewOfFile(t); }
        if (map) CloseHandle(map);
        return s;
    };
    fs::remove_all(from, e); fs::remove_all(to + L"\\riot", e);
    for (auto f : {L"\\paint.ini", L"\\bot.json", L"\\bot-profile.txt"}) DeleteFileW((to + f).c_str());
    fs::create_directories(from + L"\\riot\\EBWebView\\Default", e);
    const std::string json = R"({"guilds":["1"],"giveaways":{"77":{"guild":"1","channel":"2","host":"3","dm":"","prize":"a caf\u00e9","winners":1,"ends":4102444800,"in":["5"]}},"panels":{"78":{"guild":"1","category":"9","mods":["6"],"kinds":[{"name":"Help","text":"x"}]}},"hubs":{"1":{"channel":"10","category":"11","panel":"12"}}})";
    const std::string profile = "/users/@me {\"bio\":\"\"}\n", db = "# TAO library\n", cookies = "not really cookies";
    put(from + L"\\bot.json", json); put(from + L"\\bot-profile.txt", profile); put(from + L"\\library.db", db); put(from + L"\\riot\\EBWebView\\Default\\Cookies", cookies);
    const std::wstring token = BotProtectToken(L"MTU4.abc.def"), key = BotProtectToken(L"HDEV-made-up");
    const std::pair<const wchar_t*, std::wstring> was[] = {{L"clip_bot", L"1"}, {L"clip_bot_token", token}, {L"valorant_key", key}, {L"riot_ask", L"0"}};
    for (auto& [k, v] : was) WritePrivateProfileStringW(L"Discord", k, v.c_str(), old.c_str());
    WritePrivateProfileStringW(L"Clips", L"output_dir", (from + L"\\clips").c_str(), old.c_str());
    auto same = [&](const std::wstring& dir, const std::wstring& file) {   // what's missing or different there, "" = nothing
        std::string bad;
        for (auto& [k, v] : was) if (Get(file, k) != v) bad += "a setting ";
        if (read(dir + L"\\bot.json") != json) bad += "bot.json ";
        if (read(dir + L"\\bot-profile.txt") != profile) bad += "bot-profile.txt ";
        if (read(dir + L"\\riot\\EBWebView\\Default\\Cookies") != cookies) bad += "the Riot sign-in ";
        return bad;
    };

    HANDLE theirs = CreateMutexW(nullptr, TRUE, Name(L"").c_str()), asked = CreateEventW(nullptr, TRUE, FALSE, Name(L".quit").c_str());   // the bot inside tone deaf, online
    HANDLE one = start();
    std::string bad;
    if (!ended(asked, 5000)) bad = "it didn't ask the bot inside tone deaf to close";
    else if (Sleep(2500); There(ini) || !says().empty()) bad = "it didn't wait for the bot inside tone deaf";
    ReleaseMutex(theirs); CloseHandle(theirs); CloseHandle(asked);
    if (bad.empty() && !until(25000, [&] { return says().find(L"token doesn't work") != std::wstring::npos; })) bad = "no word from Discord through paint";
    if (bad.empty()) if (bad = same(to, ini); !bad.empty()) bad = "didn't move: " + bad;
    if (bad.empty()) if (bad = same(from, old); !bad.empty()) bad = "the original went too early: " + bad;
    if (bad.empty() && RunEntry(kRun) != L"\"" + to + L"\\paint.exe\"") bad = "it wouldn't start with Windows";
    HANDLE two = start();
    if (bad.empty() && (!ended(two, 5000) || ended(one, 0))) bad = "a second one didn't leave it to the first";
    put(to + L"\\bot.json", "{\"guilds\":[\"2\"]}");
    close();
    if (bad.empty() && !ended(one, 5000)) bad = "it didn't close for an update";
    if (bad.empty() && RunEntry(kRun).empty()) bad = "closing for an update took it out of Windows' start-up";
    CloseHandle(one); one = start();
    if (bad.empty() && !until(25000, [&] { return says().find(L"token doesn't work") != std::wstring::npos; })) bad = "it didn't come back after an update";
    if (bad.empty() && read(to + L"\\bot.json").find("\"2\"") == std::string::npos) bad = "it moved in a second time, over newer giveaways";
    WritePrivateProfileStringW(L"Discord", L"clip_bot", L"0", ini.c_str());
    if (bad.empty() && (!ended(one, 9000) || !RunEntry(kRun).empty())) bad = "it didn't stop when it was turned off";
    close();
    Tidy(from, to);
    for (auto k : kKeys) if (bad.empty() && !Get(old, k).empty()) bad = "an old setting stayed behind";
    if (bad.empty() && (There(from + L"\\bot.json") || There(from + L"\\riot") || There(from + L"\\bot-profile.txt"))) bad = "the originals stayed behind";
    if (bad.empty() && (Get(old, L"output_dir", L"Clips") != from + L"\\clips" || read(from + L"\\library.db") != db)) bad = "it touched what is tone deaf's";
    if (bad.empty() && (Get(ini, L"clip_bot_token") != token || !There(to + L"\\riot"))) bad = "tidying up took the new copy";
    for (HANDLE p : {one, two}) { if (!ended(p, 3000)) TerminateProcess(p, 1); CloseHandle(p); }
    AtSignIn(false);
    fs::remove_all(from, e); fs::remove_all(to + L"\\riot", e);
    for (auto f : {L"\\paint.ini", L"\\bot.json", L"\\bot-profile.txt"}) DeleteFileW((to + f).c_str());
    return bad;
}
#endif
}  // namespace

std::wstring ToneDeafDir() { return There(Tone()) ? Tone() : ExeDir(); }

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    LogName(L"paint");
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const std::wstring mode = argc > 1 ? argv[1] : L"";
    if (mode.empty()) return RunBot();
#ifdef TD_SELFTEST
    if ((mode == L"--selftest-bot" || mode == L"--selftest-botprocess") && argc > 2) {   // the first connects to nothing
        std::string bad = mode == L"--selftest-bot" ? BotServerTest() : BotProcessTest();
        if (FILE* f = _wfopen(argv[2], L"wb")) { fprintf(f, "%s\n", bad.empty() ? "PASS" : ("FAIL " + bad).c_str()); fclose(f); }
        return bad.empty() ? 0 : 1;
    }
#endif
    // the short jobs: each in a process of its own (Bot::Helper), so its memory goes back when it's done
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    MFStartup(MF_VERSION);
#ifdef TD_SELFTEST
    if (mode == L"--selftest-dash" && argc > 3) {   // <answer file> <folder for pictures>
        const std::string bad = DashTest(argv[3]);
        if (FILE* f = _wfopen(argv[2], L"wb")) { fprintf(f, "%s\n", bad.empty() ? "PASS" : ("FAIL " + bad).c_str()); fclose(f); }
        return bad.empty() ? 0 : 1;
    }
#endif
    if (mode == L"--dashboard") return Dashboard();
    int rc = mode == L"--shrink" && argc > 4 ? ShrinkClip(argv[2], argv[3], _wtof(argv[4]))
           : mode == L"--gif" && argc > 4 ? MakeGif(argv[2], argv[3], _wtof(argv[4]))
           : mode == L"--art" && argc > 3 ? MakeArt(_wtoi(argv[2]), argv[3], 9.5e6)
           : mode == L"--riot" ? BotRiotSignIn()
           : mode == L"--card" && argc > 2 ? BotCard(argv[2], LoadBot(ExeDir() + L"\\paint.ini").val_key) : 2;
    MFShutdown();
    return rc;
}
