// The program's folder and its log, for tone deaf and for paint (src/paint.cpp).
#include "common.h"
#include <cstdarg>
#include <cstdio>

static std::wstring g_name = L"tone-deaf";
void LogName(const wchar_t* name) { g_name = name; }

const std::wstring& ExeDir() {
    static const std::wstring dir = [] { wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring s = exe; return s.substr(0, s.find_last_of(L'\\')); }();
    return dir;
}

void Log(const char* fmt, ...) {
    static std::mutex m;
    char msg[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(msg, sizeof msg, fmt, ap); va_end(ap);
    SYSTEMTIME t; GetLocalTime(&t);
    std::lock_guard<std::mutex> l(m);
    const std::wstring name = ExeDir() + L"\\" + g_name, path = name + L".log";
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeLow > (4u << 20))  // keep the log small
        MoveFileExW(path.c_str(), (name + L".old.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    if (FILE* f = _wfopen(path.c_str(), L"a")) {
        fprintf(f, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, msg);
        fclose(f);
    }
}
