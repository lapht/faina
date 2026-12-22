// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Text helpers. Everything received from the network goes through
// sanitizeForDisplay() before it is shown or exported.

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace faina {

// Returns printable, valid UTF-8 text of at most maxBytes bytes (plus an
// ellipsis marker "..." when truncated). Control characters, C1 controls,
// invalid UTF-8 and bidirectional overrides are replaced by escapes such as
// "\x1b" (bytes) or "\u" plus four hex digits (code points); newlines become "\n", tabs "\t".
std::string sanitizeForDisplay(std::string_view raw, std::size_t maxBytes = 512);

std::string toLowerAscii(std::string_view s);
std::string trim(std::string_view s);
bool startsWithIcase(std::string_view s, std::string_view prefix);
bool iequals(std::string_view a, std::string_view b);
// Splits on '\n', strips a trailing '\r' on each line. Stops after maxLines.
std::vector<std::string_view> splitLines(std::string_view s, std::size_t maxLines = 256);
// Parses a decimal unsigned integer in [0, max]. Returns false on any garbage.
bool parseUint(std::string_view s, unsigned long max, unsigned long& out);

}  // namespace faina
