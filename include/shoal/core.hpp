#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
namespace shoal {
using namespace std;
using Id = uint32_t;
using I = int64_t;
using U = uint64_t;
inline void check(bool b, string s = "E_RANGE") {
    if (!b)
        throw runtime_error(s);
}
inline int mod(I x, int n) {
    return (x % n + n) % n;
}
inline string boundary(int a, int b) {
    static string ops[] = {"continue", "push",  "add",  "trigger", "sub",   "drop",
                           "wait",     "dup",   "mul",  "bind",    "div",   "swap",
                           "rest",     "store", "read", "release", "paint", "rot"};
    return a < 2 || b < 2 ? "continue" : ops[mod(b - a, 6) + 6 * mod((b - 2) / 6 - (a - 2) / 6, 3)];
}
inline unsigned rgb(int p) {
    static unsigned base[] = {0xff2416, 0xffd600, 0x00c853, 0x00cfff, 0x244bff, 0xef00ac};
    if (p < 2)
        return p ? 0 : 0xffffff;
    unsigned r = 0;
    for (int k : {0, 8, 16}) {
        unsigned c = base[(p - 2) % 6] >> k & 255;
        r |= (p < 8 ? (60 * c + 50) / 100 : p < 14 ? c : (72 * c + 7190) / 100) << k;
    }
    return r;
}
using Geo = map<string, int>;
struct Cell {
    int p = 0;
    char g = ' ';
    Id action = 0;
    // Values stacked in the square. The first is a stated height, which (geo h) reads in place
    // of the shape's own. The rest are for lanes. Zero means nothing is stated.
    array<uint8_t, 8> v{};
    bool operator==(const Cell &) const = default;
};
struct Body {
    vector<int> cells;
    Geo geo;
    Id anchor = 0;
};
struct Grid {
    int w = 64, h = 64;
    bool wx = true, wy = true;
    vector<Cell> c = vector<Cell>(4096);
    vector<int> label;
    vector<Body> bodies;
    int at(I x, I y, bool wrap = true) const {
        if (wrap && wx)
            x = mod(x, w);
        if (wrap && wy)
            y = mod(y, h);
        return x < 0 || x >= w || y < 0 || y >= h ? -1 : y * w + x;
    }
    int step(int i, int d, int n = 1, bool wrap = false) const {
        static int dx[] = {1, 0, -1, 0}, dy[] = {0, 1, 0, -1};
        return at(i % w + n * dx[d], i / w + n * dy[d], wrap);
    }
    void scan() {
        label.assign(w * h, -1);
        bodies.clear();
        for (int i = 0; i < w * h; i++)
            if (c[i].p >= 2 && label[i] < 0) {
                int id = bodies.size(), l = w, r = 0, t = h, b = 0, p = 0;
                auto &z = bodies.emplace_back();
                z.cells.push_back(i);
                label[i] = id;
                for (size_t k = 0; k < z.cells.size(); k++) {
                    int j = z.cells[k], x = j % w, y = j / w;
                    l = min(l, x);
                    r = max(r, x);
                    t = min(t, y);
                    b = max(b, y);
                    for (int d = 0; d < 4; d++) {
                        int a = step(j, d);
                        if (a < 0 || c[a].p != c[i].p)
                            p++;
                        else if (label[a] < 0) {
                            label[a] = id;
                            z.cells.push_back(a);
                        }
                    }
                }
                int holes = 0;
                if (r - l >= 2 && b - t >= 2 && int(z.cells.size()) < (r - l + 1) * (b - t + 1)) {
                    set<int> seen;
                    for (int y = t; y <= b; y++)
                        for (int x = l; x <= r; x++) {
                            int a = at(x, y);
                            if (label[a] == id || !seen.insert(a).second)
                                continue;
                            vector<int> q{a};
                            bool inside = true;
                            for (size_t k = 0; k < q.size(); k++)
                                for (int d = 0; d < 4; d++) {
                                    int j = step(q[k], d);
                                    if (j < 0 || j % w < l || j % w > r || j / w < t || j / w > b)
                                        inside = false;
                                    else if (label[j] != id && seen.insert(j).second)
                                        q.push_back(j);
                                }
                            holes += inside;
                        }
                }
                z.geo = {{"first", i},     {"a", int(z.cells.size())}, {"x", l}, {"y", t},
                         {"w", r - l + 1}, {"h", b - t + 1},           {"p", p}, {"o", holes}};
            }
        for (auto &z : bodies) {
            set<int> s;
            for (int i : z.cells)
                for (int d = 0; d < 4; d++) {
                    int j = step(i, d);
                    if (j >= 0 && label[j] >= 0 && label[j] != label[i])
                        s.insert(label[j]);
                }
            z.geo["n"] = s.size();
        }
    }
};
// Rows of the grid that set one number of a sound. A bar's height in a column gives the value
// while the part's fish is in that column. An empty column leaves the number as it was.
struct Control {
    Id op = 0;
    int arg = 0;
    int y = 0, h = 4, paint = 2; // y is the bottom row.
    double low = 0, high = 1;
    int slot = 0; // Zero reads painted rows. Otherwise the values are stacked in row y's squares.
    string name{}; // What it does to the sound, in plain words. Optional.
    pair<Id, int> key() const { return {op, arg}; }
    double value(int height) const { return h < 2 ? high : low + (high - low) * (height - 1) / (h - 1); }
    bool operator==(const Control &) const = default;
};
struct Ins {
    string name, expr;
    int anchor = -1;
    int patch = -1; // Top-left cell of the sound when it is shown on the grid.
    int rows = 0;   // The sound continues in another column after this many rows.
    vector<Control> lanes;
    int steps = 0; // How many heights the sound tells apart. Worked out from expr.
};
struct V {
    int n = 0, d = 1;
    char type = 'i';
    double real() const { return double(n) / d; }
    int integer() const {
        check(type == 'i', "E_TYPE");
        return n;
    }
    static V ratio(I n, I d = 1, char kind = 'r') {
        check(d != 0, "E_DIV_ZERO");
        if (d < 0)
            n = -n, d = -d;
        auto g = gcd(n, d);
        n /= g;
        d /= g;
        check(n >= INT32_MIN && n <= INT32_MAX && d <= INT32_MAX);
        return {int(n), int(d), kind};
    }
    static V fixed(double x) {
        return {int(clamp(x * 65536., double(INT32_MIN), double(INT32_MAX))), 65536, 'f'};
    }
    bool operator==(const V &) const = default;
};
inline V calc(string op, V a, V b, bool small = false) {
    if (a.type == 'f' || b.type == 'f') {
        double x = V::fixed(a.real()).real(), y = V::fixed(b.real()).real();
        check(op != "div" || y, "E_DIV_ZERO");
        return V::fixed(op == "div" ? x / y : op == "mul" ? x * y : op == "add" ? x + y : x - y);
    }
    I x = a.n, y = b.n, u = a.d, v = b.d;
    if (op == "div")
        return V::ratio(x * v, u * y);
    I n = op == "mul" ? x * y : x * v + (op == "add" ? 1 : -1) * y * u;
    if (a.type == 'i' && b.type == 'i')
        return V::ratio(small ? mod(n + 128, 256) - 128 : n, 1, 'i');
    return V::ratio(n, u * v);
}
inline Id randomWord(Id &x) {
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}
struct Arg {
    string kind, key;
    V value;
    Id reference = 0;
};
struct Action {
    string op;
    vector<Arg> args;
};
struct Start {
    Id id = 0;
    int pos = 0, d = 0;
    Id ins = 0;
    vector<V> stack;
    array<V, 256> reg{};
    V rate{1};
    // Cells across and down for a slanted heading. Both are zero when d alone says where to go,
    // otherwise d holds the nearest of the four. Slip is how far the path lags the true line.
    int hx = 0, hy = 0, slip = 0;
    // A drifting fish passes over notes, arrows and colours. Only play, heading and walls touch it.
    bool drift = false;
    // A drifting fish with a wake carries each square's lane values on to the next square it plays.
    bool wake = false;
    void face(int to) {
        d = to;
        hx = hy = slip = 0;
    }
    void aim(int x, int y) {
        check((x || y) && abs(I(x)) <= 512 && abs(I(y)) <= 512, "E_TYPE heading");
        int g = gcd(x, y);
        x /= g;
        y /= g;
        if (!x || !y)
            face(x ? (x < 0) * 2 : 1 + (y < 0) * 2);
        else if (x != hx || y != hy) {
            d = abs(x) >= abs(y) ? (x < 0) * 2 : 1 + (y < 0) * 2;
            hx = x;
            hy = y;
            slip = 0;
        }
    }
    // Clockwise quarter turns.
    void turn(int quarters) {
        if (!hx)
            d = (d + quarters) % 4;
        else
            for (; quarters > 0; quarters--)
                aim(-hy, hx);
    }
    // Turns by sixteenths of a circle, clockwise when positive.
    void veer(int by) {
        static const int way[16][2] = {{1, 0},  {2, 1},   {1, 1},   {1, 2},   {0, 1},  {-1, 2}, {-1, 1}, {-2, 1},
                                       {-1, 0}, {-2, -1}, {-1, -1}, {-1, -2}, {0, -1}, {1, -2}, {1, -1}, {2, -1}};
        static const int straight[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
        double x = hx ? hx : straight[d][0], y = hx ? hy : straight[d][1], best = -2;
        int at = 0;
        for (int k = 0; k < 16; k++) {
            double c = (x * way[k][0] + y * way[k][1]) / sqrt((x * x + y * y) * (way[k][0] * way[k][0] + way[k][1] * way[k][1]));
            if (c > best + 1e-9)
                best = c, at = k;
        }
        at = mod(at + by, 16);
        aim(way[at][0], way[at][1]);
    }
    // The cell n steps on, or -1 past an edge. A step is one cell along the longer axis.
    int ahead(const Grid &g, int from, int n = 1) {
        if (!hx)
            return g.step(from, d, n, true);
        int ax = abs(hx), ay = abs(hy), sx = hx < 0 ? -1 : 1, sy = hy < 0 ? -1 : 1;
        int longer = max(ax, ay), shorter = min(ax, ay);
        I x = from % g.w, y = from / g.w;
        while (n-- > 0) {
            slip += shorter;
            bool both = 2 * slip >= longer;
            if (both)
                slip -= longer;
            x += ax >= ay || both ? sx : 0;
            y += ay >= ax || both ? sy : 0;
        }
        return g.at(x, y);
    }
};
// A recorded sound kept in the project, one channel.
struct Sound {
    int rate = 48000;
    shared_ptr<const vector<float>> data;
};
struct Project : Grid {
    int bpm = 120, units = 4;
    Id seed = 1;
    double gain = .125, room = .8; // Room is the size of the shared room, from 0 to 1.
    bool small = false;
    V travel;
    map<Id, Action> actions;
    map<Id, Ins> ins;
    map<Id, Start> starts;
    map<string, Sound> sounds;
    void rebuild() {
        scan();
        for (auto &[id, z] : ins)
            if (z.anchor >= 0) {
                int a = label.at(z.anchor);
                check(a >= 0 && !bodies[a].anchor, "E_ANCHOR");
                bodies[a].anchor = id;
            }
        for (auto a : c)
            check(a.p != 1 || (a.g == ' ' && !a.action), "E_PAINT");
    }
};
} // namespace shoal
