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
inline Placed place(const Graph &g, int cell, int width) { return {cell, layout(g, width - cell % width)}; }
} // namespace shoal::patch
