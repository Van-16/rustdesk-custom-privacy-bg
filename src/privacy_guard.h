#pragma once

#include "framework.h"
#include <string>

struct IAudioEndpointVolume;

namespace privacy_guard_internal
{
    class EndpointMuteLockCallback;
}

enum class AudioMuteMode
{
    kOff = 0,
    kAuto = 1,   // Mute only when endpoint supports ENDPOINT_HARDWARE_SUPPORT_MUTE (safe for WASAPI loopback)
    kForce = 2,  // Always mute default render endpoint
};

struct PrivacyFeaturesConfig
{
    bool hideCursor = true;
    AudioMuteMode muteHostAudio = AudioMuteMode::kAuto;
    bool lockMute = true;
};

class PrivacyGuard
{
public:
    PrivacyGuard();
    ~PrivacyGuard();

    // Must be called from the privacy window thread (after COM is initialized).
    void Initialize(HMODULE hSelfModule, DWORD ownerThreadId, UINT reassertMuteMsg);
    void Shutdown();

    // Recover any stale cursor/audio state left by a crashed/killed earlier broker.
    void RecoverStaleGuardIfAny();

    // Apply or restore protections according to current config (idempotent).
    void ApplyOnShow(const PrivacyFeaturesConfig& cfg);
    void RestoreOnHide();

    // Invoked on the privacy window thread when lock_mute detects an external unmute.
    void OnReassertMuteMessage();

    // Token-based user profile directory resolver (works even under SYSTEM service lpEnvironment=NULL).
    static std::wstring GetCurrentUserProfileDir();
    static bool IsValidUserFolder(const std::wstring& path);

    // Static helpers used by PrivacyWatchdogW exported entrypoint.
    static std::wstring GetGuardFilePath();
    static bool ForceRestoreCursor();
    static bool RestoreAudioDeviceMute(const std::wstring& deviceId, BOOL targetMute);
    static void RunWatchdog(DWORD brokerPid);

private:
    bool EnsureMagInitialized();
    void UninitializeMag();
    void HideHostCursor();
    void RestoreHostCursor();

    void MuteHostAudio(AudioMuteMode mode, bool lockMute);
    void RestoreHostAudio();
    void AttachMuteLock(IAudioEndpointVolume* pVol);
    void DetachMuteLock();

    void WriteGuardState();
    void EnsureWatchdogRunning();
    bool IsWatchdogAlive() const;

private:
    bool m_initialized = false;
    bool m_guardFileWritten = false;
    HMODULE m_hSelfModule = nullptr;
    DWORD m_ownerThreadId = 0;
    UINT m_reassertMuteMsg = 0;

    HMODULE m_hMagDll = nullptr;
    bool m_magInitialized = false;

    bool m_cursorHiddenByUs = false;

    bool m_audioMutedByUs = false;
    std::wstring m_mutedDeviceId;
    BOOL m_mutedOrigState = FALSE;

    bool m_lockMuteActive = false;
    IAudioEndpointVolume* m_pLockedVol = nullptr;
    privacy_guard_internal::EndpointMuteLockCallback* m_pVolCallback = nullptr;
    ULONGLONG m_reassertWindowStart = 0;
    DWORD m_reassertCount = 0;

    HANDLE m_hWatchdogProcess = nullptr;
};
