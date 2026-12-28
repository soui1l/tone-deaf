// Images through Windows Imaging Component (built into Windows): screenshots (PNG/JPEG), clip thumbnails, and
// putting a picture on the clipboard.
#include "app.h"
#include <wincodec.h>
#include <compressapi.h>   // the ASCII art is LZMS-packed

HRESULT SaveImage(const std::wstring& path, const uint8_t* bgra, UINT w, UINT h, UINT stride, bool jpeg, UINT max_w) {
    ComPtr<IWICImagingFactory> f;
    HR(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)));
    ComPtr<IWICBitmap> bmp;
    // JPEG has no alpha: read the 4th byte as padding (decoders often leave it 0, which would otherwise turn the
    // picture black when WIC flattens transparency).
    HR(f->CreateBitmapFromMemory(w, h, jpeg ? GUID_WICPixelFormat32bppBGR : GUID_WICPixelFormat32bppBGRA, stride, stride * h, (BYTE*)bgra, &bmp));
    ComPtr<IWICBitmapSource> src = bmp;
    if (max_w && w > max_w) {
        ComPtr<IWICBitmapScaler> sc; HR(f->CreateBitmapScaler(&sc));
        HR(sc->Initialize(bmp.Get(), max_w, std::max(1u, h * max_w / w), WICBitmapInterpolationModeFant));
        src = sc; h = std::max(1u, h * max_w / w); w = max_w;
    }
    std::wstring part = path + L".part";
    ComPtr<IWICStream> st; HR(f->CreateStream(&st));
    HR(st->InitializeFromFilename(part.c_str(), GENERIC_WRITE));
    ComPtr<IWICBitmapEncoder> enc;
    HR(f->CreateEncoder(jpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, &enc));
    HR(enc->Initialize(st.Get(), WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> fr; ComPtr<IPropertyBag2> props;
    HR(enc->CreateNewFrame(&fr, &props));
    if (jpeg && props) {
        PROPBAG2 opt{}; opt.pstrName = (LPOLESTR)L"ImageQuality";
        VARIANT v; VariantInit(&v); v.vt = VT_R4; v.fltVal = 0.92f;
        props->Write(1, &opt, &v);
    }
    HR(fr->Initialize(props.Get()));
    HR(fr->SetSize(w, h));
    WICPixelFormatGUID pf = jpeg ? GUID_WICPixelFormat24bppBGR : GUID_WICPixelFormat32bppBGRA;
    HR(fr->SetPixelFormat(&pf));
    ComPtr<IWICFormatConverter> cv; HR(f->CreateFormatConverter(&cv));
    HR(cv->Initialize(src.Get(), pf, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    HR(fr->WriteSource(cv.Get(), nullptr));
    HR(fr->Commit());
    HR(enc->Commit());
    st.Reset(); enc.Reset(); fr.Reset();
    if (!MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

bool CopyImageToClipboard(HWND owner, const uint8_t* bgra, UINT w, UINT h) {
    size_t bytes = (size_t)w * h * 4;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + bytes);
    if (!g) return false;
    auto* bi = (BITMAPINFOHEADER*)GlobalLock(g);
    *bi = {sizeof(BITMAPINFOHEADER), (LONG)w, (LONG)h, 1, 32, BI_RGB};
    for (UINT y = 0; y < h; y++) memcpy((uint8_t*)(bi + 1) + (size_t)(h - 1 - y) * w * 4, bgra + (size_t)y * w * 4, (size_t)w * 4);  // DIBs are bottom-up
    GlobalUnlock(g);
    if (!OpenClipboard(owner)) { GlobalFree(g); return false; }
    EmptyClipboard();
    bool ok = SetClipboardData(CF_DIB, g) != nullptr;
    CloseClipboard();
    if (!ok) GlobalFree(g);
    return ok;
}

// Puts files on the clipboard the way Explorer's Copy does: paste into Discord, a chat, or a folder.
bool CopyFilesToClipboard(HWND owner, const std::vector<std::wstring>& files) {
    size_t chars = 1;
    for (auto& f : files) chars += f.size() + 1;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DROPFILES) + chars * sizeof(wchar_t));
    if (!g) return false;
    auto* df = (DROPFILES*)GlobalLock(g);
    df->pFiles = sizeof(DROPFILES); df->fWide = TRUE;
    wchar_t* p = (wchar_t*)(df + 1);
    for (auto& f : files) { memcpy(p, f.c_str(), f.size() * sizeof(wchar_t)); p += f.size() + 1; }
    GlobalUnlock(g);
    if (!OpenClipboard(owner)) { GlobalFree(g); return false; }
    EmptyClipboard();
    bool ok = SetClipboardData(CF_HDROP, g) != nullptr;
    CloseClipboard();
    if (!ok) GlobalFree(g);
    return ok;
}

// The startup animations (assets/make-splash.py says how they're packed): for the splash and the clip bot's ,art.
bool LoadArt(int theme, AsciiArt* o) {
    HRSRC r = theme >= 0 && theme < 3 ? FindResourceW(nullptr, MAKEINTRESOURCEW(7 + theme), (LPCWSTR)RT_RCDATA) : nullptr;   // flowers, koi, eye
    const BYTE* src = r ? (const BYTE*)LockResource(LoadResource(nullptr, r)) : nullptr;
    DECOMPRESSOR_HANDLE h = nullptr;
    if (!src || !CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &h)) return false;
    DWORD n = SizeofResource(nullptr, r);
    SIZE_T need = 0;
    Decompress(h, (PVOID)src, n, nullptr, 0, &need);   // asks for the unpacked size
    o->raw.resize(need);
    bool ok = need > 28 && Decompress(h, (PVOID)src, n, o->raw.data(), need, &need);
    CloseDecompressor(h);
    const uint8_t* p = o->raw.data();
    if (!ok || memcmp(p, "TDA1", 4)) return false;
    uint16_t v[4]; memcpy(v, p + 4, sizeof v);
    o->cols = v[0]; o->rows = v[1]; o->frames = v[2];
    size_t off = 12;
    if (off + v[3] * 3u + 16 > o->raw.size()) return false;
    for (int i = 0; i < v[3]; i++, off += 3) o->pal.push_back(p[off] << 16 | p[off + 1] << 8 | p[off + 2]);
    for (int i = 0; i < 16; i++) o->glyph[i] = p[off + i];
    o->data = p + off + 16;
    return o->frames && !o->pal.empty() && off + 16 + (size_t)o->frames * o->cols * o->rows * 2 <= o->raw.size();
}
