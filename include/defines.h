#ifndef DEFINES_H
#define DEFINES_H

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace PhalanxTray
{
	enum class EModel : uint8_t
	{
		Phalanx,	// 6 tubes, 8 segments
		Ameise,		// 8 tubes, 20 segments
		Noctiluca	// 4 tubes, 7 segments
	};

	enum class ECommand : uint8_t
	{
		Hello,
		Keepalive,
		SendData,
		Goodbye
	};

	enum class EContentModeId : uint8_t
	{
		Unknown,
		Time,
		FinalFantasyXIV,
		Cpu,
		Ram,
		Gpu,
	};

	inline const std::unordered_map<std::string, ECommand> commandMap =
	{
		{ "HELLO", ECommand::Hello },
		{ "KEEPALIVE", ECommand::Keepalive },
		{ "SENDDATA", ECommand::SendData },
		{ "GOODBYE", ECommand::Goodbye },
	};

	inline const std::unordered_map<std::string, EContentModeId> contentModeMap =
	{
		{ "Base", EContentModeId::Unknown },
		{ "Unknown", EContentModeId::Unknown },
		{ "Time", EContentModeId::Time },
		{ "FinalFantasyXIV", EContentModeId::FinalFantasyXIV },
		{ "CPU", EContentModeId::Cpu },
		{ "RAM", EContentModeId::Ram },
		{ "GPU", EContentModeId::Gpu }
	};

	inline const std::array<std::string, 12> monthMap =
	{
		std::string("JAN"),
		std::string("FEB"),
		std::string("MAR"),
		std::string("APR"),
		std::string("MAY"),
		std::string("JUN"),
		std::string("JUL"),
		std::string("AUG"),
		std::string("SEP"),
		std::string("OCT"),
		std::string("NOV"),
		std::string("DEC")
	};

	inline std::vector<std::string> SplitString(const std::string& x, char delimiter = '|')
	{
		std::vector<std::string> splitted;
		std::string current;
		for (char c : x)
		{
			if (c == delimiter)
			{
				splitted.push_back(current);
				current.clear();
			}
			else
			{
				current += c;
			}
		}
		splitted.push_back(current);
		return splitted;
	}

	inline int64_t GetSystemTimeMillis()
	{
		using namespace std::chrono;
		return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
	}

	// Tubes per model, matching the firmware's display classes: IV-6 (Phalanx)
	// has 6, IV-4 (Ameise) 8, IV-12 (Noctiluca) 4.
	inline int TubeCount(EModel model)
	{
		switch (model)
		{
			case EModel::Phalanx: return 6;
			case EModel::Ameise: return 8;
			case EModel::Noctiluca: return 4;
		}
		return 6;
	}

	// Only the Ameise (IV-4) firmware scrolls text longer than the display; the
	// others truncate to their tube count.
	inline bool ModelScrollsText(EModel model)
	{
		return model == EModel::Ameise;
	}
};

#endif // DEFINES_H
