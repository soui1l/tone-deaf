// The few Windows calls the bot makes, for Linux (paint on a server: src/server/main.cpp). build.sh puts a one-line windows.h, winhttp.h, d2d1.h... in front of
// this, so bot.cpp and its headers stay as they are. Paths keep their \ in the bot; Path() turns them round where a file is really opened.
#pragma once
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <string>
#include <strings.h>

using BYTE = uint8_t; using WORD = uint16_t; using DWORD = uint32_t; using UINT = uint32_t; using UINT32 = uint32_t; using INT = int; using BOOL = int; using LONG = int32_t; using HRESULT = int32_t;
using ULONGLONG = uint64_t; using LONGLONG = int64_t; using USHORT = uint16_t; using LPARAM = intptr_t; using WPARAM = uintptr_t; using LRESULT = intptr_t; using DWORD_PTR = uintptr_t;
using PVOID = void*; using LPVOID = void*; using LPCVOID = const void*; using HANDLE = void*; using HWND = void*; using HMONITOR = void*; using HINTERNET = void*; using INTERNET_PORT = uint16_t; using PWSTR = wchar_t*; using LPWSTR = wchar_t*; using LPCWSTR = const wchar_t*;
#define CALLBACK
#define WINAPI
#define TRUE 1
#define FALSE 0
#define SUCCEEDED(x) ((x) >= 0)
#define FAILED(x) ((x) < 0)
constexpr HRESULT S_OK = 0, E_FAIL = (HRESULT)0x80004005, E_OUTOFMEMORY = (HRESULT)0x8007000E;
constexpr UINT WM_APP = 0x8000;
constexpr DWORD MAX_PATH = 1024, CP_UTF8 = 65001;   // MAX_PATH: longer here, the bot only sizes buffers with it

// ---------------------------------------------------------------- types the shared headers name; nothing here makes one
namespace Microsoft::WRL { template <class T> struct ComPtr { T* p = nullptr; T* Get() const { return p; } T* operator->() const { return p; } void Reset() { p = nullptr; } explicit operator bool() const { return p; } }; }
struct ID3D11Device; struct ID3D11DeviceContext; struct ID3D11Texture2D; struct ID3D11ShaderResourceView; struct IMFMediaType; struct ID2D1DeviceContext; struct IDWriteFactory; struct ID2D1Bitmap1; struct ID2D1Bitmap;
struct D2D1_RECT_F { float left, top, right, bottom; };
struct RECT { LONG left, top, right, bottom; };
enum DWRITE_FONT_WEIGHT { DWRITE_FONT_WEIGHT_NORMAL = 400, DWRITE_FONT_WEIGHT_SEMI_BOLD = 600, DWRITE_FONT_WEIGHT_BOLD = 700 };
enum DWRITE_TEXT_ALIGNMENT { DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_TEXT_ALIGNMENT_CENTER };
constexpr DWORD MEM_RESERVE = 0x2000, MEM_COMMIT = 0x1000, MEM_RELEASE = 0x8000, PAGE_READWRITE = 4;
inline void* VirtualAlloc(void*, size_t n, DWORD, DWORD) { return calloc(1, n); }
inline BOOL VirtualFree(void* p, size_t, DWORD) { free(p); return TRUE; }

// ---------------------------------------------------------------- text and numbers
int WideCharToMultiByte(UINT, DWORD, const wchar_t* w, int n, char* out, int size, const char*, BOOL*);   // UTF-8. A wchar_t holds a whole character here, not half of one
int MultiByteToWideChar(UINT, DWORD, const char* s, int n, wchar_t* out, int size);
inline int _wtoi(const wchar_t* s) { const long v = wcstol(s, nullptr, 10); return v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : (int)v; }
inline int64_t _wtoi64(const wchar_t* s) { return wcstoll(s, nullptr, 10); }
inline int64_t _atoi64(const char* s) { return strtoll(s, nullptr, 10); }
inline double _wtof(const wchar_t* s) { return wcstod(s, nullptr); }
inline uint64_t _wcstoui64(const wchar_t* s, wchar_t** e, int b) { return wcstoull(s, e, b); }
inline int _wcsicmp(const wchar_t* a, const wchar_t* b) { return wcscasecmp(a, b); }
inline int lstrcmpiW(const wchar_t* a, const wchar_t* b) { return wcscasecmp(a, b); }
inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
#define sscanf_s sscanf
inline void SecureZeroMemory(void* p, size_t n) { explicit_bzero(p, n); }
const wchar_t* _wgetenv(const wchar_t* name);
DWORD GetEnvironmentVariableW(const wchar_t* name, wchar_t* out, DWORD size);

// ---------------------------------------------------------------- time
struct FILETIME { DWORD dwLowDateTime, dwHighDateTime; };
struct SYSTEMTIME { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; };
using __time64_t = time_t;
inline time_t _time64(time_t* t) { return time(t); }
inline time_t _mkgmtime64(tm* t) { return timegm(t); }
inline time_t _mkgmtime(tm* t) { return timegm(t); }
inline time_t _mktime64(tm* t) { return mktime(t); }
inline int _localtime64_s(tm* o, const time_t* t) { return localtime_r(t, o) ? 0 : 1; }
inline int _gmtime64_s(tm* o, const time_t* t) { return gmtime_r(t, o) ? 0 : 1; }
void GetLocalTime(SYSTEMTIME* t);
void GetSystemTimeAsFileTime(FILETIME* t);
BOOL FileTimeToLocalFileTime(const FILETIME* in, FILETIME* out);
BOOL FileTimeToSystemTime(const FILETIME* in, SYSTEMTIME* out);
ULONGLONG GetTickCount64();
void Sleep(DWORD ms);

// ---------------------------------------------------------------- files
constexpr DWORD INVALID_FILE_ATTRIBUTES = 0xffffffff, FILE_ATTRIBUTE_DIRECTORY = 0x10, FILE_ATTRIBUTE_NORMAL = 0x80, GENERIC_READ = 0x80000000, FILE_SHARE_READ = 1, FILE_SHARE_WRITE = 2, FILE_SHARE_DELETE = 4, OPEN_EXISTING = 3, FILE_FLAG_SEQUENTIAL_SCAN = 0,
                MOVEFILE_REPLACE_EXISTING = 1, FIND_FIRST_EX_LARGE_FETCH = 2, WAIT_OBJECT_0 = 0, WAIT_TIMEOUT = 258, BELOW_NORMAL_PRIORITY_CLASS = 0x4000, NO_ERROR = 0;
inline const HANDLE INVALID_HANDLE_VALUE = (HANDLE)(intptr_t)-1;
enum { GetFileExInfoStandard, FindExInfoBasic, FindExSearchNameMatch };
struct WIN32_FILE_ATTRIBUTE_DATA { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; };
struct WIN32_FIND_DATAW { DWORD dwFileAttributes; FILETIME ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; wchar_t cFileName[256]; };
std::string Path(const wchar_t* p);
FILE* _wfopen(const wchar_t* p, const wchar_t* mode);
BOOL DeleteFileW(const wchar_t* p);
BOOL RemoveDirectoryW(const wchar_t* p);
BOOL MoveFileExW(const wchar_t* from, const wchar_t* to, DWORD);
BOOL CopyFileW(const wchar_t* from, const wchar_t* to, BOOL fail_if_there);
BOOL CreateDirectoryW(const wchar_t* p, void*);
DWORD GetFileAttributesW(const wchar_t* p);
BOOL GetFileAttributesExW(const wchar_t* p, int, void* out);
HANDLE FindFirstFileW(const wchar_t* pattern, WIN32_FIND_DATAW* out);
inline HANDLE FindFirstFileExW(const wchar_t* pattern, int, void* out, int, void*, DWORD) { return FindFirstFileW(pattern, (WIN32_FIND_DATAW*)out); }
BOOL FindNextFileW(HANDLE h, WIN32_FIND_DATAW* out);
BOOL FindClose(HANDLE h);
HANDLE CreateFileW(const wchar_t* p, DWORD, DWORD, void*, DWORD, DWORD, void*);   // to read
BOOL ReadFile(HANDLE h, void* to, DWORD n, DWORD* got, void*);
BOOL CloseHandle(HANDLE h);   // a file's or a process's
DWORD GetTempPathW(DWORD size, wchar_t* out);
DWORD GetModuleFileNameW(void*, wchar_t* out, DWORD size);
DWORD GetLastError();
DWORD GetPrivateProfileStringW(const wchar_t* section, const wchar_t* key, const wchar_t* def, wchar_t* out, DWORD size, const wchar_t* file);
UINT GetPrivateProfileIntW(const wchar_t* section, const wchar_t* key, int def, const wchar_t* file);
BOOL WritePrivateProfileStringW(const wchar_t* section, const wchar_t* key, const wchar_t* value, const wchar_t* file);
struct SHFILEOPSTRUCTW { HWND hwnd; UINT wFunc; const wchar_t *pFrom, *pTo; WORD fFlags; };
constexpr UINT FO_DELETE = 3; constexpr WORD FOF_NO_UI = 0, FOF_NOCONFIRMATION = 0, FOF_SILENT = 0, FOF_NOERRORUI = 0;
inline int SHFileOperationW(SHFILEOPSTRUCTW*) { return 1; }   // only for the Riot sign-in, which is never here

// ---------------------------------------------------------------- the short jobs (Bot::Helper): this program again
struct STARTUPINFOW { DWORD cb; };
struct PROCESS_INFORMATION { HANDLE hProcess, hThread; DWORD dwProcessId, dwThreadId; };
BOOL CreateProcessW(const wchar_t*, wchar_t* cmd, void*, void*, BOOL, DWORD, void*, const wchar_t*, STARTUPINFOW*, PROCESS_INFORMATION* pi);
DWORD WaitForSingleObject(HANDLE process, DWORD ms);
BOOL GetExitCodeProcess(HANDLE process, DWORD* code);
BOOL TerminateProcess(HANDLE process, UINT code);
// windows of other programs: there are none
using WNDENUMPROC = BOOL (*)(HWND, LPARAM);
inline BOOL EnumWindows(WNDENUMPROC, LPARAM) { return TRUE; }
inline BOOL IsWindowVisible(HWND) { return FALSE; }
inline DWORD GetWindowThreadProcessId(HWND, DWORD* pid) { if (pid) *pid = 0; return 0; }
inline int GetWindowTextW(HWND, wchar_t* out, int n) { if (n) *out = 0; return 0; }
constexpr DWORD PROCESS_QUERY_LIMITED_INFORMATION = 0x1000;
inline HANDLE OpenProcess(DWORD, BOOL, DWORD) { return nullptr; }
inline BOOL QueryFullProcessImageNameW(HANDLE, DWORD, wchar_t*, DWORD*) { return FALSE; }
inline const wchar_t* PathFindFileNameW(const wchar_t* p) { return p; }

// ---------------------------------------------------------------- base64, SHA-256. "Protected" is only base64 here: the token is in the server's own files either way
struct DATA_BLOB { DWORD cbData; BYTE* pbData; };
constexpr DWORD CRYPT_STRING_BASE64 = 1, CRYPT_STRING_NOCRLF = 0x40000000, CRYPTPROTECT_UI_FORBIDDEN = 1;
BOOL CryptStringToBinaryW(const wchar_t* s, DWORD n, DWORD, BYTE* out, DWORD* size, DWORD*, DWORD*);
BOOL CryptStringToBinaryA(const char* s, DWORD n, DWORD, BYTE* out, DWORD* size, DWORD*, DWORD*);
BOOL CryptBinaryToStringW(const BYTE* p, DWORD n, DWORD, wchar_t* out, DWORD* size);
BOOL CryptBinaryToStringA(const BYTE* p, DWORD n, DWORD, char* out, DWORD* size);
BOOL CryptProtectData(DATA_BLOB* in, const wchar_t*, void*, void*, void*, DWORD, DATA_BLOB* out);
BOOL CryptUnprotectData(DATA_BLOB* in, void*, void*, void*, void*, DWORD, DATA_BLOB* out);
BOOL CryptHashCertificate2(const wchar_t* alg, DWORD, void*, const BYTE* p, DWORD n, BYTE* out, DWORD* size);
inline void LocalFree(void* p) { free(p); }

// ---------------------------------------------------------------- HTTPS and the WebSocket, over libcurl
struct WINHTTP_PROXY_INFO { DWORD type; wchar_t *proxy, *bypass; };
enum WINHTTP_WEB_SOCKET_BUFFER_TYPE { WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE, WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE, WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE };
#define WINHTTP_NO_REFERER nullptr
#define WINHTTP_DEFAULT_ACCEPT_TYPES nullptr
#define WINHTTP_NO_REQUEST_DATA nullptr
#define WINHTTP_NO_ADDITIONAL_HEADERS nullptr
#define WINHTTP_HEADER_NAME_BY_INDEX nullptr
#define WINHTTP_NO_HEADER_INDEX nullptr
#define WINHTTP_NO_PROXY_NAME nullptr
#define WINHTTP_NO_PROXY_BYPASS nullptr
constexpr DWORD WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY = 4, WINHTTP_ACCESS_TYPE_NO_PROXY = 1, WINHTTP_FLAG_SECURE = 1, WINHTTP_QUERY_STATUS_CODE = 19, WINHTTP_QUERY_FLAG_NUMBER = 1u << 29, WINHTTP_DECOMPRESSION_FLAG_ALL = 3, WINHTTP_DISABLE_REDIRECTS = 2,
                WINHTTP_OPTION_DECOMPRESSION = 1, WINHTTP_OPTION_SECURITY_FLAGS = 2, WINHTTP_OPTION_PROXY = 3, WINHTTP_OPTION_DISABLE_FEATURE = 4, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET = 5,
                SECURITY_FLAG_IGNORE_UNKNOWN_CA = 1, SECURITY_FLAG_IGNORE_CERT_CN_INVALID = 2, SECURITY_FLAG_IGNORE_CERT_DATE_INVALID = 4, SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE = 8;
constexpr INTERNET_PORT INTERNET_DEFAULT_HTTPS_PORT = 443;
HINTERNET WinHttpOpen(const wchar_t* agent, DWORD, const wchar_t*, const wchar_t*, DWORD);
HINTERNET WinHttpConnect(HINTERNET ses, const wchar_t* host, INTERNET_PORT port, DWORD);
HINTERNET WinHttpOpenRequest(HINTERNET con, const wchar_t* verb, const wchar_t* path, const wchar_t*, const wchar_t*, const wchar_t**, DWORD flags);
BOOL WinHttpSetTimeouts(HINTERNET r, int resolve, int connect, int send, int receive);
BOOL WinHttpSetOption(HINTERNET r, DWORD option, void* value, DWORD size);
BOOL WinHttpSendRequest(HINTERNET r, const wchar_t* headers, DWORD, void* body, DWORD n, DWORD total, DWORD_PTR);
BOOL WinHttpWriteData(HINTERNET r, const void* p, DWORD n, DWORD* done);
BOOL WinHttpReceiveResponse(HINTERNET r, void*);
BOOL WinHttpQueryHeaders(HINTERNET r, DWORD what, const wchar_t*, void* out, DWORD* size, DWORD*);
BOOL WinHttpQueryDataAvailable(HINTERNET r, DWORD* n);
BOOL WinHttpReadData(HINTERNET r, void* to, DWORD n, DWORD* got);
BOOL WinHttpCloseHandle(HINTERNET h);
HINTERNET WinHttpWebSocketCompleteUpgrade(HINTERNET r, DWORD_PTR);
DWORD WinHttpWebSocketSend(HINTERNET ws, WINHTTP_WEB_SOCKET_BUFFER_TYPE type, void* p, DWORD n);
DWORD WinHttpWebSocketReceive(HINTERNET ws, void* to, DWORD n, DWORD* got, WINHTTP_WEB_SOCKET_BUFFER_TYPE* type);
DWORD WinHttpWebSocketQueryCloseStatus(HINTERNET ws, USHORT* status, void* reason, DWORD n, DWORD* got);
