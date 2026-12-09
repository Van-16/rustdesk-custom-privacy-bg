#include "pch.h"
#include <stdio.h>
#include <string>
#include "./bitmap_loader.h"
#include "./img.h"

static std::wstring ToWide(const char* s)
{
    if (!s || !*s) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (len <= 1) return L"";
    std::wstring out(static_cast<size_t>(len - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &out[0], len);
    return out;
}

static bool TestDraw(Gdiplus::Bitmap* src, int w, int h, int mode)
{
    Gdiplus::Bitmap canvas(w, h, PixelFormat32bppARGB);
    Gdiplus::Graphics graphics(&canvas);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);

    Gdiplus::ImageAttributes imgAttrs;
    imgAttrs.SetWrapMode(Gdiplus::WrapModeTileFlipXY);

    const auto client_w = static_cast<Gdiplus::REAL>(w);
    const auto client_h = static_cast<Gdiplus::REAL>(h);
    const auto bmp_w = static_cast<Gdiplus::REAL>(src->GetWidth());
    const auto bmp_h = static_cast<Gdiplus::REAL>(src->GetHeight());

    Gdiplus::RectF dest;
    if (mode == 2) {
        dest = Gdiplus::RectF(0.0f, 0.0f, client_w, client_h);
    } else if (mode == 1) {
        graphics.Clear(Gdiplus::Color(255, 11, 15, 25));
        const auto s = (client_w / bmp_w < client_h / bmp_h) ? (client_w / bmp_w) : (client_h / bmp_h);
        dest = Gdiplus::RectF((client_w - bmp_w * s) / 2.0f, (client_h - bmp_h * s) / 2.0f, bmp_w * s, bmp_h * s);
    } else {
        const auto s = (client_w / bmp_w > client_h / bmp_h) ? (client_w / bmp_w) : (client_h / bmp_h);
        dest = Gdiplus::RectF((client_w - bmp_w * s) / 2.0f, (client_h - bmp_h * s) / 2.0f, bmp_w * s, bmp_h * s);
    }

    auto st = graphics.DrawImage(src, dest, 0.0f, 0.0f, bmp_w, bmp_h, Gdiplus::UnitPixel, &imgAttrs);
    if (st != Gdiplus::Ok) {
        printf("FAIL DrawImage mode=%d status=%d\n", mode, static_cast<int>(st));
        return false;
    }

    Gdiplus::Color cCorner, cMid;
    canvas.GetPixel(0, 0, &cCorner);
    canvas.GetPixel(w / 2, h / 2, &cMid);
    printf("PASS DrawImage %dx%d mode=%d corner=(%u,%u,%u) mid=(%u,%u,%u)\n",
        w, h, mode, cCorner.GetR(), cCorner.GetG(), cCorner.GetB(), cMid.GetR(), cMid.GetG(), cMid.GetB());
    return (cMid.GetR() + cMid.GetG() + cMid.GetB()) > 0;
}

int main(int argc, char** argv)
{
    const std::wstring extPath = (argc > 1)
        ? ToWide(argv[1])
        : L"assets\\default_privacy_bg.jpg";

    BitmapLoader loader(true);
    if (loader.Initialize(true) != EBitmapLoader::kOk) return 1;
    if (loader.CreateDIBFromFile(extPath) != EBitmapLoader::kOk) return 2;
    auto* bmp = loader.GetBitmap();
    if (!TestDraw(bmp, 2560, 1440, 0)) return 3; // Cover 16:9 2K
    if (!TestDraw(bmp, 1080, 1920, 0)) return 4; // Cover portrait monitor
    if (!TestDraw(bmp, 3440, 1440, 0)) return 5; // Cover ultrawide
    if (!TestDraw(bmp, 2560, 1440, 1)) return 6; // Contain
    if (!TestDraw(bmp, 2560, 1440, 2)) return 7; // Stretch
    printf("ALL RENDER MODES PASSED!\n");
    return 0;
}
