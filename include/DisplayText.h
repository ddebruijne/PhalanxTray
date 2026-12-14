#ifndef DISPLAYTEXT_H
#define DISPLAYTEXT_H

#include "defines.h"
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
}

#endif // DISPLAYTEXT_H
