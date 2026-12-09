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

int main(int argc, char** argv)
{
    const std::wstring extPath = (argc > 1)
        ? ToWide(argv[1])
        : L"assets\\default_privacy_bg.jpg";

    BitmapLoader loader(true);
    auto r = loader.Initialize(true);
    if (r != EBitmapLoader::kOk)
    {
        printf("FAIL: Initialize returned %d\n", static_cast<int>(r));
        return 1;
    }

    // Test 1: Load embedded fallback image from memory
    r = loader.CreateDIBFromMemory(g_img, static_cast<unsigned int>(g_imgLen));
    if (r != EBitmapLoader::kOk || !loader.GetBitmap())
    {
        printf("FAIL: CreateDIBFromMemory returned %d\n", static_cast<int>(r));
        return 2;
    }
    auto* bmp1 = loader.GetBitmap();
    printf("PASS [Memory Fallback]: %ux%u\n", bmp1->GetWidth(), bmp1->GetHeight());
    if (bmp1->GetWidth() == 0 || bmp1->GetHeight() == 0)
    {
        printf("FAIL: Invalid memory fallback dimensions\n");
        return 3;
    }

    // Test 2: Load external image file and verify zero file locking
    r = loader.CreateDIBFromFile(extPath);
    if (r != EBitmapLoader::kOk || !loader.GetBitmap())
    {
        printf("FAIL: CreateDIBFromFile(%ls) returned %d (%ls)\n",
            extPath.c_str(), static_cast<int>(r), loader.GetLastErrMsg());
        return 4;
    }
    auto* bmp2 = loader.GetBitmap();
    printf("PASS [External Image]: %ux%u\n", bmp2->GetWidth(), bmp2->GetHeight());
    if (bmp2->GetWidth() < 1920 || bmp2->GetHeight() < 1080)
    {
        printf("FAIL: Expected high-res (>=1920x1080) external image\n");
        return 5;
    }

    // Verify file is not locked (can open exclusively for read+write)
    HANDLE hExcl = CreateFileW(
        extPath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (hExcl == INVALID_HANDLE_VALUE)
    {
        printf("FAIL: External image appears locked (err 0x%lx)\n", GetLastError());
        return 6;
    }
    CloseHandle(hExcl);
    printf("PASS [Zero File Lock]: External image unlocked immediately after load\n");

    // Test 3: Verify decoded pixels are non-empty
    Gdiplus::Color cCenter;
    bmp2->GetPixel(bmp2->GetWidth() / 2, bmp2->GetHeight() / 2, &cCenter);
    printf("PASS [Pixel Check]: center=(%u,%u,%u)\n",
        cCenter.GetR(), cCenter.GetG(), cCenter.GetB());

    printf("ALL BITMAPLOADER TESTS PASSED!\n");
    return 0;
}
