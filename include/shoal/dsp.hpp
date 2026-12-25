#pragma once
#include <sstream>
#include "core.hpp"
#include <charconv>
#include <numbers>
namespace shoal {
struct Stereo {
    float l = 0, r = 0;
};
enum class Op : uint8_t {
    none,
    kadd,
    kanchor,
    kclip,
    kcomb,
    kdelay,
    kdiv,
    kdust,
    kenv,
    kfeed,
    kfold,
    kgate,
    kgeo,
    khold,
    kleak,
    kleft,
    kmeter,
    kmix,
    kmul,
    knoise,
    kpulse,
    kreg,
    kres,
    kright,
    kslew,
    kstereo,
    ksub,
    ktap,
    ktrig,
    kwalk,
    khorn,
    ksaw,
    kswoop,
    kshwave,
    ksalt,
    kshslew,
    kgear,
    kshpulse,
    ktoggle,
    ktogo,
    kmount,
    ksmoke,
    kshdust,
    kfog,
    khaze,
    kswamp,
    kstring,
    kshcomb,
    kshzither,
    kwater,
    kwheel,
    ksauce,
    ksalsa,
    kfourses,
    kshpress,
    kshleak,
    kshreflect,
    kreturn,
    kand,
    kxor,
    ksquare,
    kmodo,
    kworm,
    kscale,
    kladder,
    khorse,
    kreflect,
    kpress,
    kzither,
    kshenv,
    kclock,
    kcounter,
    ksequence,
    kxmul,
    kxmodo,
    kxhorn,
    kxsaw,
    kxmount,
    kxswoop,
    kxsquare,
    kxsmoke,
    kxdust,
    kxwave,
    kxsalt,
    kxleak,
    kxsauce,
    kxsalsa,
    kxstring,
    kxtoggle,
    kxpulse,
    kwave,
    ksawtooth,
    ktri,
    kfm,
    klow,
    khigh,
    kband,
    kadsr,
    kdrive,
    knote,
    kpan,
    kchorus,
    kreverb,
    ksuper,
    khollow,
    ktear,
    kpluck,
    kchime,
    kdeep,
    kvowel,
    kglide,
    kstrike,
    kcrush,
    kphaser,
    kecho,
    ksend,
    ksample,
    kkick,
    ksnare,
    khat,
    kfall,
    kdrift,
    kbeats,
    kmorph,
    kgrains,
    ksquash,
    kduck,
    ktone,
    kshift
};
struct Node {
    Op code = Op::none;
    string op, text;
    Id id = 0;
    vector<int> args;
    size_t begin = 0, end = 0;
    float value = 0, prev = 0, older = 0, clock = 0, start = 0;
    double phase = 0;
    Id rng = 0;
    int ref = -1;
    vector<float> line;
    int cursor = 0;
    bool folded = false;
    bool control = false; // Byte-scaled value, as opposed to a normalised signal.
};
struct Graph {
    double keyRatio = 1, hornRatio = 1;
    string source;
    size_t pos = 0;
    vector<Node> nodes;
    map<Id, int> ids;
    vector<int> order;
    int root = 0;
    size_t memory = 0;
    U zeros = 0, resets = 0;
    float sent = 0; // What this sample put into the shared room.
    void skip() {
        while (pos < source.size()) {
            char c = source[pos];
            if (c == ';') {
                while (pos < source.size() && source[pos] != '\n')
                    pos++;
            } else if (isspace((unsigned char)c))
                pos++;
            else
                break;
        }
    }
    string word() {
        skip();
        size_t a = pos;
        while (pos < source.size() && string(" \t\r\n();").find(source[pos]) == string::npos)
            pos++;
        check(pos > a, "E_SCHEMA token " + to_string(pos));
        return source.substr(a, pos - a);
    }
    static Id integer(string s) {
        Id n = 0;
        auto r = from_chars(s.data(), s.data() + s.size(), n);
        check(r.ec == errc{} && r.ptr == s.data() + s.size(), "E_TYPE " + s);
        return n;
    }
    int parse(int depth) {
        skip();
        check(depth <= 32 && nodes.size() < 256 && pos < source.size(),
              "E_RANGE expression at " + to_string(pos));
        int i = nodes.size();
        nodes.emplace_back();
        Node z;
        z.begin = pos;
        // (dial name value low high) is a number with a name and a range, which the grid can then play.
        if (size_t after = pos + 1; source[pos] == '(' && (pos = after, skip(), source.compare(pos, 4, "dial") == 0) &&
                                    pos + 4 < source.size() && isspace((unsigned char)source[pos + 4])) {
            pos += 4;
            Dial d{i, word()};
            check(isalpha((unsigned char)d.name[0]) && d.name.size() <= 48, "E_SCHEMA a dial needs a name first, at " + to_string(pos));
            skip();
            z.begin = pos;
            z.text = word();
            z.value = number(z.text);
            z.end = pos;
            d.lowText = word(), d.highText = word();
            d.low = exact(d.lowText), d.high = exact(d.highText);
            skip();
            check(pos < source.size() && source[pos] == ')', "E_SCHEMA a dial is (dial name value low high), at " + to_string(pos));
            pos++;
            dials.push_back(d);
            nodes[i] = std::move(z);
            return i;
        } else
            pos = z.begin;
        if (source[pos] == '(') {
            pos++;
            z.op = word();
            auto k = z.op.find('@');
            if (k != string::npos) {
                auto s = z.op.substr(k + 1);
                z.id = integer(s);
                check(z.id && s[0] != '0' && ids.emplace(z.id, i).second, "E_SCHEMA duplicate ID");
                z.op.resize(k);
                check(!z.op.empty(), "E_SCHEMA operator");
            }
            skip();
            while (pos < source.size() && source[pos] != ')') {
                z.args.push_back(parse(depth + 1));
                skip();
            }
            check(pos < source.size(), "E_SCHEMA missing )");
            pos++;
        } else {
            z.text = word();
            if (isalpha((unsigned char)z.text[0]))
                z.op = "field";
            else
                z.value = number(z.text);
        }
        z.end = pos;
        nodes[i] = std::move(z);
        return i;
    }
    struct Dial {
        int node = -1;
        string name, lowText, highText;
        double low = 0, high = 1; // Kept exact, so a range reads the same here as in a file.
    };
    vector<Dial> dials;
    const Dial *dial(int node) const {
        for (auto &d : dials)
            if (d.node == node)
                return &d;
        return nullptr;
    }
    static float number(const string &s) {
        float value = float(exact(s));
        check(isfinite(value));
        return value;
    }
    static double exact(string s) {
        double value = 0;
        {
            {
                auto slash = s.find('/');
                double divisor = 1;
                if (slash != string::npos) {
                    check(slash + 1 < s.size() && s[slash + 1] != '0');
                    divisor = integer(s.substr(slash + 1));
                    check(divisor > 0, "E_DIV_ZERO");
                    s.resize(slash);
                    check(s.find('.') == string::npos);
                }
                check(!s.empty() && isdigit(s.back()) &&
                          s.find_first_not_of("0123456789.-") == string::npos && s[0] != '.' &&
                          !s.starts_with("-."),
                      "E_TYPE " + s);
                double x;
                istringstream stream(s);
                stream.imbue(locale::classic());
                stream >> x;
                check(!stream.fail() && stream.eof(), "E_TYPE " + s);
                value = x / divisor;
                check(isfinite(value));
            }
        }
        return value;
    }
    string print(int i = 0) const {
        if (auto d = dial(i))
            return "(dial " + d->name + " " + printed(i) + " " + d->lowText + " " + d->highText + ")";
        return printed(i);
    }
    string printed(int i) const {
        auto &n = nodes.at(i);
        if (!n.text.empty()) {
            if (n.op == "field" || n.text.find('/') != string::npos)
                return n.text;
            // Integer reference tokens must retain all 32 bits.
            if (n.text.find('.') == string::npos) {
                bool negative = n.text.front() == '-';
                auto first = n.text.find_first_not_of('0', negative ? 1 : 0);
                return first == string::npos ? "0" : (negative ? "-" : "") + n.text.substr(first);
            }
            // macOS 13.0 lacks floating-point to_chars. Search for the
            // shortest decimal precision that round-trips through the parser.
            if (!n.value)
                return "0";
            for (int precision = 0; precision < numeric_limits<float>::max_digits10; precision++) {
                ostringstream output;
                output.imbue(locale::classic());
                output.precision(precision);
                output << scientific << abs(n.value);
                string digits = output.str();
                istringstream test(digits);
                test.imbue(locale::classic());
                double x;
                if (!(test >> x) || float(x) != abs(n.value))
                    continue;
                auto exponent = digits.find('e');
                int point = 1 + stoi(digits.substr(exponent + 1));
                digits.resize(exponent);
                erase(digits, '.');
                if (point <= 0)
                    digits = "0." + string(-point, '0') + digits;
                else if (point < int(digits.size()))
                    digits.insert(point, ".");
                else
                    digits.append(point - digits.size(), '0');
                return n.value < 0 ? "-" + digits : digits;
            }
            throw runtime_error("E_RANGE decimal");
        }
        string s = "(" + n.op + "@" + to_string(n.id);
        for (int j : n.args)
            s += " " + print(j);
        return s + ")";
    }
    Node &child(Node &n, int k) { return nodes.at(n.args.at(k)); }
    Graph() = default;
    explicit Graph(string text, int fs = 48000) : source(std::move(text)) {
        check(source.size() <= 65536);
        try {
            root = parse(1);
            skip();
            check(pos == source.size(), "E_SCHEMA trailing expression");
            static map<string, int> arity = {
                {"geo", 1},     {"anchor", 3}, {"reg", 1},    {"gate", 0},    {"trig", 0},
                {"meter", 2},   {"add", 2},    {"sub", 2},    {"mul", 2},     {"div", 2},
                {"mix", -1},    {"out", 1},    {"left", 1},   {"right", 1},   {"stereo", 2},
                {"tap", 1},     {"feed", 1},   {"wave", 1},   {"pulse", 2},   {"noise", 0},
                {"dust", 1},    {"walk", 2},   {"clip", 2},   {"fold", 2},    {"leak", 2},
                {"hold", 2},    {"slew", 3},   {"env", 3},    {"res", 3},     {"delay", 3},
                {"comb", 4},    {"horn", 2},   {"saw", 2},    {"swoop", 3},   {"shwave", 3},
                {"salt", 3},    {"shslew", 3}, {"gear", 2},   {"shpulse", 2}, {"horse", 4},
                {"reflect", 2}, {"press", 4},  {"zither", 3}, {"shenv", 4},
                {"toggle", 1},
                {"togo", 3},
                {"mount", 2},
                {"smoke", 0},
                {"shdust", 1},
                {"fog", 5},
                {"haze", 5},
                {"swamp", 5},
                {"string", 3},
                {"shcomb", 3},
                {"shzither", 2},
                {"water", 3},
                {"wheel", 2},
                {"sauce", 2},
                {"salsa", 2},
                {"fourses", 4},
                {"shpress", 4},
                {"shleak", 2},
                {"shreflect", 2},
                {"return", 2},
                {"and", 2},
                {"xor", 2},
                {"square", 1},
                {"modo", 2},
                {"worm", 1},
                {"scale", 1},
                {"ladder", 2},
                {"clock", 2},
                {"counter", 1},
                {"sequence", 2},
                {"xmul", 1},
                {"xmodo", 2},
                {"xhorn", 2},
                {"xsaw", 2},
                {"xmount", 2},
                {"xswoop", 2},
                {"xsquare", 2},
                {"xsmoke", 0},
                {"xdust", 1},
                {"xwave", 2},
                {"xsalt", 2},
                {"xleak", 2},
                {"xsauce", 2},
                {"xsalsa", 2},
                {"xstring", 3},
                {"xtoggle", 1},
                {"xpulse", 1},
                {"sawtooth", 1}, {"tri", 1}, {"fm", 3}, {"low", 3}, {"high", 3}, {"band", 3},
                {"adsr", 5}, {"drive", 2}, {"note", 1}, {"pan", 2}, {"chorus", 3}, {"reverb", 3},
                {"super", 2}, {"hollow", 2}, {"tear", 2}, {"pluck", 4}, {"chime", 4}, {"deep", 3}, {"vowel", 2}, {"glide", 2}, {"strike", 0}, {"crush", 3}, {"phaser", 3}, {"echo", 4}, {"send", 2}, {"sample", 4},
                {"kick", 4}, {"snare", 4}, {"hat", 3}, {"fall", 2}, {"drift", 1}, {"beats", 1}, {"morph", 2}, {"grains", 4}, {"squash", 2}, {"duck", 4}, {"tone", 4}, {"shift", 2}};
            for (int i = 0; i < int(nodes.size()); i++) {
                auto &n = nodes[i];
                if (n.text.empty() && !n.id) {
                    n.id = ids.empty() ? 1 : ids.rbegin()->first + 1;
                    check(n.id);
                    ids[n.id] = i;
                }
            }
            memory = nodes.size() * sizeof(Node);
            for (auto &[id, i] : ids) {
                auto &n = nodes[i];
                pos = n.begin;
                auto op = n.op;
                static const map<string, Op> codes = {
                    {"add", Op::kadd},         {"anchor", Op::kanchor},   {"clip", Op::kclip},
                    {"comb", Op::kcomb},       {"delay", Op::kdelay},     {"div", Op::kdiv},
                    {"dust", Op::kdust},       {"env", Op::kenv},         {"feed", Op::kfeed},
                    {"fold", Op::kfold},       {"gate", Op::kgate},       {"geo", Op::kgeo},
                    {"hold", Op::khold},       {"leak", Op::kleak},       {"left", Op::kleft},
                    {"meter", Op::kmeter},     {"mix", Op::kmix},         {"mul", Op::kmul},
                    {"noise", Op::knoise},     {"pulse", Op::kpulse},     {"reg", Op::kreg},
                    {"res", Op::kres},         {"right", Op::kright},     {"slew", Op::kslew},
                    {"stereo", Op::kstereo},   {"sub", Op::ksub},         {"tap", Op::ktap},
                    {"trig", Op::ktrig},       {"walk", Op::kwalk},       {"wave", Op::kwave},
                    {"horn", Op::khorn},       {"saw", Op::ksaw},         {"swoop", Op::kswoop},
                    {"shwave", Op::kshwave},   {"salt", Op::ksalt},       {"shslew", Op::kshslew},
                    {"gear", Op::kgear},       {"shpulse", Op::kshpulse}, {"horse", Op::khorse},
                    {"reflect", Op::kreflect}, {"press", Op::kpress},     {"zither", Op::kzither},
                    {"shenv", Op::kshenv},
                    {"toggle", Op::ktoggle},
                    {"togo", Op::ktogo},
                    {"mount", Op::kmount},
                    {"smoke", Op::ksmoke},
                    {"shdust", Op::kshdust},
                    {"fog", Op::kfog},
                    {"haze", Op::khaze},
                    {"swamp", Op::kswamp},
                    {"string", Op::kstring},
                    {"shcomb", Op::kshcomb},
                    {"shzither", Op::kshzither},
                    {"water", Op::kwater},
                    {"wheel", Op::kwheel},
                    {"sauce", Op::ksauce},
                    {"salsa", Op::ksalsa},
                    {"fourses", Op::kfourses},
                    {"shpress", Op::kshpress},
                    {"shleak", Op::kshleak},
                    {"shreflect", Op::kshreflect},
                    {"return", Op::kreturn},
                    {"and", Op::kand},
                    {"xor", Op::kxor},
                    {"square", Op::ksquare},
                    {"modo", Op::kmodo},
                    {"worm", Op::kworm},
                    {"scale", Op::kscale},
                    {"ladder", Op::kladder},
                    {"clock", Op::kclock},
                    {"counter", Op::kcounter},
                    {"sequence", Op::ksequence},
                    {"xmul", Op::kxmul},
                    {"xmodo", Op::kxmodo},
                    {"xhorn", Op::kxhorn},
                    {"xsaw", Op::kxsaw},
                    {"xmount", Op::kxmount},
                    {"xswoop", Op::kxswoop},
                    {"xsquare", Op::kxsquare},
                    {"xsmoke", Op::kxsmoke},
                    {"xdust", Op::kxdust},
                    {"xwave", Op::kxwave},
                    {"xsalt", Op::kxsalt},
                    {"xleak", Op::kxleak},
                    {"xsauce", Op::kxsauce},
                    {"xsalsa", Op::kxsalsa},
                    {"xstring", Op::kxstring},
                    {"xtoggle", Op::kxtoggle},
                    {"xpulse", Op::kxpulse},
                    {"sawtooth", Op::ksawtooth}, {"tri", Op::ktri},       {"fm", Op::kfm},
                    {"low", Op::klow},           {"high", Op::khigh},     {"band", Op::kband},
                    {"adsr", Op::kadsr},         {"drive", Op::kdrive},   {"note", Op::knote},
                    {"pan", Op::kpan},           {"chorus", Op::kchorus}, {"reverb", Op::kreverb},
                    {"super", Op::ksuper}, {"hollow", Op::khollow}, {"tear", Op::ktear}, {"pluck", Op::kpluck}, {"chime", Op::kchime}, {"deep", Op::kdeep}, {"vowel", Op::kvowel}, {"glide", Op::kglide}, {"strike", Op::kstrike}, {"crush", Op::kcrush}, {"phaser", Op::kphaser}, {"echo", Op::kecho}, {"send", Op::ksend}, {"sample", Op::ksample},
                    {"kick", Op::kkick}, {"snare", Op::ksnare}, {"hat", Op::khat}, {"fall", Op::kfall}, {"drift", Op::kdrift}, {"beats", Op::kbeats}, {"morph", Op::kmorph}, {"grains", Op::kgrains}, {"squash", Op::ksquash}, {"duck", Op::kduck}, {"tone", Op::ktone}, {"shift", Op::kshift}};
                if (codes.contains(op))
                    n.code = codes.at(op);
                int count = n.args.size();
                string err = "E_ARITY " + op + " at " + to_string(n.begin);
                check(arity.count(op) &&
                          (op == "mix"     ? count >= 2 && count <= 16
                           : op == "clock"    ? count == 2
                           : op == "counter"  ? count >= 1 && count <= 3
                           : op == "sequence" ? count >= 2 && count <= 33
                           : op == "shenv" ? count >= 4 && (count - 1) % 3 == 0
                           : n.code >= Op::khorn && n.code < Op::kwave ? count >= arity.at(op)
                                                                       : arity.at(op) == count),
                      err);
                check((i == root) == (op == "out" || op == "left" || op == "right" || op == "stereo" ||
                                       op == "pan"),
                      "E_TYPE routing");
                for (int k = 0; k < count; k++) {
                    auto &a = child(n, k);
                    if ((op == "sample" || op == "grains") && !k) {
                        check(a.op == "field", "E_TYPE " + op + " needs the name of a sound first");
                        continue;
                    }
                    if (op == "geo" || (op == "anchor" && k == 2) || (op == "meter" && k == 1) ||
                        (op == "clock" && k == 1)) {
                        string fields = op == "geo"
                                            ? " a w h p o n ix iy d depth span forward lateral v "
                                        : op == "clock"  ? " bpm hz ms seconds "
                                        : op == "anchor" ? " a w h p o n "
                                                         : " mono left right rms peak ";
                        check(a.op == "field" && fields.find(" " + a.text + " ") != string::npos,
                              "E_TYPE field");
                    } else {
                        check(a.op != "field", "E_TYPE field");
                        if (op == "tap" || op == "feed" || op == "reg" || op == "anchor" ||
                            op == "meter") {
                            Id x = integer(a.text);
                            if (op == "tap" || op == "feed") {
                                check(ids.count(x) && ids.at(x) != root, "E_TYPE reference");
                                n.ref = ids.at(x);
                            } else if (op == "reg")
                                check(x < 256);
                            else if (op == "anchor")
                                check(x < 512);
                        }
                    }
                }
                if (op == "delay" || op == "comb") {
                    auto &a = child(n, count - 1);
                    check(a.op.empty() && a.value > 0 && a.value <= 10, "E_RANGE delay");
                    memory += (ceil(a.value * fs) + 2) * sizeof(float);
                }
                memory += (wanillaState(n.code) + plainState(n.code, fs)) * sizeof(float);
            }
            check(nodes[0].text.empty(), "E_TYPE root");
            set<int> done;
            while (order.size() < ids.size()) {
                bool found = false;
                for (auto [id, i] : ids)
                    if (!done.count(i)) {
                        auto &n = nodes[i];
                        bool ok = n.op != "tap" || done.count(n.ref);
                        for (int j : n.args)
                            if (nodes[j].id && !done.count(j))
                                ok = false;
                        if (ok) {
                            done.insert(i);
                            order.push_back(i);
                            found = true;
                            break;
                        }
                    }
                if (!found) {
                    string path = "E_CYCLE";
                    for (auto [id, i] : ids)
                        if (!done.count(i))
                            path += " @" + to_string(id);
                    throw runtime_error(path);
                }
            }
            for (auto &n : nodes)
                n.control = n.op.empty();
            for (int i : order) {
                auto &n = nodes[i];
                n.control = n.code == Op::kshenv || n.code == Op::kclock || n.code == Op::kcounter ||
                            (n.code == Op::ktap && nodes[n.ref].control) ||
                            (n.code == Op::ksequence &&
                             all_of(n.args.begin() + 1, n.args.end(),
                                    [&](int j) { return nodes[j].control; }));
            }
            // Retain the tree and call identities. Only remove pure work from
            // the evaluation pass. Feed history still advances once per sample.
            for (int i : order) {
                auto &n = nodes[i];
                if (n.op != "add" && n.op != "sub" && n.op != "mul" && n.op != "div" && n.op != "mix")
                    continue;
                if (!all_of(n.args.begin(), n.args.end(),
                            [&](int j) { return nodes[j].op.empty() || nodes[j].folded; }))
                    continue;
                n.folded = fold(n);
            }
            memory +=
                sizeof(Graph) + source.capacity() + order.capacity() * sizeof(int) + ids.size() * 64;
            for (const auto &n : nodes)
                memory += n.op.capacity() + n.text.capacity() + n.args.capacity() * sizeof(int);
            pos = source.size();
        } catch (const exception &error) {
            size_t offset = min(source.size(), pos);
            auto line = 1 + count(source.begin(), source.begin() + offset, '\n');
            size_t last = offset ? source.rfind('\n', offset - 1) : string::npos;
            auto column = last == string::npos ? offset + 1 : offset - last;
            throw runtime_error(string(error.what()) + " at byte " + to_string(offset) + ", line " +
                                to_string(line) + ", column " + to_string(column) + " near " +
                                source.substr(offset, 36));
        }
    }
    bool fold(Node &n) {
        float a = child(n, 0).value, b = child(n, 1).value;
        if (n.op == "div" && abs(b) < 1e-12)
            return false;
        float v = 0;
        if (n.op == "mix") {
            for (int k : n.args)
                v += nodes[k].value;
        } else
            v = n.op == "add" ? a + b : n.op == "sub" ? a - b : n.op == "mul" ? a * b : a / b;
        if (!isfinite(v))
            return false;
        n.value = fpclassify(v) == FP_SUBNORMAL ? 0 : v;
        return true;
    }
    // Changes a number in a sounding graph. The source text keeps the authored value.
    void tune(int leaf, float v) {
        nodes.at(leaf).value = v;
        for (int i : order)
            if (nodes[i].folded)
                fold(nodes[i]);
    }
    void prepare(int fs, Id seed, Id fish, Id ins) {
        for (auto &n : nodes) {
            n.rng = seed ^ (fish * 0x9e3779b9u) ^ ins ^ n.id;
            if (!n.rng)
                n.rng = 1;
            if (n.op == "delay" || n.op == "comb")
                n.line.resize(size_t(ceil(nodes[n.args.back()].value * fs)) + 2);
            else if (auto size = wanillaState(n.code) + plainState(n.code, fs))
                n.line.resize(size);
        }
    }
    // Mono adaptation of SHLsp_extended a0f0c62, Source/AudioPreviewEngine.cpp.
    // See docs/licenses/SHLsp_extended-MIT.txt. Shoal owns routing and sample order.
    float extended(Node &n, int fs) {
        auto control = [&](int i) {
            auto &a = child(n, i);
            return a.value * (a.control ? 1.f : 64.f);
        };
        auto audio = [&](int i) {
            auto &a = child(n, i);
            return a.value * (a.control ? 1.f / 128 : 1.f);
        };
        if (n.code == Op::kshenv) {
            // A clock or counter retriggers on every new tick, a signal on its rising edge.
            auto &source = child(n, 0);
            bool ticks = source.control && !source.op.empty();
            float trigger = ticks ? floor(source.value) : audio(0);
            if (ticks ? !n.cursor || trigger != n.clock : trigger > 0 && n.clock <= 0) {
                n.cursor = 1;
                n.phase = 0;
                n.start = n.prev;
            }
            n.clock = trigger;
            if (!n.cursor || n.cursor + 2 >= int(n.args.size()))
                return n.prev;
            auto target = child(n, n.cursor).value;
            double frames = round(clamp(double(child(n, n.cursor + 1).value), 0., 60000.) * fs / 1000.);
            float u = frames ? float(min(n.phase / frames, 1.)) : 1;
            switch (int(clamp(child(n, n.cursor + 2).value, 0.f, 3.f))) {
            case 1:
                u = u * u * u;
                break;
            case 2:
                u = log1p(9.f * u) / log(10.f);
                break;
            case 3:
                u = 1;
                break;
            }
            float value = n.start + (target - n.start) * u;
            if (++n.phase > frames) {
                value = n.start = target;
                n.phase = 0;
                n.cursor += 3;
            }
            return value;
        }
        if (n.code == Op::kclock) {
            double rate = isfinite(child(n, 0).value) ? abs(child(n, 0).value) : 0;
            auto &unit = child(n, 1).text;
            rate = unit == "hz"        ? rate
                   : unit == "bpm"     ? rate / 60
                   : !rate             ? 0
                   : unit == "seconds" ? 1 / rate
                                       : 1000 / rate;
            // The first sample is tick zero.
            if (n.cursor)
                n.phase += clamp(rate, 0., double(fs)) / fs;
            n.cursor = 1;
            double ticks = floor(n.phase + 1e-12);
            n.phase -= ticks;
            n.start += float(ticks);
            // Stay inside exact float integers. The wrap suits any length up to 16 steps.
            if (n.start >= 11531520)
                n.start -= 11531520;
            return n.start;
        }
        auto index = [&](int i) {
            float x = control(i);
            return isfinite(x) ? int64_t(clamp(floor(double(x)), -1e15, 1e15)) : int64_t(0);
        };
        auto positive = [](int64_t a, int64_t b) { return (a % b + b) % b; };
        int args = int(n.args.size());
        if (n.code == Op::kcounter) {
            int64_t length = args > 1 ? max<int64_t>(1, abs(index(1))) : 16;
            return float(positive(index(0), length) + (args > 2 ? index(2) : 0));
        }
        if (n.code == Op::ksequence) {
            int now = 1 + int(positive(index(0), args - 1));
            float length = max(1.f, round(fs * .02f));
            if (!n.cursor)
                n.cursor = now;
            else if (now != n.cursor) {
                n.clock = float(n.cursor);
                n.cursor = now;
                n.start = length;
            }
            if (n.control)
                return child(n, n.cursor).value;
            int before = int(n.clock);
            if (n.start && child(n, before).control && child(n, n.cursor).control)
                n.start = 0;
            if (!n.start)
                return audio(n.cursor);
            // Signals crossfade for 20 ms at equal power.
            float u = 1 - n.start / length, quarter = .5f * numbers::pi_v<float>;
            n.start--;
            return audio(before) * cos(quarter * u) + audio(n.cursor) * sin(quarter * u);
        }
        int k = 4;
        float v = 0;
        // One-pole follower shared by the filters, with the source's rate curve.
        auto follow = [&](float cutoff) {
            n.clock += (1 - exp(-2 * numbers::pi_v<float> * cutoff / float(fs))) * (audio(0) - n.clock);
            return n.clock;
        };
        auto triangle = [&](float hz) {
            n.phase += double(hz) / fs;
            n.phase -= floor(n.phase);
            return 1 - 4 * abs(float(n.phase) - .5f);
        };
        if (n.code == Op::kxmul) {
            v = audio(0);
            k = 1;
        } else if (n.code == Op::kxmodo) {
            v = audio(0) * child(n, 1).value;
            k = 2;
        } else if (n.code == Op::kxhorn || n.code == Op::kxsaw || n.code == Op::kxmount) {
            float nume = abs(control(0)) + .01f, deno = abs(control(1)) + .01f;
            v = triangle(clamp((n.code == Op::kxmount ? .5f : 440.f) * nume / deno, .02f, 12000.f));
            if (n.code == Op::kxsaw)
                v = 2 * float(n.phase) - 1;
            if (n.code != Op::kxmount)
                v *= clamp(deno / 64, .05f, 2.f);
            k = 2;
        } else if (n.code == Op::kxswoop) {
            v = triangle(clamp(.35f * (abs(control(0)) + 1) / (abs(control(1)) + 1), .01f, 30.f));
            k = 2;
        } else if (n.code == Op::kxsquare) {
            v = audio(0) >= audio(1) ? 1 : -1;
            k = 2;
        } else if (n.code == Op::kxsmoke) {
            n.rng ^= n.rng << 13;
            n.rng ^= n.rng >> 17;
            n.rng ^= n.rng << 5;
            v = float(int32_t(n.rng)) / float(0x7fffffff);
            k = 0;
        } else if (n.code == Op::kxdust) {
            n.rng = n.rng * 1664525u + 1013904223u;
            v = float(n.rng & 0xffff) / 65535.f < clamp(abs(control(0)), 1.f, 1000.f) / float(fs);
            k = 1;
        } else if (n.code == Op::kxwave || n.code == Op::kxsalt) {
            // The source reads Q but does not use it, so two inputs are enough.
            float rate = clamp(abs(control(args > 2 ? 2 : 1)), 1.f, 127.f);
            v = follow(30 * pow(2.f, rate / 18));
            if (n.code == Op::kxsalt)
                v = audio(0) - v;
            k = 3;
        } else if (n.code == Op::kxleak) {
            v = audio(0) - follow(.25f + 20 * clamp(abs(control(1)), 1.f, 127.f) / 127);
            k = 2;
        } else if (n.code == Op::kxsauce) {
            if (++n.cursor >= max(1, int(min(abs(control(0)), 1e9f)))) {
                n.cursor = 0;
                n.clock = audio(1);
            }
            return n.clock;
        } else if (n.code == Op::kxsalsa) {
            return audio(0) > 0 ? audio(1) : 0;
        } else if (n.code == Op::kxtoggle || n.code == Op::kxpulse) {
            float trigger = audio(0);
            if (trigger > .2f && n.clock <= .2f)
                n.start = n.code == Op::kxpulse || !n.start ? 1 : -n.start;
            n.clock = trigger;
            if (n.code == Op::kxpulse)
                n.start *= .999f;
            v = n.start;
            k = 1;
        } else if (n.code == Op::khorse) {
            float up = abs(control(0)) + 1, down = abs(control(1)) + 1;
            float freq =
                clamp(110.f * (up + down) / (abs(control(2)) + 1 + abs(control(3)) + 1), .02f, 12000.f);
            float duty = clamp(up / (up + down), .05f, .95f);
            n.phase += double(freq) * keyRatio / fs;
            n.phase -= floor(n.phase);
            float ph = n.phase;
            v = ph < duty ? -1 + 2 * ph / duty : 1 - 2 * (ph - duty) / (1 - duty);
        } else if (n.code == Op::kpress) {
            float input = audio(0), target = abs(input);
            float time = clamp(abs(control(target > n.clock ? 1 : 2)), 1.f, 127.f);
            float limit = clamp(abs(control(3)) / 128, .01f, 1.f);
            n.clock += (1 - exp(-1.f / (.0005f * time * fs))) * (target - n.clock);
            v = input * (n.clock > limit ? limit / n.clock : 1);
        } else if (n.code == Op::kreflect) {
            float limit = max(.02f, abs(audio(1)));
            v = fmod(abs(audio(0)), 4 * limit);
            if (v > 2 * limit)
                v = 4 * limit - v;
            k = 2;
        } else {
            float trigger = audio(0);
            if (trigger > .2f && n.clock <= .2f)
                n.start = 1;
            n.clock = trigger;
            float hz = clamp(55.f * (abs(control(1)) + 1), 40.f, 5000.f);
            n.phase += double(hz) * keyRatio / fs;
            n.phase -= floor(n.phase);
            v = sin(2 * numbers::pi_v<float> * float(n.phase)) * n.start;
            n.start *= n.code == Op::kxstring ? .99985f : .9997f;
            k = n.code == Op::kxstring ? 4 : 3;
        }
        for (; k < int(n.args.size()); k += 2) {
            v *= audio(k);
            if (k + 1 < int(n.args.size()))
                v += audio(k + 1);
        }
        return v;
    }
    // Reverb lines at 44.1 kHz: six damped combs, then three all-pass stages.
    static constexpr array<int, 9> rooms{1116, 1188, 1277, 1356, 1422, 1491, 556, 441, 341};
    static int room(int k, int fs) { return max(2, int(rooms[k] * double(fs) / 44100)); }
    // A sawtooth at phase t, rounded over one sample each side of its jump.
    static double smooth(double t, double dt) {
        float v = 2 * t - 1;
        if (dt > 0 && t < dt)
            v -= (2 - t / dt) * t / dt - 1;
        else if (dt > 0 && t > 1 - dt)
            v -= ((t - 1) / dt + 2) * (t - 1) / dt + 1;
        return v;
    }
    // State for the plain filters and effects. Filters keep two values, reverb six and its lines.
    static size_t plainState(Op o, int fs) {
        if (o == Op::klow || o == Op::khigh || o == Op::kband)
            return 2;
        if (o == Op::kchorus)
            return size_t(.04 * fs) + 2;
        if (o == Op::ksuper)
            return 7; // One phase for each tone.
        if (o == Op::kpluck)
            return size_t(fs / 20) + 4; // Down to 20 Hz.
        if (o == Op::kchime)
            return 8; // Four phases, four levels.
        if (o == Op::kdeep)
            return 4;
        if (o == Op::kvowel)
            return 6;
        if (o == Op::kphaser)
            return 5; // Four stages and what is fed back.
        if (o == Op::ksnare || o == Op::kdrift || o == Op::ktone)
            return 2;
        if (o == Op::khat)
            return 8; // Six phases and a filter.
        if (o == Op::kgrains)
            return 8; // Where each grain starts, and its speed.
        if (o == Op::kshift)
            return size_t(.06 * fs) + 4;
        if (o == Op::kecho)
            return 2 * size_t(fs) + 4; // Two seconds.
        if (o != Op::kreverb)
            return 0;
        size_t total = 6;
        for (int k = 0; k < 9; k++)
            total += room(k, fs);
        return total;
    }
    // Per-node replacement for the shared hardware slots of the larger operators.
    static size_t wanillaState(Op o) {
        switch (o) {
        case Op::kstring:
        case Op::kshcomb:
            return 2048;
        case Op::kshzither:
            return 4 * 256 + 8; // Four strings, then four positions and four lengths.
        case Op::kfog:
        case Op::khaze:
        case Op::kswamp:
            return 4 * 8; // Four grains of four controls and four state values.
        case Op::kwater:
            return 4 * 4; // Four resonators of q, rate, band and low.
        default:
            return 0;
        }
    }
    // Signed Wanilla port (shbobo 652fa52), see docs/Synthesis.md and docs/licenses.
    // State lives in the node's phase, cursor and clock, which migrate with its ID.
    float wanilla(Node &n) {
        auto sat = [](int v) { return clamp(v, -32768, 32767); };
        int count = int(n.args.size());
        auto arg = [&](int k) {
            if (k >= count)
                return 0;
            auto &a = child(n, k);
            // Literals, envelopes and sequenced controls are signed bytes, nested signals are normalised Q15.
            if (a.control)
                return int(clamp(a.value, -128.f, 127.f)) * 256;
            return sat(int(clamp(a.value, -1.f, 1.f) * 32768));
        };
        // ARM MUL keeps the low word before the arithmetic shift.
        auto mul = [](int a, int b) { return int32_t(uint32_t(a) * uint32_t(b)) >> 15; };
        auto noise = [&] { return n.rng = uint16_t(uint32_t(n.rng) * 25173u + 13849u); };
        // Oscillator and pyramid steps shared by the standalone and grain operators.
        auto triangle = [](int v, int &up, int step, int limit) {
            v += up ? step : -step;
            if (v > limit) {
                up = 0;
                v = 2 * limit - v;
            }
            if (v < -limit) {
                up = 1;
                v = -2 * limit - v;
            }
            return int(int16_t(v));
        };
        auto pyramid = [](int v, int &stage, int step, int limit) {
            if (stage == 2)
                v -= step;
            if (stage & 1)
                v += step;
            if (stage == 3 && v > 0)
                v = stage = 0;
            if (v > limit) {
                v = limit;
                stage = 2;
            } else if (v + limit <= 0) {
                stage = 3;
                v = -2 * limit - v;
            }
            return int(int16_t(v));
        };
        int a = arg(0), b = abs(arg(1)), v = int(n.phase), base = 2;
        bool edge = a > 0 && !n.clock;
        n.clock = a > 0;
        switch (n.code) {
        case Op::khorn:
        case Op::ksaw: {
            int step = abs(a) >> 4;
            if (n.code == Op::khorn) {
                v = triangle(v, n.cursor, int(round(step * hornRatio)), b);
            } else {
                v += step;
                if (v > b)
                    v -= 2 * b;
            }
            n.phase = int16_t(v);
            break;
        }
        case Op::kshwave:
        case Op::ksalt: {
            base = 3;
            int rate = abs(arg(2));
            int high = a - v - sat(mul(n.cursor, b));
            n.cursor = sat(n.cursor + mul(high, rate));
            n.phase = sat(v + mul(n.cursor, rate));
            v = n.code == Op::ksalt ? high : int(n.phase);
            break;
        }
        case Op::kshslew: {
            base = 3;
            int up = b >> 8, down = abs(arg(2)) >> 8;
            if (a - v > up)
                v += up;
            if (v - a > down)
                v -= down;
            n.phase = v;
            break;
        }
        case Op::kshpulse:
            v = min(b, clamp((edge ? 32768 : v) - 4, 0, 32767));
            n.phase = v;
            break;
        case Op::kgear:
            if (edge)
                v += 256;
            if (v >= b)
                v = -b;
            n.phase = int8_t(v >> 8) * 256;
            break;
        case Op::kswoop: {
            base = 3;
            if (edge)
                n.cursor |= 1;
            n.phase = v = pyramid(v, n.cursor, b >> 8, abs(arg(2)));
            break;
        }
        case Op::ktoggle:
            base = 1;
            if (edge)
                n.phase = !n.phase;
            v = n.phase ? 32768 : 0;
            break;
        case Op::ktogo: {
            // Steps run up on the first trigger and down on the second, wrapping both ways.
            bool down = arg(1) > 0;
            int steps = count - 2;
            n.cursor += edge;
            n.cursor -= down && !n.start;
            n.start = down;
            n.cursor = n.cursor < 0 ? steps - 1 : n.cursor >= steps ? 0 : n.cursor;
            return arg(2 + n.cursor) / 32768.f;
        }
        case Op::kladder:
            return arg(1 + (abs(a) >> 10) % (count - 1)) / 32768.f;
        case Op::kmount: {
            // A horn with 16 extra fractional bits, held exactly in the double phase.
            int64_t w = int64_t(n.phase), limit = int64_t(min(b, 32767)) << 16;
            w += n.cursor ? abs(a) : -abs(a);
            if (w > limit) {
                n.cursor = 0;
                w = 2 * limit - w;
            }
            if (w < -limit) {
                n.cursor = 1;
                w = -2 * limit - w;
            }
            w = clamp<int64_t>(w, INT32_MIN, INT32_MAX);
            n.phase = double(w);
            v = int(w >> 16);
            break;
        }
        case Op::kwheel: {
            uint32_t w = uint32_t(int32_t(n.phase)) + uint32_t(max(a, 0)) - uint32_t(max(arg(1), 0));
            n.phase = int32_t(w);
            v = int32_t(w) >> 16;
            break;
        }
        case Op::ksmoke:
            base = 0;
            v = int16_t(noise());
            break;
        case Op::kshdust: {
            base = 1;
            v += abs(a) >> 8;
            // The threshold moves only after the ramp reaches it.
            auto held = n.rng;
            int threshold = noise() & 0x7fff;
            if (v > threshold)
                v = ~threshold;
            else
                n.rng = held;
            n.phase = v = int16_t(v);
            break;
        }
        case Op::kfog:
        case Op::khaze:
        case Op::kswamp: {
            base = 5;
            v = 0;
            if (n.line.empty())
                break;
            if (edge) {
                n.cursor = (n.cursor + 1) & 3;
                float *g = &n.line[n.cursor * 8];
                for (int k = 0; k < 4; k++)
                    g[k] = arg(k + 1);
                g[5] = int(g[5]) | 1;
            }
            for (int k = 0; k < 4; k++) {
                float *g = &n.line[k * 8];
                int limit = abs(int(g[1])), stage = int(g[5]), up = int(g[7]);
                // An unused slot stays idle instead of swallowing its first trigger.
                if (!limit) {
                    g[4] = g[5] = 0;
                    continue;
                }
                int swoop = pyramid(int(g[4]), stage, abs(int(g[0])) >> 8, limit);
                int step = abs(int(g[2])) >> 4, tone = int(g[6]);
                if (n.code == Op::khaze) {
                    int deno = abs(int(g[3]));
                    tone += step;
                    if (tone > deno)
                        tone -= 2 * deno;
                    tone = int16_t(tone);
                } else
                    tone = triangle(tone, up, step,
                                    abs(int(g[3]) + (n.code == Op::kswamp ? swoop : 0)));
                g[4] = swoop;
                g[5] = stage;
                g[6] = tone;
                g[7] = up;
                v += mul(tone, swoop);
            }
            v = sat(v);
            break;
        }
        case Op::kstring:
        case Op::kshcomb: {
            base = 4;
            if (n.line.empty())
                return 0;
            auto &line = n.line;
            v = int(line[n.cursor]);
            if (n.code == Op::kstring) {
                n.phase = mul(edge ? 0x7f00 : int(n.phase), 0x7e00);
                v += mul(int(n.phase), int16_t(noise()));
            } else
                v += a;
            n.cursor = clamp(n.cursor + (arg(1) >> 8), 0, 2047);
            if (n.cursor >= abs(arg(2)) >> 5)
                n.cursor = 0;
            int back = int(line[n.cursor]);
            v = sat((v + (count > 3 ? mul(back, arg(3)) : back)) >> 1);
            line[n.cursor] = v;
            break;
        }
        case Op::kshzither: {
            if (n.line.empty())
                return 0;
            float *place = &n.line[1024], *size = place + 4;
            if (edge) {
                n.cursor = (n.cursor + 1) & 3;
                size[n.cursor] = b >> 8;
            }
            n.phase = mul(edge ? 0x7f00 : int(n.phase), 0x7e00);
            // The pluck enters the newest string. The other three keep ringing.
            int pluck = mul(int(n.phase), int16_t(noise()));
            v = 0;
            for (int k = 0; k < 4; k++) {
                int j = (n.cursor + k) & 3;
                float *line = &n.line[j * 256];
                int here = int(line[int(place[j])]), next = int(place[j]) + 1;
                if (next >= int(size[j]))
                    next = 0;
                place[j] = next;
                int w = sat(((mul(int(line[next]), 0x7f00) + here) >> 1) + (k ? 0 : pluck));
                line[next] = w;
                v += w;
            }
            break;
        }
        case Op::kwater: {
            base = 3;
            if (n.line.empty())
                return 0;
            v = 0;
            if (edge) {
                n.cursor = (n.cursor + 1) & 3;
                n.line[n.cursor * 4] = arg(1);
                n.line[n.cursor * 4 + 1] = arg(2);
                v = 32768;
            }
            int drop = v;
            v = 0;
            for (int k = 0; k < 4; k++) {
                float *g = &n.line[((n.cursor + k) & 3) * 4];
                int rate = abs(int(g[1])), band = int(g[2]), low = int(g[3]);
                int high = (k ? 0 : drop) - low - sat(mul(band, abs(int(g[0]))));
                band = sat(band + mul(high, rate));
                low = sat(low + mul(band, rate));
                g[2] = band;
                g[3] = low;
                v += low;
            }
            break;
        }
        case Op::ksauce:
            if (++n.cursor > abs(a) >> 8) {
                n.cursor = 0;
                n.phase = v = arg(1);
            }
            break;
        case Op::ksalsa:
            if (edge)
                n.phase = v = arg(1);
            break;
        case Op::kfourses: {
            base = 4;
            int high = arg(2), low = arg(3);
            v += n.cursor ? abs(a) >> 4 : -(b >> 4);
            if (v > high) {
                n.cursor = 0;
                v = high;
            }
            if (v < low) {
                n.cursor = 1;
                v = low;
            }
            n.phase = v = int16_t(v);
            break;
        }
        case Op::kshpress: {
            base = 4;
            int64_t w = int64_t(n.phase);
            w += abs(a) > (w >> 16) ? int64_t(b) << 4 : -int64_t(abs(arg(2)));
            w = clamp<int64_t>(w, 0, INT32_MAX);
            n.phase = double(w);
            v = sat(mul(a, arg(3) - int(w >> 16)));
            break;
        }
        case Op::kshleak: {
            int64_t rate = b >> 8, w = int64_t(n.phase);
            w = a * rate + ((w * ((int64_t(1) << 31) - (rate << 16))) >> 32);
            n.phase = double(w * 2);
            v = sat(a - sat(int(w >> 15)));
            break;
        }
        case Op::kshreflect: {
            // Quotient bit one picks the direction, including the original's jump at the limit.
            int q = b ? a / b : 0, w = (q < 0 ? q - 1 : q + 1) * b;
            v = !q ? a : q & 2 ? w - a : a - w;
            break;
        }
        case Op::kreturn:
            v = b ? a % b : a;
            break;
        case Op::kand:
            v = a & arg(1);
            break;
        case Op::kxor:
            v = a ^ arg(1);
            break;
        case Op::ksquare:
            v = a > arg(1) ? 32768 : 0;
            break;
        case Op::kmodo:
            v = a * (arg(1) >> 8);
            break;
        case Op::kworm:
            base = 1;
            v = max(v, sat(abs(a)));
            v -= v > 0;
            n.phase = v;
            break;
        case Op::kscale: {
            // The original pitch table: 64 steps, 17 to the octave.
            static constexpr array<uint16_t, 64> steps{
                4444,  4628,  4821,  5022,  5231,  5448,  5675,  5911,  6157,  6414,  6681,
                6959,  7248,  7550,  7864,  8192,  8532,  8888,  9257,  9643,  10044, 10462,
                10897, 11351, 11823, 12315, 12828, 13362, 13918, 14497, 15100, 15729, 16384,
                17065, 17776, 18515, 19286, 20088, 20925, 21795, 22702, 23647, 24631, 25656,
                26724, 27836, 28995, 30201, 31458, 32768, 34131, 35552, 37031, 38572, 40177,
                41850, 43591, 45405, 47295, 49263, 51313, 53449, 55673, 57990};
            base = 1;
            v = steps[(a >> 10) + 32] >> 1;
            break;
        }
        default:
            break;
        }
        for (int j = base; j < count; j++)
            v = ((j - base) & 1) ? v + arg(j) : mul(v, arg(j));
        return sat(v) / 32768.f;
    }
    template <class F, class Meter> Stereo process(int fs, Project &p, F &f, Meter meter) {
        Stereo out;
        sent = 0;
        for (int i : order) {
            auto &n = nodes[i];
            if (n.folded)
                continue;
            const Op o = n.code;
            auto get = [&](int k) { return k < int(n.args.size()) ? child(n, k).value : 0.f; };
            float x = get(0), y = get(1), z = get(2), v = 0;
            if (i == root) {
                out = {o == Op::kright ? 0 : x, o == Op::kleft ? 0 : o == Op::kstereo ? y : x};
                if (o == Op::kpan) {
                    // Centre plays both sides in full, as (out) does.
                    float at = clamp(y, -1.f, 1.f);
                    out = {x * min(1.f, 1 - at), x * min(1.f, 1 + at)};
                }
                continue;
            }
            if (o == Op::kgate)
                v = f.gate;
            else if (o == Op::ktrig)
                v = f.trig;
            else if (o == Op::kgeo)
                v = f.geo[child(n, 0).text];
            else if (o == Op::kanchor) {
                int j = p.at(int(x), int(y), false);
                if (j >= 0 && p.label[j] >= 0)
                    v = p.bodies[p.label[j]].geo.at(child(n, 2).text);
            } else if (o == Op::kmeter)
                v = meter(integer(child(n, 0).text), child(n, 1).text).real();
            else if (o == Op::kreg)
                v = f.reg[int(x)].real();
            else if (o == Op::ktap)
                v = nodes[n.ref].value;
            else if (o == Op::kfeed)
                v = nodes[n.ref].prev;
            else if (o == Op::kadd)
                v = x + y;
            else if (o == Op::ksub)
                v = x - y;
            else if (o == Op::kmul)
                v = x * y;
            else if (o == Op::kdiv) {
                if (abs(y) < 1e-12)
                    zeros++;
                else
                    v = x / y;
            } else if (o == Op::kmix) {
                for (int j : n.args)
                    v += nodes[j].value;
            } else if (o >= Op::khorse && o < Op::kwave) {
                v = extended(n, fs);
            } else if (o >= Op::khorn && o < Op::kwave) {
                v = wanilla(n);
            } else if (o == Op::kwave || o == Op::kpulse) {
                v = o == Op::kwave                 ? sin(2 * numbers::pi * n.phase)
                    : n.phase < clamp(y, 0.f, 1.f) ? 1
                                                   : -1;
                n.phase += clamp(double(x) / fs, -.49, .49);
                n.phase -= floor(n.phase);
            } else if (o == Op::knoise)
                v = randomWord(n.rng) / 2147483648. - 1;
            else if (o == Op::kdust)
                v = randomWord(n.rng) / 4294967296. < clamp(x / fs, 0.f, 1.f);
            else if (o == Op::kwalk || o == Op::khold) {
                float clock = o == Op::kwalk ? x : y;
                v = n.prev;
                if (clock > 0 && n.clock <= 0)
                    v = o == Op::khold
                            ? x
                            : clamp(n.prev + abs(y) * (randomWord(n.rng) / 2147483648. - 1), -1., 1.);
                n.clock = clock;
            } else if (o == Op::kclip)
                v = clamp(x, -abs(y), abs(y));
            else if (o == Op::kfold) {
                double l = abs(y);
                if (l) {
                    double m = fmod(x + l, 4 * l);
                    v = l - abs((m < 0 ? m + 4 * l : m) - 2 * l);
                }
            } else if (o == Op::kleak)
                v = x + clamp(y, -.99999f, .99999f) * n.prev;
            else if (o == Op::kslew || o == Op::kenv) {
                if (o == Op::kenv)
                    x = x > 0;
                float t = clamp(x > n.prev ? y : z, 0.f, 60.f);
                v = t ? n.prev + clamp(x - n.prev, -1.f / fs / t, 1.f / fs / t) : x;
            } else if (o == Op::kres) {
                float r = clamp(z, 0.f, .9999f);
                v = (1 - r) * x + 2 * r * cos(2 * numbers::pi * y / fs) * n.prev - r * r * n.older;
            } else if (o == Op::ksawtooth || o == Op::ktri || o == Op::kfm) {
                double dt = clamp(abs(double(x)) / fs, 0., .49), t = n.phase;
                if (o == Op::ksawtooth) {
                    v = smooth(t, dt);
                } else if (o == Op::ktri) {
                    double q = t + .25;
                    v = 1 - 4 * abs(q - floor(q) - .5);
                } else {
                    v = sin(2 * numbers::pi * t + z * sin(2 * numbers::pi * n.start));
                    n.start += clamp(double(x) * y / fs, -.49, .49);
                    n.start -= floor(n.start);
                }
                n.phase += dt;
                n.phase -= floor(n.phase);
            } else if (o == Op::klow || o == Op::khigh || o == Op::kband) {
                // State-variable filter, steady while its frequency is moved.
                float g = tan(numbers::pi * clamp(abs(y), 10.f, .45f * fs) / fs),
                      k = 1.41421356f * (1 - clamp(z, 0.f, .97f)), &s1 = n.line[0], &s2 = n.line[1];
                float high = (x - (g + k) * s1 - s2) / (1 + g * (g + k)), band = g * high + s1,
                      low = g * band + s2;
                s1 = g * high + band;
                s2 = g * band + low;
                v = o == Op::klow ? low : o == Op::khigh ? high : band * k;
            } else if (o == Op::kadsr) {
                // Rise, fall to a held level, and fade once the note lets go.
                bool on = x > 0;
                auto rate = [&](float seconds) { return 1 / max(1.f, clamp(seconds, 0.f, 60.f) * fs); };
                float hold = clamp(get(3), 0.f, 1.f);
                if (on && n.clock <= 0)
                    n.cursor = 1;
                if (!on && n.clock > 0)
                    n.cursor = 0, n.start = n.prev;
                n.clock = x;
                v = n.prev;
                if (n.cursor == 1) {
                    v += rate(y);
                    if (v >= 1)
                        v = 1, n.cursor = 2;
                } else if (n.cursor == 2)
                    v = max(hold, v - (1 - hold) * rate(z));
                else
                    v = max(0.f, v - n.start * rate(get(4)));
            } else if (o == Op::kdrive)
                v = tanh(x * max(0.f, y));
            else if (o == Op::knote) {
                if (!n.cursor || x != n.clock)
                    n.start = 440 * pow(2., (clamp(x, -60.f, 180.f) - 69) / 12), n.clock = x, n.cursor = 1;
                v = n.start;
            } else if (o == Op::kchorus) {
                int len = n.line.size();
                float d = (.012f + .008f * clamp(z, 0.f, 1.f) * float(sin(2 * numbers::pi * n.phase))) * fs;
                int j = (n.cursor + len - int(d)) % len;
                v = .6f * (x + lerp(n.line[j], n.line[(j + len - 1) % len], d - int(d)));
                n.line[n.cursor] = x;
                n.cursor = (n.cursor + 1) % len;
                n.phase += clamp(double(y) / fs, 0., .49);
                n.phase -= floor(n.phase);
            } else if (o == Op::kreverb) {
                float keep = .7f + .28f * clamp(y, 0.f, 1.f), wet = 0, part = clamp(z, 0.f, 1.f);
                float *at = n.line.data() + 6;
                for (int c = 0; c < 9; c++) {
                    int len = room(c, fs);
                    float &slot = at[n.cursor % len], was = slot;
                    if (c < 6) {
                        float &dull = n.line[c];
                        dull = was * .7f + dull * .3f;
                        slot = x * .03f + dull * keep;
                        wet += was;
                    } else {
                        slot = wet + was * .5f;
                        wet = was - wet * .5f;
                    }
                    at += len;
                }
                n.cursor = (n.cursor + 1) % 1000000007;
                v = x * (1 - part) + wet * part;
            } else if (o == Op::ksample) {
                // Plays a sound kept in the project from each strike. A name that is not there is silent.
                auto it = p.sounds.find(child(n, 0).text);
                if (it != p.sounds.end() && it->second.data && !it->second.data->empty()) {
                    auto &d = *it->second.data;
                    double len = d.size(), speed = clamp(z, -64.f, 64.f);
                    if (y > 0 && n.clock <= 0) {
                        float from = clamp(get(3), 0.f, 1.f);
                        n.phase = speed < 0 && from <= 0 ? len - 1 : from * (len - 1); // Backwards starts from the end.
                        n.cursor = 1;
                    }
                    if (n.cursor) {
                        auto i = (long long)floor(n.phase);
                        float t = float(n.phase - i);
                        auto at = [&](long long k) { return k < 0 || k >= (long long)d.size() ? 0.f : d[size_t(k)]; };
                        float a = at(i - 1), b = at(i), c = at(i + 1), e = at(i + 2);
                        v = b + .5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - e + t * (3 * (b - c) + e - a)));
                        n.phase += speed * it->second.rate / fs;
                        if (n.phase < 0 || n.phase >= len)
                            n.cursor = 0;
                    }
                }
                n.clock = y;
            } else if (o == Op::kkick) {
                // A low tone that falls to its pitch. Punch is how far above it starts.
                if (x > 0 && n.clock <= 0)
                    n.start = 1, n.phase = 0, n.cursor = 1;
                n.clock = x;
                if (n.start > 1e-5f) {
                    double fallen = exp(-n.cursor++ / (.016 * fs));
                    v = tanh(1.4 * n.start * sin(2 * numbers::pi * n.phase)) / tanh(1.4);
                    n.phase += clamp(abs(double(y)) * (1 + 8 * clamp(get(3), 0.f, 1.f) * fallen) / fs, 0., .49);
                    n.phase -= floor(n.phase);
                    n.start *= exp(-6.9 / (clamp(z, .01f, 20.f) * fs));
                } else
                    n.start = 0;
            } else if (o == Op::ksnare) {
                // Two short tones for the skin, and brighter hiss for the wires.
                if (x > 0 && n.clock <= 0)
                    n.start = 1, n.phase = 0, n.cursor = 1;
                n.clock = x;
                float hiss = randomWord(n.rng) / 2147483648. - 1, &a = n.line[0], &b = n.line[1];
                float g = 1 - exp(-2 * numbers::pi * 1800 / fs);
                a += (hiss - a) * g;
                b += (hiss - a - b) * g;
                if (n.start > 1e-5f) {
                    double t = n.cursor++ / double(fs), ring = clamp(z, .01f, 20.f), turn = 2 * numbers::pi * abs(double(y)) * t,
                           bend = 2 * numbers::pi * abs(double(y)) * .012 * (1 - exp(-t / .012));
                    float snap = clamp(get(3), 0.f, 1.f),
                          skin = (.65 * sin(turn + bend) + .35 * sin(1.83 * (turn + bend))) * exp(-6.9 * t / (.7 * ring));
                    v = tanh(1.3 * ((1 - .75 * snap) * skin + .8 * snap * n.start * (hiss - a - b)));
                    n.start *= exp(-6.9 / (ring * fs));
                } else
                    n.start = 0;
            } else if (o == Op::khat) {
                // Six square tones that do not agree, with hiss, and everything low taken out.
                static constexpr array<double, 6> parts{2053, 3047, 3691, 5223, 7381, 8887};
                if (x > 0 && n.clock <= 0)
                    n.start = 1;
                n.clock = x;
                float metal = clamp(z, 0.f, 1.f), ring = 0;
                for (int k = 0; k < 6; k++) {
                    double t = n.line[k] + parts[k] / fs;
                    n.line[k] = t - floor(t);
                    ring += n.line[k] < .5f ? 1 : -1;
                }
                float in = lerp(float(randomWord(n.rng) / 2147483648. - 1), ring / 3, metal), g = 1 - exp(-2 * numbers::pi * 6500 / fs);
                n.line[6] += (in - n.line[6]) * g;
                float once = in - n.line[6];
                n.line[7] += (once - n.line[7]) * g;
                if (n.start > 1e-5f) {
                    v = tanh(1.6f * n.start * (once - n.line[7]));
                    n.start *= exp(-6.9 / (clamp(y, .005f, 20.f) * fs));
                } else
                    n.start = 0;
            } else if (o == Op::kfall) {
                // Up in a thousandth of a second, then an even fade that reaches a thousandth of its level on time.
                if (x > 0 && n.clock <= 0)
                    n.cursor = 1;
                n.clock = x;
                v = n.cursor ? n.prev + 1000.f / fs : n.prev * exp(-6.9 / (clamp(y, .001f, 60.f) * fs));
                if (v >= 1)
                    v = 1, n.cursor = 0;
                if (!n.cursor && v < 1e-5f)
                    v = 0;
            } else if (o == Op::kdrift) {
                // Eases from one random place to the next, that many times a second.
                float &from = n.line[0], &to = n.line[1];
                auto place = [&] { return float(randomWord(n.rng) / 2147483648. - 1); };
                if (!n.cursor)
                    from = place(), to = place(), n.cursor = 1;
                v = from + (to - from) * float(.5 - .5 * cos(numbers::pi * n.phase));
                n.phase += clamp(abs(double(x)) / fs, 0., .49);
                if (n.phase >= 1)
                    n.phase -= 1, from = to, to = place();
            } else if (o == Op::kbeats)
                v = x * 60 / p.bpm;
            else if (o == Op::kmorph) {
                // Pure, soft, buzzy, hollow, all in step so that moving between them is smooth.
                double dt = clamp(abs(double(x)) / fs, 0., .49), t = n.phase;
                float at = clamp(y, 0.f, 3.f);
                auto turned = [](double u) { return u - floor(u); };
                auto shape = [&](int k) -> float {
                    if (k == 0)
                        return sin(2 * numbers::pi * t);
                    if (k == 1)
                        return 1 - 4 * abs(turned(t + .25) - .5);
                    if (k == 2)
                        return -smooth(t, dt);
                    return smooth(turned(t + .5), dt) - smooth(t, dt);
                };
                int k = min(int(at), 2);
                v = lerp(shape(k), shape(k + 1), at - k);
                n.phase = turned(t + dt);
            } else if (o == Op::kgrains) {
                // Four overlapping pieces of a recording, each a quarter of a length after the last.
                auto it = p.sounds.find(child(n, 0).text);
                if (it != p.sounds.end() && it->second.data && !it->second.data->empty()) {
                    auto &d = *it->second.data;
                    double len = d.size(), step = double(it->second.rate) / fs, was = n.phase;
                    float size = clamp(get(3), .01f, 1.f);
                    if (size != n.start) { // Move each piece's beginning so that it carries on from where it is.
                        for (int k = 0; k < 4; k++) {
                            double u = was + k * .25;
                            n.line[k] += (u - floor(u)) * (n.start - size) * fs * step * n.line[4 + k];
                        }
                        n.start = size;
                    }
                    double next = was + 1 / (double(n.start) * fs);
                    for (int k = 0; k < 4; k++) {
                        double u = was + k * .25;
                        u -= floor(u);
                        float &from = n.line[k], &speed = n.line[4 + k];
                        if (u * n.start * fs < 1) { // Begin here, a little to one side so that no two are alike.
                            double off = (randomWord(n.rng) / 2147483648. - 1) * .004 * it->second.rate;
                            speed = clamp(y, -16.f, 16.f);
                            from = floor(clamp(clamp(z, 0.f, 1.f) * (len - 1) + off, 0., len - 1));
                            n.cursor |= 1 << k;
                        }
                        if (!(n.cursor & 1 << k))
                            continue;
                        double at = from + u * n.start * fs * step * speed;
                        at -= floor(at / len) * len; // Past the end it carries on from the other end.
                        size_t i = min(size_t(at), d.size() - 1), j = i + 1 < d.size() ? i + 1 : 0;
                        v += lerp(d[i], d[j], float(at - i)) * float(.25 - .25 * cos(2 * numbers::pi * u));
                    }
                    n.phase = next - floor(next);
                }
            } else if (o == Op::ksquash) {
                // Holds loud moments down and brings the rest up. Full level stays at full level.
                float level = abs(x), limit = pow(10.f, -1.5f * clamp(y, 0.f, 1.f));
                n.start += (level - n.start) * (1 - exp(-1 / ((level > n.start ? .003f : .12f) * fs)));
                v = x * pow(limit / max(n.start, limit), .75f) * pow(limit, -.75f);
            } else if (o == Op::kduck) {
                // Makes way for another sound, and comes back.
                float key = min(1.f, abs(y)), back = clamp(get(3), .001f, 20.f);
                n.start += (key - n.start) * (1 - exp(-1 / ((key > n.start ? .002f : back / 4.6f) * fs)));
                v = x * (1 - clamp(z, 0.f, 1.f) * n.start);
            } else if (o == Op::ktone) {
                // Splits into low, middle and high at 250 and 3000 Hz, and sets each in decibels.
                auto gain = [&](float db) { return pow(10.f, clamp(db, -48.f, 24.f) / 20); };
                float &bass = n.line[0], &body = n.line[1];
                bass += (x - bass) * float(1 - exp(-2 * numbers::pi * 250 / fs));
                body += (x - body) * float(1 - exp(-2 * numbers::pi * 3000 / fs));
                v = bass * gain(y) + (body - bass) * gain(z) + (x - body) * gain(get(3));
            } else if (o == Op::kshift) {
                // Two moving copies, each heard while the other jumps back.
                int len = n.line.size(), wide = len - 3;
                n.line[n.cursor] = x;
                for (int k = 0; k < 2; k++) {
                    double u = n.phase + .5 * k;
                    u -= floor(u);
                    double d = 1 + u * (wide - 1);
                    int j = (n.cursor + len - int(d)) % len;
                    v += lerp(n.line[j], n.line[(j + len - 1) % len], float(d - int(d))) * float(.5 - .5 * cos(2 * numbers::pi * u));
                }
                n.cursor = (n.cursor + 1) % len;
                n.phase += (1 - pow(2., clamp(y, -36.f, 36.f) / 12)) / (wide - 1);
                n.phase -= floor(n.phase);
            } else if (o == Op::ksend) {
                v = x;
                sent += x * y;
            } else if (o == Op::kstrike)
                v = f.gate && !f.trig; // A gap of one sample, so notes that touch each strike.
            else if (o == Op::kglide) {
                float t = clamp(y, 0.f, 60.f);
                double step = t && n.cursor ? 1 - exp(-4.6 / (t * fs)) : 1; // 99% of the way in that time.
                v = x > 0 && n.start > 0 ? n.start * pow(x / n.start, step) : n.start + (x - n.start) * step;
                n.start = v;
                n.cursor = 1;
            } else if (o == Op::ksuper) {
                static constexpr array<double, 7> offsets{-1, -.57, -.18, 0, .18, .56, .97};
                if (!n.cursor)
                    for (auto &phase : n.line)
                        phase = randomWord(n.rng) / 4294967296.;
                n.cursor = 1;
                double sum = 0, wide = .03 * clamp(y, 0.f, 1.f);
                for (int k = 0; k < 7; k++) {
                    double dt = clamp(abs(double(x)) * (1 + wide * offsets[k]) / fs, 0., .49);
                    sum += smooth(n.line[k], dt);
                    double t = n.line[k] + dt;
                    n.line[k] = t - floor(t);
                    if (n.line[k] >= 1)
                        n.line[k] = 0;
                }
                v = sum * .25;
            } else if (o == Op::khollow) {
                double dt = clamp(abs(double(x)) / fs, 0., .49), w = clamp(y, .02f, .98f), t = n.phase, u = t + 1 - w;
                v = smooth(u - floor(u), dt) - smooth(t, dt) + 2 * w - 1;
                n.phase += dt;
                n.phase -= floor(n.phase);
            } else if (o == Op::ktear) {
                // A second sawtooth, restarted by the first. Eight small steps a sample keep it clean.
                double dt = clamp(abs(double(x)) / fs, 0., .49) / 8, r = clamp(y, 1.f, 32.f), sum = 0;
                for (int k = 0; k < 8; k++) {
                    n.phase += dt;
                    n.phase -= floor(n.phase);
                    double t = n.phase * r;
                    sum += 2 * (t - floor(t)) - 1;
                }
                v = sum / 8;
            } else if (o == Op::kpluck) {
                // A burst of noise goes round a loop as long as one cycle, losing a little each time.
                int len = n.line.size();
                float hz = clamp(abs(y), 20.f, fs / 4.f), b = .5f * (1 - clamp(get(3), 0.f, 1.f));
                double d = clamp(fs / double(hz) - b, 2., len - 2.);
                if (x > 0 && n.clock <= 0)
                    n.start = ceil(d);
                n.clock = x;
                int j = (n.cursor + len - int(d)) % len;
                v = lerp(n.line[j], n.line[(j + len - 1) % len], float(d - int(d)));
                float in = 0;
                if (n.start > 0) {
                    in = (randomWord(n.rng) / 2147483648. - 1) * .7;
                    n.start--;
                }
                double keep = pow(.001, 1 / (hz * double(clamp(z, .01f, 60.f))));
                n.line[n.cursor] = in + float(keep) * ((1 - b) * v + b * n.prev);
                n.cursor = (n.cursor + 1) % len;
            } else if (o == Op::kchime) {
                // Four tones struck together. Wood spreads them out and lets the high ones die first.
                static constexpr array<double, 4> wood{1, 3.99, 9.4, 16.2}, metal{1, 2.41, 4.53, 6.87},
                    level{.55, .22, .14, .09};
                float hard = clamp(get(3), 0.f, 1.f);
                if (x > 0 && n.clock <= 0)
                    n.cursor = 1 + fs / 500;
                n.clock = x;
                for (int k = 0; k < 4; k++) {
                    double part = abs(double(y)) * lerp(wood[k], metal[k], double(hard));
                    if (part >= .45 * fs)
                        continue;
                    float &phase = n.line[k], &a = n.line[4 + k];
                    double ring = clamp(z, .01f, 60.f) / (1 + k * lerp(4., .6, double(hard)));
                    a = n.cursor > 0 ? a + (1 - a) * min(1., 2000. / fs) : a * exp(-6.9 / (ring * fs));
                    v += level[k] * a * sin(2 * numbers::pi * phase);
                    double t = phase + part / fs;
                    phase = t - floor(t);
                }
                n.cursor = max(0, n.cursor - 1);
            } else if (o == Op::kdeep) {
                // Four stages in a row with the ring fed back through a soft limit.
                float g = tan(numbers::pi * clamp(abs(y), 10.f, .45f * fs) / fs), h = g / (1 + g),
                      k = 4.2f * clamp(z, 0.f, 1.f), later = 0;
                for (int q = 0; q < 4; q++)
                    later = later * h + n.line[q] / (1 + g);
                float u = tanh((x * (1 + .5f * k) - k * later) / (1 + k * h * h * h * h));
                for (int q = 0; q < 4; q++) {
                    float step = (u - n.line[q]) * h, out = step + n.line[q];
                    n.line[q] = out + step;
                    u = out;
                }
                v = u;
            } else if (o == Op::kvowel) {
                static constexpr float mouth[5][3]{
                    {730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}};
                static constexpr float level[5][3]{{1, .7f, .25f}, {1, .5f, .3f}, {1, .35f, .25f}, {1, .6f, .12f}, {1, .4f, .08f}};
                float at = clamp(y, 0.f, 4.f);
                int a = min(int(at), 3);
                for (int q = 0; q < 3; q++) {
                    float hz = lerp(mouth[a][q], mouth[a + 1][q], at - a), g = tan(numbers::pi * min(hz, .45f * fs) / fs),
                          k = .13f, &s1 = n.line[2 * q], &s2 = n.line[2 * q + 1];
                    float high = (x - (g + k) * s1 - s2) / (1 + g * (g + k)), band = g * high + s1, low = g * band + s2;
                    s1 = g * high + band;
                    s2 = g * band + low;
                    v += 2.5f * k * band * lerp(level[a][q], level[a + 1][q], at - a);
                }
            } else if (o == Op::kcrush) {
                float hz = clamp(abs(z), 1.f, float(fs));
                if (!n.cursor || n.phase >= 1) {
                    float steps = pow(2.f, clamp(y, 1.f, 16.f) - 1);
                    n.start = round(x * steps) / steps;
                    n.phase -= n.cursor ? 1 : 0;
                    n.cursor = 1;
                }
                n.phase += hz / fs;
                v = n.start;
            } else if (o == Op::kphaser) {
                double swing = .5 + .5 * sin(2 * numbers::pi * n.phase);
                float hz = 300 * pow(12., swing * clamp(z, 0.f, 1.f)), g = tan(numbers::pi * hz / fs),
                      a = (g - 1) / (g + 1), u = x + .5f * n.line[4];
                for (int q = 0; q < 4; q++) {
                    float out = a * u + n.line[q];
                    n.line[q] = u - a * out;
                    u = out;
                }
                n.line[4] = u;
                v = .5f * (x + u);
                n.phase += clamp(double(y) / fs, 0., .49);
                n.phase -= floor(n.phase);
            } else if (o == Op::kecho) {
                int len = n.line.size() - 2; // The last two hold the time in use and the darkened repeat.
                float want = clamp(y * fs, 1.f, len - 2.f), &d = n.line[len], &dull = n.line[len + 1];
                d = d ? d + (want - d) * min(1.f, 8.f / fs) : want;
                int j = (n.cursor + len - int(d)) % len;
                float late = lerp(n.line[j], n.line[(j + len - 1) % len], d - int(d));
                float dark = clamp(get(3), 0.f, 1.f), soft = 1 - exp(-2 * numbers::pi * 18000 * pow(.03, dark) / fs);
                dull += (late - dull) * soft;
                float again = dull * clamp(z, 0.f, .98f);
                n.line[n.cursor] = x + again;
                n.cursor = (n.cursor + 1) % len;
                v = x + again;
            } else if (o == Op::kdelay || o == Op::kcomb) {
                int len = n.line.size();
                float d = clamp(y * fs, 1.f, float(len - 2));
                int j = (n.cursor + len - int(d)) % len;
                v = lerp(n.line[j], n.line[(j + len - 1) % len], d - int(d));
                n.line[n.cursor] = x + (o == Op::kcomb ? clamp(z, -.999f, .999f) * v : 0);
                n.cursor = (n.cursor + 1) % len;
            }
            if (!isfinite(v)) {
                resets++;
                v = n.prev = n.older = n.clock = 0;
                fill(n.line.begin(), n.line.end(), 0);
            }
            n.value = fpclassify(v) == FP_SUBNORMAL ? 0 : v;
        }
        for (int i : order) {
            auto &n = nodes[i];
            n.older = n.prev;
            n.prev = n.value;
        }
        return out;
    }
};
// One room for the whole piece. Parts put sound in with (send), and it comes back on both sides.
struct Room {
    array<vector<float>, 2> line;
    array<array<float, 6>, 2> dull{};
    U cursor = 0;
    int fs = 0;
    bool wet = false;
    void prepare(int rate) {
        fs = rate;
        for (int side = 0; side < 2; side++) {
            size_t total = 0;
            for (int k = 0; k < 9; k++)
                total += length(k, side);
            line[side].assign(total, 0);
        }
    }
    int length(int k, int side) const { return max(2, int((Graph::rooms[k] + 23 * side) * double(fs) / 44100)); }
    Stereo process(float in, float size) {
        wet |= in != 0;
        if (!wet)
            return {};
        float keep = .7f + .28f * clamp(size, 0.f, 1.f);
        array<float, 2> out{};
        for (int side = 0; side < 2; side++) {
            float *at = line[side].data(), sum = 0;
            for (int c = 0; c < 9; c++) {
                int len = length(c, side);
                float &slot = at[cursor % len], was = slot;
                if (c < 6) {
                    float &d = dull[side][c];
                    d = was * .7f + d * .3f;
                    slot = in * .03f + d * keep;
                    sum += was;
                } else {
                    slot = sum + was * .5f;
                    sum = was - sum * .5f;
                }
                at += len;
            }
            out[side] = fpclassify(sum) == FP_SUBNORMAL || !isfinite(sum) ? 0 : sum;
        }
        cursor++;
        return {out[0], out[1]};
    }
};
} // namespace shoal
