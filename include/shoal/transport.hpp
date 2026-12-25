#pragma once
#include "engine.hpp"
#include <atomic>
#ifdef __APPLE__
#include <pthread.h>
#include <mach/mach_time.h>
#include <mach/mach.h>
#include <mach/thread_policy.h>
#endif
#include <bit>
#include <mutex>
#include <thread>
#include <memory>
#include <future>
namespace shoal {
#ifdef __APPLE__
// Request a preemptible, bounded compute budget on the calling thread only.
// Fall back to interactive QoS when a host disallows time constraints.
inline bool audioDeadline(unsigned periodUs, unsigned computeUs, unsigned limitUs) {
    mach_timebase_info_data_t tb{};
    mach_timebase_info(&tb);
    auto convert = [&](U us) { return uint32_t(us * 1000 * tb.denom / tb.numer); };
    thread_time_constraint_policy_data_t policy{convert(periodUs), convert(computeUs), convert(limitUs),
                                                true};
    return thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                             reinterpret_cast<thread_policy_t>(&policy),
                             THREAD_TIME_CONSTRAINT_POLICY_COUNT) == KERN_SUCCESS;
}
#endif
struct Ring {
    vector<Stereo> data;
    alignas(64) atomic<U> head{};
    alignas(64) atomic<U> tail{}, underruns{}, missing{};
    static_assert(atomic<U>::is_always_lock_free && atomic<bool>::is_always_lock_free);
    atomic<bool> play{}, mute{}, busy{};
    explicit Ring(int n = 256) : data(bit_ceil(max(4096u, unsigned(n) * 8))) {}
    U fill() const {
        // A third-party observer can otherwise read a stale head and a newer tail.
        U t = tail.load(), h = head.load();
        return h >= t ? h - t : 0;
    }
    void append(span<const Stereo> s) {
        auto h = head.load();
        for (auto a : s)
            data[h++ & (data.size() - 1)] = a;
        head.store(h);
    }
    void pull(float *const *out, int channels, int n) noexcept {
        busy = true;
        for (int k = 0; k < channels; k++)
            if (out[k])
                fill_n(out[k], n, 0.f);
        if (play) {
            auto t = tail.load();
            int count = min<U>(n, head.load() - t);
            if (!mute)
                for (int i = 0; i < count; i++) {
                    auto a = data[(t + i) & (data.size() - 1)];
                    if (channels && out[0])
                        out[0][i] = a.l;
                    if (channels > 1 && out[1])
                        out[1][i] = a.r;
                }
            tail = t + count;
            if (count < n) {
                underruns++;
                missing += n - count;
            }
        }
        busy = false;
    }
    void pause() {
        play = false;
        while (busy)
            this_thread::yield();
    }
    void clear() {
        pause();
        head = 0;
        tail = 0;
        underruns = 0;
        missing = 0;
    }
};
struct Transport {
    Ring ring;
    int target = 512, fs = 48000, blockSize = 256, reserve = 0;
    atomic<U> worstWorkerGapNs{}, worstRenderNs{};
    static void maximum(atomic<U> &value, U sample) {
        if (sample > value.load(memory_order_relaxed))
            value.store(sample, memory_order_relaxed);
    }
    void buffering(int reserveMs) {
        check(reserveMs >= 0 && reserveMs <= 500, "Invalid buffer duration");
        check(!running && !ring.play && !ring.fill(), "Stop before changing the playback reserve");
        reserve = reserveMs;
        target = (max(2 * blockSize, (reserveMs * fs + 999) / 1000) + 63) / 64 * 64;
        ring.data.resize(bit_ceil(max({4096u, 8u * unsigned(blockSize), unsigned(target) + 64})));
    }
    mutex lock;
    unique_ptr<Engine> engine;
    deque<Event> history;
    atomic<bool> running{}, quit{}, deadlineActive{};
    float peak = 0;
    string error;
    struct Reading {
        Id id;
        int pos, dir, incoming;
        bool gate;
        U due;
        string status;
        float meter;
        vector<V> top;
        vector<pair<int, V>> registers;
        int hx = 0, hy = 0;
        Id ins = 0;
        bool held = false;
        U steered = 0, met = 0;
        int steerWay = 0;
    };
    struct Inspection {
        U frame;
        int revision;
        shared_ptr<const vector<int>> paint;
        vector<Reading> fish;
        map<pair<Id, int>, float> tuned;
        U waked = 0;
        shared_ptr<const vector<array<uint8_t, 8>>> values; // Only once a wake has changed something.
        set<Id> visited;
    };
    bool inspectEnabled = false;
    deque<shared_ptr<const Inspection>> inspections;
    U displayOrigin = 0, dropped = 0;
    // The caller holds lock. Share paint between inspection frames until a revision changes.
    void inspectNow() {
        auto &e = *engine;
        auto s = make_shared<Inspection>();
        s->frame = e.frame;
        s->revision = e.revision;
        if (!inspections.empty() && inspections.back()->revision == e.revision)
            s->paint = inspections.back()->paint;
        else {
            auto paint = make_shared<vector<int>>();
            paint->reserve(e.p.c.size());
            for (auto c : e.p.c)
                paint->push_back(c.p);
            s->paint = std::move(paint);
        }
        s->tuned = e.numbers();
        s->visited = e.visited;
        s->waked = e.waked;
        if (e.waked) {
            if (!inspections.empty() && inspections.back()->waked == e.waked && inspections.back()->revision == e.revision)
                s->values = inspections.back()->values;
            else {
                auto values = make_shared<vector<array<uint8_t, 8>>>();
                values->reserve(e.p.c.size());
                for (auto &c : e.p.c)
                    values->push_back(c.v);
                s->values = std::move(values);
            }
        }
        s->fish.reserve(e.fish.size());
        for (auto &[id, f] : e.fish) {
            auto &r = s->fish.emplace_back(Reading{id, f.pos, f.d, f.in, f.gate, f.due, f.status,
                                                   float(e.meter(id, "mono").real())});
            r.hx = f.hx;
            r.hy = f.hy;
            r.ins = f.ins;
            r.held = f.held;
            r.steered = f.steered;
            r.met = f.met;
            r.steerWay = f.steerWay;
            r.top.assign(f.stack.end() - min<size_t>(5, f.stack.size()), f.stack.end());
            for (int i = 0; i < 256 && r.registers.size() < 6; i++)
                if (f.reg[i].n)
                    r.registers.emplace_back(i, f.reg[i]);
        }
        if (inspections.size() >= 24) {
            inspections.pop_front();
            ++dropped;
        }
        inspections.emplace_back(std::move(s));
    }
    shared_ptr<const Inspection> audible() {
        U played = displayOrigin + ring.tail.load();
        while (inspections.size() > 1 && inspections[1]->frame <= played)
            inspections.pop_front();
        if (inspections.empty() || inspections.front()->frame > played)
            return {};
        return inspections.front();
    }
    struct Applied {
        U frame, serial;
        bool late;
    };
    struct Pending {
        U frame, serial;
        function<void(Engine &)> apply;
        promise<Applied> result;
    };
    deque<Pending> commands;
    U serial = 0, generation = 0;
    // Queued callbacks run only on the worker. Cancellation resolves every future.
    future<Applied> schedule(U requested, U expectedGeneration, function<void(Engine &)> apply) {
        lock_guard guard(lock);
        check(engine && generation == expectedGeneration, "E_VOICE transport changed. Retry the edit");
        check(commands.size() < 64, "E_BUDGET editor queue full");
        U targetFrame = requested ? requested : engine->frame;
        if (!running)
            check(targetFrame <= engine->frame, "E_RANGE future edit while paused");
        Pending command{targetFrame, ++serial, std::move(apply), {}};
        auto ack = command.result.get_future();
        auto pos = upper_bound(commands.begin(), commands.end(), command.frame,
                               [](U at, const Pending &c) { return at < c.frame; });
        commands.insert(pos, std::move(command));
        return ack;
    }
    void applyPending() {
        while (engine && !commands.empty() && commands.front().frame <= engine->frame) {
            auto cmd = std::move(commands.front());
            commands.pop_front();
            try {
                cmd.apply(*engine);
                bool late = cmd.frame < engine->frame;
                if (late)
                    error = "W_LATE applied at frame " + to_string(engine->frame);
                cmd.result.set_value({engine->frame, cmd.serial, late});
            } catch (...) {
                cmd.result.set_exception(current_exception());
            }
        }
    }
    void cancelPending() {
        for (auto &c : commands)
            c.result.set_exception(make_exception_ptr(runtime_error("E_VOICE transport reset")));
        commands.clear();
    }
    thread worker;
    Transport()
        : worker([this] {
#ifdef __APPLE__
              pthread_setname_np("Shoal renderer");
              pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
              mach_timebase_info_data_t timebase{};
              mach_timebase_info(&timebase);
              deadlineActive = audioDeadline(1000, 200, 900);
#endif
              using Clock = chrono::steady_clock;
              auto previous = Clock::now();
              while (!quit) {
                  auto now = Clock::now();
                  if (ring.play)
                      maximum(worstWorkerGapNs,
                              chrono::duration_cast<chrono::nanoseconds>(now - previous).count());
                  previous = now;
                  {
                      lock_guard guard(lock);
                      applyPending();
                      if (running && engine && ring.fill() < U(target)) {
                          try {
                              Stereo b[64];
                              if (inspectEnabled &&
                                  (inspections.empty() ||
                                   engine->frame - inspections.back()->frame >= U((fs + 29) / 30)))
                                  inspectNow();
                              size_t n = 64 - engine->frame % 64;
                              engine->render(span(b, n));
                              maximum(worstRenderNs,
                                      chrono::duration_cast<chrono::nanoseconds>(Clock::now() - now)
                                          .count());
                              peak = 0;
                              for (auto s : span(b, n))
                                  peak = max({peak, abs(s.l), abs(s.r)});
                              ring.append(span(b, n));
                              if (ring.fill() >= U(target) && !ring.play)
                                  ring.play = true;
                              continue;
                          } catch (exception &e) {
                              error = e.what();
                              running = false;
                              ring.play = false;
                          }
                      }
                  }
                  // Use a monotonic short deadline while playing. The callback never signals,
                  // waits on or locks the rendering thread.
                  if (!running)
                      this_thread::sleep_for(chrono::milliseconds(2));
                  else {
#ifdef __APPLE__
                      mach_wait_until(mach_absolute_time() +
                                      250000ull * timebase.denom / timebase.numer);
#else
                      this_thread::sleep_for(chrono::microseconds(250));
#endif
                  }
              }
          }) {
    }
    ~Transport() {
        quit = true;
        worker.join();
    }
    void reset() {
        running = false;
        ring.play = false;
        lock_guard guard(lock);
        ++generation;
        cancelPending();
        inspections.clear();
        dropped = 0;
        displayOrigin = 0;
        ring.clear();
        worstWorkerGapNs = 0;
        worstRenderNs = 0;
        history.clear();
        engine.reset();
        peak = 0;
        error.clear();
    }
    void format(int rate, int block) {
        reset();
        lock_guard guard(lock);
        fs = rate;
        blockSize = block;
        buffering(reserve);
        error = "Audio format changed. Transport reset.";
    }
    void init(const Project &p) {
        if (engine)
            return;
        engine = make_unique<Engine>(p, fs);
        engine->trace = [this](auto &e) {
            if (history.size() >= 512)
                history.pop_front();
            history.push_back(e);
            if (e.phase == "fault" || e.phase == "warning" || e.op == "W_CONFLICT")
                error = e.op;
        };
    }
    void toggle(const Project &p) {
        lock_guard guard(lock);
        if (running) {
            running = false;
            ring.pause();
            applyPending();
            cancelPending();
        } else {
            init(p);
            if (!ring.fill() && !ring.tail.load()) {
                displayOrigin = engine->frame;
                inspections.clear();
            }
            error.clear();
            if (ring.fill() >= U(target))
                ring.play = true;
            running = true;
        }
    }
};
} // namespace shoal
