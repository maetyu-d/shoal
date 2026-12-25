#pragma once
#include "core.hpp"
// One rule joins notes and sound: a loop owns every square it encloses.
// A fish with an instrument that follows arrows back to where it began is a loop. A drifting
// fish on a square inside it plays it. Loops inside loops are all played at once.
namespace shoal::notes {
inline string opOf(const Project &p, Id action) {
    return action && p.actions.count(action) ? p.actions.at(action).op : "";
}
// The squares a fish visits in order while nothing leaves its way to chance.
struct Route {
    vector<int> cells;
    bool closed = false; // It comes back to the first square.
};
inline Route route(const Project &p, Start f) {
    Route r;
    set<int> seen;
    while (r.cells.size() < 1024) {
        if (!seen.insert(f.pos).second) {
            r.closed = f.pos == r.cells[0];
            break;
        }
        r.cells.push_back(f.pos);
        auto &c = p.c[f.pos];
        auto arrow = string(">v<^").find(c.g);
        if (arrow == string::npos && c.g != ' ' && c.g != '!' && c.g != '#')
            break;
        if (arrow != string::npos)
            f.face(int(arrow));
        auto op = opOf(p, c.action);
        if (op == "heading") {
            auto &a = p.actions.at(c.action).args;
            if (!a[0].kind.empty() || !a[1].kind.empty())
                break;
            f.aim(a[0].value.integer(), a[1].value.integer());
        } else if (!op.empty() && op != "release" && op != "trigger" && op != "sync" && op != "cue" && op != "meet" && op != "signal")
            break;
        int i = f.ahead(p, f.pos, c.g == '#' ? 2 : 1);
        if (i < 0 || p.c[i].p == 1)
            break;
        f.pos = i;
    }
    return r;
}
// What each loop encloses.
struct Owned {
    vector<vector<Id>> at;    // The parts that own each square, innermost first.
    map<Id, int> middle;      // The note step that leaves a fish straight, or 0 for a part with one step.
    map<Id, int> home;        // Fish to the square its loop starts from.
    bool drifting = false;    // With a drifting fish about, a loop waits to be visited.
};
inline Owned enclose(const Project &p) {
    Owned o;
    o.at.resize(size_t(p.w) * p.h);
    vector<pair<int, Id>> order; // Area, so that the smallest loop comes first.
    map<Id, vector<int>> inside;
    for (auto &[id, f] : p.starts) {
        o.drifting |= f.drift;
        if (!f.ins || f.drift || inside.count(f.ins))
            continue;
        auto r = route(p, f);
        if (!r.closed || r.cells.size() < 8)
            continue;
        int n = int(r.cells.size()), l = p.w, t = p.h, right = 0, b = 0, low = 0, high = 0;
        bool whole = true; // A loop that leaves one edge and returns by the other encloses nothing.
        vector<char> on(o.at.size());
        for (int k = 0; k < n; k++) {
            int a = r.cells[k], c = r.cells[(k + 1) % n], x = a % p.w, y = a / p.w;
            whole &= abs(c % p.w - x) <= 2 && abs(c / p.w - y) <= 2;
            l = min(l, x), right = max(right, x), t = min(t, y), b = max(b, y);
            on[a] = 1;
            if (int h = p.c[a].p >= 2 ? p.c[a].v[0] : 0)
                low = low ? min(low, h) : h, high = max(high, h);
        }
        if (!whole)
            continue;
        vector<int> cells;
        for (int y = t + 1; y < b; y++)
            for (int x = l + 1; x < right; x++) {
                if (on[y * p.w + x])
                    continue;
                bool in = false;
                for (int k = 0; k < n; k++) {
                    int a = r.cells[k], c = r.cells[(k + 1) % n], y1 = a / p.w, y2 = c / p.w;
                    if ((y1 > y) != (y2 > y) && x < a % p.w + double(y - y1) * (c % p.w - a % p.w) / (y2 - y1))
                        in = !in;
                }
                if (in)
                    cells.push_back(y * p.w + x);
            }
        if (cells.empty())
            continue;
        o.home[id] = f.pos;
        o.middle[f.ins] = low == high ? 0 : (low + high + 1) / 2;
        order.push_back({int(cells.size()), f.ins});
        inside[f.ins] = std::move(cells);
    }
    sort(order.begin(), order.end());
    for (auto &[area, part] : order)
        for (int i : inside[part])
            o.at[i].push_back(part);
    return o;
}
} // namespace shoal::notes
