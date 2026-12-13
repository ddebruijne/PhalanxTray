#include "platform.h"
#include <filesystem>
#include <string>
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
