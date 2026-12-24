#pragma once
// Live noise modulation. No sample or event player.
struct Quartet : ui::Component, ui::Timer, ui::AudioIODeviceCallback {
    static constexpr int route(int lane, int pass) { return (lane + pass) % 4; }

    ui::AudioDeviceManager device;
    atomic<bool> playing{false};
    atomic<int> cursor{0}, solo{-1}, seek{-1};

    float gains[4] = {};
    ui::TextButton play{"Play"}, reset{"Restart"}, next{"Next swap"};
    array<ui::TextButton, 4> listen;
    const array<string, 4> names = {"Tidal Glass", "Hollow Reed", "Fracture", "Afterglow"};
    const array<C, 4> colors = {C(0xff04796a), C(0xff355dab), C(0xffc04925), C(0xff774598)};

    S problem;
    int visible = -1;
    Quartet(bool test = false) {
        setSize(1100, 710);
        wireMods();
        for (int i = 0; i < 4; i++) {
            auto &b = listen[i];
            b.setButtonText("Solo");
            b.onClick = [this, i] {
                solo = solo == i ? -1 : i;
                timerCallback();
            };
            addAndMakeVisible(b);
        }
        for (auto *b : {&play, &reset, &next})
            addAndMakeVisible(*b);
        play.setColour(ui::TextButton::buttonColourId, teal);
        play.onClick = [this] {
            playing = !playing;
            timerCallback();
        };
        reset.onClick = [this] {
            seek = 0;
            playing = true;
        };
        next.onClick = [this] { seek = (cursor / (8 * sampleRate) + 1) % 4; };
        if (test) {
            resized();
            timerCallback();
            return;
        }
        if (problem.isEmpty())
            problem = device.initialise(0, 2, nullptr, true);
        if (problem.isEmpty())
            device.addAudioCallback(this);
        else
            for (auto *b : {&play, &reset, &next})
                b->setEnabled(false);
        resized();
        timerCallback();
        startTimerHz(30);
    }
    struct Mod {
        ui::Slider depth, rate, smooth;
        ui::TextButton mode;
        atomic<float> width{0}, speed{0}, ms{0};
        atomic<bool> stepped{false};
        atomic<float> meter{0};
        Id rng = 1;
        float a = 0, b = 0, phase = 0, filtered = 0;
        float coeff = 1, inc = 0, range = 0;
        bool hold = false;
        float draw() { return float(randomWord(rng) / 2147483648. - 1.); }
        void refresh() {
            a = draw();
            b = draw();
            phase = 0;
        }
        void sync(int fs) {
            range = width.load();
            inc = speed.load() / fs;
            hold = stepped.load();
            float t = ms.load();
            coeff = t > 0 ? -expm1f(-1000.f / (fs * t)) : 1;
        }
        float tick() {
            float x = hold ? a : lerp(a, b, phase);
            phase += inc;
            if (phase >= 1) {
                phase -= 1;
                a = b;
                b = draw();
            }
            filtered += coeff * (x * range - filtered);
            return filtered;
        }
    };
    array<Mod, 4> mods;
    struct Voice {
        int depth, cutoff, shape, tail, level;
        float baseDepth, baseCutoff, baseShape, baseTail, energy = 0;
        float targets[4]{}, drift[4]{};
    };
    array<Voice, 4> voices;
    atomic<int> cycles{0};
    Id seed = 1;
    void wireMods() {
        seed = Id(ui::Time::getHighResolutionTicks()) | 1u;
        for (int i = 0; i < 4; i++) {
            auto &m = mods[i];
            auto setup = [&](ui::Slider &s, atomic<float> &v, S name, float hi, float lo, float step,
                             float init, S unit) {
                addAndMakeVisible(s);
                s.setTitle("Source " + S(i + 1) + " " + name);
                s.setRange(lo, hi, step);
                s.setSliderStyle(ui::Slider::LinearHorizontal);
                s.setTextBoxStyle(ui::Slider::TextBoxRight, false, 72, 25);
                s.setTextValueSuffix(unit);
                s.setColour(ui::Slider::textBoxTextColourId, ink);
                s.setColour(ui::Slider::textBoxOutlineColourId, line);
                s.setColour(ui::Slider::textBoxBackgroundColourId, white);
                s.setColour(ui::Slider::trackColourId, teal);
                s.setColour(ui::Slider::thumbColourId, ink);
                s.setColour(ui::Slider::backgroundColourId, line);
                s.setValue(init, ui::dontSendNotification);
                v = init;
                s.onValueChange = [&s, &v] { v = float(s.getValue()); };
            };
            setup(m.depth, m.width, "FM deviation", 400, 0, 1, 75 + 85 * i, " Hz");
            setup(m.rate, m.speed, "Noise rate", 6000, 120, 1, 310 + 420 * i, " Hz");
            m.rate.setSkewFactorFromMidPoint(1000);
            setup(m.smooth, m.ms, "Smoothing", 20, 0, .1f, .3f + i * .4f, " ms");
            m.smooth.setSkewFactorFromMidPoint(2);
            m.stepped = i % 2;
            addAndMakeVisible(m.mode);
            m.mode.setButtonText(m.stepped ? "Stepped" : "Continuous");
            m.mode.setColour(ui::TextButton::buttonColourId, ink);
            m.mode.onClick = [&m] {
                m.stepped = !m.stepped;
                m.mode.setButtonText(m.stepped ? "Stepped" : "Continuous");
            };
        }
    }
    void refreshNoise() {
        for (int i = 0; i < 4; i++) {
            auto &m = mods[i];
            m.refresh();
            for (float &v : voices[i].targets)
                v = m.draw();
        }
        ++cycles;
    }
    array<Graph, 4> graphs;
    array<Fish, 4> fish;

    Project project;
    int fs = 48000;
    atomic<int> sampleRate{48000};
    int position = 0;
    void prepare(int rate) {
        fs = rate;
        position = 0;
        cursor = 0;
        sampleRate = fs;

        auto j = J::parse(BinaryData::TidalGlass_shoal);
        project = decode(j);
        auto &panel = j.at("extensions").at("shoalPanel");
        for (int i = 0; i < 4; i++) {
            auto &g = graphs[i];
            g = Graph(project.ins.at(1).expr, fs);
            for (int k = 0; k < 6; k++) {
                auto &spec = panel.at("controls").at(k);
                int leaf = g.nodes.at(g.ids.at(spec.at(0).get<Id>())).args.at(spec.at(2).get<int>());
                g = Graph(nest::replace(g, leaf, panel.at("presets").at(i).at(k + 1).dump()), fs);
            }
            g.prepare(fs, 1, i + 1, 1);
            fish[i] = Fish{};
            auto index = [&](int id, int arg) { return g.nodes.at(g.ids.at(id)).args.at(arg); };
            auto &v = voices[i];
            v = {index(6, 2), index(4, 2), index(12, 0), index(16, 8), g.ids.at(7)};
            v.baseDepth = g.nodes[v.depth].value;
            v.baseCutoff = g.nodes[v.cutoff].value;
            v.baseShape = g.nodes[v.shape].value;
            v.baseTail = g.nodes[v.tail].value;
            // Keep the graph open for steady noise, without a sequence of note triggers.
            g.nodes[v.level].folded = true;
            g.nodes[index(16, 7)].value = 64;
            fish[i].gate = true;
            mods[i].rng = (seed ^ (0x9e3779b9u * (i + 1))) | 1u;
            mods[i].filtered = 0;
        }
        cycles = 0;
        refreshNoise();
    }
    void modulate(int i, int preset) {
        auto &m = mods[i];
        auto &g = graphs[preset];
        auto &v = voices[preset];
        float offset = m.tick();
        g.hornRatio = (440. + offset) * 64 * 96 / (fs * 56.);
        g.keyRatio = 1. + offset / 440.;
        // Low-bandwidth timbre drift is independent of the broadband FM signal.
        auto &source = voices[i];
        if (position % 64 == 0) {
            if (position % (fs / 2) == 0)
                for (float &x : source.targets)
                    x = m.draw();
            float alpha = 64.f / (fs * .18f);
            for (int j = 0; j < 4; j++)
                source.drift[j] += alpha * (source.targets[j] - source.drift[j]);
            g.nodes[v.depth].value = clamp(v.baseDepth + source.drift[0] * 12, 0.f, 100.f);
            g.nodes[v.cutoff].value = clamp(v.baseCutoff * (1 + source.drift[1] * .72f), 2.f, 100.f);
            g.nodes[v.shape].value = clamp(v.baseShape + source.drift[2] * 16, 1.f, 127.f);
            g.nodes[v.tail].value = clamp(v.baseTail * (1 + source.drift[3] * .65f), 20.f, 2000.f);
        }
        float target = .24f + .65f * abs(m.filtered / 400.f);
        v.energy +=
            (target - v.energy) * (target > v.energy ? 70.f : 1000.f / g.nodes[v.tail].value) / fs;
        g.nodes[v.level].value = v.energy;
    }
    void render(float *const *out, int channels, int frames) {
        int phrase = 8 * fs;
        int target = seek.exchange(-1);
        if (target >= 0)
            position = target * phrase;
        for (auto &m : mods)
            m.sync(fs);
        int only = solo.load();
        bool run = playing.load();
        for (int k = 0; k < frames; k++) {
            float left = 0, right = 0;
            if (run) {
                int pass = position / phrase, t = position % phrase;
                for (int i = 0; i < 4; i++) {
                    int preset = route(i, pass);
                    modulate(i, preset);
                    auto s = graphs[preset].process(fs, project, fish[preset],
                                                    [](Id, const string &) { return V{}; });
                    float want = only < 0 || only == i ? 1.f : 0.f;
                    gains[i] += clamp(want - gains[i], -.004f, .004f);
                    left += s.l * gains[i];
                    right += s.r * gains[i];
                }
                float fade = clamp(min(t, phrase - 1 - t) / 256.f, 0.f, 1.f) * project.gain;
                left *= fade;
                right *= fade;
                if (++position == phrase * 4) {
                    position = 0;
                    refreshNoise();
                }
            }
            for (int c = 0; c < channels; c++)
                if (out[c])
                    out[c][k] = clamp(channels == 1 ? (left + right) * .5f
                                      : c == 0      ? left
                                      : c == 1      ? right
                                                    : 0.f,
                                      -1.f, 1.f);
        }
        for (auto &m : mods)
            m.meter = m.filtered;
        cursor = position;
    }
    void verify() {
        prepare(48000);
        Mod testSource;
        testSource.rng = 42;
        testSource.width = 200;
        testSource.speed = 120;
        testSource.stepped = true;
        testSource.refresh();
        testSource.sync(48000);
        float held = testSource.tick();
        for (int k = 0; k < 256; k++)
            check(testSource.tick() == held);
        testSource.stepped = false;
        testSource.sync(48000);
        check(testSource.tick() != held);
        testSource.ms = 10;
        testSource.sync(48000);
        check(testSource.coeff < .01f);
        testSource.width = 0;
        testSource.ms = 0;
        testSource.sync(48000);
        check(testSource.tick() == 0);
        for (int i = 1; i < 4; i++)
            check(mods[i].rng != mods[i - 1].rng);
        playing = true;
        float a[512], b[512];
        float *outs[] = {a, b};
        for (int pass = 0; pass < 4; pass++) {
            float peak = 0;
            for (int j = 0; j < 750; j++) {
                render(outs, 2, 512);
                for (int k = 0; k < 512; k++) {
                    check(isfinite(a[k]) && isfinite(b[k]));
                    peak = max({peak, abs(a[k]), abs(b[k])});
                }
            }
            check(peak > 0 && peak < 1 && position == ((pass + 1) % 4) * 384000);
            printf("Pass %d peak %.5f\n", pass + 1, peak);
        }
        check(cycles == 2);
        playing = false;
        timerCallback();
    }
    ~Quartet() {
        stopTimer();
        device.removeAudioCallback(this);
    }
    void audioDeviceAboutToStart(ui::AudioIODevice *d) override {
        prepare(int(d->getCurrentSampleRate()));
    }
    void audioDeviceStopped() override { playing = false; }
    void audioDeviceIOCallbackWithContext(const float *const *, int, float *const *out, int channels,
                                          int frames,
                                          const ui::AudioIODeviceCallbackContext &) override {
        render(out, channels, frames);
    }
    void timerCallback() override {
        play.setButtonText(playing ? "Pause" : "Play");
        visible = cursor;
        for (int i = 0; i < 4; i++) {
            listen[i].setButtonText(solo == i ? "All" : "Solo");
            listen[i].setColour(ui::TextButton::buttonColourId, solo == i ? teal : ink);
            listen[i].setTitle("Solo source " + S(i + 1));
        }
        repaint();
    }
    // Drawn for 1100 x 710. Columns stretch with the width and rows with the height.
    int across(int x) const { return x * max(1, getWidth()) / 1100; }
    int rowStep() const { return 111 + (getHeight() - 710) / 4; }
    int rowTop(int i) const { return 179 + i * rowStep(); }
    int rowPad() const { return (rowStep() - 111) / 2; }
    void resized() override {
        auto place = [&](ui::Component &c, int x, int y, int w, int h) {
            c.setBounds(across(x), y, across(x + w) - across(x), h);
        };
        place(play, 710, 32, 100, 38);
        place(reset, 820, 32, 100, 38);
        place(next, 930, 32, 134, 38);
        for (int i = 0; i < 4; i++) {
            int y = rowTop(i) + 28 + rowPad();
            auto &m = mods[i];
            place(m.depth, 257, y, 182, 32);
            place(m.rate, 453, y, 182, 32);
            place(m.smooth, 649, y, 180, 32);
            place(m.mode, 846, y, 116, 32);
            place(listen[i], 976, y, 71, 32);
        }
    }
    void paint(ui::Graphics &g) override {
        g.fillAll(paper);
        auto label = [&](S s, int x, int y, int w, float size, C color) {
            g.setColour(color);
            g.setFont(ui::FontOptions(size, ui::Font::bold));
            g.drawFittedText(s, across(x), y, across(x + w) - across(x), 30, ui::Justification::centredLeft, 1);
        };
        int phrase = 8 * sampleRate;
        int pass = (visible / phrase) % 4;
        float part = (visible % phrase) / float(phrase);
        label("Tidal Glass   /   Noise", 36, 23, 520, 28, ink);
        label("FOUR NOISE SOURCES     /     LIVE FREQUENCY MODULATION", 37, 57, 510, 13, teal);
        for (int i = 0; i < 4; i++) {
            int x = 36 + 257 * i;
            g.setColour(i == pass ? ink : line);
            g.fillRect(across(x), 104, across(x + 252) - across(x), 36);
            label("PASS  " + S(i + 1), x + 14, 107, 160, 14, i == pass ? white : ink);
        }
        label("SOURCE    /    PRESET", 54, 147, 192, 13, ink);
        label("FM DEPTH", 265, 147, 170, 13, ink);
        label("NOISE RATE", 461, 147, 170, 13, ink);
        label("SMOOTHING", 657, 147, 170, 13, ink);
        label("MOVEMENT", 846, 147, 142, 13, ink);
        for (int i = 0; i < 4; i++) {
            int y = rowTop(i), tall = rowStep() - 12, idx = route(i, pass);
            auto &m = mods[i];
            g.setColour(white);
            g.fillRect(across(36), y, across(1064) - across(36), tall);
            g.setColour(colors[idx]);
            g.fillRect(across(36), y, 6, tall);
            y += rowPad();
            label("0" + S(i + 1) + "    " + names[idx], 54, y + 12, 200, 19, colors[idx]);
            label("Next   /   " + names[(idx + 1) % 4], 55, y + 48, 200, 14, ink);
            g.setColour(line);
            g.fillRect(across(265), y + 74, across(1046) - across(265), 3);
            int zero = across(655), reach = across(390);
            float v = m.meter.load() / 400.f;
            g.setColour(colors[idx]);
            g.fillRect(zero + min(0, int(v * reach)), y + 73, max(1, int(abs(v) * reach)), 5);
            g.setColour(ink);
            g.fillRect(zero - 1, y + 69, 2, 13);
        }
        label(problem.isEmpty() ? S("Swap in ") + S((1 - part) * 8, 1) + " s     /     Refresh in " +
                                      S((4 - pass - part) * 8, 1) + " s"
                                : problem,
              36, getHeight() - 61, 520, 16, teal);
        label("Adjust depth, rate and smoothing while playing.", 638, getHeight() - 61, 430, 15, ink);
    }
};
struct QuartetWindow : ui::DocumentWindow {
    QuartetWindow(bool test) : DocumentWindow("Tidal Glass Noise", paper, allButtons) {
        setUsingNativeTitleBar(true);
        setContentOwned(new Quartet(test), true);
        setResizable(true, true);
        setResizeLimits(940, 640, 2600, 1700);
        centreWithSize(1100, 710);
        setVisible(true);
    }
    void closeButtonPressed() override { ui::JUCEApplication::quit(); }
};
