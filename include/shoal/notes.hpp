#pragma once
#include "edit.hpp"
#include "loops.hpp"
#include "say.hpp"
#include <optional>
#include <iomanip>
#include <sstream>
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
    bool packed = false; // Heights are stated in the squares, so the row is one square tall.
    // A lane may also run round a loop. Then x counts squares along the loop.
    vector<int> path;
    int w = 1;
    Id trigger = 0; // Starts a note on a square whose glyph is an arrow.
    bool loop() const { return !path.empty(); }
    int at(int x) const { return loop() ? path[x] : y * w + x; }
    int where(int cell) const {
        if (!loop())
            return cell / w == y ? cell % w : -1;
        auto it = find(path.begin(), path.end(), cell);
        return it == path.end() ? -1 : int(it - path.begin());
    }
    int rows() const { return packed ? 1 : ceiling; }
    int tall(const Note &n) const { return packed ? 1 : n.h; }
};
// Nothing but lane values, which stay put when notes move.
inline bool isFree(const Cell &c) { return !c.p && c.g == ' ' && !c.action && !c.v[0]; }
inline bool isRelease(const Project &p, Id action) {
    return action && p.actions.count(action) && p.actions.at(action).op == "release";
}
inline bool begins(const Project &p, const Cell &c) { return c.g == '!' || opOf(p, c.action) == "trigger"; }
// What stays in a square when its note is lifted out: arrows, waits and lane values.
inline Cell bed(const Project &p, Cell c) {
    c.p = 0;
    c.v[0] = 0;
    if (c.g == '!')
        c.g = ' ';
    auto op = opOf(p, c.action);
    if (op == "release" || op == "trigger")
        c.action = 0;
    return c;
}
inline bool waits(const Project &p, int cell) {
    auto op = opOf(p, p.c[cell].action);
    return op == "sync" || op == "cue" || op == "meet";
}
// The squares that play a part when a fish swims over them: all its loop encloses, and any that say so.
inline vector<int> field(const Project &p, Id part) {
    auto own = enclose(p);
    vector<int> cells;
    for (int i = 0; i < p.w * p.h; i++)
        if (ranges::count(own.at[i], part) ||
            (p.c[i].action && opOf(p, p.c[i].action) == "play" && p.actions.at(p.c[i].action).args[0].reference == part))
            cells.push_back(i);
    return cells;
}
inline optional<Lane> readLoop(const Project &p, const Start &f, vector<int> path) {
    // Count from the last square where the fish waits, so step one follows the cue.
    for (size_t k = path.size(); k--;)
        if (waits(p, path[k]) && !waits(p, path[(k + 1) % path.size()])) {
            rotate(path.begin(), path.begin() + k, path.end());
            break;
        }
    Lane lane{f.id, f.ins, path[0] / p.w, 1, int(path.size())};
    lane.path = path;
    lane.w = p.w;
    lane.packed = true;
    for (auto &[id, a] : p.actions)
        if (a.op == "trigger" && !lane.trigger)
            lane.trigger = id;
    if (!lane.trigger)
        lane.trigger = p.actions.empty() ? 2 : p.actions.rbegin()->first + 2;
    if (p.c[path[0]].p)
        return {};
    for (int x = 1; x < lane.end;) {
        auto &c = p.c[path[x]];
        if (!c.p) {
            if (begins(p, c) || c.v[0])
                return {};
            ++x;
            continue;
        }
        if (!begins(p, c) || !c.v[0])
            return {};
        Note n{x, 1, c.v[0], c.p, false, int(lane.notes.size())};
        while (x + n.len < lane.end && p.c[path[x + n.len]].p == c.p && !begins(p, p.c[path[x + n.len]]))
            ++n.len;
        int after = x + n.len;
        n.release = after < lane.end && !p.c[path[after]].p && isRelease(p, p.c[path[after]].action);
        lane.notes.push_back(n);
        x = after;
    }
    if (lane.notes.empty())
        return {};
    int tallest = 1, steps = p.ins.count(f.ins) ? p.ins.at(f.ins).steps : 0;
    for (auto &n : lane.notes)
        tallest = max(tallest, n.h);
    lane.ceiling = min(64, max(tallest, steps ? steps : 8));
    return lane;
}
inline optional<Lane> read(const Project &p, Id id) {
    if (!p.starts.count(id))
        return {};
    auto &f = p.starts.at(id);
    if (f.ins) {
        auto way = route(p, f);
        if (way.closed && any_of(way.cells.begin(), way.cells.end(), [&](int i) { return i / p.w != f.pos / p.w; }))
            return readLoop(p, f, way.cells);
    }
    if (!f.ins || f.d != 0 || f.hx)
        return {};
    Lane lane{id, f.ins, f.pos / p.w, f.pos % p.w + 1, f.pos % p.w + 1};
    lane.w = p.w;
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
        if (lane.notes.empty())
            lane.packed = c.v[0];
        if (lane.packed != bool(c.v[0]))
            return {};
        Note n{x, 1, lane.packed ? c.v[0] : geo.at("h"), c.p, false, int(lane.notes.size())};
        // The whole shape must be a plain bar whose foot is on the lane.
        if (lane.packed)
            ;
        else if (geo.at("y") + n.h - 1 != lane.y || geo.at("a") != geo.at("w") * n.h ||
            geo.at("x") + geo.at("w") > lane.end)
            return {};
        while (x + n.len < lane.end && at(x + n.len).p == c.p && at(x + n.len).g == ' ')
            ++n.len;
        for (int k = 0; k < lane.tall(n); k++)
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
    if (lane.packed) {
        int steps = p.ins.count(lane.part) ? p.ins.at(lane.part).steps : 0;
        lane.ceiling = min(64, max(tallest, steps ? steps : 8));
        return lane;
    }
    vector<int> own(p.w);
    for (auto &n : lane.notes)
        fill_n(own.begin() + n.x, n.len, n.h);
    int k = 1;
    for (bool clear = true; clear && lane.y - k >= 0; k += clear) {
        for (int a = lane.first; a < lane.end; a++)
            clear &= own[a] > k || p.c[(lane.y - k) * p.w + a] == Cell{};
        for (auto &[other, s] : p.starts)
            clear &= s.pos / p.w != lane.y - k || s.pos % p.w < lane.first || s.pos % p.w >= lane.end;
        for (auto &[other, z] : p.ins)
            for (auto &c : z.lanes)
                clear &= c.slot || lane.y - k > c.y || lane.y - k <= c.y - c.h;
    }
    lane.ceiling = max(tallest, lane.y - k < 0 ? k : k - 1);
    return lane;
}
// The columns a part's lanes use: the ones its fish crosses.
inline pair<int, int> span(const Project &p, Id part) {
    for (auto &[id, f] : p.starts)
        if (f.ins == part) {
            if (auto lane = read(p, id))
                return {lane->first, lane->end};
            if (f.d == 0 && !f.hx)
                return {f.pos % p.w + 1, p.w};
        }
    return {0, p.w};
}
// The squares that can hold a part's stacked lanes, in the order its fish crosses them.
inline vector<int> track(const Project &p, Id part) {
    for (auto &[id, f] : p.starts)
        if (f.ins == part)
            if (auto lane = read(p, id); lane && lane->loop())
                return lane->path;
    auto [a, b] = span(p, part);
    int y = 0;
    for (auto &[id, f] : p.starts)
        if (f.ins == part) {
            y = f.pos / p.w;
            break;
        }
    for (auto &c : p.ins.at(part).lanes)
        if (c.slot)
            y = c.y;
    vector<int> cells;
    for (int x = a; x < b; x++)
        cells.push_back(y * p.w + x);
    return cells;
}
struct Spot {
    Id part = 0;
    int index = -1; // Which of the part's lanes.
};
inline Spot controlAt(const Project &p, int cell) {
    int x = cell % p.w, y = cell / p.w;
    for (auto &[id, z] : p.ins)
        for (int k = 0; k < int(z.lanes.size()); k++)
            if (z.lanes[k].slot) {
                auto cells = track(p, id);
                if (find(cells.begin(), cells.end(), cell) != cells.end())
                    return {id, k};
            } else if (y <= z.lanes[k].y && y > z.lanes[k].y - (z.lanes[k].slot ? 1 : z.lanes[k].h)) {
                auto [a, b] = span(p, id);
                if (x >= a && x < b)
                    return {id, k};
            }
    return {};
}
inline void setLevel(Grid &g, const Control &c, int cell, int level) {
    g.c[cell].v[c.slot] = uint8_t(clamp(level, 0, c.h));
}
inline void setBar(Grid &g, const Control &c, int x, int height) {
    if (c.slot) {
        g.c[c.y * g.w + x].v[c.slot] = uint8_t(clamp(height, 0, c.h));
        return;
    }
    for (int k = 0; k < c.h; k++) {
        auto &cell = g.c[(c.y - k) * g.w + x];
        cell.p = k >= height ? 0 : cell.p >= 2 ? cell.p : c.paint;
    }
}
// Whether every fish keeps to its own row, so that rows can move without any noticing.
inline bool rowsMayMove(const Project &p) {
    for (auto &[id, f] : p.starts)
        if (f.d % 2 || f.hx)
            return false;
    for (auto &c : p.c)
        if (string(">v<^/\\?_|*gp").find(c.g) != string::npos)
            return false;
    static const set<string> fixed{"paint", "erase", "hue",    "move",   "turn",  "clone", "mirror",
                                   "grow",  "shrink", "invert", "spawn", "heading"};
    for (auto &[id, a] : p.actions)
        if (fixed.count(a.op) || (a.op == "jump" && !a.args[1].kind.empty()))
            return false;
    return true;
}
// Stacks each part into one row: note heights, lane values and the sound's operators share the
// squares the notes are in. Then empty rows and columns go. What is heard does not change.
inline int pack(J &j) {
    auto p = decode(j);
    Grid g = p;
    int packed = 0;
    auto &all = j["instruments"];
    for (auto &z : all) {
        Id id = z.at("id");
        optional<Lane> row;
        int players = 0;
        for (auto &[who, f] : p.starts)
            if (f.ins == id) {
                ++players;
                row = read(p, who);
            }
        auto &ins = p.ins.at(id);
        if (players != 1 || !row || row->loop() || ins.lanes.size() > 7)
            continue;
        bool did = false;
        if (!row->packed) {
            Grid clear = p;
            for (auto &n : row->notes)
                for (int k = 0; k < n.h; k++)
                    for (int a = 0; a < n.len; a++)
                        g.c[(row->y - k) * p.w + n.x + a] = k ? Cell{} : g.c[row->y * p.w + n.x + a];
            for (auto &n : row->notes)
                for (int a = 0; a < n.len; a++)
                    g.c[row->y * p.w + n.x + a].v[0] = uint8_t(min(n.h, 64));
            did = true;
        }
        set<int> slots;
        for (auto &c : ins.lanes)
            slots.insert(c.slot);
        for (size_t k = 0; k < ins.lanes.size(); k++) {
            auto c = ins.lanes[k];
            if (c.slot)
                continue;
            auto to = c;
            for (to.slot = 1; slots.count(to.slot);)
                ++to.slot;
            slots.insert(to.slot);
            to.y = row->y;
            for (int x = row->first; x < row->end; x++) {
                setBar(g, to, x, patch::height(p, c, x));
                setBar(g, c, x, 0);
            }
            z["lanes"][k]["y"] = to.y;
            z["lanes"][k]["slot"] = to.slot;
            did = true;
        }
        if (ins.rows != 1 || ins.patch < 0) {
            Graph graph(ins.expr);
            if (patch::place(graph, row->y * p.w + row->first, p.w, 1).plan.h == 1) {
                z["patch"] = {row->first, row->y, 1};
                did = true;
            }
        }
        packed += did;
    }
    if (!packed)
        return 0;
    putCells(j, g);
    p = decode(j);
    if (!rowsMayMove(p))
        return packed;
    // Which rows hold something, and how far right anything reaches.
    vector<bool> used(p.h);
    int right = 0;
    auto mark = [&](int x, int y) {
        used[y] = true;
        right = max(right, x + 1);
    };
    for (int i = 0; i < p.w * p.h; i++)
        if (p.c[i] != Cell{})
            mark(i % p.w, i / p.w);
    for (auto &[id, f] : p.starts)
        mark(f.pos % p.w, f.pos / p.w);
    for (auto &[id, z] : p.ins) {
        if (z.patch >= 0) {
            auto plan = patch::place(Graph(z.expr), z.patch, p.w, z.rows).plan;
            for (int y = 0; y < plan.h && z.patch / p.w + y < p.h; y++)
                mark(z.patch % p.w + plan.w - 1, z.patch / p.w + y);
        }
        for (auto &c : z.lanes)
            for (int y = 0; y < (c.slot ? 1 : c.h); y++)
                mark(0, c.y - y);
    }
    for (auto &[id, a] : p.actions)
        if (a.op == "jump")
            used[mod(a.args[1].value.integer(), p.h)] = true;
    vector<int> to(p.h, -1);
    int h = 0, last = -1;
    for (int y = 0; y < p.h; y++) {
        bool keep = used[y];
        if (!keep && y + 1 < p.h && used[y + 1] && last >= 0) // Shapes that would touch stay apart.
            for (int x = 0; x < p.w; x++)
                keep |= p.c[last * p.w + x].p >= 2 && p.c[last * p.w + x].p == p.c[(y + 1) * p.w + x].p;
        if (!keep)
            continue;
        to[y] = h++;
        last = y;
    }
    // Columns may only go if every fish turns back before reaching them.
    int w = p.w;
    if (right < p.w) {
        bool returns = true;
        for (auto &[id, f] : p.starts) {
            bool back = false;
            for (int x = f.pos % p.w; x < right && !back; x++) {
                auto &c = p.c[f.pos / p.w * p.w + x];
                back = c.action && p.actions.at(c.action).op == "jump";
            }
            returns &= back && f.d == 0;
        }
        if (returns)
            w = right;
    }
    auto move = [&](J &y) { y = to[y.get<int>()]; };
    for (auto &c : j["grid"]["cells"])
        move(c[1]);
    for (auto &f : j["fish"])
        move(f["y"]);
    for (auto &z : all) {
        for (auto key : {"anchor", "patch"})
            if (z.contains(key))
                move(z[key][1]);
        if (z.contains("lanes"))
            for (auto &c : z["lanes"])
                move(c["y"]);
    }
    if (j.contains("actions"))
        for (auto &a : j["actions"])
            if (a["op"] == "jump")
                a["args"][1] = to[mod(a["args"][1].get<int>(), p.h)];
    j["grid"]["height"] = h;
    j["grid"]["width"] = w;
    decode(j);
    return packed;
}
// Bends every row that jumps back to its start into a ring of the same length, so parts and
// arrangement go round instead of across. Each step keeps its time. Nothing heard changes.
inline int bend(J &j) {
    J next = j;
    pack(next);
    auto p = decode(next);
    struct Ring {
        Id fish = 0;
        vector<int> from; // Squares in order. The last may be a # that hops the closing square.
        int around = 0, a = 0, b = 0, turn = 0, x = 0, y = 0;
    };
    const string why = "Only rows that jump back to their first square can bend, with nothing else on the grid";
    vector<Ring> rings;
    set<int> taken;
    set<Id> jumps;
    for (auto &[id, f] : p.starts) {
        check(f.d == 0 && !f.hx, why);
        Ring r{id};
        int y = f.pos / p.w, x = f.pos % p.w;
        bool back = false;
        for (; x < p.w && !back; x++) {
            auto &c = p.c[y * p.w + x];
            check(taken.insert(y * p.w + x).second, why);
            if (opOf(p, c.action) == "jump") {
                auto &a = p.actions.at(c.action).args;
                check(a[0].kind.empty() && a[1].kind.empty() && c.p == 0 && c.g == ' ' &&
                          p.at(a[0].value.integer(), a[1].value.integer()) == f.pos, why);
                jumps.insert(c.action);
                back = true;
            } else {
                auto op = opOf(p, c.action);
                check((c.g == ' ' || c.g == '!' || c.g == '#') &&
                          (op.empty() || op == "release" || op == "sync" || op == "signal"), why);
                if (c.g == '#') { // The next square is hopped over.
                    check(x + 2 < p.w && p.c[y * p.w + x + 1] == Cell{} &&
                              opOf(p, p.c[y * p.w + x + 2].action) == "jump", why);
                    taken.insert(y * p.w + ++x);
                    r.from.push_back(y * p.w + x - 1);
                    r.around = 1;
                } else
                    r.from.push_back(y * p.w + x);
            }
        }
        check(back, why);
        r.around += int(r.from.size());
        check(r.around >= 8 && r.around % 2 == 0, "A row needs an even number of steps to close into a ring");
        r.a = r.around / 4 + 1;
        r.b = r.around / 2 + 2 - r.a;
        // Turn the ring until no corner falls on a square that is already full.
        for (;; r.turn++) {
            check(r.turn < r.around, why);
            bool fine = true;
            for (int corner : {0, r.a - 1, r.a + r.b - 2, 2 * r.a + r.b - 3}) {
                int k = mod(corner - r.turn, r.around);
                if (k >= int(r.from.size())) {
                    fine = false;
                    break;
                }
                auto &c = p.c[r.from[k]];
                fine &= k != 0 && c.g != '#' && !(c.g == '!' && c.action);
            }
            if (fine)
                break;
        }
        rings.push_back(r);
    }
    for (int i = 0; i < p.w * p.h; i++)
        check(p.c[i] == Cell{} || taken.count(i), why);
    for (auto &[id, z] : p.ins) {
        check(z.patch < 0 || z.rows == 1, why);
        for (auto &c : z.lanes)
            check(c.slot, why);
    }
    check(!rings.empty(), why);
    int area = 0, width = 0;
    for (auto &r : rings)
        area += (r.a + 1) * (r.b + 1), width = max(width, r.a);
    width = max(width + 2, int(sqrt(area * 1.7)));
    int x = 1, y = 1, shelf = 0, right = 0;
    for (auto &r : rings) {
        if (x + r.a + 1 > width && x > 1)
            x = 1, y += shelf + 1, shelf = 0;
        r.x = x, r.y = y;
        x += r.a + 1;
        shelf = max(shelf, r.b);
        right = max(right, x);
    }
    Grid g;
    g.w = right;
    g.h = y + shelf + 1;
    check(g.w <= 512 && g.h <= 512, "The rings do not fit in a 512 by 512 grid");
    g.c.assign(g.w * g.h, {});
    Id trigger = p.actions.empty() ? 1 : p.actions.rbegin()->first + 1;
    bool used = false;
    map<int, int> to;
    for (auto &r : rings) {
        auto place = [&](int k) {
            int n = mod(k + r.turn, r.around), e = r.a - 1, s = r.b - 1;
            auto [dx, dy] = n < e ? pair{n, 0} : n < e + s ? pair{e, n - e} : n < 2 * e + s ? pair{2 * e + s - n, s} : pair{0, 2 * (e + s) - n};
            return (r.y + dy) * g.w + r.x + dx;
        };
        auto way = [&](int k) {
            int n = mod(k + r.turn, r.around), e = r.a - 1, s = r.b - 1;
            return n < e ? 0 : n < e + s ? 1 : n < 2 * e + s ? 2 : 3;
        };
        for (int k = 0; k < int(r.from.size()); k++) {
            auto c = p.c[r.from[k]];
            to[r.from[k]] = place(k);
            if (way(k) != way(k - 1)) {
                if (c.g == '!')
                    c.action = trigger, used = true;
                c.g = ">v<^"[way(k)];
            }
            g.c[place(k)] = c;
        }
        for (auto &f : next["fish"])
            if (f.at("id") == r.fish) {
                f["x"] = place(0) % g.w;
                f["y"] = place(0) / g.w;
                f["dir"] = string(1, "ESWN"[way(0)]);
            }
    }
    next["grid"]["width"] = g.w;
    next["grid"]["height"] = g.h;
    putCells(next, g);
    auto &acts = next["actions"];
    for (Id id : jumps)
        upsert(acts, id, J());
    if (used)
        upsert(acts, trigger, J{{"id", trigger}, {"op", "trigger"}, {"args", J::array()}});
    auto move = [&](J &v, int i) { v[0] = i % g.w, v[1] = i / g.w; };
    for (auto &z : next["instruments"]) {
        auto &ins = p.ins.at(z.at("id"));
        if (ins.anchor >= 0)
            move(z["anchor"], to.at(ins.anchor));
        if (ins.patch >= 0)
            move(z["patch"], to.at(ins.patch));
        if (z.contains("lanes"))
            for (auto &c : z["lanes"])
                c["y"] = z.contains("anchor") ? z["anchor"][1] : J(0);
    }
    decode(next);
    j = std::move(next);
    return int(rings.size());
}
// Makes a part in an empty rectangle: a loop of notes round its edge, with the sound inside for
// fish to play. The sound and its lanes are copied from like. Lanes whose slot is in inner go inside.
inline Id addLoop(J &j, int x, int y, int w, int h, const J &like, const set<int> &inner) {
    auto p = decode(j);
    check(w >= 5 && h >= 5, "A new part needs at least 5 by 5 squares");
    check(x >= 0 && y >= 0 && x + w <= p.w && y + h <= p.h, "The rectangle leaves the grid");
    set<int> used;
    for (int b = 0; b < h; b++)
        for (int a = 0; a < w; a++)
        {
            // Inside another loop is fine: its values stay, and the new part takes numbers that are free there.
            auto &c = p.c[(y + b) * p.w + x + a];
            check(!c.p && c.g == ' ' && !c.action && !c.v[0], "A new part needs empty squares");
            for (int k = 1; k < 8; k++)
                if (c.v[k])
                    used.insert(k);
        }
    for (auto &[id, f] : p.starts)
    {
        // A drifting fish may start inside the new loop, but not on its line.
        int fx = f.pos % p.w - x, fy = f.pos / p.w - y;
        bool in = fx >= 0 && fx < w && fy >= 0 && fy < h, edge = fx == 0 || fy == 0 || fx == w - 1 || fy == h - 1;
        check(!in || (f.drift && !edge), "A fish starts in this rectangle");
    }
    if (!p.travel.n) {
        // A grid with no sounds yet has no timing to upset.
        check(p.ins.empty(), "Set travel to 1/1 in Grid setup first, so each step takes time");
        j["settings"]["travel"] = {1, 1};
    }
    Id part = p.ins.empty() ? 1 : p.ins.rbegin()->first + 1, swimmer = p.starts.empty() ? 1 : p.starts.rbegin()->first + 1;
    Id next = p.actions.empty() ? 1 : p.actions.rbegin()->first + 1;
    auto action = [&](const string &op, J args) {
        for (auto &a : j["actions"])
            if (a.at("op") == op && a.at("args") == args)
                return a.at("id").get<Id>();
        upsert(j["actions"], next, J{{"id", next}, {"op", op}, {"args", args}});
        return next++;
    };
    Graph g(like.at("expr").get<string>());
    int steps = patch::steps(g);
    bool gated = g.source.find("(gate") != string::npos;
    vector<pair<int, int>> way;
    for (int a = 0; a < w - 1; a++)
        way.push_back({x + a, y});
    for (int b = 0; b < h - 1; b++)
        way.push_back({x + w - 1, y + b});
    for (int a = w - 1; a > 0; a--)
        way.push_back({x + a, y + h - 1});
    for (int b = h - 1; b > 0; b--)
        way.push_back({x, y + b});
    rotate(way.begin(), way.begin() + 2, way.end()); // It starts clear of a corner.
    int count = int(way.size());
    Grid grid = p;
    auto at = [&](int k) -> Cell & { return grid.c[way[mod(k, count)].second * p.w + way[mod(k, count)].first]; };
    auto heading = [&](int k) {
        int dx = way[mod(k + 1, count)].first - way[mod(k, count)].first, dy = way[mod(k + 1, count)].second - way[mod(k, count)].second;
        return dx > 0 ? 0 : dy > 0 ? 1 : dx < 0 ? 2 : 3;
    };
    for (int k = 0; k < count; k++)
        if (heading(k) != heading(k - 1))
            at(k).g = ">v<^"[heading(k)];
    set<int> taken;
    for (auto &[id, z] : p.ins)
        if (z.anchor >= 0)
            taken.insert(p.c[z.anchor].p);
    int paint = 8;
    while (paint < 19 && taken.count(paint))
        ++paint;
    int length = gated ? 3 : 1, anchor = -1;
    for (int k = 1, n = 0; k + length < count; k += 4, n++) {
        auto &head = at(k);
        if (head.g == ' ')
            head.g = '!';
        else
            head.action = action("trigger", J::array());
        for (int q = k; q < k + length; q++) {
            at(q).p = paint;
            at(q).v[0] = uint8_t(steps > 1 ? 1 + n * 3 % steps : 1);
        }
        if (gated)
            at(k + length).action = action("release", J::array());
        if (anchor < 0)
            anchor = way[k].second * p.w + way[k].first;
    }
    J lanes = J::array();
    vector<Control> fields;
    if (like.contains("lanes"))
        for (auto v : like.at("lanes")) {
            if (!v.value("slot", 0))
                continue;
            bool field = inner.count(v.at("slot").get<int>());
            int slot = 1;
            while (used.count(slot))
                ++slot;
            if (slot > 7) // Shared squares are full, so the new part keeps the numbers that fit.
                continue;
            used.insert(slot);
            v["slot"] = slot;
            v["y"] = way[0].second;
            lanes.push_back(v);
            if (field)
                fields.push_back({0, 0, 0, v.at("height").get<int>(), 2, 0, 1, v.at("slot").get<int>()});
        }
    int iw = w - 2, ih = h - 2, bands = max(0, int(fields.size()) - 1);
    for (int b = 0; b < ih; b++)
        for (int a = 0; a < iw; a++) {
            auto &c = grid.c[(y + 1 + b) * p.w + x + 1 + a];
            // Along the longer side the sound is split into patches. One more number spans them all.
            bool wide = iw >= ih;
            int along = wide ? a : b, across = wide ? b : a, run = wide ? iw : ih, depth = wide ? ih : iw;
            if (bands) {
                int r = min(bands - 1, along * bands / run), first = (r * run + bands - 1) / bands, last = first;
                while (last + 1 < run && min(bands - 1, (last + 1) * bands / run) == r)
                    ++last;
                double u = last > first ? double(along - first) / (last - first) : .5, t = depth > 1 ? double(across) / (depth - 1) : .5;
                double far = min(1., hypot(u - .5, t - .5) * 1.5), level = r % 3 == 0 ? 1 - far : r % 3 == 1 ? (u + t) / 2 : far;
                c.v[fields[r].slot] = uint8_t(clamp(1 + int(lround(level * (fields[r].h - 1))), 1, fields[r].h));
            }
            if (!fields.empty()) {
                auto &f = fields.back();
                c.v[f.slot] = uint8_t(clamp(1 + int(lround((along + .5) / run * (f.h - 1))), 1, f.h));
            }
        }
    putCells(j, grid);
    string name = like.value("name", "Part"), wanted = name;
    for (int n = 2; any_of(p.ins.begin(), p.ins.end(), [&](auto &z) { return z.second.name == wanted; }); n++)
        wanted = name + " " + to_string(n);
    J z = {{"id", part}, {"name", wanted}, {"expr", g.print()}, {"patch", {way[0].first, way[0].second, 1}}};
    if (anchor >= 0)
        z["anchor"] = {anchor % p.w, anchor / p.w};
    if (!lanes.empty())
        z["lanes"] = lanes;
    j["instruments"].push_back(z);
    j["fish"].push_back({{"id", swimmer}, {"x", way[0].first}, {"y", way[0].second}, {"dir", string(1, "ESWN"[heading(0)])}, {"instrument", part}});
    if (none_of(p.starts.begin(), p.starts.end(), [](auto &f) { return f.second.drift; }))
        j["fish"].push_back({{"id", swimmer + 1}, {"x", x + w / 2}, {"y", y + h / 2}, {"dir", {2, 1}}, {"rate", {4, 1}}, {"drift", true}, {"wake", true}});
    decode(j);
    return part;
}
// Gives one number of a sound a lane in the squares the part's notes are in. Nothing changes
// until a value is drawn there.
inline Control addLane(J &j, Id part, int node) {
    auto p = decode(j);
    auto &z = p.ins.at(part);
    Graph g(z.expr);
    check(patch::tunable(g, node), "This number is fixed while the sound plays");
    auto [op, arg] = patch::address(g, node);
    int last = -1;
    for (auto &[id, f] : p.starts)
        if (f.ins == part && last < 0) {
            auto lane = read(p, id);
            if (lane || (f.d == 0 && !f.hx))
                last = lane ? lane->y : f.pos / p.w;
        }
    check(last >= 0, "This part needs a fish swimming along a row or round a loop first");
    set<int> used, slots;
    if (z.anchor >= 0)
        used.insert(p.c[z.anchor].p);
    for (auto &c : z.lanes) {
        check(c.key() != pair(op, arg), "This number already has a lane");
        used.insert(c.paint);
    }
    // Loops may share squares, so a number already stated anywhere this part reaches is taken.
    auto reach = [&](Id id) {
        auto cells = track(p, id);
        auto inside = field(p, id);
        cells.insert(cells.end(), inside.begin(), inside.end());
        return cells;
    };
    auto mine = reach(part);
    set<int> squares(mine.begin(), mine.end());
    for (int i : mine)
        for (int k = 1; k < 8; k++)
            if (p.c[i].v[k])
                slots.insert(k);
    for (auto &[id, o] : p.ins) {
        if (none_of(o.lanes.begin(), o.lanes.end(), [](auto &c) { return c.slot; }))
            continue;
        auto theirs = reach(id);
        if (any_of(theirs.begin(), theirs.end(), [&](int i) { return squares.count(i); }))
            for (auto &c : o.lanes)
                if (c.slot)
                    slots.insert(c.slot);
    }
    check(slots.size() < 7, "These squares already hold seven lanes");
    Control c{op, arg, last, 16};
    for (c.slot = 1; slots.count(c.slot);)
        ++c.slot;
    int hue = z.anchor >= 0 && p.c[z.anchor].p >= 2 ? (p.c[z.anchor].p - 2) % 6 : 0;
    for (int k = 17; k >= 0; k--) { // Shades of the part's own colour win, so they are tried last.
        int paint = 2 + (hue + k / 3) % 6 + 6 * array{2, 0, 1}[k % 3];
        if (!used.count(paint))
            c.paint = paint;
    }
    double v = g.nodes[node].value;
    c.low = v ? v * .5 : 0;
    c.high = v ? v * 1.5 : 1;
    for (auto &i : j["instruments"])
        if (i.at("id") == part) {
            i["expr"] = g.print(); // Writes the operator numbers down, so the lane keeps its place.
            i["lanes"].push_back(J{{"op", op}, {"arg", arg}, {"y", c.y}, {"height", c.h},
                                   {"paint", c.paint}, {"low", c.low}, {"high", c.high}, {"slot", c.slot}});
        }
    decode(j);
    return c;
}
inline int noteAt(const Lane &lane, int x, int y) {
    if (lane.loop()) {
        x = x < 0 || x >= lane.w ? -1 : lane.where(y * lane.w + x);
        y = lane.y;
    }
    for (auto &n : lane.notes)
        if (x >= n.x && x < n.x + n.len && y <= lane.y && y > lane.y - lane.tall(n))
            return n.id;
    return -1;
}
inline optional<Lane> laneAt(const Project &p, int cell) {
    int x = cell % p.w, y = cell / p.w;
    for (auto &[id, f] : p.starts) {
        if (!f.ins)
            continue;
        auto lane = read(p, id);
        if (lane && lane->loop()) {
            if (lane->where(cell) >= 0)
                return lane;
            continue;
        }
        if (y > f.pos / p.w)
            continue;
        if (lane && x >= lane->first && x < lane->end && y <= lane->y && y > lane->y - lane->rows())
            return lane;
    }
    return {};
}
// The grid with this lane's own notes and their releases lifted out.
inline Grid cleared(const Project &p, const Lane &lane) {
    Grid g = p;
    if (lane.loop()) {
        for (int i : lane.path)
            g.c[i] = bed(p, g.c[i]);
        return g;
    }
    for (auto &n : lane.notes) {
        for (int k = 0; k < lane.tall(n); k++)
            for (int a = 0; a < n.len; a++) {
                auto &c = g.c[(lane.y - k) * p.w + n.x + a];
                auto keep = c.v;
                keep[0] = 0;
                c = {};
                c.v = keep;
            }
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
        if (lane.loop()) {
            for (int a = 0; a < n.len; a++)
                if (clear.c[lane.at(n.x + a)].p)
                    return false;
            auto &head = clear.c[lane.at(n.x)];
            if ((head.g != ' ' && head.action) || (n.release && clear.c[lane.at(after)].action))
                return false;
        }
        for (int k = 0; k < lane.tall(n) && !lane.loop(); k++)
            for (int a = 0; a < n.len; a++)
                if (!isFree(clear.c[(lane.y - k) * clear.w + n.x + a]))
                    return false;
        if (!lane.loop() && n.release && after < lane.end && !isFree(clear.c[lane.y * clear.w + after]))
            return false;
        // Bars that touch become one shape and read one height.
        if (i + 1 < v.size()) {
            auto &m = v[i + 1];
            if (m.x < after || (m.x == after && (n.release || (!lane.packed && (m.h != n.h || m.paint != n.paint)))))
                return false;
        }
    }
    return true;
}
inline Grid drawn(const Lane &lane, Grid g, const vector<Note> &v, Id release) {
    for (auto &n : v) {
        if (lane.loop()) {
            for (int a = 0; a < n.len; a++) {
                auto &c = g.c[lane.at(n.x + a)];
                c.p = n.paint;
                c.v[0] = uint8_t(n.h);
            }
            auto &head = g.c[lane.at(n.x)];
            if (head.g == ' ')
                head.g = '!';
            else
                head.action = lane.trigger;
            if (n.release)
                g.c[lane.at(n.x + n.len)].action = release;
            continue;
        }
        for (int k = 0; k < lane.tall(n); k++)
            for (int a = 0; a < n.len; a++) {
                auto &c = g.c[(lane.y - k) * g.w + n.x + a];
                c.p = n.paint;
                if (lane.packed)
                    c.v[0] = uint8_t(n.h);
            }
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
    if (lane.loop() && !p.actions.count(lane.trigger) &&
        any_of(v.begin(), v.end(), [&](auto &n) { return clear.c[lane.at(n.x)].g != ' '; }))
        upsert(j["actions"], lane.trigger, J{{"id", lane.trigger}, {"op", "trigger"}, {"args", J::array()}});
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
        z["anchor"] = {lane.at(to->x) % p.w, lane.at(to->x) / p.w};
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
            bool control, note = false;
        };
        vector<Path> paths{{i, 1, 0, true}};
        set<int> seen{i};
        vector<double> best;
        for (size_t k = 0; k < paths.size(); k++) {
            auto at = paths[k];
            auto [lo, hi] = taps.equal_range(at.node);
            for (auto t = lo; t != hi; ++t)
                if (seen.insert(t->second).second)
                    paths.push_back({t->second, at.scale, at.offset, at.control, at.note});
            auto [up, slot] = parent[at.node];
            if (up < 0)
                continue;
            auto &q = nodes[up];
            auto to = at;
            to.node = up;
            if (q.op == "note" && !at.note)
                to.note = true;
            else if (q.op == "glide" && !slot)
                ;
            else if (at.note && (q.op == "mul" || q.op == "add"))
                continue;
            else if (q.op == "mul" || q.op == "add") {
                int other = q.args[1 - slot];
                to.control = false;
                if (literal(other) && q.op == "mul")
                    to.scale *= nodes[other].value, to.offset *= nodes[other].value;
                else if (literal(other))
                    to.offset += nodes[other].value;
            } else if (q.op != "sequence" || !slot) {
                bool horn = (q.op == "xhorn" || q.op == "xsaw") && !slot && literal(q.args[1]);
                bool plain = !slot && (q.op == "wave" || q.op == "sawtooth" || q.op == "tri" || q.op == "fm" || q.op == "super" || q.op == "hollow" ||
                                       q.op == "tear" || q.op == "morph");
                plain |= slot == 1 && (q.op == "pluck" || q.op == "chime");
                if (!horn && (q.op != "xstring" || slot != 1) && !plain)
                    continue;
                vector<double> hz;
                for (size_t a = 1; a < n.args.size(); a++) {
                    double raw = nodes[n.args[a]].value * at.scale + at.offset,
                           byte = abs(raw * (at.control ? 1 : 64));
                    hz.push_back(horn              ? 440 * byte / abs(nodes[q.args[1]].value)
                                 : plain && at.note ? 440 * pow(2., (raw - 69) / 12)
                                 : plain ? abs(raw)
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
// A dial written in a sound's text gets squares to live on, if it has none yet.
inline int growDials(J &j) {
    int grown = 0;
    for (auto &z : j["instruments"]) { // A lane that has a dial takes its name and range from it.
        if (!z.contains("lanes"))
            continue;
        Graph g(z.at("expr").get<string>());
        for (auto &lane : z["lanes"])
            if (auto d = g.dial(patch::leaf(g, Control{lane.at("op").get<Id>(), lane.at("arg").get<int>()})))
                lane["name"] = d->name, lane["low"] = d->low, lane["high"] = d->high;
    }
    for (bool again = true; again;) {
        again = false;
        auto p = decode(j);
        for (auto &[id, z] : p.ins) {
            Graph g(z.expr);
            for (auto &d : g.dials) {
                auto key = patch::address(g, d.node);
                if (!patch::tunable(g, d.node) || any_of(z.lanes.begin(), z.lanes.end(), [&](auto &c) { return c.key() == key; }))
                    continue;
                try {
                    addLane(j, id, d.node);
                } catch (exception &) {
                    continue; // No room, or no fish yet. It stays a named number.
                }
                ++grown;
                again = true;
                break;
            }
            if (again)
                break;
        }
    }
    return grown;
}
// A lane's range lives in the sound's text when a dial is written there.
inline void setRange(J &instrument, int index, double low, double high) {
    auto &lane = instrument["lanes"][index];
    lane["low"] = low, lane["high"] = high;
    Graph g(instrument.at("expr").get<string>());
    int leaf = patch::leaf(g, Control{lane.at("op").get<Id>(), lane.at("arg").get<int>()});
    for (auto &d : g.dials)
        if (d.node == leaf) {
            auto text = [](double v) {
                ostringstream o;
                o.imbue(locale::classic());
                o << setprecision(15) << v;
                auto s = o.str();
                return s.find('e') == string::npos ? s : to_string(v);
            };
            d.lowText = text(low), d.highText = text(high);
            instrument["expr"] = g.print();
        }
}
} // namespace shoal::notes
