#pragma once
#include <src/misc/lv_text_private.h>
#include <algorithm>
#include <cstdio>
namespace toolbox::lighting {
inline std::string display_name(const Device &device, const lv_font_t &font) {
    const std::string raw(device.name, std::find(std::begin(device.name), std::end(device.name), '\0'));
    std::string name;
    for (uint32_t offset = 0; offset < raw.size();) {
        const uint32_t start = offset;
        const uint32_t letter = lv_text_encoded_next(raw.c_str(), &offset);
        if (offset == start)
            ++offset;
        if (letter >= 0xff01 && letter <= 0xff5e) {
            name += static_cast<char>(letter - 0xfee0);
        } else if (letter == 0x3000) {
            name += ' ';
        } else if (letter >= 32 && letter != 127) {
            lv_font_glyph_dsc_t glyph{};
            if (lv_font_get_glyph_dsc(&font, &glyph, letter, 0) && !glyph.is_placeholder)
                name.append(raw, start, offset - start);
        }
    }
    const auto first = name.find_first_not_of(' ');
    if (first != std::string::npos)
        return name.substr(first, name.find_last_not_of(' ') - first + 1);

    char suffix[8];
    std::snprintf(suffix, sizeof(suffix), " %02X%02X", unsigned(device.address[4]),
                  unsigned(device.address[5]));
    return std::string(brand_name(device.brand)) + suffix;
}

} // namespace toolbox::lighting
