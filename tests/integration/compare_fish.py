"""Compare Shoal with the complete SHLsp_extended engine, sample by sample.

Usage: compare_fish.py path/to/SHLsp_extended   (checked out at a0f0c62)
"""
import hashlib, subprocess, sys, tempfile
from pathlib import Path
root = Path(__file__).resolve().parents[2]
source = Path(sys.argv[1]).resolve() / "Source"
if hashlib.sha256((source / "AudioPreviewEngine.cpp").read_bytes()).hexdigest() != "6fc99e61d023b7cae194755d12b0017b548dd90ebd32923566e33c4c81eb2719":
    sys.exit("Expected AudioPreviewEngine.cpp from a0f0c62")
# The same patch in each syntax. Only selected steps run in the source, so sequenced signals
# are compared at their first step, and sequenced controls through every step.
pairs = [
    ("(horn 36 64)", "(xhorn 36 64)"),
    ("(horn 48 20 96 12)", "(xhorn 48 20 96 12)"),
    ("(saw 51 34 100 -9 64 3)", "(xsaw 51 34 100 -9 64 3)"),
    ("(horn (horn 72 64 90 32) 32)", "(xhorn (xhorn 72 64 90 32) 32)"),
    ("(horn (saw 30 64 110 40 (mount 90 5)) 28)", "(xhorn (xsaw 30 64 110 40 (xmount 90 5)) 28)"),
    ("(mount 100 3 64)", "(xmount 100 3 64)"),
    ("(swoop 90 2 80 10)", "(xswoop 90 2 80 10)"),
    ("(square (horn 40 64) 20 90)", "(xsquare (xhorn 40 64) 20 90)"),
    ("(wave (saw 32 64) 1 84)", "(xwave (xsaw 32 64) 1 84)"),
    ("(wave (saw 32 64) 70)", "(xwave (xsaw 32 64) 70)"),
    ("(wave (saw 32 64) 1 (mount 64 9 120) 90 5)", "(xwave (xsaw 32 64) 1 (xmount 64 9 120) 90 5)"),
    ("(salt (saw 32 64) 1 60 100)", "(xsalt (xsaw 32 64) 1 60 100)"),
    ("(leak (saw 32 64 64 60) 90 80)", "(xleak (xsaw 32 64 64 60) 90 80)"),
    # A held oscillator freezes between samples in the source but runs on in Shoal, so hold a constant.
    ("(sauce 40 90)", "(xsauce 40 90)"),
    ("(salsa (mount 90 2) (saw 20 64))", "(xsalsa (xmount 90 2) (xsaw 20 64))"),
    ("(string (mount 90 9) 5 1 1 90)", "(xstring (xmount 90 9) 5 1 1 90)"),
    ("(zither (mount 90 9) 5 1 90)", "(zither (xmount 90 9) 5 1 90)"),
    ("(pulse (mount 90 9) 100)", "(xpulse (xmount 90 9) 100)"),
    ("(toggle (mount 90 9) 100)", "(xtoggle (xmount 90 9) 100)"),
    ("(modo (horn 30 64) 3 40)", "(xmodo (xhorn 30 64) 3 40)"),
    ("(smoke 100 5)", "(xsmoke 100 5)"),
    ("(dust 900 100)", "(xdust 900 100)"),
    ("(reflect (horn 30 64) 30)", "(reflect (xhorn 30 64) 30)"),
    ("(horn <sequence <clock 480 bpm> 36 43 48 55> 64)", "(xhorn (sequence (clock 480 bpm) 36 43 48 55) 64)"),
    ("(saw <step <counter <clock 90 ms> 5 1> 48 55 60 67 63 60> 34)", "(xsaw (sequence (counter (clock 90 ms) 5 1) 48 55 60 67 63 60) 34)"),
    ("(horn <sequence <clock 7 hz> 36 43 48> 64)", "(xhorn (sequence (clock 7 hz) 36 43 48) 64)"),
    ("(horn <sequence <clock 0.125 seconds> 36 43 48> 64)", "(xhorn (sequence (clock 0.125 seconds) 36 43 48) 64)"),
    ("(horn <env <clock 400 bpm> [100 20 linear] [30 60 exponential]> 64)", "(xhorn (shenv (clock 400 bpm) 100 20 0 30 60 1) 64)"),
    # A subtractive voice, then an FM voice, both with clocked envelopes.
    ("(mul (wave (saw <sequence <clock 240 bpm> 8 16 12> 64) 1 <env <clock 240 bpm> [118 6 ms logarithmic] [56 200 ms exponential]>) <env <clock 240 bpm> [128 4 ms linear] [0 200 ms linear]>)",
     "(xmul (xwave (xsaw (sequence (clock 240 bpm) 8 16 12) 64) 1 (shenv (clock 240 bpm) 118 6 2 56 200 1)) (shenv (clock 240 bpm) 128 4 0 0 200 0))"),
    ("(mul (horn (horn 64 64 <env <clock 180 bpm> [120 2 linear] [14 260 exponential]> 64) 32) <env <clock 180 bpm> [128 2 linear] [0 300 linear]>)",
     "(xmul (xhorn (xhorn 64 64 (shenv (clock 180 bpm) 120 2 0 14 260 1) 64) 32) (shenv (clock 180 bpm) 128 2 0 0 300 0))"),
]
body = "".join('{R"P(%s)P", R"P(%s)P"},\n' % p for p in pairs)
code = r'''
#include <array>
#include <atomic>
#include <memory>
#include <string>
#define private public
#include "AudioPreviewEngine.h"
#undef private
#include "AudioPreviewEngine.cpp"
#include <shoal/engine.hpp>
#include <iostream>
int main() {
    const std::vector<std::pair<const char *, const char *>> pairs{
''' + body + r'''};
    bool bad = false;
    for (auto [fish, text] : pairs) {
        AudioPreviewEngine::Program reference;
        reference.root = GraphParser(fish).parse();
        shoal::Project p;
        shoal::Fish f;
        shoal::Graph graph(std::string("(out ") + text + ")");
        graph.prepare(48000, 1, 1, 1);
        for (auto &n : graph.nodes)
            n.rng = 0x9e3779b9u;
        double worst = 0, peak = 0;
        for (int i = 0; i < 96000; i++, reference.frameIndex++) {
            float want = reference.evaluate(reference.root.children[0]).left;
            float got = graph.process(48000, p, f, [](shoal::Id, std::string) { return shoal::V{}; }).l;
            worst = std::max(worst, std::abs(double(want) - got));
            peak = std::max(peak, std::abs(double(want)));
        }
        bool ok = worst <= 1e-6 && peak > .01;
        bad |= !ok;
        std::cout << (ok ? "ok   " : "FAIL ") << worst << "  peak " << peak << "  " << text << "\n";
    }
    return bad;
}
'''
with tempfile.TemporaryDirectory() as folder:
    folder = Path(folder)
    (folder / "compare.cpp").write_text(code)
    exe = folder / "compare"
    subprocess.check_call(["c++", "-std=c++20", "-O2", "-w", "-I", root / "include", "-I", source, folder / "compare.cpp", "-o", exe])
    sys.exit(subprocess.run([exe]).returncode)
