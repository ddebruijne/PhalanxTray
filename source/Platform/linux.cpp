#include "platform.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>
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

namespace
{
	// Each amdgpu card exposes gpu_busy_percent; collect the card directories in
	// card order so "GPU 0" is card0.
	std::vector<std::pair<int, std::string>> GpuCards()
	{
		std::vector<std::pair<int, std::string>> gpus;
		std::error_code ec;

		for (const auto& entry : std::filesystem::directory_iterator("/sys/class/drm", ec))
		{
			const std::string name = entry.path().filename().string();
			if (name.rfind("card", 0) != 0 || name.find('-') != std::string::npos)
				continue;

			const int index = std::atoi(name.c_str() + 4);
			const std::string dir = entry.path().string();
			if (std::filesystem::exists(dir + "/device/gpu_busy_percent", ec))
				gpus.push_back({ index, dir });
		}

		std::sort(gpus.begin(), gpus.end());
		return gpus;
	}

	// Device name for a PCI id from the system's pci.ids database. The file
	// lives in different places per distro; the Flatpak runtime ships one too.
	std::string PciDeviceName(const std::string& vendorId, const std::string& deviceId)
	{
		static const char* const paths[] = {
			"/usr/share/hwdata/pci.ids",
			"/usr/share/misc/pci.ids",
			"/usr/share/pci.ids",
		};

		for (const char* path : paths)
		{
			std::ifstream ids(path);
			if (!ids)
				continue;

			bool inVendor = false;
			std::string line;
			while (std::getline(ids, line))
			{
				if (line.empty() || line[0] == '#')
					continue;

				if (line[0] != '\t')
				{
					// Vendor line: "1002  Advanced Micro Devices, Inc. ..."
					inVendor = line.rfind(vendorId, 0) == 0;
					continue;
				}

				// Device line: "\t747e  Navi 32 [Radeon RX 7700 XT / 7800 XT]".
				// Subsystem lines have a second tab and are skipped.
				if (inVendor && line.size() > 5 && line.compare(1, 4, deviceId) == 0)
				{
					size_t pos = 5;
					while (pos < line.size() && line[pos] == ' ')
						pos++;
					return line.substr(pos);
				}
			}
		}

		return {};
	}

	// Prefer the marketing name in brackets, e.g. "Navi 32 [Radeon RX 7700 XT /
	// 7800 XT]" -> "Radeon RX 7700 XT / 7800 XT".
	std::string FriendlyGpuName(const std::string& full)
	{
		const size_t open = full.find('[');
		const size_t close = full.rfind(']');
		if (open != std::string::npos && close != std::string::npos && close > open + 1)
			return full.substr(open + 1, close - open - 1);

		return full;
	}

	std::string Lower(std::string value)
	{
		std::transform(value.begin(), value.end(), value.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return value;
	}
}

int Platform::GetRamUsagePercent()
{
	std::ifstream meminfo("/proc/meminfo");
	if (!meminfo)
		return -1;

	long total = 0;
	long available = -1;
	std::string line;
	while (std::getline(meminfo, line))
	{
		if (line.rfind("MemTotal:", 0) == 0)
			total = std::atol(line.c_str() + 9);
		else if (line.rfind("MemAvailable:", 0) == 0)
		{
			available = std::atol(line.c_str() + 13);
			break;
		}
	}

	if (total <= 0 || available < 0)
		return -1;

	int used = static_cast<int>(100 - (100 * available / total));
	if (used < 0) used = 0;
	if (used > 100) used = 100;
	return used;
}

int Platform::GetGpuCount()
{
	return static_cast<int>(GpuCards().size());
}

int Platform::GetGpuUsagePercent(int index)
{
	const std::vector<std::pair<int, std::string>> gpus = GpuCards();
	if (index < 0 || index >= static_cast<int>(gpus.size()))
		return -1;

	std::ifstream busy(gpus[index].second + "/device/gpu_busy_percent");
	int value = -1;
	if (!(busy >> value))
		return -1;

	if (value < 0) value = 0;
	if (value > 100) value = 100;
	return value;
}

std::string Platform::GetGpuName(int index)
{
	const std::vector<std::pair<int, std::string>> gpus = GpuCards();
	if (index < 0 || index >= static_cast<int>(gpus.size()))
		return {};

	// The card's PCI id, from a uevent line "PCI_ID=1002:747E".
	std::ifstream uevent(gpus[index].second + "/device/uevent");
	std::string line;
	while (std::getline(uevent, line))
	{
		if (line.rfind("PCI_ID=", 0) != 0)
			continue;

		const std::string id = Lower(line.substr(7));
		const size_t colon = id.find(':');
		if (colon == std::string::npos)
			return {};

		return FriendlyGpuName(PciDeviceName(id.substr(0, colon), id.substr(colon + 1)));
	}

	return {};
}
