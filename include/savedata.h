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

	// What to put on the clock when a desktop notification arrives.
	enum class ENotificationContent : uint8_t
	{
		SummaryAndBody,
		SummaryOnly,
		AppAndSummary
	};

	struct SaveData_NotificationSettings
	{
		bool showNotifications = true;
		ENotificationContent content = ENotificationContent::SummaryAndBody;
	};

	// Bump when SaveData changes layout; older files are migrated when possible.
	inline constexpr uint32_t SaveDataVersion = 3;

	struct SaveData
	{
		uint32_t version = SaveDataVersion;
		char serialport[100] = {};
		EModel model = EModel::Ameise;
		SaveData_TimeSettings timeSettings;
		SaveData_NotificationSettings notificationSettings;
		int gpuIndex = 0;	// which GPU the GPU content mode reads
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
