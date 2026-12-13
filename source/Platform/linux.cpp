#include "platform.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include "loguru.hpp"

using namespace PhalanxTray;

namespace
{
	constexpr const char* AppId = "io.github.ddebruijne.PhalanxTray";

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

	// Deliberately $HOME/.config, not $XDG_CONFIG_HOME: under Flatpak the host's
	// autostart directory is exposed there via --filesystem=xdg-config/autostart,
	// while XDG_CONFIG_HOME points inside the sandbox.
	std::filesystem::path AutostartPath()
	{
		std::filesystem::path base;
		if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
			base = std::filesystem::path(home) / ".config";
		else
			base = std::filesystem::current_path();

		return base / "autostart" / (std::string(AppId) + ".desktop");
	}

	std::string AutostartExec()
	{
		// Inside the sandbox the app's own path is not valid on the host, so
		// autostart goes through flatpak run.
		if (std::filesystem::exists("/.flatpak-info"))
			return std::string("flatpak run ") + AppId;

		std::error_code ec;
		const std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
		if (!ec)
			return "\"" + exe.string() + "\"";

		return "PhalanxTray";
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
		return AppId;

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

bool Platform::IsAutostartEnabled()
{
	std::error_code ec;
	return std::filesystem::exists(AutostartPath(), ec);
}

void Platform::SetAutostart(bool enabled)
{
	const std::filesystem::path path = AutostartPath();
	std::error_code ec;

	if (!enabled)
	{
		std::filesystem::remove(path, ec);
		return;
	}

	std::filesystem::create_directories(path.parent_path(), ec);

	std::ofstream out(path, std::ios::trunc);
	if (!out)
	{
		LOG_F(ERROR, "Could not write autostart file '%s'", path.generic_string().c_str());
		return;
	}

	out << "[Desktop Entry]\n"
	    << "Type=Application\n"
	    << "Name=PhalanxTray\n"
	    << "Comment=Drive Phalanx VFD and Nixie clock hardware over serial\n"
	    << "Exec=" << AutostartExec() << "\n"
	    << "Icon=" << AppId << "\n"
	    << "Terminal=false\n"
	    << "X-GNOME-Autostart-enabled=true\n";
}
