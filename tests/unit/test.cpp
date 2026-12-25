#include <shoal/engine.hpp>
#include <shoal/core.hpp>
#if !CORE_ONLY
#include <shoal/edit.hpp>
#include <shoal/notes.hpp>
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
    {
        // The plain subtractive and FM pieces, measured rather than compared with stored sound.
        auto play = [&](string expr, int frames, Fish &who) {
            Graph g(expr);
            g.prepare(48000, 1, 1, 1);
            check(Graph(g.print()).print() == g.print(), expr);
            vector<Stereo> out;
            for (int i = 0; i < frames; i++)
                out.push_back(g.process(48000, src, who, read));
            return out;
        };
        auto loud = [](const vector<Stereo> &b, size_t from = 0) {
            float most = 0;
            for (size_t i = from; i < b.size(); i++)
                most = max({most, abs(b[i].l), abs(b[i].r)});
            return most;
        };
        auto rising = [](const vector<Stereo> &b) {
            int n = 0;
            for (size_t i = 1; i < b.size(); i++)
                n += b[i - 1].l <= 0 && b[i].l > 0;
            return n;
        };
        for (auto [expr, hz] : map<string, int>{{"(out (sawtooth 440))", 440},
                                                {"(out (tri 440))", 440},
                                                {"(out (fm 440 2 1.5))", 440},
                                                {"(out (sawtooth (note 57)))", 220},
                                                {"(out (wave (note 81)))", 880},
                                                {"(out (sawtooth 6000))", 6000}}) {
            auto b = play(expr, 48000, test);
            check(abs(rising(b) - hz) <= 1 && loud(b) > .7 && loud(b) <= 1.01, expr);
        }
        // A rounded sawtooth carries less false low rumble than a plain ramp at a high pitch.
        check(loud(play("(out (low (sawtooth 9000) 400 0))", 48000, test), 4800) < .02);
        // Low keeps what is under its frequency, high what is over it, band what is near it.
        check(loud(play("(out (low (wave 100) 1000 0))", 9600, test), 4800) > .95);
        check(loud(play("(out (low (wave 10000) 1000 0))", 9600, test), 4800) < .02);
        check(loud(play("(out (high (wave 10000) 1000 0))", 9600, test), 4800) > .95);
        check(loud(play("(out (high (wave 100) 1000 0))", 9600, test), 4800) < .02);
        check(loud(play("(out (band (wave 1000) 1000 0.5))", 9600, test), 4800) > .9);
        check(loud(play("(out (band (wave 60) 1000 0.5))", 9600, test), 4800) < .1);
        // Ring lifts what sits at the filter's own frequency, and stays in bounds when swept.
        check(loud(play("(out (low (wave 1000) 1000 0.8))", 9600, test), 4800) > 3);
        auto swept = loud(play("(out (low (noise) (add 2000 (mul 1900 (wave 900))) 0.97))", 48000, test));
        check(isfinite(swept) && swept < 200);
        {
            Fish key;
            key.gate = true;
            Graph g("(out (adsr (gate) 0.01 0.1 0.5 0.2))");
            g.prepare(48000, 1, 1, 1);
            auto step = [&](int frames) {
                float v = 0;
                for (int i = 0; i < frames; i++)
                    v = g.process(48000, src, key, read).l;
                return v;
            };
            check(abs(step(240) - .5f) < .01);  // Half way up after half the rise.
            check(abs(step(250) - 1) < .02);    // The top.
            check(abs(step(2400) - .75f) < .02); // Half way down to the held level.
            check(abs(step(9600) - .5f) < .001); // Held for as long as the note is.
            key.gate = false;
            check(abs(step(4800) - .25f) < .01); // Half way through the fade.
            check(step(5000) == 0);
            key.gate = true;
            check(step(480) > .99f); // A new note starts again from where the level is.
        }
        auto keys = notes::tables(Graph("(out (tri (note (sequence (mul (geo h) 0.015625) 72 60 64 67))))"));
        check(keys.size() == 1 && notes::name(keys, 1) == "C4" && notes::name(keys, 2) == "E4" &&
              abs(keys[0][3] - 391.995) < .01);
                auto driven = play("(out (drive (wave 440) 8))", 4800, test);
        check(loud(driven) > .99 && loud(driven) <= 1);
        check(loud(play("(out (drive (wave 440) 0))", 480, test)) == 0);
        for (auto [expr, sides] : map<string, std::pair<float, float>>{{"(pan 1 -1)", {1, 0}},
                                                                  {"(pan 1 1)", {0, 1}},
                                                                  {"(pan 1 0)", {1, 1}},
                                                                  {"(pan 1 0.5)", {.5, 1}}}) {
            auto b = play(expr, 1, test);
            check(b[0].l == sides.first && b[0].r == sides.second, expr);
        }
        // Chorus keeps the note and adds a moving copy. Reverb rings on after its input stops.
        auto thick = play("(out (chorus (sawtooth 220) 0.6 0.5))", 48000, test);
        check(loud(thick) > .6 && loud(thick) < 1.3);
        auto room = play("(out (reverb (mul (noise) (gate)) 0.8 1))", 4800, test);
        Graph tail("(out (reverb (mul (noise) (gate)) 0.8 1))"), dry("(out (reverb (mul (noise) (gate)) 0.8 0))");
        for (auto *g : {&tail, &dry})
            g->prepare(48000, 1, 1, 1);
        Fish hit;
        hit.gate = true;
        float early = 0, late = 0, plain = 0;
        for (int i = 0; i < 96000; i++) {
            hit.gate = i < 4800;
            float v = abs(tail.process(48000, src, hit, read).l);
            plain = max(plain, i >= 4800 ? abs(dry.process(48000, src, hit, read).l) : 0);
            if (i >= 9600 && i < 14400)
                early = max(early, v);
            if (i >= 86400)
                late = max(late, v);
        }
        check(early > .01 && late < early * .2 && plain == 0);
        check(Graph("(out (reverb 0 1 1))", 48000).memory > Graph("(out (low 0 1 1))", 48000).memory + 7000 * sizeof(float));
        // The second plain set. Pitch is the strongest repeat in the sound, to a fraction of a sample.
        auto pitch = [&](const vector<Stereo> &b, size_t from, double guess) {
            double best = -1, at = 0;
            for (double cents = -60; cents <= 60; cents += 2) {
                double hz = guess * pow(2., cents / 1200), re = 0, im = 0;
                for (int i = 0; i < 24000; i++) {
                    double w = .5 - .5 * cos(2 * numbers::pi * i / 24000), a = 2 * numbers::pi * hz * i / 48000;
                    re += w * b[from + i].l * cos(a), im += w * b[from + i].l * sin(a);
                }
                if (double e = re * re + im * im; e > best)
                    best = e, at = cents;
            }
            return at;
        };
        auto struck = [&](string expr, int frames, vector<int> at) {
            Graph g(expr);
            check(Graph(g.print()).print() == g.print(), expr);
            g.prepare(48000, 1, 1, 1);
            Fish who;
            who.gate = true;
            vector<Stereo> out;
            for (int i = 0; i < frames; i++) {
                who.trig = ranges::count(at, i) > 0;
                out.push_back(g.process(48000, src, who, read));
            }
            return out;
        };
        for (auto [expr, hz] : map<string, double>{{"(out (super 220 0))", 220},
                                                   {"(out (hollow 220 0.3))", 220},
                                                   {"(out (tear 220 2.5))", 220},
                                                   {"(out (wave (glide (note 57) 0.05)))", 220},
                                                   {"(out (pluck (trig) 110 4 0.5))", 110},
                                                   {"(out (pluck (trig) 440 4 0.2))", 440},
                                                   {"(out (pluck (trig) 1760 4 0.9))", 1760},
                                                   {"(out (chime (trig) 440 3 0))", 440},
                                                   {"(out (chime (trig) 440 3 1))", 440}}) {
            auto b = struck(expr, 48000, {0});
            check(loud(b) <= 2, expr);
            check(abs(pitch(b, 12000, hz)) <= 6, expr);
        }
        // Clean at high pitches: little below the note.
        for (string s : {"(hollow 9000 0.5)", "(tear 4500 1)"})
            check(loud(play("(out (low " + s + " 300 0))", 48000, test), 4800) < .03, s);
        // A hollow tone spends its width up and the rest down.
        {
            auto b = play("(out (hollow 100 0.25))", 48000, test);
            check(abs(ranges::count_if(b, [](auto &q) { return q.l > 0; }) - 12000) < 250);
        }
        // Ring is the time to fade to a thousandth.
        for (string s : {"pluck (trig) 440 0.5 1", "chime (trig) 440 0.5 1"}) {
            auto b = struck("(out (" + s + "))", 48000, {0});
            float a = 0, z = 0;
            for (int i = 2400; i < 4800; i++)
                a = max(a, abs(b[i].l));
            for (int i = 26400; i < 28800; i++)
                z = max(z, abs(b[i].l));
            check(z < a * .004 && z > a * .0001, s);
        }
        // Notes that touch: the gate stays up, a strike does not.
        {
            auto count = [&](string g) {
                auto b = struck("(out (adsr " + g + " 0 0.01 0 0.01))", 6000, {0, 2000, 4000});
                int n = b[0].l > .9;
                for (size_t i = 1; i < b.size(); i++)
                    n += b[i].l > .9 && b[i - 1].l <= .9;
                return n;
            };
            check(count("(gate)") == 1 && count("(strike)") == 3);
        }
        // Glide starts on its value, then moves evenly in pitch and arrives.
        {
            Graph g("(out (glide (reg 2) 0.1))");
            g.prepare(48000, 1, 1, 1);
            Fish who;
            who.reg[2] = {100};
            check(g.process(48000, src, who, read).l == 100);
            who.reg[2] = {400};
            float half = 0, last = 0;
            for (int i = 0; i < 4800; i++) {
                last = g.process(48000, src, who, read).l;
                if (i == 722)
                    half = last; // Half the pitch distance is one octave up.
            }
            check(abs(half - 200) < 3 && abs(last - 400) < 8);
        }
        // Deep falls away twice as steeply as low, and sings at full ring without running off.
        {
            float gentle = loud(play("(out (low (mul 0.1 (wave 4000)) 1000 0))", 9600, test), 4800),
                  steep = loud(play("(out (deep (mul 0.1 (wave 4000)) 1000 0))", 9600, test), 4800);
            check(steep < gentle * .2 && loud(play("(out (deep (mul 0.1 (wave 100)) 2000 0))", 9600, test), 4800) > .09);
            auto sing = play("(out (deep (mul 0.001 (noise)) 500 1))", 96000, test);
            check(loud(sing, 72000) > .05 && loud(sing) <= 1 && abs(pitch(sing, 72000, 500)) < 30);
            check(loud(play("(out (deep (mul 5 (noise)) (add 3000 (mul 2900 (wave 700))) 1))", 48000, test)) <= 1);
        }
        // Each vowel lets its own first tone through best.
        for (auto [which, near] : map<string, std::pair<string, string>>{{"0", {"730", "270"}}, {"2", {"270", "730"}}, {"4", {"300", "1500"}}})
            check(loud(play("(out (vowel (wave " + near.first + ") " + which + "))", 19200, test), 9600) >
                      3 * loud(play("(out (vowel (wave " + near.second + ") " + which + "))", 19200, test), 9600), which);
        {
            set<float> heights;
            int moves = 0;
            auto b = play("(out (crush (wave 100) 3 1000))", 48000, test);
            for (size_t i = 0; i < b.size(); i++)
                heights.insert(b[i].l), moves += i && b[i].l != b[i - 1].l;
            check(heights.size() <= 9 && moves <= 1000);
        }
        check(loud(play("(out (phaser (sawtooth 220) 0.5 1))", 96000, test)) < 2);
        // Echo gives the sound, then repeats at even times, each quieter.
        {
            auto b = struck("(out (echo (trig) 0.1 0.5 0))", 24000, {0});
            auto most = [&](int at) {
                float v = 0;
                for (int i = at - 20; i < at + 20; i++)
                    v = max(v, abs(b[i].l));
                return v;
            };
            check(b[0].l == 1 && most(4800) > .3 && most(9600) < most(4800) && most(9600) > .1 && most(7200) < .001);
            auto dull = struck("(out (echo (trig) 0.1 0.5 1))", 24000, {0});
            check(abs(dull[4801].l) < most(4800) * .5);
            check(loud(play("(out (echo (noise) 2 0.98 0))", 192000, test)) < 10);
        }
        for (string bad : {"(out (pan 1 0))", "(pan (pan 1 0) 0)", "(out (low 1 2))", "(out (adsr (gate) 1 1 1))"}) {
            bool failed = false;
            try {
                Graph u(bad);
            } catch (...) {
                failed = true;
            }
            check(failed, bad);
        }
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
