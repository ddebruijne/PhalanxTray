#ifndef DISPLAYTEXT_H
#define DISPLAYTEXT_H

#include "defines.h"
#include "savedata.h"
#include <ctime>
#include <string>

namespace PhalanxTray
{
	// Prepare arbitrary text for the display: fold it to the ASCII the tubes can
	// render and flatten whitespace. Shared by the content modes so every source
	// is treated the same way.
	std::string PrepareDisplayText(const std::string& text);

	// Truncate text to the display width of the given model. Models that scroll
	// long text (Ameise) are left intact so the firmware can scroll it; the
	// others are cut to their tube count.
	std::string FitToDisplay(const std::string& text, EModel model);

	// Right-align numeric text (e.g. HP or a cast timer) by padding the left with
	// spaces up to the model's tube count, so digits line up with the display.
	// Non-numeric text, and models that scroll, are returned unchanged.
	std::string RightAlignNumeric(const std::string& text, EModel model);

	// The fmt layout used to render the clock for a model. Shared so the clock
	// looks the same whether ContentModeTime draws it or a content mode asks for
	// it. With showSeconds the layout includes the seconds field.
	std::string TimeFormat(EModel model, bool showSeconds);

	// The clock text for the current model and time settings, using TimeFormat.
	// A content mode can ask for the clock (e.g. when the plugin is out of
	// combat) without duplicating the layout.
	std::string FormatClock(const SaveData& saveData, const std::tm& now);
}

#endif // DISPLAYTEXT_H
