// Runs every example printed in docs/Language.md, so the guide cannot drift from the language.
// A json block is a whole piece and must sound. A lisp block is a sound and must sound when a
// note is played on it. Each line of a text block is an action and must read and write back.
#include <shoal/engine.hpp>
#include <shoal/notes.hpp>
#include <cstdio>
#include <fstream>
#include <sstream>
using namespace shoal;
static float peak(const J &j, int frames) {
    Engine e(decode(j));
    vector<Stereo> b(frames);
    e.render(b);
    check(!e.failed, "the piece stopped with a fault");
    float most = 0;
    for (auto &s : b)
        most = max({most, abs(s.l), abs(s.r)});
    return most;
}
static J note(const string &expr) {
    J j = J::parse(R"({"schema":"shoal","version":1,"settings":{"masterGain":1},
      "grid":{"width":4,"height":1,"cells":[[0,0,11,"!",0,[1]],[1,0,0,".",0],[2,0,0,".",2],[3,0,0,".",0]]},
      "actions":[{"id":2,"op":"release","args":[]}],"instruments":[{"id":1,"name":"Tone","expr":""}],
      "fish":[{"id":1,"x":0,"y":0,"dir":"E","instrument":1}]})");
    j["instruments"][0]["expr"] = expr;
    vector<float> hit(12000); // A short falling tone, for examples that play a recorded sound.
    for (int i = 0; i < 12000; i++)
        hit[i] = .8f * sin(i * .1f) * (1 - i / 12000.f);
    j["samples"] = J::array({J{{"name", "hit"}, {"rate", 24000}, {"data", packSound(hit)}}});
    return j;
}
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    std::ifstream guide(argv[1]);
    auto names = decode(load(argv[2])); // A piece whose parts the actions call by name.
    string line, kind, block;
    int passed = 0, failed = 0, n = 0, at = 0;
    while (getline(guide, line)) {
        n++;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.rfind("```", 0) != 0) {
            if (!kind.empty())
                block += line + "\n";
            continue;
        }
        if (kind.empty()) {
            kind = line.size() > 3 ? line.substr(3) : "plain", block.clear(), at = n;
            continue;
        }
        try {
            if (kind == "json") {
                check(peak(J::parse(block), 288000) > 0.001f, "the piece is silent");
                passed++;
            } else if (kind == "lisp") {
                check(peak(note(block), 48000) > 0.0005f, "the sound is silent");
                passed++;
            } else if (kind == "text") {
                std::istringstream lines(block);
                for (string l; getline(lines, l);)
                    if (!l.empty()) {
                        auto a = say::read(l, names);
                        check(say::read(say::write(parseAction(a), names), names) == a, "does not write back as read: " + l);
                        passed++;
                    }
            }
        } catch (std::exception &e) {
            failed++;
            printf("line %d (%s): %s\n", at, kind.c_str(), e.what());
        }
        kind.clear();
    }
    printf("%d examples run, %d failed\n", passed, failed);
    return failed || passed < 55;
}
