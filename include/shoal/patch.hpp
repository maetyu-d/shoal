#pragma once
#include "dsp.hpp"
// Lays an instrument out in grid cells. One row per operator, indented by depth, with its
// numbers beside it. The instrument's text stays the source. The layout is derived from it.
namespace shoal::patch {
struct Token {
    int x = 0, y = 0, w = 1, node = 0;
    char kind = 'o'; // o operator, v number, f fixed word, + an input continued on a later row
};
struct Layout {
    int w = 0, h = 1; // Row zero is the title.
    vector<Token> tokens;
    const Token *at(int x, int y) const {
        for (auto &t : tokens)
            if (t.y == y && x >= t.x && x < t.x + t.w)
                return &t;
        return nullptr;
    }
};
inline constexpr int widest = 26, narrowest = 14;
inline bool isNumber(const Node &n) { return n.op.empty() && !n.text.empty(); }
// Words, and operators such as (tap 901) or (geo h), read as a single token.
inline bool isInline(const Graph &g, int i) {
    auto &n = g.nodes[i];
    if (n.op == "field" || n.args.empty())
        return !isNumber(n);
    return n.args.size() == 1 && (n.op == "tap" || n.op == "feed" || n.op == "geo" || n.op == "reg");
}
inline string label(const Graph &g, int i) {
    auto &n = g.nodes[i];
    if (n.op.empty() || n.op == "field")
        return n.text;
    return isInline(g, i) && !n.args.empty() ? n.op + " " + g.nodes[n.args[0]].text : n.op;
}
inline Layout layout(const Graph &g, int room = widest) {
    Layout out;
    out.w = clamp(room, narrowest, widest);
    auto row = [&](auto &self, int i, int depth) -> void {
        int indent = min(depth, out.w > 20 ? 6 : 2), x = indent, y = out.h++;
        auto put = [&](int node, int w, char kind) {
            if (x + w > out.w) {
                x = indent + 1;
                y = out.h++;
            }
            out.tokens.push_back({x, y, w, node, kind});
            x += w;
        };
        put(i, 5, 'o');
        vector<int> later;
        for (int a : g.nodes[i].args)
            if (isNumber(g.nodes[a]))
                put(a, 3, 'v');
            else if (isInline(g, a))
                put(a, 3, 'f');
            else {
                put(a, 1, '+');
                later.push_back(a);
            }
        for (int a : later)
            self(self, a, depth + 1);
    };
    row(row, 0, 0);
    return out;
}
// Numbers that name something or size memory stay fixed while a voice sounds.
inline bool tunable(const Graph &g, int leaf) {
    if (leaf < 0 || leaf >= int(g.nodes.size()) || !isNumber(g.nodes[leaf]))
        return false;
    for (auto &n : g.nodes)
        for (size_t k = 0; k < n.args.size(); k++)
            if (n.args[k] == leaf)
                return n.op != "tap" && n.op != "feed" && n.op != "reg" && n.op != "meter" &&
                       n.op != "anchor" &&
                       !((n.op == "delay" || n.op == "comb") && k + 1 == n.args.size());
    return false;
}
struct Placed {
    int cell = -1;
    Layout plan;
    const Token *at(int w, int i) const {
        return plan.at(i % w - cell % w, i / w - cell / w);
    }
    bool covers(int w, int i) const {
        int x = i % w - cell % w, y = i / w - cell / w;
        return x >= 0 && x < plan.w && y >= 0 && y < plan.h;
    }
};
inline Placed place(const Graph &g, int cell, int width, int rows = 0) {
    int room = width - cell % width;
    Placed out{cell, layout(g, room)};
    auto &plan = out.plan;
    if (rows == 1) { // One square per operator, so a sound can share a row with its notes.
        erase_if(plan.tokens, [](auto &t) { return t.kind != 'o'; });
        for (int k = 0; auto &t : plan.tokens) {
            t.x = k % room;
            t.y = k++ / room;
            t.w = 1;
        }
        int n = int(plan.tokens.size());
        plan.w = min(n, room);
        plan.h = (n + room - 1) / room;
        return out;
    }
    if (rows < 2 || plan.h <= rows)
        return out;
    auto columns = [&] { return (plan.h - 1 + rows - 2) / (rows - 1); };
    while (columns() * (plan.w + 1) - 1 > room)
        ++rows;
    int wide = columns() * (plan.w + 1) - 1;
    for (auto &t : plan.tokens) {
        int k = t.y - 1;
        t.x += k / (rows - 1) * (plan.w + 1);
        t.y = 1 + k % (rows - 1);
    }
    plan.w = wide;
    plan.h = min(plan.h, rows);
    return out;
}
// The node a lane sets, or -1 when the sound no longer has that number.
inline int leaf(const Graph &g, const Control &c) {
    auto it = g.ids.find(c.op);
    if (it == g.ids.end() || c.arg < 0 || c.arg >= int(g.nodes[it->second].args.size()))
        return -1;
    int i = g.nodes[it->second].args[c.arg];
    return tunable(g, i) ? i : -1;
}
inline pair<Id, int> address(const Graph &g, int leaf) {
    for (auto &n : g.nodes)
        for (size_t k = 0; k < n.args.size(); k++)
            if (n.args[k] == leaf)
                return {n.id, int(k)};
    return {0, 0};
}
// The level a square states for a stacked lane.
inline int level(const Grid &g, const Control &c, int cell) { return min(int(g.c[cell].v[c.slot]), c.h); }
// The longest list a height picks from.
inline int steps(const Graph &g) {
    int most = 0;
    for (auto &n : g.nodes) {
        if (n.op != "sequence")
            continue;
        auto &by = g.nodes[n.args[0]];
        for (int a : by.args)
            if (g.nodes[a].op == "geo" && g.nodes[g.nodes[a].args[0]].text == "h")
                most = max(most, int(n.args.size()) - 1);
    }
    return most;
}
// How tall the bar in a column is.
inline int height(const Grid &g, const Control &c, int x) {
    if (c.slot)
        return min(int(g.c[c.y * g.w + x].v[c.slot]), c.h);
    int k = 0;
    while (k < c.h && g.c[(c.y - k) * g.w + x].p >= 2)
        ++k;
    return k;
}
} // namespace shoal::patch
