#pragma once
#include "engine.hpp"
#include "io.hpp"
namespace shoal {
// A recording is a standard project with a revision-one extension. Only an
// explicit replay consumes the timeline. Opening it normally shows the start.
struct Timeline {
    J initial, edits = J::array();
    int rate = 0;
    size_t index = 0;
    void start(const J &doc, int fs) {
        initial = doc;
        rate = fs;
        edits = J::array();
        index = 0;
    }
    void record(U frame, J doc) {
        if (doc.contains("extensions"))
            doc["extensions"].erase("shoalReplay");
        edits.push_back({{"frame", frame}, {"document", std::move(doc)}});
    }
    void recordResume(U frame, Id id) { edits.push_back({{"frame", frame}, {"resume", id}}); }
    J exportDocument() const {
        check(!initial.is_null(), "Start a run first");
        auto j = initial;
        j["extensions"]["shoalReplay"] = {{"rate", rate}, {"edits", edits}};
        return j;
    }
    void read(const J &doc, int fs) {
        start(doc, fs);
        auto &data = doc.at("extensions").at("shoalReplay");
        fields(data, "rate edits");
        check(num(data.at("rate")) == fs, "E_RANGE use recorded sample rate");
        edits = data.at("edits");
        check(edits.is_array());
        U previous = 0;
        for (auto &e : edits) {
            fields(e, "frame document resume");
            check(e.contains("document") != e.contains("resume"), "E_SCHEMA recording entry");
            U frame = num(e.at("frame"), 0, INT64_MAX);
            check(frame >= previous, "E_RANGE timeline order");
            previous = frame;
            if (e.contains("resume"))
                num(e.at("resume"), 1);
            else
                decode(e.at("document"));
        }
    }
    void process(Engine &engine, Project &base, span<Stereo> b) {
        while (!b.empty()) {
            U next = index == edits.size() ? UINT64_MAX : edits.at(index).at("frame").get<U>();
            if (next == engine.frame) {
                if (edits[index].contains("resume")) {
                    engine.resume(edits[index++].at("resume").get<Id>());
                    continue;
                }
                auto p = decode(edits[index++].at("document"));
                map<Id, Graph> compiled;
                for (auto &[id, z] : p.ins)
                    compiled.emplace(id, Graph(z.expr, rate));
                engine.edit(base, p, std::move(compiled));
                base = std::move(p);
                continue;
            }
            size_t n = min<U>(b.size(), next - engine.frame);
            engine.render(b.first(n));
            b = b.subspan(n);
        }
    }
};
} // namespace shoal
