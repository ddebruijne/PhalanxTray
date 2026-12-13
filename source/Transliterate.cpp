#include "Transliterate.h"

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

using namespace PhalanxTray;

namespace
{
	// Kana are written as \u escapes so the file does not depend on the
	// compiler's source encoding (MSVC does not assume UTF-8). The comments name
	// each kana for review.

	constexpr uint64_t Pair(char32_t a, char32_t b)
	{
		return (static_cast<uint64_t>(a) << 32) | static_cast<uint32_t>(b);
	}

	const std::unordered_map<char32_t, const char*>& SingleKana()
	{
		static const std::unordered_map<char32_t, const char*> table =
		{
			{ U'\u3041', "a" }, { U'\u3042', "a" },	// ぁ あ
			{ U'\u3043', "i" }, { U'\u3044', "i" },	// ぃ い
			{ U'\u3045', "u" }, { U'\u3046', "u" },	// ぅ う
			{ U'\u3047', "e" }, { U'\u3048', "e" },	// ぇ え
			{ U'\u3049', "o" }, { U'\u304A', "o" },	// ぉ お
			{ U'\u304B', "ka" }, { U'\u304C', "ga" },
			{ U'\u304D', "ki" }, { U'\u304E', "gi" },
			{ U'\u304F', "ku" }, { U'\u3050', "gu" },
			{ U'\u3051', "ke" }, { U'\u3052', "ge" },
			{ U'\u3053', "ko" }, { U'\u3054', "go" },
			{ U'\u3055', "sa" }, { U'\u3056', "za" },
			{ U'\u3057', "shi" }, { U'\u3058', "ji" },
			{ U'\u3059', "su" }, { U'\u305A', "zu" },
			{ U'\u305B', "se" }, { U'\u305C', "ze" },
			{ U'\u305D', "so" }, { U'\u305E', "zo" },
			{ U'\u305F', "ta" }, { U'\u3060', "da" },
			{ U'\u3061', "chi" }, { U'\u3062', "ji" },
			{ U'\u3064', "tsu" }, { U'\u3065', "zu" },
			{ U'\u3066', "te" }, { U'\u3067', "de" },
			{ U'\u3068', "to" }, { U'\u3069', "do" },
			{ U'\u306A', "na" }, { U'\u306B', "ni" },
			{ U'\u306C', "nu" }, { U'\u306D', "ne" }, { U'\u306E', "no" },
			{ U'\u306F', "ha" }, { U'\u3070', "ba" }, { U'\u3071', "pa" },
			{ U'\u3072', "hi" }, { U'\u3073', "bi" }, { U'\u3074', "pi" },
			{ U'\u3075', "fu" }, { U'\u3076', "bu" }, { U'\u3077', "pu" },
			{ U'\u3078', "he" }, { U'\u3079', "be" }, { U'\u307A', "pe" },
			{ U'\u307B', "ho" }, { U'\u307C', "bo" }, { U'\u307D', "po" },
			{ U'\u307E', "ma" }, { U'\u307F', "mi" },
			{ U'\u3080', "mu" }, { U'\u3081', "me" }, { U'\u3082', "mo" },
			{ U'\u3083', "ya" }, { U'\u3084', "ya" },	// ゃ や
			{ U'\u3085', "yu" }, { U'\u3086', "yu" },	// ゅ ゆ
			{ U'\u3087', "yo" }, { U'\u3088', "yo" },	// ょ よ
			{ U'\u3089', "ra" }, { U'\u308A', "ri" },
			{ U'\u308B', "ru" }, { U'\u308C', "re" }, { U'\u308D', "ro" },
			{ U'\u308E', "wa" }, { U'\u308F', "wa" },
			{ U'\u3090', "i" }, { U'\u3091', "e" },
			{ U'\u3092', "o" }, { U'\u3093', "n" },
			{ U'\u3094', "vu" },	// ゔ
		};
		return table;
	}

	// Two kana that combine, e.g. き + ゃ -> kya.
	const std::unordered_map<uint64_t, const char*>& KanaPairs()
	{
		static const std::unordered_map<uint64_t, const char*> table =
		{
			{ Pair(U'\u304D', U'\u3083'), "kya" }, { Pair(U'\u304D', U'\u3085'), "kyu" }, { Pair(U'\u304D', U'\u3087'), "kyo" },
			{ Pair(U'\u3057', U'\u3083'), "sha" }, { Pair(U'\u3057', U'\u3085'), "shu" }, { Pair(U'\u3057', U'\u3087'), "sho" }, { Pair(U'\u3057', U'\u3047'), "she" },
			{ Pair(U'\u3061', U'\u3083'), "cha" }, { Pair(U'\u3061', U'\u3085'), "chu" }, { Pair(U'\u3061', U'\u3087'), "cho" }, { Pair(U'\u3061', U'\u3047'), "che" },
			{ Pair(U'\u306B', U'\u3083'), "nya" }, { Pair(U'\u306B', U'\u3085'), "nyu" }, { Pair(U'\u306B', U'\u3087'), "nyo" },
			{ Pair(U'\u3072', U'\u3083'), "hya" }, { Pair(U'\u3072', U'\u3085'), "hyu" }, { Pair(U'\u3072', U'\u3087'), "hyo" },
			{ Pair(U'\u307F', U'\u3083'), "mya" }, { Pair(U'\u307F', U'\u3085'), "myu" }, { Pair(U'\u307F', U'\u3087'), "myo" },
			{ Pair(U'\u308A', U'\u3083'), "rya" }, { Pair(U'\u308A', U'\u3085'), "ryu" }, { Pair(U'\u308A', U'\u3087'), "ryo" },
			{ Pair(U'\u304E', U'\u3083'), "gya" }, { Pair(U'\u304E', U'\u3085'), "gyu" }, { Pair(U'\u304E', U'\u3087'), "gyo" },
			{ Pair(U'\u3058', U'\u3083'), "ja" }, { Pair(U'\u3058', U'\u3085'), "ju" }, { Pair(U'\u3058', U'\u3087'), "jo" }, { Pair(U'\u3058', U'\u3047'), "je" },
			{ Pair(U'\u3073', U'\u3083'), "bya" }, { Pair(U'\u3073', U'\u3085'), "byu" }, { Pair(U'\u3073', U'\u3087'), "byo" },
			{ Pair(U'\u3074', U'\u3083'), "pya" }, { Pair(U'\u3074', U'\u3085'), "pyu" }, { Pair(U'\u3074', U'\u3087'), "pyo" },
			{ Pair(U'\u3075', U'\u3041'), "fa" }, { Pair(U'\u3075', U'\u3043'), "fi" }, { Pair(U'\u3075', U'\u3047'), "fe" }, { Pair(U'\u3075', U'\u3049'), "fo" },
			{ Pair(U'\u3066', U'\u3043'), "ti" }, { Pair(U'\u3067', U'\u3043'), "di" },
			{ Pair(U'\u3046', U'\u3043'), "wi" }, { Pair(U'\u3046', U'\u3047'), "we" }, { Pair(U'\u3046', U'\u3049'), "wo" },
			{ Pair(U'\u3094', U'\u3041'), "va" }, { Pair(U'\u3094', U'\u3043'), "vi" }, { Pair(U'\u3094', U'\u3047'), "ve" }, { Pair(U'\u3094', U'\u3049'), "vo" },
			{ Pair(U'\u3064', U'\u3041'), "tsa" }, { Pair(U'\u3064', U'\u3043'), "tsi" }, { Pair(U'\u3064', U'\u3047'), "tse" }, { Pair(U'\u3064', U'\u3049'), "tso" },
		};
		return table;
	}

	// Katakana share hiragana's layout, offset by 0x60, so one table covers both.
	char32_t NormalizeKana(char32_t cp)
	{
		if (cp >= 0x30A1 && cp <= 0x30F6)
			return cp - 0x60;
		return cp;
	}

	bool IsVowel(char c)
	{
		return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
	}

	// Romaji for the kana starting at `index`, and how many code points it used.
	std::string KanaAt(const std::vector<char32_t>& cps, size_t index, size_t& consumed)
	{
		consumed = 0;
		if (index >= cps.size())
			return {};

		const char32_t cp = NormalizeKana(cps[index]);

		if (index + 1 < cps.size())
		{
			const auto pair = KanaPairs().find(Pair(cp, NormalizeKana(cps[index + 1])));
			if (pair != KanaPairs().end())
			{
				consumed = 2;
				return pair->second;
			}
		}

		const auto single = SingleKana().find(cp);
		if (single != SingleKana().end())
		{
			consumed = 1;
			return single->second;
		}

		return {};
	}

	// Accented Latin (Latin-1) to its base letter, or "" when not one.
	std::string FoldLatin(char32_t cp)
	{
		if (cp >= 0xC0 && cp <= 0xFF && cp != 0xD7 && cp != 0xF7)
		{
			static const char* const base[] =
			{
				"A", "A", "A", "A", "A", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
				"D", "N", "O", "O", "O", "O", "O", "x", "O", "U", "U", "U", "U", "Y", "TH", "ss",
				"a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
				"d", "n", "o", "o", "o", "o", "o", "/", "o", "u", "u", "u", "u", "y", "th", "y",
			};
			return base[cp - 0xC0];
		}
		return {};
	}

	std::vector<char32_t> DecodeUtf8(const std::string& text)
	{
		std::vector<char32_t> out;
		out.reserve(text.size());

		size_t i = 0;
		while (i < text.size())
		{
			const unsigned char c = static_cast<unsigned char>(text[i]);
			char32_t cp = 0;
			int extra = 0;

			if (c < 0x80) { cp = c; extra = 0; }
			else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
			else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
			else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
			else { i++; continue; }		// stray continuation byte

			if (i + extra >= text.size())
				break;

			bool valid = true;
			for (int k = 1; k <= extra; k++)
			{
				const unsigned char cc = static_cast<unsigned char>(text[i + k]);
				if ((cc & 0xC0) != 0x80) { valid = false; break; }
				cp = (cp << 6) | (cc & 0x3F);
			}

			if (valid)
			{
				out.push_back(cp);
				i += extra + 1;
			}
			else
			{
				i++;
			}
		}

		return out;
	}
}

std::string PhalanxTray::ToDisplayAscii(const std::string& text)
{
	const std::vector<char32_t> cps = DecodeUtf8(text);

	std::string out;
	out.reserve(text.size());

	size_t i = 0;
	while (i < cps.size())
	{
		const char32_t cp = cps[i];

		if (cp < 0x80)
		{
			out += static_cast<char>(cp);
			i++;
			continue;
		}

		// Fullwidth ASCII and the ideographic space.
		if (cp >= 0xFF01 && cp <= 0xFF5E)
		{
			out += static_cast<char>(cp - 0xFEE0);
			i++;
			continue;
		}
		if (cp == 0x3000) { out += ' '; i++; continue; }

		if (const std::string folded = FoldLatin(cp); !folded.empty())
		{
			out += folded;
			i++;
			continue;
		}

		// Long vowel mark: repeat the previous vowel.
		if (cp == 0x30FC)
		{
			if (!out.empty() && IsVowel(out.back()))
				out += out.back();
			i++;
			continue;
		}

		// Sokuon: double the next consonant.
		if (NormalizeKana(cp) == U'\u3063')
		{
			size_t nextConsumed = 0;
			const std::string next = KanaAt(cps, i + 1, nextConsumed);
			if (!next.empty() && !IsVowel(next[0]))
				out += next[0];
			i++;
			continue;
		}

		size_t consumed = 0;
		if (const std::string romaji = KanaAt(cps, i, consumed); !romaji.empty())
		{
			out += romaji;
			i += consumed;
			continue;
		}

		// Punctuation worth keeping; anything else is dropped.
		switch (cp)
		{
			case 0x3001: out += ", "; break;	// 、
			case 0x3002: out += ". "; break;	// 。
			case 0x30FB: out += ' '; break;		// ・
			case 0x30A0: out += "="; break;		// ゠
			case 0x300C: case 0x300D: break;	// 「」
			case 0x3010: case 0x3011: break;	// 【】
			case 0x2018: case 0x2019: out += '\''; break;
			case 0x201C: case 0x201D: out += '"'; break;
			case 0x2013: case 0x2014: case 0x2015: out += '-'; break;
			case 0x2026: out += "..."; break;
			case 0x301C: out += '~'; break;
			case 0x3005: out += ".."; break;	// 々
			default: break;
		}
		i++;
	}

	return out;
}
