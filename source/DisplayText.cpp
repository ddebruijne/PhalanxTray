#include "DisplayText.h"
#include "Transliterate.h"
#include "fmt/format.h"
#include <cctype>
#include <ctime>

namespace PhalanxTray
{
	namespace
	{
		// Flatten whitespace (senders often include newlines) and trim.
		std::string Sanitize(const std::string& text)
		{
			std::string result;
			result.reserve(text.size());

			bool previousWasSpace = true;	// also trims leading spaces
			for (char c : text)
			{
				if (c == '\n' || c == '\r' || c == '\t')
					c = ' ';

				if (c == ' ')
				{
					if (!previousWasSpace)
						result += ' ';
					previousWasSpace = true;
				}
				else
				{
					result += c;
					previousWasSpace = false;
				}
			}

			while (!result.empty() && result.back() == ' ')
				result.pop_back();

			return result;
		}
	}

	std::string PrepareDisplayText(const std::string& text)
	{
		return Sanitize(ToDisplayAscii(text));
	}

	std::string FitToDisplay(const std::string& text, EModel model)
	{
		const size_t width = static_cast<size_t>(TubeCount(model));
		if (ModelScrollsText(model) || text.size() <= width)
			return text;

		return text.substr(0, width);
	}

	std::string RightAlignNumeric(const std::string& text, EModel model)
	{
		if (text.empty())
			return text;

		// Only align numbers and timers; a name is left as-is.
		for (char c : text)
		{
			if (!std::isdigit(static_cast<unsigned char>(c)) && c != '.' && c != ':')
				return text;
		}

		// Text longer than the display scrolls (on the models that support it),
		// so there is nothing to align. Short text sits still, and is padded on
		// the left so the digits line up under the tubes.
		const size_t width = static_cast<size_t>(TubeCount(model));
		if (text.size() >= width)
			return text;

		return std::string(width - text.size(), ' ') + text;
	}

	std::string TimeFormat(EModel model, bool showSeconds)
	{
		if (showSeconds)
		{
			switch (model)
			{
				case EModel::Phalanx:   return "{:02}{:02}{:02}";
				case EModel::Ameise:    return "{:02} {:02} {:02}";
				case EModel::Noctiluca: return "{:02}{:02}";
			}
			return "{:02}{:02}{:02}";
		}

		switch (model)
		{
			case EModel::Phalanx:   return "{:02} {:02} ";
			case EModel::Ameise:    return "  {:02} {:02}  ";
			case EModel::Noctiluca: return "{:02}{:02}";
		}
		return "{:02} {:02} ";
	}

	std::string FormatClock(const SaveData& saveData, const std::tm& now)
	{
		return fmt::format(TimeFormat(saveData.model, saveData.timeSettings.showSeconds),
			now.tm_hour, now.tm_min, now.tm_sec);
	}
}
