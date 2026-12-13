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
