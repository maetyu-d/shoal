#pragma once
#include "patch.hpp"
#include "loops.hpp"
namespace shoal {

struct Fish : Start {
    Id listen = 0;
    string channel, compare;
    V threshold;
    deque<V> mail;
    Id event = 0;
    Id rng = 0;
    U due = 0;
    Id frac = 0;
    string status = "ready";
    int sourcePaint = 0, phase = 0, from = -1, area = 0, body = -1, in = 0;
    int jump = -1;
    bool bridge = false, gate = false, trig = false, sustain = false;
    Action captured;
    Cell cell;
    string op = "continue";
    Geo geo;
    map<int, int> visits;
    bool held = false;      // Waiting for its cue.
    U steered = 0, met = 0; // When a note last turned it, and when it last met another fish.
    int steerWay = 0;
    U seenMeetings = 0;
    set<Id> near;
    map<Id, array<uint8_t, 8>> carried; // What its wake holds, for each part.
    map<pair<Id, int>, float> dials; // Numbers set by the lanes this fish has crossed.
    V pop() {
        check(!stack.empty(), "E_STACK");
        auto a = stack.back();
        stack.pop_back();
        return a;
    }
    void push(V a) {
        check(stack.size() < 1024, "E_STACK");
        stack.push_back(a);
    }
};
struct Event {
    U frame;
    int ordinal;
    Id id;
    int pos, d;
    string phase, op, status;
    int revision;
    vector<V> before, after;
    int from, src, dst;
    int hx = 0, hy = 0;
};
struct Engine {
    Project p;
    map<Id, Fish> fish;
    int fs, ordinal = 0, revision = 0, credits = 0, total = 0;
    U frame = 0, nextId = 1;
    bool failed = false;
    U ordinalFrame = UINT64_MAX;
    function<void(const Event &)> trace;
    Engine(Project src, int hz = 48000) : p(std::move(src)), fs(hz) {
        for (auto &[id, z] : p.ins)
            graphs.emplace(id, Graph(z.expr, hz));
        placePatches();
        own = notes::enclose(p);
        for (auto &[id, z] : p.starts) {
            nextId = max(nextId, U(id) + 1);
            auto &f = fish[id];
            static_cast<Start &>(f) = z;
            f.rng = p.seed ^ (id * 0x9e3779b9u);
            if (!f.rng)
                f.rng = 1;
        }
    }
    void emit(Fish &f, string phase, string op, const vector<V> &before) {
        if (ordinalFrame != frame) {
            ordinalFrame = frame;
            ordinal = 0;
        }
        if (trace)
            trace({frame, ordinal++, f.id, f.pos, f.d, phase, op, f.status, revision, before, f.stack,
                   f.from, f.sourcePaint, f.cell.p,
                   f.hx, f.hy});
    }
    void sleep(Fish &f, V duration) {
        check(duration.n > 0 && duration.real() <= 1e6 && duration.type != 'f');
        U a[] = {U(fs) * 60, U(f.rate.n), U(duration.n)},
          b[] = {U(p.bpm) * p.units, U(f.rate.d), U(duration.d)};
        for (auto &x : a)
            for (auto &y : b) {
                U g = gcd(x, y);
                x /= g;
                y /= g;
            }
        // Three positive 32-bit factors fit into three 32-bit limbs. Long
        // division uses one extra limb for the remainder and 32 fractional bits.
        struct Wide {
            array<Id, 4> word{};
            void multiply(Id by) {
                U carry = 0;
                for (auto &v : word) {
                    U x = U(v) * by + carry;
                    v = Id(x);
                    carry = x >> 32;
                }
                check(!carry);
            }
            void shift(bool bit) {
                Id carry = bit;
                for (auto &v : word) {
                    Id next = v >> 31;
                    v = (v << 1) | carry;
                    carry = next;
                }
                check(!carry);
            }
            bool subtractIfPossible(const Wide &divisor) {
                for (int i = 3; i >= 0; i--)
                    if (word[i] != divisor.word[i]) {
                        if (word[i] < divisor.word[i])
                            return false;
                        break;
                    }
                U borrow = 0;
                for (int i = 0; i < 4; i++) {
                    U sub = U(divisor.word[i]) + borrow;
                    borrow = word[i] < sub;
                    word[i] = Id(U(word[i]) - sub);
                }
                return true;
            }
        };
        Wide n{{1}}, d{{1}}, rem;
        for (U x : a)
            n.multiply(Id(x));
        for (U x : b)
            d.multiply(Id(x));
        U whole = 0, q = 0;
        for (int i = 95; i >= -32; i--) {
            rem.shift(i >= 0 && ((n.word[i / 32] >> (i % 32)) & 1));
            bool bit = rem.subtractIfPossible(d);
            if (i >= 0) {
                check(whole <= UINT64_MAX / 2);
                whole = whole * 2 + bit;
            } else
                q = q * 2 + bit;
        }
        if (!whole) {
            whole = 1;
            q = 0;
            emit(f, "warning", "subframe", f.stack);
        }
        q += f.frac;
        check(whole <= UINT64_MAX - f.due && (q >> 32) <= UINT64_MAX - f.due - whole);
        f.due += whole + (q >> 32);
        f.frac = Id(q);
        f.status = "sleeping";
    }
    void enter(Fish &f) {
        f.cell = p.c[f.pos];
        f.captured = f.cell.action ? p.actions.at(f.cell.action) : Action{};
        f.in = f.d;
        f.op = f.from < 0 ? "continue" : boundary(p.c[f.from].p, f.cell.p);
        if (f.drift) {
            f.op = "continue";
            f.cell.g = ' ';
            if (f.captured.op != "play" && f.captured.op != "heading") { // Loops it is inside are played in the action phase.
                f.cell.action = 0;
                f.captured = {};
            }
            f.body = -1;
            meetOthers(f);
            return;
        }
        int b = p.label[f.pos];
        if (b >= 0 && b != f.body) {
            auto &g = f.geo = p.bodies[b].geo;
            int x = g["ix"] = f.pos % p.w - g["x"], y = g["iy"] = f.pos / p.w - g["y"], w = g["w"],
                h = g["h"];
            int fw[] = {x, y, w - 1 - x, h - 1 - y}, lt[] = {y, w - 1 - x, h - 1 - y, x};
            g["depth"] = f.d % 2 ? h : w;
            g["span"] = f.d % 2 ? w : h;
            g["forward"] = fw[f.d];
            g["lateral"] = lt[f.d];
            g["d"] = f.d;
            g["v"] = f.visits[b]++;
        }
        f.body = b;
        if (f.cell.v[0])
            f.geo["h"] = f.cell.v[0];
        if (f.ins && !p.ins.at(f.ins).lanes.empty())
            readLanes(f, f.pos, f.cell.g == '!' || f.captured.op == "trigger");
    }
    // Takes the values a square states, for the sound this fish plays.
    void readLanes(Fish &f, int at, bool fresh) {
        auto v = voices.find(f.id);
        bool sounding = v != voices.end() && v->second.id == f.ins;
        for (auto &c : p.ins.at(f.ins).lanes) {
            int h = c.slot ? patch::level(p, c, at) : patch::height(p, c, at % p.w);
            if (!h)
                continue;
            float value = float(c.value(h));
            f.dials[c.key()] = value;
            if (!sounding)
                continue;
            int leaf = patch::leaf(v->second.active, c);
            if (leaf < 0)
                continue;
            // A new note starts on its own value. A held one glides there.
            if (fresh) {
                v->second.glide.erase(leaf);
                v->second.active.tune(leaf, value);
            } else if (v->second.active.nodes[leaf].value != value)
                v->second.glide[leaf] = value;
        }
    }
    // A fish inside a part's field: the square shapes the sound, and the part's note steers the fish.
    void play(Fish &f, Id part, int middle) {
        check(p.ins.count(part), "E_VOICE");
        visited.insert(part);
        int note = 0;
        for (auto &[id, z] : fish)
            if (z.ins == part && z.status != "dead" && id != f.id) {
                for (auto &c : p.ins.at(part).lanes)
                    if (c.slot) {
                        readLanes(z, f.pos, false);
                        break;
                    }
                if (!note && z.cell.p >= 2 && z.gate)
                    note = z.cell.v[0] ? z.cell.v[0] : z.geo.count("h") ? z.geo.at("h") : 0;
            }
        if (note && middle && note != middle) {
            f.steerWay = note > middle ? 1 : -1;
            f.veer(f.steerWay);
            f.steered = frame + 1;
        }
        if (f.wake)
            drag(f, part);
    }
    // The wake: the square takes the values the fish picked up on the last one, and gives its own.
    U waked = 0;
    void drag(Fish &f, Id part) {
        auto &here = p.c[f.pos].v;
        auto it = f.carried.find(part);
        if (it == f.carried.end()) {
            f.carried[part] = here;
            return;
        }
        for (auto &c : p.ins.at(part).lanes)
            if (c.slot && here[c.slot]) {
                auto &held = it->second[c.slot];
                if (held && held != here[c.slot])
                    ++waked;
                if (held)
                    swap(held, here[c.slot]);
                else
                    held = here[c.slot];
            }
    }
    // Two drifting fish that come within a square of each other trade headings.
    U meetings = 0;
    void meetOthers(Fish &f) {
        for (auto &[id, o] : fish) {
            if (id == f.id || !o.drift || o.status == "dead")
                continue;
            bool close = abs(o.pos % p.w - f.pos % p.w) <= 1 && abs(o.pos / p.w - f.pos / p.w) <= 1;
            if (close && !f.near.count(id)) {
                f.near.insert(id);
                o.near.insert(f.id);
                swap(f.d, o.d);
                swap(f.hx, o.hx);
                swap(f.hy, o.hy);
                swap(f.slip, o.slip);
                f.met = o.met = frame + 1;
                ++meetings;
                emit(f, "meet", to_string(id), f.stack);
            } else if (!close && f.near.count(id)) {
                f.near.erase(id);
                o.near.erase(f.id);
            }
        }
    }
    set<Id> visited; // Parts a fish has swum through since they last started.
    notes::Owned own; // What each loop encloses.
    bool inside(Id part) const {
        for (auto &[id, f] : fish) {
            if (f.status == "dead" || !f.drift)
                continue;
            if (ranges::count(own.at[f.pos], part))
                return true;
            if (!p.c[f.pos].action)
                continue;
            auto &a = p.actions.at(p.c[f.pos].action);
            if (a.op == "play" && a.args[0].kind == "reference" && a.args[0].reference == part)
                return true;
        }
        return false;
    }
    // A loop with a drifting fish about waits at its first square for a visit, then starts on the bar.
    bool selfStarts(const Fish &f) const {
        if (!own.drifting || f.drift || f.captured.op == "sync" || f.captured.op == "cue" || f.captured.op == "meet")
            return false;
        auto it = own.home.find(f.id);
        return it != own.home.end() && it->second == f.pos;
    }
    // Waits for the next whole count of steps, and goes on if a fish has been in this part's field.
    // With meeting set it goes on if two drifting fish have met since it last did.
    void cue(Fish &f, int steps, bool meeting = false) {
        check(f.ins, "E_VOICE");
        check(steps > 0 && steps <= 4096, "E_RANGE cue");
        U num = U(fs) * 60 * steps, den = U(p.bpm) * p.units, k = frame * den / num;
        while (k * num / den < frame)
            ++k;
        bool now = k * num / den == frame;
        bool wanted = now && (meeting ? meetings != f.seenMeetings : inside(f.ins) || visited.count(f.ins));
        f.held = !wanted;
        if (wanted) {
            f.seenMeetings = meetings;
            if (!meeting)
                visited.erase(f.ins);
        } else {
            k += now;
            f.gate = false;
            f.status = "sleeping";
            f.phase = 1; // Asks again on waking.
        }
        f.due = k * num / den;
        f.frac = Id(((k * num % den) << 32) / den);
    }
    // Every number that differs from the text, as heard now.
    map<pair<Id, int>, float> numbers() const {
        auto out = tuned;
        for (auto &[id, f] : fish)
            if (f.ins && f.status != "dead")
                for (auto &[key, value] : f.dials) {
                    auto &g = graphs.at(f.ins);
                    if (int i = patch::leaf(g, Control{key.first, key.second}); i >= 0)
                        out[{f.ins, i}] = value;
                }
        return out;
    }
    // Sounds shown on the grid, and the numbers fish have changed since the run began.
    map<Id, patch::Placed> patches;
    map<pair<Id, int>, float> tuned;
    void placePatches() {
        patches.clear();
        for (auto &[id, z] : p.ins)
            if (z.patch >= 0)
                patches[id] = patch::place(graphs.at(id), z.patch, p.w, z.rows);
    }
    void tune(Fish &f, double step, double low, double high) {
        check(isfinite(step) && low <= high && abs(low) <= 1e6 && abs(high) <= 1e6, "E_RANGE tune");
        for (auto &[id, z] : patches) {
            auto *t = z.at(p.w, f.pos);
            if (!t || t->kind != 'v')
                continue;
            auto &g = graphs.at(id);
            check(patch::tunable(g, t->node), "E_TYPE this number is fixed");
            double v = double(g.nodes[t->node].value) + step;
            // Past one end it starts again from the other.
            v = v > high + 1e-6 ? low : v < low - 1e-6 ? high : clamp(v, low, high);
            g.tune(t->node, float(v));
            tuned[{id, t->node}] = float(v);
            for (auto &[who, voice] : voices)
                if (voice.id == id)
                    voice.active.tune(t->node, float(v));
            return;
        }
        emit(f, "warning", "no number here to tune", f.stack);
    }
    void depart(Fish &f) {
        if (f.jump >= 0) {
            check(p.c[f.jump].p != 1, "E_PAINT jump");
            f.from = f.pos;
            f.sourcePaint = p.c[f.pos].p;
            f.area = p.label[f.pos] < 0 ? 0 : p.bodies[p.label[f.pos]].cells.size();
            f.pos = f.jump;
            f.jump = -1;
            f.bridge = false;
            f.phase = 0;
            return;
        }
        if (f.drift) { // Walls send it back at the angle it came. A head-on fish leaves a little aslant.
            Start next = f;
            int i = next.ahead(p, f.pos);
            auto wall = [&](int at) { return at < 0 || p.c[at].p == 1; };
            if (wall(i)) {
                static const int dx[] = {1, 0, -1, 0}, dy[] = {0, 1, 0, -1};
                int x = f.hx ? f.hx : dx[f.d], y = f.hx ? f.hy : dy[f.d];
                bool side = x && wall(p.at(f.pos % p.w + (x > 0 ? 1 : -1), f.pos / p.w));
                bool end = y && wall(p.at(f.pos % p.w, f.pos / p.w + (y > 0 ? 1 : -1)));
                if (!side && !end)
                    side = end = true;
                f.aim(side ? -x : x, end ? -y : y);
                if (!f.hx)
                    f.veer(1);
            }
        }
        for (int k = 0; k < 4; k++) {
            Start way;
            way.d = f.d;
            way.hx = f.hx;
            way.hy = f.hy;
            way.slip = f.slip;
            way.turn(k);
            int i = way.ahead(p, f.pos, f.bridge ? 2 : 1);
            if (i < 0 || p.c[i].p == 1)
                continue;
            f.from = f.pos;
            f.sourcePaint = p.c[f.pos].p;
            int b = p.label[f.pos];
            f.area = b < 0 ? 0 : p.bodies[b].cells.size();
            f.pos = i;
            f.d = way.d;
            f.hx = way.hx;
            f.hy = way.hy;
            f.slip = way.slip;
            f.bridge = false;
            f.phase = 0;
            return;
        }
        f.status = "blocked";
    }
    void charge(int n = 1) {
        check(credits + n <= 4096 && total + n <= 65536, "E_BUDGET");
        credits += n;
        total += n;
    }
    using Patch = map<int, int>;
    vector<pair<Id, Patch>> writes;
    vector<Fish> births;
    set<Id> signals;
    vector<pair<Id, V>> messages;
    void mutate(Fish &f, string op, vector<V> v, string axis) {
        check(writes.size() < 4096, "E_MEMORY");
        if (v.empty()) {
            v.resize(3);
            for (int i = 2; i >= 0; i--)
                v[i] = f.pop();
        }
        int offset = op == "paint";
        int i = p.at(v[offset].integer(), v[offset + 1].integer());
        check(i >= 0, "E_PAINT");
        Patch patch;
        int cost = 1;
        if (offset || op == "erase") {
            int color = offset ? v[0].integer() : 0;
            check(color >= 0 && color < 20, "E_PAINT");
            patch[i] = color;
        } else {
            int b = p.label[i];
            check(b >= 0, "E_PAINT");
            auto &z = p.bodies[b];
            auto &g = z.geo;
            cost = z.cells.size();
            check(cost <= 65536, "E_BUDGET");
            int l = g["x"], t = g["y"], w = g["w"], h = g["h"],
                n = v.size() > 2 && op != "mirror" ? v[2].integer() : 0;
            if (op == "move" || op == "turn" || op == "mirror")
                for (int a : z.cells)
                    patch[a] = 0;
            for (int a : z.cells) {
                int paint = p.c[a].p, x = a % p.w - l, y = a / p.w - t;
                if (op == "grow" || op == "shrink") {
                    for (int d = 0; d < 4; d++) {
                        int j = p.step(a, d);
                        if (op == "grow") {
                            if (j >= 0 && !p.c[j].p)
                                patch[j] = paint;
                        } else if (j < 0 || p.label[j] != b)
                            patch[a] = 0;
                    }
                    continue;
                }
                if (op == "hue")
                    paint += mod(I(paint) - 2 + n, 6) - (paint - 2) % 6;
                if (op == "invert")
                    paint += 12 - 12 * ((paint - 2) / 6);
                if (op == "mirror") {
                    if (axis == "x")
                        x = w - 1 - x;
                    else
                        y = h - 1 - y;
                }
                if (op == "turn") {
                    int height = h, width = w;
                    for (int k = 0; k < mod(n, 4); k++) {
                        int tmp = x;
                        x = height - 1 - y;
                        y = tmp;
                        swap(height, width);
                    }
                }
                int j = op == "move" || op == "clone"
                            ? p.at(I(x) + l + n, I(y) + t + v[3].integer(), false)
                            : p.at(x + l, y + t, false);
                check(j >= 0 && (!p.c[j].p || (op != "clone" && p.label[j] == b)), "E_PAINT collision");
                patch[j] = paint;
            }
        }
        cost = (cost + patch.size() + 15) / 16;
        charge(cost);
        writes.emplace_back(f.id, std::move(patch));
        emit(f, "mutation", "queued cost " + to_string(cost), f.stack);
    }
    void install(Project next) {
        next.rebuild();
        for (auto &[id, f] : fish)
            if (f.status != "dead")
                check(next.c.at(f.pos).p != 1, "E_PAINT occupied");
        for (auto &f : births)
            check(next.c.at(f.pos).p != 1, "E_PAINT child");
        map<int, int> same;
        for (int i = 0; i < int(p.bodies.size()); i++) {
            auto &z = p.bodies[i];
            int a = z.cells.front(), b = next.label[a];
            if (b >= 0 && p.c[a].p == next.c[a].p && z.cells == next.bodies[b].cells)
                same[i] = b;
        }
        for (auto &[id, f] : fish) {
            map<int, int> v;
            for (auto [k, n] : f.visits)
                if (same.count(k))
                    v[same[k]] = n;
            f.visits.swap(v);
            f.body = same.count(f.body) ? same[f.body] : -1;
            if (f.status == "blocked")
                wake(f);
        }
        p = std::move(next);
        own = notes::enclose(p);
        revision++;
    }
    void wake(Fish &f) {
        f.status = "sleeping";
        f.due = frame + 1;
        f.frac = 0;
    }
    void resume(Id id) {
        auto &f = fish.at(id);
        check(f.status == "suspended", "E_TYPE choose a suspended fish");
        f.status = "ready";
        f.due = frame;
        f.frac = 0;
        failed = any_of(fish.begin(), fish.end(),
                        [](const auto &item) { return item.second.status == "suspended"; });
        emit(f, "wake", "resume", f.stack);
    }
    void commit() {
        if (!writes.empty()) {
            Patch accepted;
            for (auto it = writes.rbegin(); it != writes.rend(); it++) {
                auto &[id, m] = *it;
                auto &f = fish.at(id);
                if (any_of(m.begin(), m.end(), [&](auto a) { return accepted.count(a.first); }))
                    emit(f, "mutation", "W_CONFLICT", f.stack);
                else
                    accepted.insert(m.begin(), m.end());
            }
            auto &f = fish.at(writes.back().first);
            try {
                bool changed = any_of(accepted.begin(), accepted.end(),
                                      [&](auto pair) { return p.c[pair.first].p != pair.second; });
                if (changed) {
                    auto next = p;
                    for (auto [i, c] : accepted)
                        next.c[i].p = c;
                    install(std::move(next));
                } else
                    revision++;
                emit(f, "mutation", "commit", f.stack);
            } catch (exception &e) {
                emit(f, "mutation", e.what(), f.stack);
            }
            writes.clear();
        }
        // Keep terminal states available until slots are needed. IDs are
        // issued from a separate high-water mark and are never recycled.
        for (auto it = fish.begin(); fish.size() + births.size() > 256 && it != fish.end();) {
            if (it->second.status == "dead" && !voices.contains(it->first) && !it->second.trig)
                it = fish.erase(it);
            else
                ++it;
        }
        for (auto &f : births)
            fish.emplace(f.id, std::move(f));
        births.clear();
        for (auto [id, v] : messages) {
            if (!fish.contains(id))
                continue;
            auto &f = fish.at(id);
            if (f.mail.size() < 64)
                f.mail.push_back(v);
            else
                emit(f, "warning", "mail overflow", f.stack);
        }
        messages.clear();
        map<int, Fish *> pairs;
        for (auto &[id, f] : fish) {
            if (f.status == "sync" && signals.count(f.event))
                wake(f);
            if (f.status == "recv" && !f.mail.empty()) {
                f.push(f.mail.front());
                f.mail.pop_front();
                wake(f);
            }
            if (f.status == "&") {
                auto &other = pairs[f.pos];
                if (other) {
                    swap(other->stack.back(), f.stack.back());
                    wake(f);
                    wake(*other);
                    other = nullptr;
                } else
                    other = &f;
            }
        }
        signals.clear();
    }
    void run(Fish &f, string op, const vector<Arg> &args = {}) {
        auto pop = [&] { return f.pop(); };
        auto push = [&](V v) { f.push(v); };
        auto integer = [&] { return pop().integer(); };
        vector<V> v;
        for (auto &a : args)
            v.push_back(a.kind == "pop"    ? pop()
                        : a.kind == "geo"  ? V{f.geo[a.key]}
                        : a.kind == "reg"  ? f.reg[a.value.n]
                        : a.kind == "fish" ? V{int(f.id)}
                                           : a.value);
        auto arg = [&](int i) { return v.at(i).integer(); };
        auto reference = [&](bool zeroAllowed = false) -> Id {
            if (args.at(0).kind == "reference")
                return args.at(0).reference;
            if (args.at(0).kind == "fish")
                return f.id;
            int n = arg(0);
            check(n > 0 || (zeroAllowed && n == 0), "E_TYPE expected positive ID");
            return Id(n);
        };
        auto trigger = [&] {
            check(f.ins != 0, "E_VOICE");
            check(graphs.at(f.ins).memory <= 128 * 1024 * 1024, "E_MEMORY");
            f.gate = f.trig = true;
        };
        if (op == "continue" || op == " ")
            return;
        if (op == "push")
            push(v.empty() ? V{f.area} : v[0]);
        else if (op == "add" || op == "sub" || op == "mul" || op == "div") {
            V b = pop(), a = pop();
            push(calc(op, a, b, p.small));
        } else if (op == "dup" || op == ":") {
            V a = pop();
            push(a);
            push(a);
        } else if (op == "drop" || op == "$")
            pop();
        else if (op == "rot" || op == "swap") {
            V b = pop(), a = pop();
            if (op == "rot") {
                auto c = pop();
                push(a);
                push(b);
                push(c);
            } else {
                push(b);
                push(a);
            }
        } else if (op == "store" || op == "read") {
            int k = integer();
            check(k >= 0 && k < 256);
            if (op == "store")
                f.reg[k] = pop();
            else
                push(f.reg[k]);
        } else if (op == "bind") {
            Id id = v.empty() ? (f.body < 0 ? 0 : p.bodies[f.body].anchor) : reference();
            if (!id && v.empty()) {
                int key = integer();
                check(key > 0, "E_VOICE");
                id = key;
            }
            check(p.ins.count(id), "E_VOICE");
            check(graphs.at(id).memory <= 128 * 1024 * 1024, "E_MEMORY");
            if (f.ins != id) {
                f.trig = false;
                f.ins = id;
                f.dials.clear();
                emit(f, "bind", to_string(id), f.stack);
            }
        } else if (op == "trigger" || op == "!")
            trigger();
        else if (op == "release")
            f.gate = false;
        else if (op == "rate") {
            check(v[0].type != 'f' && v[0].real() >= 1. / 1024 && v[0].real() <= 1024);
            f.rate = v[0];
        } else if (op == "yield") {
            f.due = (frame / 64 + 1) * 64;
            f.frac = 0;
            f.status = "sleeping";
        } else if (op == "wait" || op == "rest" || op == "sustain" || op == ".") {
            V duration = v.empty() ? V{op == "." ? 1 : f.area} : v[0];
            if (op == "sustain")
                check(f.ins && graphs.at(f.ins).memory <= 128 * 1024 * 1024, "E_VOICE");
            sleep(f, duration);
            if (op == "sustain") {
                trigger();
                f.sustain = true;
            }
            if (op == "rest")
                f.gate = false;

        } else if (op == "die" || op == "@") {
            f.status = "dead";
            f.gate = false;
        } else if (op == "g") {
            int y = integer(), x = integer(), i = p.at(x, y);
            check(i >= 0);
            push({p.c[i].p});
        } else if (op == "#")
            f.bridge = true;
        else if (op == "?")
            f.face(randomWord(f.rng) >> 30);
        else if (op == "/")
            f.hx ? f.aim(-f.hy, -f.hx) : f.face(f.d ^ 3);
        else if (op == "\\")
            f.hx ? f.aim(f.hy, f.hx) : f.face(f.d ^ 1);
        else if (op == "_" || op == "|")
            f.face((op == "|") + 2 * (pop().n != 0));
        else if (op.size() == 1 && string(">v<^").find(op) < 4)
            f.face(int(string(">v<^").find(op)));
        else if (op == "play")
            play(f, reference(), arg(1));
        else if (op == "cue" || op == "meet")
            cue(f, arg(0), op == "meet");
        else if (op == "tune")
            tune(f, v[0].real(), v[1].real(), v[2].real());
        else if (op == "jump") {
            int i = p.at(arg(0), arg(1));
            check(i >= 0 && p.c[i].p != 1, "E_PAINT jump");
            f.jump = i;
        } else if (op == "heading")
            f.aim(arg(0), arg(1));
        else if (op == "*" || op == "spawn") {
            int d = op == "*" ? (f.d + 1) % 4 : arg(0);
            check(d >= 0 && d < 4);
            U id = nextId;
            size_t live = fish.size();
            if (live + births.size() >= 256)
                for (auto &[key, other] : fish)
                    if (other.status == "dead" && !voices.contains(key) && !other.trig)
                        --live;
            if (live + births.size() >= 256 || id > UINT32_MAX)
                emit(f, "warning", "spawn capacity", f.stack);
            else {
                auto &child = births.emplace_back();
                static_cast<Start &>(child) = f;
                if (op == "*")
                    child.turn(1);
                else
                    child.face(d);
                child.id = id;
                ++nextId;
                child.rng = p.seed ^ (child.id * 0x9e3779b9u);
                if (!child.rng)
                    child.rng = 1;
                child.geo = f.geo;
                child.body = f.body;
                child.phase = 3;
                wake(child);
            }
        } else if (op == "&") {
            check(!f.stack.empty(), "E_STACK");
            f.status = "&";
        } else if (op == "signal" || op == "sync") {
            Id event = reference();
            if (op == "signal")
                signals.insert(event);
            else {
                f.event = event;
                f.status = "sync";
            }
        } else if (op == "send") {
            Id target = reference();
            check(fish.count(target) && fish.at(target).status != "dead", "E_TYPE invalid mailbox");
            messages.emplace_back(target, v[1]);
        } else if (op == "recv") {
            check(f.stack.size() < 1024, "E_STACK");
            if (f.mail.empty())
                f.status = "recv";
            else {
                push(f.mail.front());
                f.mail.pop_front();
            }
        } else if (op == "p" || op == "paint" || op == "erase" || op == "hue" || op == "move" ||
                   op == "turn" || op == "clone" || op == "mirror" || op == "grow" || op == "shrink" ||
                   op == "invert")
            mutate(f, op == "p" ? "paint" : op, v, args.empty() ? "" : args.back().key);
        else if (op == "sample" || op == "~" || op == "until") {
            Id id = op == "~" ? f.id : reference(true);
            if (!id)
                id = f.id;
            string key = op == "~" ? "mono" : args[1].key;
            if (!fish.count(id) || fish.at(id).status == "dead" || !fish.at(id).ins)
                emit(f, "warning", "absent voice", f.stack);
            if (op == "until") {
                f.listen = id;
                f.channel = key;
                f.compare = args[2].key;
                f.threshold = v[3];
                if (!matches(f))
                    f.status = "until";
            } else
                push(meter(id, key));
        } else
            throw runtime_error("E_SCHEMA unsupported " + op);
    }
    void dispatch(Fish &f) {
        if (f.status == "sleeping") {
            f.status = "ready";
            if (f.sustain)
                f.sustain = f.gate = false;
            emit(f, "wake", "wake", f.stack);
        }
        while (f.status == "ready") {
            // Collapse neutral travel only when no observer or continuation can distinguish it.
            if (!trace && !one && !p.travel.n && !f.drift && f.phase == 0 && p.c[f.pos] == Cell{} &&
                (!f.ins || p.ins.at(f.ins).lanes.empty()) &&
                credits < 4096 && total < 65536) {
                ++credits;
                ++total;
                f.in = f.d;
                f.cell = {};
                f.body = -1;
                f.phase = 4;
                depart(f);
                continue;
            }
            vector<V> before;
            string phase, op;
            if (trace || f.phase == 2 || f.phase == 0 || f.phase == 1)
                before = f.stack;
            try {
                switch (f.phase) {
                case 0:
                    charge();
                    enter(f);
                    phase = "boundary";
                    op = f.op;
                    if (op != "continue")
                        run(f, op);
                    break;
                case 1:
                    if (f.cell.g != ' ') {
                        phase = "glyph";
                        op = string(1, f.cell.g);
                        run(f, op);
                    }
                    break;
                case 2:
                    if (selfStarts(f)) {
                        cue(f, 16);
                        if (f.held) {
                            phase = "action";
                            op = "cue";
                            break;
                        }
                        emit(f, "action", "cue", before);
                    }
                    if (f.drift && !own.at[f.pos].empty()) {
                        bool said = f.captured.op == "play" && f.captured.args[0].kind == "reference";
                        for (Id part : own.at[f.pos])
                            if (!said || f.captured.args[0].reference != part)
                                play(f, part, own.middle.at(part));
                        if (!f.cell.action) {
                            charge();
                            phase = "action";
                            op = "play";
                        }
                    }
                    if (f.cell.action) {
                        charge();
                        auto &a = f.captured;
                        phase = "action";
                        op = a.op;
                        run(f, op, a.args);
                    }
                    break;
                case 3:
                    if (p.travel.n && f.jump < 0) {
                        phase = "travel";
                        op = "wait";
                        sleep(f, p.travel);
                    }
                    break;
                default:
                    depart(f);
                    continue;
                }
                f.phase++;
                if (!phase.empty() && op != " ") {
                    emit(f, phase, op, before);
                    acted = true;
                    if (one)
                        return;
                }
            } catch (exception &e) {
                if (f.phase <= 2)
                    f.stack = before;
                f.status = "suspended";
                f.gate = false;
                failed = true;
                emit(f, "fault", e.what(), before);
                acted = true;
            }
        }
    }
    struct Voice {
        Graph active, old;
        U reported = 0;
        Id id = 0;
        int fade = 0, length = 64;
        map<int, float> glide;
        Stereo last{};
        double squares = 0;
        float peak = 0;
        array<V, 5> meters{};
    };
    map<Id, Graph> graphs;
    map<Id, Voice> voices;
    U clipped = 0;  // Samples that came out over full level, before the limiter.
    Room room;
    float held = 1; // The limiter's gain.
    int holding = 0; // Samples before it starts to let go.
    V meter(Id id, const string &key) {
        if (!fish.count(id) || fish.at(id).status == "dead" || !voices.count(id))
            return V::fixed(0);
        auto &m = voices.at(id).meters;
        auto v = m[key == "mono" ? 0 : key == "left" ? 1 : key == "right" ? 2 : key == "rms" ? 3 : 4];
        return v.type == 'f' ? v : V::fixed(0);
    }
    void publish() {
        for (auto &[id, v] : voices) {
            auto s = v.last;
            v.meters = {V::fixed((s.l + s.r) * .5), V::fixed(s.l), V::fixed(s.r),
                        V::fixed(sqrt(v.squares / 64)), V::fixed(v.peak)};
            v.squares = v.peak = 0;
        }
        for (auto &[id, f] : fish)
            if (f.status == "until" && matches(f)) {
                f.status = "sleeping";
                f.due = frame;
                f.frac = 0;
            }
    }
    bool matches(Fish &f) {
        auto m = meter(f.listen, f.channel).real(), x = f.threshold.real();
        auto &o = f.compare;
        return o == "lt" ? m < x : o == "le" ? m <= x : o == "eq" ? m == x : o == "ge" ? m >= x : m > x;
    }
    void activate(Fish &f, Voice &v, int length = 64) {
        auto &g = graphs.at(f.ins);
        size_t bytes = g.memory;
        for (auto &[id, a] : voices)
            bytes += a.active.memory + (id == f.id ? 0 : a.old.memory);
        check(bytes <= 128 * 1024 * 1024, "E_MEMORY");
        Graph fresh = g;
        fresh.prepare(fs, p.seed, f.id, f.ins);
        if (length == 128)
            for (auto [id, i] : fresh.ids)
                if (v.active.ids.count(id)) {
                    auto &n = fresh.nodes[i];
                    auto &prev = v.active.nodes[v.active.ids.at(id)];
                    if (n.op == prev.op && n.line.size() == prev.line.size()) {
                        n.prev = prev.prev;
                        n.older = prev.older;
                        n.phase = prev.phase;
                        n.clock = prev.clock;
                        n.start = prev.start;
                        n.line = prev.line;
                        n.cursor = prev.cursor;
                        n.rng = prev.rng;
                    }
                }
        if (v.id) {
            v.old = std::move(v.active);
            v.fade = v.length = length;
        }
        for (auto &[key, value] : f.dials)
            if (int i = patch::leaf(fresh, Control{key.first, key.second}); i >= 0)
                fresh.tune(i, value);
        v.glide.clear();
        v.active = std::move(fresh);
        v.id = f.ins;
    }
    Stereo audio() {
        double l = 0, r = 0;
        float bus = 0;
        for (auto &[id, f] : fish) {
            auto it = voices.find(id);
            if (it == voices.end() && !f.trig)
                continue;
            auto &v = it != voices.end() ? it->second : voices[id];
            bool end = f.status == "dead" || f.status == "suspended";
            if ((v.id || f.trig) && v.id != f.ins)
                try {
                    activate(f, v);
                } catch (exception &e) {
                    failed = true;
                    f.status = "suspended";
                    f.gate = false;
                    end = true;
                    emit(f, "fault", e.what(), f.stack);
                }
            if (end && v.id) {
                v.old = std::move(v.active);
                v.active = {};
                v.id = 0;
                v.fade = v.length = 64;
            }
            auto read = [&](Id who, const string &k) { return meter(who ? who : id, k); };
            if (!v.glide.empty() && frame % 16 == 0)
                erase_if(v.glide, [&](auto &g) {
                    float now = v.active.nodes[g.first].value, next = now + (g.second - now) * .25f;
                    bool there = abs(g.second - next) <= 1e-3f * max(abs(g.second), 1e-3f);
                    v.active.tune(g.first, there ? g.second : next);
                    return there;
                });
            Stereo s = v.id ? v.active.process(fs, p, f, read) : Stereo{};
            float sent = v.id ? v.active.sent : 0;
            if (v.active.resets && !(v.active.resets & (v.active.resets - 1)) &&
                v.active.resets != v.reported) {
                v.reported = v.active.resets;
                emit(f, "warning", "nonfinite node reset", f.stack);
            }
            if (v.fade) {
                auto a = v.old.process(fs, p, f, read);
                float t = 1.f - float(--v.fade) / v.length;
                s = {lerp(a.l, s.l, t), lerp(a.r, s.r, t)};
                sent = lerp(v.old.sent, sent, t);
                if (!v.fade)
                    v.old = {};
            }
            f.trig = false;
            v.last = s;
            double m = (double(s.l) + s.r) / 2;
            v.peak = max(v.peak, float(abs(m)));
            v.squares += m * m;
            l += s.l;
            r += s.r;
            bus += sent;
            if (end && !v.fade)
                voices.erase(id);
        }
        if (bus != 0 || room.wet) {
            if (room.fs != fs)
                room.prepare(fs);
            auto back = room.process(bus, float(p.room));
            l += back.l;
            r += back.r;
        }
        l *= p.gain;
        r *= p.gain;
        // A limiter in place of a hard edge: it turns down at once, waits a moment and lets go over a fifth of a second.
        double most = max(abs(l), abs(r));
        clipped += most > 1;
        if (most * held > 1)
            held = float(1 / most), holding = fs / 50;
        else if (holding)
            holding--;
        else if (held < 1)
            held = min(1.f, held + (1 - held) * 5.f / fs + 1e-7f);
        if (held < 1)
            l *= held, r *= held;
        return {float(clamp(l, -1., 1.)), float(clamp(r, -1., 1.))};
    }
    void edit(const Project &before, const Project &after, map<Id, Graph> compiled) {
        check(after.w == p.w && after.h == p.h, "Stop to resize");
        auto next = after;
        for (int i = 0; i < p.w * p.h; i++) {
            if (before.c[i].p == after.c[i].p)
                next.c[i].p = p.c[i].p;
            if (before.c[i].g == after.c[i].g)
                next.c[i].g = p.c[i].g;
            if (before.c[i].action == after.c[i].action)
                next.c[i].action = p.c[i].action;
            if (before.c[i].v == after.c[i].v)
                next.c[i].v = p.c[i].v;
        }
        vector<Id> changing;
        size_t bytes = 0;
        for (auto &[id, f] : fish)
            if (f.ins)
                check(compiled.count(f.ins), "E_VOICE in use");
        for (auto &[id, v] : voices) {
            bytes += v.active.memory;
            if (v.id && compiled.at(v.id).source != graphs.at(v.id).source) {
                changing.push_back(id);
                bytes += compiled.at(v.id).memory;
            } else
                bytes += v.old.memory;
        }
        check(bytes <= 128 * 1024 * 1024, "E_MEMORY");
        install(std::move(next));
        // An unchanged sound keeps what fish have done to it.
        for (auto &[id, g] : graphs)
            if (compiled.count(id) && compiled.at(id).source == g.source)
                compiled.at(id) = std::move(g);
            else
                erase_if(tuned, [id = id](auto &t) { return t.first.first == id; });
        graphs = std::move(compiled);
        placePatches();
        for (auto &[id, f] : fish) {
            if (!f.ins || f.dials.empty())
                continue;
            // Without its lane a number returns to the one in the text.
            auto &lanes = p.ins.at(f.ins).lanes;
            erase_if(f.dials, [&](auto &d) {
                if (any_of(lanes.begin(), lanes.end(), [&](auto &c) { return c.key() == d.first; }))
                    return false;
                auto v = voices.find(id);
                int i = patch::leaf(graphs.at(f.ins), Control{d.first.first, d.first.second});
                if (i >= 0 && v != voices.end() && v->second.id == f.ins &&
                    v->second.active.source == graphs.at(f.ins).source) {
                    v->second.glide.erase(i);
                    v->second.active.tune(i, graphs.at(f.ins).nodes[i].value);
                }
                return true;
            });
        }
        for (Id id : changing)
            activate(fish.at(id), voices.at(id), 128);
        if (!fish.empty()) {
            auto &f = fish.begin()->second;
            emit(f, "editor", "apply", f.stack);
        }
    }
    bool partial = false, one = false, acted = false;
    Id cursor = 0;
    bool tick(Stereo &s, bool single) {
        one = single;
        acted = false;
        if (!partial) {
            if (ordinalFrame != frame)
                ordinal = 0;
            total = 0;
            cursor = 0;
            if (frame && frame % 64 == 0)
                publish();
        }
        for (auto &[id, f] : fish)
            if (id >= cursor && f.due <= frame && (f.status == "ready" || f.status == "sleeping")) {
                if (!partial || cursor != id)
                    credits = 0;
                cursor = id;
                dispatch(f);
                if (single && acted) {
                    partial = true;
                    return false;
                }
            }
        partial = false;
        if (!writes.empty() || !messages.empty() || !signals.empty() || !births.empty() || total)
            commit();
        s = audio();
        frame++;
        return true;
    }
    void render(span<Stereo> out) {
        // Re-evaluate dispatch eligibility after each event and at control
        // boundaries. Between them voices still run one sample at a time.
        while (!out.empty()) {
            tick(out.front(), false);
            out = out.subspan(1);
            if (out.empty())
                break;
            size_t quiet = min<size_t>(out.size(), (64 - frame % 64) % 64);
            for (const auto &[id, f] : fish)
                if (f.status == "ready" || f.status == "sleeping")
                    quiet = min<U>(quiet, f.due <= frame ? 0 : f.due - frame);
            for (auto &sample : out.first(quiet)) {
                sample = audio();
                ++frame;
            }
            out = out.subspan(quiet);
        }
    }
    void step(bool event) {
        Stereo s;
        if (!tick(s, !event))
            return;
        U next = UINT64_MAX;
        for (auto &[id, f] : fish)
            if (f.status == "sleeping" || f.status == "ready")
                next = min(next, f.due);
            else if (f.status == "until")
                next = min(next, (frame / 64 + 1) * 64);
        if (next == UINT64_MAX)
            next = frame + 63;
        next = min(next, frame + U(fs) * 5);
        while (frame < next)
            tick(s, false);
    }
};
} // namespace shoal
