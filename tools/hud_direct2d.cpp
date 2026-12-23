// Paints the output of hud_preview.cpp as ViceHook's overlay does, times it, and writes d2d<scene>.raw (BGRA, 16:9).
// Build and run in the repository, where images/ is:
//   g++ -std=c++20 -O2 -static -I src -o hud_preview tools/hud_preview.cpp
//   g++ -std=c++20 -O2 -static -o hud_direct2d tools/hud_direct2d.cpp -ld2d1 -ldwrite -lgdi32 -lole32 -lwindowscodecs
//   ./hud_preview 1080 1 1 > ops.txt
//   ./hud_direct2d ops.txt 1080
// Both take the height of the window (1440 if left out) and need the same one.
#include <cstdint>
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
enum { RECT_, TEXT_, IMAGE_ };
struct Item {
    int kind;
    float x, y, w, h;
    uint32_t rgba;
    int align;
    std::wstring str;
};
D2D1_COLOR_F colour(uint32_t c) {
    return D2D1::ColorF((c >> 24) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f);
}
std::vector<std::wstring> files;
std::vector<ID2D1Bitmap*> loaded;  // pictures, loaded as the overlay does
ID2D1Bitmap* texture(ID2D1RenderTarget* rt, IWICImagingFactory* wic, int id) {
    loaded.resize(files.size());
    if (loaded[id]) return loaded[id];
    IWICBitmapDecoder* d = nullptr;
    IWICBitmapFrameDecode* f = nullptr;
    IWICFormatConverter* c = nullptr;
    if (FAILED(wic->CreateDecoderFromFilename(files[id].c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                              &d))) {
        printf("no %ls\n", files[id].c_str());
        return nullptr;
    }
    d->GetFrame(0, &f);
    wic->CreateFormatConverter(&c);
    c->Initialize(f, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
    rt->CreateBitmapFromWicBitmap(c, nullptr, &loaded[id]);
    c->Release();
    f->Release();
    d->Release();
    return loaded[id];
}
int fileId(const std::wstring& name) {
    const std::wstring p = L"images/" + name + L".png";
    for (size_t i = 0; i < files.size(); i++)
        if (files[i] == p) return int(i);
    files.push_back(p);
    return int(files.size()) - 1;
}
void paint(ID2D1RenderTarget* rt, IDWriteFactory* dw, IWICImagingFactory* wic, const std::vector<Item>& items, int w,
           int h) {
    rt->Clear(D2D1::ColorF(0, 0, 0, 0));
    ID2D1SolidColorBrush* brush = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush);
    if (!brush) return;
    for (auto& it : items) {
        if (it.kind == IMAGE_) {
            ID2D1Bitmap* bmp = texture(rt, wic, it.align);
            if (!bmp) continue;
            D2D1_SIZE_F sz = bmp->GetSize();
            float x = it.x * w, y = it.y * h, bw = it.w * w;
            float bh = it.h > 0 ? it.h * h : sz.width > 0 ? bw * sz.height / sz.width : 0;
            rt->DrawBitmap(bmp, D2D1::RectF(x, y, x + bw, y + bh), (it.rgba & 0xFF) / 255.f,
                           D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            continue;
        }
        brush->SetColor(colour(it.rgba));
        if (it.kind == RECT_) {
            rt->FillRectangle(D2D1::RectF(it.x * w, it.y * h, (it.x + it.w) * w, (it.y + it.h) * h), brush);
            continue;
        }
        IDWriteTextFormat* fmt = nullptr;
        float px = std::max(6.f, it.h * h);
        if (FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                        DWRITE_FONT_STRETCH_NORMAL, px, L"en-us", &fmt)))
            continue;
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        fmt->SetTextAlignment(it.align == 1   ? DWRITE_TEXT_ALIGNMENT_CENTER
                              : it.align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                              : DWRITE_TEXT_ALIGNMENT_LEADING);
        float x = it.x * w, y = it.y * h, span = static_cast<float>(w);
        D2D1_RECT_F box = it.align == 1   ? D2D1::RectF(x - span, y, x + span, y + px * 2)
                          : it.align == 2 ? D2D1::RectF(x - span, y, x, y + px * 2)
                                          : D2D1::RectF(x, y, x + span, y + px * 2);
        rt->DrawText(it.str.c_str(), static_cast<UINT32>(it.str.size()), fmt, box, brush);
        fmt->Release();
    }
    brush->Release();
}
int main(int c, char** v) {
    const int keep = c > 2 ? atoi(v[2]) : 1440;
    std::vector<std::vector<Item>> sc;
    char l[400];
    FILE* f = fopen(v[1], "r");
    while (fgets(l, 400, f)) {
        if (l[0] == 'S') {
            sc.push_back({});
            continue;
        }
        int t, al, n = 0;
        float x, y, w, h;
        unsigned q;
        sscanf(l, "%d %f %f %f %f %X %d %n", &t, &x, &y, &w, &h, &q, &al, &n);
        std::string s(l + n);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        wchar_t b[200];
        int k = MultiByteToWideChar(65001, 0, s.c_str(), -1, b, 200);
        (void)k;
        sc.back().push_back({t == 2 ? IMAGE_ : t ? TEXT_ : RECT_, x, y, w, h, q, t == 2 ? fileId(b) : al, b});
    }
    CoInitialize(nullptr);
    IWICImagingFactory* wic = nullptr;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory),
                     (void**)&wic);
    ID2D1Factory* d;
    IDWriteFactory* dw;
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d);
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&dw);
    auto p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                          D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ID2D1DCRenderTarget* rt;
    d->CreateDCRenderTarget(&p, &rt);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    LARGE_INTEGER a, b, q;
    QueryPerformanceFrequency(&q);
    for (int H : {1080, 1440, 2160}) {
        int w = H * 16 / 9;
        HDC m = CreateCompatibleDC(0);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -H, 1, 32, BI_RGB};
        void* bits;
        HBITMAP dib = CreateDIBSection(m, &bi, DIB_RGB_COLORS, &bits, 0, 0);
        SelectObject(m, dib);
        RECT r{0, 0, w, H};
        auto go = [&](std::vector<Item>& i) {
            rt->BindDC(m, &r);
            rt->BeginDraw();
            paint(rt, dw, wic, i, w, H);
            return rt->EndDraw();
        };
        std::vector<Item> none;
        for (auto& i : sc) go(i);
        double t0 = 0, t1 = 0;
        const int N = 20;
        for (int k = 0; k < N; k++) {
            QueryPerformanceCounter(&a);
            go(sc[k % sc.size()]);
            QueryPerformanceCounter(&b);
            t1 += (b.QuadPart - a.QuadPart) * 1000. / q.QuadPart;
            QueryPerformanceCounter(&a);
            go(none);
            QueryPerformanceCounter(&b);
            t0 += (b.QuadPart - a.QuadPart) * 1000. / q.QuadPart;
            Sleep(10);
        }
        printf("%dp: HUD repaint %.2f ms, empty repaint %.2f ms\n", H, t1 / N, t0 / N);
        if (H == keep)
            for (size_t k = 0; k < sc.size(); k++) {
                go(sc[k]);
                GdiFlush();
                char n[60];
                sprintf(n, "d2d%zu.raw", k);
                FILE* o = fopen(n, "wb");
                fwrite(bits, 4, w * H, o);
                fclose(o);
            }
    }
}
