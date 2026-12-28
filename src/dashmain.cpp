// paint-dashboard.exe: the dashboard (src/dash.cpp) as a program of its own, for a bot on this PC or on a server. Nothing of tone deaf or the bot has to be installed.
#include "common.h"
#include <objbase.h>
#include <shellapi.h>

std::wstring ToneDeafDir() { return NextDoor(ExeDir(), L"tone-deaf"); }
HRESULT CreateDeviceFor(HMONITOR, UINT flags, ID3D11Device** dev, ID3D11DeviceContext** ctx) {   // for ui.cpp. No recorder to share a graphics card with (video.cpp): Windows' own choice, or drawn by the processor
    HRESULT hr = E_FAIL;
    for (auto t : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, t, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, dev, nullptr, ctx);
    return hr;
}
#ifdef TD_SELFTEST
void BotServe(const std::wstring&) {}   // the pipe's other end is in the bot: paint.exe --selftest-dash tries it for real
#endif

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    LogName(L"paint-dashboard");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
#ifdef TD_SELFTEST
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc > 3 && !wcscmp(argv[1], L"--selftest-dash")) {   // <answer file> <folder for pictures>
        const std::string bad = DashTest(argv[3]);
        if (FILE* f = _wfopen(argv[2], L"wb")) { fprintf(f, "%s\n", bad.empty() ? "PASS" : ("FAIL " + bad).c_str()); fclose(f); }
        return bad.empty() ? 0 : 1;
    }
#endif
    return Dashboard();
}
