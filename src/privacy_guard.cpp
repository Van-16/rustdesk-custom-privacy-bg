#include "pch.h"
#include "./privacy_guard.h"

#include <algorithm>
#include <cwctype>
#include <endpointvolume.h>
#include <knownfolders.h>
#include <mmdeviceapi.h>
#include <new>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef ENDPOINT_HARDWARE_SUPPORT_MUTE
#define ENDPOINT_HARDWARE_SUPPORT_MUTE 0x00000002
#endif

#ifdef _MSC_VER
#pragma comment(lib, "advapi32.lib")
#endif

namespace
{
    typedef BOOL(WINAPI* MagInitializeFunc)();
    typedef BOOL(WINAPI* MagUninitializeFunc)();
    typedef BOOL(WINAPI* MagShowSystemCursorFunc)(BOOL fShowCursor);
    typedef BOOL(WINAPI* GetUserProfileDirectoryWFunc)(HANDLE hToken, LPWSTR lpProfileDir, LPDWORD lpcchSize);

    const CLSID kCLSID_MMDeviceEnumerator = {
        0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E }
    };
    const IID kIID_IMMDeviceEnumerator = {
        0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 }
    };
    const IID kIID_IAudioEndpointVolume = {
        0x5CDF2C82, 0x841E, 0x4546, { 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A }
    };
    const IID kIID_IAudioEndpointVolumeCallback = {
        0x657804FA, 0xD6AD, 0x4496, { 0x8A, 0x60, 0x35, 0x27, 0x52, 0xAF, 0x4F, 0x89 }
    };
    const GUID kOurAudioEventContext = {
        0x7B4D9C1A, 0x3E62, 0x4F81, { 0x9A, 0x25, 0x8C, 0x61, 0xD4, 0xF0, 0xE3, 0xB2 }
    };

    void LogGuard(const wchar_t* fmt, ...)
    {
        wchar_t buf[512] = { 0 };
        va_list args;
        va_start(args, fmt);
        _vsnwprintf(buf, (sizeof(buf) / sizeof(buf[0])) - 1, fmt, args);
        va_end(args);
        OutputDebugStringW(buf);
    }

    bool IsProcessAlive(DWORD pid)
    {
        if (pid == 0) return false;
        HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) return false;
        DWORD code = 0;
        bool alive = (GetExitCodeProcess(h, &code) && code == STILL_ACTIVE);
        CloseHandle(h);
        return alive;
    }

    std::wstring GetDllFullPath(HMODULE hMod)
    {
        wchar_t buf[MAX_PATH * 2] = { 0 };
        DWORD len = GetModuleFileNameW(hMod, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
        if (len == 0 || len >= sizeof(buf) / sizeof(buf[0])) return L"";
        return std::wstring(buf, len);
    }

    void EnsureDirChain(const std::wstring& baseProfile)
    {
        std::wstring d1 = baseProfile + L"\\AppData";
        std::wstring d2 = d1 + L"\\Local";
        std::wstring d3 = d2 + L"\\Temp";
        CreateDirectoryW(d1.c_str(), nullptr);
        CreateDirectoryW(d2.c_str(), nullptr);
        CreateDirectoryW(d3.c_str(), nullptr);
    }
}

namespace privacy_guard_internal
{
    class EndpointMuteLockCallback final : public IAudioEndpointVolumeCallback
    {
    public:
        EndpointMuteLockCallback(DWORD ownerThreadId, UINT reassertMsg)
            : m_ownerThreadId(ownerThreadId)
            , m_reassertMsg(reassertMsg)
        {
        }

        void Detach()
        {
            InterlockedExchange(&m_active, 0);
        }

        void ClearPending()
        {
            InterlockedExchange(&m_pendingPost, 0);
        }

        ULONG STDMETHODCALLTYPE AddRef() override
        {
            return static_cast<ULONG>(InterlockedIncrement(&m_refCount));
        }

        ULONG STDMETHODCALLTYPE Release() override
        {
            const LONG refs = InterlockedDecrement(&m_refCount);
            if (refs == 0)
            {
                delete this;
            }
            return static_cast<ULONG>(refs);
        }

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, VOID** ppvInterface) override
        {
            if (!ppvInterface) return E_POINTER;
            if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIID_IAudioEndpointVolumeCallback))
            {
                *ppvInterface = static_cast<IAudioEndpointVolumeCallback*>(this);
                AddRef();
                return S_OK;
            }
            *ppvInterface = nullptr;
            return E_NOINTERFACE;
        }

        // Runs on a Windows Core Audio RPC thread: strictly non-blocking, no COM calls here!
        HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA pNotify) override
        {
            if (!pNotify) return S_OK;
            if (InterlockedCompareExchange(&m_active, 0, 0) == 0) return S_OK;
            if (pNotify->bMuted) return S_OK;
            if (IsEqualGUID(pNotify->guidEventContext, kOurAudioEventContext)) return S_OK;

            if (m_ownerThreadId != 0 && m_reassertMsg != 0)
            {
                if (InterlockedCompareExchange(&m_pendingPost, 1, 0) == 0)
                {
                    if (!PostThreadMessageW(m_ownerThreadId, m_reassertMsg, 0, 0))
                    {
                        InterlockedExchange(&m_pendingPost, 0);
                    }
                }
            }
            return S_OK;
        }

    private:
        ~EndpointMuteLockCallback() = default;

        volatile LONG m_refCount = 1;
        volatile LONG m_active = 1;
        volatile LONG m_pendingPost = 0;
        DWORD m_ownerThreadId = 0;
        UINT m_reassertMsg = 0;
    };
}

PrivacyGuard::PrivacyGuard() = default;

PrivacyGuard::~PrivacyGuard()
{
    Shutdown();
}

bool PrivacyGuard::IsValidUserFolder(const std::wstring& path)
{
    if (path.empty()) return false;
    std::wstring lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    if (lower.find(L"\\system32\\config\\systemprofile") != std::wstring::npos)
    {
        return false;
    }
    if (lower.find(L"\\serviceprofiles\\") != std::wstring::npos)
    {
        return false;
    }
    return true;
}

std::wstring PrivacyGuard::GetCurrentUserProfileDir()
{
    HANDLE hToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken) || !hToken)
    {
        return L"";
    }

    std::wstring result;
    HMODULE hUserenv = LoadLibraryW(L"userenv.dll");
    if (hUserenv)
    {
        auto pGetUserProfileDir = reinterpret_cast<GetUserProfileDirectoryWFunc>(
            reinterpret_cast<void*>(GetProcAddress(hUserenv, "GetUserProfileDirectoryW")));
        if (pGetUserProfileDir)
        {
            wchar_t stackBuf[1024] = { 0 };
            DWORD len = static_cast<DWORD>(sizeof(stackBuf) / sizeof(stackBuf[0]));
            if (pGetUserProfileDir(hToken, stackBuf, &len))
            {
                result = stackBuf;
            }
            else if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && len > 1 && len < 8192)
            {
                std::wstring dynBuf(len, L'\0');
                if (pGetUserProfileDir(hToken, &dynBuf[0], &len))
                {
                    while (!dynBuf.empty() && dynBuf.back() == L'\0')
                    {
                        dynBuf.pop_back();
                    }
                    result = dynBuf;
                }
            }
        }
        FreeLibrary(hUserenv);
    }

    CloseHandle(hToken);
    if (!IsValidUserFolder(result))
    {
        return L"";
    }
    return result;
}

std::wstring PrivacyGuard::GetGuardFilePath()
{
    // 1. Try SHGetKnownFolderPath first (honors redirected AppData in interactive sessions).
    PWSTR pLocal = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &pLocal)) && pLocal)
    {
        std::wstring localDir(pLocal);
        CoTaskMemFree(pLocal);
        if (IsValidUserFolder(localDir))
        {
            std::wstring tempDir = localDir + L"\\Temp";
            CreateDirectoryW(tempDir.c_str(), nullptr);
            return tempDir + L"\\rustdesk_privacy_guard.ini";
        }
    }

    // 2. Fallback to token-based GetUserProfileDirectoryW:
    //    CRITICAL when RustDesk Windows Service launches RuntimeBroker_rustdesk.exe via
    //    CreateProcessAsUserW(..., lpEnvironment=NULL, ...), where USERPROFILE points to
    //    SYSTEM's systemprofile and SHGetKnownFolderPath fails with E_ACCESSDENIED (0x80070005).
    const std::wstring profile = GetCurrentUserProfileDir();
    if (!profile.empty())
    {
        EnsureDirChain(profile);
        return profile + L"\\AppData\\Local\\Temp\\rustdesk_privacy_guard.ini";
    }

    // 3. Last-resort fallback
    wchar_t tmp[MAX_PATH] = { 0 };
    DWORD n = GetTempPathW(MAX_PATH, tmp);
    if (n > 0 && n < MAX_PATH)
    {
        return std::wstring(tmp) + L"rustdesk_privacy_guard.ini";
    }
    return L"C:\\Windows\\Temp\\rustdesk_privacy_guard.ini";
}

void PrivacyGuard::Initialize(HMODULE hSelfModule, DWORD ownerThreadId, UINT reassertMuteMsg)
{
    m_initialized = true;
    m_hSelfModule = hSelfModule;
    m_ownerThreadId = ownerThreadId;
    m_reassertMuteMsg = reassertMuteMsg;
    RecoverStaleGuardIfAny();
}

void PrivacyGuard::Shutdown()
{
    if (!m_initialized) return;
    RestoreOnHide();
    UninitializeMag();
    if (m_hWatchdogProcess)
    {
        CloseHandle(m_hWatchdogProcess);
        m_hWatchdogProcess = nullptr;
    }
    m_initialized = false;
}

void PrivacyGuard::RecoverStaleGuardIfAny()
{
    const std::wstring path = GetGuardFilePath();
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        return;
    }

    const UINT stalePid = GetPrivateProfileIntW(L"Guard", L"pid", 0, path.c_str());
    if (stalePid != 0 && stalePid != GetCurrentProcessId() && IsProcessAlive(stalePid))
    {
        return; // Another live broker owns this guard file
    }

    const UINT staleCursor = GetPrivateProfileIntW(L"Guard", L"cursor_hidden", 0, path.c_str());
    const UINT staleAudio = GetPrivateProfileIntW(L"Guard", L"audio_muted", 0, path.c_str());
    const UINT staleOrigMute = GetPrivateProfileIntW(L"Guard", L"audio_orig_mute", 0, path.c_str());
    wchar_t devIdBuf[512] = { 0 };
    GetPrivateProfileStringW(L"Guard", L"audio_device_id", L"", devIdBuf, 512, path.c_str());

    if (staleCursor != 0)
    {
        LogGuard(L"PrivacyGuard: Recovering stale hidden cursor from pid %u\n", stalePid);
        (void)ForceRestoreCursor();
    }
    if (staleAudio != 0 && devIdBuf[0] != L'\0')
    {
        LogGuard(L"PrivacyGuard: Recovering stale muted audio device from pid %u\n", stalePid);
        (void)RestoreAudioDeviceMute(devIdBuf, staleOrigMute ? TRUE : FALSE);
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    DeleteFileW(path.c_str());
}

bool PrivacyGuard::EnsureMagInitialized()
{
    if (m_magInitialized) return true;

    if (!m_hMagDll)
    {
        m_hMagDll = LoadLibraryW(L"Magnification.dll");
        if (!m_hMagDll)
        {
            LogGuard(L"PrivacyGuard: Failed to load Magnification.dll, err 0x%lx\n", GetLastError());
            return false;
        }
    }

    auto pMagInit = reinterpret_cast<MagInitializeFunc>(
        reinterpret_cast<void*>(GetProcAddress(m_hMagDll, "MagInitialize")));
    if (!pMagInit)
    {
        LogGuard(L"PrivacyGuard: MagInitialize export missing\n");
        return false;
    }

    if (!pMagInit())
    {
        LogGuard(L"PrivacyGuard: MagInitialize failed, err 0x%lx\n", GetLastError());
        return false;
    }

    m_magInitialized = true;
    return true;
}

void PrivacyGuard::UninitializeMag()
{
    if (m_magInitialized && m_hMagDll)
    {
        auto pMagUninit = reinterpret_cast<MagUninitializeFunc>(
            reinterpret_cast<void*>(GetProcAddress(m_hMagDll, "MagUninitialize")));
        if (pMagUninit)
        {
            pMagUninit();
        }
        m_magInitialized = false;
    }
    if (m_hMagDll)
    {
        FreeLibrary(m_hMagDll);
        m_hMagDll = nullptr;
    }
}

void PrivacyGuard::HideHostCursor()
{
    if (!EnsureMagInitialized()) return;

    auto pMagShow = reinterpret_cast<MagShowSystemCursorFunc>(
        reinterpret_cast<void*>(GetProcAddress(m_hMagDll, "MagShowSystemCursor")));
    if (!pMagShow) return;

    if (pMagShow(FALSE))
    {
        m_cursorHiddenByUs = true;
        LogGuard(L"PrivacyGuard: Host physical cursor hidden via MagShowSystemCursor(FALSE)\n");
    }
    else
    {
        LogGuard(L"PrivacyGuard: MagShowSystemCursor(FALSE) failed, err 0x%lx\n", GetLastError());
    }
}

void PrivacyGuard::RestoreHostCursor()
{
    if (!m_cursorHiddenByUs) return;

    if (m_hMagDll)
    {
        auto pMagShow = reinterpret_cast<MagShowSystemCursorFunc>(
            reinterpret_cast<void*>(GetProcAddress(m_hMagDll, "MagShowSystemCursor")));
        if (pMagShow)
        {
            pMagShow(TRUE);
        }
    }
    else
    {
        (void)ForceRestoreCursor();
    }
    m_cursorHiddenByUs = false;
    LogGuard(L"PrivacyGuard: Host physical cursor restored\n");
}

void PrivacyGuard::AttachMuteLock(IAudioEndpointVolume* pVol)
{
    DetachMuteLock();
    if (!pVol || m_ownerThreadId == 0 || m_reassertMuteMsg == 0) return;

    auto* cb = new (std::nothrow) privacy_guard_internal::EndpointMuteLockCallback(
        m_ownerThreadId, m_reassertMuteMsg);
    if (!cb) return;

    HRESULT hr = pVol->RegisterControlChangeNotify(cb);
    if (SUCCEEDED(hr))
    {
        pVol->AddRef();
        m_pLockedVol = pVol;
        m_pVolCallback = cb;
        m_lockMuteActive = true;
        m_reassertWindowStart = 0;
        m_reassertCount = 0;
        LogGuard(L"PrivacyGuard: Mute lock callback registered (lock_mute=1)\n");
    }
    else
    {
        LogGuard(L"PrivacyGuard: RegisterControlChangeNotify failed, 0x%lx\n", hr);
        cb->Release();
    }
}

void PrivacyGuard::DetachMuteLock()
{
    m_lockMuteActive = false;
    if (m_pVolCallback)
    {
        m_pVolCallback->Detach();
    }
    if (m_pLockedVol && m_pVolCallback)
    {
        (void)m_pLockedVol->UnregisterControlChangeNotify(m_pVolCallback);
    }
    if (m_pVolCallback)
    {
        m_pVolCallback->Release();
        m_pVolCallback = nullptr;
    }
    if (m_pLockedVol)
    {
        m_pLockedVol->Release();
        m_pLockedVol = nullptr;
    }
}

void PrivacyGuard::OnReassertMuteMessage()
{
    if (m_pVolCallback)
    {
        m_pVolCallback->ClearPending();
    }
    if (!m_audioMutedByUs || !m_lockMuteActive || !m_pLockedVol)
    {
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (now - m_reassertWindowStart > 1000)
    {
        m_reassertWindowStart = now;
        m_reassertCount = 0;
    }
    if (++m_reassertCount > 60)
    {
        LogGuard(L"PrivacyGuard: Rate-limiting mute lock re-assertion\n");
        return;
    }

    BOOL curMute = TRUE;
    if (SUCCEEDED(m_pLockedVol->GetMute(&curMute)) && !curMute)
    {
        HRESULT hr = m_pLockedVol->SetMute(TRUE, &kOurAudioEventContext);
        LogGuard(L"PrivacyGuard: Re-asserted host audio mute (lock_mute=1), hr=0x%lx\n", hr);
    }
}

void PrivacyGuard::MuteHostAudio(AudioMuteMode mode, bool lockMute)
{
    if (mode == AudioMuteMode::kOff)
    {
        if (m_audioMutedByUs)
        {
            RestoreHostAudio();
        }
        return;
    }

    // Idempotent: if we already muted an endpoint in this active privacy session,
    // keep the original saved mute state and only sync lock_mute registration if changed.
    if (m_audioMutedByUs)
    {
        if (lockMute && !m_lockMuteActive && !m_mutedDeviceId.empty())
        {
            IMMDeviceEnumerator* pEnum = nullptr;
            if (SUCCEEDED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                kIID_IMMDeviceEnumerator, reinterpret_cast<void**>(&pEnum))) && pEnum)
            {
                IMMDevice* pDevice = nullptr;
                if (SUCCEEDED(pEnum->GetDevice(m_mutedDeviceId.c_str(), &pDevice)) && pDevice)
                {
                    IAudioEndpointVolume* pVol = nullptr;
                    if (SUCCEEDED(pDevice->Activate(kIID_IAudioEndpointVolume, CLSCTX_ALL, nullptr,
                        reinterpret_cast<void**>(&pVol))) && pVol)
                    {
                        AttachMuteLock(pVol);
                        pVol->Release();
                    }
                    pDevice->Release();
                }
                pEnum->Release();
            }
        }
        else if (!lockMute && m_lockMuteActive)
        {
            DetachMuteLock();
            LogGuard(L"PrivacyGuard: Mute lock callback detached (lock_mute=0)\n");
        }
        return;
    }

    IMMDeviceEnumerator* pEnum = nullptr;
    HRESULT hr = CoCreateInstance(
        kCLSID_MMDeviceEnumerator,
        nullptr,
        CLSCTX_ALL,
        kIID_IMMDeviceEnumerator,
        reinterpret_cast<void**>(&pEnum));
    if (FAILED(hr) || !pEnum)
    {
        LogGuard(L"PrivacyGuard: CoCreateInstance(MMDeviceEnumerator) failed, 0x%lx\n", hr);
        return;
    }

    IMMDevice* pDevice = nullptr;
    hr = pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDevice);
    if (SUCCEEDED(hr) && pDevice)
    {
        LPWSTR pwszId = nullptr;
        std::wstring devId;
        if (SUCCEEDED(pDevice->GetId(&pwszId)) && pwszId)
        {
            devId = pwszId;
            CoTaskMemFree(pwszId);
        }

        IAudioEndpointVolume* pVol = nullptr;
        hr = pDevice->Activate(kIID_IAudioEndpointVolume, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&pVol));
        if (SUCCEEDED(hr) && pVol)
        {
            DWORD hwMask = 0;
            BOOL origMute = FALSE;
            (void)pVol->QueryHardwareSupport(&hwMask);
            HRESULT hrMute = pVol->GetMute(&origMute);

            const bool hasHwMute = (hwMask & ENDPOINT_HARDWARE_SUPPORT_MUTE) != 0;
            if (SUCCEEDED(hrMute) && origMute == TRUE)
            {
                LogGuard(L"PrivacyGuard: Host audio endpoint is already muted; leaving untouched.\n");
            }
            else if (mode == AudioMuteMode::kAuto && !hasHwMute)
            {
                LogGuard(L"PrivacyGuard: Skipping host mute in auto mode (HW_MASK=0x%lx lacks HW_MUTE, would silence remote loopback).\n", hwMask);
            }
            else if (!devId.empty())
            {
                hr = pVol->SetMute(TRUE, &kOurAudioEventContext);
                if (SUCCEEDED(hr))
                {
                    m_audioMutedByUs = true;
                    m_mutedDeviceId = devId;
                    m_mutedOrigState = origMute;
                    LogGuard(L"PrivacyGuard: Host audio muted (HW_MASK=0x%lx, origMute=%d, lockMute=%d)\n",
                        hwMask, origMute ? 1 : 0, lockMute ? 1 : 0);
                    if (lockMute)
                    {
                        AttachMuteLock(pVol);
                    }
                }
                else
                {
                    LogGuard(L"PrivacyGuard: SetMute(TRUE) failed, 0x%lx\n", hr);
                }
            }
            pVol->Release();
        }
        pDevice->Release();
    }
    pEnum->Release();
}

void PrivacyGuard::RestoreHostAudio()
{
    DetachMuteLock();
    if (!m_audioMutedByUs) return;

    if (!m_mutedDeviceId.empty())
    {
        (void)RestoreAudioDeviceMute(m_mutedDeviceId, m_mutedOrigState);
    }
    m_audioMutedByUs = false;
    m_mutedDeviceId.clear();
    m_mutedOrigState = FALSE;
    LogGuard(L"PrivacyGuard: Host audio mute state restored\n");
}

void PrivacyGuard::WriteGuardState()
{
    if (!m_initialized) return;
    const std::wstring path = GetGuardFilePath();
    if (!m_cursorHiddenByUs && !m_audioMutedByUs)
    {
        if (!m_guardFileWritten) return;
        WritePrivateProfileStringW(L"Guard", L"cursor_hidden", L"0", path.c_str());
        WritePrivateProfileStringW(L"Guard", L"audio_muted", L"0", path.c_str());
        WritePrivateProfileStringW(L"Guard", L"audio_device_id", L"", path.c_str());
        return;
    }

    m_guardFileWritten = true;
    wchar_t pidBuf[32] = { 0 };
    _snwprintf(pidBuf, 31, L"%lu", GetCurrentProcessId());
    WritePrivateProfileStringW(L"Guard", L"pid", pidBuf, path.c_str());
    WritePrivateProfileStringW(L"Guard", L"cursor_hidden", m_cursorHiddenByUs ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"Guard", L"audio_muted", m_audioMutedByUs ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"Guard", L"audio_device_id", m_mutedDeviceId.c_str(), path.c_str());
    WritePrivateProfileStringW(L"Guard", L"audio_orig_mute", m_mutedOrigState ? L"1" : L"0", path.c_str());
}

bool PrivacyGuard::IsWatchdogAlive() const
{
    if (!m_hWatchdogProcess) return false;
    DWORD code = 0;
    return GetExitCodeProcess(m_hWatchdogProcess, &code) && code == STILL_ACTIVE;
}

void PrivacyGuard::EnsureWatchdogRunning()
{
    if (!m_cursorHiddenByUs && !m_audioMutedByUs) return;
    if (IsWatchdogAlive()) return;

    if (m_hWatchdogProcess)
    {
        CloseHandle(m_hWatchdogProcess);
        m_hWatchdogProcess = nullptr;
    }

    const std::wstring dllPath = GetDllFullPath(m_hSelfModule);
    if (dllPath.empty()) return;

    wchar_t sysDir[MAX_PATH] = { 0 };
    UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;

    std::wstring rundllExe = std::wstring(sysDir) + L"\\rundll32.exe";
    wchar_t pidBuf[32] = { 0 };
    _snwprintf(pidBuf, 31, L"%lu", GetCurrentProcessId());

    // Pass "PrivacyWatchdog" (without trailing 'W') so rundll32 resolves "PrivacyWatchdogW"
    // and passes UTF-16 LPWSTR lpszCmdLine.
    std::wstring cmdLine = L"\"" + rundllExe + L"\" \"" + dllPath + L"\",PrivacyWatchdog " + pidBuf;
    std::wstring mutableCmd = cmdLine;

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};

    BOOL ok = CreateProcessW(
        rundllExe.c_str(),
        &mutableCmd[0],
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi);
    if (ok)
    {
        CloseHandle(pi.hThread);
        m_hWatchdogProcess = pi.hProcess;
        LogGuard(L"PrivacyGuard: Spawned watchdog rundll32 (pid=%lu) watching broker pid=%lu\n",
            pi.dwProcessId, GetCurrentProcessId());
    }
    else
    {
        LogGuard(L"PrivacyGuard: Failed to spawn watchdog rundll32, err 0x%lx\n", GetLastError());
    }
}

void PrivacyGuard::ApplyOnShow(const PrivacyFeaturesConfig& cfg)
{
    if (cfg.hideCursor)
    {
        HideHostCursor();
    }
    else if (m_cursorHiddenByUs)
    {
        RestoreHostCursor();
    }

    MuteHostAudio(cfg.muteHostAudio, cfg.lockMute);

    // Persist state FIRST, then ensure watchdog is armed so TerminateProcess can never leave stuck state.
    WriteGuardState();
    EnsureWatchdogRunning();
}

void PrivacyGuard::RestoreOnHide()
{
    RestoreHostCursor();
    RestoreHostAudio();
    WriteGuardState();
}

bool PrivacyGuard::ForceRestoreCursor()
{
    HMODULE hMag = LoadLibraryW(L"Magnification.dll");
    if (!hMag) return false;

    auto pInit = reinterpret_cast<MagInitializeFunc>(reinterpret_cast<void*>(GetProcAddress(hMag, "MagInitialize")));
    auto pShow = reinterpret_cast<MagShowSystemCursorFunc>(reinterpret_cast<void*>(GetProcAddress(hMag, "MagShowSystemCursor")));
    auto pUninit = reinterpret_cast<MagUninitializeFunc>(reinterpret_cast<void*>(GetProcAddress(hMag, "MagUninitialize")));

    bool ok = false;
    if (pInit && pShow && pUninit)
    {
        if (pInit())
        {
            ok = (pShow(TRUE) != FALSE);
            pUninit();
        }
    }
    FreeLibrary(hMag);
    return ok;
}

bool PrivacyGuard::RestoreAudioDeviceMute(const std::wstring& deviceId, BOOL targetMute)
{
    if (deviceId.empty()) return false;

    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool didCoInit = SUCCEEDED(hrCo);

    bool restored = false;
    IMMDeviceEnumerator* pEnum = nullptr;
    HRESULT hr = CoCreateInstance(
        kCLSID_MMDeviceEnumerator,
        nullptr,
        CLSCTX_ALL,
        kIID_IMMDeviceEnumerator,
        reinterpret_cast<void**>(&pEnum));
    if (SUCCEEDED(hr) && pEnum)
    {
        IMMDevice* pDevice = nullptr;
        hr = pEnum->GetDevice(deviceId.c_str(), &pDevice);
        if (SUCCEEDED(hr) && pDevice)
        {
            IAudioEndpointVolume* pVol = nullptr;
            hr = pDevice->Activate(kIID_IAudioEndpointVolume, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&pVol));
            if (SUCCEEDED(hr) && pVol)
            {
                hr = pVol->SetMute(targetMute, &kOurAudioEventContext);
                restored = SUCCEEDED(hr);
                pVol->Release();
            }
            pDevice->Release();
        }
        pEnum->Release();
    }

    if (didCoInit)
    {
        CoUninitialize();
    }
    return restored;
}

void PrivacyGuard::RunWatchdog(DWORD brokerPid)
{
    if (brokerPid != 0)
    {
        HANDLE hBroker = OpenProcess(SYNCHRONIZE, FALSE, brokerPid);
        if (hBroker)
        {
            WaitForSingleObject(hBroker, INFINITE);
            CloseHandle(hBroker);
        }
    }

    const std::wstring path = GetGuardFilePath();
    if (brokerPid == 0)
    {
        // Manual emergency force-restore mode
        (void)ForceRestoreCursor();
    }

    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        return;
    }

    const UINT filePid = GetPrivateProfileIntW(L"Guard", L"pid", 0, path.c_str());
    if (brokerPid != 0 && filePid != 0 && filePid != brokerPid)
    {
        // A newer broker has already taken over; do not disturb it.
        return;
    }

    const UINT needCursor = GetPrivateProfileIntW(L"Guard", L"cursor_hidden", 0, path.c_str());
    const UINT needAudio = GetPrivateProfileIntW(L"Guard", L"audio_muted", 0, path.c_str());
    const UINT origMute = GetPrivateProfileIntW(L"Guard", L"audio_orig_mute", 0, path.c_str());
    wchar_t devIdBuf[512] = { 0 };
    GetPrivateProfileStringW(L"Guard", L"audio_device_id", L"", devIdBuf, 512, path.c_str());

    if (needCursor != 0)
    {
        LogGuard(L"PrivacyWatchdog: Broker pid=%lu exited while cursor hidden -> restoring!\n", brokerPid);
        (void)ForceRestoreCursor();
    }
    if (needAudio != 0 && devIdBuf[0] != L'\0')
    {
        LogGuard(L"PrivacyWatchdog: Broker pid=%lu exited while audio muted -> restoring!\n", brokerPid);
        (void)RestoreAudioDeviceMute(devIdBuf, origMute ? TRUE : FALSE);
    }

    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    DeleteFileW(path.c_str());
}

extern "C" __declspec(dllexport) void CALLBACK PrivacyWatchdogW(
    HWND /*hwnd*/, HINSTANCE /*hinst*/, LPWSTR lpszCmdLine, int /*nCmdShow*/)
{
    DWORD pid = 0;
    if (lpszCmdLine && lpszCmdLine[0] != L'\0')
    {
        pid = static_cast<DWORD>(wcstoul(lpszCmdLine, nullptr, 10));
    }
    PrivacyGuard::RunWatchdog(pid);
}
