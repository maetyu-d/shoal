#include <shoal/engine.hpp>
#include <shoal/core.hpp>
#if !CORE_ONLY
#include <shoal/edit.hpp>
#include <shoal/notes.hpp>
#include <shoal/wav.hpp>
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
        // Drums, movement, recordings and mixing.
        {
            auto rms = [](const vector<Stereo> &b, int from, int to) {
                double e = 0;
                for (int i = from; i < to; i++)
                    e += b[i].l * b[i].l;
                return sqrt(e / (to - from));
            };
            auto level = [&](string expr, int from = 48000, int to = 96000) { return rms(struck(expr, to, {0}), from, to); };
            auto db = [](double a, double b) { return 20 * log10(a / b); };
            // Each drum sounds from its strike, dies on time, stops for good, and strikes again.
            for (string drum : {"(kick (strike) 50 0.3 0.5)", "(snare (strike) 190 0.3 0.6)", "(hat (strike) 0.3 0.5)"}) {
                auto b = struck("(out " + drum + ")", 72000, {0, 48000});
                check(b[0].l == 0 && rms(b, 0, 2400) > .05 && loud(b) <= 1, drum + " sounds");
                check(rms(b, 13400, 15400) < rms(b, 0, 2400) * .02 && rms(b, 40000, 48000) < 1e-4, drum + " dies");
                check(rms(b, 48000, 50400) > .05, drum + " again");
            }
            auto kick = struck("(out (kick (strike) 50 4 1))", 72000, {0});
            check(abs(pitch(kick, 24000, 50)) <= 6, "kick settles on its pitch");
            auto early = [&](string punch) {
                auto b = struck("(out (kick (strike) 50 1 " + punch + "))", 1200, {0});
                return rising(b);
            };
            check(early("1") > early("0") + 1, "kick punch");
            // More snap and more metal change the balance between tone and hiss.
            auto change = [&](string expr) { // How much moves from one sample to the next: higher is brighter.
                auto b = struck(expr, 4800, {0});
                double d = 0;
                for (int i = 1; i < 4800; i++)
                    d += pow(b[i].l - b[i - 1].l, 2);
                return sqrt(d / 4800) / rms(b, 0, 4800);
            };
            check(change("(out (snare (strike) 190 0.2 1))") > 2 * change("(out (snare (strike) 190 0.2 0))"), "snare snap");
            check(change("(out (hat (strike) 0.2 0))") > .8 && change("(out (hat (strike) 0.2 1))") > .8, "hat has no lows");
            // Fall reaches full in a thousandth of a second and a thousandth of that on time.
            auto fall = struck("(out (fall (strike) 0.5))", 48000, {0, 12000});
            check(fall[60].l > .95 && fall[24060].l > .015, "fall starts");
            check(abs(db(fall[12000 + 24048].l, 1) + 60) < 1.5, "fall is on time");
            // Drift is random, smooth, in range, and moves at its speed.
            auto drift = play("(out (drift 4))", 480000, test);
            float jump = 0, low = 1, high = -1;
            for (size_t i = 1; i < drift.size(); i++)
                jump = max(jump, abs(drift[i].l - drift[i - 1].l)), low = min(low, drift[i].l), high = max(high, drift[i].l);
            check(low >= -1 && high <= 1 && high - low > 1.5 && jump <= 2 * numbers::pi / 2 * 4 / 48000 * 1.01, "drift");
            // Beats follow the tempo.
            auto beat = play("(out (beats 0.75))", 2, test);
            check(abs(beat[0].l - .75f * 60 / src.bpm) < 1e-6f, "beats");
            // Morph keeps its pitch, passes through its four shapes and stays clean up high.
            for (string shape : {"0", "0.5", "1", "1.7", "2", "2.5", "3"}) {
                auto b = play("(out (morph 220 " + shape + "))", 48000, test);
                check(abs(pitch(b, 1000, 220)) <= 6 && loud(b) <= 1.01, "morph " + shape);
            }
            auto pure = play("(out (morph 440 0))", 4800, test), wave = play("(out (wave 440))", 4800, test);
            for (int i = 0; i < 4800; i++)
                check(abs(pure[i].l - wave[i].l) < 1e-5f, "morph starts pure");
            check(level("(out (morph 440 3))") > level("(out (morph 440 0))") * 1.3, "morph ends hollow");
            // Squash brings quiet up and leaves full level where it was.
            string soft = "(mul 0.03 (wave 440))";
            check(db(level("(out (squash " + soft + " 1))"), level("(out " + soft + ")")) > 18, "squash lifts");
            check(abs(db(level("(out (squash (wave 440) 1))"), level("(out (wave 440))"))) < 3, "squash holds full");
            check(abs(db(level("(out (squash " + soft + " 0))"), level("(out " + soft + ")"))) < .1, "squash off");
            // Duck makes way while the other sound is there, then returns in the time given.
            auto duck = struck("(out (duck 1 (trig) 1 0.2))", 24000, {0});
            check(duck[0].l > .98 && duck[23000].l > .999, "one tick is too short to duck far");
            auto held = play("(out (duck 1 (gate) 0.8 0.2))", 4800, test);
            check(abs(held[4799].l - .2f) < .01f, "duck depth");
            auto back = struck("(out (duck 1 (fall (strike) 0.02) 1 0.2))", 24000, {0});
            check(back[200].l < .5 && back[12000].l > .97, "duck returns");
            // Between two parts: a held tone dips under a kick played by fish 1, and comes back.
            {
                auto j = J::parse(R"J({"schema":"shoal","version":1,"settings":{"masterGain":1,"bpm":60,"unitsPerQuarter":4,"travel":[1,1]},
                  "grid":{"width":9,"height":2,"cells":[[0,0,8,"!",0,[1]],[1,0,0," ",2],[0,1,8,"!",0,[1]],[1,1,8," ",0,[1]],[2,1,8," ",0,[1]],[3,1,8," ",0,[1]],[4,1,8," ",0,[1]]]},
                  "actions":[{"id":2,"op":"release","args":[]}],
                  "instruments":[{"id":1,"name":"Kick","expr":"(left (kick (strike) 50 0.4 0.5))"},
                                 {"id":2,"name":"Bass","expr":"(right (duck (mul 0.5 (wave 440)) (mul 4 (meter 1 peak)) 1 0.2))"}],
                  "fish":[{"id":1,"x":0,"y":0,"dir":"E","instrument":1},{"id":2,"x":0,"y":1,"dir":"E","instrument":2}]})J");
                Engine e(decode(j));
                vector<Stereo> b(43200);
                e.render(b);
                float under = 0, after = 0;
                for (int i = 1200; i < 2400; i++)
                    under = max(under, abs(b[i].r));
                for (int i = 40000; i < 42000; i++)
                    after = max(after, abs(b[i].r));
                check(!e.failed && under < .15f && after > .45f, "duck under another part " + to_string(under) + " " + to_string(after));
            }
            // Tone moves its three bands by the decibels asked for, and does nothing at 0.
            for (auto [hz, place] : map<string, int>{{"40", 0}, {"860", 1}, {"14000", 2}}) {
                string in = "(wave " + hz + ")";
                array<string, 3> d{"0", "0", "0"};
                double dry = level("(out " + in + ")");
                check(abs(db(level("(out (tone " + in + " 0 0 0))"), dry)) < .05, "tone at rest");
                d[place] = "-12";
                double less = db(level("(out (tone " + in + " " + d[0] + " " + d[1] + " " + d[2] + "))"), dry);
                check(less < -6 && less > -12.5, "tone " + hz + " " + to_string(less));
            }
            // Shift moves pitch and not speed.
            for (auto [steps, hz] : map<string, double>{{"12", 880}, {"7", 659.255}, {"-12", 220}, {"0", 440}}) {
                auto b = play("(out (shift (sawtooth 440) " + steps + "))", 72000, test);
                double near = 0, far = 0;
                auto power = [&](double f) {
                    double re = 0, im = 0;
                    for (int i = 0; i < 48000; i++)
                        re += b[20000 + i].l * cos(2 * numbers::pi * f * i / 48000), im += b[20000 + i].l * sin(2 * numbers::pi * f * i / 48000);
                    return re * re + im * im;
                };
                for (double f = hz * .97; f < hz * 1.03; f++)
                    near += power(f);
                for (double f = hz * 1.06; f < hz * 1.3; f++)
                    far += power(f);
                check(near > 5 * far && loud(b) < 1.5, "shift " + steps);
            }
            // Grains keep a recording's pitch while its place stands still, and follow their speed.
            vector<float> sung(48000);
            for (int i = 0; i < 48000; i++)
                sung[i] = i < 24000 ? .8f * sin(2 * numbers::pi * 200 * i / 24000) : 0; // Sound in the first half, silence after.
            Project with = src;
            with.sounds["sung"] = {24000, make_shared<vector<float>>(sung)};
            auto cloud = [&](string expr, int frames) {
                Graph g(expr);
                check(Graph(g.print()).print() == g.print(), expr);
                g.prepare(48000, 1, 1, 1);
                vector<Stereo> out;
                for (int i = 0; i < frames; i++)
                    out.push_back(g.process(48000, with, test, read));
                return out;
            };
            for (auto [speed, hz] : map<string, double>{{"1", 200}, {"2", 400}, {"-1", 200}}) {
                auto b = cloud("(out (grains sung " + speed + " 0.25 0.2))", 96000);
                double near = 0;
                for (int i = 1; i < 96000; i++)
                    near += b[i - 1].l <= 0 && b[i].l > 0;
                check(abs(near / 2 - hz) < hz * .08 && rms(b, 48000, 96000) > .1 && loud(b) < 1, "grains " + speed);
            }
            check(rms(cloud("(out (grains sung 1 0.8 0.1))", 48000), 12000, 48000) < 1e-3, "grains place");
            check(loud(cloud("(out (grains missing 1 0.5 0.1))", 1000)) == 0, "grains without a sound");
            auto moved = cloud("(out (grains sung 1 0.25 (add 0.1 (mul 0.05 (wave 3)))))", 96000);
            float step = 0;
            for (int i = 1; i < 96000; i++)
                step = max(step, abs(moved[i].l - moved[i - 1].l));
            check(step < .1, "grains change length without a click");
        }
        for (string bad : {"(out (pan 1 0))", "(out (grains 1 1 0 0.1))", "(out (kick (strike) 50 1))", "(pan (pan 1 0) 0)", "(out (low 1 2))", "(out (adsr (gate) 1 1 1))"}) {
            bool failed = false;
            try {
                Graph u(bad);
            } catch (...) {
                failed = true;
            }
            check(failed, bad);
        }
    }
    {
        // The shared room: a part that sends leaves a tail on both sides, one that does not leaves none.
        auto doc = [](string expr, string more = "") {
            return (J::parse(R"({"schema":"shoal","version":1,"settings":{"masterGain":1,"travel":[1,1])" + more +
                                   R"(},"grid":{"width":64,"height":1,"cells":[[0,0,11,"!",0,[1]],[1,0,0," ",1]]},
              "actions":[{"id":1,"op":"release","args":[]}],"instruments":[{"id":1,"name":"T","expr":")" + expr +
                                   R"("}],"fish":[{"id":1,"x":0,"y":0,"dir":"E","instrument":1}]})"));
        };
        auto piece = [&](string expr, string more = "") { return decode(doc(expr, more)); };
        auto tail = [&](Project q) {
            Engine e(q);
            vector<Stereo> b(48000);
            e.render(b);
            float l = 0, r = 0, diff = 0;
            for (int i = 24000; i < 48000; i++)
                l = max(l, abs(b[i].l)), r = max(r, abs(b[i].r)), diff = max(diff, abs(b[i].l - b[i].r));
            check(!e.failed);
            return array<float, 3>{l, r, diff};
        };
        string hit = "(mul (noise) (mul 0.4 (env (gate) 0.001 0.01)))"; // Quiet enough to stay under the limiter.
        auto dry = tail(piece("(out " + hit + ")")), wet = tail(piece("(out (send " + hit + " 1))")),
             small = tail(piece("(out (send " + hit + " 1))", R"(,"room":0)")), half = tail(piece("(out (send " + hit + " 0.5))"));
        check(dry[0] == 0 && wet[0] > .001 && wet[1] > .001 && wet[2] > wet[0] * .1, "room tail");
        check(small[0] < wet[0] * .2 && abs(half[0] * 2 - wet[0]) < wet[0] * .01, "room size");
        // Send passes its sound on unchanged.
        {
            Engine a(piece("(out (mul (wave 440) (gate)))")), b(piece("(out (send (mul (wave 440) (gate)) 0))")); // Noise would differ by its place in the sound.
            vector<Stereo> x(4800), y(4800);
            a.render(x), b.render(y);
            for (int i = 0; i < 4800; i++)
                check(x[i].l == y[i].l && x[i].r == y[i].r, "send passes on");
        }
        check(canonical(doc("(out 0)", R"(,"room":0.3)")).at("settings").at("room") == .3, "room saved");
        check(!canonical(doc("(out 0)")).at("settings").contains("room"), "room left out");
        for (string bad : {R"(,"room":2)", R"(,"room":"big")"}) {
            bool failed = false;
            try {
                piece("(out 0)", bad);
            } catch (...) {
                failed = true;
            }
            check(failed, bad);
        }
        // The limiter: under full level nothing changes, over it the peaks are held at full level
        // without the flat tops of clipping, and it lets go afterwards.
        {
            Engine quiet(piece("(out (mul (wave 440) 0.99))")), loud(piece("(out (mul (wave 440) (add 0.5 (mul 3.5 (gate)))))"));
            vector<Stereo> q(48000), b(48000);
            quiet.render(q), loud.render(b);
            Graph plain("(out (mul (wave 440) 0.99))");
            plain.prepare(48000, 1, 1, 1);
            for (int i = 0; i < 2000; i++)
                check(abs(q[i].l) <= .9901f && quiet.held == 1, "limiter idle");
            float top = 0;
            int flat = 0;
            for (int i = 0; i < 20000; i++)
                top = max(top, abs(b[i].l)), flat += i && abs(b[i].l) > .999f && abs(b[i - 1].l) > .999f;
            check(loud.clipped > 100 && top <= 1 && top > .99f && flat < 300, "limiter holds");
            float after = 0;
            for (int i = 43200; i < 48000; i++)
                after = max(after, abs(b[i].l));
            check(abs(after - .5f) < .02f && loud.held > .97f, "limiter lets go");
        }
    }
    {
        // Sounds kept in the project. A ramp makes position readable from the output.
        vector<float> ramp(1000);
        for (int i = 0; i < 1000; i++)
            ramp[i] = i / 1000.f;
        auto back = unpackSound(packSound(ramp));
        check(back->size() == 1000 && abs((*back)[500] - .5f) < 1e-4f && unpackSound(packSound(ramp)) == back, "sound packing");
        for (int n : {1, 2, 3, 4, 5})
            check(unpackSound(packSound(span(ramp).first(n)))->size() == size_t(n));
        Project with;
        with.sounds["ramp"] = {24000, back};
        auto run = [&](string expr, int frames, vector<int> strikes = {0}) {
            Graph g(expr);
            check(Graph(g.print()).print() == g.print(), expr);
            g.prepare(48000, 1, 1, 1);
            Fish who;
            who.gate = true;
            vector<float> out;
            for (int i = 0; i < frames; i++) {
                who.trig = ranges::count(strikes, i) > 0;
                out.push_back(g.process(48000, with, who, read).l);
            }
            return out;
        };
        auto a = run("(out (sample ramp (trig) 1 0))", 2400); // At half the rate, it lasts twice its length.
        check(a[0] == 0 && abs(a[1000] - .5f) < .002f && abs(a[1998] - .999f) < .002f && a[2010] == 0, "sample plays once");
        auto fast = run("(out (sample ramp (trig) 2 0))", 1200);
        check(abs(fast[500] - .5f) < .002f && fast[1010] == 0, "sample speed");
        auto rev = run("(out (sample ramp (trig) -1 0))", 2400);
        check(abs(rev[0] - .999f) < .002f && abs(rev[1000] - .499f) < .002f && rev[2010] == 0, "sample backwards");
        auto mid = run("(out (sample ramp (trig) 1 0.5))", 1200);
        check(abs(mid[0] - .4995f) < .002f && mid[1010] == 0, "sample start");
        auto again = run("(out (sample ramp (strike) 1 0))", 1200, {0, 600});
        check(abs(again[598] - .2985f) < .002f && again[601] < .002f && abs(again[801] - .1f) < .002f, "sample strikes again"); // A strike begins one sample after the note.
        check(ranges::all_of(run("(out (sample missing (trig) 1 0))", 100), [](float v) { return v == 0; }), "missing sound is silent");
        for (string bad : {"(out (sample 1 (trig) 1 0))", "(out (sample ramp (trig) 1))"}) {
            bool failed = false;
            try {
                Graph u(bad);
            } catch (...) {
                failed = true;
            }
            check(failed, bad);
        }
        // In a file, and the limits on one.
        auto file = [&](J samples) {
            auto j = J::parse(R"({"schema":"shoal","version":1,"grid":{"width":4,"height":1,"cells":[]},"instruments":[],"fish":[]})");
            j["samples"] = samples;
            return decode(j);
        };
        J one{{"name", "ramp"}, {"rate", 24000}, {"data", packSound(ramp)}};
        auto loaded = file(J::array({one}));
        check(loaded.sounds.at("ramp").rate == 24000 && loaded.sounds.at("ramp").data == back, "sound in a file");
        J named = one, slow = one, odd = one, extra = one;
        named["name"] = "1 bad", slow["rate"] = 10, odd["data"] = "AAA", extra["loop"] = true;
        for (auto bad : {J::array({one, one}), J::array({named}), J::array({slow}), J::array({odd}), J::array({extra}), J(3)}) {
            bool failed = false;
            try {
                file(bad);
            } catch (...) {
                failed = true;
            }
            check(failed, "bad sound " + bad.dump().substr(0, 40));
        }
        // WAV files: 16-bit stereo and 32-bit decimal mono.
        auto wav = [](int kind, int channels, int bits, string data) {
            string b = "RIFF____WAVEfmt ";
            auto put = [&](uint32_t v, int n) {
                for (int k = 0; k < n; k++)
                    b += char(v >> (8 * k));
            };
            put(16, 4), put(kind, 2), put(channels, 2), put(22050, 4), put(22050 * channels * bits / 8, 4), put(channels * bits / 8, 2), put(bits, 2);
            b += "LIST", put(3, 4), b += "abc", b += char(0); // A chunk of odd length to step over.
            b += "data", put(data.size(), 4);
            return b + data;
        };
        auto pcm = readWav(wav(1, 2, 16, string("\x00\x40\x00\x40\x00\xc0\x00\x40", 8)));
        check(pcm.rate == 22050 && pcm.data->size() == 2 && (*pcm.data)[0] == .5f && (*pcm.data)[1] == 0, "wav 16-bit stereo");
        float half = .25f;
        auto flt = readWav(wav(3, 1, 32, string((char *)&half, 4)));
        check(flt.data->size() == 1 && (*flt.data)[0] == .25f, "wav decimals");
        for (string bad : {string("nope"), wav(1, 1, 12, "ab"), wav(1, 1, 16, "")}) {
            bool failed = false;
            try {
                readWav(bad);
            } catch (...) {
                failed = true;
            }
            check(failed, "bad wav");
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
