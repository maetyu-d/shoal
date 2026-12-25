#pragma once
#include "dsp.hpp"
namespace shoal::nest {
struct Form {
    string group, op;
    vector<string> labels, defaults;
};
// Defaults are expression candidates only. The interpreter's compiler remains
// the authority on types, reference resolution, arity and resource limits.
inline const vector<Form> forms{
    {"Output", "out", {"Signal"}, {"0"}},
    {"Output", "left", {"Signal"}, {"0"}},
    {"Output", "right", {"Signal"}, {"0"}},
    {"Output", "stereo", {"Left", "Right"}, {"0", "0"}},
    {"Output", "pan", {"Signal", "Side"}, {"0", "0"}},
    {"Extended oscillators", "xsaw", {"Nume", "Deno", "Mul", "Add"}, {"32", "64", "127", "0"}},
    {"Extended oscillators", "xhorn", {"Nume", "Deno", "Mul", "Add"}, {"32", "64", "127", "0"}},
    {"Extended oscillators", "xsquare", {"Inn", "Oth", "Mul", "Add"}, {"0", "0", "64", "0"}},
    {"Extended oscillators", "xstring", {"Trig", "Pitch", "Reserved", "Reserved", "Mul", "Add"}, {"(gate)", "3", "1", "1", "127", "0"}},
    {"Extended oscillators", "xsmoke", {"Mul", "Add"}, {"127", "0"}},
    {"Extended oscillators", "xdust", {"Speed", "Mul", "Add"}, {"8", "127", "0"}},
    {"Extended oscillators", "xmount", {"Nume", "Deno", "Mul", "Add"}, {"64", "64", "127", "0"}},
    {"Extended oscillators", "xswoop", {"Nume", "Deno", "Mul", "Add"}, {"16", "16", "127", "0"}},
    {"Extended filters", "xwave", {"Inn", "Rate"}, {"0", "90"}},
    {"Extended filters", "xsalt", {"Inn", "Rate"}, {"0", "60"}},
    {"Extended filters", "xleak", {"Inn", "Amount", "Mul", "Add"}, {"0", "20", "127", "0"}},
    {"Extended clock and envelope", "clock", {"Tempo", "Unit"}, {"120", "bpm"}},
    {"Extended clock and envelope", "sequence", {"Clock"}, {"(clock 240 bpm)", "32", "38", "48", "43"}},
    {"Extended clock and envelope", "counter", {"Clock", "Length", "Offset"}, {"(clock 240 bpm)", "8", "0"}},
    {"Extended clock and envelope", "xpulse", {"Trig", "Mul", "Add"}, {"(gate)", "127", "0"}},
    {"Extended clock and envelope", "xtoggle", {"Trig", "Mul", "Add"}, {"(gate)", "127", "0"}},
    {"Extended clock and envelope", "xsauce", {"Per", "Inn"}, {"64", "0"}},
    {"Extended clock and envelope", "xsalsa", {"Gate", "Inn"}, {"(gate)", "0"}},
    {"Extended shaping", "xmul", {"Inn", "Mul", "Add"}, {"0", "127", "0"}},
    {"Extended shaping", "xmodo", {"Inn", "Mod", "Mul", "Add"}, {"0", "2", "127", "0"}},
    {"Extended oscillators", "horse", {"Up", "Down", "Up limit", "Down limit"}, {"80", "40", "64", "64"}},
    {"Extended shaping", "press", {"Signal", "Attack ctl", "Decay ctl", "Threshold"}, {"0", "10", "80", "40"}},
    {"Extended shaping", "reflect", {"Signal", "Threshold"}, {"0", "48"}},
    {"Extended oscillators", "zither", {"Trigger", "Pitch", "Reserved"}, {"(gate)", "7", "1"}},
    {"Extended clock and envelope",
     "shenv",
     {"Trigger", "Level", "Time ms", "Curve", "Level", "Time ms", "Curve", "Level", "Time ms", "Curve"},
     {"(gate)", "128", "20", "2", "64", "80", "0", "0", "400", "1"}},
    {"Shlisp", "horn", {"Nume", "Deno", "Mul", "Add"}, {"48", "96", "127", "0"}},
    {"Shlisp", "saw", {"Nume", "Deno", "Mul", "Add"}, {"48", "96", "127", "0"}},
    {"Shlisp", "swoop", {"Trig", "Nume", "Deno", "Mul", "Add"}, {"(gate)", "48", "96", "127", "0"}},
    {"Shlisp", "shwave", {"Inn", "Q", "Rate", "Mul", "Add"}, {"0", "72", "20", "127", "0"}},
    {"Shlisp", "salt", {"Inn", "Q", "Rate", "Mul", "Add"}, {"0", "72", "20", "127", "0"}},
    {"Shlisp", "shslew", {"Inn", "Upp", "Don", "Mul", "Add"}, {"0", "24", "12", "127", "0"}},
    {"Shlisp", "gear", {"Trig", "Deno", "Mul", "Add"}, {"(gate)", "96", "127", "0"}},
    {"Shlisp", "shpulse", {"Trig", "Deno", "Mul", "Add"}, {"(gate)", "96", "127", "0"}},
    {"Shlisp", "smoke", {"Mul", "Add"}, {"127", "0"}},
    {"Shlisp", "shdust", {"Speed", "Mul", "Add"}, {"2", "127", "0"}},
    {"Shlisp", "mount", {"Nume", "Deno", "Mul", "Add"}, {"22", "1", "127", "0"}},
    {"Shlisp", "fourses", {"Upnu", "Dnnu", "Upde", "Dnde", "Mul", "Add"}, {"48", "24", "96", "-96", "127", "0"}},
    {"Shlisp grains", "fog", {"Trig", "Swnu", "Swde", "Honu", "Hode", "Mul", "Add"}, {"(gate)", "8", "96", "40", "60", "127", "0"}},
    {"Shlisp grains", "haze", {"Trig", "Swnu", "Swde", "Sanu", "Sade", "Mul", "Add"}, {"(gate)", "8", "96", "20", "60", "127", "0"}},
    {"Shlisp grains", "swamp", {"Trig", "Swnu", "Swde", "Honu", "Hode", "Mul", "Add"}, {"(gate)", "8", "60", "40", "60", "127", "0"}},
    {"Shlisp strings", "string", {"Trig", "Nume", "Deno", "Fb", "Mul", "Add"}, {"(gate)", "1", "27", "126", "127", "0"}},
    {"Shlisp strings", "shcomb", {"Inn", "Nume", "Deno", "Fb", "Mul", "Add"}, {"0", "1", "27", "110", "127", "0"}},
    {"Shlisp strings", "shzither", {"Trig", "Deno", "Mul", "Add"}, {"(gate)", "96", "127", "0"}},
    {"Shlisp strings", "water", {"Trig", "Q", "Rate", "Mul", "Add"}, {"(gate)", "2", "16", "127", "0"}},
    {"Shlisp control", "toggle", {"Trig", "Mul", "Add"}, {"(gate)", "127", "0"}},
    {"Shlisp control", "togo", {"Uptrig", "Dntrig"}, {"(gate)", "0", "27", "24", "18", "20"}},
    {"Shlisp control", "ladder", {"Inn"}, {"0", "27", "24", "18", "20"}},
    {"Shlisp control", "wheel", {"Upp", "Don", "Mul", "Add"}, {"24", "0", "127", "0"}},
    {"Shlisp control", "sauce", {"Per", "Inn", "Mul", "Add"}, {"16", "0", "127", "0"}},
    {"Shlisp control", "salsa", {"Trig", "Inn", "Mul", "Add"}, {"(gate)", "0", "127", "0"}},
    {"Shlisp control", "worm", {"Inn", "Mul", "Add"}, {"0", "127", "0"}},
    {"Shlisp control", "scale", {"Inn", "Mul", "Add"}, {"0", "127", "0"}},
    {"Shlisp shape", "shpress", {"Inn", "Att", "Dec", "Thresh", "Mul", "Add"}, {"0", "64", "16", "127", "127", "0"}},
    {"Shlisp shape", "shleak", {"Inn", "Nume", "Mul", "Add"}, {"0", "4", "127", "0"}},
    {"Shlisp shape", "shreflect", {"Inn", "Oth", "Mul", "Add"}, {"0", "48", "127", "0"}},
    {"Shlisp shape", "return", {"Inn", "Oth", "Mul", "Add"}, {"0", "48", "127", "0"}},
    {"Shlisp shape", "and", {"Inn", "Oth", "Mul", "Add"}, {"0", "96", "127", "0"}},
    {"Shlisp shape", "xor", {"Inn", "Oth", "Mul", "Add"}, {"0", "64", "127", "0"}},
    {"Shlisp shape", "square", {"Inn", "Oth", "Mul", "Add"}, {"0", "0", "127", "0"}},
    {"Shlisp shape", "modo", {"Inn", "Mod", "Mul", "Add"}, {"0", "2", "127", "0"}},
    {"Sources", "wave", {"Frequency"}, {"220"}},
    {"Sources", "pulse", {"Frequency", "Width"}, {"220", "0.5"}},
    {"Sources", "sawtooth", {"Frequency"}, {"220"}},
    {"Sources", "tri", {"Frequency"}, {"220"}},
    {"Sources", "fm", {"Frequency", "Ratio", "Depth"}, {"220", "2", "1.5"}},
    {"Sources", "super", {"Frequency", "Spread"}, {"110", "0.5"}},
    {"Sources", "hollow", {"Frequency", "Width"}, {"220", "0.5"}},
    {"Sources", "tear", {"Frequency", "Ratio"}, {"110", "2.5"}},
    {"Sources", "sample", {"Name", "Strike", "Speed", "Start"}, {"hit", "(strike)", "1", "0"}},
    {"Sources", "pluck", {"Strike", "Frequency", "Ring", "Bright"}, {"(strike)", "220", "2", "0.6"}},
    {"Sources", "chime", {"Strike", "Frequency", "Ring", "Metal"}, {"(strike)", "440", "1.5", "0.5"}},
    {"Sources", "morph", {"Frequency", "Shape"}, {"220", "1"}},
    {"Sources", "grains", {"Name", "Speed", "Place", "Length"}, {"hit", "1", "0.2", "0.12"}},
    {"Drums", "kick", {"Strike", "Frequency", "Ring", "Punch"}, {"(strike)", "50", "0.4", "0.5"}},
    {"Drums", "snare", {"Strike", "Frequency", "Ring", "Snap"}, {"(strike)", "190", "0.2", "0.6"}},
    {"Drums", "hat", {"Strike", "Ring", "Metal"}, {"(strike)", "0.08", "0.5"}},
    {"Sources", "noise", {}, {}},
    {"Sources", "dust", {"Rate"}, {"1"}},
    {"Sources", "walk", {"Clock", "Step"}, {"(trig)", "0.1"}},
    {"Control", "gate", {}, {}},
    {"Control", "trig", {}, {}},
    {"Control", "note", {"Key"}, {"60"}},
    {"Control", "strike", {}, {}},
    {"Control", "glide", {"Value", "Seconds"}, {"220", "0.08"}},
    {"Control", "fall", {"Strike", "Seconds"}, {"(strike)", "0.3"}},
    {"Control", "drift", {"Speed"}, {"0.5"}},
    {"Control", "beats", {"Beats"}, {"0.75"}},
    {"Control", "geo", {"Property"}, {"depth"}},
    {"Control", "reg", {"Register"}, {"0"}},
    {"Control", "meter", {"Fish", "Channel"}, {"0", "rms"}},
    {"Control", "anchor", {"Column", "Row", "Property"}, {"0", "0", "a"}},
    {"Arithmetic", "add", {"A", "B"}, {"0", "0"}},
    {"Arithmetic", "sub", {"A", "B"}, {"0", "0"}},
    {"Arithmetic", "mul", {"A", "B"}, {"1", "1"}},
    {"Arithmetic", "div", {"A", "B"}, {"1", "1"}},
    {"Arithmetic", "mix", {"Input 1", "Input 2"}, {"0", "0"}},
    {"Shape", "clip", {"Signal", "Limit"}, {"0", "1"}},
    {"Shape", "fold", {"Signal", "Limit"}, {"0", "1"}},
    {"Shape", "leak", {"Signal", "Coefficient"}, {"0", "0.5"}},
    {"Shape", "hold", {"Signal", "Clock"}, {"0", "(trig)"}},
    {"Shape", "slew", {"Signal", "Rise", "Fall"}, {"0", "0.01", "0.1"}},
    {"Shape", "env", {"Gate", "Attack", "Release"}, {"(gate)", "0.02", "0.15"}},
    {"Shape", "res", {"Signal", "Frequency", "Radius"}, {"0", "440", "0.8"}},
    {"Shape", "adsr", {"Gate", "Attack", "Decay", "Sustain", "Release"}, {"(gate)", "0.01", "0.2", "0.6", "0.3"}},
    {"Shape", "low", {"Signal", "Frequency", "Ring"}, {"0", "1200", "0.3"}},
    {"Shape", "high", {"Signal", "Frequency", "Ring"}, {"0", "300", "0"}},
    {"Shape", "band", {"Signal", "Frequency", "Ring"}, {"0", "800", "0.5"}},
    {"Shape", "drive", {"Signal", "Push"}, {"0", "2"}},
    {"Shape", "deep", {"Signal", "Frequency", "Ring"}, {"0", "700", "0.5"}},
    {"Shape", "vowel", {"Signal", "Mouth"}, {"0", "0"}},
    {"Shape", "crush", {"Signal", "Bits", "Rate"}, {"0", "6", "9000"}},
    {"Shape", "squash", {"Signal", "Amount"}, {"0", "0.5"}},
    {"Shape", "duck", {"Signal", "Key", "Amount", "Seconds"}, {"0", "(mul 4 (meter 1 peak))", "0.8", "0.2"}},
    {"Shape", "tone", {"Signal", "Bass", "Middle", "Treble"}, {"0", "0", "0", "0"}},
    {"Shape", "shift", {"Signal", "Steps"}, {"0", "12"}},
    {"Time", "delay", {"Signal", "Delay", "Maximum"}, {"0", "0.1", "1"}},
    {"Time", "comb", {"Signal", "Delay", "Feedback", "Maximum"}, {"0", "0.1", "0.4", "1"}},
    {"Time", "chorus", {"Signal", "Speed", "Depth"}, {"0", "0.6", "0.5"}},
    {"Time", "reverb", {"Signal", "Size", "Wet"}, {"0", "0.7", "0.3"}},
    {"Time", "send", {"Signal", "Amount"}, {"0", "0.3"}},
    {"Time", "phaser", {"Signal", "Speed", "Depth"}, {"0", "0.3", "0.8"}},
    {"Time", "echo", {"Signal", "Seconds", "Repeat", "Dark"}, {"0", "0.35", "0.5", "0.5"}}};
// Complete voices, offered at the root.
inline const vector<pair<string, string>> voices{
    {"Subtractive voice", "(out@1 (mul@2 (xwave@3 (mix@4 (xsaw@5 16 64 64) (xsaw@6 16.1 64 64)) (shenv@7 "
                          "(gate@8) 116 8 2 60 500 1)) (env@9 (gate@10) 0.005 0.3)))"},
    {"FM voice", "(out@1 (mul@2 (xhorn@3 (xhorn@4 32 64 (shenv@5 (gate@6) 90 2 0 12 700 1) 32) 32) "
                 "(env@7 (gate@8) 0.002 0.6)))"},
    {"Filtered sawtooth", "(out@1 (mul@2 (low@3 (sawtooth@4 110) (add@5 200 (mul@6 2400 (adsr@7 (gate@8) 0.005 0.25 "
                          "0.1 0.2))) 0.6) (adsr@9 (gate@10) 0.005 0.2 0.5 0.2)))"},
    {"Bell", "(out@1 (mul@2 (fm@3 220 3.5 (mul@4 4 (adsr@5 (gate@6) 0.001 0.4 0.1 0.4))) (adsr@7 (gate@8) 0.002 "
             "0.6 0 0.6)))"},
    {"Pad in a room", "(out@1 (reverb@2 (chorus@3 (mul@4 (low@5 (sawtooth@6 220) 1500 0.2) (adsr@7 (gate@8) 0.3 "
                      "0.3 0.8 0.8)) 0.5 0.6) 0.8 0.35))"},
    {"Wide lead", "(out@1 (echo@2 (mul@3 (deep@4 (super@5 220 0.6) (add@6 500 (mul@7 3500 (adsr@8 (strike@9) 0.005 0.4 0.3 "
                  "0.3))) 0.4) (adsr@10 (strike@11) 0.005 0.2 0.7 0.3)) 0.33 0.4 0.5))"},
    {"Plucked string", "(out@1 (reverb@2 (pluck@3 (strike@4) 220 2.5 0.6) 0.5 0.15))"},
    {"Mallet", "(out@1 (mul@2 (chime@3 (strike@4) 440 1.2 0.2) 0.7))"},
    {"Talking bass", "(out@1 (mul@2 (vowel@3 (tear@4 110 2.5) (mul@5 3 (adsr@6 (strike@7) 0.15 0.3 0.3 0.2))) (adsr@8 (gate@9) "
                     "0.005 0.1 0.8 0.1)))"},
    {"Kick drum", "(out@1 (kick@2 (strike@3) 50 0.4 0.5))"},
    {"Snare drum", "(out@1 (mul@2 (snare@3 (strike@4) 190 0.2 0.6) 0.8))"},
    {"Hi-hat", "(out@1 (hat@2 (strike@3) 0.08 0.5))"},
    {"Drifting pad", "(out@1 (reverb@2 (mul@3 (low@4 (morph@5 220 (add@6 1.5 (drift@7 0.4))) (add@8 1400 (mul@9 900 (drift@10 0.3))) "
                     "0.3) (adsr@11 (gate@12) 0.4 0.3 0.8 1)) 0.8 0.35))"}};
inline const Form *form(const string &name) {
    for (auto &f : forms)
        if (f.op == name)
            return &f;
    return nullptr;
}
inline int parent(const Graph &g, int index) {
    for (int i = index - 1; i >= 0; i--)
        if (g.nodes[i].end >= g.nodes.at(index).end)
            return i;
    return -1;
}
inline string slot(const Graph &g, int i) {
    int p = parent(g, i);
    if (p < 0)
        return "Output";
    auto &n = g.nodes.at(p);
    auto k = size_t(find(n.args.begin(), n.args.end(), i) - n.args.begin());
    if (n.op == "shenv" && k > 0)
        return vector<string>{"Level", "Time ms", "Curve"}[(k - 1) % 3] + " " + to_string((k + 2) / 3);
    auto *f = form(n.op);
    if ((n.op == "xwave" || n.op == "xsalt") && n.args.size() > 2 && k < 3)
        return k == 0 ? "Inn" : k == 1 ? "Q" : "Rate";
    if (f && (n.op == "togo" || n.op == "ladder" || n.op == "sequence") && k >= f->labels.size())
        return "Step " + to_string(k - f->labels.size() + 1);
    if (f && (f->group.starts_with("Extended") || f->group.starts_with("Shlisp")) && k >= f->labels.size())
        return (k - f->labels.size()) % 2 ? "Add" : "Mul";
    return f && k < f->labels.size() ? f->labels[k]
           : n.op == "mix"           ? "Input " + to_string(k + 1)
                                     : "Node ID";
}
inline string unit(const Graph &g, int i) {
    auto label = slot(g, i);
    if (label == "Frequency" || label == "Cutoff")
        return "Hz";
    if (label == "Decay" || label == "Rise" || label == "Fall" || label == "Attack" ||
        label == "Release" || label == "Delay" || label == "Maximum")
        return "s";
    return "";
}
inline bool literalOnly(const Graph &g, int i) {
    int p = parent(g, i);
    if (p < 0)
        return false;
    auto &name = g.nodes[p].op;
    return name == "tap" || name == "feed" || name == "reg" || name == "meter" || name == "geo" ||
           name == "anchor" || slot(g, i) == "Maximum" || slot(g, i) == "Unit";
}
inline bool namesSound(const string &op) { return op == "sample" || op == "grains"; }
inline string applyForm(const Graph &g, int index, const Form &f, bool wrap, const string &sound = "hit") {
    check((index == 0) == (f.group == "Output"), "Choose output routing only at the root");
    auto args = f.defaults;
    if (namesSound(f.op))
        check(!wrap, "A recording has no sound going into it"), args[0] = sound;
    auto &old = g.nodes.at(index);
    if (wrap) {
        check(!args.empty() && index > 0, "Choose an input to wrap");
        args[0] = g.print(index);
    } else if (index == 0) {
        for (size_t i = 0; i < min(args.size(), old.args.size()); i++)
            args[i] = g.print(old.args[i]);
    }
    string text = "(" + f.op;
    if (!wrap && old.id)
        text += "@" + to_string(old.id);
    for (auto &arg : args)
        text += " " + arg;
    return text + ")";
}
inline string replace(const Graph &g, int index, const string &text) {
    // Resolve implicit IDs before inserting anything above an existing node.
    Graph stable(g.print());
    auto &old = stable.nodes.at(index);
    string source = stable.source;
    source.replace(old.begin, old.end - old.begin, text);
    return Graph(source).print();
}
// Input count limits for the operators that take a list, or {0, 0}.
inline pair<size_t, size_t> listSize(const string &op) {
    return op == "mix"      ? pair<size_t, size_t>{2, 16}
           : op == "togo"   ? pair<size_t, size_t>{3, 34}
           : op == "ladder" || op == "sequence" ? pair<size_t, size_t>{2, 33}
                            : pair<size_t, size_t>{0, 0};
}
inline string mixInput(const Graph &g, int i, bool add) {
    auto &n = g.nodes.at(i);
    auto [least, most] = listSize(n.op);
    check(most, "Select a mix, sequence, togo or ladder node");
    check(add ? n.args.size() < most : n.args.size() > least,
          n.op + " takes " + to_string(least) + " to " + to_string(most) + " inputs");
    string text = "(" + n.op + "@" + to_string(n.id);
    for (size_t k = 0; k < n.args.size() - (add ? 0 : 1); ++k)
        text += " " + g.print(n.args[k]);
    return replace(g, i, text + (add ? " 0)" : ")"));
}
enum class Placement { Swap, Replace, Mix };
inline string place(const Graph &draft, int from, int to, Placement how) {
    check(from > 0 && to > 0, "Choose two inputs below the output");
    Graph g(draft.print());
    auto &src = g.nodes.at(from), &dst = g.nodes.at(to);
    check(src.end <= dst.begin || dst.end <= src.begin,
          "Choose separate branches, not a parent and child");
    auto a = g.print(from), b = g.print(to);
    string left = how == Placement::Swap ? b : "0", right = a;
    if (how == Placement::Mix) {
        if (dst.op == "mix") {
            check(dst.args.size() < 16, "Mixer already has 16 inputs");
            right = b.substr(0, b.size() - 1) + " " + a + ")";
        } else
            right = "(mix " + b + " " + a + ")";
    }
    auto result = g.source;
    auto write = [&](auto &n, const string &s) { result.replace(n.begin, n.end - n.begin, s); };
    if (src.begin < dst.begin) {
        write(dst, right);
        write(src, left);
    } else {
        write(src, left);
        write(dst, right);
    }
    return Graph(result).print();
}
} // namespace shoal::nest
