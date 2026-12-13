#ifndef SAVEDATA_H
#define SAVEDATA_H

#include "defines.h"
#include <cstdint>

namespace PhalanxTray
{
	struct SaveData_TimeSettings
	{
		bool showSeconds = false;
		bool showDate = true;
	};

	// Bump when SaveData changes layout; incompatible files fall back to defaults.
	inline constexpr uint32_t SaveDataVersion = 1;

	struct SaveData
	{
		uint32_t version = SaveDataVersion;
		char serialport[100] = {};
		EModel model = EModel::Phalanx;
		SaveData_TimeSettings timeSettings;
	};

	class SaveHandler
	{
	private:
		SaveData currentSaveData;

	public:
		bool CreateAndLoadSave();		// Creates a new save file if none exists, or loads it if exists.
		bool SaveCurrentData();			// Saves the current save data.
		inline SaveData* GetCurrentSaveData() { return &currentSaveData; }

		// SINGLETON HANDLING
		static SaveHandler& GetInstance()
		{
			static SaveHandler inst;
			return inst;
		}
	private:
		SaveHandler() = default;
		SaveHandler(SaveHandler const&) = delete;
		void operator=(SaveHandler const&) = delete;
	};
};

#endif // SAVEDATA_H
