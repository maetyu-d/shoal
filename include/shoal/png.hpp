#pragma once
#include "core.hpp"
// A project can travel inside a picture of itself. The text sits in a standard PNG iTXt chunk,
// so the file opens as an ordinary image everywhere and as the whole project in Shoal.
namespace shoal::png {
inline constexpr string_view signature{"\x89PNG\r\n\x1a\n", 8}, keyword = "Shoal project";
inline bool is(string_view bytes) { return bytes.starts_with(signature); }
inline Id crc(string_view bytes) {
    Id c = ~Id(0);
    for (unsigned char b : bytes) {
        c ^= b;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}
inline string word(Id v) { return {char(v >> 24), char(v >> 16), char(v >> 8), char(v)}; }
inline Id word(string_view s, size_t i) {
    Id v = 0;
    for (int k = 0; k < 4; k++)
        v = v << 8 | static_cast<unsigned char>(s[i + k]);
    return v;
}
inline string chunk(string_view type, string_view data) {
    auto body = string(type) + string(data);
    return word(Id(data.size())) + body + word(crc(body));
}
inline string header() { // Keyword, not compressed, no language, no translated keyword.
    return string(keyword) + string(5, '\0');
}
// Calls f(type, data, whole chunk) for each chunk up to the end mark.
template <class F> void each(string_view png, F f) {
    check(is(png), "E_IO not a PNG image");
    for (size_t i = signature.size();;) {
        check(png.size() - i >= 12, "E_IO this image is incomplete");
        size_t n = word(png, i);
        check(n <= png.size() - i - 12, "E_IO this image is incomplete");
        auto type = png.substr(i + 4, 4);
        f(type, png.substr(i + 8, n), png.substr(i, n + 12));
        if (type == "IEND")
            return;
        i += n + 12;
    }
}
inline string embed(string_view png, string_view text) {
    string out(signature);
    each(png, [&](string_view type, string_view data, string_view whole) {
        if (type == "iTXt" && data.starts_with(header()))
            return; // A picture holds one project.
        if (type == "IEND")
            out += chunk("iTXt", header() + string(text));
        out += whole;
    });
    return out;
}
inline string extract(string_view png) {
    string text;
    bool found = false;
    each(png, [&](string_view type, string_view data, string_view whole) {
        if (found || type != "iTXt" || !data.starts_with(header()))
            return;
        check(crc(whole.substr(4, data.size() + 4)) == word(whole, whole.size() - 4), "E_IO the project in this image is damaged");
        text = data.substr(header().size());
        found = true;
    });
    check(found, "This image holds no Shoal project. Another app may have removed it when it re-saved the image.");
    return text;
}
} // namespace shoal::png
