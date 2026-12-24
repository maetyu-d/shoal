#include <shoal/transport.hpp>
#include <cstdlib>
using namespace shoal;
thread_local bool forbid = false;
void *operator new(size_t n) {
    if (forbid)
        abort();
    if (auto p = malloc(n))
        return p;
    throw bad_alloc();
}
void operator delete(void *p) noexcept {
    free(p);
}
int main() {
    for (int n : {1, 17, 63, 64, 127, 256, 511, 1024}) {
        Ring r(n);
        vector<Stereo> s(n, {1, 2});
        r.append(s);
        float a[1024], b[1024], c[1024];
        float *out[] = {a, b, c};
        forbid = true;
        r.pull(out, 3, n);
        forbid = false;
        check(!a[0] && r.fill() == U(n));
        r.play = true;
        forbid = true;
        r.pull(out, 3, n);
        forbid = false;
        check(a[n - 1] == 1 && b[0] == 2 && !c[0] && !r.fill());
        r.pull(out, 3, n);
        check(!b[0] && r.underruns == 1);
        r.append(vector<Stereo>(r.data.size()));
        r.clear();
        check(!r.fill() && !r.play);
    }
    Transport t;
    t.format(44100, 511);
    check(t.target == 1024);
    Project p;
    p.c[0].g = '!';
    p.c[1].g = '.';
    p.ins[1] = {"Constant", "(out 0.015625)"};
    p.starts[1] = {1, 0, 0, 1};
    p.rebuild();
    for (int k = 0; k < 2; k++) {
        t.toggle(p);
        for (int i = 0; i < 1000 && !t.ring.play; i++)
            this_thread::sleep_for(chrono::milliseconds(1));
        check(t.ring.play);
        t.toggle(p);
        check(!t.ring.play);
        t.toggle(p);
        check(t.ring.play);
        float x[17];
        float *out[] = {x};
        t.ring.pull(out, 1, 17);
        check(x[16] == .001953125f);
        t.reset();
    }
}
