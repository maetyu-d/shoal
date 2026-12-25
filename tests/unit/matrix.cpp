#include <cstring>
#include <shoal/nesting.hpp>
#include <shoal/edit.hpp>
#include <shoal/engine.hpp>
#include <shoal/notes.hpp>
#include <iostream>
#include <random>
using namespace shoal;
template <class Fn> void rejects(Fn f) {
    try {
        f();
    } catch (const exception &) {
        return;
    }
    throw runtime_error("expected failure");
}
void noteTests() {
    auto j = load("../../examples/SpringTideBands.shoal");
    auto p = decode(j);
    auto lane = [&](Id id) { return notes::read(p, id); };
    size_t counts[] = {16, 9, 31, 61, 20, 4, 4, 11, 19, 15, 1, 1};
    for (Id id = 1; id <= 12; id++) {
        check(bool(lane(id)) && lane(id)->notes.size() == counts[id - 1], "Lane notes");
        // Writing the notes back unchanged reproduces every cell.
        auto same = j;
        notes::write(same, p, *lane(id), lane(id)->notes);
        check(decode(same).c == p.c && same["instruments"] == j["instruments"], "Lane round trip");
    }
    check(!lane(101), "Timeline is not a lane");
    auto cross = decode(load("../../examples/Crosscurrent.shoal"));
    check(!notes::read(cross, 1) && !notes::read(cross, 2), "Free grids are not lanes");
    auto bass = *lane(5);
    check(bass.notes[0].release && !lane(1)->notes[0].release, "Release markers");
    check(bass.ceiling == 7 && lane(1)->ceiling == 1 && lane(2)->ceiling == 2, "Lane ceiling");
    auto names = [&](Id id, int h) { return notes::name(notes::tables(Graph(p.ins.at(id).expr)), h); };
    check(names(5, 3) == "A1" && names(5, 1) == "F1" && names(5, 4) == "C2", "Bass names");
    check(names(8, 7) == "E5" && names(8, 6) == "D5" && names(8, 3) == "A4", "Lead names");
    check(names(6, 1) == "A3 C4 E4" && names(6, 2) == "A3 C4 F4", "Chord names");
    check(names(10, 1) == "A4" && names(2, 1).empty() && names(4, 1).empty(), "Other names");
    // Lengthen, move and raise the first note. Its markers and the anchor follow.
    auto v = bass.notes;
    v[0].x += 1;
    v[0].len = 2;
    v[0].h = 5;
    auto next = j;
    notes::write(next, p, bass, v);
    auto q = decode(next);
    auto at = [&](int x) { return q.c[bass.y * q.w + x]; };
    check(at(1) == Cell{} && at(2).g == '!' && at(3).p == at(2).p && !at(4).p && at(4).action,
          "Markers follow");
    check(q.ins.at(5).anchor == bass.y * q.w + 2 && q.bodies[q.label[bass.y * q.w + 2]].geo.at("h") == 5,
          "Anchor follows");
    check(notes::read(q, 5)->notes.size() == bass.notes.size(), "Lane survives");
    // Deleting the anchored note moves the anchor to the first remaining one.
    v = bass.notes;
    v.erase(v.begin());
    next = j;
    notes::write(next, p, bass, v);
    check(decode(next).ins.at(5).anchor == bass.y * p.w + v[0].x, "Anchor after delete");
    rejects([&] { notes::write(next, p, bass, {}); });
    auto clear = notes::cleared(p, bass);
    v = bass.notes;
    v[0].len = v[1].x - v[0].x;
    check(!notes::fits(bass, clear, v), "Release needs a gap");
    v = bass.notes;
    v[0].h = bass.ceiling + 1;
    check(!notes::fits(bass, clear, v), "Too tall");
    v = bass.notes;
    v.back().x = bass.end - v.back().len;
    check(bass.bridge && notes::fits(bass, clear, v), "Release on the last cell");
    // Random edits always leave a lane that reads back as written.
    mt19937 random(3);
    for (Id id : {3, 4, 5, 8, 9, 10}) {
        auto doc = j;
        for (int k = 0; k < 60; k++) {
            auto now = decode(doc);
            auto l = *notes::read(now, id);
            auto w = l.notes;
            auto &n = w[random() % w.size()];
            n.x += int(random() % 5) - 2;
            n.len = max(1, n.len + int(random() % 3) - 1);
            n.h = 1 + int(random() % l.ceiling);
            if (!notes::fits(l, notes::cleared(now, l), w))
                continue;
            notes::write(doc, now, l, w);
            auto after = decode(doc);
            auto back = notes::read(after, id);
            check(back && back->notes.size() == w.size() && back->ceiling == l.ceiling, "Random edit");
            sort(w.begin(), w.end(), [](auto &a, auto &b) { return a.x < b.x; });
            for (size_t i = 0; i < w.size(); i++)
                check(back->notes[i].x == w[i].x && back->notes[i].len == w[i].len &&
                          back->notes[i].h == w[i].h && back->notes[i].release == w[i].release,
                      "Random note");
        }
    }
}
void headingTests() {
    auto path = [](J dir, int steps, int w = 9, int h = 9, bool wrap = true, int at = 0) {
        auto j = blank(w, h);
        j["grid"]["wrapX"] = j["grid"]["wrapY"] = wrap;
        j["settings"]["travel"] = {1, 1};
        j["fish"] = J::array({J{{"id", 1}, {"x", at % w}, {"y", at / w}, {"dir", dir}}});
        Engine e(decode(j));
        vector<pair<int, int>> seen;
        e.trace = [&](const Event &v) {
            if (v.phase == "travel")
                seen.emplace_back(v.pos % w, v.pos / w);
        };
        vector<Stereo> out(6000);
        for (int i = 0; i < steps; i++)
            e.render(out);
        return seen;
    };
    using Path = vector<pair<int, int>>;
    check(path("SE", 4) == Path{{0, 0}, {1, 1}, {2, 2}, {3, 3}}, "Diagonal");
    check(path("NW", 3) == Path{{0, 0}, {8, 8}, {7, 7}}, "Diagonal wraps");
    check(path(J{1, 1}, 5) == path("SE", 5) && path(J{4, 0}, 5) == path("E", 5), "Same heading, two names");
    // One step along the longer axis each time, landing exactly on the aimed cell.
    check(path(J{3, 1}, 7) == Path{{0, 0}, {1, 0}, {2, 1}, {3, 1}, {4, 1}, {5, 2}, {6, 2}}, "Shallow");
    for (int x = -7; x <= 7; x++)
        for (int y = -7; y <= 7; y++) {
            if (!x && !y)
                continue;
            int n = max(abs(x), abs(y));
            auto v = path(J{x, y}, 2 * n + 1, 31, 31, true, 15 * 31 + 15);
            check(v[n] == pair{15 + x, 15 + y} && v[2 * n] == pair{mod(15 + 2 * x, 31), mod(15 + 2 * y, 31)},
                  "Passes through its target");
            for (int k = 1; k <= n; k++) {
                int dx = v[k].first - v[k - 1].first, dy = v[k].second - v[k - 1].second;
                check(max(abs(dx), abs(dy)) == 1, "No skipped cells");
                double off = abs(double(v[k].first - 15) * y - double(v[k].second - 15) * x) / n;
                check(off <= .5 + 1e-9, "Stays on the line");
            }
        }
    // A wall turns a slanted fish clockwise by a quarter, as it does a straight one.
    check(path("SE", 4, 3, 3, false) == Path{{0, 0}, {1, 1}, {2, 2}, {1, 1}}, "Wall");
    auto j = blank(5, 5);
    auto p = decode(j);
    Engine e(p);
    auto &f = e.fish.at(1);
    auto head = [&] { return array{f.d, f.hx, f.hy}; };
    f.aim(2, 1);
    e.run(f, "/");
    check(head() == array{3, -1, -2}, "Slash reflects");
    e.run(f, "/");
    e.run(f, "\\");
    check(head() == array{1, 1, 2}, "Backslash reflects");
    f.turn(4);
    check(head() == array{1, 1, 2}, "Full turn");
    e.run(f, ">");
    check(head() == array{0, 0, 0}, "Arrow clears the slant");
    auto act = parseAction(J{{"op", "heading"}, {"args", {-3, {{"pop", true}}}}});
    f.push({2});
    e.run(f, act.op, act.args);
    check(head() == array{2, -3, 2}, "Heading action");
    f.slip = 1;
    e.run(f, act.op, parseAction(J{{"op", "heading"}, {"args", {-3, 2}}}).args);
    check(f.slip == 1, "Repeating a heading keeps the line");
    rejects([&] { e.run(f, "heading", parseAction(J{{"op", "heading"}, {"args", {0, 0}}}).args); });
    e.run(f, "*");
    check(e.births.back().hx == -2 && e.births.back().hy == -3, "Child faces clockwise");
    for (J bad : {J("EN"), J(""), J{0, 0}, J{1, 600}, J{1}, J(3)}) {
        auto k = j;
        k["fish"][0]["dir"] = bad;
        rejects([&] { decode(k); });
    }
    j["fish"][0]["dir"] = {6, 4};
    check(canonical(j)["fish"][0]["dir"] == J{3, 2}, "Canonical heading");
    j["fish"][0]["dir"] = {-5, 5};
    check(canonical(j)["fish"][0]["dir"] == "SW", "Canonical diagonal");
}
void patchTests() {
    // Every node of every example appears once, inside the sound, without overlap.
    for (string name : {"SpringTide", "TidalGlass", "Undertow", "Crosswinds", "Crosscurrent"}) {
        auto p = decode(load("../../examples/" + name + ".shoal"));
        for (auto &[id, z] : p.ins)
            for (int room : {14, 20, 26, 99}) {
                Graph g(z.expr);
                auto l = patch::layout(g, room);
                set<pair<int, int>> used;
                map<int, int> shown;
                for (auto &t : l.tokens) {
                    check(t.x >= 0 && t.x + t.w <= l.w && t.y > 0 && t.y < l.h, "Token inside");
                    for (int k = 0; k < t.w; k++)
                        check(used.insert({t.x + k, t.y}).second, "Token overlap");
                    shown[t.node] += t.kind != '+';
                }
                for (int i = 0; i < int(g.nodes.size()); i++)
                    if (patch::isNumber(g.nodes[i]))
                        check(shown[i] == 1 || !patch::tunable(g, i), "Number shown");
            }
    }
    auto j = blank(30, 6);
    j["settings"]["travel"] = {1, 1};
    j["instruments"] = J::array({J{{"id", 1},
                                   {"name", "T"},
                                   {"expr", "(out@1 (mul@2 (gate@3) (add@4 0.25 0.25)))"},
                                   {"patch", {1, 1}}}});
    auto p = decode(j);
    auto placed = patch::place(Graph(p.ins.at(1).expr), p.ins.at(1).patch, p.w);
    int leaf = -1;
    for (int i = 0; i < p.w * p.h; i++)
        if (auto *t = placed.at(p.w, i); t && t->kind == 'v' && leaf < 0)
            leaf = i;
    check(leaf >= 0, "Patch number");
    // The fish starts the voice, crosses the number, then jumps back in the same instant.
    int row = leaf / p.w, x = leaf % p.w;
    j["fish"] = J::array({J{{"id", 1}, {"x", x - 1}, {"y", row}, {"dir", "E"}, {"instrument", 1}}});
    j["actions"] = J::array({J{{"id", 1}, {"op", "tune"}, {"args", {{{"ratio", {1, 4}}}, 0, 1}}},
                             J{{"id", 2}, {"op", "jump"}, {"args", {x - 1, row}}}});
    j["grid"]["cells"] = J::array({J{x - 1, row, 0, "!", 0}, J{x, row, 0, " ", 1}, J{x + 1, row, 0, " ", 2}});
    Engine e(decode(j));
    vector<float> heard;
    vector<Stereo> buf(6000);
    for (int k = 0; k < 10; k++) {
        e.render(buf);
        heard.push_back(buf[3000].l / float(.125));
    }
    // One step before the number, then one step on it, two steps a lap. Past 1 it wraps to 0.
    vector<float> want{.5f, .75f, .75f, 1, 1, 1.25f, 1.25f, .25f, .25f, .5f};
    for (size_t k = 0; k < want.size(); k++)
        check(abs(heard[k] - want[k]) < 1e-5, "Tuned level " + to_string(k) + " " + to_string(heard[k]));
    check(!e.failed && e.tuned.size() == 1 && e.p.ins.at(1).expr == p.ins.at(1).expr, "Source untouched");
    // An edit elsewhere keeps the tuning. A new sound drops it.
    auto compiled = [&](const Project &q) {
        map<Id, Graph> m;
        for (auto &[id, z] : q.ins)
            m.emplace(id, Graph(z.expr));
        return m;
    };
    auto before = e.p, after = before;
    after.c[0].p = 9;
    e.edit(before, after, compiled(after));
    check(e.tuned.size() == 1, "Tuning kept");
    before = e.p;
    after = before;
    after.ins.at(1).expr = "(out@1 (mul@2 (gate@3) (add@4 0.5 0.25)))";
    e.edit(before, after, compiled(after));
    check(e.tuned.empty(), "Tuning dropped");
    // Any number that may be tuned survives any value.
    mt19937 random(9);
    for (string name : {"SpringTide", "Undertow", "TidalGlass"}) {
        auto q = decode(load("../../examples/" + name + ".shoal"));
        for (auto &[id, z] : q.ins) {
            Graph g(z.expr);
            g.prepare(48000, 1, 1, id);
            Fish f;
            f.gate = f.trig = true;
            auto meter = [](Id, const string &) { return V::fixed(.1); };
            for (int k = 0; k < 40; k++) {
                int i = int(random() % g.nodes.size());
                if (patch::tunable(g, i))
                    g.tune(i, float(int(random() % 2001) - 1000) * (random() % 2 ? .01f : 1000.f));
                for (int s = 0; s < 50; s++) {
                    auto v = g.process(48000, q, f, meter);
                    check(isfinite(v.l) && isfinite(v.r), "Tuned output");
                }
            }
        }
    }
    // Growing the grid leaves every fish's path and the sound as they were.
    for (string name : {"Crosscurrent", "Undertow", "GlassKeys"}) {
        auto was = load("../../examples/" + name + ".shoal"), now = was;
        check(showSounds(now) == int(was["instruments"].size()) && !showSounds(now), "Sounds placed");
        Engine a(decode(was)), b(decode(now));
        vector<Stereo> x(96000), y(96000);
        a.render(x);
        b.render(y);
        for (size_t i = 0; i < x.size(); i++)
            check(x[i].l == y[i].l && x[i].r == y[i].r, "Same sound on a larger grid");
        save("patch-round-trip.tmp", now);
        check(decode(load("patch-round-trip.tmp")).ins.at(1).patch == decode(now).ins.at(1).patch, "Patch saved");
        filesystem::remove("patch-round-trip.tmp");
    }
    auto both = load("../../examples/Crosswinds.shoal");
    rejects([&] { showSounds(both); });
}
// A loop of 28 squares round an open field, one held note, and one fish that drifts east.
static J blankField() {
    J cells = J::array(), acts = {{{"id", 1}, {"op", "play"}, {"args", {1, 3}}},
                                  {{"id", 2}, {"op", "cue"}, {"args", {4}}},
                                  {{"id", 3}, {"op", "release"}, {"args", J::array()}}};
    int w = 9, h = 7;
    vector<pair<int, int>> way;
    for (int x = 0; x < w - 1; x++)
        way.push_back({x, 0});
    for (int y = 0; y < h - 1; y++)
        way.push_back({w - 1, y});
    for (int x = w - 1; x > 0; x--)
        way.push_back({x, h - 1});
    for (int y = h - 1; y > 0; y--)
        way.push_back({0, y});
    rotate(way.begin(), way.begin() + 2, way.end());
    for (int k = 0; k < int(way.size()); k++) {
        auto [x, y] = way[k];
        string g = x == 0 && y == 0 ? ">" : x == w - 1 && y == 0 ? "v" : x == w - 1 && y == h - 1 ? "<" : x == 0 && y == h - 1 ? "^" : k == 1 ? "!" : " ";
        cells.push_back({x, y, k > 0 && k < 26 ? 8 : 0, g, k == 0 ? 2 : k == 26 ? 3 : 0, {k > 0 && k < 26 ? 3 : 0}});
    }
    for (int y = 1; y < h - 1; y++)
        for (int x = 1; x < w - 1; x++)
            cells.push_back({x, y, 0, " ", 1, {0, 8}});
    return {{"schema", "shoal"}, {"version", 1}, {"settings", {{"travel", {1, 1}}, {"bpm", 120}}},
            {"grid", {{"width", w}, {"height", h}, {"wrapX", false}, {"wrapY", false}, {"cells", cells}}},
            {"actions", acts},
            {"instruments", {{{"id", 1}, {"name", "One"}, {"expr", "(out@1 (mul@2 (wave 220) 0.5))"},
                              {"lanes", {{{"op", 2}, {"arg", 1}, {"y", 0}, {"height", 8}, {"paint", 4}, {"low", 1}, {"high", 8}, {"slot", 1}}}}}}},
            {"fish", {{{"id", 1}, {"x", 2}, {"y", 0}, {"dir", "E"}, {"instrument", 1}},
                      {{"id", 9}, {"x", 1}, {"y", 3}, {"dir", "E"}, {"drift", true}}}}};
}
void laneTests() {
    // A constant sound makes the lane's value audible directly.
    auto j = blank(12, 12);
    j["settings"]["travel"] = {1, 1};
    j["instruments"] = J::array({J{{"id", 1}, {"name", "T"}, {"expr", "(out@1 (mul@2 (gate@3) 0.5))"},
                                   {"lanes", J::array({J{{"op", 2}, {"arg", 1}, {"y", 5}, {"height", 4}, {"paint", 3},
                                                         {"low", .25}, {"high", 1}}})}}});
    j["fish"] = J::array({J{{"id", 1}, {"x", 0}, {"y", 0}, {"dir", "E"}, {"instrument", 1}}});
    auto cells = J::array({J{1, 0, 8, "!", 0}});
    auto bar = [&](int x, int h) {
        for (int k = 0; k < h; k++)
            cells.push_back({x, 5 - k, 3, " ", 0});
    };
    bar(1, 1);
    bar(3, 4);
    bar(4, 2);
    j["grid"]["cells"] = cells;
    auto levels = [&](Engine &e, int count) {
        vector<float> v;
        vector<Stereo> buf(6000);
        for (int k = 0; k < count; k++) {
            e.render(buf);
            v.push_back(buf[5000].l * 8);
        }
        return v;
    };
    auto near = [](const vector<float> &a, const vector<float> &b) {
        check(a.size() == b.size());
        for (size_t i = 0; i < a.size(); i++)
            check(abs(a[i] - b[i]) < 2e-3, "Lane level " + to_string(i) + " " + to_string(a[i]));
    };
    Engine e(decode(j));
    near(levels(e, 6), {0, .25f, .25f, 1, .5f, .5f}); // Column 2 is empty and holds.
    check(!e.failed && e.numbers().size() == 1 && e.tuned.empty());
    // The first sample of a note already has its value.
    Engine first(decode(j));
    vector<Stereo> all(12000);
    first.render(all);
    check(abs(all[6001].l * 8 - .25f) < 1e-5, "Note starts on its value");
    // Steps glide without a jump, and block size does not matter.
    Engine whole(decode(j)), pieces(decode(j));
    vector<Stereo> x(48000), y(48000);
    whole.render(x);
    for (size_t i = 0, n = 1; i < y.size(); i += n, n = n % 97 + 1)
        pieces.render(span(y).subspan(i, min(n, y.size() - i)));
    for (size_t i = 0; i < x.size(); i++) {
        check(x[i].l == y[i].l, "Lane block size");
        if (i > 6100)
            check(abs(x[i].l - x[i - 1].l) * 8 < .2, "Lane step");
    }
    // Drawing while it plays. Removing the lane brings the written number back.
    auto compiled = [](const Project &q) {
        map<Id, Graph> m;
        for (auto &[id, z] : q.ins)
            m.emplace(id, Graph(z.expr));
        return m;
    };
    auto before = e.p, after = before;
    notes::setBar(after, after.ins.at(1).lanes[0], 7, 4);
    check(patch::height(after, after.ins.at(1).lanes[0], 7) == 4);
    e.edit(before, after, compiled(after));
    near(levels(e, 2), {.5f, 1});
    before = e.p;
    after = before;
    after.ins.at(1).lanes.clear();
    e.edit(before, after, compiled(after));
    near(levels(e, 1), {.5f});
    check(e.numbers().empty(), "Lane gone");
    // A fish that paints is composing the sound.
    auto live = j;
    live["actions"] = J::array({J{{"id", 1}, {"op", "paint"}, {"args", {5, 5, 5}}}});
    live["grid"]["cells"].push_back({0, 9, 0, " ", 1});
    live["fish"].push_back({{"id", 2}, {"x", 0}, {"y", 9}, {"dir", "E"}});
    Engine painter(decode(live));
    near(levels(painter, 6), {0, .25f, .25f, 1, .5f, .25f});
    // Files.
    save("lane-round-trip.tmp", j);
    check(decode(load("lane-round-trip.tmp")).ins.at(1).lanes == decode(j).ins.at(1).lanes, "Lanes saved");
    filesystem::remove("lane-round-trip.tmp");
    for (auto [key, value] : {pair{"op", J(9)}, pair{"arg", J(0)}, pair{"y", J(1)}, pair{"paint", J(1)}, pair{"high", J(1e9)}}) {
        auto bad = j;
        bad["instruments"][0]["lanes"][0][key] = value;
        rejects([&] { decode(bad); });
    }
    auto twice = j;
    twice["instruments"][0]["lanes"].push_back(j["instruments"][0]["lanes"][0]);
    rejects([&] { decode(twice); });
    auto pruned = j;
    pruned["instruments"][0]["expr"] = "(out@1 (gate@3))";
    check(pruneLanes(pruned) == 1 && decode(pruned).ins.at(1).lanes.empty(), "Prune");
    // Packing stacks every layer and changes nothing that is heard.
    for (string name : {"SpringTideBands", "SpringTideRows"}) {
        auto wide = load("../../examples/" + name + ".shoal"), small = wide;
        int packed = notes::pack(small);
        check(packed == (name == "SpringTideRows" ? 0 : 12) && decode(small).h == 24, "Pack " + name);
        check(!notes::pack(small), "Packed once");
        if (!packed)
            continue;
        Engine one(decode(wide)), two(decode(small));
        vector<Stereo> m(480000), n(480000);
        one.render(m);
        two.render(n);
        for (size_t i = 0; i < m.size(); i++)
            check(m[i].l == n[i].l && m[i].r == n[i].r, "Packed sound");
        auto q = decode(small);
        for (auto &[id, f] : q.starts)
            if (f.ins) {
                auto a = notes::read(decode(wide), id), b = notes::read(q, id);
                check(a && b && b->packed && a->notes == b->notes, "Packed notes");
                // Moving a note leaves the lanes where they are.
                auto edited = small;
                auto v = b->notes;
                v.pop_back();
                if (v.empty())
                    continue;
                notes::write(edited, q, *b, v);
                auto after = decode(edited);
                for (int x = 0; x < q.w; x++)
                    for (int k = 1; k < 8; k++)
                        check(after.c[b->y * q.w + x].v[k] == q.c[b->y * q.w + x].v[k], "Lane values stay");
                check(notes::read(after, id)->notes == v, "Packed edit");
            }
        save("pack-round-trip.tmp", small);
        check(decode(load("pack-round-trip.tmp")).c == q.c, "Packed file");
        filesystem::remove("pack-round-trip.tmp");
    }
    // Bending rows into loops keeps every note, lane and moment.
    {
        auto rows = load("../../examples/SpringTideRows.shoal"), bent = rows;
        check(notes::bend(bent) == 24, "Bend");
        auto was = decode(rows), now = decode(bent);
        Engine one(was), two(now);
        vector<Stereo> m(480000), n(480000);
        one.render(m);
        two.render(n);
        for (size_t i = 0; i < m.size(); i++)
            check(m[i].l == n[i].l && m[i].r == n[i].r, "Bent sound");
        auto again = bent;
        rejects([&] { notes::bend(again); });
        check(again == bent, "A refused bend changes nothing");
    }
    // Random edits on loops read back as written, and leave arrows, waits and lanes alone.
    {
        auto pond = load("../../examples/SpringTide.shoal");
        mt19937 dice(4);
        int loops = 0, edits = 0;
        for (auto &[id, f] : decode(pond).starts) {
            auto j = pond;
            for (int round = 0; f.ins && round < 25; round++) {
                auto p = decode(j);
                auto lane = notes::read(p, id);
                check(lane && lane->loop(), "Loop");
                loops += !round;
                auto v = lane->notes;
                auto &n = v[dice() % v.size()];
                n.x += int(dice() % 5) - 2;
                n.len += int(dice() % 5) - 2;
                n.h += int(dice() % 5) - 2;
                if (!notes::fits(*lane, notes::cleared(p, *lane), v))
                    continue;
                notes::write(j, p, *lane, v);
                auto after = decode(j);
                auto back = notes::read(after, id);
                check(back && back->path == lane->path && back->notes.size() == v.size(), "Loop edit");
                sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.x < b.x; });
                for (size_t k = 0; k < v.size(); k++)
                    check(back->notes[k].x == v[k].x && back->notes[k].len == v[k].len && back->notes[k].h == v[k].h &&
                              back->notes[k].release == v[k].release, "Loop edit read back");
                for (int i : lane->path) {
                    auto a = notes::bed(p, p.c[i]), b = notes::bed(after, after.c[i]);
                    check(a.g == b.g && a.v == b.v && a.action == b.action, "Loop bed");
                }
                edits++;
            }
        }
        check(loops == 12 && edits > 60, "Loop edits " + to_string(edits));
        // The field keeps going, and block size changes nothing.
        Engine e(decode(pond)), small(decode(pond));
        vector<Stereo> out(96000), other(96000);
        for (int k = 0; k < 12; k++) {
            e.render(out);
            if (k < 3) {
                for (size_t at = 0; at < other.size(); at += 1777)
                    small.render(span(other).subspan(at, min<size_t>(1777, other.size() - at)));
                for (size_t n = 0; n < out.size(); n++)
                    check(out[n].l == other[n].l && out[n].r == other[n].r, "Field block size");
            }
        }
        check(!e.failed && !e.clipped, "Field plays");
    }
    // One loop with a field inside it: a drifting fish starts it, shapes it and is turned by its notes.
    {
        auto make = [](int height, int middle) {
            J j = blankField();
            for (auto &c : j["grid"]["cells"])
                if (c[2] == 8)
                    c[5][0] = height;
            j["actions"][0]["args"][1] = middle;
            return j;
        };
        auto swim = [&](int height, int middle) {
            Engine e(decode(make(height, middle)));
            vector<Stereo> out(6000);
            for (int k = 0; k < 3; k++)
                e.render(out);
            return e;
        };
        auto same = swim(3, 3), high = swim(5, 3), low = swim(1, 3), off = swim(5, 0);
        check(!same.failed && same.fish.at(9).hx == 0 && same.fish.at(9).d == 0, "The middle note leaves a fish straight");
        check(off.fish.at(9).hx == 0 && off.fish.at(9).d == 0, "No middle, no turning");
        check(high.fish.at(9).hx && high.fish.at(9).hy > 0, "High notes turn right");
        check(low.fish.at(9).hx && low.fish.at(9).hy < 0, "Low notes turn left");
        check(same.fish.at(1).pos != decode(make(3, 3)).starts.at(1).pos, "A visit starts the loop");
        check(abs(same.fish.at(1).dials.begin()->second - 8.f) < 1e-4f, "The square under the fish sets the number");
        auto lonely = make(3, 3);
        lonely["fish"].erase(1);
        Engine e(decode(lonely));
        vector<Stereo> out(48000);
        e.render(out);
        check(!e.failed && e.fish.at(1).pos == decode(lonely).starts.at(1).pos, "Nobody inside, nobody plays");
        check(all_of(out.begin(), out.end(), [](auto &s) { return !s.l && !s.r; }), "Silence without a fish");
        auto bad = make(3, 3);
        bad["fish"][1]["instrument"] = 1;
        rejects([&] { decode(bad); });
        bad = make(3, 3);
        bad["actions"][0]["args"][0] = 7;
        rejects([&] { decode(bad); });
        check(canonical(canonical(make(3, 3))) == canonical(make(3, 3)) && canonical(make(3, 3))["fish"][1]["drift"] == true, "Field file");
    }
    // A wake carries each square's value on to the next one played, and loses nothing.
    {
        auto j = blankField();
        int n = 0;
        for (auto &c : j["grid"]["cells"])
            if (c[4] == 1)
                c[5][1] = 1 + n++ % 8;
        j["fish"][1]["wake"] = true;
        j["actions"][0]["args"][1] = 0;
        auto before = decode(j);
        Engine e(before), plain(decode(blankField()));
        vector<Stereo> out(6000);
        for (int k = 0; k < 40; k++)
            e.render(out), plain.render(out);
        multiset<int> was, now;
        int moved = 0;
        for (int i = 0; i < int(before.c.size()); i++) {
            was.insert(before.c[i].v[1]);
            now.insert(e.p.c[i].v[1]);
            moved += before.c[i].v[1] != e.p.c[i].v[1];
        }
        now.erase(now.find(0)); // One value is in the fish's keeping, and a copy of its first square stays behind.
        now.insert(e.fish.at(9).carried.at(1)[1]);
        check(e.waked && moved > 3 && !plain.waked && plain.p.c == decode(blankField()).c, "A wake moves values");
        auto bad = blankField();
        bad["fish"][1].erase("drift");
        bad["fish"][1]["wake"] = true;
        rejects([&] { decode(bad); });
        check(canonical(j)["fish"][1]["wake"] == true, "Wake in the file");
    }
    // Two drifting fish that meet trade headings, and a part waiting on a meeting starts.
    {
        auto j = blankField();
        j["fish"].push_back({{"id", 10}, {"x", 7}, {"y", 3}, {"dir", "W"}, {"drift", true}});
        j["actions"][0]["args"][1] = 0;
        j["actions"][1]["op"] = "meet";
        Engine e(decode(j));
        vector<Stereo> out(6000);
        e.render(out);
        check(!e.meetings && e.fish.at(1).held, "Not met yet");
        for (int k = 0; k < 3; k++)
            e.render(out);
        check(e.meetings == 1 && e.fish.at(9).d == 2 && e.fish.at(10).d == 0, "Meeting fish trade headings");
        for (int k = 0; k < 4; k++)
            e.render(out);
        check(e.meetings == 1 && !e.fish.at(1).held && e.fish.at(1).pos != decode(j).starts.at(1).pos, "A meeting starts the part");
        auto alone = blankField();
        alone["actions"][1]["op"] = "meet";
        Engine quiet(decode(alone));
        for (int k = 0; k < 16; k++)
            quiet.render(out);
        check(quiet.fish.at(1).held && !quiet.meetings, "One fish meets nobody");
    }
    // A new part made in one step plays, and refuses squares that are taken.
    {
        J j = {{"schema", "shoal"}, {"version", 1}, {"grid", {{"width", 40}, {"height", 24}, {"cells", J::array()}}},
               {"instruments", J::array()}, {"fish", J::array()}};
        J like = J::parse(R"J({"name": "Tone", "expr": "(out@1 (mul@2 (mul@3 (wave 220) 0.5) (env (gate) 0.01 0.1)))",
            "lanes": [{"op": 3, "arg": 1, "y": 0, "height": 8, "paint": 4, "low": 0, "high": 1, "slot": 1}]})J");
        Id one = notes::addLoop(j, 1, 1, 12, 8, like, {1});
        auto p = decode(j);
        auto lane = notes::read(p, 1);
        check(one == 1 && lane && lane->loop() && lane->path.size() == 36 && lane->notes.size() > 4 && lane->notes[0].release, "New loop");
        check(notes::field(p, 1).size() == 60 && p.starts.at(2).drift && p.starts.at(2).wake && p.travel.n == 1, "New field and fish");
        Id two = notes::addLoop(j, 14, 1, 9, 9, like, {});
        check(two == 2 && decode(j).starts.size() == 3 && decode(j).ins.at(2).name == "Tone 2", "A second loop");
        auto full = j;
        rejects([&] { notes::addLoop(full, 10, 4, 8, 8, like, {1}); });
        rejects([&] { notes::addLoop(full, 30, 1, 4, 8, like, {1}); });
        rejects([&] { notes::addLoop(full, 30, 18, 12, 8, like, {1}); });
        Engine e(decode(j));
        vector<Stereo> out(48000 * 4);
        e.render(out);
        check(!e.failed && !e.fish.at(1).held && any_of(out.begin(), out.end(), [](auto &s) { return s.l != 0; }), "New loops play");
    }
    // A loop owns what it encloses, with nothing placed inside. Loops inside loops are played together.
    {
        J j = {{"schema", "shoal"}, {"version", 1}, {"grid", {{"width", 30}, {"height", 20}, {"cells", J::array()}}},
               {"instruments", J::array()}, {"fish", J::array()}};
        J like = J::parse(R"J({"name": "Tone", "expr": "(out@1 (mul@2 (mul@3 (wave 220) 0.5) (env (gate) 0.01 0.1)))",
            "lanes": [{"op": 3, "arg": 1, "y": 0, "height": 8, "paint": 4, "low": 0, "high": 1, "slot": 1}]})J");
        notes::addLoop(j, 1, 1, 20, 14, like, {1});
        notes::addLoop(j, 6, 4, 8, 6, like, {1});
        auto p = decode(j);
        check(p.actions.empty() || none_of(p.actions.begin(), p.actions.end(), [](auto &a) { return a.second.op == "play" || a.second.op == "cue"; }),
              "Nothing is placed to join a loop to its inside");
        auto own = notes::enclose(p);
        check(own.at[p.at(3, 3)] == vector<Id>{1} && own.at[p.at(8, 6)] == vector<Id>{2, 1} && own.at[p.at(6, 5)] == vector<Id>{1} &&
                  own.at[p.at(1, 5)].empty() && own.at[p.at(25, 5)].empty() && own.drifting,
              "Enclosed squares");
        check(p.ins.at(1).lanes[0].slot != p.ins.at(2).lanes[0].slot, "A loop inside takes a free number");
        check(notes::field(p, 2).size() == 24 && notes::field(p, 1).size() == 18 * 12, "Fields follow the loops");
        // The only drifting fish starts inside both.
        j["fish"][1]["x"] = 8;
        j["fish"][1]["y"] = 6;
        j["fish"][1]["dir"] = "E";
        j["fish"][1].erase("wake");
        Engine e(decode(j));
        vector<Stereo> out(6000);
        e.render(out);
        check(!e.fish.at(1).held && !e.fish.at(3).held, "One fish plays both loops");
        for (int k = 0; k < 20; k++)
            e.render(out);
        check(!e.failed && !e.fish.at(1).held && !e.fish.at(3).held, "Both start on the bar after a visit");
        // Outside every loop nothing starts.
        j["fish"][1]["x"] = 25;
        j["fish"][1]["dir"] = "S";
        Engine quiet(decode(j));
        for (int k = 0; k < 20; k++)
            quiet.render(out);
        check(quiet.visited.empty() && quiet.fish.at(1).held && quiet.fish.at(3).held, "Unvisited loops wait");
        // With no drifting fish at all, loops simply play.
        j["fish"].erase(1);
        Engine plain(decode(j));
        for (int k = 0; k < 8; k++)
            plain.render(out);
        check(!plain.fish.at(1).held && plain.fish.at(1).pos != decode(j).starts.at(1).pos, "Loops alone play at once");
    }
    // A project inside a PNG comes back exactly, and damage is always noticed.
    {
        auto pixel = string(png::signature) + png::chunk("IHDR", string("\0\0\0\1\0\0\0\1\x08\0\0\0\0", 13)) + png::chunk("IEND", "");
        check(png::crc("IEND") == 0xae426082u, "PNG checksum");
        auto text = canonical(blankField()).dump();
        auto whole = png::embed(pixel, text);
        check(png::extract(whole) == text && png::embed(whole, text) == whole, "Project in an image");
        check(png::extract(png::embed(whole, "{}")) == "{}", "Only the newest project stays");
        rejects([&] { png::extract(pixel); });
        rejects([&] { png::extract("not an image"); });
        for (size_t n = 0; n < whole.size(); n++)
            rejects([&] { png::extract(string_view(whole).substr(0, n)); });
        auto at = whole.find(text);
        for (size_t n = 0; n < text.size(); n += 7) {
            auto bad = whole;
            bad[at + n] ^= 1;
            rejects([&] { png::extract(bad); });
        }
        auto path = filesystem::temp_directory_path() / "shoal-matrix-image.png";
        save(path, blankField(), pixel);
        check(canonical(load(path)) == canonical(blankField()), "Load an image");
        filesystem::remove(path);
        rejects([&] { save(path, blankField()); });
        check(!filesystem::exists(path), "No text under an image name");
    }
    // What a square does can be written as text, the way a sound is, and comes back the same.
    {
        int seen = 0;
        for (auto dir : {"../../examples", "."})
            for (auto &f : filesystem::directory_iterator(dir)) {
                if (f.path().extension() != ".shoal")
                    continue;
                auto j = load(f.path());
                auto p = decode(j);
                for (auto &a : j.value("actions", J::array())) {
                    auto text = say::write(p.actions.at(a.at("id")), p);
                    auto back = say::read(text, p);
                    auto first = parseAction(a), second = parseAction(back);
                    bool same = first.op == second.op && first.args.size() == second.args.size();
                    for (size_t k = 0; same && k < first.args.size(); k++) {
                        auto &x = first.args[k], &y = second.args[k];
                        same = x.kind == y.kind && x.key == y.key && x.reference == y.reference && x.value.n == y.value.n && x.value.d == y.value.d && x.value.type == y.value.type;
                    }
                    check(same && say::write(second, p) == text, "Action text " + text);
                    ++seen;
                }
            }
        check(seen > 60, "Actions in the examples");
        auto p = decode(load("../../examples/SpringTide.shoal"));
        auto args = [&](string s) { return say::read(s, p).at("args").dump(); };
        check(args("(cue 128)") == "[128]" && args("cue 128") == "[128]" && args("(wait 1/2)") == R"([{"ratio":[1,2]}])", "Numbers");
        check(args("(play Bass 4)") == "[5,4]" && args("(play \"lead a\" 6)") == "[8,6]" && args("(bind 3)") == "[3]", "Parts by name");
        check(args("(push depth)") == R"([{"geo":"depth"}])" && args("(push (geo depth))") == args("(push depth)") && args("(push (reg 3))") == R"([{"reg":3}])" &&
                  args("(push pop)") == R"([{"pop":true}])" && args("(until 0 mono gt 100)") == R"([0,"mono","gt",100])" && args("(mirror 1 2 x)") == R"([1,2,"x"])",
              "Words");
        check(say::write(p.actions.at(500), p) == "(meet 64)" && say::write(parseAction(J{{"op", "play"}, {"args", {8, 6}}}), p) == "(play \"Lead A\" 6)", "Written");
        for (string bad : {"(cue)", "(cue 16", "(play Nobody 4)", "(wait 0.5)", "(frobnicate 1)", "", "(16 cue)", "(push (tap 3))", "(cue 16 16)"})
            rejects([&] { say::read(bad, p); });
        J j = load("../../examples/SpringTide.shoal");
        size_t count = j["actions"].size();
        check(say::place(j, say::read("(meet 64)", p)) == 500 && j["actions"].size() == count && say::place(j, say::read("(cue 32)", p)) == 501 && j["actions"].size() == count + 1,
              "Squares that do the same share one action");
    }
    // A dial names a number in a sound and gives its range. The sound itself is unchanged by it.
    {
        Graph plain("(out@1 (mul@2 (wave 220) 0.5))"), dial("(out@1 (mul@2 (wave 220) (dial level 0.5 0 1)))");
        check(dial.nodes.size() == plain.nodes.size() && dial.dials.size() == 1 && dial.dials[0].name == "level" && dial.nodes[dial.dials[0].node].value == .5f,
              "A dial is its number");
        check(Graph(dial.print()).print() == dial.print() && dial.print().find("(dial level 0.5 0 1)") != string::npos, "Dials print");
        check(Graph(nest::replace(dial, dial.dials[0].node, "0.25")).print().find("(dial level 0.25 0 1)") != string::npos, "A dial keeps its wrapper when its value changes");
        for (string bad : {"(out (dial 0.5 0 1))", "(out (dial level 0.5 0))", "(out (dial level x 0 1))", "(out (dial level 0.5 0 1 2))", "(out (dial level (wave 1) 0 1))"})
            rejects([&] { Graph g(bad); });
        // Written in a part's sound, a dial gets squares of its own, and the two stay in step.
        J j = J{{"schema", "shoal"}, {"version", 1}, {"grid", {{"width", 30}, {"height", 20}, {"cells", J::array()}}}, {"instruments", J::array()}, {"fish", J::array()}};
        J like = J::parse(R"J({"name": "Tone", "expr": "(out@1 (mul@2 (mul@3 (wave 220) 0.5) (env (gate) 0.01 0.1)))"})J");
        notes::addLoop(j, 1, 1, 12, 8, like, {});
        auto before = decode(j);
        check(before.ins.at(1).lanes.empty(), "No lanes yet");
        Engine was(before);
        j["instruments"][0]["expr"] = "(out@1 (mul@2 (mul@3 (wave (dial pitch 220 110 440)) (dial level 0.5 0.2 0.9)) (env (gate) 0.01 0.1)))";
        Engine with(decode(j));
        vector<Stereo> x(24000), y(24000);
        was.render(x), with.render(y);
        check(!memcmp(x.data(), y.data(), x.size() * sizeof(Stereo)) && any_of(x.begin(), x.end(), [](auto &s) { return s.l != 0; }), "A dial alone changes no sound");
        check(notes::growDials(j) == 2 && notes::growDials(j) == 0, "Dials get lanes once");
        auto p = decode(j);
        auto &lanes = p.ins.at(1).lanes;
        check(lanes.size() == 2 && lanes[0].name == "pitch" && lanes[0].low == 110 && lanes[0].high == 440 && lanes[1].name == "level" &&
                  lanes[0].slot != lanes[1].slot && lanes[0].slot && j["instruments"][0]["lanes"][1]["high"] == .9,
              "Lanes from dials");
        notes::setRange(j["instruments"][0], 1, .1, 1);
        check(j["instruments"][0]["expr"].get<string>().find("(dial level 0.5 0.1 1)") != string::npos && decode(j).ins.at(1).lanes[1].low == .1, "A new range is written in the sound");
        check(canonical(canonical(j)) == canonical(j) && canonical(j)["instruments"][0]["expr"].get<string>().find("(dial pitch 220 110 440)") != string::npos, "Dials in the file");
        rejects([&] { Graph g("(out (dialect 1))"); });
    }
    // Drifting fish leave walls at an angle and never settle along one.
    for (int d = 0; d < 24; d++) {
        J j = {{"schema", "shoal"}, {"version", 1}, {"settings", {{"travel", {1, 1}}}},
               {"grid", {{"width", 23}, {"height", 11}, {"wrapX", false}, {"wrapY", false}, {"cells", J::array()}}},
               {"instruments", J::array()},
               {"fish", {{{"id", 1}, {"x", d % 23}, {"y", d % 2 * 10}, {"dir", d % 3 ? "E" : "W"}, {"drift", true}}}}};
        Engine e(decode(j), 8000);
        set<int> rows;
        vector<Stereo> out(1000);
        for (int k = 0; k < 400; k++) {
            e.render(out);
            check(!e.failed && e.fish.at(1).status != "blocked", "Drift");
            rows.insert(e.fish.at(1).pos / 23);
        }
        check(rows.size() >= 9, "Drift finds the middle");
    }
    // Projects whose fish turn, or without rows of notes, are left alone.
    for (string name : {"Crosswinds", "Crosscurrent", "Undertow"}) {
        auto other = load("../../examples/" + name + ".shoal"), before = other;
        check(!notes::pack(other) && other == before, "Leave " + name);
    }
    for (auto values : {J{65}, J{-1}, J::array({1, 1, 1, 1, 1, 1, 1, 1, 1}), J("x")}) {
        auto bad = blank(4, 4);
        bad["grid"]["cells"].push_back({0, 0, 2, " ", 0, values});
        rejects([&] { decode(bad); });
    }
    // Adding lanes to a full song moves what is below and changes no sound.
    auto song = load("../../examples/SpringTide.shoal");
    auto was = decode(song);
    Id part = 0;
    int leaf = -1;
    for (auto &[id, z] : was.ins) {
        Graph g(z.expr);
        for (int i = 0; i < int(g.nodes.size()) && leaf < 0; i++) {
            auto key = patch::address(g, i);
            if (patch::tunable(g, i) && none_of(z.lanes.begin(), z.lanes.end(), [&](auto &c) { return c.key() == key; }))
                leaf = i, part = id;
        }
    }
    auto grown = song;
    auto lane = notes::addLane(grown, part, leaf);
    auto now = decode(grown);
    check(now.ins.at(part).lanes.size() == was.ins.at(part).lanes.size() + 1 && now.h >= was.h, "Lane added");
    auto [a, b] = notes::span(now, part);
    for (int c = a; c < b; c++)
        check(!patch::height(now, lane, c), "Lane starts empty");
    rejects([&] { notes::addLane(grown, part, leaf); });
    Engine one(was), two(now);
    vector<Stereo> m(144000), n(144000);
    one.render(m);
    two.render(n);
    for (size_t i = 0; i < m.size(); i++)
        check(m[i].l == n[i].l && m[i].r == n[i].r, "An empty lane is silent");
}
int main() {
    noteTests();
    laneTests();
    patchTests();
    headingTests();
    using namespace nest;
    Graph pairGraph("(stereo@1 (wave@8 440) (mul@3 (gate@7) 1))");
    check(place(pairGraph, 1, 3, Placement::Swap) == "(stereo@1 (mul@3 (gate@7) 1) (wave@8 440))");
    check(place(pairGraph, 3, 1, Placement::Replace) == "(stereo@1 (mul@3 (gate@7) 1) 0)");
    Graph mixed(place(pairGraph, 1, 3, Placement::Mix));
    check(mixed.nodes[2].op == "mix" && mixed.nodes[3].id == 3 && mixed.nodes[6].id == 8);
    check(place(Graph("(stereo 3 (mix 1 2))"), 1, 2, Placement::Mix).ends_with(" 1 2 3))"));
    rejects([&] { place(pairGraph, 3, 4, Placement::Swap); });
    rejects([&] { place(pairGraph, 2, 1, Placement::Mix); });
    rejects([&] { place(pairGraph, 1, 1, Placement::Replace); });
    rejects([&] { place(Graph("(stereo (wave@8 440) (add 1 (tap 8)))"), 4, 1, Placement::Replace); });
    rejects([&] {
        place(Graph("(stereo 3 (mix 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16))"), 1, 2, Placement::Mix);
    });
    string ops[6][3] = {{"continue", "wait", "rest"}, {"push", "dup", "store"},
                        {"add", "mul", "read"},       {"trigger", "bind", "release"},
                        {"sub", "div", "paint"},      {"drop", "swap", "rot"}};
    for (int a = 0; a < 20; a++)
        for (int b = 0; b < 20; b++) {
            if (a < 2 || b < 2) {
                check(boundary(a, b) == "continue");
                continue;
            }
            int h = (6 + (b - 2) % 6 - (a - 2) % 6) % 6, l = (3 + (b - 2) / 6 - (a - 2) / 6) % 3;
            check(boundary(a, b) == ops[h][l] && boundary(b, a) == ops[(6 - h) % 6][(3 - l) % 3]);
            auto rotate = [](int c) { return 2 + 6 * ((c - 2) / 6) + (c - 1) % 6; };
            check(boundary(rotate(a), rotate(b)) == boundary(a, b));
        }
    check(rgb(2) == 0x99160d && rgb(8) == 0xff2416 && mod(-1, 5) == 4);
    check(calc("mul", V::fixed(20000), {5}).n == INT32_MAX);
    rejects([] { calc("div", {5}, {0}); });
    rejects([] { calc("add", {INT32_MAX}, {1}); });
    auto p = decode(blank(6, 2));
    draw(p, 0, 11, 8, "Rect");
    p.rebuild();
    Engine e(p);
    Fish f;
    for (int d = 0; d < 4; d++) {
        f = {};
        f.pos = 1;
        f.d = d;
        e.enter(f);
        check(f.geo["depth"] == (d % 2 ? 2 : 6) && f.geo["span"] == (d % 2 ? 6 : 2));
        e.run(f, "/");
        check(f.d == 3 - d);
        f.d = d;
        e.run(f, "\\");
        check(f.d == (d % 2 ? d - 1 : d + 1));
    }
    for (string op : {"_", "|"})
        for (int n : {0, -1}) {
            f.stack = {{n}};
            e.run(f, op);
            check(f.d == (op == "|") + 2 * (n != 0));
        }
    rejects([&] { e.run(f, "dup"); });
    auto seam = decode(blank(3, 1));
    seam.c[0].p = seam.c[2].p = 8;
    seam.rebuild();
    check(seam.bodies.size() == 2);
    auto small = decode(blank(1, 1));
    small.wx = small.wy = false;
    small.travel = {1};
    Stereo buf[6001];
    Engine blocked(small);
    blocked.render(buf);
    check(blocked.fish[1].status == "blocked");
    auto bridge = decode(blank(3, 1));
    bridge.c[0].g = '#';
    bridge.c[1].p = 1;
    bridge.c[2].g = '@';
    bridge.rebuild();
    Engine jump(bridge);
    jump.render({buf, 1});
    check(jump.fish[1].pos == 2 && jump.fish[1].status == "dead");
    auto spawn = decode(blank(2, 2));
    spawn.c[0].g = '*';
    spawn.c[1].g = spawn.c[2].g = '@';
    Engine birth(spawn);
    birth.render({buf, 1});
    check(birth.fish.size() == 2 && birth.fish[2].due == 1);
    birth.render({buf, 1});
    check(birth.fish[2].pos == 2 && birth.fish[2].status == "dead");
    auto r = decode(blank(2, 1));
    r.c[0].g = '&';
    r.c[1].g = '@';
    for (Id id = 1; id <= 3; id++) {
        r.starts[id] = {id};
        r.starts[id].stack = {{int(id)}};
    }
    Engine meet(r);
    meet.render({buf, 2});
    check(meet.fish[3].status == "&" && meet.fish[2].stack.back().n == 1);
    auto single = decode(blank(2, 1));
    single.c[0].g = '?';
    single.c[0].action = 1;
    single.actions[1] = {"yield", {}};
    Engine s1(single);
    single.starts[99] = {99};
    Engine s2(single);
    s1.render({buf, 64});
    s2.render({buf, 64});
    check(s1.fish[1].rng == s2.fish[1].rng);
    Engine mail(single);
    auto &recv = mail.fish[1];
    recv.status = "recv";
    for (int k = 0; k < 70; k++)
        mail.messages.emplace_back(1, V{k});
    mail.commit();
    check(recv.mail.size() == 63 && recv.stack[0].n == 0 && recv.mail.back().n == 63);
    recv.status = "sync";
    recv.event = 27;
    mail.signals.insert(27);
    mail.commit();
    check(recv.due == 1 && recv.status == "sleeping");
    auto m = decode(blank(5, 3));
    m.c[0].p = m.c[1].p = 8;
    m.c[4].p = 1;
    m.rebuild();
    Engine edits(m);
    edits.writes = {{1, {{0, 0}, {1, 0}, {2, 8}}}, {1, {{2, 9}}}};
    edits.commit();
    check(edits.p.c[0].p == 8 && edits.p.c[2].p == 9);
    edits.writes = {{1, {{0, 1}, {2, 12}}}};
    edits.commit();
    check(edits.p.c[2].p == 9);
    rejects([&] { edits.mutate(edits.fish[1], "clone", {{0}, {0}, {3}, {0}}, ""); });
    edits.mutate(edits.fish[1], "move", {{0}, {0}, {0}, {1}}, "");
    edits.commit();
    check(edits.p.c[5].p == 8 && !edits.p.c[0].p);
    auto rings = decode(blank(9, 9));
    for (int i = 0; i < 81; i++) {
        int x = i % 9, y = i / 9;
        int k = min({x, y, 8 - x, 8 - y});
        rings.c[i].p = k % 2 ? 0 : 8;
    }
    rings.rebuild();
    check(rings.bodies.size() == 3 && rings.bodies[0].geo["o"] == 1 && rings.bodies[1].geo["o"] == 1);
    auto checker = decode(blank(128, 128));
    for (int i = 0; i < 128 * 128; i++)
        checker.c[i].p = 8 + (i + i / 128) % 2;
    checker.rebuild();
    check(checker.bodies.size() == 16384 && checker.bodies[129].geo["n"] == 4);
    {
        auto read = [](Id, string) { return V{}; };
        auto tick = [&](Graph &g) { return g.process(8000, p, f, read).l; };
        auto raw = [&](Graph &g) { return int(tick(g) * 32768); };
        Graph horn("(out (horn 16 2))"), saw("(out (saw 16 2))");
        for (int v : {-256, -512, -256, 0, 256, 512, 256})
            check(raw(horn) == v);
        for (int v : {256, 512, -256, 0, 256})
            check(raw(saw) == v);
        Graph shwave("(out (shwave 64 64 64))"), salt("(out (salt 64 64 64))");
        check(raw(shwave) == 4096 && raw(shwave) == 10240);
        check(raw(salt) == 16384 && raw(salt) == 8192);
        Graph slew("(out (shslew 1 64 32))");
        for (int v : {64, 128, 192, 192})
            check(raw(slew) == v);
        Graph pulse("(out (shpulse (gate) 100))"), gear("(out (gear (gate) 2))"),
            swoop("(out (swoop (gate) 64 1))");
        f.gate = true;
        check(raw(pulse) == 25600 && raw(pulse) == 25596);
        check(raw(gear) == 256 && raw(gear) == 256);
        for (int v :
             {64, 128, 192, 256, 256, 192, 128, 64, 0, -64, -128, -192, -256, -192, -128, -64, 0, 0})
            check(raw(swoop) == v);
        f.gate = false;
        check(raw(gear) == 256);
        f.gate = true;
        check(raw(gear) == -512);
        f.gate = false;
        Graph ma("(out (saw 16 2 64 1))");
        Graph env("(out (shenv (gate) 128 0.25 0 0 0.25 1))");
        f.gate = true;
        for (float target : {0, 64, 128, 128, 112, 0, 0})
            check(tick(env) == target, "extended envelope timing");
        f.gate = false;
        tick(env);
        f.gate = true;
        check(tick(env) == 0 && tick(env) == 64);
        Graph horse("(out (press (horse 80 40 64 64) 10 80 40))");
        float peak = 0;
        for (int i = 0; i < 1000; i++)
            peak = max(peak, abs(tick(horse)));
        check(peak > .02f && peak <= 1);
        Graph refl("(out (reflect 96 32))");
        check(tick(refl) == .25f);
        Graph zither("(out (zither (gate) 7 1))");
        check(abs(tick(zither)) > .1f);
        f.gate = false;
        rejects([] { Graph bad("(out (shenv (gate) 1 2))"); });
        check(raw(ma) == 384);
        rejects([] { Graph bad("(out (horn 1))"); });
        // Remaining Wanilla operators. Expected values follow the signed Shmat branches by hand.
        auto expect = [&](string expr, vector<int> want) {
            Graph g("(out " + expr + ")", 8000);
            g.prepare(8000, 1, 1, 1);
            for (auto &n : g.nodes)
                n.rng = 0; // The hardware noise registers start at zero.
            for (size_t i = 0; i < want.size(); i++) {
                int got = raw(g);
                check(got == want[i], expr + " sample " + to_string(i) + " gave " + to_string(got));
            }
        };
        // Alternates high and low, so it rises on every second sample.
        const string clock = "(square (fourses 127 127 1 -1))";
        expect(clock, {0, 32767, 0, 32767});
        expect("(toggle " + clock + " 64)", {0, 16384, 16384, 0, 0, 16384});
        expect("(togo " + clock + " 0 1 2 3)", {256, 512, 512, 768, 768, 256});
        expect("(togo 0 " + clock + " 1 2 3)", {256, 768, 768, 512, 512, 256});
        expect("(ladder 9 1 2 3)", {768});
        expect("(ladder -13 1 2 3)", {256});
        expect("(mount 127 1)", {-1, -1, -2, -2});
        expect("(wheel 127 0)", {0, 0, 1, 1});
        expect("(wheel 0 127)", {-1, -1, -2});
        expect("(smoke)", {13849, -16794, 31223});
        expect("(fourses 32 16 2 -1)", {-256, -256, 256, 512, 256});
        expect("(sauce 1 (smoke))", {0, -16794, -16794});
        expect("(salsa " + clock + " (smoke))", {0, -16794, -16794});
        expect("(return 100 30)", {2560});
        expect("(return -100 30)", {-2560});
        expect("(return 5 0)", {1280});
        expect("(shreflect 20 30)", {5120});
        expect("(shreflect 40 30)", {-5120});
        expect("(shreflect 70 30)", {5120});
        expect("(and 100 7)", {1024});
        expect("(xor 100 7)", {25344});
        expect("(square 3 4)", {0});
        expect("(square 5 4)", {32767});
        expect("(modo 3 5)", {3840});
        expect("(worm -2)", {511, 511});
        expect("(scale 0)", {8192});
        expect("(scale 68)", {16384});
        expect("(scale -128)", {2222});
        expect("(shpress 64 0 0 64)", {8192});
        expect("(shleak 64 0)", {16384, 16384});
        expect("(shcomb 4 1 1)", {512, 768, 896, 960, 992, 1008, 1016, 1020});
        // Long runs through live nodes: audible, bounded and free of stuck state.
        for (string expr :
             {"(fog (gate) 8 96 40 60)", "(haze (gate) 8 96 20 60)", "(swamp (gate) 8 60 40 60)",
              "(string (gate) 1 4 120)", "(shzither (gate) 30)", "(water (gate) 8 30)",
              "(shdust 20)", "(shpress (horn 48 96) 64 16 127)", "(shleak (horn 48 96 64 64) 4)",
              "(shcomb (horn 16 90) 1 9 100)"}) {
            Graph g("(out " + expr + ")", 8000);
            g.prepare(8000, 1, 1, 1);
            float loud = 0, tail = 0;
            for (int i = 0; i < 40000; i++) {
                f.gate = i > 10 && i < 20;
                float v = abs(tick(g));
                check(v <= 1, expr + " range");
                loud = max(loud, v);
                if (i > 39000)
                    tail = max(tail, v);
            }
            bool struck = expr.find("(gate)") != string::npos;
            check(loud > .02f, expr + " silent " + to_string(loud));
            check(!struck || tail < loud * .25f, expr + " never decays " + to_string(tail));
        }
        f.gate = false;
        // SHLsp_extended ports. tests/integration/compare_fish.py checks these against the source.
        auto scaled = [&](string expr, vector<float> want) {
            Graph g("(out " + expr + ")", 8000);
            g.prepare(8000, 1, 1, 1);
            for (size_t i = 0; i < want.size(); i++)
                check(tick(g) == want[i], expr + " sample " + to_string(i));
        };
        scaled("(clock 4000 hz)", {0, 0, 1, 1, 2, 2});
        scaled("(clock 0.25 ms)", {0, 0, 1, 1, 2});
        scaled("(clock 0 ms)", {0, 0, 0});
        scaled("(counter (clock 8000 hz) 3 5)", {5, 6, 7, 5});
        scaled("(counter -1 4)", {3});
        scaled("(sequence (clock 8000 hz) 7 8 9)", {7, 8, 9, 7});
        scaled("(sequence -1 7 8 9)", {9});
        scaled("(xsauce 3 (xmul (clock 8000 hz)))", {0, 0, 2 / 128.f, 2 / 128.f, 2 / 128.f, 5 / 128.f});
        scaled("(shenv (clock 4000 hz) 8 0 0)", {8, 8, 8});
        // Shared clocks keep their type through a tap, and envelopes drive Shlisp byte inputs.
        scaled("(mix (mul (clock@9 8000 hz) 0) (sequence (tap 9) 7 8 9))", {7, 8, 9, 7});
        check(Graph("(out (shwave (saw 16 2) 1 (shenv (gate) 90 0 0)))").nodes.back().control);
        for (auto bad : {"(out (clock 120))", "(out (clock 120 rms))", "(out (sequence 1))", "(out (xsaw 1))"})
            rejects([&] { Graph g(bad); });
        // Slow DC removal must settle a constant input to nothing.
        Graph dc("(out (shleak 64 4))");
        float rest = 1;
        for (int i = 0; i < 65536; i++)
            rest = abs(tick(dc));
        check(rest < .01f, "leak settles");
        check(Graph("(out (string 0 1 4 1))").memory > Graph("(out (horn 1 4 1 0))").memory + 8000);
        rejects([] { Graph bad("(out (togo 0 0))"); });
        rejects([] { Graph bad("(out (fog 0 1 1 1))"); });
    }
    for (string seconds : {"0.000125", "0.0001875"}) {
        Graph g("(out (delay (trig) " + seconds + " 1))", 8000);
        g.prepare(8000, 1, 1, 1);
        auto read = [](Id, string) { return V{}; };
        f.trig = true;
        check(g.process(8000, p, f, read).l == 0);
        f.trig = false;
        float a = g.process(8000, p, f, read).l, b = g.process(8000, p, f, read).l;
        check(a == (seconds == "0.000125" ? 1.f : .5f) && a + b == 1);
    }
    for (auto name : {"geometry", "feedback", "orientation", "snapshot"}) {
        auto j = load(string(name) + ".shoal");
        auto bad = j;
        bad["version"] = 2;
        rejects([&] { decode(bad); });
        bad = j;
        bad["fish"][0]["id"] = 0;
        rejects([&] { decode(bad); });
        bad = j;
        bad["grid"]["cells"][0][2] = 1;
        rejects([&] { decode(bad); });
    }
    auto j = load("feedback.shoal");
    j["instruments"][0]["name"] = "鯉";
    j["extensions"] = {{"retained", true}};
    auto copy = canonical(j);
    check(copy == canonical(copy));
    cout << "Parser mutation seed 7251\n";
    mt19937 rng(7251);
    for (int i = 0; i < 2000; i++) {
        auto str = i % 2 ? string("(out (wave (add 2 3)))") : j.dump();
        str[rng() % str.size()] = char(rng() % 128);
        try {
            if (i % 2) {
                Graph graph(str);
            } else {
                decode(J::parse(str));
            }
        } catch (exception &) {
        }
    }
    {
        auto config = decode(blank(2, 1));
        config.bpm = 121;
        config.units = 7;
        Engine wide(config);
        Fish subject;
        subject.rate = V::ratio(2147483647, 2147483646);
        wide.sleep(subject, V::ratio(2147483645, 2147483643));
        check(subject.due == 3400 && subject.frac == 1014180329, "wide fractional clock");
        auto source = blank(2, 2);
        source["fish"].push_back({{"id", 2}, {"x", 0}, {"y", 1}, {"dir", "E"}});
        source["actions"] =
            J::array({J{{"id", 1}, {"op", "sync"}, {"args", J::array({UINT32_MAX})}},
                      J{{"id", 2}, {"op", "signal"}, {"args", J::array({UINT32_MAX})}}});
        source["grid"]["cells"] = {
            {0, 0, 0, " ", 1}, {0, 1, 0, " ", 2}, {1, 0, 0, "@", 0}, {1, 1, 0, "@", 0}};
        Engine sync(decode(source));
        sync.render({buf, 2});
        check(sync.fish.at(1).status == "dead");
        auto retry = decode(blank(2, 1));
        retry.c[0].g = ':';
        retry.c[1].g = '@';
        Engine restarted(retry);
        restarted.render({buf, 1});
        check(restarted.failed);
        restarted.fish.at(1).push({4});
        restarted.resume(1);
        restarted.render({buf, 1});
        check(!restarted.failed && restarted.fish.at(1).stack.size() == 2);
        for (Id i = 1; i <= 256; i++)
            retry.starts[i] = {i};
        Engine recycle(retry);
        recycle.fish.at(2).status = "dead";
        recycle.run(recycle.fish.at(1), "*");
        recycle.commit();
        check(recycle.fish.contains(257) && !recycle.fish.contains(2) && recycle.fish.size() == 256);
        Graph folded("(out (mul (add 1 2) 0.0000100))");
        check(folded.nodes[1].folded && folded.print() == "(out@1 (mul@2 (add@3 1 2) 0.00001))");
        auto bad = load("feedback.shoal");
        bad["instruments"][0]["expr"] = "(out\n (add 1))";
        try {
            decode(bad);
            check(false);
        } catch (const SourceError &error) {
            check(error.pointer == "/instruments/0/expr" &&
                  string(error.what()).find("line 2") != string::npos);
        }
    }
}
