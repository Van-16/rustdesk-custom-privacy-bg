#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <objidl.h>
#include <tchar.h>
#include <wincodec.h>
#include <gdiplus.h>

#include <string>
#include <functional>

enum class EBitmapLoader
{
    kOk = 0,
    kErrCoInit = 1001,
    kErrGdiplusStartup = 1002,
    kErrCreateFactor = 1003,
    kErrCreateDecoder = 1101,
    kErrGetFrame = 1102,
    kErrQueryFrameInterface = 1103,
    kErrConvertBitmapSource = 1104,
    kErrCreateDIBSection = 1105,
    kErrCreateStream = 1106,
    kErrStreamInitFromMem = 1107,
    kErrReadFile = 1108,

    kErrCreateBitmapScaler = 1201,
    kErrScalerInit = 1202,
    kErrCreateFormatConverter = 1203,
    kErrConverterInit = 1204,
    kErrConverterQueryInterface = 1205,

    kErrGetPixelFormat = 1301,
    kErrPixelFormatMismatch = 1302,
    kErrGetPixelSize = 1303,
    kErrSizeMult = 1304,
    kErrCopyPixels = 1305,
    kErrBitmapStatus = 1306,

    kErrAllocMemory = 9901,
    kErrUnknown = 9999,
};

class BitmapLoader
{
public:
    explicit BitmapLoader(bool printMsg = true);
    ~BitmapLoader();

    EBitmapLoader Initialize(bool coinit);
    void Uninitialize();

    // Load an image file completely into memory (closing file handle immediately)
    // and decode at native resolution (capped only at maxDimension).
    EBitmapLoader CreateDIBFromFile(const std::wstring& filename, UINT maxDimension = 7680);

    // Decode an image from memory buffer at native resolution (capped only at maxDimension).
    EBitmapLoader CreateDIBFromMemory(const unsigned char* buf, unsigned int len, UINT maxDimension = 7680);

    inline Gdiplus::Bitmap* GetBitmap() const
    {
        return m_pGdiPlusBitmap;
    }

    const wchar_t* GetLastErrMsg() const
    {
        return m_lastErrMsg;
    }

private:
    EBitmapLoader CreateDIBFromDecoder(IWICBitmapDecoder* pDecoder, UINT maxDimension);
    EBitmapLoader ConvertBitmapSource(IWICBitmapSource* pOriginal, UINT maxDimension, IWICBitmapSource** ppToRenderBitmapSource);
    EBitmapLoader CreateDIBSectionFromBitmapSource(IWICBitmapSource* pToRenderBitmapSource);

    void DeleteBufferAndBmp();
    void SetLastMsg(const wchar_t* format, ...);

private:
    template<class T>
    struct SimpleRaii
    {
        using Deletor = std::function<void(T t)>;

        SimpleRaii(T t1, Deletor d)
            : t(t1), del(d)
        {
        }

        void Set(T t1)
        {
            if (del)
            {
                del(t);
            }
            t = t1;
        }

        ~SimpleRaii()
        {
            if (del)
            {
                del(t);
            }
        }

        T t;
        Deletor del;
    };

    using CoInitHandler = SimpleRaii<bool>;
    using GdiPlusInitHandler = SimpleRaii<ULONG_PTR>;

private:
    bool                m_printMsg;
    Gdiplus::Bitmap*    m_pGdiPlusBitmap;
    BYTE*               m_pbBuffer;
    IWICImagingFactory* m_pIWICFactory;

    CoInitHandler       m_hCoInit;
    GdiPlusInitHandler  m_hGdiPlusInit;

    const wchar_t* const m_msgHeader = L"BitmapLoader: ";
    wchar_t              m_lastErrMsg[1024] = { 0 };
};
