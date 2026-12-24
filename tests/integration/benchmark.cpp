#include <shoal/transport.hpp>
#include <iostream>
#include <ctime>
#ifdef __APPLE__
#include <sys/resource.h>
#endif
using namespace shoal;
using Clock = chrono::steady_clock;
int main(int argc, char **argv) {
    int seconds = argc > 1 ? stoi(argv[1]) : 600;
    bool heavy = argc > 2 && string(argv[2]) == "heavy";
    int reserve = argc > 3 ? stoi(argv[3]) : 0;
    check(seconds >= 1 && seconds <= 3600 && reserve >= 0 && reserve <= 500);
    Project p;
    p.w = 64;
    p.h = 16;
    p.c.resize(1024);
    p.ins[1] = {"Probe", "(out@1 (mul@2 (gate@3) 0.01))"};
    p.actions[1] = {"yield", {}};
    for (Id id = 1; id <= 16; id++) {
        int i = (id - 1) * 64;
        p.starts[id] = {id, i, 0, 1};
        p.c[i].g = '!';
        p.c[i + 1].g = '.';
        if (heavy) {
            p.c[i + 1].g = ' ';
            p.c[i + 1].action = 1;
            p.c[i + 2].action = 2;
        }
    }
    if (heavy)
        p.actions[2] = {"paint", {{"", "", {8}}, {"", "", {32}}, {"", "", {0}}}};
    p.rebuild();
    Transport t;
    t.format(48000, 256);
    t.buffering(reserve);
    cout << "voices=16 rate=48000 block=256 target=" << t.target << " heavy=" << heavy << endl;
    int count = seconds * 48000 / 256;
    vector<double> times;
    times.reserve(count);
    U minFill = UINT64_MAX, maxFill = 0;
    double sum = 0;
    t.toggle(p);
    while (!t.ring.play)
        this_thread::sleep_for(chrono::milliseconds(1));
    float a[256], b[256];
    float *out[] = {a, b};
    bool scheduled = false;
#ifdef __APPLE__
    // Match the macOS audio callback scheduling class. The optional legacy
    // consumer keeps the old normal priority for A/B runs.
    if (argc < 5 || string(argv[4]) != "legacy")
        scheduled = audioDeadline(5333, 100, 1000);
#endif
    cout << "renderer deadline=" << t.deadlineActive.load() << " consumer deadline=" << scheduled
         << endl;
    auto start = Clock::now();
    auto cpu = clock();
    auto last = start;
    double maxGap = 0, maxLate = 0;
    int bursts = 0, glitches = 0;
    U lastUnder = 0;
    vector<double> gaps;
    gaps.reserve(count);

    for (int i = 0; i < count; i++) {
        auto now = Clock::now();
        double gap = chrono::duration<double, micro>(now - last).count();
        last = now;
        if (i) {
            gaps.push_back(gap);
            maxGap = max(maxGap, gap);
            bursts += gap < 1000;
        }
        maxLate =
            max(maxLate, chrono::duration<double, micro>(now - start).count() - i * 256000000. / 48000);
        auto fill = t.ring.fill();
        minFill = min(minFill, fill);
        maxFill = max(maxFill, fill);
        sum += fill;
        t.ring.pull(out, 2, 256);
        if (t.ring.underruns != lastUnder) {
            glitches += gap < 1000;
            lastUnder = t.ring.underruns;
        }
        this_thread::sleep_until(start + chrono::nanoseconds(I(i + 1) * 256000000000LL / 48000));
    }
    auto completed = t.ring.tail.load();
#ifdef __APPLE__
    if (scheduled) {
        thread_standard_policy_data_t normal{};
        thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_STANDARD_POLICY,
                          reinterpret_cast<thread_policy_t>(&normal), THREAD_STANDARD_POLICY_COUNT);
    }
#endif
    auto under = t.ring.underruns.load();
    auto lost = t.ring.missing.load(), wake = t.worstWorkerGapNs.load(),
         render = t.worstRenderNs.load();
    t.reset();
    double elapsed = chrono::duration<double>(Clock::now() - start).count();
    cout << "seconds=" << elapsed << " CPU%=" << 100. * (clock() - cpu) / CLOCKS_PER_SEC / elapsed
         << " FIFO min/mean/max=" << minFill << "/" << sum / count << "/" << maxFill
         << " underruns=" << under << endl;
    sort(gaps.begin(), gaps.end());
    cout << "callbacks=" << count << " consumed=" << completed << " requested=" << U(count) * 256
         << endl;
    check(completed + lost == U(count) * 256, "callback frame accounting mismatch");
    cout << "missing=" << lost << " consumer gap us p99/max=" << gaps[gaps.size() * 99 / 100] << "/"
         << maxGap << " max lateness us=" << maxLate << " sub-ms reads=" << bursts
         << " underruns on sub-ms reads=" << glitches << " worker gap max us=" << wake / 1000.
         << " max worker span incl lock us=" << render / 1000. << endl;
    Engine e(p);
    Stereo buf[256];
    for (int i = 0; i < min(12000, count); i++) {
        auto begin = Clock::now();
        e.render(buf);
        times.push_back(chrono::duration<double, micro>(Clock::now() - begin).count());
    }
    sort(times.begin(), times.end());
    cout << "render us p99=" << times[times.size() * 99 / 100] << " max=" << times.back() << endl;
#ifdef __APPLE__
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    cout << "peak RSS bytes=" << u.ru_maxrss << endl;
#endif
    return under || lost ? 1 : 0;
}
