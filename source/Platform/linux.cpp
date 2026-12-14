#include "platform.h"
#include <cstdlib>
#include <cstdint>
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

int Platform::GetCpuUsagePercent()
{
	// Measured as a delta against the previous call, so the value reflects the
	// load since then rather than the average since boot.
	static uint64_t prevIdle = 0;
	static uint64_t prevTotal = 0;
	static bool havePrev = false;

	std::ifstream stat("/proc/stat");
	if (!stat)
		return -1;

	std::string label;
	uint64_t user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
	stat >> label >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal;
	if (label != "cpu")
		return -1;

	const uint64_t idleAll = idle + iowait;
	const uint64_t total = user + nice + system + idle + iowait + irq + softirq + steal;

	if (!havePrev || total <= prevTotal)
	{
		prevIdle = idleAll;
		prevTotal = total;
		havePrev = true;
		return 0;
	}

	const uint64_t dTotal = total - prevTotal;
	const uint64_t dIdle = idleAll - prevIdle;
	prevIdle = idleAll;
	prevTotal = total;

	const int usage = static_cast<int>(100 * (dTotal - dIdle) / dTotal);
	return usage < 0 ? 0 : (usage > 100 ? 100 : usage);
}
