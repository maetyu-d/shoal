#include <shoal/replay.hpp>
#include <shoal/wav.hpp>
#include <shoal/io.hpp>
#include <shoal/engine.hpp>
#include <iostream>
using namespace shoal;
J stackJson(const vector<V> &v) {
    J j = J::array();
    for (auto a : v)
        j.push_back(a.type == 'i'   ? J(a.n)
                    : a.type == 'r' ? J{{"ratio", {a.n, a.d}}}
                                    : J{{"fixedRaw", a.n}});
    return j;
}
int main(int argc, char **argv) {
    bool replay = false, json = false;
    try {
        check(argc >= 3, "usage: shoal_cli validate|inspect|trace|render|canonicalize project.shoal");
        string cmd = argv[1], path;
        bool force = false, events = false;
        int fs = 48000, n = 256, x = -1, y = -1;
        U frames = 0, filter = 0;
        for (int i = 3; i < argc; i++) {
            string a = argv[i];
            auto next = [&]() {
                check(++i < argc, "usage");
                return string(argv[i]);
            };
            auto number = [&]() {
                string s = next();
                check(s.size() && s.size() < 19 && s.find_first_not_of("0123456789") == string::npos,
                      "usage");
                return stoull(s);
            };
            auto small = [&]() {
                U x = number();
                check(x <= INT32_MAX, "usage");
                return int(x);
            };
            if (a == "--replay")
                replay = true;
            else if (a == "--out")
                path = next();
            else if (a == "--frames")
                frames = number();
            else if (a == "--chunk")
                n = small();
            else if (a == "--rate")
                fs = small();
            else if (a == "--body") {
                x = small();
                y = small();
            } else if (a == "--fish")
                filter = number();
            else if (a == "--json")
                json = true;
            else if (a == "--force")
                force = true;
            else if (a == "--events-only")
                events = true;
            else
                check(a == "--jsonl", "usage");
        }
        check(n > 0 && n <= 1048576 && fs >= 8000 && fs <= 192000, "usage");
        auto j = load(argv[2]);
        Timeline timeline;
        if (replay)
            timeline.read(j, fs);
        auto p = decode(j);
        if (cmd == "validate") {
            cout << (json ? "{\"valid\":true}" : "valid") << '\n';
            return 0;
        }
        if (cmd == "inspect") {
            int i = p.at(x, y, false);
            check(i >= 0, "usage");
            cout << (p.label[i] < 0 ? J{{"neutral", true}} : J(p.bodies[p.label[i]].geo)) << '\n';
            return 0;
        }
        auto output = [&] {
            check(!path.empty(), "usage");
            check(force || !filesystem::exists(path), "E_IO use --force");
        };
        if (cmd == "canonicalize") {
            output();
            save(path, j);
            return 0;
        }
        check((cmd == "trace" || cmd == "render") && frames, "usage");
        Wav wav;
        if (cmd == "render") {
            output();
            wav.open(path, frames, fs);
        }
        Engine engine(p, fs);
        if (cmd == "render")
            engine.trace = [](const Event &e) {
                if (e.phase == "fault" || e.phase == "warning" || e.op == "W_CONFLICT")
                    cerr << "frame " << e.frame << " fish " << e.id << " " << e.op << '\n';
            };
        if (cmd == "trace")
            engine.trace = [&](const Event &e) {
                if ((filter && e.id != filter) || (events && e.op == "continue"))
                    return;
                cout << J{{"frame", e.frame},
                          {"ordinal", e.ordinal},
                          {"fish", e.id},
                          {"x", e.pos % p.w},
                          {"y", e.pos / p.w},
                          {"dir", headingJson(e.d, e.hx, e.hy)},
                          {"phase", e.phase},
                          {"op", e.op},
                          {"stackBefore", stackJson(e.before)},
                          {"stackAfter", stackJson(e.after)},
                          {"status", e.status},
                          {"gridRevision", e.revision},
                          {"source", e.from},
                          {"paints", {e.src, e.dst}},
                          {"delta", e.src < 2 || e.dst < 2
                                        ? J(nullptr)
                                        : J::array({mod(e.dst - e.src, 6),
                                                    mod((e.dst - 2) / 6 - (e.src - 2) / 6, 3)})}}
                     << '\n';
            };
        vector<Stereo> b(n);
        while (frames) {
            auto count = min<U>(frames, n);
            timeline.process(engine, p, span(b).first(count));
            if (cmd == "render")
                wav.write(span(b).first(count));
            frames -= count;
        }
        if (cmd == "render") {
            wav.out.close();
            check(bool(wav.out), "E_IO finalizing WAV");
        }
        return engine.failed ? 4 : 0;
    } catch (exception &e) {
        string s = e.what();
        auto problem = dynamic_cast<const SourceError *>(&e);
        string correction = "Check the referenced field against docs/shoal.schema.json";
        if (s.starts_with("E_CYCLE"))
            correction = "Replace a cyclic tap with feed to read the previous sample.";
        if (s.starts_with("E_ARITY"))
            correction = "Check the argument count and operator name.";
        if (s.starts_with("E_ANCHOR"))
            correction = "Anchor each instrument to a distinct chromatic body.";
        if (s.starts_with("E_PAINT"))
            correction = "Use paint 0 through 19 and keep occupied cells off black.";
        if (json)
            cout << J{{"valid", false},
                      {"error", s},
                      {"code", s.starts_with("E_") ? s.substr(0, s.find(" ")) : "E_SCHEMA"},
                      {"pointer", problem ? problem->pointer : ""},
                      {"correction", correction}}
                 << '\n';
        cerr << s << '\n';
        // The wording of filesystem errors differs between platforms, so test the type.
        bool io = s.starts_with("E_IO") || dynamic_cast<const filesystem::filesystem_error *>(&e);
        return s.starts_with("usage") ? 2 : io ? 5 : 3;
    }
}
