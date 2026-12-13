#include "savedata.h"
#include "platform.h"
#include <filesystem>
#include <fstream>
#include "loguru.hpp"

using namespace PhalanxTray;

bool SaveHandler::CreateAndLoadSave()
{
	const std::filesystem::path path = Platform::GetSavePath();

	if (!std::filesystem::exists(path))
	{
		LOG_F(INFO, "Creating new save file at location '%s'", path.generic_string().c_str());
		return SaveCurrentData();
	}

	LOG_F(INFO, "Attempting to read save file from '%s'", path.generic_string().c_str());
	std::ifstream saveFileHandle(path, std::ios::in | std::ios::binary);

	SaveData loaded;
	if (!saveFileHandle.read(reinterpret_cast<char*>(&loaded), sizeof(loaded)) ||
	    loaded.version != SaveDataVersion)
	{
		LOG_F(WARNING, "Save file is missing or from an incompatible version; using defaults");
		return SaveCurrentData();
	}

	currentSaveData = loaded;
	return true;
}

bool SaveHandler::SaveCurrentData()
{
	LOG_F(INFO, "Saving data at location '%s'", Platform::GetSavePath().generic_string().c_str());
	std::ofstream saveFileHandle(Platform::GetSavePath(), std::ios::out | std::ios::binary);
	saveFileHandle.write(reinterpret_cast<const char*>(&currentSaveData), sizeof(currentSaveData));

	return true;
}
