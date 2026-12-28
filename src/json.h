// Text and JSON helpers for the clip bot (bot.cpp) and its dashboard (dash.cpp). Everything is in a nameless namespace: each of the two has its own copy.
#pragma once
#include "common.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
// ---------------------------------------------------------------- text helpers
std::string U8(const std::wstring& w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr);
    return s;
}
std::wstring W(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), (int)w.size());
    return w;
}
std::wstring Low(std::wstring s) { for (auto& c : s) c = towlower(c); return s; }
std::wstring Trim(std::wstring s) { s.erase(0, s.find_first_not_of(L" \t\r\n")); s.erase(s.find_last_not_of(L" \t\r\n") + 1); return s; }
std::string Js(const std::string& u8) {   // quoted JSON string
    std::string o = "\"";
    for (unsigned char c : u8) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, 8, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}
std::string Jw(const std::wstring& w) { return Js(U8(w)); }
std::wstring Md(const std::wstring& s) {   // Discord markdown: clip names show as typed
    std::wstring o;
    for (wchar_t c : s) { if (wcschr(L"*_~`|>\\", c)) o += L'\\'; o += c; }
    return o;
}
std::wstring N(double x) { return std::to_wstring((long long)x); }
std::wstring F(double x, int digits) { wchar_t b[32]; swprintf(b, 32, L"%.*f", digits, x); return b; }
std::string Url(const std::wstring& w) {   // percent-encoded, for a path or a query
    std::string o;
    for (unsigned char ch : U8(w)) { if (isalnum(ch) || (ch && strchr("-_.~", ch))) o += (char)ch; else { char b[4]; snprintf(b, 4, "%%%02X", ch); o += b; } }
    return o;
}
std::wstring TempFile(const wchar_t* ext) {
    static std::atomic<int> n{0};
    wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t);
    return std::wstring(t) + L"tao-bot-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(++n) + ext;
}
std::string ReadAll(const std::wstring& p) {
    std::string o; char buf[16384];
    if (FILE* f = _wfopen(p.c_str(), L"rb")) { for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) o.append(buf, n); fclose(f); }
    return o;
}
bool WriteAll(const std::wstring& p, const std::string& s) {
    FILE* f = _wfopen(p.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
    return fclose(f) == 0 && ok;
}
uint64_t FileSize(const std::wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    return GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a) ? ((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow : 0;
}

// ---------------------------------------------------------------- JSON (just what Discord sends)
struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    std::string s; double n = 0; bool b = false;
    std::vector<J> a;
    std::vector<std::pair<std::string, J>> o;
    static const J& None() { static J z; return z; }
    const J& operator[](const char* k) const { for (auto& kv : o) if (kv.first == k) return kv.second; return None(); }
};
struct Parser {
    const char *p, *e;   // the text is a std::string, so *e is a '\0'
    bool lean = false;   // leave out the lists below: most of a match, never shown
    static bool Bulk(const std::string& k) {
        for (const char* x : {"rounds", "kills", "match_paths", "damage_matrix", "objectives", "items", "pings", "death_details", "power_up_buffs", "accolades", "custom_user_stats", "gold_sources", "friends"}) if (k == x) return true;
        return false;
    }
    void Skip() {        // one whole object or array, unread
        for (int depth = 0; p < e;) {
            char ch = *p++;
            if (ch == '"') { while (p < e && *p != '"') p += *p == '\\' ? 2 : 1; p++; }
            else if (ch == '{' || ch == '[') depth++;
            else if ((ch == '}' || ch == ']') && --depth == 0) return;
        }
        p = e;
    }
    void Ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    bool Lit(const char* w) { size_t n = strlen(w); if ((size_t)(e - p) >= n && !memcmp(p, w, n)) { p += n; return true; } return false; }
    unsigned Hex4() { unsigned v = 0; for (int i = 0; i < 4 && p < e; i++, p++) v = v * 16 + (*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10); return v; }
    std::string Str() {
        std::string o; p++;
        while (p < e && *p != '"') {
            if (*p != '\\') { o += *p++; continue; }
            if (++p >= e) break;
            char c = *p++;
            if (c == 'n') o += '\n'; else if (c == 't') o += '\t'; else if (c == 'r') o += '\r'; else if (c == 'b') o += '\b'; else if (c == 'f') o += '\f';
            else if (c != 'u') o += c;
            else {
                unsigned u = Hex4();
                if (u >= 0xD800 && u < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; u = 0x10000 + ((u - 0xD800) << 10) + (Hex4() - 0xDC00); }
                if (u < 0x80) o += (char)u;
                else if (u < 0x800) { o += (char)(0xC0 | u >> 6); o += (char)(0x80 | (u & 63)); }
                else if (u < 0x10000) { o += (char)(0xE0 | u >> 12); o += (char)(0x80 | (u >> 6 & 63)); o += (char)(0x80 | (u & 63)); }
                else { o += (char)(0xF0 | u >> 18); o += (char)(0x80 | (u >> 12 & 63)); o += (char)(0x80 | (u >> 6 & 63)); o += (char)(0x80 | (u & 63)); }
            }
        }
        p++;
        return o;
    }
    J Val(int depth = 0) {
        J v; Ws();
        if (p >= e || depth > 64) return v;
        if (*p == '{') {
            v.t = J::Obj; p++; Ws();
            while (p < e && *p == '"') {
                std::string k = Str(); Ws(); if (*p == ':') p++; Ws();
                if (lean && (*p == '[' || *p == '{') && Bulk(k)) Skip(); else v.o.emplace_back(k, Val(depth + 1));
                Ws(); if (*p == ',') p++; Ws();
            }
            p++;
        } else if (*p == '[') {
            v.t = J::Arr; p++; Ws();
            while (p < e && *p != ']') { const char* at = p; v.a.push_back(Val(depth + 1)); Ws(); if (*p == ',') p++; Ws(); if (p == at) break; }
            p++;
        } else if (*p == '"') { v.t = J::Str; v.s = Str(); }
        else if (Lit("true")) { v.t = J::Bool; v.b = true; }
        else if (Lit("false")) v.t = J::Bool;
        else if (Lit("null")) {}
        else { char* end; v.n = strtod(p, &end); v.t = J::Num; p = end > p ? end : p + 1; }
        return v;
    }
};
J ParseJson(const std::string& s, bool lean = false) { Parser ps{s.data(), s.data() + s.size(), lean}; return ps.Val(); }
}  // namespace
