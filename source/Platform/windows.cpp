#include "platform.h"
#include <filesystem>
#include <string>
#include <cstdint>
#include <windows.h>
#include <ShlObj_core.h>

using namespace PhalanxTray;

namespace
{
	constexpr const char* RunKey = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
	constexpr const char* RunValue = "PhalanxTray";
}

std::filesystem::path Platform::GetSavePath()
{
    TCHAR szPath[MAX_PATH];
    SHGetFolderPath(NULL, CSIDL_APPDATA, NULL, 0, szPath);
	std::filesystem::path result = szPath;
	result /= "PhalanxTray.sav";
	return result;
}

std::filesystem::path Platform::GetLogPath()
{
    TCHAR szPath[MAX_PATH];
    SHGetFolderPath(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, szPath);
	std::filesystem::path result = szPath;
	result /= "PhalanxTray.log";
	return result;
}

std::string Platform::GetTrayIcon()
{
	// Windows uses the .ico file, so the PNG path is unused here.
	return "icon.png";
}

bool Platform::IsAutostartEnabled()
{
	HKEY key;
	if (RegOpenKeyExA(HKEY_CURRENT_USER, RunKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
		return false;

	char value[MAX_PATH] = {};
	DWORD size = sizeof(value);
	const LONG result = RegQueryValueExA(key, RunValue, nullptr, nullptr, reinterpret_cast<LPBYTE>(value), &size);
	RegCloseKey(key);
	return result == ERROR_SUCCESS;
}

void Platform::SetAutostart(bool enabled)
{
	HKEY key;
	if (RegOpenKeyExA(HKEY_CURRENT_USER, RunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
		return;

	if (enabled)
	{
		char exe[MAX_PATH] = {};
		GetModuleFileNameA(nullptr, exe, MAX_PATH);
		const std::string value = "\"" + std::string(exe) + "\"";
		RegSetValueExA(key, RunValue, 0, REG_SZ,
			reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>(value.size() + 1));
	}
	else
	{
		RegDeleteValueA(key, RunValue);
	}

	RegCloseKey(key);
}

int Platform::GetCpuUsagePercent()
{
	// Measured as a delta against the previous call. GetSystemTimes reports
	// kernel time inclusive of idle, so busy time is (kernel - idle) + user.
	static uint64_t prevIdle = 0;
	static uint64_t prevTotal = 0;
	static bool havePrev = false;

	FILETIME idleTime, kernelTime, userTime;
	if (!GetSystemTimes(&idleTime, &kernelTime, &userTime))
		return -1;

	const auto toU64 = [](const FILETIME& ft)
	{
		ULARGE_INTEGER value;
		value.LowPart = ft.dwLowDateTime;
		value.HighPart = ft.dwHighDateTime;
		return static_cast<uint64_t>(value.QuadPart);
	};

	const uint64_t idle = toU64(idleTime);
	const uint64_t total = toU64(kernelTime) + toU64(userTime);

	if (!havePrev || total <= prevTotal)
	{
		prevIdle = idle;
		prevTotal = total;
		havePrev = true;
		return 0;
	}

	const uint64_t dTotal = total - prevTotal;
	const uint64_t dIdle = idle - prevIdle;
	prevIdle = idle;
	prevTotal = total;

	const int usage = static_cast<int>(100 * (dTotal - dIdle) / dTotal);
	return usage < 0 ? 0 : (usage > 100 ? 100 : usage);
}

int Platform::GetRamUsagePercent()
{
	MEMORYSTATUSEX status;
	status.dwLength = sizeof(status);
	if (!GlobalMemoryStatusEx(&status))
		return -1;

	return static_cast<int>(status.dwMemoryLoad);
}

int Platform::GetGpuCount()
{
	// Windows has no portable GPU busy counter; it would need the PDH GPU
	// Engine counters or a vendor API.
	return 0;
}

int Platform::GetGpuUsagePercent(int index)
{
	(void)index;
	return -1;
}

std::string Platform::GetGpuName(int index)
{
	(void)index;
	return {};
}
