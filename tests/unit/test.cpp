#include <shoal/engine.hpp>
#include <shoal/core.hpp>
#if !CORE_ONLY
#include <shoal/edit.hpp>
#endif
using namespace shoal;
int main() {
    Grid g;
    g.w = g.h = 3;
    g.c.assign(9, {8});
    g.c[4] = {};
    g.scan();
    auto z = g.bodies[0].geo;
    check(z["o"] == 1 && z["p"] == 16 && z["a"] == 8);
    for (int i = 2; i <= 19; i++) {
        set<string> s;
        for (int j = 2; j <= 19; j++)
            s.insert(boundary(i, j));
        check(s.size() == 18 && boundary(i, 0) == "continue");
    }
#if !CORE_ONLY
    for (string name : {"geometry", "orientation", "snapshot", "feedback"}) {
        auto j = canonical(load(name + ".shoal"));
        check(canonical(j) == j);
    }
    auto project = [](string s) { return decode(load(s + ".shoal")); };
    Stereo buf[6000]{};
    Engine a(project("geometry"));
    a.render(buf);
    auto &f = a.fish[1];
    check(f.pos == 3 && f.due == 6000 && f.stack == vector<V>{{2}} && f.status == "sleeping");
    a.render({buf, 1});
    check(f.pos == 4 && f.status == "dead" && f.stack == vector<V>{{2}, {2}});
    Engine d(project("orientation"));
    d.render({buf, 1});
    check(d.fish[1].stack.at(0).n == 3 && d.fish[2].stack.at(0).n == 2);
    auto loop = project("geometry");
    loop.c.assign(5, {});
    loop.rebuild();
    Engine l(loop);
    l.render({buf, 1});
    check(l.failed);
    Fish h;
    for (int k : {857, 1714, 2571}) {
        l.sleep(h, V::ratio(1, 7));
        check(h.due == k);
    }
    check(calc("div", V::ratio(3, 2), V::ratio(9, 4)) == V::ratio(2, 3));
    check(calc("add", {127}, {1}, true).n == -128);
    auto j = load("snapshot.shoal");
    for (int k = 0; k < 2; k++) {
        Engine b(decode(j));
        int conflicts = 0;
        b.trace = [&](auto &e) {
            if (e.op == "W_CONFLICT" && e.id == 1)
                conflicts++;
        };
        b.render({buf, 1});
        check(conflicts == 1 && b.p.c[8].p == 12 && b.fish[3].stack == vector<V>{{0}});
        reverse(j["fish"].begin(), j["fish"].end());
    }
    auto pair = project("orientation");
    pair.c[0] = {0, '&'};
    pair.starts[2].pos = 0;
    for (auto &[id, z] : pair.starts)
        z.stack = {{int(id)}};
    pair.rebuild();
    Engine r(pair);
    r.render({buf, 1});
    check(r.fish[1].stack.back().n == 2 && r.fish[2].due == 1);
    auto base = project("feedback");
    Engine edit(base);
    edit.render({buf, 1});
    auto updated = base;
    updated.ins[1].expr = "(out@1 0.03125)";
    updated.c[4].p = 8;
    edit.edit(base, updated, {{1, Graph(updated.ins[1].expr)}});
    check(edit.voices[1].fade == 128 && edit.p.c[4].p == 8);
    edit.render({buf, 1});
    check(buf[0].l > .001953125f && buf[0].l < .0021f);
    auto old = project("geometry");
    Engine captured(old);
    captured.render({buf, 1});
    auto modified = old;
    modified.c[3].g = '$';
    captured.edit(old, modified, {});
    captured.render(buf);
    check(captured.fish[1].stack.size() == 2);
    Engine debug(project("geometry"));
    debug.step(false);
    check(debug.partial && debug.fish[1].phase == 1);
    debug.step(true);
    check(debug.frame == 6000);
    debug.step(false);
    check(debug.fish[1].stack.size() == 2);
    debug.step(true);
    check(debug.fish[1].status == "dead");
    auto doc = blank(5, 1);
    auto grid = decode(doc);
    draw(grid, 0, 1, 8, "Rect");
    draw(grid, 2, 2, 9, "Pen");
    draw(grid, 3, 3, 15, "Pen");
    grid.c[3].g = ':';
    grid.c[4].g = '@';
    putCells(doc, grid);
    check(decode(doc).c == project("geometry").c);
    auto docD = blank(3, 2);
    auto gridD = decode(docD);
    draw(gridD, 0, 0, 10, "Fill");
    gridD.c[0].action = gridD.c[2].action = 1;
    gridD.c[1].g = gridD.c[5].g = '@';
    putCells(docD, gridD);
    upsert(docD["actions"], 1, J{{"id", 1}, {"op", "push"}, {"args", J::array({J{{"geo", "depth"}}})}});
    upsert(docD["fish"], 2, J{{"id", 2}, {"x", 2}, {"y", 0}, {"dir", "S"}});
    check(canonical(docD) == canonical(load("orientation.shoal")));
    for (int chunk : {1, 17, 65}) {
        Engine c(project("feedback"));
        for (int i = 0; i < 65; i += chunk)
            c.render({buf + i, size_t(min(chunk, 65 - i))});
        check(c.fish[1].stack == vector<V>{V::fixed(0), V::fixed(.015625)});
        for (int i = 0; i < 64; i++)
            check(buf[i].l == .001953125f && buf[i].r == buf[i].l);
    }
    auto src = project("orientation");
    Fish test;
    test.gate = test.trig = true;
    test.reg[2] = {3};
    test.geo["a"] = 6;
    auto read = [](Id, string) { return V::fixed(.5); };
    for (auto [expr, expected] : map<string, float>{{"geo a", 6},
                                                    {"anchor 0 0 a", 6},
                                                    {"reg 2", 3},
                                                    {"gate", 1},
                                                    {"trig", 1},
                                                    {"meter 0 mono", .5},
                                                    {"add 1 2", 3},
                                                    {"sub 3 2", 1},
                                                    {"mul 2 4", 8},
                                                    {"div 5 2", 2.5},
                                                    {"mix 1 2 3", 6},
                                                    {"wave 440", 0},
                                                    {"pulse 10 0.5", 1},
                                                    {"dust 48000", 1},
                                                    {"walk 0 1", 0},
                                                    {"clip 5 2", 2},
                                                    {"fold 3 2", 1},
                                                    {"leak 1 0.5", 1},
                                                    {"hold 2 1", 2},
                                                    {"slew 1 0 0", 1},
                                                    {"env 1 0 1", 1},
                                                    {"res 1 0 0.5", .5},
                                                    {"delay 1 0 1", 0},
                                                    {"comb 1 0 0 1", 0},
                                                    {"add@3 1 (feed 3)", 1},
                                                    {"add (pulse@3 10 1) (tap 3)", 2}}) {
        Graph g("(out (" + expr + "))");
        g.prepare(48000, 1, 1, 1);
        check(g.process(48000, src, test, read).l == expected, expr);
        check(Graph(g.print()).print() == g.print());
    }
    Graph noise("(stereo (noise) (noise))");
    noise.prepare(48000, 1, 1, 1);
    Graph copy = noise;
    check(noise.process(48000, src, test, read).r == copy.process(48000, src, test, read).r);
    for (string s : {"(left 1)", "(right 1)"}) {
        auto out = Graph(s).process(48000, src, test, read);
        check(out.l + out.r == 1 && out.l != out.r);
    }
    for (string s : {"(out (add@2 1 (tap 2)))", "(out (mul 1))", "(out@1 (gate@1))"}) {
        bool bad = false;
        try {
            Graph u(s);
        } catch (...) {
            bad = true;
        }
        check(bad);
    }
#endif
}
