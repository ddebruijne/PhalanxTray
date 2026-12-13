#ifndef PLATFORM_H
#define PLATFORM_H

#include "defines.h"
#include <filesystem>

namespace PhalanxTray 
{
	class Platform
	{
	public:
		static std::filesystem::path GetSavePath();
		static std::filesystem::path GetLogPath();
		// Icon for the tray: an absolute path natively, or a theme icon name
		// when running under Flatpak (where the host cannot read sandbox paths).
		static std::string GetTrayIcon();

		// Start automatically on login.
		static bool IsAutostartEnabled();
		static void SetAutostart(bool enabled);
	};
};

#endif // PLATFORM_H