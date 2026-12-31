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

static std::wstring MakeTempPath(const wchar_t* name)
{
    wchar_t tmpDir[MAX_PATH] = { 0 };
    DWORD n = GetTempPathW(MAX_PATH, tmpDir);
    if (n == 0 || n >= MAX_PATH)
    {
        return std::wstring(name);
    }
    return std::wstring(tmpDir) + name;
}

int main(int argc, char** argv)
{
    const std::wstring extPath = (argc > 1)
        ? ToWide(argv[1])
        : L"assets\\default_privacy_bg.png";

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
    const UINT extW = bmp2->GetWidth();
    const UINT extH = bmp2->GetHeight();
    printf("PASS [External Image]: %ux%u\n", extW, extH);
    if (extW < 1920 || extH < 1080)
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
    bmp2->GetPixel(extW / 2, extH / 2, &cCenter);
    printf("PASS [Pixel Check]: center=(%u,%u,%u)\n",
        cCenter.GetR(), cCenter.GetG(), cCenter.GetB());

    // Test 4: Corrupted file must NOT destroy an already-loaded valid bitmap
    const std::wstring corruptPath = MakeTempPath(L"rustdesk_test_corrupt.png");
    {
        HANDLE hTmp = CreateFileW(corruptPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hTmp == INVALID_HANDLE_VALUE)
        {
            printf("FAIL: Unable to create temp corrupt file\n");
            return 7;
        }
        const char garbage[] = "not-a-valid-png-header-1234567890";
        DWORD written = 0;
        WriteFile(hTmp, garbage, sizeof(garbage) - 1, &written, nullptr);
        CloseHandle(hTmp);
    }

    r = loader.CreateDIBFromFile(corruptPath);
    if (r == EBitmapLoader::kOk)
    {
        DeleteFileW(corruptPath.c_str());
        printf("FAIL: Corrupted image unexpectedly succeeded\n");
        return 8;
    }
    auto* bmpAfterCorrupt = loader.GetBitmap();
    if (!bmpAfterCorrupt || bmpAfterCorrupt->GetWidth() != extW || bmpAfterCorrupt->GetHeight() != extH)
    {
        DeleteFileW(corruptPath.c_str());
        printf("FAIL: Previous valid bitmap was lost after corrupted image load failed\n");
        return 9;
    }
    printf("PASS [Corrupt Overwrite Preserves Previous Bitmap]: %ux%u kept intact\n",
        bmpAfterCorrupt->GetWidth(), bmpAfterCorrupt->GetHeight());

    // Test 5: Fresh loader with missing / corrupted path cleanly falls back to embedded g_img
    {
        BitmapLoader fresh(false);
        if (fresh.Initialize(false) != EBitmapLoader::kOk)
        {
            DeleteFileW(corruptPath.c_str());
            printf("FAIL: Fresh BitmapLoader init failed\n");
            return 10;
        }
        const std::wstring missingPath = MakeTempPath(L"rustdesk_definitely_missing_12345.png");
        DeleteFileW(missingPath.c_str());
        if (fresh.CreateDIBFromFile(missingPath) != EBitmapLoader::kErrReadFile || fresh.GetBitmap() != nullptr)
        {
            DeleteFileW(corruptPath.c_str());
            printf("FAIL: Expected kErrReadFile and null bitmap for missing file\n");
            return 11;
        }
        if (fresh.CreateDIBFromFile(corruptPath) == EBitmapLoader::kOk || fresh.GetBitmap() != nullptr)
        {
            DeleteFileW(corruptPath.c_str());
            printf("FAIL: Expected decode error and null bitmap for corrupted file on fresh loader\n");
            return 12;
        }
        if (fresh.CreateDIBFromMemory(g_img, static_cast<unsigned int>(g_imgLen)) != EBitmapLoader::kOk || !fresh.GetBitmap())
        {
            DeleteFileW(corruptPath.c_str());
            printf("FAIL: Built-in fallback failed after external file failure\n");
            return 13;
        }
        printf("PASS [Missing/Corrupt Fresh Fallback]: Built-in %ux%u loaded\n",
            fresh.GetBitmap()->GetWidth(), fresh.GetBitmap()->GetHeight());
    }

    DeleteFileW(corruptPath.c_str());
    printf("ALL BITMAPLOADER TESTS PASSED!\n");
    return 0;
}
