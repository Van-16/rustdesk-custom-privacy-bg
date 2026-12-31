// Custom RustDesk Privacy Mode WindowInjection.dll
// Based on rustdesk-org/RustDeskTempTopMostWindow (commit ecd8d6a1)
// Enhancements:
//   - Dynamic external image loading (PNG/JPG/JPEG/BMP/WEBP) with zero file locking
//   - Auto-reload on privacy mode show (no restart or recompilation needed)
//   - Native 2K/4K+ resolution rendering with Cover / Contain / Stretch scaling
//   - Token-based user profile lookup (GetUserProfileDirectoryW) for SYSTEM service compatibility
//   - Hide host physical mouse cursor via MagShowSystemCursor (controller keeps full dynamic cursor)
//   - Hardware post-loopback host speaker mute with optional lock_mute protection
//   - Zero-extra-file rundll32 Watchdog (PrivacyWatchdogW) for crash/TerminateProcess recovery

#include "pch.h"

#include <algorithm>
#include <cwctype>
#include <knownfolders.h>
#include <memory>
#include <shlobj.h>
#include <stdio.h>
#include <string>
#include <tchar.h>
#include <vector>

#include "./bitmap_loader.h"
#include "./img.h"
#include "./privacy_guard.h"

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

#ifdef _MSC_VER
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

enum ZBID
{
	ZBID_DEFAULT = 0,
	ZBID_DESKTOP = 1,
	ZBID_UIACCESS = 2,
	ZBID_IMMERSIVE_IHM = 3,
	ZBID_IMMERSIVE_NOTIFICATION = 4,
	ZBID_IMMERSIVE_APPCHROME = 5,
	ZBID_IMMERSIVE_MOGO = 6,
	ZBID_IMMERSIVE_EDGY = 7,
	ZBID_IMMERSIVE_INACTIVEMOBODY = 8,
	ZBID_IMMERSIVE_INACTIVEDOCK = 9,
	ZBID_IMMERSIVE_ACTIVEMOBODY = 10,
	ZBID_IMMERSIVE_ACTIVEDOCK = 11,
	ZBID_IMMERSIVE_BACKGROUND = 12,
	ZBID_IMMERSIVE_SEARCH = 13,
	ZBID_GENUINE_WINDOWS = 14,
	ZBID_IMMERSIVE_RESTRICTED = 15,
	ZBID_SYSTEM_TOOLS = 16,
	ZBID_LOCK = 17,
	ZBID_ABOVELOCK_UX = 18,
};

enum class ScaleMode
{
	kCover = 0,
	kContain = 1,
	kStretch = 2,
};

const wchar_t* WindowTitle = L"RustDeskPrivacyWindow";
const wchar_t* ClassName = L"RustDeskPrivacyWindowClass";
constexpr UINT WM_RUSTDESK_REFRESH_WINDOWS = WM_APP + 1;
constexpr UINT WM_RUSTDESK_SHUTDOWN_WINDOWS = WM_APP + 2;
constexpr UINT WM_RUSTDESK_SHOW_WINDOWS = WM_APP + 3;
constexpr UINT WM_RUSTDESK_HIDE_WINDOWS = WM_APP + 4;
constexpr UINT WM_RUSTDESK_REASSERT_MUTE = WM_APP + 100;

typedef enum tagDWMWINDOWATTRIBUTE_LOCAL {
	DWMWA_LOCAL_EXCLUDED_FROM_PEEK = 12,
} DWMWINDOWATTRIBUTE_LOCAL;

typedef HWND(WINAPI* CreateWindowInBandFunc)(
	DWORD dwExStyle, ATOM atom, LPCWSTR lpWindowName, DWORD dwStyle,
	int X, int Y, int nWidth, int nHeight,
	HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam, DWORD band);
typedef HRESULT(WINAPI* DwmSetWindowAttributeFunc)(
	HWND hwnd, DWORD dwAttribute, LPCVOID pvAttribute, DWORD cbAttribute);

struct FileStamp
{
	bool exists = false;
	ULONGLONG writeTime = 0;
	ULONGLONG fileSize = 0;

	bool operator==(const FileStamp& o) const
	{
		return exists == o.exists && writeTime == o.writeTime && fileSize == o.fileSize;
	}
	bool operator!=(const FileStamp& o) const
	{
		return !(*this == o);
	}
};

// Window handles, image state, and privacy guard are owned by the privacy window thread.
std::vector<HWND> g_hwnds;
ATOM g_privacy_window_atom = 0;
HMODULE g_module = nullptr;
UINT g_zbid = ZBID_DEFAULT;
volatile LONG g_window_thread_id = 0;

bool g_refresh_pending = false;
bool g_refreshing_windows = false;
bool g_shutting_down_windows = false;
bool g_show_windows_after_refresh = false;
bool g_privacy_windows_visible = false;

ScaleMode g_scale_mode = ScaleMode::kCover;
PrivacyFeaturesConfig g_privacy_cfg;
std::wstring g_loaded_image_path;
FileStamp g_loaded_image_stamp;
bool g_loaded_from_memory = false;

#ifdef WINDOWINJECTION_EXPORTS
BitmapLoader g_bitmapLoader(false);
#else
BitmapLoader g_bitmapLoader(true);
#endif
PrivacyGuard g_privacyGuard;

VOID OnPaintGdiPlus(HWND hwnd, HDC hdc);
BOOL IsWindowsVersionOrGreater(DWORD os_major, DWORD os_minor, DWORD build_number, WORD sp_major, WORD sp_minor);
HRESULT SetDwmBoolWindowAttribute(HWND hwnd, DWORD attribute, BOOL enabled);
HWND CreateWin(HMODULE hModule, UINT zbid, const wchar_t* title, const wchar_t* classname, const RECT& monitorRect);
bool CreatePrivacyWindows(HMODULE hModule, UINT zbid, bool showWindows);
bool RefreshPrivacyWindows(HMODULE hModule, UINT zbid);
void SchedulePrivacyWindowRefresh();
bool HandlePrivacyThreadMessage(UINT message);
bool PostPrivacyThreadMessage(UINT message, bool reportError);
DWORD GetPrivacyWindowThreadId();
bool RemovePrivacyWindow(HWND hwnd);
bool DestroyPrivacyWindowsFrom(size_t begin);
HWND FailCreatedWindow(HWND hwnd, const wchar_t* caption);
void SetPrivacyWindowsVisible(bool visible);
void DebugLogLastError(const wchar_t* caption);
DWORD FinishPrivacyThread(DWORD result);
bool ReloadBackgroundIfNeeded(bool forceInvalidate);

namespace
{
	std::wstring TrimWhitespace(const std::wstring& s)
	{
		size_t start = 0;
		while (start < s.size() && iswspace(s[start])) ++start;
		size_t end = s.size();
		while (end > start && iswspace(s[end - 1])) --end;
		std::wstring trimmed = s.substr(start, end - start);
		if (trimmed.size() >= 2 && trimmed.front() == L'"' && trimmed.back() == L'"')
		{
			trimmed = trimmed.substr(1, trimmed.size() - 2);
		}
		return trimmed;
	}

	std::wstring ToLowerCopy(std::wstring s)
	{
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
		return s;
	}

	bool IsRunningUnderRundll32()
	{
		wchar_t exePath[MAX_PATH * 2] = { 0 };
		DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0])));
		if (len == 0 || len >= sizeof(exePath) / sizeof(exePath[0])) return false;
		std::wstring full(exePath, len);
		size_t slash = full.find_last_of(L"\\/");
		std::wstring base = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
		return ToLowerCopy(base) == L"rundll32.exe";
	}

	bool QueryFileStamp(const std::wstring& path, FileStamp& outStamp)
	{
		outStamp = FileStamp{};
		if (path.empty()) return false;

		WIN32_FILE_ATTRIBUTE_DATA fad = {};
		if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad))
		{
			return false;
		}
		if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			return false;
		}
		ULARGE_INTEGER wt = {};
		wt.LowPart = fad.ftLastWriteTime.dwLowDateTime;
		wt.HighPart = fad.ftLastWriteTime.dwHighDateTime;
		ULARGE_INTEGER sz = {};
		sz.LowPart = fad.nFileSizeLow;
		sz.HighPart = fad.nFileSizeHigh;

		outStamp.exists = true;
		outStamp.writeTime = wt.QuadPart;
		outStamp.fileSize = sz.QuadPart;
		return true;
	}

	std::wstring GetKnownFolderDir(REFKNOWNFOLDERID rfid)
	{
		PWSTR pPath = nullptr;
		if (SUCCEEDED(SHGetKnownFolderPath(rfid, 0, nullptr, &pPath)) && pPath)
		{
			std::wstring result(pPath);
			CoTaskMemFree(pPath);
			return result;
		}
		return L"";
	}

	std::wstring GetModuleDirectory(HMODULE hMod)
	{
		wchar_t pathBuf[MAX_PATH * 2] = { 0 };
		DWORD len = GetModuleFileNameW(hMod, pathBuf, static_cast<DWORD>(sizeof(pathBuf) / sizeof(pathBuf[0])));
		if (len == 0 || len >= sizeof(pathBuf) / sizeof(pathBuf[0]))
		{
			return L"";
		}
		std::wstring full(pathBuf, len);
		const size_t slash = full.find_last_of(L"\\/");
		if (slash == std::wstring::npos)
		{
			return L"";
		}
		return full.substr(0, slash);
	}

	std::wstring JoinPath(const std::wstring& dir, const std::wstring& child)
	{
		if (dir.empty()) return child;
		if (dir.back() == L'\\' || dir.back() == L'/') return dir + child;
		return dir + L"\\" + child;
	}

	bool IsAbsolutePath(const std::wstring& p)
	{
		if (p.size() >= 2 && p[1] == L':') return true;
		if (p.size() >= 2 && p[0] == L'\\' && p[1] == L'\\') return true;
		return false;
	}

	void AppendUniqueDir(std::vector<std::wstring>& dirs, const std::wstring& dir)
	{
		if (dir.empty()) return;
		const std::wstring lower = ToLowerCopy(dir);
		for (const auto& existing : dirs)
		{
			if (ToLowerCopy(existing) == lower) return;
		}
		dirs.push_back(dir);
	}

	std::vector<std::wstring> GetSearchDirectories()
	{
		std::vector<std::wstring> dirs;
		const std::wstring profile = PrivacyGuard::GetCurrentUserProfileDir();

		// Priority 1: %APPDATA%\RustDesk\config (honors folder redirection + SYSTEM-service lpEnvironment=NULL)
		const std::wstring roaming = GetKnownFolderDir(FOLDERID_RoamingAppData);
		if (PrivacyGuard::IsValidUserFolder(roaming))
		{
			AppendUniqueDir(dirs, JoinPath(roaming, L"RustDesk\\config"));
		}
		if (!profile.empty())
		{
			AppendUniqueDir(dirs, JoinPath(profile, L"AppData\\Roaming\\RustDesk\\config"));
		}

		// Priority 2: %LOCALAPPDATA%\rustdesk
		const std::wstring local = GetKnownFolderDir(FOLDERID_LocalAppData);
		if (PrivacyGuard::IsValidUserFolder(local))
		{
			AppendUniqueDir(dirs, JoinPath(local, L"rustdesk"));
		}
		if (!profile.empty())
		{
			AppendUniqueDir(dirs, JoinPath(profile, L"AppData\\Local\\rustdesk"));
		}

		// Priority 3: directory containing WindowInjection.dll
		AppendUniqueDir(dirs, GetModuleDirectory(g_module));

		return dirs;
	}

	ScaleMode ParseScaleMode(const std::wstring& text)
	{
		const std::wstring lower = ToLowerCopy(TrimWhitespace(text));
		if (lower == L"contain" || lower == L"fit") return ScaleMode::kContain;
		if (lower == L"stretch" || lower == L"fill") return ScaleMode::kStretch;
		return ScaleMode::kCover;
	}

	bool ParseBoolSetting(const std::wstring& text, bool defaultVal)
	{
		const std::wstring lower = ToLowerCopy(TrimWhitespace(text));
		if (lower == L"0" || lower == L"false" || lower == L"off" || lower == L"no") return false;
		if (lower == L"1" || lower == L"true" || lower == L"on" || lower == L"yes") return true;
		return defaultVal;
	}

	AudioMuteMode ParseAudioMuteMode(const std::wstring& text)
	{
		const std::wstring lower = ToLowerCopy(TrimWhitespace(text));
		if (lower == L"0" || lower == L"false" || lower == L"off" || lower == L"no") return AudioMuteMode::kOff;
		if (lower == L"force" || lower == L"always") return AudioMuteMode::kForce;
		return AudioMuteMode::kAuto;
	}

	void ResolveDesiredConfig(
		std::wstring& outImagePath,
		FileStamp& outStamp,
		ScaleMode& outMode,
		PrivacyFeaturesConfig& outPrivacyCfg)
	{
		outImagePath.clear();
		outStamp = FileStamp{};
		outMode = ScaleMode::kCover;
		outPrivacyCfg = PrivacyFeaturesConfig{};

		const auto dirs = GetSearchDirectories();

		// Step 1: Check optional privacy_bg.ini in priority order
		for (const auto& dir : dirs)
		{
			const std::wstring iniPath = JoinPath(dir, L"privacy_bg.ini");
			FileStamp iniStamp;
			if (!QueryFileStamp(iniPath, iniStamp))
			{
				continue;
			}

			wchar_t modeBuf[64] = { 0 };
			GetPrivateProfileStringW(L"Background", L"mode", L"cover", modeBuf, 64, iniPath.c_str());
			outMode = ParseScaleMode(modeBuf);

			wchar_t hideBuf[32] = { 0 };
			GetPrivateProfileStringW(L"Privacy", L"hide_cursor", L"1", hideBuf, 32, iniPath.c_str());
			outPrivacyCfg.hideCursor = ParseBoolSetting(hideBuf, true);

			wchar_t muteBuf[32] = { 0 };
			GetPrivateProfileStringW(L"Privacy", L"mute_host_audio", L"auto", muteBuf, 32, iniPath.c_str());
			outPrivacyCfg.muteHostAudio = ParseAudioMuteMode(muteBuf);

			wchar_t lockMuteBuf[32] = { 0 };
			GetPrivateProfileStringW(L"Privacy", L"lock_mute", L"1", lockMuteBuf, 32, iniPath.c_str());
			outPrivacyCfg.lockMute = ParseBoolSetting(lockMuteBuf, true);

			wchar_t imgBuf[1024] = { 0 };
			GetPrivateProfileStringW(L"Background", L"image", L"", imgBuf, 1024, iniPath.c_str());
			std::wstring customImg = TrimWhitespace(imgBuf);
			if (!customImg.empty())
			{
				if (!IsAbsolutePath(customImg))
				{
					customImg = JoinPath(dir, customImg);
				}
				FileStamp st;
				if (QueryFileStamp(customImg, st))
				{
					outImagePath = customImg;
					outStamp = st;
				}
				else
				{
					wchar_t warnBuf[1280] = { 0 };
					_snwprintf(warnBuf, (sizeof(warnBuf) / sizeof(warnBuf[0])) - 1,
						L"WindowInjection: Configured image= path not found (%ls); falling back to built-in 2K black screen.\n",
						customImg.c_str());
					OutputDebugStringW(warnBuf);
				}
				// Explicit image= setting takes precedence: do not silently fall back to scanning privacy_bg.*
				return;
			}
			break;
		}

		// Step 2: Check default external image filenames in priority directories
		static const wchar_t* kCandidateNames[] = {
			L"privacy_bg.png",
			L"privacy_bg.jpg",
			L"privacy_bg.jpeg",
			L"privacy_bg.bmp",
			L"privacy_bg.webp",
		};

		for (const auto& dir : dirs)
		{
			for (const wchar_t* name : kCandidateNames)
			{
				const std::wstring candidate = JoinPath(dir, name);
				FileStamp st;
				if (QueryFileStamp(candidate, st))
				{
					outImagePath = candidate;
					outStamp = st;
					return;
				}
			}
		}
	}
}

void ShowErrorMsg(const wchar_t* caption)
{
	DWORD code = GetLastError();
	wchar_t msg[256] = { 0 };
	FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
		nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
		msg, static_cast<DWORD>(sizeof(msg) / sizeof(msg[0])), nullptr);

	wchar_t buf[1024] = { 0 };
	_snwprintf(buf, (sizeof(buf) / sizeof(buf[0])) - 1, L"%ls: %ls, code 0x%lx\n", caption, msg, code);
#ifdef WINDOWINJECTION_EXPORTS
	OutputDebugStringW(buf);
#else
	wprintf(L"%ls", buf);
#endif
}

void ShowBitmapLoaderErrorMsg(const wchar_t* msg, EBitmapLoader code, const wchar_t* detail)
{
	wchar_t buf[1024] = { 0 };
	_snwprintf(buf, (sizeof(buf) / sizeof(buf[0])) - 1, L"BitmapLoader: %ls, %ls, code %d\n", msg, detail, static_cast<int>(code));
#ifdef WINDOWINJECTION_EXPORTS
	OutputDebugStringW(buf);
#else
	wprintf(L"%ls", buf);
#endif
}

bool ReloadBackgroundIfNeeded(bool forceInvalidate)
{
	std::wstring desiredPath;
	FileStamp desiredStamp;
	ScaleMode desiredMode = ScaleMode::kCover;
	PrivacyFeaturesConfig desiredPrivacy;
	ResolveDesiredConfig(desiredPath, desiredStamp, desiredMode, desiredPrivacy);

	g_privacy_cfg = desiredPrivacy;

	bool changed = false;
	if (desiredMode != g_scale_mode)
	{
		g_scale_mode = desiredMode;
		changed = true;
	}

	const bool wantExternal = !desiredPath.empty() && desiredStamp.exists;
	const bool hasBitmap = (g_bitmapLoader.GetBitmap() != nullptr);

	if (wantExternal)
	{
		if (!hasBitmap || g_loaded_from_memory || desiredPath != g_loaded_image_path || desiredStamp != g_loaded_image_stamp)
		{
			auto res = g_bitmapLoader.CreateDIBFromFile(desiredPath);
			if (res == EBitmapLoader::kOk)
			{
				g_loaded_image_path = desiredPath;
				g_loaded_image_stamp = desiredStamp;
				g_loaded_from_memory = false;
				changed = true;
			}
			else
			{
				ShowBitmapLoaderErrorMsg(L"CreateDIBFromFile", res, g_bitmapLoader.GetLastErrMsg());
				if (!g_bitmapLoader.GetBitmap() && g_imgLen > 0)
				{
					auto memRes = g_bitmapLoader.CreateDIBFromMemory(g_img, static_cast<unsigned int>(g_imgLen));
					if (memRes == EBitmapLoader::kOk)
					{
						g_loaded_image_path.clear();
						g_loaded_image_stamp = FileStamp{};
						g_loaded_from_memory = true;
						changed = true;
					}
				}
			}
		}
	}
	else
	{
		if (!hasBitmap || !g_loaded_from_memory)
		{
			if (g_imgLen > 0)
			{
				auto memRes = g_bitmapLoader.CreateDIBFromMemory(g_img, static_cast<unsigned int>(g_imgLen));
				if (memRes == EBitmapLoader::kOk)
				{
					g_loaded_image_path.clear();
					g_loaded_image_stamp = FileStamp{};
					g_loaded_from_memory = true;
					changed = true;
				}
				else
				{
					ShowBitmapLoaderErrorMsg(L"CreateDIBFromMemory", memRes, g_bitmapLoader.GetLastErrMsg());
				}
			}
		}
	}

	if (changed || forceInvalidate)
	{
		for (auto hwnd : g_hwnds)
		{
			InvalidateRect(hwnd, nullptr, FALSE);
		}
	}

	return g_bitmapLoader.GetBitmap() != nullptr;
}

LRESULT CALLBACK TrashParentWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_CREATE:
		break;

	case WM_ERASEBKGND:
		return 1;

	case WM_DESTROY:
		if (!g_refreshing_windows && !g_shutting_down_windows)
		{
			if (FALSE != IsWindowVisible(hwnd))
			{
				g_show_windows_after_refresh = true;
			}
			if (RemovePrivacyWindow(hwnd))
			{
				SchedulePrivacyWindowRefresh();
			}
		}
		break;

	case WM_DISPLAYCHANGE:
	case WM_SETTINGCHANGE:
		SchedulePrivacyWindowRefresh();
		break;

	case WM_RUSTDESK_REFRESH_WINDOWS:
	case WM_RUSTDESK_SHOW_WINDOWS:
	case WM_RUSTDESK_HIDE_WINDOWS:
		(void)HandlePrivacyThreadMessage(message);
		break;

	case WM_WINDOWPOSCHANGING:
		return 0;

	case WM_CLOSE:
		{
			g_privacyGuard.Shutdown();
			HANDLE myself = OpenProcess(PROCESS_ALL_ACCESS, FALSE, GetCurrentProcessId());
			if (myself)
			{
				TerminateProcess(myself, 0);
				CloseHandle(myself);
			}
		}
		return TRUE;

	case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc = BeginPaint(hwnd, &ps);
			if (hdc)
			{
				OnPaintGdiPlus(hwnd, hdc);
				EndPaint(hwnd, &ps);
			}
		}
		break;

	default:
		break;
	}

	return DefWindowProcW(hwnd, message, wParam, lParam);
}

HWND CreateWin(HMODULE hModule, UINT zbid, const wchar_t* title, const wchar_t* classname, const RECT& monitorRect)
{
	HINSTANCE hInstance = hModule;
	WNDCLASSEXW wndParentClass = {};

	wndParentClass.cbSize = sizeof(WNDCLASSEXW);
	wndParentClass.lpfnWndProc = TrashParentWndProc;
	wndParentClass.hInstance = hInstance;
	wndParentClass.style = CS_HREDRAW | CS_VREDRAW;
	wndParentClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wndParentClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
	wndParentClass.lpszClassName = classname;

	auto class_atom = g_privacy_window_atom;
	if (class_atom == 0)
	{
		class_atom = RegisterClassExW(&wndParentClass);
		if (class_atom == 0)
		{
			ShowErrorMsg(L"RegisterClassEx");
			return nullptr;
		}
		g_privacy_window_atom = class_atom;
	}

	const auto hpath = GetModuleHandleW(L"user32.dll");
	if (hpath == nullptr)
	{
		ShowErrorMsg(L"GetModuleHandle user32.dll");
		return nullptr;
	}

	const auto pCreateWindowInBand = reinterpret_cast<CreateWindowInBandFunc>(
		reinterpret_cast<void*>(GetProcAddress(hpath, "CreateWindowInBand")));
	if (!pCreateWindowInBand)
	{
		ShowErrorMsg(L"GetProcAddress CreateWindowInBand");
		return nullptr;
	}

	HWND hwnd = pCreateWindowInBand(
		WS_EX_TOPMOST | WS_EX_NOACTIVATE,
		class_atom,
		nullptr,
		0x80000000,
		0, 0, 0, 0,
		nullptr,
		nullptr,
		wndParentClass.hInstance,
		reinterpret_cast<LPVOID>(static_cast<ULONG_PTR>(class_atom)),
		zbid);
	if (!hwnd)
	{
		ShowErrorMsg(L"CreateWindowInBand");
		return nullptr;
	}

	if (FALSE == SetWindowTextW(hwnd, title))
	{
		return FailCreatedWindow(hwnd, L"SetWindowText");
	}

	if (0 == SetWindowPos(
		hwnd,
		nullptr,
		monitorRect.left,
		monitorRect.top,
		monitorRect.right - monitorRect.left,
		monitorRect.bottom - monitorRect.top,
		SWP_NOZORDER | SWP_NOACTIVATE))
	{
		return FailCreatedWindow(hwnd, L"SetWindowPos");
	}

	auto setLongRes = SetWindowLongW(
		hwnd,
		GWL_EXSTYLE,
		GetWindowLongW(hwnd, GWL_EXSTYLE) | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE);
	if (0 == setLongRes)
	{
		return FailCreatedWindow(hwnd, L"SetWindowLong");
	}

	if (FALSE == SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA))
	{
		return FailCreatedWindow(hwnd, L"SetLayeredWindowAttributes");
	}

	if (FAILED(SetDwmBoolWindowAttribute(hwnd, DWMWA_LOCAL_EXCLUDED_FROM_PEEK, TRUE)))
	{
		return FailCreatedWindow(hwnd, L"SetDwmBoolWindowAttribute DWMWA_EXCLUDED_FROM_PEEK");
	}

	if (IsWindowsVersionOrGreater(10, 0, 19041, 0, 0) == TRUE)
	{
		(void)SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE);
	}

	if (FALSE == UpdateWindow(hwnd))
	{
		return FailCreatedWindow(hwnd, L"UpdateWindow");
	}

	return hwnd;
}

HRESULT SetDwmBoolWindowAttribute(HWND hwnd, DWORD attribute, BOOL enabled)
{
	HRESULT result;
	bool loadedDwmapi = false;
	HMODULE hMod = GetModuleHandleW(L"dwmapi.dll");
	if (!hMod)
	{
		hMod = LoadLibraryW(L"dwmapi.dll");
		loadedDwmapi = hMod != nullptr;
	}
	if (hMod)
	{
		auto pDwmSetWindowAttribute = reinterpret_cast<DwmSetWindowAttributeFunc>(
			reinterpret_cast<void*>(GetProcAddress(hMod, "DwmSetWindowAttribute")));
		if (pDwmSetWindowAttribute)
		{
			result = pDwmSetWindowAttribute(hwnd, attribute, &enabled, sizeof(enabled));
			if (FAILED(result))
			{
				SetLastError(HRESULT_CODE(result));
			}
		}
		else
		{
			result = HRESULT_FROM_WIN32(GetLastError());
		}
		if (loadedDwmapi)
		{
			FreeLibrary(hMod);
		}
	}
	else
	{
		result = HRESULT_FROM_WIN32(GetLastError());
	}
	return result;
}

void DebugLogLastError(const wchar_t* caption)
{
	DWORD code = GetLastError();
	wchar_t msg[512] = { 0 };
	_snwprintf(msg, (sizeof(msg) / sizeof(msg[0])) - 1, L"%ls, code 0x%lx\n", caption, code);
	OutputDebugStringW(msg);
}

BOOL CALLBACK EnumMonitorRectProc(HMONITOR hmon, HDC, LPRECT, LPARAM lParam)
{
	auto rects = reinterpret_cast<std::vector<RECT>*>(lParam);
	MONITORINFO mi = {};
	mi.cbSize = sizeof(mi);
	if (0 == GetMonitorInfoW(hmon, &mi))
	{
		DebugLogLastError(L"GetMonitorInfo");
		return FALSE;
	}
	rects->push_back(mi.rcMonitor);
	return TRUE;
}

bool GetMonitorRects(std::vector<RECT>& rects)
{
	rects.clear();
	return FALSE != EnumDisplayMonitors(nullptr, nullptr, EnumMonitorRectProc, reinterpret_cast<LPARAM>(&rects));
}

DWORD GetPrivacyWindowThreadId()
{
	return static_cast<DWORD>(InterlockedCompareExchange(&g_window_thread_id, 0, 0));
}

bool PostPrivacyThreadMessage(UINT message, bool reportError)
{
	const auto threadId = GetPrivacyWindowThreadId();
	if (threadId == 0)
	{
		return false;
	}
	if (FALSE == PostThreadMessageW(threadId, message, 0, 0))
	{
		if (reportError)
		{
			ShowErrorMsg(L"PostThreadMessage");
		}
		return false;
	}
	return true;
}

void SchedulePrivacyWindowRefresh()
{
	if (g_refresh_pending)
	{
		return;
	}
	g_refresh_pending = true;
	if (!PostPrivacyThreadMessage(WM_RUSTDESK_REFRESH_WINDOWS, true))
	{
		g_refresh_pending = false;
	}
}

bool RemovePrivacyWindow(HWND hwnd)
{
	const auto it = std::find(g_hwnds.begin(), g_hwnds.end(), hwnd);
	if (it == g_hwnds.end())
	{
		return false;
	}
	g_hwnds.erase(it);
	return true;
}

bool IsAnyPrivacyWindowVisible()
{
	for (auto hwnd : g_hwnds)
	{
		if (FALSE != IsWindowVisible(hwnd))
		{
			return true;
		}
	}
	return false;
}

void SetPrivacyWindowsVisible(bool visible)
{
	g_privacy_windows_visible = visible;
	if (!visible)
	{
		g_show_windows_after_refresh = false;
	}
	for (auto hwnd : g_hwnds)
	{
		ShowWindow(hwnd, visible ? SW_SHOW : SW_HIDE);
	}
}

bool ResizePrivacyWindow(HWND hwnd, const RECT& monitorRect)
{
	if (0 == SetWindowPos(
		hwnd,
		nullptr,
		monitorRect.left,
		monitorRect.top,
		monitorRect.right - monitorRect.left,
		monitorRect.bottom - monitorRect.top,
		SWP_NOZORDER | SWP_NOACTIVATE))
	{
		ShowErrorMsg(L"SetWindowPos");
		return false;
	}
	InvalidateRect(hwnd, nullptr, FALSE);
	return true;
}

bool DestroyPrivacyWindowsFrom(size_t begin)
{
	g_refreshing_windows = true;
	bool ok = true;
	std::vector<HWND> remaining(g_hwnds.begin(), g_hwnds.begin() + begin);
	for (size_t i = begin; i < g_hwnds.size(); ++i)
	{
		const auto hwnd = g_hwnds[i];
		if (FALSE == DestroyWindow(hwnd))
		{
			ShowErrorMsg(L"DestroyWindow");
			ok = false;
			if (FALSE != IsWindow(hwnd))
			{
				remaining.push_back(hwnd);
			}
		}
	}
	g_refreshing_windows = false;
	g_hwnds.swap(remaining);
	return ok;
}

HWND FailCreatedWindow(HWND hwnd, const wchar_t* caption)
{
	ShowErrorMsg(caption);
	if (hwnd)
	{
		const auto wasRefreshing = g_refreshing_windows;
		g_refreshing_windows = true;
		DestroyWindow(hwnd);
		g_refreshing_windows = wasRefreshing;
	}
	return nullptr;
}

bool CreatePrivacyWindows(HMODULE hModule, UINT zbid, bool showWindows)
{
	std::vector<RECT> monitorRects;
	if (!GetMonitorRects(monitorRects))
	{
		ShowErrorMsg(L"EnumDisplayMonitors");
		return false;
	}
	if (monitorRects.empty())
	{
		return false;
	}

	const auto createdBegin = g_hwnds.size();
	for (const auto& monitorRect : monitorRects)
	{
		auto hwnd = CreateWin(hModule, zbid, WindowTitle, ClassName, monitorRect);
		if (!hwnd)
		{
			(void)DestroyPrivacyWindowsFrom(createdBegin);
			return false;
		}
		if (showWindows)
		{
			ShowWindow(hwnd, SW_SHOW);
		}
		g_hwnds.push_back(hwnd);
	}
	return true;
}

bool RefreshPrivacyWindows(HMODULE hModule, UINT zbid)
{
	if (g_shutting_down_windows)
	{
		return true;
	}

	std::vector<RECT> monitorRects;
	if (!GetMonitorRects(monitorRects))
	{
		ShowErrorMsg(L"EnumDisplayMonitors");
		return false;
	}
	if (monitorRects.empty())
	{
		return false;
	}

	const bool showWindows = g_show_windows_after_refresh || g_privacy_windows_visible || IsAnyPrivacyWindowVisible();
	const auto createdBegin = g_hwnds.size();
	for (size_t i = 0; i < monitorRects.size(); ++i)
	{
		if (i < g_hwnds.size())
		{
			if (!ResizePrivacyWindow(g_hwnds[i], monitorRects[i]))
			{
				return false;
			}
			continue;
		}

		auto hwnd = CreateWin(hModule, zbid, WindowTitle, ClassName, monitorRects[i]);
		if (!hwnd)
		{
			(void)DestroyPrivacyWindowsFrom(createdBegin);
			return false;
		}
		if (showWindows)
		{
			ShowWindow(hwnd, SW_SHOW);
		}
		g_hwnds.push_back(hwnd);
	}

	if (g_hwnds.size() > monitorRects.size())
	{
		const bool ok = DestroyPrivacyWindowsFrom(monitorRects.size());
		if (ok)
		{
			g_show_windows_after_refresh = false;
		}
		return ok;
	}
	g_show_windows_after_refresh = false;
	return true;
}

bool HandlePrivacyThreadMessage(UINT message)
{
	switch (message)
	{
	case WM_RUSTDESK_REFRESH_WINDOWS:
		g_refresh_pending = false;
		(void)RefreshPrivacyWindows(g_module, g_zbid);
		return true;
	case WM_RUSTDESK_SHOW_WINDOWS:
		(void)ReloadBackgroundIfNeeded(false);
		SetPrivacyWindowsVisible(true);
		g_privacyGuard.ApplyOnShow(g_privacy_cfg);
		return true;
	case WM_RUSTDESK_HIDE_WINDOWS:
		g_privacyGuard.RestoreOnHide();
		SetPrivacyWindowsVisible(false);
		return true;
	case WM_RUSTDESK_REASSERT_MUTE:
		g_privacyGuard.OnReassertMuteMessage();
		return true;
	case WM_RUSTDESK_SHUTDOWN_WINDOWS:
		g_shutting_down_windows = true;
		g_privacyGuard.Shutdown();
		(void)DestroyPrivacyWindowsFrom(0);
		PostQuitMessage(0);
		return true;
	default:
		return false;
	}
}

DWORD FinishPrivacyThread(DWORD result)
{
	g_privacyGuard.Shutdown();
	InterlockedExchange(&g_window_thread_id, 0);
	return result;
}

DWORD WINAPI UwU(LPVOID lpParam)
{
	g_module = reinterpret_cast<HMODULE>(lpParam);

	MSG msg;
	PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
	InterlockedExchange(&g_window_thread_id, static_cast<LONG>(GetCurrentThreadId()));

	auto initRes = g_bitmapLoader.Initialize(true);
	if (EBitmapLoader::kOk != initRes)
	{
		ShowBitmapLoaderErrorMsg(L"Initialize", initRes, g_bitmapLoader.GetLastErrMsg());
		return FinishPrivacyThread(0);
	}

	g_privacyGuard.Initialize(g_module, GetCurrentThreadId(), WM_RUSTDESK_REASSERT_MUTE);

	(void)ReloadBackgroundIfNeeded(false);

#ifdef WINDOWINJECTION_EXPORTS
	g_zbid = ZBID_ABOVELOCK_UX;
#else
	g_zbid = ZBID_DESKTOP;
#endif

	if (!CreatePrivacyWindows(g_module, g_zbid, false))
	{
		return FinishPrivacyThread(0);
	}

#ifndef WINDOWINJECTION_EXPORTS
	for (auto hwnd : g_hwnds)
	{
		ShowWindow(hwnd, SW_SHOW);
	}
#endif

	while (GetMessageW(&msg, nullptr, 0, 0))
	{
		if (HandlePrivacyThreadMessage(msg.message))
		{
			continue;
		}
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}

	return FinishPrivacyThread(0);
}

VOID OnPaintGdiPlus(HWND hwnd, HDC hdc)
{
	if (!hdc) return;

	RECT rcClient = {};
	if (FALSE == GetClientRect(hwnd, &rcClient)) return;

	const auto client_w = static_cast<Gdiplus::REAL>(rcClient.right - rcClient.left);
	const auto client_h = static_cast<Gdiplus::REAL>(rcClient.bottom - rcClient.top);
	if (client_w <= 0.0f || client_h <= 0.0f) return;

	Gdiplus::Graphics graphics(hdc);
	auto bitmap = g_bitmapLoader.GetBitmap();
	if (!bitmap)
	{
		graphics.Clear(Gdiplus::Color(255, 0, 0, 0));
		return;
	}

	const auto bmp_w = static_cast<Gdiplus::REAL>(bitmap->GetWidth());
	const auto bmp_h = static_cast<Gdiplus::REAL>(bitmap->GetHeight());
	if (bmp_w <= 0.0f || bmp_h <= 0.0f)
	{
		graphics.Clear(Gdiplus::Color(255, 0, 0, 0));
		return;
	}

	graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
	graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
	graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);

	Gdiplus::ImageAttributes imgAttrs;
	imgAttrs.SetWrapMode(Gdiplus::WrapModeTileFlipXY);

	Gdiplus::RectF dest;
	if (g_scale_mode == ScaleMode::kStretch)
	{
		dest = Gdiplus::RectF(0.0f, 0.0f, client_w, client_h);
	}
	else if (g_scale_mode == ScaleMode::kContain)
	{
		graphics.Clear(Gdiplus::Color(255, 0, 0, 0));
		const auto scale_w = client_w / bmp_w;
		const auto scale_h = client_h / bmp_h;
		const auto scale = (scale_w < scale_h) ? scale_w : scale_h;
		const auto dest_w = bmp_w * scale;
		const auto dest_h = bmp_h * scale;
		dest = Gdiplus::RectF((client_w - dest_w) / 2.0f, (client_h - dest_h) / 2.0f, dest_w, dest_h);
	}
	else
	{
		const auto scale_w = client_w / bmp_w;
		const auto scale_h = client_h / bmp_h;
		const auto scale = (scale_w > scale_h) ? scale_w : scale_h;
		const auto dest_w = bmp_w * scale;
		const auto dest_h = bmp_h * scale;
		dest = Gdiplus::RectF((client_w - dest_w) / 2.0f, (client_h - dest_h) / 2.0f, dest_w, dest_h);
	}

	graphics.DrawImage(
		bitmap,
		dest,
		0.0f, 0.0f, bmp_w, bmp_h,
		Gdiplus::UnitPixel,
		&imgAttrs);
}

#ifdef WINDOWINJECTION_EXPORTS

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ulReasonForCall, LPVOID lpReserved)
{
	switch (ulReasonForCall)
	{
	case DLL_PROCESS_ATTACH:
		{
			if (FALSE == DisableThreadLibraryCalls(hModule))
			{
				DebugLogLastError(L"DisableThreadLibraryCalls");
			}

			// When loaded by rundll32.exe to execute PrivacyWatchdogW, do NOT create privacy windows.
			if (!IsRunningUnderRundll32())
			{
				HANDLE thread = CreateThread(nullptr, 0, UwU, hModule, 0, nullptr);
				if (thread)
				{
					CloseHandle(thread);
				}
				else
				{
					DebugLogLastError(L"CreateThread");
				}
			}
		}
		break;
	case DLL_THREAD_ATTACH:
	case DLL_THREAD_DETACH:
		break;
	case DLL_PROCESS_DETACH:
		if (lpReserved == nullptr)
		{
			(void)PostPrivacyThreadMessage(WM_RUSTDESK_SHUTDOWN_WINDOWS, false);
		}
		break;
	default:
		break;
	}

	return TRUE;
}

#else

int main(int, char**)
{
	HMODULE hInstance = GetModuleHandleW(nullptr);
	if (!hInstance)
	{
		printf("Failed to GetModuleHandle, 0x%lx\n", GetLastError());
		return 1;
	}
	return static_cast<int>(UwU(hInstance));
}

#endif

BOOL IsWindowsVersionOrGreater(
	DWORD os_major,
	DWORD os_minor,
	DWORD build_number,
	WORD service_pack_major,
	WORD service_pack_minor)
{
	OSVERSIONINFOEXW osvi;
	DWORDLONG condition_mask = 0;
	int op = VER_GREATER_EQUAL;

	ZeroMemory(&osvi, sizeof(OSVERSIONINFOEXW));
	osvi.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXW);
	osvi.dwMajorVersion = os_major;
	osvi.dwMinorVersion = os_minor;
	osvi.dwBuildNumber = build_number;
	osvi.wServicePackMajor = service_pack_major;
	osvi.wServicePackMinor = service_pack_minor;

	VER_SET_CONDITION(condition_mask, VER_MAJORVERSION, op);
	VER_SET_CONDITION(condition_mask, VER_MINORVERSION, op);
	VER_SET_CONDITION(condition_mask, VER_SERVICEPACKMAJOR, op);
	VER_SET_CONDITION(condition_mask, VER_SERVICEPACKMINOR, op);

	return VerifyVersionInfoW(
		&osvi,
		VER_MAJORVERSION | VER_MINORVERSION |
		VER_SERVICEPACKMAJOR | VER_SERVICEPACKMINOR,
		condition_mask);
}
