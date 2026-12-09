#include "pch.h"

#include <stdio.h>
#include <stdarg.h>
#include <limits.h>
#include <string.h>
#include <vector>

#include "./bitmap_loader.h"

#ifdef _MSC_VER
#pragma comment(lib, "Gdiplus.lib")
#pragma comment(lib, "windowscodecs.lib")
#endif

namespace
{
    template <typename T>
    inline void SafeRelease(T*& p)
    {
        if (nullptr != p)
        {
            p->Release();
            p = nullptr;
        }
    }

    template <class T>
    struct ReleaseHolder
    {
        explicit ReleaseHolder(T& t) : t(t) {}
        ~ReleaseHolder() { SafeRelease(t); }
        T& t;
    };

#define RELEASE_AUTO(p) ReleaseHolder<decltype(p)> p##_ReleaseHolder(p)
#define CHECK_RETURN(f) do { auto r__ = (f); if (r__ != EBitmapLoader::kOk) { return r__; } } while (0)

    constexpr DWORD MAX_EXTERNAL_IMAGE_BYTES = 128u * 1024u * 1024u; // 128 MB safety cap
}

BitmapLoader::BitmapLoader(bool printMsg)
    : m_printMsg(printMsg)
    , m_pGdiPlusBitmap(nullptr)
    , m_pbBuffer(nullptr)
    , m_pIWICFactory(nullptr)
    , m_hCoInit(false, [](bool uninit) { if (uninit) CoUninitialize(); })
    , m_hGdiPlusInit(0, [](ULONG_PTR token) { if (token != 0) Gdiplus::GdiplusShutdown(token); })
{
}

BitmapLoader::~BitmapLoader()
{
    Uninitialize();
}

EBitmapLoader BitmapLoader::Initialize(bool coinit)
{
    HRESULT hr = S_OK;
    SetLastMsg(L"Success");

    if (coinit)
    {
        hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE)
        {
            SetLastMsg(L"CoInitializeEx failed, 0x%lx\n", hr);
            return EBitmapLoader::kErrCoInit;
        }
        if (SUCCEEDED(hr))
        {
            m_hCoInit.Set(true);
        }
    }

    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::Status status = Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, nullptr);
    if (status != Gdiplus::Ok)
    {
        SetLastMsg(L"Failed to GdiplusStartup, status %d\n", static_cast<int>(status));
        if (m_printMsg)
        {
            wprintf(L"%ls", m_lastErrMsg);
        }
        return EBitmapLoader::kErrGdiplusStartup;
    }
    m_hGdiPlusInit.Set(gdiplusToken);

    hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_IWICImagingFactory,
        reinterpret_cast<void**>(&m_pIWICFactory)
    );
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed to CoCreateInstance, result 0x%lx\n", hr);
        if (m_printMsg)
        {
            wprintf(L"%ls", m_lastErrMsg);
        }
        return EBitmapLoader::kErrCreateFactor;
    }

    return EBitmapLoader::kOk;
}

void BitmapLoader::Uninitialize()
{
    SafeRelease(m_pIWICFactory);
    DeleteBufferAndBmp();
}

EBitmapLoader BitmapLoader::CreateDIBFromFile(const std::wstring& filename, UINT maxDimension)
{
    if (!m_pIWICFactory)
    {
        SetLastMsg(L"empty IWICImagingFactory pointer\n");
        return EBitmapLoader::kErrCreateFactor;
    }

    // Read file entirely into memory and close the handle immediately so the
    // user can overwrite or replace the image file at any time without lock errors.
    HANDLE hFile = CreateFileW(
        filename.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        SetLastMsg(L"Failed to open image file, err 0x%lx\n", GetLastError());
        return EBitmapLoader::kErrReadFile;
    }

    LARGE_INTEGER fileSize = {};
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > MAX_EXTERNAL_IMAGE_BYTES)
    {
        CloseHandle(hFile);
        SetLastMsg(L"Invalid or oversized image file\n");
        return EBitmapLoader::kErrReadFile;
    }

    const DWORD totalBytes = static_cast<DWORD>(fileSize.QuadPart);
    std::vector<unsigned char> buffer(totalBytes);
    DWORD totalRead = 0;
    while (totalRead < totalBytes)
    {
        DWORD chunkRead = 0;
        if (!ReadFile(hFile, buffer.data() + totalRead, totalBytes - totalRead, &chunkRead, nullptr) || chunkRead == 0)
        {
            CloseHandle(hFile);
            SetLastMsg(L"Failed to read image file, err 0x%lx\n", GetLastError());
            return EBitmapLoader::kErrReadFile;
        }
        totalRead += chunkRead;
    }
    CloseHandle(hFile);

    return CreateDIBFromMemory(buffer.data(), static_cast<unsigned int>(buffer.size()), maxDimension);
}

EBitmapLoader BitmapLoader::CreateDIBFromMemory(const unsigned char* buf, unsigned int len, UINT maxDimension)
{
    HRESULT hr = S_OK;

    if (!m_pIWICFactory)
    {
        SetLastMsg(L"empty IWICImagingFactory pointer\n");
        return EBitmapLoader::kErrCreateFactor;
    }
    if (!buf || len == 0)
    {
        SetLastMsg(L"empty memory image buffer\n");
        return EBitmapLoader::kErrStreamInitFromMem;
    }

    IWICStream* pStream = nullptr;
    RELEASE_AUTO(pStream);
    hr = m_pIWICFactory->CreateStream(&pStream);
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed CreateStream, 0x%lx\n", hr);
        return EBitmapLoader::kErrCreateStream;
    }

    hr = pStream->InitializeFromMemory(
        reinterpret_cast<BYTE*>(const_cast<unsigned char*>(buf)),
        len
    );
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed InitializeFromMemory, 0x%lx\n", hr);
        return EBitmapLoader::kErrStreamInitFromMem;
    }

    IWICBitmapDecoder* pDecoder = nullptr;
    RELEASE_AUTO(pDecoder);
    hr = m_pIWICFactory->CreateDecoderFromStream(
        pStream,
        nullptr,
        WICDecodeMetadataCacheOnLoad,
        &pDecoder
    );
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed CreateDecoderFromStream, 0x%lx\n", hr);
        return EBitmapLoader::kErrCreateDecoder;
    }

    CHECK_RETURN(CreateDIBFromDecoder(pDecoder, maxDimension));
    return EBitmapLoader::kOk;
}

EBitmapLoader BitmapLoader::CreateDIBFromDecoder(IWICBitmapDecoder* pDecoder, UINT maxDimension)
{
    IWICBitmapFrameDecode* pFrame = nullptr;
    RELEASE_AUTO(pFrame);
    HRESULT hr = pDecoder->GetFrame(0, &pFrame);
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed GetFrame, 0x%lx\n", hr);
        return EBitmapLoader::kErrGetFrame;
    }

    IWICBitmapSource* pOriginal = nullptr;
    RELEASE_AUTO(pOriginal);
    hr = pFrame->QueryInterface(IID_IWICBitmapSource, reinterpret_cast<void**>(&pOriginal));
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed QueryInterface, 0x%lx\n", hr);
        return EBitmapLoader::kErrQueryFrameInterface;
    }

    IWICBitmapSource* pToRenderBitmapSource = nullptr;
    RELEASE_AUTO(pToRenderBitmapSource);
    CHECK_RETURN(ConvertBitmapSource(pOriginal, maxDimension, &pToRenderBitmapSource));
    CHECK_RETURN(CreateDIBSectionFromBitmapSource(pToRenderBitmapSource));

    return EBitmapLoader::kOk;
}

EBitmapLoader BitmapLoader::ConvertBitmapSource(IWICBitmapSource* pOriginal, UINT maxDimension, IWICBitmapSource** ppToRenderBitmapSource)
{
    *ppToRenderBitmapSource = nullptr;

    UINT origW = 0;
    UINT origH = 0;
    HRESULT hr = pOriginal->GetSize(&origW, &origH);
    if (FAILED(hr) || origW == 0 || origH == 0)
    {
        SetLastMsg(L"Failed IWICBitmapSource::GetSize, 0x%lx\n", hr);
        return EBitmapLoader::kErrGetPixelSize;
    }

    IWICBitmapScaler* pScaler = nullptr;
    RELEASE_AUTO(pScaler);
    IWICBitmapSource* pSourceForConverter = pOriginal;

    // Decode at native resolution unless the image exceeds maxDimension.
    if (maxDimension > 0 && (origW > maxDimension || origH > maxDimension))
    {
        UINT targetW = origW;
        UINT targetH = origH;
        if (origW >= origH)
        {
            targetW = maxDimension;
            targetH = static_cast<UINT>((static_cast<unsigned long long>(origH) * maxDimension) / origW);
        }
        else
        {
            targetH = maxDimension;
            targetW = static_cast<UINT>((static_cast<unsigned long long>(origW) * maxDimension) / origH);
        }
        if (targetW == 0) targetW = 1;
        if (targetH == 0) targetH = 1;

        hr = m_pIWICFactory->CreateBitmapScaler(&pScaler);
        if (FAILED(hr))
        {
            SetLastMsg(L"Failed CreateBitmapScaler, 0x%lx\n", hr);
            return EBitmapLoader::kErrCreateBitmapScaler;
        }
        hr = pScaler->Initialize(pOriginal, targetW, targetH, WICBitmapInterpolationModeFant);
        if (FAILED(hr))
        {
            SetLastMsg(L"Failed IWICBitmapScaler::Initialize, 0x%lx\n", hr);
            return EBitmapLoader::kErrScalerInit;
        }
        pSourceForConverter = pScaler;
    }

    IWICFormatConverter* pConverter = nullptr;
    RELEASE_AUTO(pConverter);
    hr = m_pIWICFactory->CreateFormatConverter(&pConverter);
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed CreateFormatConverter, 0x%lx\n", hr);
        return EBitmapLoader::kErrCreateFormatConverter;
    }

    hr = pConverter->Initialize(
        pSourceForConverter,
        GUID_WICPixelFormat32bppBGR,
        WICBitmapDitherTypeNone,
        nullptr,
        0.f,
        WICBitmapPaletteTypeCustom
    );
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed IWICFormatConverter::Initialize, 0x%lx\n", hr);
        return EBitmapLoader::kErrConverterInit;
    }

    hr = pConverter->QueryInterface(IID_IWICBitmapSource, reinterpret_cast<void**>(ppToRenderBitmapSource));
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed IWICFormatConverter::QueryInterface, 0x%lx\n", hr);
        return EBitmapLoader::kErrConverterQueryInterface;
    }

    return EBitmapLoader::kOk;
}

EBitmapLoader BitmapLoader::CreateDIBSectionFromBitmapSource(IWICBitmapSource* pToRenderBitmapSource)
{
    WICPixelFormatGUID pixelFormat;
    HRESULT hr = pToRenderBitmapSource->GetPixelFormat(&pixelFormat);
    if (FAILED(hr))
    {
        SetLastMsg(L"Failed GetPixelFormat, 0x%lx\n", hr);
        return EBitmapLoader::kErrGetPixelFormat;
    }
    if (pixelFormat != GUID_WICPixelFormat32bppBGR)
    {
        return EBitmapLoader::kErrPixelFormatMismatch;
    }

    UINT width = 0;
    UINT height = 0;
    hr = pToRenderBitmapSource->GetSize(&width, &height);
    if (FAILED(hr) || width == 0 || height == 0)
    {
        SetLastMsg(L"Failed GetSize, 0x%lx\n", hr);
        return EBitmapLoader::kErrGetPixelSize;
    }

    if (width > UINT_MAX / sizeof(Gdiplus::ARGB))
    {
        SetLastMsg(L"Image stride overflow\n");
        return EBitmapLoader::kErrSizeMult;
    }
    const UINT cbStride = width * sizeof(Gdiplus::ARGB);
    if (height > UINT_MAX / cbStride)
    {
        SetLastMsg(L"Image buffer size overflow\n");
        return EBitmapLoader::kErrSizeMult;
    }
    const UINT cbBufferSize = cbStride * height;

    // Allocate new buffer & bitmap before swapping so a failure keeps any previous valid bitmap intact.
    BYTE* newBuffer = new (std::nothrow) BYTE[cbBufferSize];
    if (!newBuffer)
    {
        SetLastMsg(L"Failed alloc memory\n");
        return EBitmapLoader::kErrAllocMemory;
    }

    WICRect rc = { 0, 0, static_cast<INT>(width), static_cast<INT>(height) };
    hr = pToRenderBitmapSource->CopyPixels(&rc, cbStride, cbBufferSize, newBuffer);
    if (FAILED(hr))
    {
        delete[] newBuffer;
        SetLastMsg(L"Failed CopyPixels, 0x%lx\n", hr);
        return EBitmapLoader::kErrCopyPixels;
    }

    Gdiplus::Bitmap* newBitmap = new Gdiplus::Bitmap(
        static_cast<INT>(width),
        static_cast<INT>(height),
        static_cast<INT>(cbStride),
        PixelFormat32bppRGB,
        newBuffer
    );
    if (!newBitmap)
    {
        delete[] newBuffer;
        SetLastMsg(L"Failed alloc Gdiplus::Bitmap\n");
        return EBitmapLoader::kErrAllocMemory;
    }

    auto status = newBitmap->GetLastStatus();
    if (status != Gdiplus::Ok)
    {
        delete newBitmap;
        delete[] newBuffer;
        SetLastMsg(L"Failed Gdiplus::Bitmap last status %d\n", static_cast<int>(status));
        return EBitmapLoader::kErrBitmapStatus;
    }

    DeleteBufferAndBmp();
    m_pbBuffer = newBuffer;
    m_pGdiPlusBitmap = newBitmap;
    return EBitmapLoader::kOk;
}

void BitmapLoader::DeleteBufferAndBmp()
{
    delete m_pGdiPlusBitmap;
    m_pGdiPlusBitmap = nullptr;

    delete[] m_pbBuffer;
    m_pbBuffer = nullptr;
}

void BitmapLoader::SetLastMsg(const wchar_t* format, ...)
{
    memset(m_lastErrMsg, 0, sizeof(m_lastErrMsg));
    const size_t headerLen = wcslen(m_msgHeader);
    const size_t maxChars = sizeof(m_lastErrMsg) / sizeof(m_lastErrMsg[0]);
    if (headerLen < maxChars)
    {
        memcpy(m_lastErrMsg, m_msgHeader, headerLen * sizeof(wchar_t));
    }

    va_list args;
    va_start(args, format);
    _vsnwprintf(m_lastErrMsg + headerLen, maxChars - headerLen - 1, format, args);
    m_lastErrMsg[maxChars - 1] = L'\0';
    va_end(args);
}
