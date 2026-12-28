// paint.ini: what the bot, tone deaf's settings page and the dashboard share about it. The token and the key are encrypted for this Windows user (DPAPI);
// on a server (src/server) that's only a way to write them down.
#include "json.h"
#include <wincrypt.h>

std::string BotUnprotectToken(const std::wstring& blob) {
    if (blob.rfind(L"dpapi:", 0) != 0) return "";
    DWORD n = 0;
    std::wstring b64 = blob.substr(6);
    if (!CryptStringToBinaryW(b64.c_str(), 0, CRYPT_STRING_BASE64, nullptr, &n, nullptr, nullptr)) return "";
    std::vector<BYTE> raw(n);
    if (!CryptStringToBinaryW(b64.c_str(), 0, CRYPT_STRING_BASE64, raw.data(), &n, nullptr, nullptr)) return "";
    DATA_BLOB in{n, raw.data()}, out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return "";
    std::string t((char*)out.pbData, out.cbData);
    SecureZeroMemory(out.pbData, out.cbData); LocalFree(out.pbData);
    return t;
}

std::wstring BotProtectToken(const std::wstring& token) {   // DPAPI: only this Windows user on this PC can read it back
    std::string t = U8(Trim(token));
    DATA_BLOB in{(DWORD)t.size(), (BYTE*)t.data()}, out{};
    if (t.empty() || !CryptProtectData(&in, L"tone deaf clip bot", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return L"";
    DWORD n = 0;
    CryptBinaryToStringW(out.pbData, out.cbData, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &n);
    std::wstring b64(n, L'\0');
    CryptBinaryToStringW(out.pbData, out.cbData, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, b64.data(), &n);
    b64.resize(n);
    LocalFree(out.pbData);
    SecureZeroMemory(t.data(), t.size());
    return L"dpapi:" + b64;
}

BotConfig LoadBot(const std::wstring& ini) {
    auto get = [&](const wchar_t* key) { wchar_t v[4096]; GetPrivateProfileStringW(L"Discord", key, L"", v, 4096, ini.c_str()); return std::wstring(v); };
    return {get(L"clip_bot") == L"1", get(L"clip_bot_token"), get(L"valorant_key")};
}

void SaveBot(const std::wstring& ini, const BotConfig& c) {
    for (auto& [key, v] : {std::pair<const wchar_t*, std::wstring>{L"clip_bot", c.on ? L"1" : L"0"}, {L"clip_bot_token", c.token}, {L"valorant_key", c.val_key}})
        WritePrivateProfileStringW(L"Discord", key, v.c_str(), ini.c_str());
}
