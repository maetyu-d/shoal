#pragma once
#include "io.hpp"
namespace shoal {
inline J blank(int w = 64, int h = 64) {
    return J{{"schema", "shoal"},
             {"version", 1},
             {"grid",
              {{"width", w}, {"height", h}, {"wrapX", true}, {"wrapY", true}, {"cells", J::array()}}},
             {"actions", J::array()},
             {"instruments", J::array()},
             {"fish", J::array({J{{"id", 1}, {"x", 0}, {"y", 0}, {"dir", "E"}}})}};
}
inline void putCells(J &j, const Grid &g) {
    auto &c = j["grid"]["cells"];
    c = J::array();
    for (int i = 0; i < g.w * g.h; i++) {
        auto a = g.c[i];
        if (a != Cell{})
            c.push_back({i % g.w, i / g.w, a.p, string(1, a.g), a.action});
    }
}
inline void upsert(J &array, Id id, J value) {
    if (array.is_null())
        array = J::array();
    for (auto i = array.begin(); i != array.end(); ++i)
        if (i->at("id") == id) {
            if (value.is_null())
                array.erase(i);
            else
                *i = value;
            return;
        }
    if (!value.is_null())
        array.push_back(value);
}
inline void draw(Grid &g, int first, int last, int color, string mode) {
    int l = min(first % g.w, last % g.w), r = max(first % g.w, last % g.w),
        t = min(first / g.w, last / g.w), b = max(first / g.w, last / g.w);
    if (mode == "Fill") {
        int old = g.c[first].p;
        if (old == color)
            return;
        vector<int> q{first};
        g.c[first].p = color;
        for (size_t i = 0; i < q.size(); i++)
            for (int d = 0; d < 4; d++) {
                int j = g.step(q[i], d);
                if (j >= 0 && g.c[j].p == old) {
                    q.push_back(j);
                    g.c[j].p = color;
                }
            }
    } else
        for (int y = t; y <= b; y++)
            for (int x = l; x <= r; x++)
                g.c[y * g.w + x].p = color;
}
} // namespace shoal
