#pragma once
#include "dsp.hpp"
#include <bit>
#include <fstream>
namespace shoal {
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
