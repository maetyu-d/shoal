#include <shoal/transport.hpp>
using namespace shoal;
int main() {
    Ring ring;
    ring.play = true;
    constexpr int frames = 1 << 20;
    thread producer([&] {
        Stereo s[64];
        for (int i = 0; i < frames; i += 64) {
            while (ring.fill() + 64 > ring.data.size())
                this_thread::yield();
            for (int j = 0; j < 64; j++)
                s[j] = {float(i + j), float(-i - j)};
            ring.append(s);
        }
    });
    float a[511], b[511];
    float *out[] = {a, b};
    for (int i = 0; i < frames;) {
        int n = min(frames - i, 511);
        if (ring.fill() < unsigned(n)) {
            this_thread::yield();
            continue;
        }
        ring.pull(out, 2, n);
        for (int j = 0; j < n; j++)
            check(a[j] == i + j && b[j] == -i - j);
        i += n;
    }
    producer.join();
    check(!ring.underruns && !ring.fill());
}
