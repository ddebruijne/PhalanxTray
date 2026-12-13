#ifndef TRANSLITERATE_H
#define TRANSLITERATE_H

#include <string>

namespace PhalanxTray
{
	// Reduce text to the ASCII the display can render. Japanese kana become
	// romaji (あぶく -> abuku), fullwidth forms and accented Latin are folded to
	// their base characters, and anything the display cannot show (kanji, other
	// scripts, emoji) is dropped.
	std::string ToDisplayAscii(const std::string& text);
}

#endif // TRANSLITERATE_H
