#pragma once
#include "io.hpp"
// One notation for the whole language. What a square does is written the way a sound is:
// (cue 128), (play Bass 4), (push depth), (wait 1/2). Parts are called by name.
namespace shoal::say {
inline vector<string> words(const string &text) {
    vector<string> out;
    for (size_t i = 0; i < text.size();) {
        char c = text[i];
        if (isspace((unsigned char)c) || c == ',')
            i++;
        else if (c == '(' || c == ')')
            out.push_back(string(1, c)), i++;
        else if (c == '"') {
            auto end = text.find('"', i + 1);
            check(end != string::npos, "A name in quotes needs a closing quote");
            out.push_back(text.substr(i, end + 1 - i));
            i = end + 1;
        } else {
            size_t a = i;
            while (i < text.size() && !isspace((unsigned char)text[i]) && string("(),\"").find(text[i]) == string::npos)
                i++;
            out.push_back(text.substr(a, i - a));
        }
    }
    return out;
}
inline const string geoKeys = " a w h p o n ix iy d depth span forward lateral v ";
inline bool isWhole(const string &s) {
    return !s.empty() && s.find_first_not_of("0123456789", s[0] == '-' ? 1 : 0) == string::npos && s != "-";
}
inline bool named(const string &op) { return op == "bind" || op == "play"; }
inline bool word(const string &op, size_t i) { // Places that take one of a few fixed words.
    return ((op == "until" || op == "sample") && i == 1) || (op == "until" && i == 2) || (op == "mirror" && i == 2);
}
// The action a line of text describes, as {"op", "args"}.
inline J read(const string &text, const Project &p) {
    auto t = words(text);
    if (!t.empty() && t.front() == "(") {
        check(t.size() >= 3 && t.back() == ")", "Close the bracket, as in (cue 16)");
        t = {t.begin() + 1, t.end() - 1};
    }
    check(!t.empty() && isalpha((unsigned char)t[0][0]), "Start with what the square does, as in (cue 16)");
    string op = t[0];
    J args = J::array();
    for (size_t i = 1; i < t.size(); i++) {
        string w = t[i];
        size_t at = args.size();
        if (w == "(") { // (geo depth) and (reg 0), as a sound would write them.
            check(i + 3 < t.size() && t[i + 3] == ")" && (t[i + 1] == "geo" || t[i + 1] == "reg" || t[i + 1] == "fixed"),
                  "Inside an action only (geo name) and (reg number) take brackets");
            if (t[i + 1] == "geo")
                args.push_back({{"geo", t[i + 2]}});
            else {
                check(isWhole(t[i + 2]), "A register is a whole number");
                args.push_back({{t[i + 1] == "reg" ? "reg" : "fixedRaw", stoll(t[i + 2])}});
            }
            i += 3;
            continue;
        }
        check(w != ")", "A bracket closes too early");
        bool quoted = w[0] == '"';
        if (quoted)
            w = w.substr(1, w.size() - 2);
        if (at == 0 && named(op) && (quoted || !isWhole(w))) {
            Id found = 0;
            auto same = [](string a, string b) {
                return a.size() == b.size() && equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return tolower((unsigned char)x) == tolower((unsigned char)y); });
            };
            for (auto &[id, z] : p.ins)
                if (!found && same(z.name, w))
                    found = id;
            check(found, "No part is called " + w + (w.find(' ') == string::npos && !quoted ? ". Put a name with spaces in quotes" : ""));
            args.push_back(found);
        } else if (word(op, at))
            args.push_back(w);
        else if (isWhole(w))
            args.push_back(stoll(w));
        else if (auto slash = w.find('/'); slash != string::npos && isWhole(w.substr(0, slash)) && isWhole(w.substr(slash + 1)))
            args.push_back({{"ratio", {stoll(w.substr(0, slash)), stoll(w.substr(slash + 1))}}});
        else if (w == "pop")
            args.push_back({{"pop", true}});
        else if (w == "fish")
            args.push_back({{"fish", "id"}});
        else if (geoKeys.find(" " + w + " ") != string::npos)
            args.push_back({{"geo", w}});
        else
            check(false, w.find('.') != string::npos ? "Write " + w + " as a fraction, such as 1/2" : "\"" + w + "\" is not a number or a known word");
    }
    J a = {{"op", op}, {"args", args}};
    try {
        parseAction(a);
    } catch (exception &e) {
        string why = e.what();
        check(false, why.starts_with("E_ARITY") ? "\"" + op + "\" is not known, or needs a different count of values" : "This action is not valid: " + why);
    }
    return a;
}
inline string write(const Action &a, const Project &p) {
    string s = "(" + a.op;
    for (auto &b : a.args) {
        s += " ";
        if (b.kind == "reference") {
            auto it = p.ins.find(b.reference);
            bool plain = named(a.op) && it != p.ins.end() && !it->second.name.empty() && isalpha((unsigned char)it->second.name[0]) &&
                         it->second.name.find_first_of(" \t(),\"") == string::npos;
            s += plain                                                                                             ? it->second.name
                 : named(a.op) && it != p.ins.end() && it->second.name.find('"') == string::npos && !it->second.name.empty() ? "\"" + it->second.name + "\""
                                                                                                                     : to_string(b.reference);
        } else if (b.kind == "literal" || b.kind == "geo")
            s += b.key;
        else if (b.kind == "reg")
            s += "(reg " + to_string(b.value.n) + ")";
        else if (b.kind == "pop" || b.kind == "fish")
            s += b.kind;
        else if (b.value.type == 'r')
            s += to_string(b.value.n) + "/" + to_string(b.value.d);
        else if (b.value.type == 'f')
            s += "(fixed " + to_string(b.value.n) + ")";
        else
            s += to_string(b.value.n);
    }
    return s + ")";
}
// The ID of this action in a document, adding it if it is new. Squares that do the same share one.
inline Id place(J &j, const J &a) {
    Id next = 1;
    if (!j.contains("actions"))
        j["actions"] = J::array();
    for (auto &b : j["actions"]) {
        if (b.at("op") == a.at("op") && b.at("args") == a.at("args"))
            return b.at("id").get<Id>();
        next = max(next, b.at("id").get<Id>() + 1);
    }
    j["actions"].push_back({{"id", next}, {"op", a.at("op")}, {"args", a.at("args")}});
    return next;
}
} // namespace shoal::say
