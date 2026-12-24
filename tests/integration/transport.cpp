#include <shoal/transport.hpp>
#include <cstdio>
using namespace shoal;
int main() {
    Project p;
    p.ins[1] = {"meter", "(out 0.015625)"};
    p.c[0].g = '!';
    p.c[1].g = '.';
    p.starts[1] = {1, 0, 0, 1};
    p.rebuild();
    // Fast intervals must produce the same results as dispatching every frame.
    auto modulated = p;
    modulated.ins[1].expr = "(out (mul (wave 391) (env (gate) 0.02 0.05)))";
    modulated.c[2].action = 1;
    modulated.actions[1] = {"release", {}};
    modulated.c[3].g = '.';
    Engine fast(modulated), reference(modulated);
    for (int block = 0; block < 120; block++) {
        Stereo batch[251];
        fast.render(batch);
        for (auto value : batch) {
            Stereo sample;
            reference.tick(sample, false);
            check(sample.l == value.l && sample.r == value.r, "span differs from scalar VM");
        }
    }
    for (int n : {1, 17, 63, 64, 127, 256, 511, 1024}) {
        Transport t;
        t.format(48000, n);
        Engine e(p);
        t.toggle(p);
        float a[1024], b[1024];
        float *out[] = {a, b};
        for (int i = 0; i < 30; i++) {
            for (int j = 0; j < 2000 && (!t.ring.play || t.ring.fill() < unsigned(n)); j++)
                this_thread::sleep_for(chrono::microseconds(100));
            check(t.ring.play && t.ring.fill() >= unsigned(n));
            t.ring.pull(out, 2, n);
            Stereo s[1024];
            e.render(span(s, n));
            for (int k = 0; k < n; k++)
                check(a[k] == s[k].l && b[k] == s[k].r);
        }
        t.reset();
        check(!t.ring.fill());
        printf("%d passed\n", n);
    }

    Transport t;
    t.format(48000, 256);
    t.inspectEnabled = true;
    t.buffering(128);
    check(t.target == 6144);
    auto generation = t.generation;
    t.toggle(p);
    for (int i = 0; i < 2000 && !t.ring.play; i++)
        this_thread::sleep_for(chrono::milliseconds(1));
    check(t.ring.play && t.ring.fill() >= 6144);
    auto late = t.schedule(1, generation, [](Engine &e) { e.p.bpm = 90; }).get();
    check(late.frame == 6144 && late.late);
    auto first = t.schedule(6208, generation, [](Engine &e) { e.p.bpm = 100; });
    auto second = t.schedule(6208, generation, [](Engine &e) {
        check(e.p.bpm == 100);
        e.p.bpm = 110;
    });
    float b[256];
    float *outputs[] = {b};
    t.ring.pull(outputs, 1, 256);
    auto a = first.get(), z = second.get();
    check(a.frame == 6208 && a.serial < z.serial && !z.late);
    {
        lock_guard guard(t.lock);
        auto view = t.audible();
        check(view && view->frame <= t.ring.tail.load());
    }
    auto cancel = t.schedule(999999, generation, [](Engine &) {});
    t.reset();
    bool failed = false;
    try {
        cancel.get();
    } catch (exception &) {
        failed = true;
    }
    check(failed);
    t.format(44100, 512);
    check(!t.ring.play && !t.engine && t.fs == 44100 && t.target >= 5645);
    failed = false;
    try {
        t.schedule(0, generation, [](Engine &) {});
    } catch (exception &) {
        failed = true;
    }
    check(failed);
    t.format(48000, 256);
    t.buffering(500);
    t.toggle(p);
    for (int i = 0; i < 5000 && !t.ring.play; i++)
        this_thread::sleep_for(chrono::milliseconds(1));
    check(t.ring.play && t.ring.fill() == 24000);
    for (int i = 0; i < 64; i++) {
        t.ring.pull(outputs, 1, 256);
        check(b[0] == .001953125f && b[255] == b[0]);
    }
    check(t.ring.underruns == 0);
    t.reset();
    check(!t.ring.play && !t.ring.fill());
    puts("scheduled commands, late flag, audible snapshot and cancellation passed");
}
