#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace florr::core {

// Validate UTF-8 scalar values and count characters separately from the byte budget.
inline bool valid_message(std::string_view text, std::size_t max_characters = 200,
                          std::size_t max_bytes = 512, bool multiline = false) {
  if (text.empty() || text.size() > max_bytes) {
    return false;
  }
  std::size_t characters{};
  for (std::size_t index = 0; index < text.size();) {
    const auto lead = static_cast<unsigned char>(text[index++]);
    std::uint32_t point{};
    unsigned extra{};
    if (lead < 0x80) {
      if ((lead < 0x20 && !(multiline && lead == '\n')) || lead == 0x7f) {
        return false;
      }
      point = lead;
    } else if (lead >= 0xc2 && lead <= 0xdf) {
      point = lead & 0x1fu;
      extra = 1;
    } else if (lead >= 0xe0 && lead <= 0xef) {
      point = lead & 0x0fu;
      extra = 2;
    } else if (lead >= 0xf0 && lead <= 0xf4) {
      point = lead & 7u;
      extra = 3;
    } else {
      return false;
    }
    if (index + extra > text.size()) {
      return false;
    }
    for (unsigned part = 0; part < extra; ++part) {
      const auto next = static_cast<unsigned char>(text[index++]);
      if ((next & 0xc0u) != 0x80u) {
        return false;
      }
      point = (point << 6) | (next & 0x3fu);
    }
    if ((extra == 2 && point < 0x800) || (extra == 3 && point < 0x10000) || point > 0x10ffff ||
        (point >= 0xd800 && point <= 0xdfff)) {
      return false;
    }
    if (++characters > max_characters) {
      return false;
    }
  }
  return true;
}

inline bool valid_guild_motd(std::string_view text) {
  return text.empty() || valid_message(text, 256, 1024, true);
}

}  // namespace florr::core
