#pragma once
#include "dsp.hpp"
#include <bit>
#include <fstream>
namespace shoal {
// Reads a WAV file's bytes as one channel. Whole numbers of 8 to 32 bits and 32-bit decimals.
inline Sound readWav(const string &b) {
    auto word = [&](size_t i, int n) {
        check(i + n <= b.size(), "This sound file is incomplete");
        uint32_t v = 0;
        for (int k = 0; k < n; k++)
            v |= uint32_t((unsigned char)b[i + k]) << (8 * k);
        return v;
    };
    check(b.size() >= 12 && b.compare(0, 4, "RIFF") == 0 && b.compare(8, 4, "WAVE") == 0, "This is not a WAV sound file");
    int kind = 0, channels = 0, rate = 0, bits = 0;
    auto data = make_shared<vector<float>>();
    for (size_t i = 12; i + 8 <= b.size();) {
        string id = b.substr(i, 4);
        size_t n = word(i + 4, 4), at = i + 8;
        if (id == "fmt ") {
            kind = word(at, 2), channels = word(at + 2, 2), rate = word(at + 4, 4), bits = word(at + 14, 2);
            if (kind == 0xfffe && n >= 26)
                kind = word(at + 24, 2);
        } else if (id == "data") {
            check(channels >= 1 && channels <= 32 && rate >= 4000 && rate <= 192000 &&
                      ((kind == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (kind == 3 && bits == 32)),
                  "This kind of WAV file is not supported");
            int bytes = bits / 8;
            n = min(n, b.size() - at);
            for (size_t f = 0; f + size_t(bytes) * channels <= n; f += size_t(bytes) * channels) {
                double sum = 0;
                for (int c = 0; c < channels; c++) {
                    uint32_t v = word(at + f + size_t(c) * bytes, bytes);
                    sum += kind == 3 ? bit_cast<float>(v)
                           : bits == 8 ? (int(v) - 128) / 128.
                                       : int32_t(v << (32 - bits)) / 2147483648.;
                }
                data->push_back(float(sum / channels));
            }
            break;
        }
        i = at + n + (n & 1);
    }
    check(!data->empty(), "This sound file holds no sound");
    return {rate, data};
}
struct Wav {
    ofstream out;
    void put(uint32_t i, int n = 4) {
        for (int k = 0; k < n; k++)
            out.put(char(i >> (8 * k)));
    }
    void open(const string &path, U frames, int fs) {
        check(frames <= (UINT32_MAX - 36) / 8, "usage: RIFF size");
        out.open(path, ios::binary);
        check(bool(out), "E_IO wav");
        out << "RIFF";
        put(36 + frames * 8);
        out << "WAVEfmt ";
        put(16);
        put(3, 2);
        put(2, 2);
        put(fs);
        put(fs * 8);
        put(8, 2);
        put(32, 2);
        out << "data";
        put(frames * 8);
    }
    void write(span<Stereo> data) {
        for (auto s : data) {
            put(bit_cast<Id>(s.l));
            put(bit_cast<Id>(s.r));
        }
        check(bool(out), "E_IO wav");
    }
};
} // namespace shoal
