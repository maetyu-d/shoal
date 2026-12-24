#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <shoal/transport.hpp>
struct Audio : juce::AudioIODeviceCallback {
    shoal::Transport transport;
    juce::AudioDeviceManager manager;
    // Only installed by the explicit --device-test diagnostic. Compare the exact
    // stereo buffers returned to JUCE with an independent offline render.
    struct Probe {
        std::vector<shoal::Stereo> samples;
        std::atomic<unsigned> written{}, callbacks{};
    };
    std::atomic<Probe *> probe{};
    void verify() {
        using namespace shoal;
        auto *device = manager.getCurrentAudioDevice();
        check(device && device->isOpen() && device->isPlaying(), "No playing Core Audio output device");
        const int rate = int(device->getCurrentSampleRate());
        const int block = device->getCurrentBufferSizeSamples();
        const int xruns = device->getXRunCount();
        printf("device=%s type=%s rate=%d buffer=%d latency=%d activeOutputs=%d\n",
               device->getName().toRawUTF8(), device->getTypeName().toRawUTF8(), rate, block,
               device->getOutputLatencyInSamples(),
               device->getActiveOutputChannels().countNumberOfSetBits());
        fflush(stdout);
        Project p;
        p.w = 3;
        p.h = 1;
        p.c.resize(3);
        p.ins[1] = {"Playback check", "(out (mul (wave 440) (env (gate) 0.02 0.04)))"};
        p.gain = 0.025;
        p.c[0].action = 1;
        p.actions[1] = {"sustain", {{"", "", {4}}}};
        p.c[1].g = '.';
        p.c[2].g = '@';
        p.starts[1] = {1, 0, 0, 1};
        p.rebuild();
        Probe capture;
        capture.samples.resize(rate * 2);
        auto reference = capture.samples;
        Engine engine(p, rate);
        engine.render(reference);
        probe.store(&capture);
        try {
            transport.toggle(p);
            for (int i = 0; i < 1000 && capture.written.load() < capture.samples.size(); i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } catch (...) {
            probe = nullptr;
            manager.removeAudioCallback(this);
            throw;
        }
        probe.store(nullptr);
        const int delta = device->getXRunCount() - xruns;
        auto underruns = transport.ring.underruns.load(), lost = transport.ring.missing.load();
        auto gap = transport.worstWorkerGapNs.load();
        int target = transport.target;
        transport.reset();
        manager.removeAudioCallback(this);
        size_t unequal = 0;
        float peak = 0;
        for (size_t i = 0; i < capture.samples.size(); i++) {
            auto v = capture.samples[i];
            peak = std::max(peak, std::abs(v.l));
            unequal += v.l != reference[i].l || v.r != reference[i].r;
        }
        printf("target=%d callbacks=%u frames=%u peak=%.8f mismatches=%zu underruns=%llu missing=%llu "
               "driverXRuns=%d maxWorkerGapUs=%.1f\n",
               target, capture.callbacks.load(), capture.written.load(), peak, unequal,
               (unsigned long long)underruns, (unsigned long long)lost, xruns < 0 ? -1 : delta,
               gap / 1000.);
        check(capture.written == capture.samples.size() && peak > 0 && unequal == 0 && underruns == 0 &&
                  delta <= 0,
              "Device verification failed");
    }
    juce::String start() {
        auto e = manager.initialise(0, 2, nullptr, true);
        manager.addAudioCallback(this);
        return e;
    }
    ~Audio() override { manager.removeAudioCallback(this); }
    void audioDeviceAboutToStart(juce::AudioIODevice *d) override {
        transport.format(int(d->getCurrentSampleRate()), d->getCurrentBufferSizeSamples());
    }
    void audioDeviceStopped() override { transport.reset(); }
    void audioDeviceIOCallbackWithContext(const float *const *, int, float *const *out, int channels,
                                          int frames,
                                          const juce::AudioIODeviceCallbackContext &) override {
        auto *capture = probe.load();
        auto before = capture ? transport.ring.tail.load() : 0;
        transport.ring.pull(out, channels, frames);
        if (capture && channels >= 2 && out[0] && out[1] && transport.ring.tail.load() > before) {
            auto start = capture->written.load();
            auto count = std::min<size_t>(frames, capture->samples.size() - start);
            for (size_t i = 0; i < count; i++)
                capture->samples[start + i] = {out[0][i], out[1][i]};
            capture->callbacks++;
            capture->written.store(unsigned(start + count));
        }
    }
};
