#pragma once
#include "patch.hpp"
#include "png.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <chrono>
#include <filesystem>
namespace shoal {
using J = nlohmann::json;
inline I num(const J &v, I lo = 0, I hi = UINT32_MAX) {
    check(v.is_number_integer() && (!v.is_number_unsigned() || v.get<U>() <= U(hi)) &&
              v.get<I>() >= lo && v.get<I>() <= hi,
          "E_SCHEMA integer");
    return v.get<I>();
}
inline void fields(const J &v, string f) {
    check(v.is_object(), "E_SCHEMA object");
    for (auto &[k, x] : v.items())
        check(!k.empty() && k.find(" ") == string::npos &&
                  (" " + f + " ").find(" " + k + " ") != string::npos,
              "E_SCHEMA /" + k);
}
inline const string dirs = "ESWN", glyphs = " >v<^/\\?_|#:$gp@*&~!.";
inline V ratio(const J &j) {
    check(j.is_array() && j.size() == 2);
    return V::ratio(num(j[0], INT32_MIN, INT32_MAX), num(j[1], 1, INT32_MAX));
}
inline V value(const J &j) {
    if (j.is_object() && j.size() == 1) {
        if (j.contains("ratio"))
            return ratio(j.at("ratio"));
        if (j.contains("fixedRaw"))
            return {int(num(j.at("fixedRaw"), INT32_MIN, INT32_MAX)), 65536, 'f'};
    }
    return {int(num(j, INT32_MIN, INT32_MAX))};
}
// A heading is E, SE, S and so on, or [across, down] in cells for any other angle.
inline const array<pair<const char *, pair<int, int>>, 4> diagonals = {
    {{"SE", {1, 1}}, {"SW", {-1, 1}}, {"NW", {-1, -1}}, {"NE", {1, -1}}}};
inline void readHeading(const J &j, Start &s) {
    if (j.is_array()) {
        check(j.size() == 2, "E_SCHEMA /fish/dir");
        s.aim(int(num(j[0], -512, 512)), int(num(j[1], -512, 512)));
        return;
    }
    auto name = j.get<string>();
    for (auto &[text, v] : diagonals)
        if (name == text)
            return s.aim(v.first, v.second);
    check(name.size() == 1 && dirs.find(name) < 4, "E_SCHEMA /fish/dir");
    s.face(int(dirs.find(name)));
}
inline J headingJson(int d, int hx, int hy) {
    if (!hx)
        return string(1, dirs[d]);
    for (auto &[text, v] : diagonals)
        if (v == pair{hx, hy})
            return text;
    return J::array({hx, hy});
}
inline Action parseAction(const J &a) {
    static const map<string, int> arities = {
        {"push", 1},    {"add", 0},     {"sub", 0},   {"mul", 0},    {"div", 0},     {"dup", 0},
        {"swap", 0},    {"rot", 0},     {"drop", 0},  {"store", 0},  {"read", 0},    {"bind", 1},
        {"trigger", 0}, {"release", 0}, {"wait", 1},  {"rest", 1},   {"sustain", 1}, {"rate", 1},
        {"yield", 0},   {"sample", 2},  {"until", 4}, {"sync", 1},   {"signal", 1},  {"spawn", 1},
        {"send", 2},    {"recv", 0},    {"paint", 3}, {"erase", 2},  {"hue", 3},     {"invert", 2},
        {"move", 4},    {"clone", 4},   {"turn", 3},  {"mirror", 3}, {"grow", 2},    {"shrink", 2},
        {"die", 0},     {"heading", 2}, {"tune", 3}, {"jump", 2},
        {"play", 2},    {"cue", 1},     {"meet", 1}};
    Action r{a.at("op")};
    check(arities.count(r.op) && a.at("args").size() == arities.at(r.op), "E_ARITY " + r.op);
    for (auto &v : a.at("args")) {
        int i = r.args.size();
        Arg b;
        bool sample = r.op == "until" || r.op == "sample";
        if (i == 0 &&
            (sample || ((r.op == "bind" || r.op == "send" || r.op == "sync" || r.op == "signal" || r.op == "play") &&
                        v.is_number_integer()))) {
            b.kind = "reference";
            b.reference = Id(num(v, sample ? 0 : 1, UINT32_MAX));
        } else if (((r.op == "until" || r.op == "sample") && i == 1) || (r.op == "until" && i == 2) ||
                   (r.op == "mirror" && i == 2)) {
            b.key = v.get<string>();
            string allowed = r.op == "mirror" ? " x y "
                             : i == 1         ? " mono left right rms peak "
                                              : " lt le eq ge gt ";
            check(!b.key.empty() && b.key.find(" ") == string::npos &&
                      allowed.find(" " + b.key + " ") != string::npos,
                  "E_SCHEMA enum");
            b.kind = "literal";
        } else if (v.is_object() && !v.contains("ratio")) {
            check(v.size() == 1);
            b.kind = v.begin().key();
            auto &x = *v.begin();
            if (b.kind == "reg")
                b.value.n = num(x, 0, 255);
            else if (b.kind == "geo") {
                b.key = x.get<string>();
                check(!b.key.empty() && b.key.find(" ") == string::npos &&
                      string(" a w h p o n ix iy d depth span forward lateral v ")
                              .find(" " + b.key + " ") != string::npos);
            } else
                check((b.kind == "fish" && x == "id") || (b.kind == "pop" && x == true),
                      "E_SCHEMA operand");
        } else
            b.value = value(v);
        r.args.push_back(b);
    }
    return r;
}
struct SourceError : runtime_error {
    string pointer;
    SourceError(string location, const string &reason)
        : runtime_error(reason), pointer(std::move(location)) {}
};
// Sounds are stored as 16-bit numbers, low byte first, written in base64.
inline string packSound(span<const float> data) {
    static const char *abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    string bytes, out;
    bytes.reserve(data.size() * 2);
    for (float x : data) {
        int v = int(lround(clamp(x, -1.f, 1.f) * 32767));
        bytes += char(v & 255), bytes += char((v >> 8) & 255);
    }
    for (size_t i = 0; i < bytes.size(); i += 3) {
        unsigned n = (unsigned char)bytes[i] << 16;
        if (i + 1 < bytes.size())
            n |= (unsigned char)bytes[i + 1] << 8;
        if (i + 2 < bytes.size())
            n |= (unsigned char)bytes[i + 2];
        out += abc[n >> 18], out += abc[(n >> 12) & 63];
        out += i + 1 < bytes.size() ? abc[(n >> 6) & 63] : '=';
        out += i + 2 < bytes.size() ? abc[n & 63] : '=';
    }
    return out;
}
inline shared_ptr<const vector<float>> unpackSound(const string &text) {
    // Every edit decodes the project again, so a sound already unpacked is used as it is.
    static map<pair<size_t, size_t>, weak_ptr<const vector<float>>> seen;
    pair<size_t, size_t> key{hash<string>{}(text), text.size()};
    if (auto had = seen[key].lock())
        return had;
    check(text.size() % 4 == 0, "E_SCHEMA sound data");
    string bytes;
    bytes.reserve(text.size() / 4 * 3);
    unsigned n = 0;
    int have = 0, pad = 0;
    for (char c : text) {
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
                : c == '+' ? 62 : c == '/' ? 63 : c == '=' ? -2 : -1;
        check(v != -1 && (!pad || v == -2), "E_SCHEMA sound data");
        pad += v == -2;
        n = n << 6 | unsigned(max(v, 0));
        if (++have == 4) {
            bytes += char(n >> 16), bytes += char(n >> 8), bytes += char(n);
            have = 0, n = 0;
        }
    }
    check(pad <= 2 && bytes.size() >= size_t(pad), "E_SCHEMA sound data");
    bytes.resize(bytes.size() - pad);
    check(bytes.size() >= 2 && bytes.size() % 2 == 0, "E_SCHEMA sound data");
    auto data = make_shared<vector<float>>(bytes.size() / 2);
    for (size_t i = 0; i < data->size(); i++)
        (*data)[i] = int16_t((unsigned char)bytes[2 * i] | (unsigned char)bytes[2 * i + 1] << 8) / 32767.f;
    erase_if(seen, [](auto &s) { return s.second.expired(); });
    seen[key] = data;
    return data;
}
inline bool soundName(const string &s) {
    return !s.empty() && s.size() <= 32 && isalpha((unsigned char)s[0]) &&
           ranges::all_of(s, [](unsigned char c) { return isalnum(c) || c == '-' || c == '_'; });
}
inline Project decode(const J &j) {
    string where;
    try {
        check(!j.contains("extensions") || j.at("extensions").is_object(), "E_SCHEMA /extensions");
        fields(j, "schema version grid settings actions instruments fish extensions samples");
        where = "/version";
        check(j.at("schema") == "shoal" && num(j.at("version")) == 1, "E_SCHEMA /version");
        Project p;
        if (j.contains("samples")) {
            where = "/samples";
            check(j.at("samples").is_array() && j.at("samples").size() <= 16, "E_SCHEMA up to 16 sounds");
            for (auto &z : j.at("samples")) {
                fields(z, "name rate data");
                string name = z.at("name");
                check(soundName(name) && !p.sounds.count(name), "E_SCHEMA sound name");
                Sound s{int(num(z.at("rate"), 4000, 192000)), unpackSound(z.at("data").get_ref<const string &>())};
                check(s.data->size() <= size_t(s.rate) * 20, "E_SCHEMA a sound may last 20 seconds");
                p.sounds[name] = s;
            }
        }
        where = "/grid";
        auto &g = j.at("grid");
        fields(g, "width height wrapX wrapY cells");
        where = "/grid/width";
        p.w = num(g.at("width"), 1, 512);
        where = "/grid/height";
        p.h = num(g.at("height"), 1, 512);
        p.c.resize(p.w * p.h);
        where = "/grid/wrapX";
        p.wx = g.value("wrapX", true);
        where = "/grid/wrapY";
        p.wy = g.value("wrapY", true);
        where = "/settings";
        auto s = j.value("settings", J::object());
        fields(s, "seed bpm unitsPerQuarter masterGain arithmetic travel room");
        auto prop = [&](string k, J d) { return s.contains(k) ? s.at(k) : d; };
        where = "/settings/seed";
        p.seed = num(prop("seed", 1));
        where = "/settings/bpm";
        p.bpm = num(prop("bpm", 120), 1, 999);
        where = "/settings/unitsPerQuarter";
        p.units = num(prop("unitsPerQuarter", 4), 1, 960);
        where = "/settings/masterGain";
        check(prop("masterGain", .125).is_number(), "E_SCHEMA /settings/masterGain");
        p.gain = s.value("masterGain", .125);
        check(p.gain >= 0 && p.gain <= 1);
        where = "/settings/room";
        check(prop("room", .8).is_number(), "E_SCHEMA /settings/room");
        p.room = s.value("room", .8);
        check(p.room >= 0 && p.room <= 1);
        where = "/settings/arithmetic";
        string mode = s.value("arithmetic", "checked");
        p.small = mode == "i8";
        check(p.small || mode == "checked");
        auto pos = [&](const J &x, const J &y) { return p.at(num(x, 0, p.w - 1), num(y, 0, p.h - 1)); };
        where = "/settings/travel";
        p.travel = ratio(prop("travel", J::array({0, 1})));
        check(p.travel.n >= 0 && p.travel.real() <= 1e6);
        set<Id> acts;
        set<int> used;
        auto actions = j.value("actions", J::array());
        check(actions.is_array() && actions.size() <= 4096);
        where = "/actions";
        for (size_t index = 0; index < actions.size(); ++index) {
            auto &a = actions.at(index);
            where = "/actions/" + to_string(index);
            fields(a, "id op args");
            check(acts.insert(num(a.at("id"), 1)).second && a.at("args").is_array() &&
                      a.at("op").is_string(),
                  "E_SCHEMA /actions");
            p.actions[num(a.at("id"))] = parseAction(a);
        }
        check(g.at("cells").is_array() && j.at("instruments").is_array() && j.at("fish").is_array());
        where = "/grid/cells";
        for (size_t index = 0; index < g.at("cells").size(); ++index) {
            auto &a = g.at("cells").at(index);
            where = "/grid/cells/" + to_string(index);
            check(a.is_array() && (a.size() == 5 || a.size() == 6));
            int i = pos(a[0], a[1]);
            string v = a[3];
            Id id = num(a[4]);
            check(used.insert(i).second && v.size() == 1 && glyphs.find(v) != string::npos &&
                      (!id || acts.count(id)),
                  "E_SCHEMA /grid/cells");
            check(a[2].is_number_integer() && a[2] >= 0 && a[2] <= 19, "E_PAINT /grid/cells");
            p.c[i] = {int(num(a[2], 0, 19)), v[0], id};
            if (a.size() == 6) {
                check(a[5].is_array() && a[5].size() <= p.c[i].v.size(), "E_SCHEMA values");
                for (size_t k = 0; k < a[5].size(); k++)
                    p.c[i].v[k] = uint8_t(num(a[5][k], 0, 64));
            }
        }
        where = "/instruments";
        for (size_t index = 0; index < j.at("instruments").size(); ++index) {
            auto &a = j.at("instruments").at(index);
            where = "/instruments/" + to_string(index);
            fields(a, "id name expr anchor patch lanes");
            Id id = num(a.at("id"), 1);
            check(!p.ins.count(id) && p.ins.size() < 256);
            Ins z{a.at("name"), a.at("expr")};
            check(z.name.size() <= 128 && z.expr.size() <= 65536);
            if (a.contains("anchor")) {
                auto &v = a.at("anchor");
                check(v.size() == 2);
                z.anchor = pos(v[0], v[1]);
            }
            if (a.contains("patch")) {
                auto &v = a.at("patch");
                check(v.size() == 2 || v.size() == 3);
                z.patch = pos(v[0], v[1]);
                if (v.size() == 3)
                    z.rows = num(v[2], 1, 512);
            }
            where += "/expr";
            Graph graph(z.expr);
            z.steps = patch::steps(graph);
            if (a.contains("lanes")) {
                auto &lanes = a.at("lanes");
                check(lanes.is_array() && lanes.size() <= 64, "E_SCHEMA lanes");
                set<pair<Id, int>> keys;
                for (auto &v : lanes) {
                    fields(v, "op arg y height paint low high slot name");
                    Control c{Id(num(v.at("op"), 1)), int(num(v.at("arg"), 0, 1024)), int(num(v.at("y"), 0, p.h - 1)),
                              int(num(v.at("height"), 1, 64)), int(num(v.at("paint"), 2, 19)),
                              v.at("low").get<double>(), v.at("high").get<double>()};
                    if (v.contains("slot"))
                        c.slot = num(v.at("slot"), 0, 7);
                    if (v.contains("name"))
                        c.name = v.at("name").get<string>();
                    check(c.name.size() <= 48, "E_SCHEMA lane name");
                    check((c.slot || c.y - c.h + 1 >= 0) && abs(c.low) <= 1e6 && abs(c.high) <= 1e6, "E_RANGE lane");
                    check(keys.insert(c.key()).second, "E_SCHEMA two lanes set one number");
                    int leaf = patch::leaf(graph, c);
                    check(leaf >= 0, "E_TYPE this lane has no number to set");
                    if (auto d = graph.dial(leaf)) { // What the sound's own text says comes first.
                        c.name = d->name;
                        c.low = d->low, c.high = d->high;
                        check(abs(c.low) <= 1e6 && abs(c.high) <= 1e6, "E_RANGE lane");
                    }
                    z.lanes.push_back(c);
                }
            }
            p.ins[id] = z;
        }
        where = "/fish";
        for (size_t index = 0; index < j.at("fish").size(); ++index) {
            auto &a = j.at("fish").at(index);
            where = "/fish/" + to_string(index);
            fields(a, "id x y dir instrument rate stack registers drift wake");
            Id id = num(a.at("id"), 1);
            int i = pos(a.at("x"), a.at("y"));
            Id ins = a.contains("instrument") ? num(a.at("instrument")) : 0;
            check(!p.starts.count(id) && p.starts.size() < 256 && p.c[i].p != 1 && (!ins || p.ins.count(ins)),
                  "E_SCHEMA /fish");
            p.starts[id] = {id, i, 0, ins};
            auto &z = p.starts[id];
            readHeading(a.at("dir"), z);
            z.drift = a.value("drift", false);
            check(!z.drift || !ins, "E_SCHEMA a drifting fish has no instrument of its own");
            z.wake = a.value("wake", false);
            check(!z.wake || z.drift, "E_SCHEMA only a drifting fish leaves a wake");
            if (a.contains("stack")) {
                auto &st = a.at("stack");
                check(st.is_array() && st.size() <= 1024);
                for (auto &v : st)
                    z.stack.push_back(value(v));
            }
            if (a.contains("rate")) {
                z.rate = ratio(a.at("rate"));
                check(z.rate.real() >= 1. / 1024 && z.rate.real() <= 1024);
            }
            if (a.contains("registers")) {
                set<int> seen;
                check(a.at("registers").is_array());
                for (auto &v : a.at("registers")) {
                    check(v.size() == 2);
                    int k = num(v.at(0), 0, 255);
                    check(seen.insert(k).second);
                    z.reg[k] = value(v.at(1));
                }
            }
        }
        for (auto &[id, a] : p.actions)
            if ((a.op == "bind" || a.op == "play") && a.args[0].kind == "reference")
                check(p.ins.count(a.args[0].reference), "E_VOICE /actions");
        where = "/instruments";
        p.rebuild();
        return p;
    } catch (const exception &e) {
        throw SourceError(where, e.what());
    }
}
inline J cellJson(int x, int y, const Cell &a) {
    J c = {x, y, a.p, string(1, a.g), a.action};
    size_t n = a.v.size();
    while (n && !a.v[n - 1])
        --n;
    if (n) {
        c.push_back(J::array());
        for (size_t k = 0; k < n; k++)
            c[5].push_back(int(a.v[k]));
    }
    return c;
}
inline J canonical(J j) {
    auto p = decode(j);
    for (auto &i : j["instruments"])
        i["expr"] = Graph(i["expr"].get<string>()).print();
    auto reduce = [](J &x) {
        auto r = ratio(x);
        x = {r.n, r.d};
    };
    for (auto &f : j["fish"]) {
        if (f.contains("rate"))
            reduce(f["rate"]);
        Start way;
        readHeading(f.at("dir"), way);
        f["dir"] = headingJson(way.d, way.hx, way.hy);
        if (f.contains("registers")) {
            auto &r = f["registers"];
            sort(r.begin(), r.end(), [](const J &a, const J &b) { return a[0] < b[0]; });
            for (auto &v : r)
                if (v[1].contains("ratio"))
                    reduce(v[1]["ratio"]);
        }
        if (f.contains("stack"))
            for (auto &v : f["stack"])
                if (v.contains("ratio"))
                    reduce(v["ratio"]);
    }
    if (j.contains("actions"))
        for (auto &a : j["actions"])
            for (auto &v : a["args"])
                if (v.contains("ratio"))
                    reduce(v["ratio"]);
    auto &s = j["settings"];
    s = {{"bpm", p.bpm},
         {"unitsPerQuarter", p.units},
         {"masterGain", p.gain},
         {"seed", p.seed},
         {"arithmetic", p.small ? "i8" : "checked"},
         {"travel", J::array({p.travel.n, p.travel.d})}};
    if (p.room != .8)
        s["room"] = p.room;
    auto &g = j["grid"];
    g["wrapX"] = p.wx;
    g["wrapY"] = p.wy;
    auto &c = g["cells"];
    c = J::array();
    for (int i = 0; i < p.w * p.h; i++) {
        auto a = p.c[i];
        if (a != Cell{})
            c.push_back(cellJson(i % p.w, i / p.w, a));
    }
    for (string k : {"actions", "fish", "instruments"})
        if (j.contains(k))
            sort(j[k].begin(), j[k].end(),
                 [](const J &a, const J &b) { return a.at("id") < b.at("id"); });
    return j;
}
inline J load(filesystem::path path) {
    ifstream f(path, ios::binary);
    check(bool(f), "E_IO open");
    auto size = filesystem::file_size(path);
    check(size <= 4 * 16777216u, "E_IO file exceeds 64 MiB");
    string bytes(size, '\0');
    f.read(bytes.data(), streamsize(size));
    check(size_t(f.gcount()) == size, "E_IO read");
    check(!bytes.starts_with("\xff\xd8"), "A JPEG image cannot hold a Shoal project. Open the original PNG.");
    if (png::is(bytes)) // A picture with its project inside.
        bytes = png::extract(bytes);
    check(bytes.size() <= 16777216, "E_IO project exceeds 16 MiB");
    vector<set<string>> keys;
    auto j = J::parse(bytes, [&](int d, J::parse_event_t e, J &v) {
        check(d < 128);
        using E = J::parse_event_t;
        if (e == E::object_start)
            keys.emplace_back();
        if (e == E::key)
            check(keys.back().insert(v.get<string>()).second, "E_SCHEMA duplicate key");
        if (e == E::object_end)
            keys.pop_back();
        return true;
    });
    decode(j);
    return j;
}
// With a PNG picture given, the project is saved inside it.
inline void save(filesystem::path path, J j, const string &picture = {}) {
    auto bytes = canonical(j).dump(2) + "\n";
    auto tmp = path;
    tmp += ".tmp." + to_string(chrono::steady_clock::now().time_since_epoch().count());
    check(bytes.size() <= 16777216, "E_IO project exceeds 16 MiB");
    if (!picture.empty())
        bytes = png::embed(picture, canonical(j).dump());
    else
        check(path.extension() != ".png", "E_IO only the Shoal app can draw an image. Use a .shoal name here");
    check(!filesystem::exists(tmp), "E_IO temporary path");
    try {
        ofstream f(tmp, ios::binary);
        f << bytes;
        f.close();
        check(bool(f), "E_IO write");
        filesystem::rename(tmp, path);
    } catch (...) {
        error_code ec;
        filesystem::remove(tmp, ec);
        throw;
    }
}
} // namespace shoal
