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
    auto j = load("../../examples/SpringTide.shoal");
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
int main() {
    noteTests();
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
