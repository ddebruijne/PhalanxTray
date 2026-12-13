#include "platform.h"
#include <cstdlib>
#include <filesystem>

using namespace PhalanxTray;

namespace
{
	// Resolve the per-user config directory (~/.config/PhalanxTray, or
	// $XDG_CONFIG_HOME/PhalanxTray when set) and make sure it exists. The old
	// implementation returned a literal "~/.config/..." path that std::fstream
	// never expands, so the save file was silently never written.
	std::filesystem::path ConfigDir()
	{
		std::filesystem::path base;

		if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg != nullptr && *xdg != '\0')
			base = xdg;
		else if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
			base = std::filesystem::path(home) / ".config";
		else
			base = std::filesystem::current_path();

		base /= "PhalanxTray";

		std::error_code ec;
		std::filesystem::create_directories(base, ec);
		return base;
	}
}

std::filesystem::path Platform::GetSavePath()
{
	return ConfigDir() / "PhalanxTray.sav";
}

std::filesystem::path Platform::GetLogPath()
{
	return ConfigDir() / "PhalanxTray.log";
}

std::string Platform::GetTrayIcon()
{
	// Under Flatpak the tray host cannot read paths inside the sandbox, so the
	// icon is exported to the theme and referenced by name. Natively we hand
	// the host an absolute path it can read.
	if (std::filesystem::exists("/.flatpak-info"))
		return "io.github.ddebruijne.PhalanxTray";

	std::error_code ec;
	const std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
	if (!ec)
	{
		const std::filesystem::path local = exe.parent_path() / "icon.png";
		if (std::filesystem::exists(local, ec))
			return local.string();
	}

#ifdef PHALANXTRAY_ICON_PATH
	if (std::filesystem::exists(PHALANXTRAY_ICON_PATH))
		return PHALANXTRAY_ICON_PATH;
#endif

	return "icon.png";
}
