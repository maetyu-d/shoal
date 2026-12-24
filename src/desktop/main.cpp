#include <shoal/nesting.hpp>
#include <shoal/replay.hpp>
#include <future>
#include <juce_gui_basics/juce_gui_basics.h>
#include "audio.hpp"
#include <shoal/edit.hpp>
#include <shoal/notes.hpp>
#include <BinaryData.h>
namespace ui = juce;
using namespace shoal;
using R = ui::Rectangle<int>;
using C = ui::Colour;
using S = ui::String;
using K = ui::KeyPress;
const C ink(0xff172524), paper(0xfff4f6f3), teal(0xff04796a), line(0xffdce3df), white(0xffffffff);
struct Style : ui::LookAndFeel_V4 {
    void drawButtonBackground(ui::Graphics &g, ui::Button &b, const C &c, bool hover,
                              bool down) override {
        g.fillAll(down ? c.darker(.15f) : hover ? c.contrasting(.09f) : c);
    }
    ui::Font getTextButtonFont(ui::TextButton &, int) override {
        return ui::Font(ui::FontOptions(14.f));
    }
};
// A bar between two panes. Drag it, double-click to reset, or Tab to it and use the arrows.
struct Divider : ui::Component, ui::SettableTooltipClient {
    bool upright;
    int sign, base = 0;
    ui::Point<int> from;
    function<int()> size;
    function<void(int)> resize; // Zero restores the default.
    Divider(bool upright, int sign, S title) : upright(upright), sign(sign) {
        setTitle(title);
        setTooltip("Drag to resize. Double-click to reset.");
        setMouseCursor(upright ? ui::MouseCursor::LeftRightResizeCursor
                               : ui::MouseCursor::UpDownResizeCursor);
        setRepaintsOnMouseActivity(true);
        setWantsKeyboardFocus(true);
        setMouseClickGrabsKeyboardFocus(false);
    }
    void paint(ui::Graphics &g) override {
        bool lit = isMouseOverOrDragging() || hasKeyboardFocus(false);
        auto r = getLocalBounds();
        g.setColour(lit ? teal : C(0xffb9c5bf));
        g.fillRect(r.withSizeKeepingCentre(upright ? (lit ? 4 : 2) : r.getWidth(),
                                           upright ? r.getHeight() : (lit ? 4 : 2)));
        g.setColour(lit ? teal : C(0xff7f8f88));
        g.fillRoundedRectangle(r.withSizeKeepingCentre(upright ? 6 : 44, upright ? 44 : 6).toFloat(), 3);
    }
    void mouseDown(const ui::MouseEvent &e) override {
        base = size();
        from = e.getScreenPosition();
    }
    void mouseDrag(const ui::MouseEvent &e) override {
        auto d = e.getScreenPosition() - from;
        if (e.mouseWasDraggedSinceMouseDown())
            resize(max(1, base + sign * (upright ? d.x : d.y)));
    }
    void mouseDoubleClick(const ui::MouseEvent &) override { resize(0); }
    bool keyPressed(const K &k) override {
        int code = k.getKeyCode();
        int by = upright ? (code == K::rightKey) - (code == K::leftKey)
                         : (code == K::downKey) - (code == K::upKey);
        if (!by)
            return false;
        resize(max(1, size() + sign * by * 16));
        return true;
    }
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
};
struct Editor : ui::Component, ui::Timer, ui::KeyListener {
    Timeline timeline;
    Style style;
    Audio audio;
    Transport &t = audio.transport;
    J doc = blank(), saved = doc;
    Project p = decode(doc);
    vector<J> undo, redo;
    filesystem::path file;
    unique_ptr<ui::FileChooser> chooser;
    map<string, unique_ptr<ui::TextButton>> buttons;
    vector<string> top = {"File", "Play", "Stop", "Step",  "Event",
                          "Undo", "Redo", "Mute", "PANIC", "Panel"};
    vector<string> tools = {"Note", "Pen",  "Rect", "Fill",  "Erase",  "Pick", "Glyph", "Act",
                            "Fish", "Look", "Select", "Move",  "Copy", "Turn",  "Flip"};
    vector<string> views = {"Canvas", "Nest", "Trace", "Grid"};
    string mode = "Pen", notice = "Blank grid has no wait. Place a . or a wait before Play.", detail,
           live, stats;
    ui::TextEditor entry;
    ui::TextButton apply{"Apply"};
    ui::ComboBox choice;
    int color = 8, cell = 0, sz = 16, ox = 0, oy = 0, start = -1, historyIndex = 0;
    Id selected = 1;
    bool panel = true, drag = false, mono = false;
    R canvas, side;
    vector<Cell> preview;
    struct Swimmer {
        int pos, d, hx, hy;
    };
    vector<Swimmer> moving;
    vector<int> paints;
    vector<Event> events;
    bool trails = false, reduced = false, narrow = false;
    Id filter = 0;
    string remap;
    map<int, string> shortcuts;
    vector<string> recent;
    string lastDescription;
    void remember(const string &path) {
        if (path.empty())
            return;
        erase(recent, path);
        recent.insert(recent.begin(), path);
        if (recent.size() > 8)
            recent.resize(8);
    }
    void palette(bool configure = false) {
        ui::PopupMenu menu;
        auto list = top;
        list.insert(list.end(), tools.begin(), tools.end());
        list.insert(list.end(), views.begin(), views.end());
        for (int i = 0; i < int(list.size()); i++) {
            string name = list[i];
            for (auto &[key, cmd] : shortcuts)
                if (cmd == name)
                    name += "   " + K(key).getTextDescription().toStdString();
            menu.addItem(i + 1, name);
        }
        menu.showMenuAsync(
            ui::PopupMenu::Options().withTargetComponent(this), [this, list, configure](int k) {
                if (!k)
                    return;
                safe([&] {
                    if (configure) {
                        remap = list.at(k - 1);
                        notice = "Press a letter to assign " + remap + " or Escape to cancel";
                        grabKeyboardFocus();
                    } else
                        command(list.at(k - 1));
                });
            });
    }
    void describe() {
        static string colors[] = {"red", "yellow", "green", "cyan", "blue", "magenta"},
                      levels[] = {"dark", "normal", "light"};
        auto a = p.c[cell];
        string label = "Column " + to_string(cell % p.w) + ", row " + to_string(cell / p.w) + ", ";
        label +=
            a.p < 2 ? (a.p ? "black" : "white") : levels[(a.p - 2) / 6] + " " + colors[(a.p - 2) % 6];
        if (a.g != ' ')
            label += ", glyph " + string(1, a.g);
        if (a.action)
            label += ", action " + p.actions.at(a.action).op;
        if (p.label[cell] >= 0) {
            auto &b = p.bodies[p.label[cell]];
            label += ", area " + to_string(b.cells.size()) + ", perimeter " + to_string(b.geo.at("p")) +
                     ", holes " + to_string(b.geo.at("o"));
        }
        if (auto [part, token] = soundAt(cell); part)
            label += ", sound " + p.ins.at(part).name +
                     (token ? ", " + patch::label(shown.at(part).graph, token->node) : "");
        for (auto &[id, f] : p.starts)
            if (f.pos == cell)
                label += ", fish " + to_string(id) + " facing " + headingName(f);
        if (label != lastDescription) {
            lastDescription = label;
            setTitle("Shoal canvas. " + label);
            setDescription(label);
            if (auto *h = getAccessibilityHandler())
                h->notifyAccessibilityEvent(ui::AccessibilityEvent::titleChanged);
        }
    }
    Editor() {
        setLookAndFeel(&style);
        setWantsKeyboardFocus(true);
        addKeyListener(this);
        for (auto list : {top, tools, views})
            for (auto name : list) {
                auto &b = buttons[name];
                b = make_unique<ui::TextButton>(name);
                addAndMakeVisible(*b);
                b->onClick = [this, name] { safe([&] { command(name); }); };
            }
        for (int i = 0; i <= 19; i++) {
            auto &b = buttons["p" + to_string(i)];
            b = make_unique<ui::TextButton>();
            b->setTitle("Paint " + S(i));
            addAndMakeVisible(*b);
            b->onClick = [this, i] { choose(i); };
        }
        addAndMakeVisible(entry);
        entry.setMultiLine(true);
        entry.setReturnKeyStartsNewLine(true);
        entry.setColour(ui::TextEditor::backgroundColourId, white);
        entry.setColour(ui::TextEditor::textColourId, ink);
        entry.setColour(ui::TextEditor::outlineColourId, line);
        entry.setFont(ui::Font(ui::FontOptions(15.f)));
        addAndMakeVisible(apply);
        apply.setColour(ui::TextButton::buttonColourId, teal);
        apply.onClick = [this] { safe([&] { submit(); }); };
        addAndMakeVisible(choice);
        choice.setColour(ui::ComboBox::backgroundColourId, ink);
        choice.onChange = [this] { safe([&] { pick(); }); };
        setupNest();
        setupViews();
        setupPanes();
        setSize(1200, 800);
        refresh();
        t.inspectEnabled = true;
        auto err = audio.start();
        if (err.isNotEmpty())
            notice = err.toStdString();
        startTimerHz(25);
    }
    ~Editor() override {
        stopTimer();
        removeKeyListener(this);
        setLookAndFeel(nullptr);
    }
    template <class F> void safe(F fn) {
        try {
            fn();
        } catch (exception &e) {
            notice = e.what();
            drag = false;
            held.reset();
            preview.clear();
            repaint();
        }
    }
    void confirm(function<void()> fn) {
        if (doc == saved && !unapplied()) {
            fn();
            return;
        }
        ui::AlertWindow::showOkCancelBox(ui::MessageBoxIconType::WarningIcon, "Unsaved changes",
                                         doc == saved ? "Discard the sound edits you have not applied?"
                                                      : "Discard the changes to this project?", "Discard", "Cancel",
                                         this, ui::ModalCallbackFunction::create([this, fn](int r) {
                                             if (r)
                                                 safe(fn);
                                         }));
    }
    // Navigation. A view is what the project is shown as. A part is one instrument and its fish.
    struct Place {
        string mode;
        Id instrument, selected, filter;
        int cell, ox, oy, sz, node, focus;
    };
    // Note editing. The selected note is the one under the cursor cell.
    using Note = notes::Note;
    optional<notes::Lane> held;
    vector<Note> heldNotes;
    Grid heldClear;
    Note grabbed;
    char grip = 0;
    ui::Point<int> grabCell, hover{-1, -1};
    pair<Id, string> namedBy;
    vector<vector<double>> pitches;
    string noteName(const notes::Lane &lane, int h) {
        auto &expr = p.ins.at(lane.part).expr;
        if (namedBy != pair{lane.part, expr}) {
            namedBy = {lane.part, expr};
            pitches = notes::tables(Graph(expr));
        }
        return notes::name(pitches, h);
    }
    string noteLabel(const notes::Lane &lane, const Note &n) {
        auto name = noteName(lane, n.h);
        return (name.empty() ? "Height " + to_string(n.h) : name) + "    step " +
               to_string(n.x - lane.first + 1) + "    length " + to_string(n.len);
    }
    ui::Point<int> gridCell(ui::Point<int> pt) const {
        auto down = [&](int v) { return int(floor(double(v) / sz)); };
        return {down(pt.x - canvas.getX() - 16 + ox), down(pt.y - canvas.getY() - 16 + oy)};
    }
    R noteBox(const notes::Lane &lane, const Note &n) const {
        return box((lane.y - n.h + 1) * p.w + n.x).withSize(n.len * sz, n.h * sz);
    }
    char gripAt(const notes::Lane &lane, const Note &n, ui::Point<int> pt) const {
        auto r = noteBox(lane, n);
        int edge = clamp(sz / 3, 3, 8);
        return pt.x >= r.getRight() - edge              ? 'r'
               : pt.y < r.getY() + edge                 ? 't'
               : pt.x < r.getX() + edge && n.len > 1 ? 'l'
                                                        : 'm';
    }
    optional<pair<notes::Lane, Note>> selectedNote() const {
        auto lane = notes::laneAt(p, cell);
        int k = lane ? notes::noteAt(*lane, cell % p.w, cell / p.w) : -1;
        if (k < 0)
            return {};
        return pair{*lane, lane->notes[k]};
    }
    // The closest arrangement to the one asked for that fits, walking back to where it began.
    bool settle(Note want) {
        want.h = clamp(want.h, 1, held->ceiling);
        auto place = [&](const Note &n) {
            auto v = held->notes;
            if (n.id < 0)
                v.push_back(n);
            else
                v[n.id] = n;
            if (!notes::fits(*held, heldClear, v))
                return false;
            heldNotes = std::move(v);
            return true;
        };
        for (int h : {want.h, grabbed.h}) {
            Note n = want;
            n.h = h;
            for (;;) {
                if (place(n))
                    return true;
                if (n.x == grabbed.x && n.len == grabbed.len)
                    break;
                n.x += (grabbed.x > n.x) - (grabbed.x < n.x);
                n.len += (grabbed.len > n.len) - (grabbed.len < n.len);
            }
        }
        return false;
    }
    void hold(const notes::Lane &lane, const Note &n) {
        held = lane;
        heldClear = notes::cleared(p, lane);
        heldNotes = lane.notes;
        grabbed = n;
    }
    void previewNotes() {
        preview = notes::drawn(*held, heldClear, heldNotes, notes::releaseId(p)).c;
        auto &n = grabbed.id < 0 ? heldNotes.back() : heldNotes[grabbed.id];
        cell = held->y * p.w + n.x;
        notice = p.ins.at(held->part).name + "    " + noteLabel(*held, n);
        repaint();
    }
    void commitNotes() {
        auto lane = *held;
        auto v = heldNotes;
        held.reset();
        drag = false;
        preview.clear();
        if (v == lane.notes)
            return;
        auto said = notice;
        auto j = doc;
        notes::write(j, p, lane, v);
        change(j);
        notice = said;
    }
    void noteDown(ui::Point<int> pt, bool menu) {
        auto at = gridCell(pt);
        auto lane = notes::laneAt(p, cell);
        if (!lane) {
            notice = "No notes here. Click a bar, or the empty space in a row of bars.";
            return;
        }
        int k = notes::noteAt(*lane, at.x, at.y);
        if (menu) {
            if (k >= 0)
                cell = lane->y * p.w + lane->notes[k].x;
            noteMenu();
            return;
        }
        grabCell = at;
        if (k >= 0) {
            hold(*lane, lane->notes[k]);
            grip = gripAt(*lane, grabbed, pt);
        } else {
            auto &like = lane->notes.front();
            hold(*lane, {at.x, 1, lane->y - at.y + 1, like.paint, like.release});
            grip = 'r';
            if (!settle(grabbed)) {
                held.reset();
                notice = "No room for a note here. Leave a free step after each one.";
                return;
            }
        }
        drag = true;
        previewNotes();
    }
    void noteDrag(ui::Point<int> pt) {
        auto at = gridCell(pt);
        Note n = grabbed;
        if (grip == 'r')
            n.len = clamp(at.x - n.x + 1, 1, held->end - n.x);
        else if (grip == 'l') {
            n.x = clamp(at.x, held->first, grabbed.x + grabbed.len - 1);
            n.len = grabbed.x + grabbed.len - n.x;
        } else {
            n.h += grabCell.y - at.y;
            if (grip == 'm')
                n.x = clamp(n.x + at.x - grabCell.x, held->first, held->end - n.len);
        }
        if (settle(n))
            previewNotes();
    }
    void nudge(int dx, int dh, int dlen) {
        auto s = selectedNote();
        if (!s)
            return;
        auto &[lane, n] = *s;
        hold(lane, n);
        Note to = n;
        to.x += dx;
        to.h += dh;
        to.len += dlen;
        auto v = lane.notes;
        v[n.id] = to;
        if (!notes::fits(lane, heldClear, v)) {
            held.reset();
            notice = dh ? "That is as far as this note goes" : "No room. Leave a free step between notes.";
            return;
        }
        heldNotes = v;
        previewNotes();
        commitNotes();
    }
    void deleteNote() {
        auto s = selectedNote();
        check(bool(s), "Select a note first");
        auto &[lane, n] = *s;
        check(lane.notes.size() > 1, "This is the part's only note. Add another before deleting it.");
        hold(lane, n);
        heldNotes.erase(heldNotes.begin() + n.id);
        notice = "Note deleted";
        commitNotes();
    }
    void stepNote(int by) {
        auto lane = notes::laneAt(p, cell);
        if (!lane)
            return;
        int x = cell % p.w;
        const Note *to = nullptr;
        for (auto &n : lane->notes)
            if (by > 0 ? n.x > x && !to : n.x < x)
                to = &n;
        if (!to)
            to = by > 0 ? &lane->notes.front() : &lane->notes.back();
        cell = lane->y * p.w + to->x;
        notice = p.ins.at(lane->part).name + "    " + noteLabel(*lane, *to);
        reveal();
    }
    void noteMenu() {
        ui::PopupMenu menu;
        menu.addItem(1, "Delete note", bool(selectedNote()));
        menu.addItem(2, "Open this part's sound");
        menu.addItem(3, "Inspect cell");
        menu.showMenuAsync(ui::PopupMenu::Options(), [this](int k) {
            safe([&] {
                if (k == 1)
                    deleteNote();
                else if (k)
                    command(k == 2 ? "Nest" : "Look");
            });
        });
    }
    bool noteKey(int key, ui::ModifierKeys mods) {
        if (key == K::deleteKey || key == K::backspaceKey)
            deleteNote();
        else if (key == ',' || key == '.')
            stepNote(key == '.' ? 1 : -1);
        else if (key == 'X') {
            if (selectedNote())
                return true;
            noteDown(box(cell).getCentre(), false);
            if (held)
                commitNotes();
        } else {
            int dx = (key == K::rightKey) - (key == K::leftKey), dh = (key == K::upKey) - (key == K::downKey);
            // Without a note under it, or with Alt held, the arrows move the cursor.
            if ((!dx && !dh) || mods.isAltDown() || !selectedNote())
                return false;
            nudge(mods.isShiftDown() ? 0 : dx, dh, mods.isShiftDown() ? dx : 0);
        }
        repaint();
        return true;
    }
    void mouseMove(const ui::MouseEvent &e) override {
        auto cursor = ui::MouseCursor::NormalCursor;
        auto old = hover;
        hover = {-1, -1};
        if (mode == "Note" && index(e.getPosition()) >= 0) {
            hover = gridCell(e.getPosition());
            if (auto lane = notes::laneAt(p, index(e.getPosition()))) {
                int k = notes::noteAt(*lane, hover.x, hover.y);
                char g = k < 0 ? 0 : gripAt(*lane, lane->notes[k], e.getPosition());
                cursor = !g                       ? ui::MouseCursor::CrosshairCursor
                         : g == 't'               ? ui::MouseCursor::UpDownResizeCursor
                         : g == 'r' || g == 'l' ? ui::MouseCursor::LeftRightResizeCursor
                                                  : ui::MouseCursor::DraggingHandCursor;
            }
        }
        setMouseCursor(cursor);
        if (hover != old)
            repaint();
    }
    void drawNotes(ui::Graphics &g) {
        auto lane = held ? held : notes::laneAt(p, cell);
        if (!lane)
            return;
        auto &list = held ? heldNotes : lane->notes;
        auto band = box((lane->y - lane->ceiling + 1) * p.w + lane->first)
                        .withSize((lane->end - lane->first) * sz, lane->ceiling * sz);
        g.setColour(teal.withAlpha(.07f));
        g.fillRect(band);
        auto label = [&](const Note &n) {
            auto name = noteName(*lane, n.h);
            return name.empty() ? to_string(n.h) : name;
        };
        const Note *picked = nullptr;
        for (auto &n : list) {
            auto r = noteBox(*lane, n);
            auto s = label(n);
            if (!pitches.empty() && r.getHeight() >= 12 && r.getWidth() >= 6 + 8 * int(s.size())) {
                g.setColour(C(0xff000000 | rgb(n.paint)).contrasting());
                g.setFont(ui::FontOptions(12.f, ui::Font::bold));
                g.drawText(s, r.withHeight(14), ui::Justification::centred);
            }
            if (lane->y * p.w + n.x == cell || notes::noteAt(*lane, cell % p.w, cell / p.w) == n.id && !held)
                picked = &n;
        }
        if (!picked)
            return;
        auto r = noteBox(*lane, *picked);
        g.setColour(ink);
        g.drawRect(r.expanded(2), 2);
        auto s = label(*picked);
        R tag(r.getX() - 2, r.getY() - 23, 14 + 8 * int(s.size()), 19);
        tag = tag.constrainedWithin(canvas);
        g.fillRect(tag);
        g.setColour(white);
        g.setFont(ui::FontOptions(13.f, ui::Font::bold));
        g.drawText(s, tag, ui::Justification::centred);
    }
    // Pane sizes the user chose. Zero means the default. Layout clamps them to the window.
    int wantSide = 0, wantBodies = 0, wantText = 0, textHeight = 136;
    R canvasHead, bodiesPane;
    Divider sideDivider{true, -1, "Side panel width"}, bodiesDivider{false, -1, "Bodies height"},
        textDivider{false, 1, "Expression height"};
    static constexpr int headHeight = 32;
    int inner() const { return side.getWidth() - 32; }
    bool showsPaint() const {
        return mode != "Nest" && mode != "Note" && mode != "Trace" && mode != "Grid";
    }
    int fieldTop() const { return (showsPaint() ? 210 : 90) + strip; }
    void layoutPanes(int rail, int w, int h) {
        int top = 48 + strip, tall = h - 76 - strip, room = w - rail - 12;
        int width = clamp(wantSide ? wantSide : 288, 264, max(264, min(760, room - 340)));
        side = {w - 4 - width, top, width, tall};
        canvas = {rail, top, panel ? room - width : w - rail - 4, tall};
        sideDivider.setVisible(panel);
        sideDivider.setBounds(side.getX() - 8, top, 8, tall);
        bool nest = mode == "Nest", bodies = nest && !p.bodies.empty();
        canvasHead = canvas.withHeight(headHeight);
        if (!nest)
            canvas.removeFromTop(headHeight);
        int strips = clamp(wantBodies ? wantBodies : 92, 26, max(26, canvas.getHeight() / 2));
        bodiesPane = bodies ? canvas.withTop(canvas.getBottom() - strips) : R();
        bodiesDivider.setVisible(bodies);
        bodiesDivider.setBounds(canvas.getX(), bodiesPane.getY() - 8, canvas.getWidth(), 8);
        // Below the text sit the selection controls and at least 50 of help.
        int spare = side.getBottom() - (602 + strip);
        textHeight = wantText ? clamp(wantText, 60, max(60, 136 + spare))
                              : clamp(136 + spare - 40, min(136, 136 + spare), 280);
        textDivider.setVisible(nest && panel);
        textDivider.setBounds(side.getX() + 16, 222 + strip + textHeight + 1, inner(), 8);
    }
    void setupPanes() {
        auto wire = [this](Divider &d, int &want, function<int()> size) {
            addAndMakeVisible(d);
            d.size = size;
            d.resize = [this, &want, size](int v) {
                want = v;
                resized();
                if (v)
                    want = size(); // Stop at the limit rather than remembering how far past it.
                repaint();
            };
        };
        wire(sideDivider, wantSide, [this] { return side.getWidth(); });
        wire(bodiesDivider, wantBodies, [this] { return bodiesPane.getHeight(); });
        wire(textDivider, wantText, [this] { return textHeight; });
    }
    void resetPanes() {
        wantSide = wantBodies = wantText = 0;
        panel = true;
        resized();
        repaint();
        notice = "Panel sizes reset";
    }
    void head(ui::Graphics &g, R r) const {
        g.setColour(C(0xffe3ebe6));
        g.fillRect(r);
        g.setColour(C(0xffb9c5bf));
        g.fillRect(r.withTop(r.getBottom() - 1));
    }
    void frame(ui::Graphics &g, R r) const {
        g.setColour(C(0xffb9c5bf));
        g.drawRect(r);
    }
    // Sounds on the grid. Layouts are cached until an instrument's text or place changes.
    struct Shown {
        string expr;
        Graph graph;
        patch::Placed placed;
        vector<char> tunable;
    };
    map<Id, Shown> shown;
    map<pair<Id, int>, float> tuned;
    struct Knob {
        Id part = 0;
        int node = -1;
        ui::Point<int> from;
        double start = 0, wanted = 0;
        bool whole = false, moved = false, merged = false, waiting = false;
    } knob;
    Id movingSound = 0;
    int movingFrom = 0, movingTo = -1;
    void syncShown() {
        erase_if(shown, [&](auto &s) { return !p.ins.count(s.first) || p.ins.at(s.first).patch < 0; });
        for (auto &[id, z] : p.ins) {
            if (z.patch < 0)
                continue;
            auto it = shown.find(id);
            if (it != shown.end() && it->second.expr == z.expr && it->second.placed.cell == z.patch)
                continue;
            Shown s{z.expr, Graph(z.expr), {}, {}};
            s.placed = patch::place(s.graph, z.patch, p.w);
            for (int i = 0; i < int(s.graph.nodes.size()); i++)
                s.tunable.push_back(patch::tunable(s.graph, i));
            shown.insert_or_assign(id, std::move(s));
        }
    }
    // The part whose sound covers a cell, and the word or number there.
    pair<Id, const patch::Token *> soundAt(int i) const {
        for (auto &[id, s] : shown)
            if (s.placed.covers(p.w, i))
                return {id, s.placed.at(p.w, i)};
        return {0, nullptr};
    }
    bool soundMode() const { return mode == "Look" || mode == "Note"; }
    static string numberText(double v, bool whole) {
        if (whole)
            return to_string(int64_t(llround(v)));
        double size = max(abs(v), 1e-4);
        int places = clamp(3 - int(floor(log10(size))), 0, 6);
        auto s = S(v, places);
        if (places)
            s = s.trimCharactersAtEnd("0").trimCharactersAtEnd(".");
        return s == "-0" || s.isEmpty() ? "0" : s.toStdString();
    }
    void setNumber(Id part, int node, double v, bool whole, bool merge) {
        auto &s = shown.at(part);
        auto text = numberText(v, whole);
        auto next = nest::replace(s.graph, node, text);
        J j = doc;
        for (auto &z : j["instruments"])
            if (z.at("id") == part)
                z["expr"] = Graph(next).source;
        string said = p.ins.at(part).name + "    " + nest::slot(s.graph, node) + "    " + text;
        change(j, 0, true, merge);
        syncShown();
        notice = said + "    /    Undo restores it";
    }
    bool soundDown(int i, ui::Point<int> pt, int clicks) {
        auto [part, token] = soundAt(i);
        if (!part)
            return false;
        cell = i;
        auto &s = shown.at(part);
        if (clicks == 2) {
            int node = token ? token->node : 0;
            command("Nest");
            if (mode == "Nest" && instrument == part && validText)
                selectNode(node);
            return true;
        }
        if (i / p.w == s.placed.cell / p.w) {
            movingSound = part;
            movingFrom = i;
            movingTo = -1;
            notice = p.ins.at(part).name + "    /    Drag the title to move this sound. Double-click to open it.";
        } else if (token && token->kind == 'v') {
            auto &n = s.graph.nodes[token->node];
            knob = {part, token->node, pt, n.value, n.value};
            knob.whole = n.text.find('.') == string::npos && abs(n.value) >= 1;
            notice = p.ins.at(part).name + "    " + nest::slot(s.graph, token->node) + "    " + n.text +
                     "    /    Drag up or down to change it";
        } else
            notice = p.ins.at(part).name + (token ? "    " + patch::label(s.graph, token->node) : "") +
                     "    /    Double-click to open it";
        if (mode == "Look")
            refresh();
        repaint();
        return true;
    }
    void soundDrag(ui::Point<int> pt, bool fine) {
        if (movingSound) {
            auto to = gridCell(pt);
            int x = clamp(p.ins.at(movingSound).patch % p.w + to.x - movingFrom % p.w, 0, p.w - 1),
                y = clamp(p.ins.at(movingSound).patch / p.w + to.y - movingFrom / p.w, 0, p.h - 1);
            movingTo = y * p.w + x;
            repaint();
            return;
        }
        double up = (knob.from.y - pt.y) * (fine ? .1 : 1.);
        knob.moved |= abs(knob.from.y - pt.y) > 2;
        if (!knob.moved)
            return;
        // Whole numbers step. Others scale, so 0.004 and 4000 are equally easy to set.
        knob.wanted = knob.whole ? knob.start + round(up / 4)
                      : knob.start ? knob.start * pow(2., up / 80)
                                   : up / 200;
        knob.waiting = true;
    }
    void soundTick() {
        if (!knob.waiting)
            return;
        knob.waiting = false;
        bool merge = knob.merged;
        auto before = undo.size();
        safe([&] { setNumber(knob.part, knob.node, knob.wanted, knob.whole, merge); });
        knob.merged |= undo.size() > before;
    }
    void soundUp() {
        if (movingSound && movingTo >= 0 && movingTo != p.ins.at(movingSound).patch) {
            J j = doc;
            for (auto &z : j["instruments"])
                if (z.at("id") == movingSound)
                    z["patch"] = {movingTo % p.w, movingTo / p.w};
            change(j);
            syncShown();
        }
        movingSound = 0;
        soundTick();
        knob = {};
        repaint();
    }
    bool nudgeNumber(int by) {
        auto [part, token] = soundAt(cell);
        if (!part || !token || token->kind != 'v')
            return false;
        auto &n = shown.at(part).graph.nodes[token->node];
        bool whole = n.text.find('.') == string::npos && abs(n.value) >= 1;
        setNumber(part, token->node, whole ? n.value + by : n.value ? n.value * (1 + .05 * by) : .01 * by, whole,
                  false);
        return true;
    }
    void placeSounds(bool on) {
        J j = doc;
        int count = 0;
        if (on)
            count = showSounds(j);
        else
            for (auto &z : j["instruments"])
                count += int(z.erase("patch"));
        check(count > 0, on ? "Every sound is already on the grid" : "No sounds are on the grid");
        bool grew = j["grid"]["width"] != doc["grid"]["width"] || j["grid"]["height"] != doc["grid"]["height"];
        change(j);
        syncShown();
        command("Canvas");
        if (grew)
            fit();
        notice = on ? to_string(count) + " sounds placed. Drag a number up or down to change it."
                    : "Sounds taken off the grid. Nest still opens them.";
    }
    void drawSounds(ui::Graphics &g) {
        auto clip = g.getClipBounds();
        for (auto &[id, s] : shown) {
            int home = movingSound == id && movingTo >= 0 ? movingTo : s.placed.cell;
            auto at = [&](int x, int y, int w) {
                auto r = box(home);
                return R(r.getX() + x * sz, r.getY() + y * sz, w * sz, sz);
            };
            auto &plan = s.placed.plan;
            auto all = at(0, 0, plan.w).withHeight(plan.h * sz);
            if (!all.intersects(clip))
                continue;
            C tint = teal;
            if (int a = p.ins.at(id).anchor; a >= 0)
                tint = C(0xff000000 | rgb(p.c[a].p));
            g.setColour(tint.withAlpha(.07f));
            g.fillRect(all);
            auto title = at(0, 0, plan.w);
            g.setColour(tint);
            g.fillRect(title);
            float size = clamp(sz * .78f, 7.f, 18.f);
            bool words = sz >= 9;
            if (sz >= 9) {
                g.setColour(tint.contrasting());
                g.setFont(ui::FontOptions(max(size, 8.f), ui::Font::bold));
                g.drawText(S::fromUTF8(p.ins.at(id).name.c_str()), title.reduced(3, 0),
                           ui::Justification::centredLeft);
            }
            for (auto &t : plan.tokens) {
                auto r = at(t.x, t.y, t.w);
                if (!r.intersects(clip))
                    continue;
                auto accent = nodeColour(s.graph, t.node);
                auto live = tuned.find({id, t.node});
                if (sz >= 6)
                    r = r.reduced(0, 0).withTrimmedRight(1).withTrimmedBottom(1);
                bool held = knob.part == id && knob.node == t.node;
                g.setColour(t.kind == 'o'   ? accent
                            : t.kind == 'v' ? (live != tuned.end() ? C(0xffffd24a)
                                               : held             ? C(0xffb8e8d7)
                                               : s.tunable[t.node] ? white
                                                                   : C(0xffeceeec))
                            : t.kind == '+' ? accent.withAlpha(.45f)
                                            : accent.withAlpha(.16f));
                g.fillRect(r);
                if (t.kind == 'v' && sz >= 6) {
                    g.setColour(ink.withAlpha(.25f));
                    g.drawRect(r);
                }
                if (!words || t.kind == '+')
                    continue;
                g.setColour(t.kind == 'o' ? white : ink);
                g.setFont(ui::FontOptions(size, t.kind == 'o' ? ui::Font::bold : ui::Font::plain));
                auto text = live != tuned.end() ? S(numberText(live->second, false))
                                                : S(patch::label(s.graph, t.node));
                g.drawFittedText(text, r.reduced(2, 0),
                                 t.kind == 'o' ? ui::Justification::centredLeft : ui::Justification::centred, 1,
                                 .55f);
            }
            g.setColour(tint);
            g.drawRect(all);
            if (sz >= 4 && sz < 9) { // Too small for words in cells, so the name gets a tab of its own.
                auto name = S::fromUTF8(p.ins.at(id).name.c_str());
                ui::Font font(ui::FontOptions(11.f, ui::Font::bold));
                int wide = min(all.getWidth(), ui::GlyphArrangement::getStringWidthInt(font, name) + 10);
                R tab(all.getRight() - wide, all.getY(), wide, 15);
                g.fillRect(tab);
                g.setColour(tint.contrasting());
                g.setFont(font);
                g.drawText(name, tab, ui::Justification::centred);
            }
        }
        // Instructions laid over a sound stay visible.
        for (auto &[id, s] : shown)
            for (int y = 0; y < s.placed.plan.h; y++)
                for (int x = 0; x < s.placed.plan.w; x++) {
                    int i = p.at(s.placed.cell % p.w + x, s.placed.cell / p.w + y, false);
                    if (i >= 0 && p.c[i].action) {
                        g.setColour(C(0xffdb5a22));
                        g.drawRect(box(i), max(1, sz / 8));
                    }
                }
    }
    // Aiming. The Fish tool places a fish and points it at the cell the drag ends on.
    Start aimed;
    int aimFrom = -1;
    static string headingName(int d, int hx, int hy) {
        auto j = headingJson(d, hx, hy);
        return j.is_string() ? j.get<string>() : to_string(hx) + "," + to_string(hy);
    }
    static string headingName(const Start &s) { return headingName(s.d, s.hx, s.hy); }
    static float headingAngle(int d, int hx, int hy) {
        return hx ? atan2(float(hy), float(hx)) : d * ui::MathConstants<float>::halfPi;
    }
    // Choice IDs: 1 to 4 for E S W N, 5 removes, 6 to 9 for the diagonals, 10 for any other angle.
    static int headingChoice(const Start &s) {
        if (!s.hx)
            return 1 + s.d;
        for (int i = 0; i < 4; i++)
            if (diagonals[i].second == pair{s.hx, s.hy})
                return 6 + i;
        return 10;
    }
    void listHeadings() {
        choice.clear(ui::dontSendNotification);
        int order[] = {1, 6, 2, 7, 3, 8, 4, 9};
        for (int id : order)
            choice.addItem(S("Face ") + (id < 5 ? S::charToString(dirs[id - 1]) : S(diagonals[id - 6].first)),
                           id);
        if (headingChoice(aimed) == 10)
            choice.addItem("Face " + S(headingName(aimed)) + "   " +
                               S(int(lround(headingAngle(aimed.d, aimed.hx, aimed.hy) * 180 /
                                            ui::MathConstants<float>::pi))) +
                               S::fromUTF8("\u00b0"),
                           10);
        choice.addItem("Remove ID", 5);
        choice.setSelectedId(headingChoice(aimed), ui::dontSendNotification);
    }
    void takeHeading() {
        int k = choice.getSelectedId();
        if (k >= 1 && k <= 4)
            aimed.face(k - 1);
        else if (k >= 6 && k <= 9)
            aimed.aim(diagonals[k - 6].second.first, diagonals[k - 6].second.second);
    }
    void aimAt(int dx, int dy) {
        if (!dx && !dy)
            return;
        aimed.aim(clamp(dx, -512, 512), clamp(dy, -512, 512));
        listHeadings();
        notice = "Heading " + headingName(aimed) + "    /    one step each beat unit along the longer side";
        repaint();
    }
    void aimDown(int i) {
        aimFrom = i;
        for (auto &[id, f] : p.starts)
            if (f.pos == i && id != selected && !(p.starts.count(selected) && p.starts.at(selected).pos == i)) {
                selected = id;
                refresh();
                break;
            }
    }
    void aimUp(int i) {
        bool existing = p.starts.count(selected) && p.starts.at(selected).pos == aimFrom, turned = i != aimFrom;
        cell = aimFrom;
        aimFrom = -1;
        if (!existing || turned)
            safe([&] { submit(); });
        else
            notice = "Fish " + to_string(selected) + " selected. Drag from it to aim.";
        repaint();
    }
    // The cells ahead of a start, up to the first thing that could turn it.
    void drawCourse(ui::Graphics &g, Start f) {
        g.setColour(teal);
        int at = f.pos;
        for (int k = 0; k < 200; k++) {
            at = f.ahead(p, at);
            if (at < 0 || p.c[at].p == 1 || at == f.pos)
                break;
            g.fillEllipse(box(at).toFloat().withSizeKeepingCentre(5, 5));
            if (string("><v^/\\?_|@#").find(p.c[at].g) != string::npos ||
                (p.c[at].action && p.actions.at(p.c[at].action).op == "heading"))
                break;
        }
    }
    struct Draft {
        S text, name;
        bool anchored;
        int cell;
    };
    static constexpr int strip = 36;
    vector<Place> behind, ahead;
    map<Id, Draft> drafts;
    string tool = "Look", partList;
    int canvasCell = 0;
    ui::TextButton backButton{"<"}, forwardButton{">"}, fitButton{"Fit"}, priorPart{"<"}, nextPart{">"};
    ui::ComboBox parts;
    ui::TooltipWindow tips{this};
    string view(const string &m) const {
        return m == "Nest" || m == "Trace" || m == "Grid" ? m : "Canvas";
    }
    Id partAt(int i) const {
        if (auto part = soundAt(i).first)
            return part;
        int b = p.label[i];
        if (b >= 0 && p.bodies[b].anchor)
            return p.bodies[b].anchor;
        for (auto &[id, f] : p.starts)
            if (f.pos == i && f.ins)
                return f.ins;
        if (auto lane = notes::laneAt(p, i))
            return lane->part;
        // Elsewhere an unanchored shape belongs to a part when only that part's anchor shares its paint.
        Id found = 0;
        if (p.c[i].p >= 2)
            for (auto &[id, z] : p.ins)
                if (z.anchor >= 0 && p.c[z.anchor].p == p.c[i].p) {
                    if (found)
                        return 0;
                    found = id;
                }
        return found;
    }
    Id fishOf(Id part) const {
        for (auto &[id, f] : p.starts)
            if (f.ins == part)
                return id;
        return 0;
    }
    Id currentPart() const {
        if (mode == "Nest")
            return instrument;
        if (mode == "Trace")
            return filter && p.starts.count(filter) ? p.starts.at(filter).ins : 0;
        return partAt(cell);
    }
    bool edited() const {
        if (mode != "Nest")
            return false;
        auto it = p.ins.find(instrument);
        bool known = it != p.ins.end();
        return entry.getText() != S(known ? it->second.expr : nest::voices.front().second) ||
               identifier.getText() != S(to_string(instrument) + " " + (known ? it->second.name : "Voice")) ||
               anchored.getToggleState() != (known && it->second.anchor >= 0);
    }
    bool unapplied() const { return !drafts.empty() || edited(); }
    Place here() const {
        return {mode, instrument, selected, filter, cell, ox, oy, sz, node, focusNode};
    }
    void leave() {
        if (pendingDial >= 0)
            commitDial(pendingDial);
        drag = false;
        held.reset();
        aimFrom = -1;
        knob = {};
        movingSound = 0;
        preview.clear();
        if (mode == "Nest") {
            if (edited())
                drafts[instrument] = {entry.getText(), identifier.getText(), anchored.getToggleState(),
                                      cell};
            else
                drafts.erase(instrument);
        }
        behind.push_back(here());
        if (behind.size() > 100)
            behind.erase(behind.begin());
        ahead.clear();
    }
    void openDraft() {
        auto it = drafts.find(instrument);
        if (mode != "Nest" || it == drafts.end())
            return;
        auto d = it->second;
        drafts.erase(it);
        identifier.setText(d.name, false);
        anchored.setToggleState(d.anchored, ui::dontSendNotification);
        cell = min(d.cell, p.w * p.h - 1);
        entry.setText(d.text, false);
        parseTree();
        if (validText)
            notice = "Your unapplied edit is back. Apply keeps it. Revert discards it.";
    }
    void enter(const string &next) {
        if (view(next) == view(mode)) {
            mode = next;
            return;
        }
        leave();
        bool fromNest = mode == "Nest";
        if (view(mode) == "Canvas") {
            tool = mode;
            canvasCell = cell;
        }
        mode = next;
        if (mode == "Nest")
            return;
        resized();
        if (fromNest)
            notice = drafts.count(instrument) ? "Your sound edit is kept but not applied. Open Nest to finish it."
                     : view(mode) == "Canvas" ? "Double-click a painted shape to open its sound."
                                              : "";
        // Return to the same cell unless another part was opened meanwhile.
        if (fromNest && canvasCell < p.w * p.h && partAt(canvasCell) == instrument)
            cell = canvasCell;
        reveal();
    }
    void reveal() {
        if (canvas.reduced(8).contains(box(cell)))
            return;
        ox = max(0, cell % p.w * sz - canvas.getWidth() / 2);
        oy = max(0, cell / p.w * sz - canvas.getHeight() / 2);
    }
    void fit() {
        ox = oy = 0;
        sz = clamp(min((canvas.getWidth() - 32) / p.w, (canvas.getHeight() - 32) / p.h), 3, 96);
        repaint();
    }
    void openPart(Id part) {
        if (part == currentPart() && (part || mode != "Trace"))
            return;
        leave();
        if (mode == "Nest")
            instrument = part;
        else {
            Id f = part ? fishOf(part) : 0;
            if (f)
                selected = f;
            if (mode == "Trace") {
                filter = f;
                historyIndex = 0;
            }
            if (p.ins.count(part) && p.ins.at(part).anchor >= 0)
                cell = p.ins.at(part).anchor;
            else if (f)
                cell = p.starts.at(f).pos;
            else if (part)
                notice = "This part has no place on the canvas yet. Open Nest to anchor it.";
            reveal();
        }
        refresh();
        openDraft();
        grabKeyboardFocus();
    }
    void stepPart(int by) {
        if (p.ins.empty())
            return;
        vector<Id> ids;
        for (auto &[id, z] : p.ins)
            ids.push_back(id);
        auto at = find(ids.begin(), ids.end(), currentPart());
        int n = int(ids.size()), i = int(at - ids.begin());
        openPart(ids[at == ids.end() ? (by > 0 ? 0 : n - 1) : mod(i + by, n)]);
    }
    void travel(bool back) {
        auto &from = back ? behind : ahead, &to = back ? ahead : behind;
        if (from.empty())
            return;
        auto q = from.back();
        from.pop_back();
        // Leaving records a step. Here the step belongs on the other list instead.
        auto keepBehind = behind, keepAhead = ahead;
        leave();
        auto now = behind.back();
        behind = std::move(keepBehind);
        ahead = std::move(keepAhead);
        to.push_back(now);
        mode = q.mode;
        instrument = q.instrument;
        selected = q.selected;
        filter = q.filter;
        cell = min(q.cell, p.w * p.h - 1);
        ox = q.ox;
        oy = q.oy;
        sz = q.sz;
        refresh();
        openDraft();
        if (mode == "Nest" && validText && q.node >= 0 && q.node < int(candidate.nodes.size()) &&
            q.focus < int(candidate.nodes.size())) {
            focusNode = q.focus;
            selectNode(q.node);
        }
        grabKeyboardFocus();
        repaint();
    }
    void setupViews() {
        const S mod = K('1', ui::ModifierKeys::commandModifier, 0).getTextDescription().dropLastCharacters(1);
        buttons["Grid"]->setButtonText("Grid setup");
        const char *about[] = {"Paint, notes and fish", "The sound of this part", "What each fish did",
                               "Size, tempo and gain"};
        for (int i = 0; i < 4; i++)
            buttons[views[i]]->setTooltip(S(about[i]) + "   " + mod + S(i + 1));
        auto wire = [&](ui::TextButton &b, S title, S key, function<void()> fn) {
            addAndMakeVisible(b);
            b.setTitle(title);
            b.setTooltip(title + "   " + key);
            b.setColour(ui::TextButton::buttonColourId, white);
            b.setColour(ui::TextButton::textColourOffId, ink);
            b.onClick = [this, fn] { safe(fn); };
        };
        wire(backButton, "Back", mod + "[", [this] { travel(true); });
        wire(forwardButton, "Forward", mod + "]", [this] { travel(false); });
        wire(fitButton, "Fit the whole grid", "0", [this] { fit(); });
        wire(priorPart, "Previous part", mod + "Up", [this] { stepPart(-1); });
        wire(nextPart, "Next part", mod + "Down", [this] { stepPart(1); });
        addAndMakeVisible(parts);
        parts.setTitle("Part");
        parts.setTooltip("Show another part in this view");
        parts.setColour(ui::ComboBox::backgroundColourId, ink);
        parts.onChange = [this] {
            safe([&] {
                int k = parts.getSelectedId();
                if (k == 1)
                    openPart(0);
                else if (k > 1 && k - 2 < int(p.ins.size()))
                    openPart(next(p.ins.begin(), k - 2)->first);
            });
        };
    }
    void syncViews() {
        backButton.setEnabled(!behind.empty());
        forwardButton.setEnabled(!ahead.empty());
        fitButton.setEnabled(mode != "Nest");
        priorPart.setEnabled(!p.ins.empty());
        nextPart.setEnabled(!p.ins.empty());
        parts.setEnabled(!p.ins.empty());
        if (parts.isPopupActive())
            return;
        vector<string> names;
        string all = mode;
        for (auto &[id, z] : p.ins) {
            bool draft = drafts.count(id) || (id == instrument && edited());
            names.push_back(to_string(id) + "   " + z.name + (draft ? "  (not applied)" : ""));
            all += "\n" + names.back();
        }
        if (all != partList) {
            partList = all;
            parts.clear(ui::dontSendNotification);
            if (mode == "Trace")
                parts.addItem("All parts", 1);
            int k = 1;
            for (auto &name : names)
                parts.addItem(S::fromUTF8(name.c_str()), ++k);
        }
        Id now = currentPart();
        parts.setTextWhenNothingSelected(p.ins.empty() ? "No parts yet"
                                         : mode == "Nest" ? "New part"
                                                          : "Choose a part");
        parts.setSelectedId(p.ins.count(now) ? 2 + int(distance(p.ins.begin(), p.ins.find(now)))
                            : mode == "Trace" && !filter ? 1
                                                         : 0,
                            ui::dontSendNotification);
    }
    Id instrument = 1;
    Graph candidate;
    vector<pair<R, int>> boxes;
    int node = -1, sourceNode = -1;
    ui::TextEditor operand, identifier;
    ui::TextButton replaceNode{"Replace"}, swapNode{"Pick up"};
    ui::ToggleButton anchored{"Anchor here"};
    vector<pair<R, int>> chips;
    int draggedBody = -1, bodyPage = 0, previewNode = -1;
    bool validDrop = false;
    int bodyHit(ui::Point<int> pt) const {
        for (auto &[r, index] : chips)
            if (r.contains(pt))
                return index;
        return -1;
    }
    void addBodyProperty(int i, int bodyIndex, int option) {
        check(i > 0 && bodyIndex >= 0 && bodyIndex < int(p.bodies.size()),
              "Choose an argument and a painted body");
        static const string fields[] = {"a", "w", "h", "p", "o", "n"};
        auto &body = p.bodies.at(bodyIndex);
        int anchor = body.cells.front();
        auto field = fields[option % 6];
        selectNode(i);
        string next = option < 6 ? "(anchor " + to_string(anchor % p.w) + " " +
                                       to_string(anchor / p.w) + " " + field + ")"
                                 : to_string(body.geo.at(field));
        operand.setText(next, false);
        replaceSelected();
    }
    void propertyMenu(int i, int bodyIndex) {
        if (i <= 0 || bodyIndex < 0) {
            notice = "Select an argument before choosing a body";
            return;
        }
        ui::PopupMenu menu;
        string labels[] = {"area", "width", "height", "perimeter", "holes", "neighbours"};
        for (int k = 0; k < 12; k++) {
            if (k == 6)
                menu.addSeparator();
            menu.addItem(k + 1, (k < 6 ? "Replace with live " : "Copy current ") + labels[k % 6]);
        }
        auto original = candidate.source;
        menu.showMenuAsync(ui::PopupMenu::Options(), [this, i, bodyIndex, original](int choice) {
            if (choice && mode == "Nest" && original == candidate.source)
                safe([&] { addBodyProperty(i, bodyIndex, choice - 1); });
        });
    }
    void drawBodies(ui::Graphics &g) {
        chips.clear();
        if (p.bodies.empty())
            return;
        auto area = bodiesPane;
        g.setColour(white);
        g.fillRect(area);
        auto title = area.removeFromTop(26);
        head(g, title);
        area = area.reduced(8, 2);
        int across = max(1, area.getWidth() / 125), rows = area.getHeight() / 60,
            count = max(1, across * rows);
        bodyPage = clamp(bodyPage, 0, max(0, (int(p.bodies.size()) - 1) / count));
        int end = min(int(p.bodies.size()), count * (bodyPage + 1));
        g.setColour(teal);
        g.setFont(13.f);
        g.drawText("BODIES", title.reduced(12, 0), ui::Justification::centredLeft);
        g.setColour(ink);
        g.drawFittedText(rows ? "Drag one onto an input.   " + S(bodyPage * count + 1) + " to " + S(end) +
                                    " of " + S(int(p.bodies.size())) + (count < int(p.bodies.size())
                                                                             ? ".   Scroll for more"
                                                                             : "")
                              : S("Drag the divider up to show ") + S(int(p.bodies.size())) + " bodies",
                         title.reduced(12, 0).withTrimmedLeft(80), ui::Justification::centredRight, 1);
        if (!rows)
            return;
        for (int k = bodyPage * count; k < end; k++) {
            int cellIndex = k - bodyPage * count;
            R r(area.getX() + cellIndex % across * 125, area.getY() + cellIndex / across * 60, 125, 60);
            r = r.reduced(3);
            chips.emplace_back(r, k);
            auto &body = p.bodies[k];
            auto &geo = body.geo;
            int index = body.cells.front();
            g.setColour(paper);
            g.fillRect(r);
            float scale = 40.f / max(geo.at("w"), geo.at("h"));
            g.setColour(C(0xff000000 | rgb(p.c[index].p)));
            for (int pos : body.cells)
                g.fillRect(float(r.getX() + 6) + (pos % p.w - geo.at("x")) * scale,
                           float(r.getY() + 6) + (pos / p.w - geo.at("y")) * scale, max(1.f, scale),
                           max(1.f, scale));
            g.setColour(ink);
            g.setFont(13.f);
            g.drawFittedText("Body " + S(k + 1) + "\n" + S(index % p.w) + ", " + S(index / p.w),
                             r.withTrimmedLeft(52), ui::Justification::centredLeft, 2);
        }
    }
    int focusNode = 0, lastCaret = -1;
    bool validText = true;
    string parseProblem;
    ui::TextButton insertForm{"Choose operator"}, wrapForm{"Wrap"}, zoomNode{"Focus"},
        zoomParent{"Parent"}, fullTree{"Show all"}, revertTree{"Revert"};
    ui::Slider number;
    vector<ui::TextButton *> treeButtons() {
        return {&insertForm, &wrapForm, &zoomNode, &zoomParent, &fullTree, &revertTree};
    }
    void stage(const string &s, int select) {
        Graph next(s);
        auto keep = focusNode;
        entry.setText(next.print(), false);
        parseTree();
        if (keep <= select && keep >= 0 && keep < int(candidate.nodes.size()) &&
            select < int(candidate.nodes.size()) &&
            candidate.nodes[keep].end >= candidate.nodes[select].end)
            focusNode = keep;
        selectNode(min(select, int(candidate.nodes.size()) - 1));
        notice = "Draft updated. Apply to hear it or Revert to discard.";
    }
    void setFocusNode(int i) {
        if (i < 0 || i >= int(candidate.nodes.size()))
            return;
        focusNode = i;
        selectNode(i);
        grabKeyboardFocus();
        repaint();
    }
    void library(bool wrap) {
        check(validText && node >= 0, "Select a valid node");
        int selectedNode = node;
        auto original = candidate.source;
        ui::PopupMenu menu;
        vector<string> options;
        auto add = [&](ui::PopupMenu &to, string title, string text) {
            bool ok = true;
            try {
                nest::replace(candidate, node, text);
            } catch (const exception &) {
                ok = false;
            }
            options.push_back(text);
            to.addItem(int(options.size()), title, ok);
        };
        auto &current = candidate.nodes[node];
        if (nest::literalOnly(candidate, node)) {
            if (current.op == "field") {
                auto op = candidate.nodes[nest::parent(candidate, node)].op;
                istringstream fields(op == "meter"   ? "mono left right peak rms"
                                     : op == "clock" ? "bpm hz ms seconds"
                                     : op == "anchor"
                                         ? "a w h p o n"
                                         : "a w h p o n ix iy d depth span forward lateral v");
                string field;
                while (fields >> field)
                    add(menu, field, field);
            } else if (nest::slot(candidate, node) == "Node ID") {
                for (auto [id, i] : candidate.ids)
                    if (i)
                        add(menu, candidate.nodes[i].op + " @" + to_string(id), to_string(id));
            } else {
                operand.grabKeyboardFocus();
                operand.selectAll();
                return;
            }
        } else {
            if (!wrap && node > 0) {
                add(menu, "Constant", "0");
                if (!current.args.empty())
                    add(menu, "Keep first input", candidate.print(current.args.front()));
                if (auto [least, most] = nest::listSize(current.op); most) {
                    string item = current.op == "mix" ? "mix input" : "step";
                    if (current.args.size() < most)
                        menu.addItem(500, "Add " + item);
                    if (current.args.size() > least)
                        menu.addItem(501, "Remove last " + item);
                }
            }
            if (node == 0 && !wrap) {
                ui::PopupMenu section;
                for (auto &[title, expr] : nest::voices)
                    add(section, title, expr);
                menu.addSubMenu("Voices", section);
            }
            for (string group : {"Output", "Extended oscillators", "Extended filters",
                                 "Extended clock and envelope", "Extended shaping", "Sources", "Shlisp", "Shlisp grains",
                                 "Shlisp strings", "Shlisp control", "Shlisp shape",
                                 "Control", "Arithmetic",
                                 "Shape", "Time"}) {
                ui::PopupMenu section;
                for (auto &f : nest::forms)
                    if (f.group == group && ((node == 0) == (group == "Output"))) {
                        if (wrap && (f.defaults.empty() || group == "Control" || group == "Output"))
                            continue;
                        auto expr = nest::applyForm(candidate, node, f, wrap);
                        string title = f.op;
                        for (size_t k = 0; k < f.labels.size(); k++)
                            title += (k ? ", " : "    ") + f.labels[k];
                        add(section, title, expr);
                    }
                if (section.getNumItems())
                    menu.addSubMenu(group, section);
            }
            if (!wrap && node) {
                ui::PopupMenu refs;
                for (auto [id, index] : candidate.ids)
                    if (index)
                        for (string op : {"tap", "feed"})
                            add(refs, op + "    " + candidate.nodes[index].op + " @" + to_string(id),
                                "(" + op + " " + to_string(id) + ")");
                if (refs.getNumItems())
                    menu.addSubMenu("References", refs);
            }
        }
        menu.showMenuAsync(ui::PopupMenu::Options().withTargetComponent(wrap ? &wrapForm : &insertForm),
                           [safeThis = ui::Component::SafePointer<Editor>(this), selectedNode, original,
                            options](int id) {
                               if (!id || !safeThis || safeThis->mode != "Nest" ||
                                   safeThis->candidate.source != original || !safeThis->validText)
                                   return;
                               safeThis->safe([&] {
                                   auto &graph = safeThis->candidate;
                                   string text =
                                       id >= 500
                                           ? nest::mixInput(graph, selectedNode, id == 500)
                                           : nest::replace(graph, selectedNode, options.at(id - 1));
                                   safeThis->stage(text, selectedNode);
                               });
                           });
    }
    struct Dial {
        ui::Slider slider;
        int leaf = -1;
        string label;
    };
    array<Dial, 6> dials;
    int dialCount = 0, gesture = -1, pendingDial = -1;
    bool continued = false;
    void commitDial(int i) {
        pendingDial = -1;
        auto &d = dials.at(i);
        if (!d.slider.isEnabled() || !d.slider.isVisible() || d.leaf < 0 || mode != "Nest" ||
            !validText || !p.ins.count(instrument) || candidate.source != p.ins.at(instrument).expr)
            return;
        auto value =
            S(d.slider.getValue(), 6).trimCharactersAtEnd("0").trimCharactersAtEnd(".").toStdString();
        Graph next(nest::replace(candidate, d.leaf, value));
        if (next.source == candidate.source)
            return;
        J j = doc;
        for (auto &z : j["instruments"])
            if (z.at("id") == instrument)
                z["expr"] = next.source;
        change(j, 0, true, gesture == i && continued);
        continued = gesture == i;
        candidate = std::move(next);
        entry.setText(candidate.source, false);
        selectNode(d.leaf);
        notice =
            "Live    /    " + d.label + "   " + value + "     •     Undo restores the previous setting";
    }
    array<ui::TextButton, 4> scenes;
    bool glassPanel = false;
    static const J &glassSettings() {
        static const auto settings =
            J::parse(BinaryData::TidalGlass_shoal).at("extensions").at("shoalPanel");
        return settings;
    }
    bool bindGlass(bool active) {
        auto &settings = glassSettings();
        if (mode != "Nest" || !validText || instrument != 1 || !doc.contains("extensions") ||
            !doc.at("extensions").contains("shoalPanel") ||
            doc.at("extensions").at("shoalPanel") != settings)
            return false;
        int i = 0;
        for (auto &c : settings.at("controls")) {
            Id id = c.at(0);
            if (!candidate.ids.count(id))
                return false;
            auto &op = candidate.nodes.at(candidate.ids.at(id));
            size_t k = c.at(2);
            if (op.op != c.at(1).get<string>() || k >= op.args.size())
                return false;
            int leaf = op.args[k];
            auto &n = candidate.nodes[leaf];
            if (!n.op.empty())
                return false;
            auto &d = dials[i++];
            d.label = c.at(3).get<string>();
            d.leaf = leaf;
            d.slider.setTitle("Live " + d.label);
            if (gesture != i - 1) {
                d.slider.setRange(c.at(4).get<double>(), c.at(5).get<double>(), c.at(6).get<double>());
                d.slider.setSkewFactor(1);
                d.slider.setValue(n.value, ui::dontSendNotification);
            }
        }
        auto row = canvas.reduced(20, 0).withY(199 + strip).withHeight(29);
        i = 0;
        for (auto &button : scenes) {
            auto &data = settings.at("presets").at(i);
            bool match = true;
            for (int k = 0; k < 6; k++)
                match &=
                    abs(candidate.nodes[dials[k].leaf].value - data.at(k + 1).get<float>()) < .00001f;
            button.setButtonText(data.at(0).get<string>());
            button.setBounds(row.removeFromLeft(row.getWidth() / (4 - i)).withTrimmedRight(4));
            button.setColour(ui::TextButton::buttonColourId, match ? teal : ink);
            button.setEnabled(active);
            ++i;
        }
        return true;
    }
    void recallScene(int i) {
        check(glassPanel && scenes.at(i).isEnabled(), "Apply or revert the draft first");
        auto &data = glassSettings().at("presets").at(i);
        auto next = candidate;
        for (int k = 0; k < 6; k++)
            next = Graph(nest::replace(next, dials[k].leaf, data.at(k + 1).dump()));
        auto j = doc;
        for (auto &z : j["instruments"])
            if (z.at("id") == instrument)
                z["expr"] = next.source;
        int selectedLeaf = node;
        change(j);
        selectNode(selectedLeaf);
        notice = data.at(0).get<string>() +
                 "    /    Drag any LIVE slider to customise. Undo restores the previous sound.";
    }
    void wireDials() {
        for (int i = 0; i < 4; i++) {
            auto &button = scenes[i];
            addChildComponent(button);
            button.setColour(ui::TextButton::textColourOffId, white);
            button.onClick = [this, i] { safe([&] { recallScene(i); }); };
        }

        for (int i = 0; i < 6; i++) {
            auto &s = dials[i].slider;
            addChildComponent(s);
            s.setSliderStyle(ui::Slider::LinearHorizontal);
            s.setTextBoxStyle(ui::Slider::NoTextBox, true, 0, 0);
            s.setColour(ui::Slider::trackColourId, teal);
            s.setColour(ui::Slider::thumbColourId, ink);
            s.setColour(ui::Slider::backgroundColourId, line);
            s.onDragStart = [this, i] {
                gesture = i;
                continued = false;
            };
            s.onValueChange = [this, i] {
                if (gesture == i)
                    pendingDial = i;
                else
                    safe([&] { commitDial(i); });
            };
            s.onDragEnd = [this, i] {
                if (pendingDial == i)
                    safe([&] { commitDial(i); });
                gesture = pendingDial = -1;
                continued = false;
            };
        }
    }
    void layoutDials() {
        int count = 0;
        bool active = mode == "Nest" && validText && sourceNode < 0 && p.ins.count(instrument) &&
                      candidate.source == p.ins.at(instrument).expr;
        if (!active) {
            gesture = pendingDial = -1;
            continued = false;
        }
        glassPanel = bindGlass(active);
        for (auto &b : scenes)
            b.setVisible(glassPanel);
        if (glassPanel)
            count = 6;
        else if (mode == "Nest" && validText) {
            struct Spec {
                string name;
                double lo, hi, step, mid;
            };
            for (auto spec : {Spec{"Up", 1, 127, 1, 0},        Spec{"Down", 1, 127, 1, 0},
                              Spec{"Threshold", 1, 127, 1, 0}, Spec{"Time ms 1", 0, 1000, 1, 100},
                              Spec{"Level 2", 0, 128, 1, 0},   Spec{"Time ms 3", 0, 2000, 1, 400},
                              Spec{"Swnu", 1, 127, 1, 0},      Spec{"Swde", 1, 127, 1, 0},
                              Spec{"Honu", 1, 127, 1, 0},      Spec{"Hode", 1, 127, 1, 0},
                              Spec{"Fb", 0, 127, 1, 0},
                              Spec{"Tempo", 20, 600, 1, 180},  Spec{"Level 1", 0, 128, 1, 0},
                              Spec{"Nume", 1, 127, 1, 0},      Spec{"Deno", 1, 127, 1, 0},
                              Spec{"Mul", 0, 127, 1, 0},       Spec{"Add", 0, 127, 1, 0},
                              Spec{"Q", 1, 127, 1, 0},         Spec{"Rate", 1, 127, 1, 0},
                              Spec{"Upp", 1, 127, 1, 0},       Spec{"Don", 1, 127, 1, 0},
                              Spec{"Release", 0, 4, .001, .3}, Spec{"Width", .01, .99, .001, 0},
                              Spec{"Attack", 0, 3, .001, .15}, Spec{"Sustain", 0, 1, .01, 0},
                              Spec{"Decay", 0, 3, .001, .3},   Spec{"Frequency", 20, 8000, .1, 440}}) {
                if (count >= 6)
                    break;
                for (int j = 1; j < int(candidate.nodes.size()); ++j) {
                    auto &n = candidate.nodes[j];
                    if (!n.op.empty() || nest::slot(candidate, j) != spec.name || n.value < spec.lo ||
                        n.value > spec.hi)
                        continue;
                    auto &d = dials[count++];
                    d.leaf = j;
                    d.label = spec.name;
                    auto &s = d.slider;
                    s.setTitle("Live " + spec.name);
                    if (gesture != count - 1) {
                        s.setRange(spec.lo, spec.hi, spec.step);
                        if (spec.mid)
                            s.setSkewFactorFromMidPoint(spec.mid);
                        else
                            s.setSkewFactor(1);
                        s.setValue(n.value, ui::dontSendNotification);
                    }
                    break;
                }
            }
        }
        dialCount = count;
        auto row = canvas.reduced(20, 0).withY(164 + strip).withHeight(26).withTrimmedLeft(64);
        for (int i = 0; i < 6; i++) {
            auto &s = dials[i].slider;
            s.setVisible(i < count);
            if (i < count) {
                s.setEnabled(active);
                s.setBounds(row.removeFromLeft(row.getWidth() / (count - i)).reduced(4, 0));
            }
        }
    }
    void wireTree() {
        wireDials();
        for (auto *b : treeButtons()) {
            addAndMakeVisible(*b);
            b->setColour(ui::TextButton::buttonColourId, line);
            b->setColour(ui::TextButton::textColourOffId, ink);
        }
        insertForm.setColour(ui::TextButton::buttonColourId, ink);
        insertForm.setColour(ui::TextButton::textColourOffId, white);
        insertForm.onClick = [this] { safe([&] { library(false); }); };
        wrapForm.onClick = [this] { safe([&] { library(true); }); };
        zoomNode.onClick = [this] { setFocusNode(node); };
        zoomParent.onClick = [this] { setFocusNode(nest::parent(candidate, focusNode)); };
        fullTree.onClick = [this] { setFocusNode(0); };
        revertTree.onClick = [this] {
            safe([&] {
                showInstrument();
                notice = "Returned to saved instrument";
            });
        };
        addAndMakeVisible(number);
        number.setSliderStyle(ui::Slider::LinearHorizontal);
        number.setTextBoxStyle(ui::Slider::NoTextBox, true, 0, 0);
        number.setColour(ui::Slider::trackColourId, teal);
        number.setColour(ui::Slider::thumbColourId, ink);
        number.setColour(ui::Slider::backgroundColourId, line);
        number.onValueChange = [this] {
            if (!validText || node < 0 || !number.isVisible())
                return;
            safe([&] {
                auto s = S(number.getValue(), 6)
                             .trimCharactersAtEnd("0")
                             .trimCharactersAtEnd(".")
                             .toStdString();
                auto next = nest::replace(candidate, node, s);
                candidate = Graph(next);
                layoutDials();
                entry.setText(next, false);
                operand.setText(candidate.nodes[node].text, false);
                markSource(node);
                notice = "Draft value   " + s + "   /   Apply to commit";
                repaint();
            });
        };
        operand.onReturnKey = [this] { safe([&] { replaceSelected(); }); };
        entry.setColour(ui::TextEditor::highlightColourId, C(0xffb8e8d7));
        entry.setColour(ui::TextEditor::highlightedTextColourId, ink);
    }
    void markSource(int i) {
        auto &n = candidate.nodes.at(i);
        auto offset = [&](size_t k) {
            return k ? S::fromUTF8(candidate.source.data(), int(k)).length() : 0;
        };
        entry.setHighlightedRegion({offset(n.begin), offset(n.end)});
        lastCaret = entry.getCaretPosition();
    }
    void selectAtCaret() {
        if (!entry.hasKeyboardFocus(true) || !validText || candidate.nodes.empty() ||
            entry.getText().toStdString() != candidate.source)
            return;
        int caret = entry.getCaretPosition();
        if (caret == lastCaret)
            return;
        lastCaret = caret;
        size_t pos = entry.getText().substring(0, caret).getNumBytesAsUTF8();
        for (int i = int(candidate.nodes.size()) - 1; i >= 0; --i) {
            auto &n = candidate.nodes[i];
            if (n.begin <= pos && pos < n.end) {
                if (node != i)
                    selectNode(i, false);
                break;
            }
        }
    }
    void updateControls() {
        bool selectedNode = validText && node >= 0 && node < int(candidate.nodes.size());
        bool adjustable =
            selectedNode && candidate.nodes[node].op.empty() && !nest::literalOnly(candidate, node);
        number.setVisible(adjustable && panel && mode == "Nest");
        if (adjustable) {
            double v = candidate.nodes[node].value;
            auto unit = nest::unit(candidate, node);
            double hi = unit == "Hz"  ? max(2000., 2 * abs(v))
                        : unit == "s" ? max(1., 2 * abs(v))
                                      : max(1., 2 * abs(v));
            double lo = unit == "s" ? min(0., v) : -hi;
            if (unit == "Hz" && v >= 0)
                lo = 0;
            number.setRange(lo, hi, unit == "Hz" ? 0.1 : 0.0001);
            number.setValue(v, ui::dontSendNotification);
            number.setTitle("Adjust " + nest::slot(candidate, node) + " " + unit);
        }
        insertForm.setEnabled(selectedNode);
        wrapForm.setEnabled(selectedNode && node > 0 && !nest::literalOnly(candidate, node));
        replaceNode.setEnabled(selectedNode);
        swapNode.setEnabled(selectedNode && (node > 0 || sourceNode > 0));
        arrangeActions();
        zoomNode.setEnabled(selectedNode && node != focusNode);
        zoomParent.setEnabled(validText && focusNode > 0);
        fullTree.setEnabled(validText && focusNode > 0);
        operand.setEnabled(selectedNode);
        if (mode == "Nest")
            apply.setEnabled(validText && sourceNode < 0);
    }
    void setupNest() {
        wireTree();
        for (auto *b :
             vector<ui::Component *>{&operand, &identifier, &replaceNode, &swapNode, &anchored})
            addAndMakeVisible(*b);
        for (auto *b : {&operand, &identifier}) {
            b->setColour(ui::TextEditor::backgroundColourId, white);
            b->setColour(ui::TextEditor::textColourId, ink);
            b->setColour(ui::TextEditor::outlineColourId, line);
        }
        anchored.setColour(ui::ToggleButton::textColourId, ink);
        anchored.setColour(ui::ToggleButton::tickColourId, teal);
        replaceNode.onClick = [this] { safe([&] { replaceSelected(); }); };
        for (auto *b : actions()) {
            addChildComponent(*b);
            b->onStateChange = [this] { repaint(); };
            b->setColour(ui::TextButton::buttonColourId, b == &cancelMove ? ink : teal);
            b->setColour(ui::TextButton::textColourOffId, white);
        }
        exchange.onClick = [this] { safe([&] { placeHere(Placement::Swap); }); };
        mixHere.onClick = [this] { safe([&] { placeHere(Placement::Mix); }); };
        moveHere.onClick = [this] { safe([&] { placeHere(Placement::Replace); }); };
        cancelMove.onClick = [this] { pickUp(-1); };
        swapNode.onClick = [this] {
            safe([&] {
                pickUp(sourceNode > 0 ? -1 : node);
                grabKeyboardFocus();
            });
        };
        entry.onTextChange = [this] {
            if (mode == "Nest")
                safe([&] { parseTree(); });
        };
    }
    void parseTree() {
        int prior = node;
        try {
            Graph next(entry.getText().toStdString());
            candidate = std::move(next);
            validText = true;
            parseProblem.clear();
            sourceNode = previewNode = -1;
            dragSource = -1;
            focusNode = 0;
            lastCaret = -1;
            boxes.clear();
            selectNode(clamp(prior, 0, int(candidate.nodes.size()) - 1), false);
            notice = "Valid expression. Apply commits the instrument.";
        } catch (exception &e) {
            validText = false;
            parseProblem = e.what();
            notice = parseProblem;
            updateControls();
        }
        repaint();
    }
    void showInstrument() {
        node = -1;
        focusNode = 0;
        if (p.ins.count(instrument)) {
            auto &z = p.ins.at(instrument);
            identifier.setText(to_string(instrument) + " " + z.name, false);
            anchored.setToggleState(z.anchor >= 0, ui::dontSendNotification);
            if (z.anchor >= 0)
                cell = z.anchor;
            entry.setText(z.expr, false);
        } else {
            identifier.setText(to_string(instrument) + " Voice", false);
            anchored.setToggleState(false, ui::dontSendNotification);
            entry.setText(nest::voices.front().second, false);
        }
        operand.clear();
        parseTree();
    }
    void selectNode(int i, bool highlight = true) {
        auto &n = candidate.nodes.at(i);
        node = i;
        if (i < focusNode || candidate.nodes[focusNode].end < n.end)
            focusNode = 0;
        if (highlight)
            markSource(i);
        if (sourceNode > 0 && sourceNode != i)
            notice = "Hover over an action to preview the result. Escape cancels.";
        operand.setText(candidate.source.substr(n.begin, n.end - n.begin), false);
        updateControls();
        repaint();
    }
    using Placement = nest::Placement;
    ui::TextButton exchange{"Swap"}, moveHere{"Move here"}, mixHere{"Mix here"}, cancelMove{"Cancel"};
    int dragSource = -1;
    map<ui::TextButton *, Graph> proposed;
    ui::TextButton *hoveredAction() {
        for (auto &[button, g] : proposed)
            if (button->isMouseOver())
                return button;
        return nullptr;
    }
    vector<ui::TextButton *> actions() { return {&exchange, &moveHere, &mixHere, &cancelMove}; }
    void arrangeActions() {
        layoutDials();
        bool moving = mode == "Nest" && sourceNode > 0 && validText;
        for (auto *b : treeButtons())
            b->setVisible(mode == "Nest" && !moving);
        auto row = canvas.reduced(20, 0).withY(100 + strip).withHeight(31);
        int width = row.getWidth() / 4;
        for (auto *b : actions()) {
            b->setVisible(moving);
            b->setBounds(row.removeFromLeft(width).withTrimmedRight(5));
        }
        swapNode.setButtonText(moving ? "Cancel move" : "Pick up");
        proposed.clear();
        if (!moving)
            return;
        apply.setEnabled(false);
        replaceNode.setEnabled(false);
        number.setVisible(false);
        for (auto [button, how] :
             {pair{&exchange, Placement::Swap}, pair{&moveHere, Placement::Replace},
              pair{&mixHere, Placement::Mix}}) {
            try {
                proposed.try_emplace(button, nest::place(candidate, sourceNode, node, how));
                button->setEnabled(true);
            } catch (const exception &) {
                button->setEnabled(false);
            }
        }
    }
    void pickUp(int i) {
        check(validText && i != 0, "Pick an input below the output");
        sourceNode = i;
        notice = i > 0 ? "Choose a destination. Orange marks the source." : "Placement cancelled";
        updateControls();
        repaint();
    }
    void placeHere(Placement how) {
        check(validText && sourceNode > 0, "Pick up an input first");
        auto result = nest::place(candidate, sourceNode, node, how);
        auto target = node;
        if (sourceNode < node) {
            int end = sourceNode + 1;
            while (end < int(candidate.nodes.size()) &&
                   candidate.nodes[end].end <= candidate.nodes[sourceNode].end)
                ++end;
            int size = 1;
            if (how == Placement::Swap)
                while (node + size < int(candidate.nodes.size()) &&
                       candidate.nodes[node + size].end <= candidate.nodes[node].end)
                    ++size;
            target += size - (end - sourceNode);
        }
        stage(result, target);
        grabKeyboardFocus();
    }
    void replaceSelected() {
        check(validText && node >= 0, "Select a valid input");
        stage(nest::replace(candidate, node, operand.getText().toStdString()), node);
    }
    C nodeColour(const Graph &graph, int i) const {
        auto &n = graph.nodes.at(i);
        auto *form = nest::form(n.op);
        if (!form)
            return n.op.empty() ? C(0xff354b58) : C(0xff845922);
        if (form->group == "Output")
            return ink;
        if (form->group == "Sources")
            return C(0xff325dbc);
        if (form->group == "Control")
            return C(0xff9b4d1f);
        if (form->group == "Shape")
            return C(0xff8050a9);
        if (form->group == "Time")
            return C(0xff976320);
        return teal;
    }
    void tree(ui::Graphics &g, int i, R rect, const Graph &graph) {
        if (rect.getHeight() < 14 || rect.getWidth() < 14)
            return;
        auto &n = graph.nodes[i];
        if (&graph == &candidate)
            boxes.emplace_back(rect, i);
        auto accent = nodeColour(graph, i);
        bool chosen = &graph == &candidate && node == i,
             armed = &graph == &candidate && sourceNode == i;
        auto label = nest::slot(graph, i);
        bool compact = rect.getWidth() < 110 || rect.getHeight() < 68;
        auto background = white.interpolatedWith(accent, chosen ? .13f : .045f);
        g.setColour(background);
        g.fillRect(rect);
        g.setColour(armed ? C(0xffdb5a22) : chosen ? accent : accent.withAlpha(.38f));
        g.drawRect(rect, armed || chosen ? 3 : 1);
        auto inside = rect.reduced(4);
        int header = compact ? 20 : 32;
        auto title = inside.removeFromTop(header);
        if (n.id) {
            g.setColour(accent);
            g.fillRect(title);
            auto t = title.reduced(7, 0);
            if (t.getWidth() > 140) {
                g.setColour(white.withAlpha(.8f));
                g.setFont(13.f);
                g.drawText("@" + S(n.id), t.removeFromRight(51), ui::Justification::centredRight);
            }
            g.setColour(white);
            g.setFont(ui::FontOptions(compact ? 13.f : 16.f, ui::Font::bold));
            string name = n.op;
            if (t.getWidth() > 104 && i != 0)
                name = label + "   /   " + name;
            g.drawFittedText(name, t, ui::Justification::centredLeft, 1);
            if (n.args.empty() && inside.getHeight() > 40) {
                g.setColour(accent);
                g.setFont(15.f);
                g.drawText(n.op == "gate"   ? "Gate level"
                           : n.op == "trig" ? "Impulse"
                                            : "Random signal",
                           inside, ui::Justification::centred);
            }
        } else {
            g.setColour(chosen ? accent : ink);
            if (!compact || (rect.getWidth() > 54 && rect.getHeight() > 52)) {
                g.setFont(compact ? 12.f : 14.f);
                g.drawText(label, title, ui::Justification::centred);
            }
            auto valueArea =
                compact && (rect.getWidth() <= 54 || rect.getHeight() <= 52) ? rect.reduced(4) : inside;
            g.setFont(ui::FontOptions(compact ? 16.f : float(clamp(rect.getWidth() / 5, 19, 36)),
                                      ui::Font::bold));
            g.drawFittedText(n.text + (nest::unit(graph, i).empty() ? "" : " " + nest::unit(graph, i)),
                             valueArea, ui::Justification::centred, 1, .65f);
            return;
        }
        if (n.args.empty())
            return;
        auto area = inside.reduced(compact ? 2 : 7);
        bool horizontal =
            area.getWidth() > area.getHeight() || area.getWidth() >= int(n.args.size()) * 140;
        int count = int(n.args.size());
        if (area.getHeight() < 40 ||
            (horizontal ? area.getWidth() / count < 56 : area.getHeight() / count < 32)) {
            g.setColour(ink);
            g.setFont(13.f);
            g.drawFittedText(S(count) + " inputs • Focus to expand", area, ui::Justification::centred,
                             1);
            return;
        }
        for (auto j : n.args) {
            auto slot = horizontal ? area.removeFromLeft(area.getWidth() / count)
                                   : area.removeFromTop(area.getHeight() / count);
            --count;
            tree(g, j, slot.reduced(3), graph);
        }
    }
    int hit(ui::Point<int> pt) {
        for (auto i = boxes.rbegin(); i != boxes.rend(); i++)
            if (i->first.contains(pt))
                return i->second;
        return -1;
    }
    void nestLayout() {
        bool active = mode == "Nest", visible = active && panel;
        for (auto *b : treeButtons())
            b->setVisible(active);
        for (auto *b : vector<ui::Component *>{&operand, &identifier, &replaceNode, &swapNode,
                                               &anchored, &number})
            b->setVisible(visible);
        arrangeActions();
        apply.setEnabled(!active || (validText && sourceNode < 0));
        apply.setButtonText(active ? "Apply instrument" : "Apply");
        if (!active)
            return;
        auto row = canvas.reduced(20, 0).withY(100 + strip).withHeight(31);
        int x = row.getX(), available = row.getWidth();
        int weights[] = {26, 14, 14, 14, 16, 16};
        int index = 0;
        for (auto *b : treeButtons()) {
            int w = available * weights[index++] / 100;
            b->setBounds(x, 100 + strip, w - 5, 31);
            x += w;
        }
        if (!visible)
            return;
        x = side.getX() + 16;
        choice.setVisible(true);
        entry.setVisible(true);
        apply.setVisible(true);
        choice.setBounds(x, 90 + strip, inner(), 30);
        identifier.setBounds(x, 127 + strip, inner(), 30);
        anchored.setBounds(x, 163 + strip, inner(), 26);
        entry.setBounds(x, 222 + strip, inner(), textHeight);
        int low = strip + textHeight - 136;
        operand.setBounds(x, 395 + low, inner(), 32);
        number.setBounds(x, 430 + low, inner(), 29);
        int half = inner() / 2;
        replaceNode.setBounds(x, 465 + low, half - 3, 31);
        swapNode.setBounds(x + half + 2, 465 + low, inner() - half - 2, 31);
        apply.setBounds(x, 508 + low, inner(), 36);
        updateControls();
    }
    void nestSmoke() {
        openDoc(J::parse(BinaryData::feedback_shoal));
        command("Nest");
        entry.setText("(out@1 (mul@2 (gate@3) 0.015625))", false);
        parseTree();
        submit();
        {
            lock_guard guard(t.lock);
            t.init(p);
            Stereo sample;
            t.engine->render({&sample, 1});
            check(sample.l == .001953125f);
        }
        selectNode(3);
        operand.setText("0.03125");
        replaceSelected();
        submit();
        check(t.engine->voices.at(1).fade == 128);
        command("Undo");
        check(p.ins.at(1).expr.find("0.015625") != string::npos);
        auto prev = doc;
        entry.setText("(out (tap 99))", false);
        bool bad = false;
        try {
            submit();
        } catch (...) {
            bad = true;
        }
        check(bad && prev == doc && t.engine, "failed edit");
        command("Stop");
        openDoc(blank());
        command("Nest");
        submit();
        check(p.ins.size() == 1);
        auto j = blank(2, 1);
        j["fish"][0]["instrument"] = 1;
        j["instruments"] = J::array({J{{"id", 1}, {"name", "Probe"}, {"expr", "(out@1 (mul@2 0 1))"}}});
        j["grid"]["cells"] = {{0, 0, 0, "!", 0}, {1, 0, 0, ".", 0}};
        openDoc(j);
        command("Nest");
        command("Play");
        this_thread::sleep_for(chrono::milliseconds(25));
        selectNode(3);
        operand.setText("2");
        replaceSelected();
        submit();
        check(t.running && p.ins.at(1).expr.ends_with("0 2))"));
        command("Undo");
        check(t.running && p.ins.at(1).expr.ends_with("0 1))"));
        command("Redo");
        check(t.running && p.ins.at(1).expr.ends_with("0 2))"));
        entry.setText("(out@1 (mul@2 0 3))", false);
        submit();
        check(t.running && p.ins.at(1).expr.ends_with("0 3))"));
        command("PANIC");
        check(!t.running && !t.engine);
        auto painted = blank(3, 1);
        painted["grid"]["cells"] = {{0, 0, 8, " ", 0}, {1, 0, 8, " ", 0}};
        openDoc(painted);
        command("Nest");
        addBodyProperty(4, 0, 0);
        check(candidate.source.find("anchor@") != string::npos, "live property");
        addBodyProperty(4, 0, 6);
        check(candidate.nodes.at(4).value == 2, "copied property");
    }
    template <class F> void soundSmoke(F snap) {
        songDemo();
        check(shown.size() == 12, "Sounds on the grid");
        snap("Dense.png");
        auto start = doc;
        auto event = [&](ui::Point<int> at, ui::Point<int> from, int clicks = 1) {
            auto now = ui::Time::getCurrentTime();
            return ui::MouseEvent(ui::Desktop::getInstance().getMainMouseSource(), at.toFloat(),
                                  ui::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, this, this, now,
                                  from.toFloat(), now, clicks, at != from);
        };
        auto find = [&](Id part, const string &text) {
            auto &s = shown.at(part);
            for (auto &t : s.placed.plan.tokens)
                if (t.kind == 'v' && s.graph.nodes[t.node].text == text)
                    return pair{p.at(s.placed.cell % p.w + t.x, s.placed.cell / p.w + t.y), t.node};
            throw runtime_error("Number " + text);
        };
        sz = 18;
        auto [at, node] = find(8, "116");
        cell = at;
        reveal();
        check(partAt(at) == 8 && soundAt(at).second->node == node, "Number under the pointer");
        snap("DenseClose.png");
        auto a = box(at).getCentre();
        mouseDown(event(a, a));
        for (int dy : {-20, -40}) {
            mouseDrag(event(a.translated(0, dy), a));
            timerCallback();
        }
        mouseUp(event(a.translated(0, -40), a));
        check(Graph(p.ins.at(8).expr).nodes.at(node).value == 126 && undo.size() == 1, "Drag a number");
        check(p.ins.at(8).patch == decode(start).ins.at(8).patch, "Sound stays in place");
        command("Undo");
        check(doc == start, "One undo for the whole drag");
        mouseDown(event(a, a));
        mouseUp(event(a, a));
        check(doc == start, "A click changes nothing");
        check(keyPressed(K('.'), this) && Graph(p.ins.at(8).expr).nodes.at(node).value == 117, "Number keys");
        command("Undo");
        mouseDown(event(a, a, 2));
        check(mode == "Nest" && instrument == 8 && this->node == node, "Double-click opens the number");
        mouseUp(event(a, a, 2));
        command("Canvas");
        // Move a sound by its title.
        int home = p.ins.at(12).patch;
        cell = home;
        reveal();
        auto h = box(home).getCentre();
        mouseDown(event(h, h));
        mouseDrag(event(h.translated(0, 2 * sz), h));
        mouseUp(event(h.translated(0, 2 * sz), h));
        check(p.ins.at(12).patch == home + 2 * p.w, "Move a sound");
        command("Undo");
        // A fish changes a number while it plays, and the canvas shows it.
        {
            Engine e(p);
            vector<Stereo> out(48000);
            for (int k = 0; k < 10; k++)
                e.render(out);
            check(!e.failed && e.tuned.size() == 3, "Fish tune sounds");
        }
        placeSounds(false);
        check(shown.empty() && p.w == 147, "Sounds off");
        command("Undo");
        check(doc == start && shown.size() == 12, "Sounds back");
        demo();
        int w = p.w, tall = p.h;
        placeSounds(true);
        check(p.w == w && p.h > tall && shown.size() == 1 && p.c[tall * w].p == 1, "Grid grows behind a wall");
        Engine grown(p);
        vector<Stereo> out(300000);
        grown.render(out);
        check(!grown.failed && grown.p.c[5 * 23 + 11].p == 12, "Grown grid plays the same");
        songDemo();
    }
    void aimSmoke() {
        crosswindsDemo();
        Engine e(p);
        vector<Stereo> out(480000);
        e.render(out);
        float peak = 0;
        for (auto s : out)
            peak = max({peak, abs(s.l), abs(s.r)});
        check(!e.failed && !e.clipped && peak > .005f && e.voices.size() == p.ins.size(), "Crosswinds render");
        auto drag = [&](int from, int to) {
            auto a = box(from).getCentre(), b = box(to).getCentre();
            auto event = [&](ui::Point<int> at) {
                auto now = ui::Time::getCurrentTime();
                return ui::MouseEvent(ui::Desktop::getInstance().getMainMouseSource(), at.toFloat(),
                                      ui::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, this, this, now,
                                      a.toFloat(), now, 1, at != a);
            };
            mouseDown(event(a));
            mouseDrag(event(b));
            mouseUp(event(b));
        };
        auto start = doc;
        int home = p.starts.at(1).pos, x = home % p.w, y = home / p.w;
        int tx = x < p.w / 2 ? x + 5 : x - 5, ty = y < p.h / 2 ? y + 3 : y - 3;
        drag(home, p.at(tx, ty));
        auto &f = p.starts.at(1);
        check(f.pos == home && f.hx == tx - x && f.hy == ty - y && headingChoice(f) == 10, "Drag aims");
        check(choice.getSelectedId() == 10 && f.ins == decode(start).starts.at(1).ins, "Aim keeps the voice");
        int other = p.starts.at(2).pos;
        auto before = doc;
        drag(other, other);
        check(selected == 2 && doc == before, "Click selects");
        command("Undo");
        check(doc == start, "Aim undo");
        check(keyPressed(K(K::rightKey), this) &&
                  keyPressed(K(K::downKey, ui::ModifierKeys::shiftModifier, 0), this) &&
                  choice.getSelectedId() == 6,
              "Keys lean the heading");
        command("Act");
        choice.setSelectedId(7, ui::sendNotificationSync);
        cell = 0;
        submit();
        check(p.actions.at(p.c[0].action).op == "heading", "Heading action");
        command("Undo");
        crosswindsDemo();
        timerCallback();
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(
                ui::File::getCurrentWorkingDirectory().getChildFile("Crosswinds.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
    }
    template <class F> void paneSmoke(F snap) {
        auto old = getLocalBounds();
        auto pull = [&](Divider &d, int dx, int dy) {
            auto event = [&](ui::Point<int> by) {
                auto now = ui::Time::getCurrentTime();
                auto at = ui::Point<float>(3, 3) + by.toFloat();
                return ui::MouseEvent(ui::Desktop::getInstance().getMainMouseSource(), at,
                                      ui::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &d, &d, now,
                                      {3, 3}, now, 1, by != ui::Point<int>());
            };
            check(d.isVisible() && !d.getBounds().isEmpty(), "Divider shown");
            d.mouseDown(event({}));
            d.mouseDrag(event({dx, dy}));
        };
        auto tidy = [&] {
            check(!canvas.intersects(side) && getLocalBounds().contains(side) && canvas.getWidth() >= 300,
                  "Panes apart");
            if (mode != "Nest")
                return;
            check(entry.getBottom() < operand.getY() && operand.getBottom() < replaceNode.getY() &&
                      replaceNode.getBottom() < apply.getY() && apply.getBottom() < side.getBottom() - 40,
                  "Controls in order");
            for (auto *b : vector<ui::Component *>{&choice, &entry, &operand, &swapNode, &apply})
                check(side.contains(b->getBounds()), "Controls inside the panel");
        };
        resetPanes();
        command("Nest");
        int width = side.getWidth();
        pull(sideDivider, -150, 0);
        check(side.getWidth() == width + 150 && entry.getWidth() == inner(), "Side divider");
        tidy();
        int bodies = bodiesPane.getHeight(), text = textHeight;
        pull(bodiesDivider, 0, -70);
        check(bodiesPane.getHeight() == bodies + 70, "Bodies divider");
        pull(textDivider, 0, -80);
        check(textHeight == text - 80, "Expression divider");
        tidy();
        auto draft = entry.getText();
        snap("PanesNest.png");
        check(entry.getText() == draft && !chips.empty(), "Resizing keeps the text");
        // Far past every limit, then in a small and a large window.
        pull(sideDivider, -5000, 0);
        pull(bodiesDivider, 0, 5000);
        pull(textDivider, 0, 5000);
        check(bodiesPane.getHeight() == 26 && wantSide == side.getWidth(), "Divider limits");
        for (auto [w, h] : {pair{900, 680}, pair{2200, 1300}, pair{1200, 800}}) {
            setSize(w, h);
            panel = true;
            resized();
            for (const char *m : {"Nest", "Look", "Trace", "Note", "Grid", "Act"}) {
                command(m);
                timerCallback();
                tidy();
            }
        }
        command("Look");
        pull(sideDivider, 4000, 0);
        check(side.getWidth() == 264, "Narrowest side");
        sideDivider.mouseDoubleClick(ui::MouseEvent(
            ui::Desktop::getInstance().getMainMouseSource(), {}, {}, 0, 0, 0, 0, 0, &sideDivider,
            &sideDivider, ui::Time(), {}, ui::Time(), 2, false));
        check(side.getWidth() == 288 && !wantSide, "Double-click resets");
        check(sideDivider.keyPressed(K(K::leftKey)) && side.getWidth() == 304, "Divider keys");
        snap("PanesCanvas.png");
        resetPanes();
        setSize(old.getWidth(), old.getHeight());
    }
    template <class F> void noteSmoke(F snap) {
        auto start = doc;
        auto press = [&](int k, int mods = 0) {
            check(keyPressed(K(k, ui::ModifierKeys(mods), 0), this), "Note key");
        };
        auto lane = [&] { return *notes::read(p, 8); };
        command("Note");
        fit();
        cell = p.ins.at(8).anchor;
        auto first = lane().notes[0];
        check(first.h == 7 && noteName(lane(), 7) == "E5", "First lead note");
        // Drag with real pixel positions: the right edge in, then the top edge down.
        auto pull = [&](ui::Point<int> from, ui::Point<int> to) {
            auto event = [&](ui::Point<int> at) {
                auto now = ui::Time::getCurrentTime();
                return ui::MouseEvent(ui::Desktop::getInstance().getMainMouseSource(), at.toFloat(),
                                      ui::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, this, this, now,
                                      from.toFloat(), now, 1, at != from);
            };
            auto before = doc;
            mouseDown(event(from));
            check(bool(held), "Note grabbed");
            mouseDrag(event(to));
            check(!preview.empty() && doc == before, "Note preview");
            mouseUp(event(to));
            check(!held && preview.empty() && doc != before, "Note committed");
        };
        auto r = noteBox(lane(), first);
        pull({r.getRight() - 1, r.getCentreY()}, {r.getRight() - 1 - 2 * sz, r.getCentreY()});
        check(lane().notes[0].len == first.len - 2 && lane().notes[0].h == 7, "Drag length");
        r = noteBox(lane(), lane().notes[0]);
        pull({r.getX() + sz, r.getY() + 1}, {r.getX() + sz, r.getY() + 1 + 2 * sz});
        check(lane().notes[0].h == 5 && lane().notes[0].len == first.len - 2, "Drag pitch");
        // A long pull past the next note stops at the last step that leaves a gap.
        r = noteBox(lane(), lane().notes[0]);
        pull({r.getRight() - 1, r.getCentreY()}, {r.getRight() + 3 * sz, r.getCentreY()});
        check(lane().notes[0].len == lane().notes[1].x - lane().notes[0].x - 1, "Drag stops at next note");
        for (int k = 0; k < 3; k++)
            command("Undo");
        check(doc == start, "Note undo");
        cell = p.ins.at(8).anchor;
        press(K::downKey);
        press(K::leftKey, ui::ModifierKeys::shiftModifier);
        check(lane().notes[0].h == 6 && lane().notes[0].len == first.len - 1, "Note keys");
        press(K::rightKey);
        check(lane().notes[0].x == first.x + 1 && p.ins.at(8).anchor == cell, "Note moves with its anchor");
        size_t count = lane().notes.size();
        press('.');
        check(selectedNote()->second.id == 1, "Next note");
        press(K::deleteKey);
        check(lane().notes.size() == count - 1, "Delete note");
        press('X');
        check(lane().notes.size() == count, "Add note");
        snap("ViewNotes.png");
        // Edits reach a running engine and leave no part faulted.
        command("Play");
        press(',');
        press(K::upKey);
        check(t.running && lane().notes[0].h == 7, "Edit while playing");
        {
            lock_guard guard(t.lock);
            check(!t.engine->failed && t.engine->p.c == p.c, "Playing notes updated");
        }
        command("Stop");
        while (doc != start)
            command("Undo");
        undo.clear();
        redo.clear();
        // Projects that are not laid out as rows of notes are left alone.
        check(!notes::laneAt(decode(J::parse(BinaryData::Crosscurrent_shoal)), 5 + 2 * 23), "Free grid");
        cell = p.at(3, 3);
        noteDown(box(cell).getCentre(), false);
        check(!held && doc == start, "Timeline untouched");
        command("Look");
    }
    void viewSmoke() {
        auto key = [&](int k) {
            check(keyPressed(K(k, ui::ModifierKeys::commandModifier, 0), this), "View key");
        };
        auto snap = [&](const char *name) {
            timerCallback();
            if (!ui::JUCEApplication::getCommandLineParameters().contains("--snapshot"))
                return;
            ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile(name));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        };
        songDemo();
        // A later bass note, not the anchored one, and the bass row of the timeline.
        int anchor = p.ins.at(5).anchor, note = p.at(17, anchor / p.w), row = p.at(12, 5);
        check(partAt(p.at(30, p.ins.at(8).anchor / p.w)) == 8, "Parts that share a colour");
        check(partAt(note) == 5 && partAt(row) == 5 && partAt(p.at(0, 0)) == 0, "Part under cursor");
        cell = note;
        key('2');
        check(mode == "Nest" && instrument == 5, "Canvas to sound");
        key('1');
        check(mode == "Look" && cell == note, "Return to the same cell");
        key('2');
        auto source = p.ins.at(5).expr;
        entry.setText("(out@1 0.5)", false);
        parseTree();
        key(K::downKey);
        check(instrument == 6 && !edited() && unapplied(), "Next part");
        snap("ViewNest.png");
        key(K::upKey);
        check(instrument == 5 && entry.getText() == "(out@1 0.5)" && p.ins.at(5).expr == source,
              "Edit kept across parts");
        key('1');
        key('3');
        key('2');
        check(entry.getText() == "(out@1 0.5)" && instrument == 5, "Edit kept across views");
        check(keyPressed(K(K::escapeKey), this) && mode == "Nest" && !unapplied(), "Escape discards");
        check(keyPressed(K(K::escapeKey), this) && mode == "Look", "Escape returns");
        noteSmoke(snap);
        paneSmoke(snap);
        openPart(8);
        check(selected == 8 && cell == p.ins.at(8).anchor, "Part on canvas");
        key('3');
        openPart(6);
        check(filter == 6, "Part in trace");
        snap("ViewTrace.png");
        key('2');
        check(instrument == 6, "Trace to sound");
        key('[');
        check(mode == "Trace" && filter == 6, "Back");
        key('[');
        key('[');
        check(mode == "Look" && cell == p.ins.at(8).anchor, "Back to canvas");
        key(']');
        key(']');
        key(']');
        check(mode == "Nest" && instrument == 6 && ahead.empty(), "Forward");
        key('4');
        check(mode == "Grid", "Grid setup");
        key('1');
        command("Pen");
        key('2');
        key('1');
        check(mode == "Pen", "Tool kept");
        sz = 40;
        openPart(12);
        check(canvas.contains(box(cell)), "Part scrolled into view");
        fit();
        check(ox == 0 && oy == 0 && p.h * sz <= canvas.getHeight(), "Fit");
        auto old = getLocalBounds();
        setSize(900, 680);
        panel = true;
        key('2');
        check(fitButton.getX() >= buttons["Grid"]->getRight(), "Narrow views");
        snap("ViewNarrow.png");
        setSize(old.getWidth(), old.getHeight());
        check(doc == saved, "Navigation leaves the project alone");
    }
    void smoke() {
        auto tap = [&](int key) { check(keyPressed(K(key), this), "key"); };
        command("Grid");
        entry.setText("5 1 0 0 120 4 0.125");
        submit();
        tap('1');
        tap('X');
        tap(K::rightKey);
        tap('X');
        tap(K::rightKey);
        tap('2');
        tap('X');
        tap(K::rightKey);
        tap(']');
        tap('X');
        for (char c : {':', '@'}) {
            command("Glyph");
            choice.setSelectedId(1 + glyphs.find(c), ui::dontSendNotification);
            tap('X');
            tap(K::rightKey);
        }
        check(p.c == decode(J::parse(BinaryData::geometry_shoal)).c, "canvas A");
        command("Event");
        check(t.engine->frame == 6000, "event");
        command("Step");
        check(t.engine->fish.at(1).stack.size() == 2, "step");
        command("Stop");
        command("Undo");
        check(p.c.back().g == ' ');
        command("Redo");
        check(p.c.back().g == '@');
        openDoc(blank(3, 2));
        choose(10);
        command("Fill");
        begin();
        finish();
        for (int i : {0, 2}) {
            cell = i;
            command("Act");
            submit();
        }
        for (int i : {1, 5}) {
            cell = i;
            command("Glyph");
            choice.setSelectedId(1 + glyphs.find('@'), ui::dontSendNotification);
            submit();
        }
        cell = 2;
        command("Fish");
        entry.setText("2 0 1/1");
        choice.setSelectedId(2, ui::dontSendNotification);
        submit();
        command("Event");
        check(t.engine->fish.at(1).stack.at(0).n == 3 && t.engine->fish.at(2).stack.at(0).n == 2,
              "canvas D");
        command("Stop");
        for (int w : {900, 1440}) {
            setSize(w, 760);
            mode = "Trace";
            refresh();
            timerCallback();
            auto image = createComponentSnapshot(getLocalBounds());
            check(image.isValid());
            if (w == 1440 && ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
                ui::FileOutputStream out(
                    ui::File::getCurrentWorkingDirectory().getChildFile("self-test.png"));
                check(ui::PNGImageFormat().writeImageToStream(image, out));
            }
        }
        nestSmoke();
        demo();
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            setSize(1200, 800);
            demo();
            timerCallback();
            ui::FileOutputStream out(
                ui::File::getCurrentWorkingDirectory().getChildFile("Crosscurrent.png"));
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        check(p.w == 23 && p.starts.size() == 2 && p.actions.size() == 4, "Embedded demo load");
        Engine demoEngine(p);
        vector<Stereo> samples(300000);
        demoEngine.render(samples);
        check(!demoEngine.failed && demoEngine.p.c[5 * 23 + 11].p == 12, "Demo branch check");
        setSize(1280, 820);
        command("Nest");
        selectNode(3);
        timerCallback();
        check(number.isVisible() && entry.getHighlightedText() == "440", "Frequency selection");
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(
                ui::File::getCurrentWorkingDirectory().getChildFile("Nest-preview.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        number.setValue(330, ui::sendNotificationSync);
        check(candidate.nodes.at(3).value == 330 && p.ins.at(1).expr.find("440") != string::npos,
              "Slider draft");
        auto *f = nest::form("clip");
        check(f != nullptr);
        stage(nest::replace(candidate, 2, nest::applyForm(candidate, 2, *f, true)), 2);
        check(candidate.nodes.at(2).op == "clip" && candidate.nodes.at(3).op == "wave",
              "Wrapped oscillator");
        auto before = candidate.source;
        entry.setText("(out (mul 1))", false);
        parseTree();
        check(!validText && !apply.isEnabled() && before == candidate.source, "Invalid draft");
        showInstrument();
        check(validText && apply.isEnabled(), "Revert");
        selectNode(2);
        tap('P');
        selectNode(3);
        check(!exchange.isEnabled() && !mixHere.isEnabled() && !moveHere.isEnabled(),
              "Reject descendant");
        selectNode(4);
        check(exchange.isEnabled() && mixHere.isEnabled() && moveHere.isEnabled(),
              "Compatible branches");
        check(proposed.size() == 3 && !apply.isEnabled() && proposed.at(&mixHere).nodes[3].op == "mix",
              "Placement previews");
        check(candidate.nodes[2].op == "wave", "Preview isolation");
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(
                ui::File::getCurrentWorkingDirectory().getChildFile("Placement.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        tap('M');
        check(apply.isEnabled() && candidate.nodes.at(node).op == "mix" && sourceNode < 0,
              "Keyboard mix");
        tap(K::escapeKey);
        check(candidate.nodes.at(2).op == "wave", "Discard draft");
        selectNode(4);
        tap('P');
        selectNode(2);
        tap('S');
        check(candidate.nodes.at(node).op == "env", "Swap draft");
        setSize(1440, 900);
        synthDemo();
        check(mode == "Nest" && number.isVisible() && candidate.nodes.at(node).value == 0.18f,
              "Pulse level");
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile("Synth.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        auto original = p.ins.at(1).expr;
        number.setValue(0.36, ui::sendNotificationSync);
        submit();
        check(Graph(p.ins.at(1).expr).nodes.at(9).value == 0.36f, "Synth apply");
        command("Undo");
        check(p.ins.at(1).expr == original, "Synth undo");
        Engine branch(p);
        branch.render(samples);
        check(!branch.failed && branch.p.c[5 * 23 + 11].p == 12, "Synth branch");
        wanillaDemo();
        check(dialCount == 6 && dials[0].label == "Nume" && dials[0].slider.isEnabled(),
              "Wanilla controls");
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(
                ui::File::getCurrentWorkingDirectory().getChildFile("Wanilla.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        auto beforeWanilla = doc;
        command("Play");
        auto &dial = dials[0].slider;
        dial.onDragStart();
        for (double v : {21., 25., 32.}) {
            dial.setValue(v, ui::sendNotificationSync);
            timerCallback();
        }
        dial.onDragEnd();
        check(t.running && candidate.nodes[node].value == 32.f && p.ins.at(1).expr == candidate.source,
              "Wanilla live edit");
        command("Undo");
        check(t.running && doc == beforeWanilla, "Wanilla gesture history");
        command("Stop");
        Engine voice(p);
        voice.render(samples);
        check(!voice.failed && voice.p.c[5 * 23 + 11].p == 12, "Wanilla branch");
        extendedDemo();
        timerCallback();
        check(dialCount == 6 && dials[0].label == "Up" && dials[5].label == "Time ms 3",
              "Extended controls");
        Engine ext(p);
        ext.render(samples);
        check(!ext.failed && ext.p.c[5 * 23 + 11].p == 12, "Extended branch");
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(
                ui::File::getCurrentWorkingDirectory().getChildFile("Extended.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        songDemo();
        timerCallback();
        {
            Engine song(p);
            song.render(samples);
            auto playing = [&](Id id) { return song.voices.contains(id); };
            check(!song.failed && !song.clipped, "Song render");
            // Six seconds in, the intro has cued the pad and crash and nothing else.
            check(playing(6) && playing(11) && !playing(1) && !playing(8), "Song cues");
        }
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(
                ui::File::getCurrentWorkingDirectory().getChildFile("SpringTide.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        viewSmoke();
        soundSmoke(
            [&](const char *name) {
                timerCallback();
                if (!ui::JUCEApplication::getCommandLineParameters().contains("--snapshot"))
                    return;
                ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile(name));
                out.setPosition(0);
                out.truncate();
                check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()), out));
            });
        aimSmoke();
        for (bool fm : {false, true}) {
            classicDemo(fm);
            timerCallback();
            bool tempo = false, bright = false;
            for (int k = 0; k < dialCount; k++) {
                tempo |= dials[k].label == "Tempo";
                bright |= dials[k].label == "Level 1";
            }
            check(tempo && bright, "Classic controls");
            Engine voice(p);
            voice.render(samples);
            check(!voice.failed && voice.p.c[5 * 23 + 11].p == 12, "Classic branch");
            if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
                ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile(
                    fm ? "GlassKeys.png" : "NightTide.png"));
                out.setPosition(0);
                out.truncate();
                check(ui::PNGImageFormat().writeImageToStream(
                    createComponentSnapshot(getLocalBounds()), out));
            }
        }
        undertowDemo();
        timerCallback();
        check(dialCount == 6 && dials[0].label == "Swnu" && dials[4].label == "Fb",
              "Undertow controls");
        {
            int steps = candidate.ids.at(8);
            Graph longer(nest::mixInput(candidate, steps, true));
            check(longer.nodes.at(longer.ids.at(8)).args.size() == candidate.nodes[steps].args.size() + 1,
                  "Sequence step");
        }
        Engine undertow(p);
        undertow.render(samples);
        check(!undertow.failed && undertow.p.c[5 * 23 + 11].p == 12, "Undertow branch");
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(
                ui::File::getCurrentWorkingDirectory().getChildFile("Undertow.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        glassDemo();
        timerCallback();
        check(glassPanel && dialCount == 6 && scenes[0].isEnabled(), "Tidal Glass controls");
        if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
            ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile("Glass.png"));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(createComponentSnapshot(getLocalBounds()),
                                                          out));
        }
        auto clean = doc;
        for (int k = 0; k < 4; k++) {
            recallScene(k);
            Engine patch(p);
            patch.render(samples);
            float peak = 0, delta = 0;
            for (auto v : samples) {
                check(isfinite(v.l) && isfinite(v.r), "Finite output");
                peak = max({peak, abs(v.l), abs(v.r)});
                delta = max(delta, abs(v.l - v.r));
            }
            check(!patch.failed && peak > .0001f && peak < .5f && delta > .0001f, "Stereo range");
            printf("Scene %d peak %.6f stereo difference %.6f\n", k, peak, delta);
        }
        glassDemo();
        command("Play");
        recallScene(2);
        check(t.running && dials[0].slider.getValue() == 60, "Live scene");
        command("Undo");
        check(t.running && doc == clean, "Scene undo");
        command("Stop");
    }
    void close() {
        confirm([this] {
            t.reset();
            ui::JUCEApplication::quit();
        });
    }
    void resetView() {
        t.reset();
        moving.clear();
        paints.clear();
        events.clear();
        detail.clear();
        live.clear();
        historyIndex = 0;
    }
    void openDoc(J j, filesystem::path path = {}) {
        auto next = decode(j);
        drag = false;
        held.reset();
        preview.clear();
        resetView();
        doc = saved = j;
        file = path;
        remember(file.string());
        p = std::move(next);
        knob = {};
        movingSound = 0;
        shown.clear();
        tuned.clear();
        syncShown();
        undo.clear();
        redo.clear();
        first = last = -1;
        selecting = false;
        behind.clear();
        ahead.clear();
        drafts.clear();
        tool = "Look";
        canvasCell = 0;
        filter = 0;
        instrument = p.ins.empty() ? 1 : p.ins.begin()->first;
        cell = ox = oy = 0;
        selected = p.starts.empty() ? 1 : p.starts.begin()->first;
        mode = "Look";
        resized();
        sz = clamp(min((canvas.getWidth() - 32) / p.w, (canvas.getHeight() - 32) / p.h), 4, 96);
        notice = path.empty() ? "Ready" : path.string();
        refresh();
    }
    void files(bool writing) {
        chooser = make_unique<ui::FileChooser>(
            writing ? "Save Shoal" : "Open Shoal",
            file.empty() ? ui::File::getSpecialLocation(ui::File::userDocumentsDirectory)
                         : ui::File(file.string()),
            "*.shoal");
        using F = ui::FileBrowserComponent;
        chooser->launchAsync(
            (writing ? F::saveMode | F::warnAboutOverwriting : F::openMode) | F::canSelectFiles,
            [this, writing](auto &fc) {
                safe([&] {
                    auto f = fc.getResult();
                    if (f == ui::File{})
                        return;
                    if (writing) {
                        auto path = f.withFileExtension(".shoal").getFullPathName().toStdString();
                        save(path, doc);
                        file = path;
                        remember(file.string());
                        saved = doc;
                        notice = "Saved " + path;
                    } else {
                        auto path = f.getFullPathName().toStdString();
                        openDoc(load(path), path);
                    }
                });
            });
    }
    void glassDemo() {
        openDoc(J::parse(BinaryData::TidalGlass_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Nest");
        selectNode(0);
        notice =
            "Tidal Glass    /    Play, then switch presets. Canvas shows the fish. Nest returns here.";
    }
    void extendedDemo() {
        openDoc(J::parse(BinaryData::CrosscurrentExtended_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Nest");
        selectNode(candidate.nodes.at(candidate.ids.at(3)).args.at(0));
        notice = "Extended    /    Drag Up and Down to change the oscillator shape.";
    }
    void songDemo() {
        openDoc(J::parse(BinaryData::SpringTide_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Look");
        notice = "Spring Tide    /    Notes on the left, sounds on the right. Scroll to zoom in, then drag any number up or down.";
    }
    void crosswindsDemo() {
        openDoc(J::parse(BinaryData::Crosswinds_shoal));
        trails = true;
        selected = 1;
        cell = p.starts.at(1).pos;
        command("Fish");
        notice = "Crosswinds    /    Play, then Stop and drag from a fish to aim it anywhere.";
    }
    void classicDemo(bool fm) {
        openDoc(J::parse(fm ? BinaryData::GlassKeys_shoal : BinaryData::NightTide_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Nest");
        selectNode(candidate.nodes.at(candidate.ids.at(13)).args.at(1));
        notice = fm ? "Glass Keys    /    FM: one horn bends another. Lower Level 1 for a softer strike."
                    : "Night Tide    /    Subtractive: saws into a filter. Level 1 opens it, Level 2 sets where it closes.";
    }
    void undertowDemo() {
        openDoc(J::parse(BinaryData::Undertow_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Nest");
        selectNode(candidate.nodes.at(candidate.ids.at(9)).args.at(1));
        notice = "Undertow    /    Plucked strings, grains and water drops. Lower Fb for shorter notes.";
    }
    void wanillaDemo() {
        openDoc(J::parse(BinaryData::CrosscurrentWanilla_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Nest");
        selectNode(candidate.nodes.at(candidate.ids.at(7)).args.at(0));
        notice = "Live controls update the instrument directly. Play to listen.";
    }
    void synthDemo() {
        openDoc(J::parse(BinaryData::CrosscurrentSynth_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Nest");
        selectNode(9);
        notice = "Pulse level   /   Drag the slider, then Apply instrument. Space plays.";
    }
    void demo() {
        openDoc(J::parse(BinaryData::Crosscurrent_shoal));
        trails = true;
        selected = 2;
        notice = "Crosscurrent   /   Play to start. Signal goes left, silence goes right.";
    }
    void menu() {
        ui::PopupMenu m;
        int i = 0;
        for (auto s :
             {"New", "Open...", "Save", "Save As...", "A   Geometry", "B   Snapshot", "C   Feedback",
              "D   Orientation", "Capture current grid", "Indexed monochrome", "Fit grid",
              "Export recorded run...", "Command palette   Cmd/Ctrl K", "Assign shortcut...", "Trails",
              "Reduced motion", "UI scale   100%", "UI scale   115%", "UI scale   130%"})
            m.addItem(++i, s);
        m.addItem(34, "Reset panel sizes");
        m.addItem(36, "Put sounds on the grid", !p.ins.empty());
        m.addItem(37, "Take sounds off the grid", !shown.empty());
        m.addItem(35, "Demo   Crosswinds (any direction)");
        m.addItem(33, "Demo   Spring Tide (full song)");
        m.addItem(32, "Demo   Night Tide (subtractive)");
        m.addItem(31, "Demo   Glass Keys (FM)");
        m.addItem(30, "Demo   Undertow");
        m.addItem(29, "Demo   Tidal Glass");
        m.addItem(28, "Demo   Crosscurrent Extended");
        m.addItem(27, "Demo   Crosscurrent Wanilla");
        m.addItem(26, "Demo   Crosscurrent Synth");
        m.addItem(25, "Demo   Crosscurrent");
        m.addItem(23, "Retry selected suspended fish");
        ui::PopupMenu buffering;
        {
            lock_guard guard(t.lock);
            buffering.addItem(20, "Two blocks", !t.engine, t.reserve == 0);
            buffering.addItem(21, "32 ms", !t.engine, t.reserve == 32);
            buffering.addItem(22, "128 ms", !t.engine, t.reserve == 128);
            buffering.addItem(24, "500 ms (high latency)", !t.engine, t.reserve == 500);
        }
        m.addSubMenu("Playback reserve (stop to change)", buffering);
        ui::PopupMenu recentMenu;
        for (int n = 0; n < int(recent.size()); n++)
            recentMenu.addItem(100 + n, recent[n]);
        if (!recent.empty())
            m.addSubMenu("Open recent", recentMenu);
        m.showMenuAsync(
            ui::PopupMenu::Options().withTargetComponent(buttons["File"].get()), [this](int k) {
                if (k)
                    safe([&] {
                        if (k >= 100) {
                            auto path = recent.at(k - 100);
                            confirm([this, path] { openDoc(load(path), path); });
                        } else if (k == 13 || k == 14)
                            palette(k == 14);
                        else if (k == 15)
                            trails = !trails;
                        else if (k == 16)
                            reduced = !reduced;
                        else if (k == 36 || k == 37)
                            placeSounds(k == 36);
                        else if (k == 35)
                            confirm([this] { crosswindsDemo(); });
                        else if (k == 34)
                            resetPanes();
                        else if (k == 33)
                            confirm([this] { songDemo(); });
                        else if (k == 31 || k == 32)
                            confirm([this, k] { classicDemo(k == 31); });
                        else if (k == 30)
                            confirm([this] { undertowDemo(); });
                        else if (k == 29)
                            confirm([this] { glassDemo(); });
                        else if (k == 28)
                            confirm([this] { extendedDemo(); });
                        else if (k == 27)
                            confirm([this] { wanillaDemo(); });
                        else if (k == 26)
                            confirm([this] { synthDemo(); });
                        else if (k == 25)
                            confirm([this] { demo(); });
                        else if (k == 23) {
                            U gen;
                            {
                                lock_guard guard(t.lock);
                                gen = t.generation;
                            }
                            auto ack =
                                t.schedule(0, gen, [id = selected](Engine &e) { e.resume(id); }).get();
                            timeline.recordResume(ack.frame, selected);
                            notice = "Retry scheduled for fish " + to_string(selected);
                        } else if (k >= 20) {
                            lock_guard guard(t.lock);
                            check(!t.engine, "Stop before changing the reserve");
                            t.buffering(k == 20 ? 0 : k == 21 ? 32 : k == 22 ? 128 : 500);
                            notice =
                                t.reserve == 500
                                    ? "500 ms reserve. Live changes take about half a second to hear."
                                    : "Playback reserve changed";
                        } else if (k >= 17)
                            ui::Desktop::getInstance().setGlobalScaleFactor(1.f + .15f * (k - 17));
                        else if (k == 3 || k == 4) {
                            if (k == 4 || file.empty())
                                files(true);
                            else {
                                save(file, doc);
                                saved = doc;
                                notice = "Saved";
                            }
                        } else if (k == 9) {
                            auto grid = p;
                            {
                                lock_guard guard(t.lock);
                                check(bool(t.engine), "Run a project first");
                                grid.c = t.engine->p.c;
                            }
                            J j = doc;
                            putCells(j, grid);
                            change(j);
                        } else if (k == 10)
                            mono = !mono;
                        else if (k == 12) {
                            auto recorded = timeline.exportDocument();
                            chooser = make_unique<ui::FileChooser>(
                                "Export recorded run",
                                ui::File::getSpecialLocation(ui::File::userDocumentsDirectory),
                                "*.shoal");
                            chooser->launchAsync(
                                ui::FileBrowserComponent::saveMode |
                                    ui::FileBrowserComponent::warnAboutOverwriting |
                                    ui::FileBrowserComponent::canSelectFiles,
                                [this, recorded](auto &fc) {
                                    safe([&] {
                                        auto f = fc.getResult();
                                        if (f != ui::File{}) {
                                            save(f.withFileExtension(".shoal")
                                                     .getFullPathName()
                                                     .toStdString(),
                                                 recorded);
                                            notice = "Run exported. Use --replay at the recorded rate.";
                                        }
                                    });
                                });
                        } else if (k == 11) {
                            fit();
                        } else
                            confirm([this, k] {
                                if (k == 1) {
                                    openDoc(blank());
                                    notice = "Blank grid has no wait.";
                                } else if (k == 2)
                                    files(false);
                                else {
                                    const char *data[] = {
                                        BinaryData::geometry_shoal, BinaryData::snapshot_shoal,
                                        BinaryData::feedback_shoal, BinaryData::orientation_shoal};
                                    openDoc(J::parse(data[k - 5]));
                                }
                            });
                    });
            });
    }
    void change(J j, int direction = 0, bool dialEdit = false, bool merge = false) {
        if (j == doc)
            return;
        auto next = decode(j);
        if (next.w != p.w || next.h != p.h) {
            check(!t.running, "Stop before changing dimensions");
            first = last = -1;
            resetView();
        } else {
            int rate;
            U generation;
            bool active;
            {
                lock_guard guard(t.lock);
                active = bool(t.engine);
                rate = t.fs;
                generation = t.generation;
            }
            if (active) {
                check(j.at("fish") == doc.at("fish"), "Stop to change authored starts");
                auto task = async(launch::async, [&next, rate] {
                    map<Id, Graph> compiled;
                    for (auto &[id, z] : next.ins)
                        compiled.emplace(id, Graph(z.expr, rate));
                    return compiled;
                });
                auto compiled = task.get();
                auto ack =
                    t.schedule(0, generation,
                               [this, &next, compiled = std::move(compiled)](Engine &engine) mutable {
                                   engine.edit(p, next, std::move(compiled));
                               })
                        .get();
                timeline.record(ack.frame, j);
            }
        }
        if (direction >= 0 && !merge) {
            undo.push_back(doc);
            if (undo.size() > 100)
                undo.erase(undo.begin());
        }
        if (direction < 0) {
            redo.push_back(doc);
            undo.pop_back();
        } else if (direction > 0)
            redo.pop_back();
        else
            redo.clear();
        p = std::move(next);
        doc = std::move(j);
        syncShown();
        cell = min(cell, p.w * p.h - 1);
        notice = "Edited";
        if (!dialEdit)
            refresh();
    }
    int first = -1, last = -1;
    bool selecting = false;
    void transform(string op) {
        check(first >= 0 && last >= 0, "Select two corners first");
        int x = min(first % p.w, last % p.w), y = min(first / p.w, last / p.w),
            w = abs(first % p.w - last % p.w) + 1, h = abs(first / p.w - last / p.w) + 1;
        bool copy = op == "Copy", place = op == "Move" || copy;
        int left = place ? cell % p.w : x, top = place ? cell / p.w : y;
        auto grid = p;
        auto j = doc;
        map<int, int> target;
        for (int b = 0; b < h; b++)
            for (int a = 0; a < w; a++) {
                int i = p.at(x + a, y + b),
                    dx = op == "Turn"   ? h - b - 1
                         : op == "Flip" ? w - a - 1
                                        : a,
                    dy = op == "Turn" ? a : b;
                int k = p.at(left + dx, top + dy, false);
                check(k >= 0, "Selection outside grid");
                target[i] = k;
                if (!copy)
                    grid.c[i] = {};
            }
        for (auto [i, k] : target) {
            check(grid.c[k] == Cell{}, "Selection overlaps another cell");
            grid.c[k] = p.c[i];
        }
        if (!copy) {
            for (auto &f : j["fish"]) {
                int i = p.at(f.at("x"), f.at("y"));
                if (target.count(i)) {
                    f["x"] = target[i] % p.w;
                    f["y"] = target[i] / p.w;
                }
            }
            for (auto &a : j["instruments"])
                if (a.contains("anchor")) {
                    int i = p.at(a["anchor"][0], a["anchor"][1]);
                    if (target.count(i))
                        a["anchor"] = {target[i] % p.w, target[i] / p.w};
                }
        }
        putCells(j, grid);
        change(j);
        first = p.at(left, top);
        last = p.at(left + (op == "Turn" ? h : w) - 1, top + (op == "Turn" ? w : h) - 1);
    }
    void command(string name) {
        if (drag) {
            drag = false;
            held.reset();
            preview.clear();
        }
        grabKeyboardFocus();
        if (name == "Move" || name == "Copy" || name == "Turn" || name == "Flip")
            transform(name);
        else if (name == "File")
            menu();
        else if (name == "Play") {
            {
                lock_guard guard(t.lock);
                if (!t.engine)
                    timeline.start(doc, t.fs);
            }
            t.toggle(p);
            notice = t.running ? "Running" : "Paused";
        } else if (name == "Stop" || name == "PANIC") {
            resetView();
            notice = name == "Stop" ? "Stopped" : "Silenced and reset";
        } else if (name == "Mute")
            t.ring.mute = !t.ring.mute;
        else if (name == "Panel") {
            panel = !panel;
            resized();
        } else if (name == "Undo") {
            if (!undo.empty())
                change(undo.back(), -1);
        } else if (name == "Redo") {
            if (!redo.empty())
                change(redo.back(), 1);
        } else if (name == "Step" || name == "Event") {
            lock_guard guard(t.lock);
            check(!t.running && !t.ring.fill(), "Stop before stepping");
            if (!t.engine)
                timeline.start(doc, t.fs);
            t.init(p);
            t.engine->step(name == "Event");
            notice = "Debug cursor";
        } else {
            panel = true;
            if (name == "Nest" && mode == "Nest") {
                resized();
                return;
            }
            Id part = currentPart();
            if (!part)
                part = partAt(cell);
            enter(name != "Canvas" ? name : view(mode) == "Canvas" ? mode : tool);
            if (mode == "Nest" && part)
                instrument = part;
            refresh();
            openDraft();
        }
        repaint();
    }
    void choose(int i) {
        color = i;
        if (mode != "Rect" && mode != "Fill")
            enter("Pen");
        refresh();
        grabKeyboardFocus();
    }
    void refresh() {
        choice.clear(ui::dontSendNotification);
        string s;
        int k = 0;
        if (mode == "Nest") {
            int current = 1;
            choice.addItem("New instrument", 1);
            k = 1;
            for (auto &[id, z] : p.ins) {
                choice.addItem(to_string(id) + "   " + z.name, ++k);
                if (instrument == id)
                    current = k;
            }
            choice.setSelectedId(current, ui::dontSendNotification);
            showInstrument();
            resized();
            return;
        }
        if (mode == "Glyph") {
            for (char c : glyphs)
                choice.addItem(c == ' ' ? "Clear glyph" : S::charToString(c), ++k);
            choice.setSelectedId(1 + int(glyphs.find(p.c[cell].g)), ui::dontSendNotification);
        }
        if (mode == "Grid") {
            s = to_string(p.w) + " " + to_string(p.h) + " " + to_string(int(p.wx)) + " " +
                to_string(int(p.wy)) + " " + to_string(p.bpm) + " " + to_string(p.units) + " " +
                to_string(p.gain) + " " + to_string(p.travel.n) + "/" + to_string(p.travel.d) + " " +
                to_string(p.seed) + " " + (p.small ? "i8" : "checked");
        }
        if (mode == "Act") {
            choice.addItem("Clear action", 1);
            choice.addItem("Push depth", 2);
            choice.addItem("Wait one unit", 3);
            choice.addItem("Yield", 4);
            choice.addItem("Trigger", 5);
            choice.addItem("Turn to a heading", 7);
            choice.addItem("Change the number here", 8);
            choice.addItem("Jump to a cell", 9);
            choice.addItem("Custom / shared ID", 6);
            for (auto &a : doc.value("actions", J::array()))
                if (a.at("id") == p.c[cell].action)
                    s = to_string(p.c[cell].action) + " " + a.at("op").get<string>() + " " +
                        a.at("args").dump();
            if (s.empty())
                s = "1 push [{\"geo\":\"depth\"}]";
            choice.setSelectedId(6, ui::dontSendNotification);
        }
        if (mode == "Fish") {
            Start f;
            if (p.starts.count(selected))
                f = p.starts.at(selected);
            aimed = f;
            listHeadings();
            s = to_string(selected) + " " + to_string(f.ins) + " " + to_string(f.rate.n) + "/" +
                to_string(f.rate.d);
            for (auto v : f.stack)
                s += " " + to_string(v.n) + (v.type == 'r' ? "/" + to_string(v.d) : "");
        }
        if (mode == "Trace")
            s = to_string(filter);
        if (mode == "Look")
            s = to_string(cell % p.w) + " " + to_string(cell / p.w) + " " + to_string(selected);
        entry.setText(s, false);
        resized();
        repaint();
    }
    void pick() {
        if (mode == "Nest") {
            int k = choice.getSelectedId();
            openPart(k <= 1 ? (p.ins.empty() ? 1 : p.ins.rbegin()->first + 1)
                            : next(p.ins.begin(), k - 2)->first);
            return;
        }
        if (mode == "Fish") {
            takeHeading();
            repaint();
        }
        if (mode == "Act") {
            int k = choice.getSelectedId();
            string a[] = {"", "", "push [{\"geo\":\"depth\"}]", "wait [1]", "yield []", "trigger []"};
            if (k >= 7 && k <= 9)
                entry.setText(to_string(p.actions.empty() ? 1 : p.actions.rbegin()->first + 1) +
                              (k == 7   ? " heading [2, 1]"
                               : k == 8 ? " tune [1, 0, 127]"
                                        : " jump [0, 0]"));
            if (k >= 2 && k <= 5)
                entry.setText(to_string(p.actions.empty() ? 1 : p.actions.rbegin()->first + 1) + " " +
                              a[k]);
        }
    }
    void submit() {
        auto j = doc;
        auto grid = p;
        auto &c = grid.c[cell];
        string s = entry.getText().toStdString();
        istringstream in(s);
        if (mode == "Nest") {
            Graph compiled(s);
            istringstream id(identifier.getText().toStdString());
            string name;
            check(bool(id >> instrument) && instrument);
            getline(id >> ws, name);
            J z = {{"id", instrument}, {"name", name}, {"expr", compiled.print()}};
            if (anchored.getToggleState())
                z["anchor"] = {cell % p.w, cell / p.w};
            upsert(j["instruments"], instrument, z);
        } else if (mode == "Glyph")
            c.g = glyphs.at(choice.getSelectedId() - 1);
        else if (mode == "Trace") {
            check(bool(in >> filter));
            if (filter)
                selected = filter;
            historyIndex = 0;
            grabKeyboardFocus();
            return;
        } else if (mode == "Look") {
            int x, y;
            check(bool(in >> x >> y));
            Id focus;
            if (in >> focus)
                selected = focus;
            int i = p.at(x, y, false);
            check(i >= 0);
            cell = i;
            ox = max(0, x * sz - canvas.getWidth() / 2);
            oy = max(0, y * sz - canvas.getHeight() / 2);
            refresh();
            return;
        } else if (mode == "Grid") {
            int w, h, bpm, units;
            bool wx, wy;
            double gain;
            check(bool(in >> w >> h >> wx >> wy >> bpm >> units >> gain),
                  "Enter width height wrapX wrapY BPM units gain");
            auto &g = j["grid"];
            g["width"] = w;
            g["height"] = h;
            g["wrapX"] = wx;
            g["wrapY"] = wy;
            j["settings"]["bpm"] = bpm;
            j["settings"]["unitsPerQuarter"] = units;
            j["settings"]["masterGain"] = gain;
            int n, d;
            char slash;
            Id seed;
            string arithmetic;
            in >> ws;
            if (!in.eof()) {
                check(bool(in >> n >> slash >> d >> seed >> arithmetic) && slash == '/',
                      "Append travel n/d, seed and checked or i8");
                j["settings"]["travel"] = {n, d};
                j["settings"]["seed"] = seed;
                j["settings"]["arithmetic"] = arithmetic;
            }
        } else if (mode == "Act") {
            if (choice.getSelectedId() == 1)
                c.action = 0;
            else {
                string op, args;
                check(bool(in >> c.action >> op));
                getline(in >> ws, args, '\0');
                upsert(j["actions"], c.action,
                       J{{"id", c.action}, {"op", op}, {"args", J::parse(args)}});
            }
        } else if (mode == "Fish") {
            Id ins;
            int n, d;
            char sep;
            check(bool(in >> selected >> ins >> n >> sep >> d) && sep == '/' && selected,
                  "Enter ID instrument rate and stack");
            int dir = choice.getSelectedId();
            takeHeading();
            J f;
            if (dir != 5) {
                f = {{"id", selected},     {"x", cell % p.w},
                     {"y", cell / p.w},    {"dir", headingJson(aimed.d, aimed.hx, aimed.hy)},
                     {"instrument", ins},  {"rate", {n, d}},
                     {"stack", J::array()}};
                string val;
                while (in >> val) {
                    auto slash = val.find('/');
                    if (val.starts_with("fixed:"))
                        f["stack"].push_back(J{{"fixedRaw", stoi(val.substr(6))}});
                    else if (slash == string::npos)
                        f["stack"].push_back(J::parse(val));
                    else
                        f["stack"].push_back(J{{"ratio", {stoi(val), stoi(val.substr(slash + 1))}}});
                }
                for (auto &a : j["fish"])
                    if (a.at("id") == selected && a.contains("registers"))
                        f["registers"] = a.at("registers");
            }
            upsert(j["fish"], selected, f);
        }
        putCells(j, grid);
        change(j);
        grabKeyboardFocus();
    }
    int index(ui::Point<int> pt) {
        int x = pt.x - canvas.getX() - 16 + ox, y = pt.y - canvas.getY() - 16 + oy;
        return !canvas.contains(pt) || x < 0 || y < 0 ? -1 : p.at(x / sz, y / sz, false);
    }
    R box(int i) const {
        return {canvas.getX() + 16 + i % p.w * sz - ox, canvas.getY() + 16 + i / p.w * sz - oy, sz, sz};
    }
    void begin() {
        if (mode == "Select") {
            if (!selecting)
                first = cell;
            last = cell;
            selecting = !selecting;
            return;
        }
        if (mode == "Pick") {
            choose(p.c[cell].p);
            return;
        }
        if (mode == "Fish" || mode == "Act" || mode == "Glyph") {
            safe([&] { submit(); });
            return;
        }
        if (mode == "Pen" || mode == "Rect" || mode == "Fill" || mode == "Erase") {
            start = cell;
            drag = true;
            preview = p.c;
            stroke();
        } else
            refresh();
    }
    void stroke() {
        Grid g;
        g.w = p.w;
        g.h = p.h;
        g.c = mode == "Rect" ? p.c : preview;
        draw(g, mode == "Rect" ? start : cell, cell, mode == "Erase" ? 0 : color, mode);
        preview.swap(g.c);
        repaint();
    }
    void finish() {
        if (!drag)
            return;
        drag = false;
        auto j = doc;
        Grid g = p;
        g.c.swap(preview);
        preview.clear();
        putCells(j, g);
        safe([&] { change(j); });
    }
    void mouseDown(const ui::MouseEvent &e) override {
        grabKeyboardFocus();
        if (mode == "Nest") {
            if (!validText)
                return;
            draggedBody = bodyHit(e.getPosition());
            dragSource = -1;
            int h = hit(e.getPosition());
            if (h >= 0) {
                selectNode(h);
                if (!e.mods.isPopupMenu() && draggedBody < 0 && sourceNode < 0)
                    dragSource = h;
                if (e.mods.isPopupMenu())
                    safe([&] { library(false); });
                else if (e.getNumberOfClicks() == 2) {
                    if (candidate.nodes[h].args.empty()) {
                        operand.grabKeyboardFocus();
                        operand.selectAll();
                    } else
                        setFocusNode(h);
                }
            }
            return;
        }
        int i = index(e.getPosition());
        if (i < 0)
            return;
        if (soundMode() && !e.mods.isPopupMenu() && soundDown(i, e.getPosition(), e.getNumberOfClicks()))
            return;
        cell = i;
        if (mode == "Note") {
            safe([&] { noteDown(e.getPosition(), e.mods.isPopupMenu()); });
            repaint();
            return;
        }
        if (e.mods.isPopupMenu()) {
            enter("Look");
            for (auto &[id, f] : p.starts)
                if (f.pos == cell)
                    selected = id;
            refresh();
            return;
        }
        if (mode == "Fish") {
            aimDown(i);
            return;
        }
        if (mode == "Look" && e.getNumberOfClicks() == 2) {
            if (partAt(cell))
                safe([&] { command("Nest"); });
            else
                notice = "No part here. Double-click a painted shape to open its sound.";
            return;
        }
        begin();
    }
    void mouseDrag(const ui::MouseEvent &e) override {
        if (mode == "Nest") {
            if (!validText)
                return;
            int h = hit(e.getPosition());
            if (h == previewNode)
                return;
            previewNode = h;
            validDrop = false;
            if (h > 0) {
                try {
                    if (draggedBody >= 0) {
                        auto n = candidate.nodes.at(h);
                        auto s = candidate.source;
                        Graph test(s.replace(n.begin, n.end - n.begin, "(anchor 0 0 a)"));
                        notice = "Release to choose a live property or copied number";
                    } else {
                        int from = sourceNode > 0 ? sourceNode : dragSource;
                        string options;
                        for (auto [how, name] :
                             {pair{Placement::Swap, "Swap"}, pair{Placement::Replace, "Move"},
                              pair{Placement::Mix, "Mix"}}) {
                            try {
                                nest::place(candidate, from, h, how);
                                options += "   " + string(name);
                            } catch (const exception &) {
                            }
                        }
                        check(!options.empty(),
                              "Invalid destination. Check ancestry, references and input type.");
                        notice = "Release to choose" + options;
                    }
                    validDrop = true;
                } catch (exception &error) {
                    notice = error.what();
                }
            }
            repaint();
            return;
        }
        if (knob.part || movingSound) {
            soundDrag(e.getPosition(), e.mods.isShiftDown());
            return;
        }
        if (held) {
            noteDrag(e.getPosition());
            return;
        }
        if (aimFrom >= 0) {
            auto to = gridCell(e.getPosition());
            aimAt(to.x - aimFrom % p.w, to.y - aimFrom / p.w);
            return;
        }
        int i = index(e.getPosition());
        if (mode == "Select" && i >= 0 && first >= 0) {
            last = i;
            selecting = false;
            repaint();
        }
        if (drag && i >= 0 && i != cell && mode != "Fill") {
            cell = i;
            stroke();
        }
    }
    void mouseUp(const ui::MouseEvent &e) override {
        if (mode == "Nest") {
            if (!validText)
                return;
            int h = hit(e.getPosition());
            previewNode = -1;
            if (draggedBody >= 0) {
                int index = draggedBody;
                draggedBody = -1;
                propertyMenu(h >= 0 ? h : node, index);
                return;
            }
            int from = dragSource;
            dragSource = -1;
            if (h > 0 && from > 0 && h != from && e.mouseWasDraggedSinceMouseDown()) {
                safe([&] {
                    pickUp(from);
                    selectNode(h);
                });
            }
            repaint();
            return;
        }
        if (knob.part || movingSound) {
            safe([&] { soundUp(); });
            return;
        }
        if (aimFrom >= 0) {
            auto to = gridCell(e.getPosition());
            aimUp(to == ui::Point<int>(aimFrom % p.w, aimFrom / p.w) ? aimFrom : -1);
            return;
        }
        if (held)
            safe([&] { commitNotes(); });
        finish();
    }
    void mouseWheelMove(const ui::MouseEvent &e, const ui::MouseWheelDetails &w) override {
        if (mode == "Nest") {
            bodyPage += w.deltaY > 0 ? -1 : 1;
            repaint();
            return;
        }
        if (mode == "Trace") {
            historyIndex =
                clamp(historyIndex + (w.deltaY > 0 ? 1 : -1), 0, max(0, int(events.size()) - 1));
            return;
        }
        zoomAt(w.deltaY > 0 ? max(1, sz / 8) : -max(1, sz / 8), e.getPosition());
    }
    // Keeps the cell under the pointer where it is.
    void zoomAt(int delta, ui::Point<int> pt) {
        int n = clamp(sz + delta, 3, 128);
        double x = double(pt.x - canvas.getX() - 16 + ox) / sz, y = double(pt.y - canvas.getY() - 16 + oy) / sz;
        ox = max(0, int(lround(x * n)) - (pt.x - canvas.getX() - 16));
        oy = max(0, int(lround(y * n)) - (pt.y - canvas.getY() - 16));
        sz = n;
        repaint();
    }
    void zoom(int delta) {
        int n = clamp(sz + delta, 3, 128);
        ox = max(0, ox + cell % p.w * (n - sz));
        oy = max(0, oy + cell / p.w * (n - sz));
        sz = n;
        repaint();
    }
    bool keyPressed(const K &k, ui::Component *origin) override {
        try {
            return handleKey(k, origin);
        } catch (const exception &e) {
            notice = e.what();
            return true;
        }
    }
    bool handleKey(const K &k, ui::Component *origin) {
        int key = k.getKeyCode();
        auto mods = k.getModifiers();
        if (key == K::F12Key) {
            command("PANIC");
            return true;
        }
        if (mods.isCommandDown() && ((key >= '1' && key <= '4') || key == '[' || key == ']')) {
            safe([&] {
                if (key == '[' || key == ']')
                    travel(key == '[');
                else
                    command(views[key - '1']);
            });
            return true;
        }
        if (entry.hasKeyboardFocus(true) || operand.hasKeyboardFocus(true) ||
            identifier.hasKeyboardFocus(true)) {
            if (key == K::escapeKey) {
                refresh();
                grabKeyboardFocus();
                return true;
            }
            if (key == K::returnKey && mods.isCommandDown()) {
                safe([&] { submit(); });
                return true;
            }
            return false;
        }
        if (!remap.empty()) {
            if (key >= 'A' && key <= 'Z') {
                shortcuts[key] = remap;
                notice = remap + " assigned";
            } else
                notice = "Assignment cancelled";
            remap.clear();
            return true;
        }
        if (!mods.isCommandDown() && shortcuts.count(key)) {
            safe([&] { command(shortcuts[key]); });
            return true;
        }
        if (mods.isCommandDown()) {
            if (key == 'K')
                palette();
            else if (key == K::upKey || key == K::downKey)
                safe([&] { stepPart(key == K::upKey ? -1 : 1); });
            else if (key == 'Z')
                command(mods.isShiftDown() ? "Redo" : "Undo");
            else if (key == 'S')
                safe([&] {
                    if (file.empty() || mods.isShiftDown())
                        files(true);
                    else {
                        save(file, doc);
                        saved = doc;
                        notice = "Saved";
                    }
                });
            else if (key == 'O')
                confirm([this] { files(false); });
            else
                return false;
            return true;
        }
        if (origin != this && key == K::returnKey)
            return false;
        if (held) {
            if (key == K::escapeKey) {
                held.reset();
                drag = false;
                preview.clear();
                notice = "Edit cancelled";
                repaint();
            }
            return true;
        }
        if (soundMode() && (key == ',' || key == '.') && nudgeNumber(key == '.' ? 1 : -1)) {
            repaint();
            return true;
        }
        if (mode == "Note" && noteKey(key, mods))
            return true;
        if (mode == "Nest" && key == K::escapeKey) {
            if (validText && sourceNode > 0)
                pickUp(-1);
            else if (edited())
                showInstrument();
            else
                command("Canvas");
            return true;
        }
        if (mode == "Nest" && validText && node >= 0) {
            if (key == 'P') {
                pickUp(sourceNode > 0 ? -1 : node);
                return true;
            }
            if (sourceNode > 0 && (key == 'S' || key == 'R' || key == 'M')) {
                placeHere(key == 'S'   ? Placement::Swap
                          : key == 'M' ? Placement::Mix
                                       : Placement::Replace);
                return true;
            }
            if (key == 'I' || key == 'W') {
                library(key == 'W');
                return true;
            }
            if (key == K::upKey) {
                int p = nest::parent(candidate, node);
                if (p >= 0)
                    selectNode(p);
                return true;
            }
            if (key == K::downKey) {
                auto &children = candidate.nodes.at(node).args;
                if (!children.empty())
                    selectNode(children.front());
                return true;
            }
            if (key == 'Z') {
                setFocusNode(node);
                return true;
            }
        }
        if (mode == "Nest" && validText && key >= '1' && key <= '9') {
            int k = key - '1';
            if (k < int(chips.size()))
                propertyMenu(node, chips[k].second);
            return true;
        }
        if (mode == "Nest" && (key == K::pageDownKey || key == K::pageUpKey)) {
            bodyPage += key == K::pageDownKey ? 1 : -1;
            repaint();
            return true;
        }
        if (mode == "Nest" && validText && (key == K::rightKey || key == K::leftKey) &&
            !candidate.nodes.empty())
            selectNode(mod(node + (key == K::rightKey ? 1 : -1), candidate.nodes.size()));
        else if (key == K::spaceKey)
            command(mods.isShiftDown() ? "Stop" : "Play");
        else if (key == K::returnKey)
            command(mods.isShiftDown() ? "Event" : "Step");
        else if (key >= '1' && key <= '6')
            choose(2 + key - '1' + 6 * (color < 2 ? 1 : (color - 2) / 6));
        else if (key == '[' || key == ']')
            choose(clamp(color + (key == '[' ? -6 : 6), 2, 19));
        else if (key == 'R' || key == 'M')
            safe([&] { transform(key == 'R' ? "Turn" : "Flip"); });
        else if (key == 'T')
            trails = !trails;
        else if (key == '0' && mode != "Nest")
            fit();
        else if (key == 'H')
            command("Panel");
        else if (key == 'F')
            command("Fish");
        else if (key == 'G')
            command("Glyph");
        else if (key == 'N')
            command("Note");
        else if (key == 'P')
            command("Pen");
        else if (key == '=' || key == '-')
            zoom(key == '=' ? 2 : -2);
        else if (key == 'W' || key == 'A' || key == 'S' || key == 'D') {
            ox = max(0, ox + sz * 3 * ((key == 'D') - (key == 'A')));
            oy = max(0, oy + sz * 3 * ((key == 'S') - (key == 'W')));
        } else if (key == 'X') {
            if (drag)
                finish();
            else {
                begin();
                if (mode != "Rect")
                    finish();
            }
        } else if (key == K::tabKey && origin == this && mode == "Look") {
            command("Nest");
        } else if (key == K::escapeKey) {
            drag = false;
            preview.clear();
            enter("Look");
            refresh();
        } else {
            int d = key == K::rightKey  ? 0
                    : key == K::downKey ? 1
                    : key == K::leftKey ? 2
                    : key == K::upKey   ? 3
                                        : -1;
            if (d < 0)
                return false;
            int i = p.step(cell, d);
            if (mode == "Fish") {
                int dx = (d == 0) - (d == 2), dy = (d == 1) - (d == 3);
                if (mods.isShiftDown()) // Shift leans the heading by one cell instead.
                    aimAt((aimed.hx ? aimed.hx : (aimed.d == 0) - (aimed.d == 2)) + dx,
                          (aimed.hx ? aimed.hy : (aimed.d == 1) - (aimed.d == 3)) + dy);
                else
                    aimAt(dx, dy);
                return true;
            }
            if (i >= 0) {
                cell = i;
                if (drag)
                    stroke();
                if (mode == "Look")
                    refresh();
                auto r = box(cell);
                ox = max(0, ox + max(0, r.getRight() - canvas.getRight()) +
                                min(0, r.getX() - canvas.getX()));
                oy = max(0, oy + max(0, r.getBottom() - canvas.getBottom()) +
                                min(0, r.getY() - canvas.getY()));
            }
        }
        repaint();
        return true;
    }
    void resized() override {
        int w = getWidth(), h = getHeight(), x = 104;
        if ((w < 1050) != narrow) {
            narrow = w < 1050;
            panel = !narrow;
        }
        for (auto name : top) {
            int bw = min(78, (w - 112) / 10);
            buttons[name]->setBounds(x, 8, bw - 4, 32);
            x += bw;
        }
        int rail = 52;
        layoutPanes(rail, w, h);
        R bar(4, 46, w - 8, 32);
        backButton.setBounds(bar.removeFromLeft(34).withTrimmedRight(4));
        forwardButton.setBounds(bar.removeFromLeft(34).withTrimmedRight(4));
        bar.removeFromLeft(10);
        for (auto name : views)
            buttons[name]->setBounds(bar.removeFromLeft(min(108, w / 10)).withTrimmedRight(4));
        nextPart.setBounds(bar.removeFromRight(34).withTrimmedLeft(4));
        parts.setBounds(bar.removeFromRight(224));
        priorPart.setBounds(bar.removeFromRight(34).withTrimmedRight(4));
        bar.removeFromRight(10);
        fitButton.setBounds(bar.removeFromRight(52));
        int y = 56 + strip;
        for (auto name : tools) {
            int step = min(36, (h - 90 - strip) / int(tools.size()));
            buttons[name]->setBounds(4, y, 44, step - 3);
            y += step;
        }
        for (int i = 0; i < 20; i++) {
            auto &b = *buttons["p" + to_string(i)];
            b.setVisible(panel && showsPaint());
            int k = i < 2 ? 18 + i : i - 2;
            int step = (inner() + 3) / 6;
            b.setBounds(side.getX() + 16 + k % 6 * step, side.getY() + 42 + k / 6 * 28, step - 3, 25);
        }
        bool fields = panel && (mode == "Glyph" || mode == "Fish" || mode == "Act" || mode == "Grid" ||
                                mode == "Look" || mode == "Trace");
        bool dropdown = fields && (mode == "Glyph" || mode == "Fish" || mode == "Act");
        choice.setVisible(dropdown);
        entry.setVisible(fields && mode != "Glyph");
        apply.setVisible(fields);
        int left = side.getX() + 16;
        int at = fieldTop() + 40;
        choice.setBounds(left, at, inner(), 28);
        entry.setBounds(left, at + (dropdown ? 34 : 0), inner(), 54);
        apply.setBounds(left, at + (mode == "Glyph" ? 34 : dropdown ? 94 : 60), inner(), 28);
        nestLayout();
    }
    void timerCallback() override {
        if (pendingDial >= 0)
            safe([&] { commitDial(pendingDial); });
        soundTick();
        if (mode == "Nest")
            selectAtCaret();
        describe();
        shared_ptr<const Transport::Inspection> snapshot;
        vector<Event> visible;
        {
            unique_lock guard(t.lock, try_to_lock);
            if (!guard)
                return;
            bool debugging = t.engine && !t.running && !t.ring.fill() && !t.ring.tail;
            U audible = debugging ? t.engine->frame : t.displayOrigin + t.ring.tail.load();
            stats = "Audio " + to_string(t.fs) + " Hz    Read " + to_string(audible) + "    Render " +
                    to_string(t.engine ? t.engine->frame : 0) + "    FIFO " + to_string(t.ring.fill()) +
                    " / " + to_string(int(t.ring.fill() * 1000 / t.fs)) + " ms    Peak " +
                    to_string(t.peak).substr(0, 5) + "    Underruns " +
                    to_string(t.ring.underruns.load());
            if (t.engine) {
                if (debugging) {
                    t.inspections.clear();
                    t.inspectNow();
                    snapshot = t.inspections.back();
                } else
                    snapshot = t.audible();
                for (auto &e : t.history)
                    if ((!filter || e.id == filter) && e.frame <= audible)
                        visible.push_back(e);
            }
            if (!t.error.empty()) {
                notice = t.error;
                t.error.clear();
            }
        }
        events.swap(visible);
        historyIndex = clamp(historyIndex, 0, max(0, int(events.size()) - 1));
        moving.clear();
        live.clear();
        tuned.clear();
        if (snapshot) {
            tuned = snapshot->tuned;
            paints = *snapshot->paint;
            for (auto &f : snapshot->fish) {
                if (!reduced && f.status != "dead")
                    moving.push_back({f.pos, f.dir, f.hx, f.hy});
                if (f.id == selected) {
                    live = "Fish " + to_string(f.id) + "   " + f.status + "   " + headingName(f.dir, f.hx, f.hy) +
                           "   Meter " + to_string(f.meter).substr(0, 6) + "\nGate " +
                           (f.gate ? "1" : "0") + "    Due " + to_string(f.due) + "    In " +
                           dirs[f.incoming] + "\nStack";
                    for (auto a : f.top)
                        live += " " + to_string(a.real()).substr(0, 6);
                    live += "\nRegisters";
                    for (auto [i, v] : f.registers)
                        live += " " + to_string(i) + "=" + to_string(v.real()).substr(0, 6);
                }
            }
        } else
            paints.clear();
        for (auto &[name, b] : buttons) {
            bool swatch = name[0] == 'p';
            int i = swatch ? stoi(name.substr(1)) : 0;
            bool active = name == mode || (name == "Canvas" && view(mode) == name) || name == "Play" || name == "Mute" && t.ring.mute;
            b->setColour(ui::TextButton::buttonColourId, swatch            ? C(0xff000000 | rgb(i))
                                                         : name == "PANIC" ? C(0xffbb342a)
                                                         : active          ? teal
                                                                           : white);
            b->setColour(ui::TextButton::textColourOffId, swatch ? C(0xff000000 | rgb(i)).contrasting()
                                                          : active || name == "PANIC" ? white
                                                                                      : ink);
            if (swatch)
                b->setButtonText(i == color ? S("[") + S(i) + "]" : mono ? S(i) : S());
        }
        syncViews();
        buttons["Play"]->setButtonText(t.running ? "Pause" : "Play");
        repaint();
    }
    void paint(ui::Graphics &g) override {
        g.fillAll(paper);
        auto text = [&](string s, R r, int size = 14, C c = ink, int lines = 1) {
            g.setColour(c);
            g.setFont(ui::FontOptions(float(size)));
            g.drawFittedText(S::fromUTF8(s.c_str()), r, ui::Justification::centredLeft, lines, .8f);
        };
        text(doc == saved && !unapplied() ? "SHOAL" : "SHOAL •", {12, 0, 90, 48}, 21);
        g.setColour(white);
        g.fillRect(canvas);
        if (panel) {
            g.fillRect(side);
            head(g, side.withHeight(headHeight));
            if (showsPaint())
                frame(g, buttons["p0"]->getBounds().expanded(1));
        }
        if (mode != "Nest") {
            head(g, canvasHead);
            auto name = file.empty() ? string("Not saved to a file") : file.filename().string();
            text("CANVAS    /    " + name, canvasHead.reduced(16, 0), 14, teal);
            g.setColour(ink);
            g.drawText(S(p.w) + " x " + S(p.h) + "     " + S(p.bpm) + " bpm     cell " + S(sz) + " px",
                       canvasHead.reduced(16, 0), ui::Justification::centredRight);
        }
        {
            ui::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(canvas);
            {
                auto whole = box(0).withSize(p.w * sz, p.h * sz);
                auto seen = whole.getIntersection(canvas);
                g.setColour(sz >= 7 ? line : line.withAlpha(.55f));
                int step = sz >= 7 ? 1 : 4; // Every fourth line is enough when cells are tiny.
                for (int x = max(0, (seen.getX() - whole.getX()) / sz / step * step); x <= p.w; x += step)
                    if (int px = whole.getX() + x * sz; px <= seen.getRight())
                        g.fillRect(px, seen.getY(), 1, seen.getHeight());
                for (int y = max(0, (seen.getY() - whole.getY()) / sz / step * step); y <= p.h; y += step)
                    if (int py = whole.getY() + y * sz; py <= seen.getBottom())
                        g.fillRect(seen.getX(), py, seen.getWidth(), 1);
            }
            for (int y = max(0, (oy - 16) / sz); y < min(p.h, (oy + canvas.getHeight()) / sz + 1); y++)
                for (int x = max(0, (ox - 16) / sz); x < min(p.w, (ox + canvas.getWidth()) / sz + 1);
                     x++) {
                    int i = y * p.w + x;
                    auto a = drag ? preview[i] : p.c[i];
                    int paint = !drag && paints.size() == p.c.size() ? paints[i] : a.p;
                    if (!paint && a == Cell{})
                        continue; // The grid lines are drawn once below, so large grids stay quick.
                    auto r = box(i);
                    C c(0xff000000 | rgb(paint));
                    if (mono && paint >= 2)
                        c = C::greyLevel(.25f + .28f * ((paint - 2) / 6));
                    g.setColour(c);
                    g.fillRect(r);
                    if (sz >= 7 || (paint && sz >= 5)) {
                        g.setColour(paint ? ink.withAlpha(.16f) : line);
                        g.drawRect(r);
                    }
                    if (mono && paint >= 2 && sz >= 13) {
                        g.setColour(c.contrasting().withAlpha(.6f));
                        for (int k = 0; k <= ((paint - 2) / 6); k++)
                            g.drawHorizontalLine(r.getBottom() - 2 - 2 * k, r.getX() + 2,
                                                 r.getRight() - 2);
                    }
                    if (sz >= 10) {
                        g.setColour(c.contrasting());
                        g.setFont(ui::FontOptions(float(min(24, sz - 3))));
                        g.drawText(S::charToString(a.g), r, ui::Justification::centred);
                        if (a.action)
                            g.fillRect(r.getRight() - 6, r.getY() + 2, 4, 4);
                        if (mono && paint >= 2) {
                            g.setFont(10.f);
                            g.drawText(S(1 + (paint - 2) % 6), r, ui::Justification::topLeft);
                        }
                    }
                }
            drawSounds(g);
            if (trails && !reduced) {
                int count = 0;
                for (auto it = events.rbegin(); it != events.rend() && count < 40; it++)
                    if (it->phase == "boundary") {
                        auto r = box(it->pos);
                        g.setColour(teal.withAlpha(.65f - .014f * count++));
                        g.fillEllipse(r.toFloat().withSizeKeepingCentre(5, 5));
                    }
            }
            auto fish = [&](int i, float angle, bool filled) {
                auto r = box(i).toFloat();
                float a = clamp(sz * .36f, 3.f, 16.f);
                ui::Path path;
                path.startNewSubPath(a, 0);
                path.lineTo(-a, -a * .73f);
                path.lineTo(-a * .54f, 0);
                path.lineTo(-a, a * .73f);
                path.closeSubPath();
                path.applyTransform(ui::AffineTransform::rotation(angle)
                                        .translated(r.getCentreX(), r.getCentreY()));
                g.setColour(white);
                g.strokePath(path, ui::PathStrokeType(4));
                g.setColour(ink);
                if (filled)
                    g.fillPath(path);
                else
                    g.strokePath(path, ui::PathStrokeType(1.6f));
            };
            for (auto &[id, f] : p.starts)
                fish(f.pos, headingAngle(f.d, f.hx, f.hy), false);
            for (auto &f : moving)
                fish(f.pos, headingAngle(f.d, f.hx, f.hy), true);
            if (mode == "Fish") {
                auto f = aimed;
                f.slip = 0;
                f.pos = aimFrom >= 0 ? aimFrom : p.starts.count(selected) ? p.starts.at(selected).pos : cell;
                drawCourse(g, f);
                fish(f.pos, headingAngle(f.d, f.hx, f.hy), aimFrom >= 0);
            }
            if (mode == "Note")
                drawNotes(g);
            g.setColour(teal);
            if (mode == "Select" && first >= 0 && last >= 0)
                g.drawRect(box(first).getUnion(box(last)), 2);
            if (mode != "Note" || !(held || selectedNote()))
{
                auto r = box(cell);
                if (auto [part, token] = soundAt(cell); token && soundMode())
                    r = box(shown.at(part).placed.cell).translated(token->x * sz, token->y * sz).withWidth(token->w * sz);
                g.drawRect(r.expanded(2), 2);
            }
            if (mode == "Trace" && !events.empty()) {
                auto &e = events[events.size() - 1 - min(historyIndex, int(events.size() - 1))];
                g.setColour(C(0xffea6226));
                g.drawRect(box(e.pos), 3);
                if (e.from >= 0)
                    g.drawRect(box(e.from), 1);
            }
        }
        if (mode == "Nest") {
            g.setColour(white);
            g.fillRect(canvas);
            head(g, canvasHead);
            auto *demoAction = hoveredAction();
            if (!demoAction)
                boxes.clear();
            string trail;
            for (int i = node; i >= 0; i = nest::parent(candidate, i)) {
                auto &n = candidate.nodes[i];
                string name = n.id ? n.op + " @" + to_string(n.id) : nest::slot(candidate, i);
                trail = name + (trail.empty() ? "" : "   /   " + trail);
            }
            if (sourceNode > 0 && validText) {
                auto desc = [&](int i) {
                    auto &n = candidate.nodes.at(i);
                    return nest::slot(candidate, i) + "   " +
                           (n.id ? n.op + " @" + to_string(n.id) : n.text);
                };
                trail = "From   " + desc(sourceNode) + "      →      " +
                        (node == sourceNode ? "Choose an input" : desc(node));
            }
            if (demoAction)
                trail = "Preview    /    " + demoAction->getButtonText().toStdString() +
                        "      •      Click to update draft";
            text(trail, {canvas.getX() + 16, canvas.getY(), canvas.getWidth() - 148, headHeight}, 16, ink);
            text(validText ? to_string(candidate.nodes.size()) + " nodes" : "Invalid draft",
                 {canvas.getRight() - 114, canvas.getY(), 104, headHeight}, 14, validText ? teal : C(0xffbc3d29));
            if (dialCount) {
                auto row = canvas.reduced(20, 0).withY(138 + strip).withHeight(55);
                g.setColour(C(0xffedf5f1));
                g.fillRect(row);
                text(dials[0].slider.isEnabled() ? "LIVE" : "DRAFT",
                     row.removeFromLeft(64).reduced(8, 0), 13, teal);
                for (int k = 0; k < dialCount; k++) {
                    auto &d = dials[k];
                    auto label = d.slider.getBounds().withY(139 + strip);
                    text(d.label + "  " + candidate.nodes[d.leaf].text, label.reduced(4, 0), 14, ink);
                }
            }
            if (!candidate.nodes.empty())
                tree(g, demoAction ? 0 : focusNode,
                     canvas.reduced(20, 0)
                         .withTop(canvas.getY() + (glassPanel ? 197 : dialCount ? 153 : 94))
                         .withBottom(bodiesPane.isEmpty() ? canvas.getBottom() - 12
                                                          : bodiesPane.getY() - 14),
                     demoAction ? proposed.at(demoAction) : candidate);
            if (!validText) {
                g.setColour(white.withAlpha(.7f));
                g.fillRect(canvas.withTrimmedTop(90));
                text("Last valid tree  /  Fix the expression or choose Revert", canvas.reduced(40), 18,
                     ink);
            }
            drawBodies(g);
            for (auto &[r, i] : boxes)
                if (i == previewNode) {
                    g.setColour(validDrop ? teal : C(0xffbb342a));
                    g.drawRect(r, 3);
                }
            if (panel) {
                int x = side.getX() + 16, low = strip + textHeight - 136;
                text(p.ins.count(instrument) ? "SOUND    /    " + p.ins.at(instrument).name : "SOUND    /    New part",
                     side.withHeight(headHeight).reduced(16, 0), 14, teal);
                text("EXPRESSION", {x, 192 + strip, inner(), 28}, 13, teal);
                text(node < 0 ? "Selection"
                              : nest::slot(candidate, node) + "    /    " +
                                    (candidate.nodes[node].id ? candidate.nodes[node].op : "Value"),
                     {x, 363 + low, inner(), 30}, 15, ink);
                string tip =
                    !validText ? parseProblem
                    : sourceNode > 0
                        ? (node == sourceNode
                               ? "Select another input with the mouse or arrows. Escape cancels."
                               : (!exchange.isEnabled() && !moveHere.isEnabled() && !mixHere.isEnabled()
                                      ? "Invalid destination. Choose a separate, compatible branch."
                                      : "Hover to preview. S swaps, R moves, M mixes. Move and Mix "
                                        "leave 0 at the source, which can silence a multiplier."))
                        : "Drag an input onto another or press P to pick up. Right-click for "
                          "operators. Escape discards the draft, then returns to the canvas.";
                text(tip, {x, 552 + low, inner(), max(50, min(90, side.getBottom() - 555 - low))}, 14,
                     validText ? ink : C(0xffb62e21), 5);
            }
        } else if (panel && mode == "Note") {
            int x = side.getX() + 16, y = 53 + strip;
            auto lane = held ? held : notes::laneAt(p, cell);
            text(lane ? "NOTES    /    " + p.ins.at(lane->part).name : "NOTES", side.withHeight(headHeight).reduced(16, 0), 14, teal);
            auto s = held ? optional<pair<notes::Lane, Note>>{} : selectedNote();
            const Note *n = held ? &(grabbed.id < 0 ? heldNotes.back() : heldNotes[grabbed.id])
                            : s  ? &s->second
                                 : nullptr;
            if (n) {
                auto name = noteName(*lane, n->h);
                text(name.empty() ? "Height " + to_string(n->h) : name, {x, y + 32, inner(), 38}, 26);
                text("Step " + to_string(n->x - lane->first + 1) + " of " +
                         to_string(lane->end - lane->first) + "      Length " + to_string(n->len) +
                         "\nHeight " + to_string(n->h) + " of " + to_string(lane->ceiling),
                     {x, y + 74, inner(), 42}, 14, ink, 2);
            } else
                text(lane ? "Click a bar to select it, or empty space to add one."
                          : "Click a bar in any row of notes.",
                     {x, y + 32, inner(), 44}, 15, ink, 2);
            y += 138;
            text("DRAG", {x, y, inner(), 22}, 13, teal);
            text("Top edge      pitch\nRight edge    length\nLeft edge      start\nMiddle          move and pitch\n"
                 "Empty space   new note",
                 {x, y + 24, inner(), 96}, 14, ink, 5);
            text("KEYS", {x, y + 136, inner(), 22}, 13, teal);
            text("Up, Down   pitch\nLeft, Right   move\nShift + Left, Right   length\n"
                 "Comma, Period   previous, next\nDelete   remove     X   add",
                 {x, y + 160, inner(), 96}, 14, ink, 5);
            text("Right-click a note for more. Undo works on every edit, also while playing.",
                 {x, y + 272, inner(), 40}, 14, teal, 2);
        } else if (panel) {
            int x = side.getX() + 16;
            string title = mode;
            for (auto &c : title)
                c = char(toupper(c));
            if (mode == "Grid")
                title = "GRID SETUP";
            else if (mode == "Trace")
                title += "    /    " + (!filter                    ? "All parts"
                                       : p.ins.count(currentPart()) ? p.ins.at(currentPart()).name
                                                                    : "Fish " + to_string(filter));
            else
                title += "    /    paint " + to_string(color);
            text(title, side.withHeight(headHeight).reduced(16, 0), 14, teal);
            string label = mode == "Trace" ? "Filter by fish ID   /   0 shows all"
                           : mode == "Grid"
                               ? "Width Height Wrap X/Y BPM Units Gain   Travel Seed Arithmetic"
                           : mode == "Act"   ? "Action ID   Operation   Arguments"
                           : mode == "Fish"  ? "Fish ID   Instrument   Rate   Stack"
                           : mode == "Look"  ? "Go to X   Y   Fish ID"
                           : mode == "Glyph" ? "Glyph"
                                             : mode;
            text(label, {x, fieldTop(), inner(), 34}, 15);
            int y = apply.isVisible() ? apply.getBottom() + 14 : fieldTop() + 40;
            auto a = p.c[cell];
            string info = "Cell   " + to_string(cell % p.w) + ", " + to_string(cell / p.w) +
                          "      Paint " + to_string(a.p) + "     Glyph " + a.g + "\nAction " +
                          to_string(a.action);
            if (p.label[cell] >= 0) {
                auto &z = p.bodies[p.label[cell]].geo;
                info += "    Area " + to_string(z["a"]) + "     Edge " + to_string(z["p"]) + "\nSize " +
                        to_string(z["w"]) + " × " + to_string(z["h"]) + "   Holes " +
                        to_string(z["o"]) + "   Neighbours " + to_string(z["n"]);
            }
            if (auto [part, token] = soundAt(cell); part) {
                auto &s = shown.at(part);
                info = "Sound   " + p.ins.at(part).name;
                if (token)
                    info += "\n" + (token->kind == 'v' ? nest::slot(s.graph, token->node) + "   " : string()) +
                            patch::label(s.graph, token->node);
                if (token && token->kind == 'v')
                    info += s.tunable[token->node] ? "\nDrag up or down, or press , and ."
                                                   : "\nFixed while playing. Drag to edit";
            }
            text(info, {x, y, inner(), 60}, 14, ink, 3);
            y += 68;
            if (mode == "Trace") {
                if (events.empty())
                    text("Step or play to inspect events.", {x, y, inner(), 32}, 14, teal);
                if (!events.empty() && historyIndex < int(events.size())) {
                    auto &e = events[events.size() - 1 - historyIndex];
                    string reason = to_string(e.src) + " → " + to_string(e.dst);
                    if (e.src >= 2 && e.dst >= 2)
                        reason += "    Δ " + to_string(mod(e.dst - e.src, 6)) + ", " +
                                  to_string(mod((e.dst - 2) / 6 - (e.src - 2) / 6, 3));
                    if (!e.after.empty())
                        reason += "    Top " + to_string(e.after.back().real());
                    text(reason, {x, y, inner(), 24}, 13, teal);
                    y += 26;
                }
                for (int i = int(events.size()) - 1 - historyIndex; i >= 0 && y < side.getBottom() - 25;
                     i--) {
                    auto &e = events[i];
                    text(to_string(e.frame) + "   #" + to_string(e.id) + "   " + e.phase + "   " +
                             e.op + "   " + to_string(e.before.size()) + "→" +
                             to_string(e.after.size()),
                         {x, y, inner(), 21}, 13);
                    y += 21;
                }
            } else {
                for (int d = 0; d < 4; d++) {
                    int i = p.step(cell, d, 1, true);
                    if (i >= 0) {
                        int b = p.c[i].p;
                        text(string(1, dirs[d]) + "     in  " + boundary(b, a.p) + "      out  " +
                                 boundary(a.p, b),
                             {x, y, inner(), 19}, 13, teal);
                        y += 19;
                    }
                }
                text(live, {x, y + 6, inner(), max(1, min(94, side.getBottom() - y - 8))}, 14, ink, 5);
            }
        }
        frame(g, canvas.getUnion(canvasHead));
        if (panel)
            frame(g, side);
        int w = getWidth(), h = getHeight();
        text(notice, {10, h - 28, w / 2 - 16, 28}, 13, teal);
        text(stats, {w / 2, h - 28, w / 2 - 6, 28}, 13);
    }
};
struct Window : ui::DocumentWindow {
    Editor *editor = new Editor();
    Window() : DocumentWindow("Shoal", ui::Colours::white, allButtons) {
        setUsingNativeTitleBar(true);
        setContentOwned(editor, true);
        setResizable(true, true);
        setResizeLimits(900, 680, 4096, 3000);
        centreWithSize(1200, 800);
        setVisible(true);
    }
    void closeButtonPressed() override { editor->close(); }
};
#include "quartet.hpp"
struct App : ui::JUCEApplication {
    unique_ptr<QuartetWindow> quartet;
    unique_ptr<Window> window;
    const ui::String getApplicationName() override { return "Shoal"; }
    const ui::String getApplicationVersion() override { return "0.1.8"; }
    bool test = false;
    ui::File prefs() {
        return ui::File::getSpecialLocation(ui::File::userApplicationDataDirectory)
            .getChildFile("Shoal")
            .getChildFile("preferences.json");
    }
    void restore() {
        auto f = prefs();
        if (!f.existsAsFile())
            return;
        auto j = J::parse(f.loadFileAsString().toStdString());
        auto &e = *window->editor;
        {
            lock_guard guard(e.t.lock);
            e.t.buffering(j.value("reserveMs", 0));
        }
        e.mono = j.value("mono", false);
        e.trails = j.value("trails", false);
        e.reduced = j.value("reduced", false);
        auto size = [&](const char *key) { return clamp(j.value(key, 0), 0, 4000); };
        e.wantSide = size("sideWidth");
        e.wantBodies = size("bodiesHeight");
        e.wantText = size("expressionHeight");
        e.recent = j.value("recent", vector<string>{});
        for (auto &v : j.at("keys")) {
            auto name = v.at(1).get<string>();
            if (e.buttons.count(name) && !name.starts_with("p"))
                e.shortcuts[num(v.at(0), 65, 90)] = name;
        }
        ui::Desktop::getInstance().setGlobalScaleFactor(clamp(j.value("scale", 1.f), .8f, 1.5f));
        window->restoreWindowStateFromString(j.value("window", string{}));
        e.resized();
        if (auto state = ui::parseXML(S(j.value("audio", string{})))) {
            auto err = e.audio.manager.initialise(0, 2, state.get(), true);
            if (err.isNotEmpty())
                e.notice = err.toStdString();
        }
    }
    void persist() {
        auto &e = *window->editor;
        J j = {{"window", window->getWindowStateAsString().toStdString()},
               {"recent", e.recent},
               {"mono", e.mono},
               {"trails", e.trails},
               {"reduced", e.reduced},
               {"sideWidth", e.wantSide},
               {"bodiesHeight", e.wantBodies},
               {"expressionHeight", e.wantText},
               {"scale", ui::Desktop::getInstance().getGlobalScaleFactor()},
               {"keys", J::array()}};
        {
            lock_guard guard(e.t.lock);
            j["reserveMs"] = e.t.reserve;
        }
        for (auto &[key, name] : e.shortcuts)
            j["keys"].push_back({key, name});
        if (auto state = e.audio.manager.createStateXml())
            j["audio"] = state->toString().toStdString();
        auto f = prefs();
        f.getParentDirectory().createDirectory();
        if (!f.replaceWithText(j.dump(2)))
            ui::Logger::writeToLog("Shoal could not save preferences");
    }
    void initialise(const ui::String &args) override {
        if (args.contains("--quartet") ||
            ui::File::getSpecialLocation(ui::File::currentApplicationFile)
                    .getFileNameWithoutExtension() == "Tidal Glass Noise") {
            bool testing = args.contains("--self-test");
            quartet = make_unique<QuartetWindow>(testing);
            if (testing)
                ui::MessageManager::callAsync([this] {
                    try {
                        auto *q = static_cast<Quartet *>(quartet->getContentComponent());
                        q->verify();
                        ui::FileOutputStream out(
                            ui::File::getCurrentWorkingDirectory().getChildFile("Quartet.png"));
                        out.setPosition(0);
                        out.truncate();
                        check(ui::PNGImageFormat().writeImageToStream(
                            q->createComponentSnapshot(q->getLocalBounds()), out));
                        for (auto [w, h] : {pair{2000, 1300}, pair{940, 640}}) {
                            q->setSize(w, h);
                            for (auto *c : q->getChildren())
                                check(q->getLocalBounds().contains(c->getBounds()), "Resized controls");
                        }
                        ui::FileOutputStream small(
                            ui::File::getCurrentWorkingDirectory().getChildFile("QuartetSmall.png"));
                        small.setPosition(0);
                        small.truncate();
                        check(ui::PNGImageFormat().writeImageToStream(
                            q->createComponentSnapshot(q->getLocalBounds()), small));
                    } catch (exception &e) {
                        fprintf(stderr, "%s", e.what());
                        setApplicationReturnValue(1);
                    }
                    quit();
                });
            return;
        }
        window = make_unique<Window>();
        bool deviceTest = args.contains("--device-test");
        test = args.contains("--self-test") || deviceTest;
        if (deviceTest) {
            ui::MessageManager::callAsync([this] {
                try {
                    window->editor->audio.verify();
                    puts("Device test passed");
                } catch (exception &e) {
                    fprintf(stderr, "%s\n", e.what());
                    setApplicationReturnValue(1);
                }
                quit();
            });
            return;
        }
        if (!test)
            window->editor->safe([this] { restore(); });
        if (!test &&
            (args.contains("--demo") || ui::File::getSpecialLocation(ui::File::currentApplicationFile)
                                                .getFileNameWithoutExtension() == "Crosscurrent"))
            window->editor->demo();
        if (!test && (args.contains("--synth") ||
                      ui::File::getSpecialLocation(ui::File::currentApplicationFile)
                              .getFileNameWithoutExtension() == "Crosscurrent Synth"))
            window->editor->synthDemo();
        if (!test && (args.contains("--wanilla") ||
                      ui::File::getSpecialLocation(ui::File::currentApplicationFile)
                              .getFileNameWithoutExtension() == "Crosscurrent Wanilla"))
            window->editor->wanillaDemo();
        if (!test && (args.contains("--extended") ||
                      ui::File::getSpecialLocation(ui::File::currentApplicationFile)
                              .getFileNameWithoutExtension() == "Crosscurrent Extended"))
            window->editor->extendedDemo();
        if (!test && args.contains("--crosswinds"))
            window->editor->crosswindsDemo();
        if (!test && args.contains("--song"))
            window->editor->songDemo();
        if (!test && (args.contains("--subtractive") || args.contains("--fm")))
            window->editor->classicDemo(args.contains("--fm"));
        if (!test && args.contains("--undertow"))
            window->editor->undertowDemo();
        if (!test &&
            (args.contains("--glass") || ui::File::getSpecialLocation(ui::File::currentApplicationFile)
                                                 .getFileNameWithoutExtension() == "Tidal Glass"))
            window->editor->glassDemo();
        if (test)
            ui::MessageManager::callAsync([this] {
                try {
                    window->editor->smoke();
                    puts("Desktop tests passed");
                } catch (exception &e) {
                    fprintf(stderr, "%s", e.what());
                    setApplicationReturnValue(1);
                }
                quit();
            });
    }
    void systemRequestedQuit() override {
        if (quartet)
            quit();
        else
            window->closeButtonPressed();
    }
    void shutdown() override {
        quartet.reset();
        if (!test && window)
            window->editor->safe([this] { persist(); });
        window.reset();
    }
};
START_JUCE_APPLICATION(App)
