#include "savedata.h"
#include "platform.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include "loguru.hpp"

using namespace PhalanxTray;

namespace
{
	// Version 1 layout, kept so an upgrade keeps the serial port and model.
	struct SaveDataV1
	{
		uint32_t version;
		char serialport[100];
		EModel model;
		SaveData_TimeSettings timeSettings;
	};

	// Version 2 layout, before gpuIndex was added.
	struct SaveDataV2
	{
		uint32_t version;
		char serialport[100];
		EModel model;
		SaveData_TimeSettings timeSettings;
		SaveData_NotificationSettings notificationSettings;
	};
}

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
	std::vector<char> buffer((std::istreambuf_iterator<char>(saveFileHandle)), std::istreambuf_iterator<char>());

	if (buffer.size() < sizeof(uint32_t))
	{
		LOG_F(WARNING, "Save file is missing or truncated; using defaults");
		return SaveCurrentData();
	}

	uint32_t version = 0;
	std::memcpy(&version, buffer.data(), sizeof(version));

	if (version == SaveDataVersion && buffer.size() >= sizeof(SaveData))
	{
		std::memcpy(&currentSaveData, buffer.data(), sizeof(SaveData));
		return true;
	}

	if (version == 1 && buffer.size() >= sizeof(SaveDataV1))
	{
		SaveDataV1 old{};
		std::memcpy(&old, buffer.data(), sizeof(SaveDataV1));

		currentSaveData = SaveData{};
		std::memcpy(currentSaveData.serialport, old.serialport, sizeof(old.serialport));
		currentSaveData.model = old.model;
		currentSaveData.timeSettings = old.timeSettings;

		LOG_F(INFO, "Migrated a version 1 save file");
		return SaveCurrentData();
	}

	if (version == 2 && buffer.size() >= sizeof(SaveDataV2))
	{
		SaveDataV2 old{};
		std::memcpy(&old, buffer.data(), sizeof(SaveDataV2));

		currentSaveData = SaveData{};
		std::memcpy(currentSaveData.serialport, old.serialport, sizeof(old.serialport));
		currentSaveData.model = old.model;
		currentSaveData.timeSettings = old.timeSettings;
		currentSaveData.notificationSettings = old.notificationSettings;

		LOG_F(INFO, "Migrated a version 2 save file");
		return SaveCurrentData();
	}

	LOG_F(WARNING, "Save file is from an incompatible version; using defaults");
	return SaveCurrentData();
}

bool SaveHandler::SaveCurrentData()
{
	LOG_F(INFO, "Saving data at location '%s'", Platform::GetSavePath().generic_string().c_str());
	std::ofstream saveFileHandle(Platform::GetSavePath(), std::ios::out | std::ios::binary);
	saveFileHandle.write(reinterpret_cast<const char*>(&currentSaveData), sizeof(currentSaveData));

	return true;
}
