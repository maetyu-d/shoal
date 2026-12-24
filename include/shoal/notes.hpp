#pragma once
#include "edit.hpp"
#include <optional>
// Reads a row of painted bars as notes and writes edits back as ordinary cells.
// A lane is the row an instrument's fish swims east along. A note is a bar standing on
// that row with ! in its first cell. Its height is what (geo h) reads.
namespace shoal::notes {
struct Note {
    int x = 0, len = 1, h = 1, paint = 8;
    bool release = false; // The first cell after the bar lowers the gate.
    int id = -1;          // Index in the lane it was read from, or -1 when new.
    bool operator==(const Note &) const = default;
};
struct Lane {
    Id fish = 0, part = 0;
    int y = 0, first = 0, end = 0, ceiling = 1;
    bool bridge = false; // The cell at end is a # that may also hold a release.
    vector<Note> notes;
};
inline bool isRelease(const Project &p, Id action) {
    return action && p.actions.count(action) && p.actions.at(action).op == "release";
}
inline optional<Lane> read(const Project &p, Id id) {
    if (!p.starts.count(id))
        return {};
    auto &f = p.starts.at(id);
    if (!f.ins || f.d != 0 || f.hx)
        return {};
    Lane lane{id, f.ins, f.pos / p.w, f.pos % p.w + 1, f.pos % p.w + 1};
    auto at = [&](int x) -> const Cell & { return p.c[lane.y * p.w + x]; };
    int x = lane.first;
    while (x < p.w && at(x).p != 1 && (at(x).g == ' ' || at(x).g == '!') &&
           (!at(x).action || isRelease(p, at(x).action)))
        ++x;
    lane.end = x;
    lane.bridge = x < p.w && at(x).g == '#' && !at(x).p && (!at(x).action || isRelease(p, at(x).action));
    for (x = lane.first; x < lane.end;) {
        auto &c = at(x);
        if (!c.p) {
            if (c.g != ' ')
                return {};
            ++x;
            continue;
        }
        if (c.g != '!')
            return {};
        auto &geo = p.bodies[p.label[lane.y * p.w + x]].geo;
        Note n{x, 1, geo.at("h"), c.p, false, int(lane.notes.size())};
        // The whole shape must be a plain bar whose foot is on the lane.
        if (geo.at("y") + n.h - 1 != lane.y || geo.at("a") != geo.at("w") * n.h ||
            geo.at("x") + geo.at("w") > lane.end)
            return {};
        while (x + n.len < lane.end && at(x + n.len).p == c.p && at(x + n.len).g == ' ')
            ++n.len;
        for (int k = 0; k < n.h; k++)
            for (int a = 0; a < n.len; a++) {
                auto &z = p.c[(lane.y - k) * p.w + x + a];
                if (z.action || (z.g != ' ' && (k || a)))
                    return {};
            }
        int after = x + n.len;
        n.release = after < p.w && !at(after).p && isRelease(p, at(after).action);
        lane.notes.push_back(n);
        x = after;
    }
    if (lane.notes.empty())
        return {};
    // Bars may grow until one clear row remains below whatever is above.
    int tallest = 1;
    for (auto &n : lane.notes)
        tallest = max(tallest, n.h);
    vector<int> own(p.w);
    for (auto &n : lane.notes)
        fill_n(own.begin() + n.x, n.len, n.h);
    int k = 1;
    for (bool clear = true; clear && lane.y - k >= 0; k += clear) {
        for (int a = lane.first; a < lane.end; a++)
            clear &= own[a] > k || p.c[(lane.y - k) * p.w + a] == Cell{};
        for (auto &[other, s] : p.starts)
            clear &= s.pos / p.w != lane.y - k || s.pos % p.w < lane.first || s.pos % p.w >= lane.end;
    }
    lane.ceiling = max(tallest, lane.y - k < 0 ? k : k - 1);
    return lane;
}
inline int noteAt(const Lane &lane, int x, int y) {
    for (auto &n : lane.notes)
        if (x >= n.x && x < n.x + n.len && y <= lane.y && y > lane.y - n.h)
            return n.id;
    return -1;
}
inline optional<Lane> laneAt(const Project &p, int cell) {
    int x = cell % p.w, y = cell / p.w;
    for (auto &[id, f] : p.starts) {
        if (!f.ins || y > f.pos / p.w)
            continue;
        auto lane = read(p, id);
        if (lane && x >= lane->first && x < lane->end && y <= lane->y && y > lane->y - lane->ceiling)
            return lane;
    }
    return {};
}
// The grid with this lane's own notes and their releases lifted out.
inline Grid cleared(const Project &p, const Lane &lane) {
    Grid g = p;
    for (auto &n : lane.notes) {
        for (int k = 0; k < n.h; k++)
            for (int a = 0; a < n.len; a++)
                g.c[(lane.y - k) * p.w + n.x + a] = {};
        int after = lane.y * p.w + n.x + n.len;
        if (n.release && g.c[after].g != '#')
            g.c[after].action = 0;
    }
    return g;
}
inline bool fits(const Lane &lane, const Grid &clear, vector<Note> v) {
    sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.x < b.x; });
    for (size_t i = 0; i < v.size(); i++) {
        auto &n = v[i];
        int after = n.x + n.len;
        if (n.x < lane.first || n.len < 1 || n.h < 1 || n.h > lane.ceiling || after > lane.end ||
            (n.release && after == lane.end && !lane.bridge))
            return false;
        for (int k = 0; k < n.h; k++)
            for (int a = 0; a < n.len; a++)
                if (clear.c[(lane.y - k) * clear.w + n.x + a] != Cell{})
                    return false;
        if (n.release && after < lane.end && clear.c[lane.y * clear.w + after] != Cell{})
            return false;
        // Bars that touch become one shape and read one height.
        if (i + 1 < v.size()) {
            auto &m = v[i + 1];
            if (m.x < after || (m.x == after && (n.release || m.h != n.h || m.paint != n.paint)))
                return false;
        }
    }
    return true;
}
inline Grid drawn(const Lane &lane, Grid g, const vector<Note> &v, Id release) {
    for (auto &n : v) {
        for (int k = 0; k < n.h; k++)
            for (int a = 0; a < n.len; a++)
                g.c[(lane.y - k) * g.w + n.x + a].p = n.paint;
        g.c[lane.y * g.w + n.x].g = '!';
        if (n.release)
            g.c[lane.y * g.w + n.x + n.len].action = release;
    }
    return g;
}
inline Id releaseId(const Project &p) {
    for (auto &[id, a] : p.actions)
        if (a.op == "release")
            return id;
    return p.actions.empty() ? 1 : p.actions.rbegin()->first + 1;
}
// Writes the notes and carries the instrument's anchor along with the bar that held it.
inline void write(J &j, const Project &p, const Lane &lane, const vector<Note> &v) {
    check(!v.empty(), "A lane needs at least one note");
    auto clear = cleared(p, lane);
    check(fits(lane, clear, v), "No room for that note");
    Id release = releaseId(p);
    if (!p.actions.count(release) && any_of(v.begin(), v.end(), [](auto &n) { return n.release; }))
        upsert(j["actions"], release, J{{"id", release}, {"op", "release"}, {"args", J::array()}});
    putCells(j, drawn(lane, clear, v, release));
    for (auto &z : j["instruments"]) {
        if (!z.contains("anchor"))
            continue;
        int held = noteAt(lane, z.at("anchor").at(0), z.at("anchor").at(1));
        if (held < 0)
            continue;
        auto to = find_if(v.begin(), v.end(), [&](auto &n) { return n.id == held; });
        if (to == v.end())
            to = min_element(v.begin(), v.end(), [](auto &a, auto &b) { return a.x < b.x; });
        z["anchor"] = {to->x, lane.y};
    }
}
// Pitches a bar height selects, found by following (sequence (mul (geo h) 1/64) ...) tables
// to an oscillator's frequency input. Empty when height controls something else.
inline vector<vector<double>> tables(const Graph &g) {
    auto &nodes = g.nodes;
    vector<pair<int, int>> parent(nodes.size(), {-1, 0});
    multimap<int, int> taps;
    for (int i = 0; i < int(nodes.size()); i++) {
        for (int k = 0; k < int(nodes[i].args.size()); k++)
            parent[nodes[i].args[k]] = {i, k};
        if (nodes[i].op == "tap") {
            auto id = Id(nodes[nodes[i].args[0]].value);
            if (g.ids.count(id))
                taps.emplace(g.ids.at(id), i);
        }
    }
    auto literal = [&](int i) { return nodes[i].op.empty(); };
    vector<vector<double>> found;
    for (int i = 0; i < int(nodes.size()); i++) {
        auto &n = nodes[i];
        if (n.op != "sequence" || !all_of(n.args.begin() + 1, n.args.end(), literal))
            continue;
        auto &by = nodes[n.args[0]];
        if (by.op != "mul" || nodes[by.args[0]].op != "geo" ||
            nodes[nodes[by.args[0]].args[0]].text != "h" || !literal(by.args[1]) ||
            abs(nodes[by.args[1]].value * 64 - 1) > .001)
            continue;
        struct Path {
            int node;
            double scale, offset;
            bool control;
        };
        vector<Path> paths{{i, 1, 0, true}};
        set<int> seen{i};
        vector<double> best;
        for (size_t k = 0; k < paths.size(); k++) {
            auto at = paths[k];
            auto [lo, hi] = taps.equal_range(at.node);
            for (auto t = lo; t != hi; ++t)
                if (seen.insert(t->second).second)
                    paths.push_back({t->second, at.scale, at.offset, at.control});
            auto [up, slot] = parent[at.node];
            if (up < 0)
                continue;
            auto &q = nodes[up];
            auto to = at;
            to.node = up;
            if (q.op == "mul" || q.op == "add") {
                int other = q.args[1 - slot];
                to.control = false;
                if (literal(other) && q.op == "mul")
                    to.scale *= nodes[other].value, to.offset *= nodes[other].value;
                else if (literal(other))
                    to.offset += nodes[other].value;
            } else if (q.op != "sequence" || !slot) {
                bool horn = (q.op == "xhorn" || q.op == "xsaw") && !slot && literal(q.args[1]);
                if (!horn && (q.op != "xstring" || slot != 1) && (q.op != "wave" || slot))
                    continue;
                vector<double> hz;
                for (size_t a = 1; a < n.args.size(); a++) {
                    double raw = nodes[n.args[a]].value * at.scale + at.offset,
                           byte = abs(raw * (at.control ? 1 : 64));
                    hz.push_back(horn              ? 440 * byte / abs(nodes[q.args[1]].value)
                                 : q.op == "wave" ? abs(raw)
                                                  : 55 * (byte + 1));
                }
                // A sub-oscillator shares the table. The higher voice names the note.
                if (best.empty() || hz[0] > best[0])
                    best = hz;
                continue;
            }
            if (seen.insert(up).second)
                paths.push_back(to);
        }
        if (!best.empty())
            found.push_back(best);
    }
    return found;
}
inline string name(const vector<vector<double>> &tables, int height) {
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    set<int> keys;
    for (auto &t : tables) {
        double hz = t[height % t.size()];
        if (hz > 8 && hz < 20000)
            keys.insert(int(lround(69 + 12 * log2(hz / 440))));
    }
    string s;
    for (int k : keys)
        s += (s.empty() ? "" : " ") + string(names[k % 12]) + to_string(k / 12 - 1);
    return s;
}
} // namespace shoal::notes
