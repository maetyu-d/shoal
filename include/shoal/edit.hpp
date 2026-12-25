#pragma once
#include "io.hpp"
#include "patch.hpp"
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
            c.push_back(cellJson(i % g.w, i / g.w, a));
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
// Drops lanes whose number has gone from the sound. Their bars stay as plain paint.
inline int pruneLanes(J &j) {
    int gone = 0;
    for (auto &z : j["instruments"])
        if (z.contains("lanes")) {
            Graph g(z.at("expr").get<string>());
            auto &v = z["lanes"];
            for (size_t i = v.size(); i--;)
                if (patch::leaf(g, Control{v[i].at("op").get<Id>(), v[i].at("arg").get<int>()}) < 0) {
                    v.erase(i);
                    ++gone;
                }
            if (v.empty())
                z.erase("lanes");
        }
    return gone;
}
// Puts every sound that is not yet on the grid into free cells. Where there is no space the grid
// grows past an edge that does not wrap, behind two black lines that act as the old edge did.
inline int showSounds(J &j) {
    auto p = decode(j);
    vector<bool> used(p.w * p.h);
    for (int i = 0; i < p.w * p.h; i++)
        used[i] = p.c[i] != Cell{};
    for (auto &[id, f] : p.starts)
        used[f.pos] = true;
    int w = p.w, h = p.h, added = 0;
    for (auto &[id, z] : p.ins)
        for (auto &c : z.lanes)
            if (!c.slot)
                fill_n(used.begin() + (c.y - c.h + 1) * w, c.h * w, true);
    auto claim = [&](int x, int y, const patch::Layout &plan, bool test) {
        for (int b = max(0, y - 1); b < min(h, y + plan.h + 1); b++)
            for (int a = max(0, x - 1); a < min(w, x + plan.w + 1); a++)
                if (!test)
                    used[b * w + a] = true;
                else if (used[b * w + a])
                    return false;
        return true;
    };
    map<Id, Graph> graphs;
    for (auto &[id, z] : p.ins) {
        graphs.emplace(id, Graph(z.expr));
        if (z.patch >= 0)
            claim(z.patch % w, z.patch / w, patch::place(graphs.at(id), z.patch, w, z.rows).plan, false);
    }
    auto grow = [&](int nw, int nh, int wallX, int wallY) {
        check(nw <= 512 && nh <= 512, "The sounds do not fit in a 512 by 512 grid");
        vector<bool> next(nw * nh);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                next[y * nw + x] = used[y * w + x];
        used.swap(next);
        auto &cells = j["grid"]["cells"];
        for (int k = 0; k < 2; k++)
            if (wallY >= 0)
                for (int x = 0; x < nw; x++) {
                    cells.push_back({x, wallY + k, 1, " ", 0});
                    used[(wallY + k) * nw + x] = true;
                }
            else if (wallX >= 0)
                for (int y = 0; y < nh; y++) {
                    cells.push_back({wallX + k, y, 1, " ", 0});
                    used[y * nw + wallX + k] = true;
                }
        w = nw;
        h = nh;
        j["grid"]["width"] = w;
        j["grid"]["height"] = h;
    };
    bool walled = false;
    for (auto &[id, z] : p.ins) {
        if (z.patch >= 0)
            continue;
        for (bool done = false; !done;) {
            auto plan = patch::layout(graphs.at(id), w);
            for (int y = 0; y + plan.h <= h && !done; y++)
                for (int x = 0; x + plan.w <= w && !done; x++)
                    if (claim(x, y, plan, true)) {
                        claim(x, y, plan, false);
                        for (auto &a : j["instruments"])
                            if (a.at("id") == id)
                                a["patch"] = {x, y};
                        done = true;
                        added++;
                    }
            if (done)
                break;
            check(!p.wx || !p.wy, "This grid wraps both ways, so it cannot grow without changing where "
                                  "fish go. Clear some space or turn off a wrap in Grid setup.");
            int gap = walled ? 0 : 2;
            if (!p.wx && w <= h * 2)
                grow(w + gap + patch::widest + 2, h, walled ? -1 : w, -1);
            else if (!p.wy)
                grow(max(w, p.wx ? w : patch::narrowest), h + gap + plan.h + 2, -1, walled ? -1 : h);
            else
                grow(w + gap + patch::widest + 2, h, walled ? -1 : w, -1);
            walled = true;
        }
    }
    decode(j);
    return added;
}
} // namespace shoal
