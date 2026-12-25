#include <shoal/nesting.hpp>
#include <shoal/replay.hpp>
#include <future>
#include <juce_gui_basics/juce_gui_basics.h>
#include "audio.hpp"
#include <shoal/edit.hpp>
#include <shoal/notes.hpp>
#include <shoal/wav.hpp>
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
        resize(max(1, size() + sign * by * (upright ? 48 : 16))); // The side panel moves a whole column.
        return true;
    }
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
};
struct Editor : ui::Component, ui::Timer, ui::KeyListener, ui::MenuBarModel {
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
    // The few buttons most work needs. Everything is in the menu bar, or in the Menu button where there is none.
#if JUCE_MAC
    static constexpr bool menuBar = true;
#else
    static constexpr bool menuBar = false;
#endif
    const vector<string> shownTop = menuBar ? vector<string>{"Undo", "Redo", "Play", "Stop", "Mute", "Panel"}
                                            : vector<string>{"File", "Undo", "Redo", "Play", "Stop", "Mute", "Panel"};
    struct Group {
        string head, closed; // The first tool stands for the group, under a plainer name while it is closed.
        vector<string> rest;
    };
    const vector<Group> groups = {{"Look", "", {}},
                                  {"Note", "", {}},
                                  {"Pen", "Paint", {"Rect", "Fill", "Erase", "Pick"}},
                                  {"Glyph", "Place", {"Act", "Fish"}},
                                  {"Select", "", {"Move", "Copy", "Turn", "Flip"}}};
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
        bool drift = false;
        Id id = 0, ins = 0;
        float steerAge = -1, metAge = -1; // Seconds since a note turned it, or it met another fish.
        int steerWay = 0;
    };
    set<Id> playing, queued;                 // Parts going round now, and parts that start at their next beat.
    vector<array<uint8_t, 8>> liveValues;    // Lane values as the fish have left them, while it plays.
    map<int, array<uint8_t, 8>> wakeLeft;    // What they had changed when it was stopped.
    struct Export {
        thread job;
        atomic<int> percent{0};
        atomic<bool> stop{false}, done{false};
        bool active = false;
        string path, error;
    } exporting;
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
        buttons["File"]->setButtonText("Menu");
        setupMenus();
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
        exporting.stop = true;
        if (exporting.job.joinable())
            exporting.job.join();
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
        return {down(pt.x - canvas.getX() - padX() + ox), down(pt.y - canvas.getY() - padY() + oy)};
    }
    R noteBox(const notes::Lane &lane, const Note &n) const {
        if (lane.loop())
            return box(lane.at(n.x));
        return box((lane.y - lane.tall(n) + 1) * p.w + n.x).withSize(n.len * sz, lane.tall(n) * sz);
    }
    char gripAt(const notes::Lane &lane, const Note &n, ui::Point<int> pt) const {
        if (lane.loop()) { // The ends are measured along the way the fish swims.
            int k = nearest(lane.path, pt);
            int next = lane.path[(k + 1) % lane.path.size()], here = lane.path[k];
            auto r = box(here);
            int edge = clamp(sz / 3, 3, 12);
            int ahead = next == here + 1     ? r.getRight() - pt.x
                        : next == here - 1   ? pt.x - r.getX()
                        : next == here + p.w ? r.getBottom() - pt.y
                                             : pt.y - r.getY();
            return k == n.x + n.len - 1 && ahead <= edge ? 'r' : k == n.x && n.len > 1 && sz - ahead <= edge ? 'l' : 'm';
        }
        auto r = noteBox(lane, n);
        int edge = clamp(sz / 3, 3, 8);
        return pt.x >= r.getRight() - edge              ? 'r'
               : pt.y < r.getY() + edge && !lane.packed ? 't'
               : pt.x < r.getX() + edge && n.len > 1 ? 'l'
                                                        : 'm';
    }
    ui::Point<int> grabPoint;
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
        cell = held->at(n.x);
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
                cell = lane->at(lane->notes[k].x);
            noteMenu();
            return;
        }
        grabCell = at;
        grabPoint = pt;
        if (k >= 0) {
            hold(*lane, lane->notes[k]);
            grip = gripAt(*lane, grabbed, pt);
        } else {
            auto &like = lane->notes.front();
            hold(*lane, {lane->loop() ? lane->where(cell) : at.x, 1, lane->packed ? like.h : lane->y - at.y + 1, like.paint, like.release});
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
        if (held->loop()) {
            int to = nearest(held->path, pt), from = nearest(held->path, grabPoint);
            if (grip == 'r')
                n.len = clamp(to - n.x + 1, 1, held->end - n.x);
            else if (grip == 'l') {
                n.x = clamp(to, held->first, grabbed.x + grabbed.len - 1);
                n.len = grabbed.x + grabbed.len - n.x;
            } else {
                n.h += (upright(held->path, from) ? pt.x - grabPoint.x : grabPoint.y - pt.y) / max(6, sz / 3);
                n.x = clamp(n.x + to - from, held->first, held->end - n.len);
            }
            if (settle(n))
                previewNotes();
            return;
        }
        if (grip == 'r')
            n.len = clamp(at.x - n.x + 1, 1, held->end - n.x);
        else if (grip == 'l') {
            n.x = clamp(at.x, held->first, grabbed.x + grabbed.len - 1);
            n.len = grabbed.x + grabbed.len - n.x;
        } else {
            // In a packed row height has no rows of its own, so it follows the pointer more finely.
            n.h += held->packed ? (grabPoint.y - pt.y) / max(6, sz / 3) : grabCell.y - at.y;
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
        int x = lane->loop() ? lane->where(cell) : cell % p.w;
        const Note *to = nullptr;
        for (auto &n : lane->notes)
            if (by > 0 ? n.x > x && !to : n.x < x)
                to = &n;
        if (!to)
            to = by > 0 ? &lane->notes.front() : &lane->notes.back();
        cell = lane->at(to->x);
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
        auto band = box((lane->y - lane->rows() + 1) * p.w + lane->first)
                        .withSize((lane->end - lane->first) * sz, lane->rows() * sz);
        g.setColour(teal.withAlpha(.07f));
        if (!lane->loop())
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
            if (lane->at(n.x) == cell || notes::noteAt(*lane, cell % p.w, cell / p.w) == n.id && !held)
                picked = &n;
        }
        if (!picked)
            return;
        auto r = noteBox(*lane, *picked);
        g.setColour(ink);
        if (lane->loop())
            for (int k = 0; k < picked->len; k++)
                g.drawRect(box(lane->at(picked->x + k)), 2);
        else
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
    // The whole window sits on one module: columns 48 wide, of which 4 is the gap. Controls span whole columns,
    // counted from the left edge or from the right, and the canvas takes what is left between them.
    static constexpr int pitch = 48, gap = 4;
    R fromLeft(int column, int span, int y) const { return {gap + column * pitch, y, span * pitch - gap, 32}; }
    R fromRight(int column, int span, int y) const { return {getWidth() - (column + span) * pitch, y, span * pitch - gap, 32}; }
    // A piece smaller than the canvas sits in its middle.
    int padX() const { return max(16, (canvas.getWidth() - p.w * sz) / 2); }
    int padY() const { return max(16, (canvas.getHeight() - p.h * sz) / 2); }
    bool showsPaint() const {
        return mode != "Nest" && mode != "Note" && mode != "Trace" && mode != "Grid" && mode != "Look" && mode != "Select"; // Only where colour is used.
    }
    int fieldTop() const { return (showsPaint() ? 210 : 90) + strip; }
    void layoutPanes(int rail, int w, int h) {
        int top = 48 + strip, tall = h - 76 - strip, room = w - rail - 12;
        int width = clamp(wantSide ? wantSide : 288, 264, max(264, min(760, room - 340)));
        width = max(6, (width + gap + pitch / 2) / pitch) * pitch - gap; // A whole number of columns, less the gap.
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
        int rows = 0;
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
            if (it != shown.end() && it->second.expr == z.expr && it->second.placed.cell == z.patch &&
                it->second.rows == z.rows)
                continue;
            Shown s{z.expr, Graph(z.expr), {}, {}, z.rows};
            s.placed = patch::place(s.graph, z.patch, p.w, z.rows);
            for (int i = 0; i < int(s.graph.nodes.size()); i++)
                s.tunable.push_back(patch::tunable(s.graph, i));
            shown.insert_or_assign(id, std::move(s));
        }
        syncRows();
    }
    // Rows and loops whose squares hold several layers: the note above, lanes across it, the
    // sound below. Squares are listed in the order the part's fish crosses them.
    struct Strand {
        Id part = 0;
        vector<int> cells;
        int ceiling = 1, per = 1;
        bool notes = false, loop = false;
        vector<int> ops;
        bool sound() const { return !ops.empty(); }
    };
    vector<Strand> strands;
    vector<pair<int, int>> strandAt; // For each cell its strand and place there, or -1.
    vector<Id> fieldAt;              // The part a fish plays by swimming over each cell, or 0.
    map<Id, vector<int>> fields;
    map<pair<Id, int>, int> placed;  // Where a lane has values: 1 on the notes, 2 inside the loop.
    // Lanes on a loop shape its notes. Lanes inside it wait for a fish. A new one may go to either.
    bool laneIn(Id part, int k, bool inside) const {
        auto it = placed.find({part, k});
        return it == placed.end() || (it->second & (inside ? 2 : 1));
    }
    bool layered(int i) const { return strand(i) || fieldPart(i); }
    // Where loops sit inside loops a square belongs to each of them. The chosen square shows one at a time.
    Id fieldPart(int i) const {
        if (i < 0 || i >= int(fieldAt.size()))
            return 0;
        auto &all = owned.at[i];
        return i == cell && all.size() > 1 && strandAt[i].first < 0 ? all[layer % all.size()] : fieldAt[i];
    }
    notes::Owned owned;
    vector<Id> fieldOrder; // Widest first, so loops inside are drawn over the loops round them.
    int layer = 0;
    map<Id, int> focus;              // The lane of each part that dragging draws.
    bool onSound = false;
    void syncRows() {
        strands.clear();
        fields.clear();
        placed.clear();
        fieldAt.assign(p.w * p.h, 0);
        strandAt.assign(p.w * p.h, {-1, -1});
        set<Id> done;
        for (auto &[id, f] : p.starts) {
            if (!f.ins || done.count(f.ins))
                continue;
            auto &z = p.ins.at(f.ins);
            auto lane = notes::read(p, id);
            bool packed = lane && lane->packed;
            bool stacked = any_of(z.lanes.begin(), z.lanes.end(), [](auto &c) { return c.slot; });
            if (!packed && !stacked)
                continue;
            done.insert(f.ins);
            Strand t;
            t.part = f.ins;
            t.loop = lane && lane->loop();
            t.notes = packed;
            if (packed) {
                // Where height picks no pitch, the part's own tallest note fills the square.
                for (auto &n : lane->notes)
                    t.ceiling = max(t.ceiling, n.h);
                t.ceiling = max(t.ceiling, z.steps);
            }
            t.cells = notes::track(p, f.ins);
            if (!t.loop && !t.cells.empty()) // The sound may reach past the last note.
                while (t.cells.back() % p.w + 1 < p.w)
                    t.cells.push_back(t.cells.back() + 1);
            if (auto it = shown.find(f.ins); it != shown.end() && it->second.rows == 1 && !t.cells.empty()) {
                for (auto &k : it->second.placed.plan.tokens)
                    t.ops.push_back(k.node);
                t.per = max(1, int((t.ops.size() + t.cells.size() - 1) / t.cells.size()));
            }
            for (int k = 0; k < int(t.cells.size()); k++)
                if (strandAt[t.cells[k]].first < 0)
                    strandAt[t.cells[k]] = {int(strands.size()), k};
            strands.push_back(std::move(t));
        }
        owned = notes::enclose(p);
        for (int i = 0; i < p.w * p.h; i++) {
            if (strandAt[i].first >= 0)
                continue;
            for (Id part : owned.at[i])
                fields[part].push_back(i);
            if (!owned.at[i].empty())
                fieldAt[i] = owned.at[i][0];
            if (notes::opOf(p, p.c[i].action) == "play") { // A square may also say so itself.
                Id part = p.actions.at(p.c[i].action).args[0].reference;
                if (!ranges::count(owned.at[i], part))
                    fields[part].push_back(i);
                if (!fieldAt[i])
                    fieldAt[i] = part;
            }
        }
        fieldOrder.clear();
        for (auto &[part, cells] : fields)
            fieldOrder.push_back(part);
        ranges::stable_sort(fieldOrder, [&](Id a, Id b) { return fields.at(a).size() > fields.at(b).size(); });
        for (auto &[id, z] : p.ins)
            for (int k = 0; k < int(z.lanes.size()); k++) {
                int where = 0;
                if (z.lanes[k].slot) {
                    if (auto t = strandOf(id))
                        for (int i : t->cells)
                            where |= p.c[i].v[z.lanes[k].slot] ? 1 : 0;
                    if (auto f = fields.find(id); f != fields.end())
                        for (int i : f->second)
                            where |= p.c[i].v[z.lanes[k].slot] ? 2 : 0;
                }
                if (where)
                    placed[{id, k}] = where;
            }
    }
    const Strand *strand(int i) const {
        return i >= 0 && i < int(strandAt.size()) && strandAt[i].first >= 0 ? &strands[strandAt[i].first] : nullptr;
    }
    int place(int i) const { return i >= 0 && i < int(strandAt.size()) ? strandAt[i].second : -1; }
    const Strand *strandOf(Id part) const {
        for (auto &t : strands)
            if (t.part == part)
                return &t;
        return nullptr;
    }
    bool hasSound(int i) const {
        auto t = strand(i);
        return t && t->sound();
    }
    int footer() const { return sz < 24 ? max(2, sz / 4) : sz * 3 / 8; }
    bool inStrip(ui::Point<int> pt) {
        int i = index(pt);
        return i >= 0 && hasSound(i) && pt.y >= box(i).getBottom() - footer();
    }
    // Operators in a square. A long sound on a short loop puts several in each.
    vector<int> operatorsAt(int i) const {
        vector<int> v;
        if (auto t = strand(i))
            for (int k = place(i) * t->per; k < int(t->ops.size()) && k < (place(i) + 1) * t->per; k++)
                v.push_back(t->ops[k]);
        return v;
    }
    int chosen = 0; // Which of them was clicked.
    // The piece of a sound picked on the grid in Look, or {0, -1}.
    pair<Id, int> pickedOperator() const {
        if (mode != "Look" || !onSound || cell < 0 || cell >= int(strandAt.size()))
            return {0, -1};
        auto [who, node] = operatorAt(cell);
        return who && node >= 0 && shown.count(who) ? pair<Id, int>{who, node} : pair<Id, int>{0, -1};
    }
    pair<Id, int> operatorAt(int i) const {
        auto v = operatorsAt(i);
        return v.empty() ? pair<Id, int>{0, -1} : pair<Id, int>{strand(i)->part, v[clamp(chosen, 0, int(v.size()) - 1)]};
    }
    // The place on a strand nearest the pointer.
    int nearest(const vector<int> &cells, ui::Point<int> pt) const {
        int best = 0;
        double least = 1e18;
        for (int k = 0; k < int(cells.size()); k++) {
            auto c = box(cells[k]).getCentre();
            double d = hypot(double(c.x - pt.x), double(c.y - pt.y));
            if (d < least)
                least = d, best = k;
        }
        return best;
    }
    // On an upright side of a loop, up and down run along it, so left and right set the level.
    bool upright(const vector<int> &cells, int k) const {
        int a = cells[k], b = cells[(k + 1) % cells.size()];
        return a % p.w == b % p.w && a != b;
    }
    notes::Spot spotAt(int i) const {
        if (Id part = fieldPart(i)) { // The chosen lane if it is stated here, or else one that is.
            auto &lanes = p.ins.at(part).lanes;
            auto f = focus.find(part);
            int want = f == focus.end() || f->second >= int(lanes.size()) || !laneIn(part, f->second, true) ? -1 : f->second;
            if (want >= 0 && lanes[want].slot && (patch::level(p, lanes[want], i) || !placed.count({part, want})))
                return {part, want};
            for (int k = 0; k < int(lanes.size()); k++)
                if (lanes[k].slot && patch::level(p, lanes[k], i))
                    return {part, k};
            return want >= 0 && lanes[want].slot ? notes::Spot{part, want} : notes::Spot{};
        }
        if (auto t = strand(i)) {
            auto &lanes = p.ins.at(t->part).lanes;
            auto cells = notes::track(p, t->part);
            if (find(cells.begin(), cells.end(), i) == cells.end())
                return {};
            auto f = focus.find(t->part);
            int want = f == focus.end() ? 0 : f->second;
            if (want < int(lanes.size()) && lanes[want].slot && laneIn(t->part, want, false))
                return {t->part, want};
            for (int k = 0; k < int(lanes.size()); k++)
                if (lanes[k].slot && laneIn(t->part, k, false))
                    return {t->part, k};
        }
        return notes::controlAt(p, i);
    }
    // The level a square states, whether as bars or stacked.
    int levelAt(const Control &c, int i) const {
        if (c.slot && liveValues.size() == p.c.size())
            return min(int(liveValues[i][c.slot]), c.h);
        return c.slot ? patch::level(p, c, i) : patch::height(p, c, i % p.w);
    }
    int stepAt(notes::Spot s, int i) const {
        auto cells = notes::track(p, s.part);
        int k = control(s).slot ? int(find(cells.begin(), cells.end(), i) - cells.begin())
                                : i % p.w - notes::span(p, s.part).first;
        auto t = strandOf(s.part);
        return t && t->loop ? k : k + 1;
    }
    // The part whose sound covers a cell, and the word or number there.
    pair<Id, const patch::Token *> soundAt(int i) const {
        for (auto &[id, s] : shown)
            if (s.rows != 1 && s.placed.covers(p.w, i))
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
        onSound = false;
        chosen = 0;
        if (mode == "Look" && inStrip(pt))
            if (auto all = operatorsAt(i); !all.empty()) {
                cell = i;
                onSound = true;
                chosen = clamp((pt.x - box(i).getX()) * strand(i)->per / sz, 0, int(all.size()) - 1);
                auto [who, node] = operatorAt(i);
                if (clicks == 2) {
                    command("Nest");
                    if (mode == "Nest" && instrument == who && validText)
                        selectNode(node);
                    return true;
                }
                notice = p.ins.at(who).name + "    " + patch::label(shown.at(who).graph, node) +
                         "    /    Its numbers are in the panel. Drag them up or down.";
                refresh();
                return true;
            }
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
                if (z.at("id") == movingSound) {
                    z["patch"][0] = movingTo % p.w;
                    z["patch"][1] = movingTo / p.w;
                }
            change(j);
            syncShown();
        }
        movingSound = 0;
        soundTick();
        knob = {};
        repaint();
    }
    // Lanes: bars under the notes that set a number of the sound, column by column.
    struct Stroke {
        Id part = 0;
        int index = 0, x = -1;
        Grid grid;
        bool waiting = false, merged = false;
        ui::Point<int> from;
        int start = 0;
        bool fixed = false; // Dragged from the panel, so it stays in one square.
        bool across = false;
    } laneStroke;
    int levelBefore(notes::Spot s, int i) const {
        auto &c = control(s);
        if (fieldPart(i))
            return patch::level(p, c, i) ? patch::level(p, c, i) : (c.h + 1) / 2;
        auto cells = notes::track(p, s.part);
        for (int k = int(find(cells.begin(), cells.end(), i) - cells.begin()); k >= 0; k--)
            if (k < int(cells.size()))
                if (int h = patch::level(p, c, cells[k]))
                    return h;
        return (c.h + 1) / 2;
    }
    const Control &control(notes::Spot s) const { return p.ins.at(s.part).lanes.at(s.index); }
    static string tidy(double v) { return numberText(v, false); }
    // The lane at a cell, or the lane of the number at a cell.
    notes::Spot linkedLane(int i) const {
        if (auto [part, token] = soundAt(i); part) {
            if (token)
                for (int k = 0; k < int(p.ins.at(part).lanes.size()); k++)
                    if (patch::leaf(shown.at(part).graph, p.ins.at(part).lanes[k]) == token->node)
                        return {part, k};
            return {};
        }
        return spotAt(i);
    }
    string laneName(notes::Spot s) const {
        auto &c = control(s);
        if (!c.name.empty())
            return c.name;
        Graph g(p.ins.at(s.part).expr);
        int leaf = patch::leaf(g, c);
        return leaf < 0 ? "" : g.nodes[g.ids.at(c.op)].op + " " + nest::slot(g, leaf);
    }
    void laneNotice(notes::Spot s, int i, int h) {
        notice = p.ins.at(s.part).name + "    " + laneName(s) +
                 (fieldPart(i) ? string("    here ") : "    step " + to_string(stepAt(s, i)) + "    ") +
                 (h ? tidy(control(s).value(h)) : string("holds the last value"));
        if (fieldPart(i) && h)
            notice += "    /    Drag to spread this value. A fish sets it by swimming here.";
    }
    bool laneDown(int i, ui::Point<int> pt, int clicks) {
        auto s = spotAt(i);
        if (!s.part || (control(s).slot && mode == "Note"))
            return false;
        cell = i;
        if (clicks == 2) {
            int leaf = patch::leaf(Graph(p.ins.at(s.part).expr), control(s));
            command("Nest");
            if (mode == "Nest" && instrument == s.part && validText)
                selectNode(leaf);
            return true;
        }
        laneStroke = {s.part, s.index, -1, p, false, false, pt, 0, false, false};
        if (control(s).slot) { // A click only selects. Dragging draws.
            laneStroke.start = levelBefore(s, i);
            laneNotice(s, i, levelAt(control(s), i));
            refresh();
        } else
            laneDrag(pt);
        return true;
    }
    void laneDrag(ui::Point<int> pt) {
        notes::Spot s{laneStroke.part, laneStroke.index};
        auto &c = control(s);
        if (c.slot) {
            if (laneStroke.x < 0 && pt.getDistanceFrom(laneStroke.from) < 3)
                return;
            if (fieldPart(cell) == s.part) {
                if (laneStroke.fixed) {
                    int h = clamp(laneStroke.start + (laneStroke.from.y - pt.y) / max(4, 48 / c.h), 0, c.h);
                    notes::setLevel(laneStroke.grid, c, cell, h);
                    laneNotice(s, cell, h);
                } else { // Inside a loop a drag spreads the value it began on, in any direction.
                    auto to = gridCell(pt);
                    int ax = cell % p.w, ay = cell / p.w, bx = clamp(to.x, 0, p.w - 1), by = clamp(to.y, 0, p.h - 1);
                    int n = max({abs(bx - ax), abs(by - ay), 1});
                    for (int k = 0; k <= n; k++) {
                        int i = (ay + (by - ay) * k / n) * p.w + ax + (bx - ax) * k / n;
                        if (fieldPart(i) != s.part)
                            break;
                        notes::setLevel(laneStroke.grid, c, i, laneStroke.start);
                        cell = i;
                    }
                    laneNotice(s, cell, laneStroke.start);
                }
                laneStroke.x = 0;
                laneStroke.waiting = true;
                repaint();
                return;
            }
            auto cells = notes::track(p, s.part);
            int start = int(find(cells.begin(), cells.end(), cell) - cells.begin());
            if (laneStroke.x < 0) {
                laneStroke.x = start;
                laneStroke.across = !laneStroke.fixed && strandOf(s.part) && strandOf(s.part)->loop && upright(cells, start);
            }
            int away = laneStroke.across ? pt.x - laneStroke.from.x : laneStroke.from.y - pt.y;
            int h = clamp(laneStroke.start + away / max(4, 48 / c.h), 0, c.h);
            int to = laneStroke.fixed ? start : nearest(cells, pt), from = laneStroke.x, n = int(cells.size());
            // Follow the loop the short way, so crossing its start does not redraw the rest.
            bool round = strandOf(s.part) && strandOf(s.part)->loop;
            int by = to >= from ? 1 : -1;
            if (round && abs(to - from) > n / 2)
                by = -by;
            for (int k = from;; k = mod(k + by, n)) {
                notes::setLevel(laneStroke.grid, c, cells[k], h);
                if (k == to)
                    break;
            }
            laneStroke.x = to;
            laneStroke.waiting = true;
            cell = cells[to];
            laneNotice(s, cell, h);
            repaint();
            return;
        }
        auto [a, b] = notes::span(p, s.part);
        auto to = gridCell(pt);
        int x = clamp(to.x, a, b - 1), h = clamp(c.y - to.y + 1, 0, c.h);
        // A quick drag still draws every column it crossed.
        int from = laneStroke.x < 0 ? x : laneStroke.x;
        for (int k = min(from, x); k <= max(from, x); k++)
            if (k != from || k == x)
                notes::setBar(laneStroke.grid, c, k, h);
        laneStroke.x = x;
        laneStroke.waiting = true;
        cell = (c.y - max(h, 1) + 1) * p.w + x;
        laneNotice(s, cell, h);
        repaint();
    }
    void laneTick() {
        if (!laneStroke.waiting)
            return;
        laneStroke.waiting = false;
        auto said = notice;
        auto before = undo.size();
        safe([&] {
            J j = doc;
            putCells(j, laneStroke.grid);
            change(j, 0, true, laneStroke.merged);
            notice = said;
        });
        laneStroke.merged |= undo.size() > before;
    }
    void laneUp() {
        laneTick();
        laneStroke = {};
        refresh();
    }
    bool nudgeLane(int by) {
        auto s = spotAt(cell);
        if (!s.part || soundAt(cell).first || (control(s).slot && (mode == "Note" || onSound)))
            return false;
        auto &c = control(s);
        int h = clamp(levelAt(c, cell) + by, 0, c.h);
        Grid g = p;
        if (c.slot)
            notes::setLevel(g, c, cell, h);
        else {
            notes::setBar(g, c, cell % p.w, h);
            cell = c.y * p.w + cell % p.w;
        }
        J j = doc;
        putCells(j, g);
        change(j, 0, true);
        laneNotice(s, cell, h);
        return true;
    }
    // Editing a sound where it sits on the grid: the same changes the Nest view makes, without leaving the canvas.
    void setSound(Id part, const string &expr, const string &said) {
        J j = doc;
        for (auto &z : j["instruments"])
            if (z.at("id") == part)
                z["expr"] = expr;
        change(j);
        syncShown();
        refresh();
        notice = p.ins.at(part).name + "    " + said + "    /    Undo restores it";
    }
    // A different operator in the same place, keeping the inputs it already has.
    void changeOperator(Id part, int node, const nest::Form &f) {
        Graph g(p.ins.at(part).expr);
        auto &old = g.nodes.at(node);
        check((node == 0) == (f.group == "Output"), "Only the last piece of a sound sends it out");
        string text = "(" + f.op + "@" + to_string(old.id);
        for (size_t k = 0; k < max(f.defaults.size(), old.args.size()); k++) {
            bool list = nest::listSize(f.op).second || f.group.starts_with("Extended") || f.group.starts_with("Shlisp");
            if (k >= f.defaults.size() && !list)
                break;
            text += " " + (k < old.args.size() ? g.print(old.args[k]) : f.defaults[k]);
        }
        try {
            setSound(part, nest::replace(g, node, text + ")"), old.op + " is now " + f.op);
        } catch (exception &) { // Its inputs do not suit the new one, so it starts from that one's own.
            setSound(part, nest::replace(g, node, nest::applyForm(g, node, f, false, firstSound())), old.op + " is now " + f.op + ", with its usual inputs");
        }
    }
    void wrapOperator(Id part, int node, const nest::Form &f) {
        Graph g(p.ins.at(part).expr);
        setSound(part, nest::replace(g, node, nest::applyForm(g, node, f, true, firstSound())), g.nodes.at(node).op + " now passes through " + f.op);
    }
    // The input that carries the sound through an operator, or -1.
    static int through(const Graph &g, int node) {
        for (int a : g.nodes.at(node).args)
            if (!g.nodes[a].op.empty() && g.nodes[a].op != "field")
                return a;
        return -1;
    }
    void removeOperator(Id part, int node) {
        Graph g(p.ins.at(part).expr);
        int keep = through(g, node);
        check(node > 0 && keep >= 0, "This piece has nothing to pass on in its place");
        setSound(part, nest::replace(g, node, g.print(keep)), g.nodes.at(node).op + " removed");
    }
    void rewriteOperator(Id part, int node, const string &text) {
        Graph g(p.ins.at(part).expr);
        setSound(part, nest::replace(g, node, text), g.nodes.at(node).op + " rewritten");
    }
    void giveLane(Id part, int node) {
        J j = doc;
        auto c = notes::addLane(j, part, node);
        change(j);
        syncShown();
        focus[part] = int(p.ins.at(part).lanes.size()) - 1;
        onSound = false;
        auto cells = notes::track(p, part);
        bool inside = fieldPart(cell) == part;
        if (!inside && find(cells.begin(), cells.end(), cell) == cells.end())
            cell = cells.at(min<size_t>(1, cells.size() - 1));
        reveal();
        refresh();
        notice = p.ins.at(part).name + (inside ? "    /    Drag across the squares, then set each in the panel, from " : "    /    Drag along the notes with Look to draw this lane, from ") + tidy(c.low) +
                 " to " + tidy(c.high) + ".";
    }
    void takeLane(notes::Spot s) {
        auto c = control(s);
        auto [a, b] = notes::span(p, s.part);
        Grid g = p;
        for (int x = a; x < b && !c.slot; x++)
            notes::setBar(g, c, x, 0);
        if (c.slot)
        {
            for (int i : notes::track(p, s.part))
                notes::setLevel(g, c, i, 0);
            for (int i : notes::field(p, s.part))
                notes::setLevel(g, c, i, 0);
        }
        J j = doc;
        putCells(j, g);
        for (auto &z : j["instruments"])
            if (z.at("id") == s.part) {
                z["lanes"].erase(s.index);
                if (z["lanes"].empty())
                    z.erase("lanes");
            }
        change(j);
        notice = "Lane removed. The number is back to the one written in the sound.";
    }
    void rangeLane(notes::Spot s, double low, double high) {
        J j = doc;
        for (auto &z : j["instruments"])
            if (z.at("id") == s.part)
                notes::setRange(z, s.index, low, high);
        change(j);
        notice = p.ins.at(s.part).name + "    " + laneName(s) + "    " + tidy(low) + " to " + tidy(high);
    }
    unique_ptr<ui::AlertWindow> ask;
    void askRange(notes::Spot s) {
        auto &c = control(s);
        ask = make_unique<ui::AlertWindow>("Lane range", "What the shortest and tallest bars set " + laneName(s) + " to.",
                                           ui::MessageBoxIconType::NoIcon, this);
        ask->addTextEditor("low", tidy(c.low), "Shortest bar");
        ask->addTextEditor("high", tidy(c.high), "Tallest bar");
        ask->addButton("Apply", 1, K(K::returnKey));
        ask->addButton("Cancel", 0, K(K::escapeKey));
        ask->enterModalState(true, ui::ModalCallbackFunction::create([this, s](int ok) {
            auto low = ask->getTextEditorContents("low").trim(), high = ask->getTextEditorContents("high").trim();
            ask.reset();
            if (ok)
                safe([&] {
                    for (auto &v : {low, high})
                        check(v.isNotEmpty() && v.containsOnly("-+.0123456789eE"), "Enter two numbers");
                    rangeLane(s, low.getDoubleValue(), high.getDoubleValue());
                });
            repaint();
        }));
    }
    // Everything stacked in a packed square.
    bool squareMenu(int i, bool sound) {
        auto row = strand(i);
        bool inside = fieldPart(i);
        if ((!row && !inside) || mode == "Note")
            return false;
        if (i != cell)
            chosen = layer = 0;
        cell = i;
        Id part = inside ? fieldPart(i) : row->part;
        ui::PopupMenu menu;
        vector<function<void()>> does;
        if (inside && owned.at[i].size() > 1) {
            for (int k = 0; k < int(owned.at[i].size()); k++)
                does.push_back([this, k] { layer = k; chosen = 0; refresh(); }),
                    menu.addItem(int(does.size()), S::fromUTF8(("Edit " + p.ins.at(owned.at[i][k]).name + " here").c_str()), true,
                                 owned.at[i][k] == part);
            menu.addSeparator();
        }
        auto add = [&](ui::PopupMenu &m, const string &name, function<void()> f, bool on = true, bool tick = false) {
            does.push_back(std::move(f));
            m.addItem(int(does.size()), S::fromUTF8(name.c_str()), on, tick);
        };
        auto [who, op] = operatorAt(i);
        if (sound && who) {
            auto &s = shown.at(who);
            for (int o : operatorsAt(i))
                for (int a : s.graph.nodes[o].args)
                    if (patch::isNumber(s.graph.nodes[a]))
                        add(menu, "Give " + patch::label(s.graph, o) + " " + nest::slot(s.graph, a) + " (" + s.graph.nodes[a].text + ") a lane",
                            [this, who = who, a] { giveLane(who, a); }, s.tunable[a]);
            if (does.empty())
                menu.addItem(9999, "This one has no numbers of its own", false);
            int node = op;
            {
                // What Nest can do to this piece, here.
                map<string, ui::PopupMenu> change, wrap;
                for (auto &f : nest::forms) {
                    if ((node == 0) != (f.group == "Output"))
                        continue;
                    add(change[f.group], f.op, [this, who = who, node, &f] { changeOperator(who, node, f); }, true, f.op == s.graph.nodes[node].op);
                    if (node > 0 && !f.defaults.empty() && !nest::namesSound(f.op))
                        add(wrap[f.group], f.op, [this, who = who, node, &f] { wrapOperator(who, node, f); });
                }
                ui::PopupMenu changes, wraps;
                for (auto &[group, sub] : change)
                    changes.addSubMenu(group, sub);
                for (auto &[group, sub] : wrap)
                    wraps.addSubMenu(group, sub);
                menu.addSeparator();
                menu.addSubMenu("Change " + s.graph.nodes[node].op + " to", changes);
                menu.addSubMenu("Pass it through", wraps, node > 0);
                add(menu, "Remove " + s.graph.nodes[node].op + ", keep what feeds it", [this, who = who, node] { removeOperator(who, node); },
                    node > 0 && through(s.graph, node) >= 0);
                menu.addSeparator();
            }
            add(menu, "Open in Nest", [this, who = who, node] {
                command("Nest");
                if (mode == "Nest" && instrument == who && validText)
                    selectNode(node);
            });
        } else {
            auto &lanes = p.ins.at(part).lanes;
            auto now = spotAt(i);
            for (int k = 0; k < int(lanes.size()); k++) {
                if (lanes[k].slot && !laneIn(part, k, inside))
                    continue;
                ui::PopupMenu sub;
                notes::Spot s{part, k};
                add(sub, "Draw this lane", [this, s] { focus[s.part] = s.index; refresh(); }, true, now.index == k);
                add(sub, "Set its range...", [this, s] { askRange(s); });
                add(sub, "Remove it", [this, s] { takeLane(s); });
                menu.addSubMenu(S(laneName(s)), sub);
            }
            if (inside) {
                ui::PopupMenu sub;
                Graph sound(p.ins.at(part).expr);
                for (int o = 0; o < int(sound.nodes.size()); o++)
                    for (int a : sound.nodes[o].args)
                        if (sound.nodes[o].op != "sequence" && patch::isNumber(sound.nodes[a]) && patch::tunable(sound, a) &&
                            none_of(lanes.begin(), lanes.end(), [&](auto &c) { return patch::leaf(sound, c) == a; }))
                            add(sub, patch::label(sound, o) + " " + nest::slot(sound, a) + " (" + sound.nodes[a].text + ")",
                                [this, part, a] { giveLane(part, a); });
                menu.addSubMenu("Let fish play another number here", sub);
            } else
                add(menu, "Edit the notes", [this] { command("Note"); });
            add(menu, "Open this sound", [this] { command("Nest"); });
        }
        menu.showMenuAsync(ui::PopupMenu::Options(), [this, does](int k) {
            if (k > 0 && k <= int(does.size()))
                safe([&] { does[k - 1](); });
            repaint();
        });
        return true;
    }
    // One row of the panel. Dragging it changes the value it shows.
    struct Field {
        R r;
        Id part = 0;
        int node = -1, lane = -1;
    };
    vector<Field> fieldsShown;
    bool fieldDown(ui::Point<int> pt, bool menu) {
        for (auto &f : fieldsShown)
            if (f.r.contains(pt)) {
                if (f.lane >= 0) {
                    focus[f.part] = f.lane;
                    onSound = false;
                    notes::Spot s{f.part, f.lane};
                    if (menu)
                        askRange(s);
                    else {
                        laneStroke = {f.part, f.lane, -1, p, false, false, pt, levelBefore(s, cell), true, false};
                        laneNotice(s, cell, levelAt(control(s), cell));
                    }
                } else if (menu) {
                    if (shown.at(f.part).tunable[f.node])
                        giveLane(f.part, f.node);
                } else {
                    auto &n = shown.at(f.part).graph.nodes[f.node];
                    knob = {f.part, f.node, pt, n.value, n.value};
                    knob.whole = n.text.find('.') == string::npos && abs(n.value) >= 1;
                }
                repaint();
                return true;
            }
        return false;
    }
    template <class T> void drawSquarePanel(ui::Graphics &g, T text, int x, int y) {
        Id inside = fieldPart(cell), part = inside ? inside : strand(cell)->part;
        Strand none;
        auto &row = inside ? none : *strand(cell);
        auto &z = p.ins.at(part);
        int at = place(cell), bottom = panelBottom() - 8;
        string head = inside ? "Inside " + z.name : z.name + (row.loop ? at ? "   step " + to_string(at) + " of " + to_string(row.cells.size() - 1) : "   starts here"
                                         : "   step " + to_string(at + 1));
        text(head, {x, y, inner(), 24}, 18, ink, 1);
        y += 28;
        if (inside) {
            int middle = notes::opOf(p, p.c[cell].action) == "play" ? int(p.actions.at(p.c[cell].action).args[1].value.n)
                         : owned.middle.count(part)                      ? owned.middle.at(part)
                                                                         : 0;
            auto &all = owned.at[cell];
            if (all.size() > 1) {
                string others;
                for (Id o : all)
                    if (o != part)
                        others += (others.empty() ? "" : ", ") + p.ins.at(o).name;
                text("Also inside " + others + ". Right-click to edit their values here.", {x, y, inner(), 36}, 13, C(0xff057a66), 2);
                y += 40;
            }
            text("A fish here keeps " + z.name + " playing and sets the values below. " +
                     (middle ? "Notes above step " + to_string(middle) + " turn it right, lower ones left." : ""),
                 {x, y, inner(), 54}, 13, ink, 3);
            y += 60;
        }
        if (auto s = selectedNote()) {
            text("Note   " + noteLabel(s->first, s->second), {x, y, inner(), 20}, 14, ink, 1);
            y += 24;
        }
        auto field = [&](C tint, const string &name, const string &value, bool on, Field f) {
            if (y + 24 > bottom)
                return;
            R r(x, y, inner(), 24);
            g.setColour(on ? C(0xffdcefe8) : C(0xfff3f6f4));
            g.fillRect(r);
            g.setColour(tint);
            g.fillRect(r.withWidth(6));
            text(name, r.withTrimmedLeft(14).withTrimmedRight(74), 14, ink, 1);
            R box(r.getRight() - 70, r.getY() + 2, 68, 20);
            g.setColour(white);
            g.fillRect(box);
            g.setColour(ink.withAlpha(.35f));
            g.drawRect(box);
            g.setColour(ink);
            g.setFont(ui::FontOptions(14.f));
            g.drawText(S(value), box, ui::Justification::centred);
            f.r = r;
            fieldsShown.push_back(f);
            y += 27;
        };
        auto now = spotAt(cell);
        bool any = false;
        for (int k = 0; k < int(z.lanes.size()); k++) {
            auto &c = z.lanes[k];
            if (!c.slot || !laneIn(part, k, inside) || (inside && now.index != k && !levelAt(c, cell)))
                continue;
            if (!any)
                text(inside ? "PLAYED HERE" : "LANES HERE", {x, y, inner(), 20}, 12, teal, 1), y += 21;
            any = true;
            int h = levelAt(c, cell);
            field(C(0xff000000 | rgb(c.paint)), laneName({part, k}), h ? tidy(c.value(h)) : "held", now.index == k,
                  {{}, part, -1, k});
        }
        auto all = operatorsAt(cell);
        if (inside && shown.count(part))
            for (auto &c : z.lanes)
                if (auto &g = shown.at(part).graph; c.slot && levelAt(c, cell) && g.ids.count(c.op))
                    if (int o = g.ids.at(c.op); ranges::find(all, o) == all.end())
                        all.push_back(o);
        if (!all.empty() && y + 60 < bottom) {
            Id who = part;
            auto &s = shown.at(who);
            y += 6;
            text("SOUND HERE", {x, y, inner(), 20}, 12, teal, 1);
            y += 21;
            for (int o : all) {
                if (y + 26 > bottom)
                    break;
                string name = patch::label(s.graph, o), into;
                for (auto &n : s.graph.nodes)
                    if (n.op != "" && ranges::find(n.args, o) != n.args.end())
                        into = n.op;
                text(name + (into.empty() ? "" : "   feeds " + into), {x, y, inner(), 22}, 16, ink, 1);
                y += 25;
                for (int a : s.graph.nodes[o].args)
                    if (patch::isNumber(s.graph.nodes[a])) {
                        C tint = C(0xffb9c5bf);
                        for (auto &c : p.ins.at(who).lanes)
                            if (patch::leaf(s.graph, c) == a)
                                tint = C(0xff000000 | rgb(c.paint));
                        auto live = tuned.find({who, a});
                        field(tint, nest::slot(s.graph, a), live != tuned.end() ? tidy(live->second) : s.graph.nodes[a].text,
                              knob.part == who && knob.node == a, {{}, who, a, -1});
                    }
            }
        }
        if (y + 36 < bottom) {
            text(inside ? "Drag a value up or down. Drag across the squares to spread it. Right-click for more."
                        : "Drag a value up or down. Drag along the squares to draw the highlighted lane. Right-click for more.",
                 {x, y + 4, inner(), 50}, 13, teal, 3);
            y += 54;
        }
        contentNeed = min(y, bottom);
    }
    void drawStrand(ui::Graphics &g, const Strand &row) {
        auto clip = g.getClipBounds();
        int cut = row.sound() ? footer() : 0, zone = sz - cut;
        auto &z = p.ins.at(row.part);
        C own = z.anchor >= 0 ? C(0xff000000 | rgb(p.c[z.anchor].p)) : teal;
        for (int k = 0; k < int(row.cells.size()); k++) {
            int i = row.cells[k];
            auto a = drag && !preview.empty() ? preview[i] : p.c[i];
            auto r = box(i);
            if (!r.intersects(clip))
                continue;
            if (row.loop) { // A pale band keeps the way round visible between notes.
                g.setColour(white);
                g.fillRect(r);
                g.setColour(own.withAlpha(.13f));
                g.fillRect(r);
            }
            if (a.v[0] && a.p >= 2) {
                C c(0xff000000 | rgb(a.p));
                if (mono)
                    c = C::greyLevel(.25f + .28f * ((a.p - 2) / 6));
                if (!row.loop) {
                    g.setColour(white);
                    g.fillRect(r);
                }
                g.setColour(c.withAlpha(.22f));
                g.fillRect(r.withHeight(zone));
                int tall = max(2, int(lround(double(zone) * min(int(a.v[0]), row.ceiling) / row.ceiling)));
                g.setColour(c);
                g.fillRect(r.getX(), r.getY() + zone - tall, sz, tall);
                if (notes::begins(p, a)) { // The start of a note, marked on the side it is entered from.
                    int thick = max(1, sz / 10), from = k ? row.cells[k - 1] : i - 1;
                    g.setColour(ink);
                    g.fillRect(from == i + 1        ? R(r.getRight() - thick, r.getY(), thick, zone)
                               : from == i - p.w ? R(r.getX(), r.getY(), sz, thick)
                               : from == i + p.w ? R(r.getX(), r.getY() + zone - thick, sz, thick)
                                                 : R(r.getX(), r.getY(), thick, zone));
                }
            }
            if (row.loop && sz >= 9) {
                auto arrow = string(">v<^").find(a.g);
                bool waits = notes::waits(p, i);
                if (arrow != string::npos) {
                    float q = clamp(sz * .16f, 2.f, 7.f);
                    ui::Path tip;
                    tip.addTriangle(-q, -q, -q, q, q, 0);
                    tip.applyTransform(ui::AffineTransform::rotation(float(arrow) * ui::MathConstants<float>::halfPi)
                                           .translated(float(r.getCentreX()), r.getY() + zone * .5f));
                    g.setColour(ink.withAlpha(.55f));
                    g.fillPath(tip);
                }
                if (waits) {
                    float q = clamp(sz * .4f, 4.f, 14.f);
                    g.setColour(ink.withAlpha(.7f));
                    g.drawEllipse(ui::Rectangle<float>(q, q).withCentre({float(r.getCentreX()), r.getY() + zone * .5f}), max(1.f, sz / 14.f));
                }
            }
        }
        auto track = notes::track(p, row.part);
        auto line = [&](const Control &c, C colour, float width) {
            ui::Path path;
            float last = -1;
            for (int k = 0; k < int(track.size()); k++) {
                int i = track[k];
                int h = laneStroke.waiting && laneStroke.part == row.part ? patch::level(laneStroke.grid, c, i) : patch::level(p, c, i);
                auto r = box(i);
                if (h)
                    last = float(zone - 3) * h / c.h;
                if (last < 0)
                    continue;
                float y = float(r.getY() + zone - 1) - last;
                bool left = k && track[k - 1] == i + 1, right = k && track[k - 1] == i - 1;
                float x0 = float(left ? r.getRight() : r.getX()), x1 = float(left ? r.getX() : r.getRight());
                if ((left || right) && !path.isEmpty())
                    path.lineTo(x0, y);
                else
                    path.startNewSubPath(x0, y);
                path.lineTo(x1, y);
            }
            g.setColour(colour);
            g.strokePath(path, ui::PathStrokeType(width));
        };
        auto now = soundMode() ? spotAt(cell) : notes::Spot{};
        for (bool top : {false, true}) // The lane being drawn lies on top.
            for (int k = 0; k < int(z.lanes.size()); k++) {
                auto &c = z.lanes[k];
                bool on = now.part == row.part && now.index == k;
                if (!c.slot || on != top || !laneIn(row.part, k, false))
                    continue;
                float w = clamp(sz / 10.f, 1.f, 3.f) * (on ? 1.6f : 1.f);
                if (sz >= 24 || on) // From afar, only the chosen lane stands out from the notes.
                    line(c, white, w + 2);
                else {
                    line(c, C(0xff000000 | rgb(c.paint)).darker(.5f).withAlpha(.7f), 1);
                    continue;
                }
                line(c, C(0xff000000 | rgb(c.paint)).darker(.25f), w);
            }
        if (row.sound()) {
            auto &s = shown.at(row.part);
            for (int k = 0; k < int(row.ops.size()); k++) {
                int node = row.ops[k], q = k % row.per;
                auto r = box(row.cells[k / row.per]).withTrimmedTop(zone);
                r = R(r.getX() + q * sz / row.per, r.getY(), (q + 1) * sz / row.per - q * sz / row.per, r.getHeight());
                if (!r.intersects(clip))
                    continue;
                g.setColour(nodeColour(s.graph, node));
                g.fillRect(r.withTrimmedRight(1).withTrimmedBottom(1));
                auto &args = s.graph.nodes[node].args;
                for (auto &c : z.lanes) // A corner in the lane's colour marks the number it plays.
                    if (int leaf = patch::leaf(s.graph, c); leaf >= 0 && ranges::find(args, leaf) != args.end()) {
                        int size = max(3, cut / 2);
                        g.setColour(white);
                        g.fillRect(r.getRight() - size - 2, r.getY(), size + 1, size + 1);
                        g.setColour(C(0xff000000 | rgb(c.paint)));
                        g.fillRect(r.getRight() - size - 1, r.getY(), size, size);
                    }
                if (r.getWidth() >= 26) {
                    string label = patch::label(s.graph, node);
                    if (r.getWidth() >= 60)
                        for (int a : args)
                            if (patch::isNumber(s.graph.nodes[a]))
                                label += " " + s.graph.nodes[a].text;
                    g.setColour(white);
                    g.setFont(ui::FontOptions(clamp(cut * .72f, 8.f, 13.f), ui::Font::bold));
                    g.drawFittedText(S(label), r.reduced(2, 1), ui::Justification::centredLeft, r.getWidth() >= 60 ? 2 : 1, .6f);
                }
            }
        }
        if (row.loop && sz >= 7 && !fields.count(row.part)) { // The name sits just inside the loop.
            int l = p.w, t = p.h;
            for (int i : row.cells)
                l = min(l, i % p.w), t = min(t, i / p.w);
            if (p.c[(t + 1) * p.w + l + 1] == Cell{} && !strand((t + 1) * p.w + l + 1))
                badge(g, z.name, box((t + 1) * p.w + l + 1).getTopLeft(), clamp(sz * .85f, 9.f, 15.f), true);
        }
    }
    // Labels are drawn last and never over each other: part names, then what the fish set, then value names.
    struct Label {
        string name;
        ui::Point<int> at;
        float size;
        bool bold;
    };
    vector<Label> labels;
    vector<R> labelled;
    void badge(ui::Graphics &, const string &name, ui::Point<int> at, float size, bool bold) { labels.push_back({name, at, size, bold}); }
    void drawLabels(ui::Graphics &g, bool names) {
        for (auto &l : labels) {
            if (l.bold != names)
                continue;
            ui::Font font(l.bold ? ui::FontOptions(l.size, ui::Font::bold) : ui::FontOptions(l.size));
            R r(l.at.x, l.at.y, ui::GlyphArrangement::getStringWidthInt(font, S::fromUTF8(l.name.c_str())) + 8, int(l.size) + 4);
            if (ranges::any_of(labelled, [&](auto &o) { return o.intersects(r); }))
                continue;
            labelled.push_back(r.expanded(3, 1));
            stamp(g, l.name, l.at, l.size, l.bold);
        }
    }
    void stamp(ui::Graphics &g, const string &name, ui::Point<int> at, float size, bool bold) {
        ui::Font font(bold ? ui::FontOptions(size, ui::Font::bold) : ui::FontOptions(size));
        auto text = S::fromUTF8(name.c_str());
        R r(at.x, at.y, ui::GlyphArrangement::getStringWidthInt(font, text) + 8, int(size) + 4);
        g.setColour(white.withAlpha(bold ? .92f : .85f));
        g.fillRect(r);
        g.setColour(ink);
        g.setFont(font);
        g.drawText(text, r, ui::Justification::centred);
    }
    // The inside of a loop is its sound. Colour depth is one number, and the dot is a second.
    void drawFields(ui::Graphics &g) {
        auto clip = g.getClipBounds();
        for (Id part : fieldOrder) {
            auto &cells = fields.at(part);
            auto &z = p.ins.at(part);
            struct Patch {
                int l = 512, t = 512, r = -1, b = -1;
                int home = -1; // Its lowest, leftmost square that no loop inside covers: where its name goes.
            };
            map<int, Patch> patches;
            int l = p.w, t = p.h, dots = -1;
            auto &from = laneStroke.waiting && laneStroke.part == part ? laneStroke.grid : static_cast<const Grid &>(p);
            for (int i : cells) {
                l = min(l, i % p.w), t = min(t, i / p.w);
                auto r = box(i);
                int count = 0;
                bool seen = r.intersects(clip), under = !owned.at[i].empty() && owned.at[i].back() != part;
                if (seen && !under) {
                    g.setColour(white);
                    g.fillRect(r);
                }
                for (int k = 0; k < int(z.lanes.size()); k++) {
                    auto &c = z.lanes[k];
                    bool drawing = laneStroke.waiting && laneStroke.part == part;
                    int h = !c.slot || !laneIn(part, k, true) ? 0 : drawing ? patch::level(from, c, i) : levelAt(c, i);
                    if (!h)
                        continue;
                    float level = float(h) / c.h;
                    C tint(0xff000000 | rgb(c.paint));
                    if (mono)
                        tint = C::greyLevel(.25f + .28f * ((c.paint - 2) / 6));
                    if (!count++) {
                        if (seen) {
                            g.setColour(tint.withAlpha((under ? .6f : 1.f) * (.10f + .75f * level))); // A loop inside lets the outer one show through.
                            g.fillRect(r.withTrimmedRight(sz >= 9 ? 1 : 0).withTrimmedBottom(sz >= 9 ? 1 : 0));
                        }
                        auto &q = patches[k];
                        q.l = min(q.l, i % p.w), q.r = max(q.r, i % p.w), q.t = min(q.t, i / p.w), q.b = max(q.b, i / p.w);
                        if (fieldAt[i] == part && (q.home < 0 || i / p.w > q.home / p.w || (i / p.w == q.home / p.w && i % p.w < q.home % p.w)))
                            q.home = i;
                    } else if (seen && sz >= 5) {
                        dots = k;
                        float size = max(1.5f, sz * (.12f + .5f * level)), step = sz * .5f;
                        auto dot = ui::Rectangle<float>(size, size).withCentre(
                            {r.getX() + sz * .5f + (count - 2) * step * .5f, r.getY() + sz * .5f});
                        g.setColour(white.withAlpha(.7f));
                        g.fillEllipse(dot.expanded(max(.5f, sz / 24.f)));
                        g.setColour(tint.darker(.55f));
                        g.fillEllipse(dot);
                    }
                }
            }
            if (sz < 7)
                continue;
            int named = t * p.w + l; // The name sits on the part's own first square, clear of any loop inside it.
            if (auto own = ranges::find_if(cells, [&](int i) { return fieldAt[i] == part; }); own != cells.end())
                named = *own;
            badge(g, z.name, box(named).getTopLeft(), clamp(sz * .85f, 9.f, 17.f), true);
            if (sz < 12)
                continue;
            for (auto &[k, q] : patches) {
                if (q.home < 0)
                    continue;
                auto at = box(q.home).getBottomLeft();
                badge(g, laneName({part, k}), {at.x, at.y - 15}, 11, false);
            }
            if (auto &q = patches.begin()->second; dots >= 0 && sz >= 15 && fieldAt[(t + 1) * p.w + q.l] == part) {
                badge(g, "dots  " + laneName({part, dots}), box((t + 1) * p.w + q.l).getTopLeft().translated(0, 4), 11, false);
            }
        }
    }
    // While it plays: which loops are going round, what each fish sets, and what turned it.
    void drawLive(ui::Graphics &g) {
        if (moving.empty())
            return;
        C flash(0xffea6226);
        for (auto &row : strands) {
            bool on = playing.count(row.part), soon = queued.count(row.part);
            if (!row.loop || (!on && !soon))
                continue;
            int l = p.w, t = p.h, rr = 0, b = 0;
            for (int i : row.cells)
                l = min(l, i % p.w), rr = max(rr, i % p.w), t = min(t, i / p.w), b = max(b, i / p.w);
            auto rect = box(t * p.w + l).getUnion(box(b * p.w + rr));
            g.setColour(ink);
            if (on)
                g.drawRect(rect, clamp(sz / 5, 2, 5));
            else { // It has been visited and starts on its next beat.
                auto f = rect.toFloat();
                float dash[] = {6, 5};
                for (auto line : {ui::Line<float>(f.getTopLeft(), f.getTopRight()), ui::Line<float>(f.getTopRight(), f.getBottomRight()),
                                  ui::Line<float>(f.getBottomRight(), f.getBottomLeft()), ui::Line<float>(f.getBottomLeft(), f.getTopLeft())})
                    g.drawDashedLine(line, dash, 2, 2.f);
            }
        }
        for (auto &f : moving) {
            if (!f.drift)
                continue;
            Id part = fieldPart(f.pos);
            auto centre = box(f.pos).toFloat().getCentre();
            if (part && !reduced && f.steerAge >= 0 && f.steerAge < .45f) {
                float fade = 1 - f.steerAge / .45f;
                g.setColour(flash.withAlpha(fade));
                for (auto &m : moving)
                    if (m.ins == part) { // The note that turned it.
                        g.drawLine(ui::Line<float>(box(m.pos).toFloat().getCentre(), centre), 2.5f);
                        g.drawRect(box(m.pos).expanded(2), 3);
                    }
                float to = headingAngle(f.d, f.hx, f.hy) + ui::MathConstants<float>::halfPi, from = to - f.steerWay * 1.1f;
                ui::Path turn;
                turn.addCentredArc(centre.x, centre.y, sz * 1.15f, sz * 1.15f, 0, from, to, true);
                g.strokePath(turn, ui::PathStrokeType(3.f));
            }
            if (!reduced && f.metAge >= 0 && f.metAge < .6f) {
                float grow = f.metAge / .6f, size = sz * (1.2f + 4 * grow);
                g.setColour(flash.withAlpha(1 - grow));
                g.drawEllipse(ui::Rectangle<float>(size, size).withCentre(centre), 3.f);
            }
            if (!part)
                continue;
            g.setColour(ink);
            g.drawEllipse(ui::Rectangle<float>(sz * 1.5f, sz * 1.5f).withCentre(centre), 1.5f);
            if (sz < 10)
                continue;
            string text;
            auto &lanes = p.ins.at(part).lanes;
            for (int k = 0; k < int(lanes.size()); k++)
                if (int h = lanes[k].slot && laneIn(part, k, true) ? levelAt(lanes[k], f.pos) : 0)
                    text += (text.empty() ? "" : "    ") + laneName({part, k}) + " " + tidy(lanes[k].value(h));
            if (text.empty())
                continue;
            ui::Font font(ui::FontOptions(11.f, ui::Font::bold));
            int w = ui::GlyphArrangement::getStringWidthInt(font, S(text)) + 10;
            R tag(int(centre.x) + sz, int(centre.y) - 8, w, 16);
            if (tag.getRight() > canvas.getRight() - 4)
                tag.setX(int(centre.x) - sz - w);
            labelled.push_back(tag.expanded(3, 1));
            g.setColour(ink.withAlpha(.88f));
            g.fillRect(tag);
            g.setColour(white);
            g.setFont(font);
            g.drawText(S(text), tag, ui::Justification::centred);
        }
    }
    void keepWake() {
        auto diff = wakeLeft;
        if (liveValues.size() == p.c.size()) {
            diff.clear();
            for (int i = 0; i < int(p.c.size()); i++)
                if (liveValues[i] != p.c[i].v)
                    diff[i] = liveValues[i];
        }
        check(!diff.empty(), "The fish have changed nothing yet. Fish with a wake change the squares they play.");
        Grid g = p;
        for (auto &[i, v] : diff)
            if (i < int(g.c.size()))
                g.c[i].v = v;
        J j = doc;
        putCells(j, g);
        change(j);
        wakeLeft.clear();
        notice = to_string(diff.size()) + " squares kept as the fish left them    /    Undo restores them";
    }
    // The built-in sound for a new part: a plucked string with echoes.
    static constexpr const char *pluckPart = R"JSON({"name": "Pluck", "expr": "(stereo@931 (mix@932 (mul@930 (xstring@933 (trig@934) (add@935 (mul@936 (mul@937 (sequence@938 (mul@939 (geo@940 h) 0.015625) 114.04 64 76.1 85.43 95.89) 0.125) 0.015625) -0.015625) 1 1) 0.36) (mul@941 (comb@942 (tap@943 930) 0.5 0.45 0.6) 0.3)) (mix@944 (mul@945 (tap@946 930) 0.6) (mul@947 (comb@948 (tap@949 930) 0.375 0.5 0.6) 0.45)))", "lanes": [{"op": 941, "arg": 1, "y": 0, "height": 4, "paint": 5, "low": 0.1, "high": 0.6, "slot": 1, "name": "echo level"}, {"op": 930, "arg": 1, "y": 0, "height": 16, "paint": 17, "low": 0.22, "high": 0.44, "slot": 2, "name": "pluck"}, {"op": 942, "arg": 2, "y": 0, "height": 16, "paint": 11, "low": 0.1, "high": 0.74, "slot": 3, "name": "echo"}, {"op": 945, "arg": 1, "y": 0, "height": 16, "paint": 5, "low": 0.1, "high": 0.85, "slot": 4, "name": "width"}, {"op": 947, "arg": 1, "y": 0, "height": 16, "paint": 12, "low": 0.15, "high": 0.7, "slot": 5, "name": "space"}]})JSON";
    // A whole part in one step: notes round the selected rectangle, the sound inside, and its fish.
    void newPart(int like) {
        check(!t.running, "Stop first, because this adds a fish");
        check(first >= 0 && last >= 0, "Choose Select and drag over empty squares first, at least 5 by 5");
        int x = min(first % p.w, last % p.w), y = min(first / p.w, last / p.w),
            w = abs(first % p.w - last % p.w) + 1, h = abs(first / p.w - last / p.w) + 1;
        J source;
        set<int> inner;
        if (like < 0) {
            source = J::parse(pluckPart);
            inner = {2, 3, 4, 5};
        } else {
            for (auto &z : doc["instruments"])
                if (z.at("id") == Id(like))
                    source = z;
            auto &lanes = p.ins.at(Id(like)).lanes;
            for (int k = 0; k < int(lanes.size()); k++)
                if (auto it = placed.find({Id(like), k}); lanes[k].slot && it != placed.end() && (it->second & 2))
                    inner.insert(lanes[k].slot);
        }
        J j = doc;
        Id part = notes::addLoop(j, x, y, w, h, source, inner);
        change(j);
        syncShown();
        first = last = -1;
        selecting = false;
        command("Look");
        cell = fields.at(part).front();
        refresh();
        notice = p.ins.at(part).name + " added    /    Press Play. Note edits its melody. Click inside to shape its sound.";
    }
    void exportAudio(const string &path, double seconds) {
        check(!exporting.active, "An export is already running");
        check(seconds >= 1 && seconds <= 3600, "Enter 1 to 3600 seconds");
        if (exporting.job.joinable())
            exporting.job.join();
        exporting.percent = 0;
        exporting.done = exporting.stop = false;
        exporting.error.clear();
        exporting.path = path;
        exporting.active = true;
        exporting.job = thread([this, project = p, path, frames = U(seconds * 48000)] {
            string part = path + ".part";
            try {
                Engine e(project, 48000);
                Wav wav;
                wav.open(part, frames, 48000);
                vector<Stereo> b(4800);
                for (U done = 0; done < frames && !exporting.stop;) {
                    size_t n = min<U>(b.size(), frames - done);
                    e.render(span(b).first(n));
                    wav.write(span(b).first(n));
                    done += n;
                    exporting.percent = int(done * 100 / frames);
                }
                wav.out.close();
                check(bool(wav.out), "The file could not be written");
                if (exporting.stop)
                    filesystem::remove(part);
                else {
                    filesystem::rename(part, path);
                    if (e.failed)
                        exporting.error = "Exported, but a fish stopped with a fault on the way";
                }
            } catch (exception &x) {
                error_code ec;
                filesystem::remove(part, ec);
                exporting.error = string("Export failed: ") + x.what();
            }
            exporting.done = true;
        });
    }
    void exportTick() {
        if (!exporting.active)
            return;
        if (!exporting.done) {
            notice = "Exporting audio    " + to_string(exporting.percent.load()) + "%";
            return;
        }
        exporting.job.join();
        exporting.active = false;
        notice = exporting.error.empty() ? "Exported " + exporting.path : exporting.error;
    }
    // Brings a WAV file into the project as a sound a part can play with (sample name ...).
    string importSound(const filesystem::path &path) {
        ifstream in(path, ios::binary);
        check(bool(in), "That file could not be opened");
        check(filesystem::file_size(path) <= 64u << 20, "That file is over 64 MB");
        string bytes((istreambuf_iterator<char>(in)), {});
        auto sound = readWav(bytes);
        auto j = doc;
        auto &list = j["samples"];
        check(list.size() < 16, "A project holds up to 16 sounds");
        string name;
        for (unsigned char c : path.stem().string())
            if (isalnum(c) || ((c == '-' || c == '_' || c == ' ') && !name.empty()))
                name += c == ' ' ? '-' : char(tolower(c));
        if (name.empty() || !isalpha((unsigned char)name[0]))
            name = "s" + name;
        name.resize(min<size_t>(name.size(), 28));
        auto taken = [&](const string &n) { return ranges::any_of(list, [&](auto &z) { return z.at("name") == n; }); };
        string base = name;
        for (int k = 2; taken(name); k++)
            name = base + to_string(k);
        size_t most = size_t(sound.rate) * 20;
        bool cut = sound.data->size() > most;
        list.push_back({{"name", name}, {"rate", sound.rate}, {"data", packSound(span(*sound.data).first(min(most, sound.data->size())))}});
        change(j);
        notice = "Sound brought in as " + name + (cut ? ", cut to 20 seconds" : "") + "    /    Play it with (sample " + name + " (strike) 1 0)";
        return name;
    }
    void askImport() {
        chooser = make_unique<ui::FileChooser>("Import a sound", ui::File::getSpecialLocation(ui::File::userMusicDirectory), "*.wav");
        chooser->launchAsync(ui::FileBrowserComponent::openMode | ui::FileBrowserComponent::canSelectFiles, [this](auto &fc) {
            safe([&] {
                if (auto f = fc.getResult(); f != ui::File{})
                    importSound(f.getFullPathName().toStdString());
            });
            repaint();
        });
    }
    void askExport() {
        check(!exporting.active, "An export is already running");
        ask = make_unique<ui::AlertWindow>("Export audio", "Records the piece from its start to a WAV file. How many seconds?",
                                           ui::MessageBoxIconType::NoIcon, this);
        ask->addTextEditor("seconds", "120", "Seconds");
        ask->addButton("Choose file...", 1, K(K::returnKey));
        ask->addButton("Cancel", 0, K(K::escapeKey));
        ask->enterModalState(true, ui::ModalCallbackFunction::create([this](int ok) {
            double seconds = ask->getTextEditorContents("seconds").trim().getDoubleValue();
            ask.reset();
            if (!ok)
                return;
            safe([&] {
                check(seconds >= 1 && seconds <= 3600, "Enter 1 to 3600 seconds");
                auto name = file.empty() ? string("Shoal") : file.stem().string();
                chooser = make_unique<ui::FileChooser>(
                    "Export audio", ui::File::getSpecialLocation(ui::File::userDocumentsDirectory).getChildFile(S(name + ".wav")), "*.wav");
                chooser->launchAsync(ui::FileBrowserComponent::saveMode | ui::FileBrowserComponent::warnAboutOverwriting |
                                         ui::FileBrowserComponent::canSelectFiles,
                                     [this, seconds](auto &fc) {
                                         safe([&] {
                                             auto f = fc.getResult();
                                             if (f != ui::File{})
                                                 exportAudio(f.withFileExtension(".wav").getFullPathName().toStdString(), seconds);
                                         });
                                     });
            });
            repaint();
        }));
    }
    // The lower part of the side panel in Look: every part, what it is doing now, and a click to go to it.
    vector<pair<R, Id>> partRows;
    int partRowCount() const {
        if (!panel || mode != "Look" || p.ins.empty())
            return 0;
        // What the chosen square shows comes first. The list takes the room left below it.
        int rows = min(int(p.ins.size()), (side.getBottom() - 12 - 26 - (contentNeed + 14)) / 20);
        return rows < 3 ? 0 : rows;
    }
    int contentNeed = 0; // How far down the panel this square's own details reach.
    int partListTop() const { return side.getBottom() - 12 - partRowCount() * 20 - 26; }
    // Where the rest of the panel must stop.
    int panelBottom() const { return side.getBottom(); }
    void drawPartList(ui::Graphics &g) {
        partRows.clear();
        int rows = partRowCount();
        if (!rows)
            return;
        vector<Id> ids;
        for (auto &[id, z] : p.ins)
            ids.push_back(id);
        Id current = currentPart();
        int at = int(ranges::find(ids, current) - ids.begin()), first = clamp(at - rows / 2, 0, int(ids.size()) - rows);
        int x = side.getX() + 16, y = partListTop(), w = inner();
        bool live = !moving.empty();
        g.setColour(line);
        g.fillRect(x, y, w, 1);
        g.setColour(teal);
        g.setFont(ui::FontOptions(12.f));
        g.drawText(S("PARTS") + (int(ids.size()) > rows ? "   " + S(first + 1) + " to " + S(first + rows) + " of " + S(int(ids.size())) : S()), R(x, y + 4, w, 20),
                   ui::Justification::centredLeft);
        g.drawText(live ? "now" : "length", R(x, y + 4, w, 20), ui::Justification::centredRight);
        y += 26;
        for (int k = first; k < first + rows; k++, y += 20) {
            Id id = ids[k];
            auto &z = p.ins.at(id);
            R row(x, y, w, 18);
            partRows.push_back({row, id});
            bool on = playing.count(id), soon = queued.count(id);
            g.setColour(id == current ? C(0xffdcefe8) : C(0xfff3f6f4));
            g.fillRect(row);
            int paint = z.anchor >= 0 ? p.c[z.anchor].p : 0;
            C tint = paint >= 2 ? C(0xff000000 | rgb(paint)) : ink;
            if (mono && paint >= 2)
                tint = C::greyLevel(.25f + .28f * ((paint - 2) / 6));
            g.setColour(tint);
            g.fillRect(row.withWidth(6));
            // A filled mark is going round now. A ring starts on its next beat.
            auto mark = ui::Rectangle<float>(9, 9).withCentre({float(x + 18), float(y + 9)});
            g.setColour(ink);
            if (on)
                g.fillEllipse(mark);
            else if (soon)
                g.drawEllipse(mark.reduced(.75f), 1.5f);
            g.setColour(live && !on && !soon ? ink.withAlpha(.5f) : ink);
            g.setFont(ui::FontOptions(14.f, on ? ui::Font::bold : ui::Font::plain));
            g.drawText(S::fromUTF8(z.name.c_str()), row.withTrimmedLeft(30).withTrimmedRight(96), ui::Justification::centredLeft);
            string state;
            if (live) {
                int fish = 0;
                for (auto &f : moving)
                    fish += f.drift && f.pos >= 0 && f.pos < int(owned.at.size()) && ranges::count(owned.at[f.pos], id);
                state = (fish ? to_string(fish) + " fish    " : string()) + (on ? "playing" : soon ? "next bar" : "waiting");
            } else if (auto own = strandOf(id))
                state = to_string(own->cells.size()) + " steps";
            g.setFont(ui::FontOptions(12.f));
            g.drawText(S(state), row.withTrimmedRight(6), ui::Justification::centredRight);
        }
    }
    bool partListDown(ui::Point<int> at) {
        for (auto &[row, id] : partRows)
            if (row.contains(at) && partRowCount()) {
                openPart(id);
                refresh();
                notice = p.ins.at(id).name + "    /    Click inside its loop to shape the sound. Note edits its melody.";
                repaint();
                return true;
            }
        return false;
    }
    void bendParts() {
        check(!t.running, "Stop first, because the grid changes size");
        J j = doc;
        int count = notes::bend(j);
        change(j);
        syncShown();
        command("Look");
        fit();
        notice = to_string(count) + " rows bent into loops    /    It sounds the same. Undo straightens them.";
    }
    void packParts() {
        check(!t.running, "Stop first, because the grid changes size");
        J j = doc;
        int w = p.w, h = p.h;
        int count = notes::pack(j);
        check(count > 0, "Nothing to pack. A part needs one fish and a plain row of notes.");
        change(j);
        syncShown();
        command("Look");
        fit();
        notice = to_string(count) + " parts packed    /    " + to_string(w) + " x " + to_string(h) + " is now " +
                 to_string(p.w) + " x " + to_string(p.h) + ", and sounds the same. Undo spreads it out again.";
    }
    bool soundMenu(int i) {
        auto [part, token] = soundAt(i);
        auto lane = linkedLane(i);
        bool number = part && token && token->kind == 'v';
        if (!number && !lane.part)
            return false;
        cell = i;
        int node = number ? token->node : -1;
        bool free = number && shown.at(part).tunable[node];
        ui::PopupMenu menu;
        if (lane.part) {
            menu.addItem(2, "Set the lane's range...");
            menu.addItem(3, "Remove this lane");
        } else
            menu.addItem(1, free ? "Give this number a lane in the notes" : "This number is fixed while playing", free);
        menu.addItem(4, "Open in Nest");
        Id who = lane.part ? lane.part : part;
        if (lane.part && node < 0)
            node = patch::leaf(Graph(p.ins.at(who).expr), control(lane));
        menu.showMenuAsync(ui::PopupMenu::Options(), [this, lane, who, node](int k) {
            safe([&] {
                if (k == 1)
                    giveLane(who, node);
                else if (k == 2)
                    askRange(lane);
                else if (k == 3)
                    takeLane(lane);
                else if (k == 4) {
                    command("Nest");
                    if (mode == "Nest" && instrument == who && validText)
                        selectNode(node);
                }
            });
            repaint();
        });
        return true;
    }
    void drawLanes(ui::Graphics &g) {
        labels.clear();
        labelled.clear();
        drawFields(g);
        for (auto &row : strands)
            drawStrand(g, row);
        // The grid again, over the coloured squares, so every square has an edge. Names and fish stay on top.
        drawLines(g, ink.withAlpha(sz >= 12 ? .5f : sz >= 7 ? .38f : .25f));
        drawLabels(g, true);
        drawLive(g);
        drawLabels(g, false);
        auto picked = soundMode() ? linkedLane(cell) : notes::Spot{};
        for (auto &[id, z] : p.ins) {
            if (z.lanes.empty())
                continue;
            auto [a, b] = notes::span(p, id);
            for (int k = 0; k < int(z.lanes.size()); k++) {
                auto &c = z.lanes[k];
                if (c.slot)
                    continue;
                auto r = box((c.y - c.h + 1) * p.w + a).withSize((b - a) * sz, c.h * sz);
                C tint(0xff000000 | rgb(c.paint));
                g.setColour(tint.withAlpha(.10f));
                g.fillRect(r);
                g.setColour(tint);
                g.fillRect(r.getX(), r.getBottom() - 1, r.getWidth(), 1);
                if (picked.part != id || picked.index != k)
                    continue;
                g.drawRect(r.expanded(1), 2);
                auto s = shown.find(id);
                if (s != shown.end()) { // A line ties the lane to its number.
                    int leaf = patch::leaf(s->second.graph, c);
                    for (auto &t : s->second.placed.plan.tokens)
                        if (t.node == leaf) {
                            auto to = box(s->second.placed.cell).translated(t.x * sz, t.y * sz).withWidth(t.w * sz);
                            float x = float(r.getRight() + sz), y = float(r.getCentreY());
                            ui::Path path;
                            path.startNewSubPath(float(r.getRight()), y);
                            path.lineTo(x, y);
                            path.lineTo(x, float(to.getCentreY()));
                            path.lineTo(float(to.getX()), float(to.getCentreY()));
                            g.strokePath(path, ui::PathStrokeType(2.f));
                            g.drawRect(to.expanded(2), 2);
                        }
                }
                auto text = laneName(picked) + "   " + tidy(c.low) + " to " + tidy(c.high);
                ui::Font font(ui::FontOptions(12.f, ui::Font::bold));
                R tab(r.getX(), r.getBottom() + 2, ui::GlyphArrangement::getStringWidthInt(font, S(text)) + 12, 17);
                g.setColour(ink);
                g.fillRect(tab.constrainedWithin(canvas));
                g.setColour(white);
                g.setFont(font);
                g.drawText(S(text), tab.constrainedWithin(canvas), ui::Justification::centred);
            }
        }
    }
    // Brings one part's notes, lanes and sound into view together.
    void framePart(Id part) {
        if (auto row = strandOf(part); row && row->loop) {
            int l = p.w, t = p.h, rr = 0, b = 0;
            for (int i : row->cells)
                l = min(l, i % p.w), rr = max(rr, i % p.w), t = min(t, i / p.w), b = max(b, i / p.w);
            sz = clamp(min((canvas.getWidth() - 32) / (rr - l + 3), (canvas.getHeight() - 32) / (b - t + 3)), 3, 56);
            ox = max(0, (l - 1) * sz - (canvas.getWidth() - 32 - (rr - l + 3) * sz) / 2);
            oy = max(0, (t - 1) * sz - (canvas.getHeight() - 32 - (b - t + 3) * sz) / 2);
            if (strand(cell) != row)
                cell = p.ins.at(part).anchor >= 0 ? p.ins.at(part).anchor : row->cells[0];
            repaint();
            return;
        }
        if (auto row = strandOf(part)) { // A packed part is one row, so go close enough to read it.
                int y = row->cells[0] / p.w;
                sz = 48;
                int x = cell / p.w == y ? cell % p.w : row->cells[0] % p.w;
                cell = y * p.w + x;
                ox = max(0, x * sz - canvas.getWidth() / 3);
                oy = max(0, y * sz - canvas.getHeight() / 2);
                repaint();
                return;
            }
        int l = p.w, r = 0, t = p.h, b = 0;
        auto add = [&](int x, int y, int w, int h) {
            l = min(l, x), r = max(r, x + w), t = min(t, y), b = max(b, y + h);
        };
        auto [x0, x1] = notes::span(p, part);
        for (auto &[id, f] : p.starts)
            if (f.ins == part)
                if (auto lane = notes::read(p, id)) {
                    int tall = 1;
                    for (auto &n : lane->notes)
                        tall = max(tall, n.h);
                    add(x0 - 1, lane->y - tall + 1, x1 - x0 + 1, tall);
                }
        for (auto &c : p.ins.at(part).lanes)
            add(x0, c.y - c.h + 1, x1 - x0, c.h);
        if (auto it = shown.find(part); it != shown.end())
            add(it->second.placed.cell % p.w, it->second.placed.cell / p.w, it->second.placed.plan.w,
                it->second.placed.plan.h);
        if (r <= l)
            return;
        sz = clamp(min((canvas.getWidth() - 32) / (r - l), (canvas.getHeight() - 32) / (b - t)), 3, 24);
        ox = l * sz;
        oy = max(0, t * sz - max(0, (canvas.getHeight() - 32 - (b - t) * sz) / 2));
        repaint();
    }
    bool nudgeNumber(int by) {
        if (nudgeLane(by))
            return true;
        auto [part, token] = soundAt(cell);
        if (!part && onSound && operatorAt(cell).first) { // The first number of the chosen operator.
            auto [who, op] = operatorAt(cell);
            auto &g = shown.at(who).graph;
            for (int a : g.nodes[op].args)
                if (patch::isNumber(g.nodes[a])) {
                    double v = g.nodes[a].value;
                    bool whole = g.nodes[a].text.find('.') == string::npos && abs(v) >= 1;
                    setNumber(who, a, whole ? v + by : v ? v * (1 + .05 * by) : .01 * by, whole, false);
                    return true;
                }
            return true;
        }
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
            if (s.rows == 1)
                continue;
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
                C laned = white; // A number with a lane wears the lane's colour.
                if (t.kind == 'v')
                    for (auto &c : p.ins.at(id).lanes)
                        if (patch::leaf(s.graph, c) == t.node)
                            laned = C(0xff000000 | rgb(c.paint));
                g.setColour(t.kind == 'o'   ? accent
                            : t.kind == 'v' ? (laned != white      ? laned
                                               : live != tuned.end() ? C(0xffffd24a)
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
                g.setColour(t.kind == 'o' ? white : laned != white ? laned.contrasting() : ink);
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
            for (int y = 0; y < s.placed.plan.h && s.rows != 1; y++)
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
            if ((!f.drift && string("><v^/\\?_|@#").find(p.c[at].g) != string::npos) ||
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
        if (auto part = spotAt(i).part)
            return part;
        if (auto row = strand(i); row && (row->loop || operatorAt(i).first))
            return row->part;
        if (Id part = fieldPart(i))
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
        laneStroke = {};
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
        wire(fitButton, "Fit the whole grid, or this part when it already fits", "0", [this] {
            int was = sz;
            bool home = !ox && !oy;
            fit();
            if (Id part = partAt(cell); part && home && was == sz)
                framePart(part);
        });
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
    // The project's recordings, for new pieces that play one.
    string firstSound() const { return p.sounds.empty() ? "hit" : p.sounds.begin()->first; }
    vector<string> wordsFor(const string &op) const {
        vector<string> words;
        if (nest::namesSound(op)) {
            for (auto &[name, sound] : p.sounds)
                words.push_back(name);
            return words;
        }
        istringstream fields(op == "meter"   ? "mono left right peak rms"
                             : op == "clock" ? "bpm hz ms seconds"
                             : op == "anchor"
                                 ? "a w h p o n"
                                 : "a w h p o n ix iy d depth span forward lateral v");
        for (string field; fields >> field;)
            words.push_back(field);
        return words;
    }
    static constexpr array pieceGroups{"Output", "Extended oscillators", "Extended filters",
                                  "Extended clock and envelope", "Extended shaping", "Sources", "Drums", "Shlisp", "Shlisp grains",
                                  "Shlisp strings", "Shlisp control", "Shlisp shape",
                                  "Control", "Arithmetic",
                                  "Shape", "Time"};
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
                for (auto &word : wordsFor(op))
                    add(menu, word, word);
                if (nest::namesSound(op) && p.sounds.empty())
                    menu.addItem(9999, "Bring in a sound first, with File > Import Sound", false);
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
            for (string group : pieceGroups) {
                ui::PopupMenu section;
                for (auto &f : nest::forms)
                    if (f.group == group && ((node == 0) == (group == "Output"))) {
                        if (wrap && (f.defaults.empty() || nest::namesSound(f.op) || group == "Control" || group == "Output"))
                            continue;
                        auto expr = nest::applyForm(candidate, node, f, wrap, firstSound());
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
        if (form->group == "Sources" || form->group == "Drums")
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
    template <class F> void loopSmoke(F snap) {
        songDemo();
        auto start = doc;
        int loops = 0;
        for (auto &t : strands)
            loops += t.loop;
        check(loops == 12 && fields.size() == 12, "Loops and fields");
        snap("Field.png");
        auto event = [&](ui::Point<int> at, ui::Point<int> from) {
            auto now = ui::Time::getCurrentTime();
            return ui::MouseEvent(ui::Desktop::getInstance().getMainMouseSource(), at.toFloat(),
                                  ui::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, this, this, now,
                                  from.toFloat(), now, 1, at != from);
        };
        auto pull = [&](vector<ui::Point<int>> way) {
            mouseDown(event(way[0], way[0]));
            for (auto &at : way) {
                if (at != way[0])
                    mouseDrag(event(at, way[0]));
                timerCallback();
            }
            mouseUp(event(way.back(), way[0]));
        };
        for (Id part : {Id(8), Id(5), Id(6)}) {
            framePart(part);
            auto t = *strandOf(part);
            auto c = control({part, 0});
            check(canvas.contains(box(t.cells[0])) && partAt(t.cells[3]) == part, "Loop in view");
            // Draw a lane round every corner of the loop.
            auto first = box(t.cells[1]).withTrimmedBottom(footer()).getCentre();
            focus[part] = 0;
            cell = t.cells[1];
            vector<ui::Point<int>> way{first};
            for (int k = 2; k < 40; k++)
                way.push_back(box(t.cells[k]).withTrimmedBottom(footer()).getCentre());
            pull(way);
            set<int> levels;
            for (int k = 1; k < 40; k++)
                levels.insert(patch::level(p, c, t.cells[k]));
            check(undo.size() == 1 && patch::level(p, c, t.cells[50]) == patch::level(decode(start), c, t.cells[50]), "Lane round corners");
            command("Undo");
            check(doc == start, "Undo a loop lane");
            // Notes follow the loop too, and leave its arrows and waits alone.
            command("Note");
            auto lane = *notes::laneAt(p, t.cells[2]);
            check(lane.loop() && lane.notes.size() > 2, "Loop notes");
            for (int id = 0; id < int(lane.notes.size()); id++) {
                auto n = lane.notes[id];
                cell = lane.at(n.x);
                auto mid = box(lane.at(n.x + (n.len > 2 ? 1 : 0))).getCentre();
                int k = n.x + (n.len > 2 ? 1 : 0), by = n.h > 2 ? -1 : 1, far = by * max(6, sz / 3);
                pull({mid, upright(lane.path, k) ? mid.translated(far, 0) : mid.translated(0, -far)});
                auto now = notes::laneAt(p, cell);
                check(now && now->notes[id].h == n.h + by && now->notes[id].x == n.x, "Pitch on a loop");
                command("Undo");
                if (n.len > 2) {
                    pull({box(lane.at(n.x + n.len - 1)).getCentre().translated(0, 0), box(lane.at(n.x + n.len - 1)).getCentre()});
                    cell = lane.at(n.x);
                    check(keyPressed(K(K::leftKey, ui::ModifierKeys::shiftModifier, 0), this), "Shorten key");
                    check(notes::laneAt(p, cell)->notes[id].len == n.len - 1, "Length on a loop");
                    for (int i : lane.path)
                        check(notes::bed(p, p.c[i]).g == notes::bed(decode(start), decode(start).c[i]).g, "Arrows stay");
                    command("Undo");
                }
                check(doc == start, "Loop undo");
            }
            command("Look");
            snap("Loop" + to_string(part) + ".png");
            undo.clear();
            redo.clear();
        }
        // Inside a loop: spread a value in two directions, set one in the panel, and add a number.
        for (Id part : {Id(6), Id(5), Id(1)}) {
            framePart(part);
            auto &cells = fields.at(part);
            int at = -1, to = -1, k = -1;
            for (int i : cells) {
                if (fieldAt[i] != part) // A loop inside this one shows its own values first.
                    continue;
                auto s = spotAt(i);
                check(s.part == part && partAt(i) == part && laneIn(part, s.index, true), "Field");
                int j = i + 2 * p.w + 2;
                if (at < 0 && fieldPart(j) == part && spotAt(j).index == s.index && levelAt(control(s), i) != levelAt(control(s), j))
                    at = i, to = j, k = s.index;
            }
            check(at >= 0, "Two values to spread");
            focus[part] = k;
            auto c = control({part, k});
            int h = levelAt(c, at);
            pull({box(at).getCentre(), box(to).getCentre()});
            check(levelAt(c, to) == h && levelAt(c, at + p.w + 1) == h && undo.size() == 1, "Spread a value");
            command("Undo");
            check(doc == start, "Undo a spread");
            cell = at;
            focus[part] = k;
            check(nudgeLane(h > 1 ? -1 : 1) && levelAt(c, at) == (h > 1 ? h - 1 : h + 1), "Nudge a field");
            command("Undo");
            cell = at;
            command("Look");
            snap("Inside" + to_string(part) + ".png");
            check(ranges::any_of(fieldsShown, [&](auto &f) { return f.part == part && f.lane == k; }), "Field panel");
            undo.clear();
            redo.clear();
        }
        {
            Id part = 1;
            cell = fields.at(part)[3];
            Graph g(p.ins.at(part).expr);
            int node = -1;
            for (int a = 0; a < int(g.nodes.size()); a++)
                if (g.nodes[a].text == "92" && patch::tunable(g, a))
                    node = a;
            giveLane(part, node);
            int k = int(p.ins.at(part).lanes.size()) - 1;
            check(spotAt(cell).index == k, "New number inside");
            int to = cell + 2 * p.w;
            pull({box(cell).getCentre(), box(to).getCentre()});
            check(laneName({part, k}).starts_with("shenv") && laneName({part, 0}) == "punch", "Lane names");
            check(levelAt(control({part, k}), to) > 0 && laneIn(part, k, true) && !laneIn(part, k, false), "Paint it");
            takeLane({part, k});
            check(decode(doc).c == decode(start).c, "Take it away");
        }
        selected = 300;
        cell = fields.at(6)[40];
        aimed = {};
        command("Fish");
        entry.setText("300 0 4/1", false);
        submit();
        check(p.starts.at(300).drift, "A new fish drifts");
        songDemo();
        selected = 201;
        command("Fish");
        cell = p.starts.at(201).pos;
        submit();
        check(p.starts.at(201).drift, "A fish keeps drifting");
        songDemo();
        // While it plays, the view follows it, and what the fish change can be kept.
        {
            {
                lock_guard guard(t.lock);
                t.init(p);
                vector<Stereo> b(48000 * 14);
                t.engine->render(b);
                check(!t.engine->failed && t.engine->waked && t.engine->meetings, "Wake and meetings");
            }
            timerCallback();
            check(!moving.empty() && !playing.empty() && liveValues.size() == p.c.size(), "Live view");
            bool tagged = false;
            for (auto &f : moving)
                tagged |= f.drift && fieldPart(f.pos);
            snap("Live.png");
            auto before = doc;
            command("Stop");
            check(!wakeLeft.empty() && liveValues.empty() && doc == before, "Stop keeps the wake to hand");
            keepWake();
            check(doc != before && undo.size() == 1 && wakeLeft.empty(), "Keep the wake");
            command("Undo");
            check(doc == before, "Undo the wake");
            selected = 201;
            cell = p.starts.at(201).pos;
            command("Fish");
            check(entry.getText().endsWith(" wake"), "Wake shown");
            submit();
            check(p.starts.at(201).wake && p.starts.at(201).drift, "A fish keeps its wake");
        }
        // A project saved as an image is a picture that opens as the same project.
        {
            songDemo();
            auto path = filesystem::temp_directory_path() / "shoal-image-test.png";
            auto before = tuple(canvas, sz, ox, oy, mode, cell);
            {
                lock_guard guard(t.lock);
                t.init(p);
                vector<Stereo> b(48000 * 14);
                t.engine->render(b);
            }
            timerCallback();
            writeProject(path);
            check(before == tuple(canvas, sz, ox, oy, mode, cell) && !moving.empty() && !liveValues.empty(), "Drawing it leaves the view alone");
            command("Stop");
            auto playing = [&] { ifstream f(path, ios::binary); return string(istreambuf_iterator<char>(f), {}); };
            auto first = playing();
            writeProject(path);
            check(first == playing(), "The image shows the written project, not the playing one");
            auto image = ui::ImageFileFormat::loadFrom(ui::File(path.string()));
            check(image.getWidth() == p.w * 32 + 32 && image.getHeight() == p.h * 32 + 32, "Image size");
            auto was = canonical(doc);
            if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot"))
                filesystem::copy_file(path, "Project.png", filesystem::copy_options::overwrite_existing);
            openDoc(blank());
            openDoc(load(path), path);
            check(canonical(doc) == was && file == path && doc == saved, "Open an image");
            filesystem::remove(path);
        }
        // One notation: what a square does is typed as text, and a dial typed in a sound reaches the grid.
        {
            songDemo();
            cell = p.at(20, 20);
            check(!p.c[cell].action && !p.c[cell + 1].action, "Squares with no action");
            command("Act");
            check(entry.getText() == "(push depth)", "Act starts with an example");
            entry.setText("(play \"lead a\" 6)");
            submit();
            auto &made = p.actions.at(p.c[cell].action);
            check(made.op == "play" && made.args[0].reference == 8 && made.args[1].value.n == 6, "A typed action");
            size_t count = p.actions.size();
            cell = p.at(21, 20);
            command("Act");
            entry.setText("play \"Lead A\" 6");
            submit();
            check(p.c[cell].action == p.c[cell - 1].action && p.actions.size() == count, "The same words share one action");
            command("Act");
            check(entry.getText() == "(play \"Lead A\" 6)", "An action reads back as text");
            choice.setSelectedId(11, ui::sendNotificationSync);
            check(entry.getText() == "(cue 16)", "Presets are text");
            entry.setText("(cue sixteen)");
            auto before = doc;
            bool refused = false;
            try {
                submit();
            } catch (exception &) {
                refused = true;
            }
            check(refused && doc == before, "A mistyped action changes nothing");
            Id part = 1;
            Graph g(p.ins.at(part).expr);
            int leaf = -1;
            for (int i = 0; i < int(g.nodes.size()) && leaf < 0; i++) {
                auto key = patch::address(g, i);
                if (patch::tunable(g, i) && g.nodes[i].value > 0 && ranges::none_of(p.ins.at(part).lanes, [&](auto &c) { return c.key() == key; }))
                    leaf = i;
            }
            check(leaf >= 0, "A number with no lane");
            size_t lanes = p.ins.at(part).lanes.size();
            J j = doc;
            for (auto &z : j["instruments"])
                if (z.at("id") == part)
                    z["expr"] = nest::replace(g, leaf, "(dial shimmer " + g.nodes[leaf].text + " 0 9)");
            change(j);
            syncShown();
            auto &now = p.ins.at(part).lanes;
            check(now.size() == lanes + 1 && now.back().name == "shimmer" && now.back().low == 0 && now.back().high == 9 && now.back().slot, "A dial reaches the grid");
            rangeLane({part, int(lanes)}, 1, 5);
            check(p.ins.at(part).expr.find("(dial shimmer ") != string::npos && p.ins.at(part).expr.find(" 1 5)") != string::npos && p.ins.at(part).lanes.back().high == 5,
                  "A range set on the grid is written in the sound");
        }
        // A few buttons show. The rest appear with the tool they belong to, or sit under More.
        {
            songDemo();
            auto shown = [&](const char *name) { return buttons[name]->isVisible(); };
            check(shown("Look") && shown("Note") && shown("Pen") && shown("Glyph") && shown("Select") && !shown("Rect") && !shown("Act") && !shown("Move"), "Tools closed");
            check(buttons["Pen"]->getButtonText() == "Paint" && buttons["Glyph"]->getButtonText() == "Place", "Plain names");
            check(shown("Play") && shown("Panel") && !shown("Step") && !shown("PANIC"), "Top bar");
            command("Pen");
            check(mode == "Pen" && shown("Rect") && shown("Erase") && !shown("Act") && buttons["Pen"]->getButtonText() == "Pen", "Paint opens");
            command("Fill");
            check(mode == "Fill" && shown("Pen") && shown("Fill"), "A tool inside keeps its group open");
            command("Act");
            check(shown("Glyph") && shown("Fish") && !shown("Rect"), "Place opens and Paint closes");
            command("Select");
            check(shown("Move") && shown("Flip") && !shown("Act"), "Select opens");
            for (int i = 0; i < int(tools.size()); i++)
                for (int k = 0; k < i; k++)
                    check(!buttons[tools[i]]->isVisible() || !buttons[tools[k]]->isVisible() || !buttons[tools[i]]->getBounds().intersects(buttons[tools[k]]->getBounds()), "Tools do not overlap");
            snap("Tools.png");
            command("Nest");
            command("Canvas");
            check(mode == "Select" && shown("Move"), "The group is remembered across views");
            command("Look");
            check(!shown("Move"), "Look closes them");
        }
        // Everything sits on one module, and a piece smaller than the canvas sits in its middle.
        {
            songDemo();
            for (auto name : shownTop)
                check((buttons[name]->getWidth() + gap) % pitch == 0 && buttons[name]->getWidth() == 2 * pitch - gap, "Top buttons are two columns");
            for (auto name : {"Undo", "Redo", "Play", "Stop", "Mute", "Canvas", "Nest", "Trace", "Grid", "Look"})
                check((buttons[name]->getX() - gap) % pitch == 0, "Left columns");
            check(buttons["Panel"]->getRight() == side.getRight() && nextPart.getRight() == side.getRight() && priorPart.getX() == side.getX() && (side.getWidth() + gap) % pitch == 0,
                  "Right columns meet the panel");
            check(abs((buttons["Play"]->getX() + buttons["Mute"]->getRight()) / 2 - getWidth() / 2) <= pitch / 2, "The transport is in the middle");
            auto whole = box(0).getUnion(box(p.w * p.h - 1));
            check(abs(whole.getCentreX() - canvas.getCentreX()) <= 1 && abs(whole.getCentreY() - canvas.getCentreY()) <= 1, "The piece is centred");
            for (int i : {0, p.w * p.h - 1, p.at(20, 20)})
                check(index(box(i).getCentre()) == i, "Clicks land on the centred squares");
        }
        // The lower part of the Look panel lists every part, shows what it is doing, and goes to it on a click.
        {
            songDemo();
            auto image = createComponentSnapshot(getLocalBounds());
            check(partRows.size() >= 8 && partRows.front().first.getY() > contentNeed && partRows.back().first.getBottom() < side.getBottom(), "Part list");
            for (auto &f : fieldsShown)
                check(f.r.getBottom() <= partListTop(), "The square's values stay above the list");
            auto row = partRows[6];
            partListDown(row.first.getCentre());
            check(currentPart() == row.second && mode == "Look", "A click goes to the part");
            {
                lock_guard guard(t.lock);
                t.init(p);
                vector<Stereo> b(48000 * 14);
                t.engine->render(b);
            }
            timerCallback();
            check(!playing.empty(), "Something is playing");
            snap("Parts.png");
            command("Stop");
            command("Note");
            createComponentSnapshot(getLocalBounds());
            check(partRows.empty(), "Only in Look");
            command("Look");
        }
        // A sound is edited where it sits on the grid: rewrite, change, wrap and remove a piece without leaving the canvas.
        {
            songDemo();
            Id part = 5;
            auto &row = *strandOf(part);
            int at = -1, which = 0;
            for (int i : row.cells) {
                auto all = operatorsAt(i);
                for (int k = 0; k < int(all.size()) && at < 0; k++)
                    if (all[k] > 0 && !shown.at(part).graph.nodes[all[k]].op.empty())
                        at = i, which = k;
            }
            check(at >= 0, "A sound on the grid");
            auto original = p.ins.at(part).expr;
            size_t lanes = p.ins.at(part).lanes.size();
            auto find = [&](const string &op) {
                Graph g(p.ins.at(part).expr);
                for (int i = 1; i < int(g.nodes.size()); i++)
                    if (g.nodes[i].op == op && through(g, i) >= 0)
                        return i;
                return -1;
            };
            int mul = find("mul");
            check(mul > 0, "A piece to edit");
            wrapOperator(part, mul, *nest::form("fold"));
            check(mode == "Look" && p.ins.at(part).expr != original && find("fold") > 0 && p.ins.at(part).lanes.size() == lanes, "Wrap on the grid");
            Engine e(p);
            vector<Stereo> b(48000);
            e.render(b);
            check(!e.failed, "The wrapped sound plays");
            changeOperator(part, find("fold"), *nest::form("clip"));
            check(find("clip") > 0 && find("fold") < 0, "Change on the grid keeps the inputs");
            removeOperator(part, find("clip"));
            check(p.ins.at(part).expr == original && undo.size() == 3, "Remove puts back what fed it");
            cell = at;
            onSound = true;
            chosen = which;
            refresh();
            auto [who, node] = pickedOperator();
            check(who == part && entry.getText().startsWith("(") && entry.getText().toStdString() == Graph(original).print(node), "The piece shows as text in the panel");
            auto text = entry.getText().toStdString();
            entry.setText("(fold " + text + " 0.9)");
            submit();
            check(find("fold") > 0 && p.ins.at(part).lanes.size() == lanes && mode == "Look", "Rewrite on the grid");
            command("Undo");
            check(p.ins.at(part).expr == original, "Undo a rewrite");
            cell = at;
            onSound = true;
            chosen = which;
            refresh();
            entry.setText("(nonsense 1)");
            auto before = doc;
            bool refused = false;
            try {
                submit();
            } catch (exception &) {
                refused = true;
            }
            check(refused && doc == before, "A mistyped piece changes nothing");
            onSound = false;
            refresh();
            check(entry.getText().containsOnly("0123456789 "), "Away from a sound the box goes to a square");
        }
        // Every square has a visible edge, whatever is painted on it.
        for (bool acid : {false, true}) {
            acid ? acidDemo() : songDemo();
            auto image = createComponentSnapshot(getLocalBounds());
            int seen = 0, all = 0;
            for (int y = 0; y < p.h; y++)
                for (int x = 1; x < p.w; x++) {
                    auto r = box(y * p.w + x);
                    int up = r.getY() + sz / 4, side = r.getX() + sz / 4;
                    all += 1 + (y > 0);
                    seen += abs(image.getPixelAt(r.getX(), up).getPerceivedBrightness() - image.getPixelAt(r.getX() + 2, up).getPerceivedBrightness()) > .1f;
                    seen += y > 0 && abs(image.getPixelAt(side, r.getY()).getPerceivedBrightness() - image.getPixelAt(side, r.getY() + 2).getPerceivedBrightness()) > .1f;
                }
            cout << "grid lines seen " << seen << " of " << all << endl;
            check(seen > all * 85 / 100, "Grid lines show over coloured squares");
        }
        // Every step opens, plays, and adds to the one before.
        for (int n = 0; n < int(lessons().size()); n++) {
            learn(n);
            string name = lessons()[n].name;
            check(mode == "Look" && p.ins.size() == size_t(vector{1, 1, 1, 1, 1, 2, 5, 8}[n]), name + " opens");
            check(ui::GlyphArrangement::getStringWidthInt(ui::FontOptions(13.f), S::fromUTF8(notice.c_str())) < getWidth() / 2 - 16, name + ": its tip fits");
            Engine e(p);
            vector<Stereo> b(48000 * 12);
            e.render(b);
            float peak = 0;
            for (auto &x : b)
                peak = max({peak, abs(x.l), abs(x.r)});
            check(!e.failed && !e.clipped && peak > .02f && peak < .5f, name + " plays");
            snap(("Learn" + to_string(n + 1) + ".png").c_str());
        }
        // The menu bar: every item has its own number, every shortcut its own item, and every example opens.
        {
            songDemo();
            command("Select");
            first = p.at(1, 1), last = p.at(3, 3);
            set<int> ids;
            vector<int> pieces;
            function<void(const ui::PopupMenu &, const string &)> walk = [&](const ui::PopupMenu &m, const string &where) {
                ui::PopupMenu::MenuItemIterator it(m);
                while (it.next()) {
                    auto &i = it.getItem();
                    if (i.isSeparator)
                        continue;
                    check(i.text.isNotEmpty(), "Menu text in " + where);
                    if (i.subMenu) {
                        walk(*i.subMenu, where);
                        continue;
                    }
                    check(ids.insert(i.itemID).second, "One place for " + i.text.toStdString());
                    if (where == "Examples")
                        pieces.push_back(i.itemID);
                }
            };
            walk(appleMenu(), "Shoal");
            int k = 0;
            for (auto &name : getMenuBarNames()) {
                auto m = getMenuForIndex(k++, name);
                check(m.getNumItems() > 0, name.toStdString() + " menu");
                walk(m, name.toStdString());
            }
            set<pair<int, int>> used;
            for (auto &key : menuKeys()) {
                check(ids.count(key.id) && used.insert({key.key, key.mods}).second, "A shortcut for each");
                check(menuKey(K(key.key, ui::ModifierKeys(key.mods), 0)) == key.id, "Shortcut reaches its item");
                check(!menuCommands.getKeyMappings()->getKeyPressesAssignedToCommand(key.id).isEmpty(), "Shortcut shows in the menu");
            }
            check(pieces.size() == 28, "Examples in the menu");
            for (int id : pieces) {
                openDoc(blank());
                auto empty = doc;
                run(id);
                check(doc != empty && doc == saved, "Example " + to_string(id));
            }
            songDemo();
            auto press = [&](int key, int mods) { return keyPressed(K(key, ui::ModifierKeys(mods), 0), this); };
            check(press('2', cmd) && mode == "Nest" && press('1', cmd) && view(mode) == "Canvas", "View shortcuts");
            Id was = currentPart();
            check(press('}', cmd | shift) && currentPart() != was && press('{', cmd | shift) && currentPart() == was, "Part shortcuts");
            bool side = panel;
            check(press('S', cmd | alt) && panel != side && press('S', cmd | alt) && panel == side, "Panel shortcut");
            int size = sz;
            check(press('=', cmd) && sz > size && press('-', cmd) && sz == size, "Zoom shortcuts");
            for (auto &t : toolMenu())
                if (t.name) {
                    run(kTool + int(&t - toolMenu().data()));
                    check(mode == t.name, "Tool from the menu");
                }
            // Copy, clear and paste squares.
            openDoc(blank());
            grabKeyboardFocus();
            auto grid = p;
            grid.c[p.at(2, 2)].p = 5, grid.c[p.at(3, 2)].p = 6;
            J j = doc;
            putCells(j, grid);
            change(j);
            auto painted = doc;
            first = p.at(2, 2), last = p.at(3, 3);
            copyArea();
            cell = p.at(6, 5);
            pasteArea();
            check(p.c[p.at(6, 5)].p == 5 && p.c[p.at(7, 5)].p == 6 && p.c[p.at(2, 2)].p == 5, "Copy and paste squares");
            bool refused = false;
            try {
                pasteArea();
            } catch (exception &) {
                refused = true;
            }
            check(refused, "Paste never covers anything");
            clearArea();
            check(doc == painted, "Delete squares");
            command("Undo"), command("Undo");
            check(doc == painted, "Undo a paste");
            Settings window(*this);
            check(window.size.getSelectedId() >= 17 && window.reserve.getSelectedId() >= 20, "Settings show what is set");
            if (ui::JUCEApplication::getCommandLineParameters().contains("--snapshot")) {
                ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile("Settings.png"));
                out.setPosition(0), out.truncate();
                check(ui::PNGImageFormat().writeImageToStream(window.createComponentSnapshot(window.getLocalBounds()), out));
            }
        }
        // The File menu's numbers reach what they name, and not the recent files.
        openDoc(blank()); // Nothing unsaved, so nothing to ask.
        fileChoice(951);
        check(notice.starts_with("2 of 8") && p.ins.size() == 1, "Learn from the menu");
        {
            openDoc(blank());
            first = p.at(1, 1), last = p.at(10, 8);
            size_t before = p.ins.size();
            command("Select");
            first = p.at(1, 1), last = p.at(10, 8);
            fileChoice(600);
            check(p.ins.size() == before + 1, "New part from the menu: " + notice);
        }
        // A sound file comes in, gets a name, plays in a part, and goes with Undo.
        {
            choppedDemo();
            check(p.sounds.count("break") && p.sounds.at("break").data->size() == 64000 && mode == "Look", "Chopped opens");
            check(p.ins.at(1).lanes.size() == 2 && doc == canonical(doc), "Chopped is stored as the app would save it");
            for (auto &f : nest::forms)
                check(ranges::any_of(pieceGroups, [&](string g) { return f.group == g; }), "Choose operator shows " + f.op);
            check(wordsFor("sample") == vector<string>{"break"} && wordsFor("grains") == wordsFor("sample") && wordsFor("meter").size() == 5,
                  "Names offered for a recording");
            check(nest::applyForm(Graph(p.ins.at(1).expr), 1, *nest::form("grains"), false, firstSound()).find(" break ") != string::npos,
                  "A new piece plays a recording that is there");
            Engine e(p);
            vector<Stereo> b(48000 * 6);
            e.render(b);
            float peak = 0;
            for (auto &x : b)
                peak = max({peak, abs(x.l), abs(x.r)});
            check(!e.failed && !e.clipped && peak > .05f && peak < .5f, "Chopped plays");
            snap("Chopped.png");
            auto dir = filesystem::temp_directory_path() / "shoal-import-test";
            filesystem::create_directories(dir);
            auto path = dir / "My Kick 1.wav";
            {
                Wav w;
                vector<Stereo> tone(4800);
                for (int i = 0; i < 4800; i++)
                    tone[i].l = tone[i].r = .5f * sin(i * .05f);
                w.open(path.string(), tone.size(), 48000);
                w.write(tone);
            }
            auto before = doc;
            check(importSound(path) == "my-kick-1" && p.sounds.at("my-kick-1").data->size() == 4800 && p.sounds.at("my-kick-1").rate == 48000, "Import a sound: " + notice);
            check(abs((*p.sounds.at("my-kick-1").data)[100] - .5f * sin(100 * .05f)) < 1e-4f, "Imported sound matches");
            check(importSound(path) == "my-kick-12" && p.sounds.size() == 3, "A second import gets its own name");
            command("Undo"), command("Undo");
            check(doc == before && p.sounds.size() == 1, "Undo an import");
            filesystem::remove_all(dir);
            bool refused = false;
            try {
                importSound(dir / "missing.wav");
            } catch (...) {
                refused = true;
            }
            check(refused, "A missing sound file is refused");
            songDemo();
        }
        // The acid piece opens, shows its parts and plays.
        {
            acidDemo();
            check(p.w == 44 && p.h == 24 && p.ins.size() == 8 && p.ins.at(1).name == "Break A" && mode == "Look", "Acid Breaks opens");
            Engine e(p);
            vector<Stereo> b(48000 * 20);
            e.render(b);
            float peak = 0;
            for (auto &x : b)
                peak = max({peak, abs(x.l), abs(x.r)});
            check(!e.failed && !e.clipped && peak > .02f && peak < .5f, "Acid Breaks plays");
            snap("Acid.png");
            songDemo();
        }
        // The reef opens, plays, and holds every one of the pieces in everyday units.
        {
            reefDemo();
            check(p.w == 44 && p.h == 22 && p.ins.size() == 9 && p.ins.at(3).name == "Blast" && p.ins.at(4).name == "Break" && p.ins.at(2).name == "Bass" && mode == "Look", "Lantern Reef opens");
            set<string> used;
            for (auto &[id, ins] : p.ins)
                for (auto &n : Graph(ins.expr).nodes)
                    used.insert(n.op);
            for (string op : {"sawtooth", "tri", "fm", "note", "adsr", "low", "high", "band", "drive", "chorus", "reverb", "pan"})
                check(used.count(op), "Lantern Reef uses " + op);
            Engine e(p);
            vector<Stereo> b(48000 * 20);
            e.render(b);
            float peak = 0;
            for (auto &x : b)
                peak = max({peak, abs(x.l), abs(x.r)});
            check(!e.failed && !e.clipped && peak > .02f && peak < .5f, "Lantern Reef plays");
            snap("Reef.png");
            songDemo();
        }
        // Drowned Radio opens, plays, and holds the drums, movement, grains and mixing pieces.
        {
            radioDemo();
            check(p.w == 42 && p.h == 24 && p.ins.size() == 8 && p.ins.at(2).name == "Kick" && p.sounds.count("song") && mode == "Look", "Drowned Radio opens");
            check(doc == canonical(doc), "Drowned Radio is stored as the app would save it");
            for (auto &[id, f] : p.starts)
                check(id > 200 || (notes::read(p, id) && notes::read(p, id)->loop()), "Drowned Radio is drawn as loops");
            set<string> used;
            for (auto &[id, ins] : p.ins)
                for (auto &n : Graph(ins.expr).nodes)
                    used.insert(n.op);
            for (string op : {"kick", "snare", "hat", "fall", "drift", "beats", "morph", "grains", "squash", "duck", "tone", "shift", "sample", "send"})
                check(used.count(op), "Drowned Radio uses " + op);
            Engine e(p);
            vector<Stereo> b(48000 * 20);
            e.render(b);
            float peak = 0;
            for (auto &x : b)
                peak = max({peak, abs(x.l), abs(x.r)});
            check(!e.failed && !e.clipped && peak > .02f && peak < .5f, "Drowned Radio plays");
            snap("Radio.png");
            songDemo();
        }
        // Loops inside loops: one square, two parts, and either can be edited there.
        {
            songDemo();
            int i = fields.at(1).front();
            check(owned.at[i] == vector<Id>{1, 5} && fieldPart(i) == 1 && fields.at(5).size() > fields.at(1).size(), "A loop inside a loop");
            cell = i;
            layer = 1;
            check(fieldPart(i) == 5 && spotAt(i).part == 5, "The outer loop on a shared square");
            layer = 0;
            for (auto &[id, a] : p.actions)
                check(a.op != "play", "Nothing placed inside");
            openDoc(blank());
            first = p.at(2, 2), last = p.at(21, 15);
            newPart(-1);
            first = p.at(6, 5), last = p.at(13, 10);
            newPart(-1);
            check(p.ins.size() == 2 && owned.at[p.at(8, 7)] == vector<Id>{2, 1}, "A new part inside another");
            first = last = -1;
        }
        // A whole part in one step, on an empty grid and beside another.
        {
            openDoc(blank());
            first = p.at(2, 2);
            last = p.at(15, 10);
            newPart(-1);
            check(p.ins.size() == 1 && fields.count(1) && strands.size() == 1 && strands[0].loop && p.starts.size() == 3 && p.travel.n,
                  "New part");
            check(notes::laneAt(p, p.ins.at(1).anchor) && spotAt(fields.at(1)[5]).part == 1, "It can be edited");
            first = p.at(18, 2);
            last = p.at(28, 12);
            newPart(1);
            check(p.ins.size() == 2 && fields.count(2) && p.starts.size() == 4 && p.ins.at(2).name == "Pluck 2", "A part like another");
            auto made = doc;
            first = p.at(10, 8);
            last = p.at(20, 16);
            bool refused = false;
            try {
                newPart(-1);
            } catch (exception &) {
                refused = true;
            }
            check(refused && doc == made, "No room, no part");
            Engine e(p);
            vector<Stereo> b(48000 * 6);
            e.render(b);
            check(!e.failed && ranges::any_of(b, [](auto &x) { return abs(x.l) > 1e-4f; }), "The new parts play");
            first = last = -1;
            fit();
            snap("NewPart.png");
            auto out = (filesystem::temp_directory_path() / "shoal-export-test.wav").string();
            exportAudio(out, 1);
            while (!exporting.done)
                this_thread::sleep_for(chrono::milliseconds(5));
            exportTick();
            check(!exporting.active && exporting.error.empty() && filesystem::file_size(out) == 44 + 48000 * 8, "Export audio");
            filesystem::remove(out);
        }
        rowsDemo();
        auto rows = doc;
        bendParts();
        check(strands.size() == 12 && strands[0].loop, "Bend");
        snap("Bent.png");
        command("Undo");
        check(doc == rows, "Straighten");
        songDemo();
    }
    template <class F> void packSmoke(F snap) {
        rowsDemo();
        auto start = doc;
        check(p.w <= 65 && p.h <= 24 && strands.size() == 12, "Packed song");
        snap("Packed.png");
        auto event = [&](ui::Point<int> at, ui::Point<int> from) {
            auto now = ui::Time::getCurrentTime();
            return ui::MouseEvent(ui::Desktop::getInstance().getMainMouseSource(), at.toFloat(),
                                  ui::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, this, this, now,
                                  from.toFloat(), now, 1, at != from);
        };
        auto pull = [&](ui::Point<int> from, ui::Point<int> to) {
            mouseDown(event(from, from));
            timerCallback();
            if (from != to)
                mouseDrag(event(to, from));
            timerCallback();
            mouseUp(event(to, from));
        };
        for (int size : {16, 48}) {
            sz = size;
            // The same square: its lane, its operator, its note.
            Id part = 8;
            cell = p.ins.at(part).anchor + 2;
            reveal();
            int i = cell, row = i / p.w;
            auto r = box(i);
            ui::Point<int> upper(r.getCentreX(), r.getY() + 3), lower(r.getCentreX(), r.getBottom() - 2);
            pull(upper, upper);
            check(doc == start && !onSound && spotAt(cell).part == part, "A click changes nothing");
            focus[part] = 1;
            auto c = control({part, 1});
            pull(upper, upper.translated(3 * sz, -200));
            for (int k = 0; k <= 3; k++)
                check(patch::height(p, c, i % p.w + k) == c.h, "Draw a stacked lane");
            check(p.c[i].v[0] == decode(start).c[i].v[0] && undo.size() == 1, "Only that layer");
            command("Undo");
            pull(lower, lower);
            check(doc == start && onSound && operatorAt(cell).second, "Pick an operator");
            // The panel lists its numbers. Find one and drag it.
            Field f;
            for (int k = 0; k < p.w - 2 && f.node < 0; k++) {
                cell = row * p.w + 1 + k;
                createComponentSnapshot(getLocalBounds());
                for (auto &v : fieldsShown)
                    if (v.node >= 0 && shown.at(part).graph.nodes[v.node].text == "64")
                        f = v;
            }
            check(f.node >= 0, "Numbers in the panel");
            if (size == 48)
                snap("PackedClose.png");
            pull(f.r.getCentre(), f.r.getCentre().translated(0, -20));
            check(Graph(p.ins.at(part).expr).nodes.at(f.node).value > 64 && undo.size() == 1, "Drag a panel number");
            command("Undo");
            check(doc == start, "Undo a panel number");
            // Notes: pitch follows a vertical drag, length its right edge. Lanes stay behind.
            command("Note");
            cell = p.ins.at(part).anchor;
            reveal();
            auto lane = *notes::laneAt(p, cell);
            auto n = lane.notes[0];
            auto b = noteBox(lane, n);
            check(lane.packed && b.getHeight() == sz, "Packed note");
            auto mid = ui::Point<int>(b.getX() + b.getWidth() / 2, b.getCentreY());
            pull(mid, mid.translated(0, 2 * max(6, sz / 3)));
            check(notes::laneAt(p, cell)->notes[0].h == n.h - 2, "Drag pitch in a square");
            for (int k = 0; k < p.w; k++)
                check(p.c[row * p.w + k].v[1] == decode(start).c[row * p.w + k].v[1], "Lanes stay");
            command("Undo");
            pull({b.getRight() - 1, b.getCentreY()}, {b.getRight() - 1 - 2 * sz, b.getCentreY()});
            check(notes::laneAt(p, p.ins.at(part).anchor)->notes[0].len == n.len - 2, "Drag length in a square");
            command("Undo");
            command("Look");
            check(doc == start, "Packed undo");
            undo.clear();
            redo.clear();
        }
        // A new lane needs no space, and drawing it reaches a playing sound.
        int leaf = -1;
        for (int i = 0; i < int(shown.at(5).graph.nodes.size()); i++)
            if (shown.at(5).tunable[i] && !p.ins.at(5).lanes.empty() &&
                patch::leaf(shown.at(5).graph, p.ins.at(5).lanes[0]) != i)
                leaf = i;
        command("Play");
        giveLane(5, leaf);
        check(t.running && p.h == decode(start).h && p.ins.at(5).lanes.back().slot == 2, "Lane while playing");
        command("Stop");
        command("Undo");
        // The spread-out song packs into the same one.
        bandsDemo();
        packParts();
        check(p.w == decode(start).w && p.h == decode(start).h && p.c == decode(start).c, "Pack");
        command("Undo");
        check(p.w == 147, "Unpack");
        rowsDemo();
    }
    template <class F> void soundSmoke(F snap) {
        bandsDemo();
        check(shown.size() == 12, "Sounds on the grid");
        snap("Band.png");
        fit();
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
            check(!e.failed && e.numbers().size() >= 3, "Fish play the lanes");
        }
        // Draw across a lane while it plays, with one undo for the stroke.
        {
            auto spot = notes::Spot{5, 0};
            framePart(5);
            auto c = control(spot);
            auto at = [&](int x, int h) { return box((c.y - h + 1) * p.w + x).getCentre(); };
            cell = c.y * p.w + 10;
            size_t depth = undo.size();
            mouseDown(event(at(10, 4), at(10, 4)));
            timerCallback();
            mouseDrag(event(at(14, 2), at(10, 4)));
            timerCallback();
            mouseDrag(event(at(16, 1).translated(0, 3 * sz), at(10, 4)));
            mouseUp(event(at(16, 1), at(10, 4)));
            check(patch::height(p, c, 10) == 4 && patch::height(p, c, 12) == 2 && patch::height(p, c, 14) == 2 &&
                      !patch::height(p, c, 15) && !patch::height(p, c, 16) && undo.size() == depth + 1,
                  "Draw a lane");
            check(notes::laneAt(p, p.ins.at(5).anchor)->notes.size() == notes::laneAt(decode(start), decode(start).ins.at(5).anchor)->notes.size(), "Notes untouched");
            snap("BandLane.png");
            command("Undo");
            check(doc == start, "Undo a lane stroke");
            cell = c.y * p.w + 10;
            int was = patch::height(p, c, 10);
            check(keyPressed(K(was > 1 ? ',' : '.'), this) && patch::height(p, c, 10) == was + (was > 1 ? -1 : 1), "Lane keys");
            command("Undo");
            int leaf = patch::leaf(shown.at(5).graph, c);
            int number = -1;
            for (auto &t : shown.at(5).placed.plan.tokens)
                if (t.node == leaf)
                    number = shown.at(5).placed.cell + t.y * p.w + t.x;
            check(linkedLane(number).part == 5 && partAt(cell) == 5, "Number and lane are tied");
            takeLane(spot);
            check(p.ins.at(5).lanes.empty() && !patch::height(p, c, 10), "Remove a lane");
            giveLane(5, leaf);
            check(p.ins.at(5).lanes.size() == 1 && p.h == decode(start).h && control(spot).slot == 1, "Lane stacks in the notes");
            rangeLane(spot, 10, 90);
            check(control(spot).low == 10 && control(spot).high == 90, "Lane range");
            int tall = p.h;
            auto &s = shown.at(5);
            for (auto &t : s.placed.plan.tokens)
                if (t.kind == 'v' && s.tunable[t.node] && t.node != leaf) {
                    giveLane(5, t.node);
                    break;
                }
            check(p.ins.at(5).lanes.size() == 2 && p.h == tall && p.ins.at(5).lanes[1].slot == 2,
                  "Lanes share squares");
            while (doc != start)
                command("Undo");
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
        bandsDemo();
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
        check(side.getWidth() == width + 144 && (side.getWidth() + gap) % pitch == 0 && entry.getWidth() == inner(), "Side divider moves by whole columns");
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
        check(side.getWidth() == 284, "Narrowest side is six columns");
        sideDivider.mouseDoubleClick(ui::MouseEvent(
            ui::Desktop::getInstance().getMainMouseSource(), {}, {}, 0, 0, 0, 0, 0, &sideDivider,
            &sideDivider, ui::Time(), {}, ui::Time(), 2, false));
        check(side.getWidth() == 284 && !wantSide, "Double-click resets");
        check(sideDivider.keyPressed(K(K::leftKey)) && side.getWidth() == 332, "Divider keys");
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
            auto drawn = createComponentSnapshot(getLocalBounds()); // Later checks rely on what drawing works out.
            if (!ui::JUCEApplication::getCommandLineParameters().contains("--snapshot"))
                return;
            ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile(name));
            out.setPosition(0);
            out.truncate();
            check(ui::PNGImageFormat().writeImageToStream(drawn, out));
        };
        bandsDemo();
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
        stage(nest::replace(candidate, 2, nest::applyForm(candidate, 2, *f, true, firstSound())), 2);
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
        bandsDemo();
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
        loopSmoke(
            [&](const string &name) {
                timerCallback();
                auto drawn = createComponentSnapshot(getLocalBounds());
                if (!ui::JUCEApplication::getCommandLineParameters().contains("--snapshot"))
                    return;
                ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile(S(name)));
                out.setPosition(0);
                out.truncate();
                check(ui::PNGImageFormat().writeImageToStream(drawn, out));
            });
        packSmoke(
            [&](const char *name) {
                timerCallback();
                auto drawn = createComponentSnapshot(getLocalBounds());
                if (!ui::JUCEApplication::getCommandLineParameters().contains("--snapshot"))
                    return;
                ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile(name));
                out.setPosition(0);
                out.truncate();
                check(ui::PNGImageFormat().writeImageToStream(drawn, out));
            });
        soundSmoke(
            [&](const char *name) {
                timerCallback();
                auto drawn = createComponentSnapshot(getLocalBounds());
                if (!ui::JUCEApplication::getCommandLineParameters().contains("--snapshot"))
                    return;
                ui::FileOutputStream out(ui::File::getCurrentWorkingDirectory().getChildFile(name));
                out.setPosition(0);
                out.truncate();
                check(ui::PNGImageFormat().writeImageToStream(drawn, out));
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
        wakeLeft.clear();
        if (liveValues.size() == p.c.size())
            for (int i = 0; i < int(p.c.size()); i++)
                if (liveValues[i] != p.c[i].v)
                    wakeLeft[i] = liveValues[i];
        liveValues.clear();
        playing.clear();
        queued.clear();
        t.reset();
        moving.clear();
        paints.clear();
        events.clear();
        detail.clear();
        live.clear();
        historyIndex = 0;
    }
    void openDoc(J j, filesystem::path path = {}) {
        decode(j);
        if (j.dump().find("(dial") != string::npos)
            notes::growDials(j);
        auto next = decode(j);
        drag = false;
        held.reset();
        preview.clear();
        resetView();
        wakeLeft.clear();
        doc = saved = j;
        file = path;
        remember(file.string());
        p = std::move(next);
        knob = {};
        laneStroke = {};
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
            file.empty() ? ui::File::getSpecialLocation(ui::File::userDocumentsDirectory).getChildFile(writing ? "Untitled.png" : "")
                         : ui::File(file.string()),
            "*.png;*.shoal");
        using F = ui::FileBrowserComponent;
        chooser->launchAsync(
            (writing ? F::saveMode | F::warnAboutOverwriting : F::openMode) | F::canSelectFiles,
            [this, writing](auto &fc) {
                safe([&] {
                    auto f = fc.getResult();
                    if (f == ui::File{})
                        return;
                    if (writing) {
                        // An image unless the name says otherwise.
                        auto to = f.hasFileExtension("shoal;png") ? f : f.getSiblingFile(f.getFileName() + ".png");
                        check(to == f || !to.exists(), "A file named " + to.getFileName().toStdString() + " is already there. Choose another name.");
                        auto path = to.getFullPathName().toStdString();
                        writeProject(path);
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
        selected = 201;
        cell = p.ins.at(5).anchor;
        command("Look");
        fit();
        refresh();
        notice = "Spring Tide    /    A loop owns what it encloses. Fish play it by swimming inside. The drums sit inside other loops.";
    }
    void acidDemo() {
        openDoc(J::parse(BinaryData::AcidBreaks_shoal));
        trails = true;
        selected = 201;
        cell = p.ins.at(4).anchor;
        command("Look");
        fit();
        refresh();
        notice = "Acid Breaks    /    Two acid lines with chopped breaks inside them. In a break, a note's height chooses the drum.";
    }
    void radioDemo() {
        openDoc(J::parse(BinaryData::DrownedRadio_shoal));
        trails = true;
        selected = 201;
        cell = p.ins.at(8).anchor;
        command("Look");
        fit();
        refresh();
        notice = "Drowned Radio    /    A sung recording, frozen, stretched and chopped over a slow dub beat. Everything makes way for the kick.";
    }
    void reefDemo() {
        openDoc(J::parse(BinaryData::LanternReef_shoal));
        trails = true;
        selected = 201;
        cell = p.ins.at(2).anchor;
        command("Look");
        fit();
        refresh();
        notice = "Lantern Reef    /    A calm reef over blast beats and chopped breaks at double speed. Choose a part, then Nest, to see how it is built.";
    }
    // Eight pieces, each adding one idea to the one before. The last is a whole song.
    struct Lesson {
        const char *name, *resource, *tip;
    };
    static const vector<Lesson> &lessons() {
        static const vector<Lesson> all{
            {"One note", "Learn1OneNote_shoal", "The arrow is a fish. It swims round and plays the coloured squares. Press Space."},
            {"A melody", "Learn2Melody_shoal", "A note's height is its pitch. Choose Note and drag one up or down."},
            {"A lane", "Learn3Lane_shoal", "The filter changes round the loop. Drag across the squares in Look to redraw it."},
            {"Inside the loop", "Learn4Inside_shoal", "Squares inside a loop are its sound. The loose fish starts it and sets level and echo by where it swims."},
            {"A beat", "Learn5Beat_shoal", "Here a note's height chooses the drum. Choose Note and move some."},
            {"Loops in loops", "Learn6Nested_shoal", "The beat sits inside the bass. A fish inside both plays both."},
            {"Fish that arrange", "Learn7Wander_shoal", "Two loose fish decide which of five parts play. When they meet, the crash plays."},
            {"A full song: Acid Breaks", "AcidBreaks_shoal", "Two acid lines with chopped breaks inside, a pad and bleeps. Two loose fish arrange it."}};
        return all;
    }
    void learn(int n) {
        auto &lesson = lessons().at(n);
        int size = 0;
        auto data = BinaryData::getNamedResource(lesson.resource, size);
        check(data, "E_IO example");
        openDoc(J::parse(data, data + size));
        trails = true;
        auto loose = ranges::find_if(p.starts, [](auto &f) { return f.second.drift; });
        selected = loose == p.starts.end() ? p.starts.begin()->first : loose->first;
        cell = p.ins.begin()->second.anchor;
        command("Look");
        fit();
        refresh();
        notice = to_string(n + 1) + " of " + to_string(lessons().size()) + "   " + lesson.name + "    /    " + lesson.tip;
    }
    void rowsDemo() {
        openDoc(J::parse(BinaryData::SpringTideRows_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(5).anchor;
        command("Look");
        fit();
        refresh();
        notice = "Spring Tide, in rows    /    Each square holds a note, its lanes and a piece of the sound. Press Fit to go closer.";
    }
    void bandsDemo() {
        openDoc(J::parse(BinaryData::SpringTideBands_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Look");
        framePart(5);
        cell = p.ins.at(5).anchor;
        refresh();
        notice = "Spring Tide, spread out    /    Bass: notes, the lane that shapes them, and its sound. Draw in the lane. Fit shows the whole song.";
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
    void choppedDemo() {
        openDoc(J::parse(BinaryData::Chopped_shoal));
        trails = true;
        selected = 1;
        cell = p.ins.at(1).anchor;
        command("Look");
        fit();
        refresh();
        notice = "Chopped    /    A recorded break kept in the piece. A note's height chooses which beat plays. Choose Note and drag one.";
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
    // The menu bar. Every command has one number, one place and at most one shortcut, and the menus and the
    // keyboard both go through run(). On a Mac it is the bar at the top of the screen, elsewhere the Menu button.
    enum Command {
        kClose = 1001,
        kUndo = 1010, kRedo, kCut, kCopy, kPaste, kDelete, kAll, kDuplicate, kMove, kTurn, kFlip,
        kView = 1030, // and the three after it
        kBack = 1034, kForward, kZoomIn, kZoomOut, kPanel, kFull, kForget,
        kPlay = 1050, kStop, kMute, kStep, kEvent, kPanic,
        kPrior = 1060, kNext,
        kMinimise = 1070,
        kGuide = 1080, kLessons, kSite, kLanguage,
        kAbout = 1090, kSettings,
        kTool = 1100 // and one for each of toolMenu
    };
    static constexpr int cmd = ui::ModifierKeys::commandModifier, shift = ui::ModifierKeys::shiftModifier,
                         alt = ui::ModifierKeys::altModifier, ctrl = ui::ModifierKeys::ctrlModifier;
    struct Shortcut {
        int id, key, mods;
    };
    static const vector<Shortcut> &menuKeys() {
        static const vector<Shortcut> all{
            {1, 'N', cmd}, {2, 'O', cmd}, {kClose, 'W', cmd}, {3, 'S', cmd}, {4, 'S', cmd | shift}, {44, 'E', cmd},
            {kUndo, 'Z', cmd}, {kRedo, 'Z', cmd | shift}, {kCut, 'X', cmd}, {kCopy, 'C', cmd}, {kPaste, 'V', cmd},
            {kAll, 'A', cmd}, {kDuplicate, 'D', cmd},
            {kView, '1', cmd}, {kView + 1, '2', cmd}, {kView + 2, '3', cmd}, {kView + 3, '4', cmd},
            {kBack, '[', cmd}, {kForward, ']', cmd}, {kZoomIn, '+', cmd}, {kZoomOut, '-', cmd}, {11, '0', cmd},
            {kPanel, 'S', cmd | alt},
#if JUCE_MAC
            {kFull, 'F', cmd | ctrl}, {kMinimise, 'M', cmd},
#endif
            {kStop, '.', cmd}, {kPrior, '[', cmd | shift}, {kNext, ']', cmd | shift}, {13, 'K', cmd}, {kSettings, ',', cmd}};
        return all;
    }
    struct ToolItem {
        const char *name, *title; // A null name starts a new group.
    };
    static const vector<ToolItem> &toolMenu() {
        static const vector<ToolItem> all{{"Look", "Look"}, {"Note", "Edit Notes"}, {nullptr, nullptr}, {"Pen", "Paint"},
                                          {"Rect", "Paint Rectangle"}, {"Fill", "Fill"}, {"Erase", "Erase"}, {"Pick", "Pick Up Colour"},
                                          {nullptr, nullptr}, {"Glyph", "Place Glyph"}, {"Act", "Place Action"}, {"Fish", "Place Fish"},
                                          {nullptr, nullptr}, {"Select", "Select"}};
        return all;
    }
    ui::ApplicationCommandManager menuCommands; // Holds the shortcuts so the menus can show them.
    void setupMenus() {
        for (auto &k : menuKeys()) {
            ui::ApplicationCommandInfo info(k.id);
            info.setInfo("Shoal", "", "Shoal", 0);
            info.defaultKeypresses.add(K(k.key, ui::ModifierKeys(k.mods), 0));
            menuCommands.registerCommand(info);
        }
    }
    // The command a key press means, or 0.
    static int menuKey(const K &k) {
        int key = k.getKeyCode(), mods = k.getModifiers().getRawFlags() & (cmd | shift | alt | ctrl);
        if (key >= 'a' && key <= 'z')
            key -= 32;
        if (key == '{' || key == '}')
            key = key == '{' ? '[' : ']', mods |= shift;
        if (key == '=' || key == '+')
            key = '+', mods &= ~shift;
        for (auto &s : menuKeys())
            if (s.key == key && s.mods == mods)
                return s.id;
        return 0;
    }
    static ui::TextEditor *typingIn() {
        return dynamic_cast<ui::TextEditor *>(ui::Component::getCurrentlyFocusedComponent());
    }
    bool chosenArea() const { return first >= 0 && last >= 0 && first < int(p.c.size()) && last < int(p.c.size()); }
    void item(ui::PopupMenu &m, int id, const string &name, bool enabled = true, bool ticked = false) {
        ui::PopupMenu::Item i(S::fromUTF8(name.c_str()));
        i.itemID = id;
        i.isEnabled = enabled;
        i.isTicked = ticked;
        i.commandManager = &menuCommands;
        m.addItem(i);
    }
    ui::PopupMenu appleMenu() {
        ui::PopupMenu m;
        item(m, kAbout, "About Shoal");
        m.addSeparator();
        item(m, kSettings, "Settings…");
        return m;
    }
    ui::StringArray getMenuBarNames() override { return {"File", "Edit", "View", "Tools", "Part", "Play", "Examples", "Window", "Help"}; }
    ui::PopupMenu getMenuForIndex(int, const S &name) override {
        ui::PopupMenu m;
        bool parted = !p.ins.empty();
        if (name == "File") {
            item(m, 1, "New");
            item(m, 2, "Open…");
            ui::PopupMenu old;
            for (int n = 0; n < int(recent.size()); n++)
                item(old, 100 + n, ui::File(S::fromUTF8(recent[n].c_str())).getFileName().toStdString());
            old.addSeparator();
            item(old, kForget, "Clear Menu", !recent.empty());
            m.addSubMenu("Open Recent", old);
            m.addSeparator();
            item(m, kClose, "Close");
            item(m, 3, "Save", doc != saved || file.empty());
            item(m, 4, "Save As…");
            m.addSeparator();
            item(m, 45, "Import Sound…");
            item(m, 44, "Export Audio…");
            item(m, 12, "Export Recorded Run…");
        } else if (name == "Edit") {
            auto *box = typingIn();
            bool area = chosenArea(), marked = box && box->getHighlightedRegion().getLength() > 0;
            item(m, kUndo, "Undo", box || !undo.empty());
            item(m, kRedo, "Redo", box || !redo.empty());
            m.addSeparator();
            item(m, kCut, "Cut", box ? marked : area);
            item(m, kCopy, "Copy", box ? marked : area);
            item(m, kPaste, "Paste", box || clip.w);
            item(m, kDelete, "Delete", box ? marked : area);
            item(m, kAll, "Select All");
            m.addSeparator();
            item(m, kDuplicate, "Duplicate Selection to Cursor", area);
            item(m, kMove, "Move Selection to Cursor", area);
            item(m, kTurn, "Rotate Selection", area);
            item(m, kFlip, "Flip Selection", area);
            m.addSeparator();
            item(m, 13, "Command Palette…");
            item(m, 14, "Assign Shortcut…");
        } else if (name == "View") {
            const char *titles[] = {"Canvas", "Nest", "Trace", "Grid Setup"};
            for (int k = 0; k < int(views.size()); k++)
                item(m, kView + k, titles[k], true, view(mode) == views[k]);
            m.addSeparator();
            item(m, kBack, "Back", backButton.isEnabled());
            item(m, kForward, "Forward", forwardButton.isEnabled());
            m.addSeparator();
            item(m, kZoomIn, "Zoom In");
            item(m, kZoomOut, "Zoom Out");
            item(m, 11, "Zoom to Fit");
            m.addSeparator();
            item(m, 15, "Fish Trails", true, trails);
            item(m, 10, "Monochrome", true, mono);
            m.addSeparator();
            item(m, kPanel, panel ? "Hide Side Panel" : "Show Side Panel");
            item(m, 34, "Reset Panel Sizes");
            item(m, kFull, "Full Screen");
        } else if (name == "Tools") {
            int k = 0;
            for (auto &t : toolMenu()) {
                if (t.name)
                    item(m, kTool + k, t.title, true, mode == t.name);
                else
                    m.addSeparator();
                k++;
            }
        } else if (name == "Part") {
            ui::PopupMenu fresh;
            if (chosenArea()) {
                item(fresh, 600, "Plucked String");
                int n = 0;
                for (auto &[id, z] : p.ins)
                    item(fresh, 601 + n++, "Like " + z.name);
            } else
                item(fresh, 0, "Drag a rectangle with Select first", false);
            m.addSubMenu("New Part", fresh);
            m.addSeparator();
            item(m, kPrior, "Previous Part", parted);
            item(m, kNext, "Next Part", parted);
            m.addSeparator();
            item(m, 36, "Show Sounds on the Grid", parted);
            item(m, 37, "Hide Sounds on the Grid", !shown.empty());
            m.addSeparator();
            item(m, 39, "Pack Each Part into One Row", parted);
            item(m, 40, "Bend Rows into Loops", parted);
        } else if (name == "Play") {
            bool made;
            {
                lock_guard guard(t.lock);
                made = bool(t.engine);
            }
            item(m, kPlay, t.running ? "Pause" : "Play");
            item(m, kStop, "Stop", made);
            item(m, kMute, "Mute", true, t.ring.mute);
            m.addSeparator();
            item(m, kStep, "Step Once", !t.running);
            item(m, kEvent, "Run to Next Event", !t.running);
            item(m, 23, "Retry Selected Fish", made);
            m.addSeparator();
            item(m, 43, "Keep What the Fish Changed", !wakeLeft.empty() || !liveValues.empty());
            item(m, 9, "Keep the Grid as It Is Now", made);
            m.addSeparator();
            item(m, kPanic, "Silence Everything");
        } else if (name == "Examples") {
            ui::PopupMenu learning, sounds, first, language;
            for (int n = 0; n < int(lessons().size()); n++)
                item(learning, 950 + n, to_string(n + 1) + "  " + lessons()[n].name);
            m.addSubMenu("Learn, Step by Step", learning);
            m.addSeparator();
            item(m, 33, "Spring Tide");
            item(m, 46, "Acid Breaks");
            item(m, 47, "Lantern Reef");
            item(m, 49, "Drowned Radio");
            item(m, 35, "Crosswinds");
            m.addSeparator();
            item(sounds, 32, "Night Tide (Subtractive)");
            item(sounds, 31, "Glass Keys (FM)");
            item(sounds, 30, "Undertow");
            item(sounds, 29, "Tidal Glass");
            item(sounds, 48, "Chopped (Sound File)");
            m.addSubMenu("Sounds", sounds);
            item(first, 41, "Spring Tide, in Rows");
            item(first, 38, "Spring Tide, Spread Out");
            first.addSeparator();
            item(first, 25, "Crosscurrent");
            item(first, 26, "Crosscurrent Synth");
            item(first, 27, "Crosscurrent Wanilla");
            item(first, 28, "Crosscurrent Extended");
            m.addSubMenu("Earlier Pieces", first);
            item(language, 5, "Geometry");
            item(language, 6, "Snapshot");
            item(language, 7, "Feedback");
            item(language, 8, "Orientation");
            m.addSubMenu("Grid Language", language);
        } else if (name == "Window") {
            item(m, kMinimise, "Minimise");
        } else if (name == "Help") {
            item(m, kGuide, "Shoal Guide");
            item(m, kLanguage, "The Language, from the Ground Up");
            item(m, kLessons, "About the Examples");
            item(m, kSite, "Shoal on GitHub");
#if !JUCE_MAC
            m.addSeparator();
            item(m, kSettings, "Settings…");
            item(m, kAbout, "About Shoal");
#endif
        }
        return m;
    }
    void menuItemSelected(int id, int) override {
        if (id)
            safe([&] { run(id); });
        repaint();
    }
    // Everything in one pop-up, for systems without a menu bar at the top of the screen.
    void menu() {
        ui::PopupMenu m;
        int k = 0;
        for (auto &name : getMenuBarNames())
            m.addSubMenu(name, getMenuForIndex(k++, name));
        m.showMenuAsync(ui::PopupMenu::Options().withTargetComponent(buttons["File"].get()), [this](int id) { menuItemSelected(id, 0); });
    }
    struct Clip {
        int w = 0, h = 0;
        vector<Cell> c;
    } clip;
    R area() const {
        int x = min(first % p.w, last % p.w), y = min(first / p.w, last / p.w);
        return {x, y, abs(first % p.w - last % p.w) + 1, abs(first / p.w - last / p.w) + 1};
    }
    void copyArea() {
        check(chosenArea(), "Drag a rectangle with Select first");
        auto r = area();
        clip = {r.getWidth(), r.getHeight(), {}};
        for (int y = r.getY(); y < r.getBottom(); y++)
            for (int x = r.getX(); x < r.getRight(); x++)
                clip.c.push_back(p.c[y * p.w + x]);
        notice = "Copied " + to_string(clip.w) + " x " + to_string(clip.h) + " squares";
    }
    void clearArea() {
        check(chosenArea(), "Drag a rectangle with Select first");
        auto r = area();
        auto grid = p;
        for (int y = r.getY(); y < r.getBottom(); y++)
            for (int x = r.getX(); x < r.getRight(); x++)
                grid.c[y * p.w + x] = {};
        J j = doc;
        putCells(j, grid);
        change(j);
        notice = "Cleared " + to_string(r.getWidth()) + " x " + to_string(r.getHeight()) + " squares    /    Undo restores them";
    }
    void pasteArea() {
        check(clip.w, "Nothing copied yet");
        int x = cell % p.w, y = cell / p.w;
        check(x + clip.w <= p.w && y + clip.h <= p.h, "The copied squares do not fit here");
        auto grid = p;
        for (int k = 0; k < int(clip.c.size()); k++) {
            auto &to = grid.c[(y + k / clip.w) * p.w + x + k % clip.w];
            check(to == Cell{} || clip.c[k] == Cell{}, "There is something here already");
            if (!(clip.c[k] == Cell{}))
                to = clip.c[k];
        }
        J j = doc;
        putCells(j, grid);
        change(j);
        first = cell, last = cell + (clip.h - 1) * p.w + clip.w - 1;
        notice = "Pasted";
    }
    void run(int id) {
        if (auto *box = typingIn(); box && id >= kUndo && id <= kAll) {
            if (id == kUndo)
                box->undo();
            else if (id == kRedo)
                box->redo();
            else if (id == kAll)
                box->selectAll();
            else if (id == kPaste)
                box->paste();
            else {
                if (id != kDelete)
                    box->copy();
                if (id != kCopy)
                    box->insertTextAtCaret({});
            }
            return;
        }
        if (id < 1000) {
            fileChoice(id);
            return;
        }
        if (id >= kTool) {
            command(toolMenu().at(id - kTool).name);
            return;
        }
        if (id >= kView && id < kView + 4) {
            command(views[id - kView]);
            return;
        }
        auto web = [](const char *path) { ui::URL(S("https://github.com/maetyu-d/shoal") + path).launchInDefaultBrowser(); };
        auto *window = dynamic_cast<ui::ResizableWindow *>(getTopLevelComponent());
        switch (id) {
        case kClose: close(); break;
        case kUndo: command("Undo"); break;
        case kRedo: command("Redo"); break;
        case kCut: copyArea(), clearArea(); break;
        case kCopy: copyArea(); break;
        case kPaste: pasteArea(); break;
        case kDelete: clearArea(); break;
        case kAll:
            command("Select");
            first = 0, last = int(p.c.size()) - 1;
            break;
        case kDuplicate: command("Copy"); break;
        case kMove: command("Move"); break;
        case kTurn: command("Turn"); break;
        case kFlip: command("Flip"); break;
        case kBack: travel(true); break;
        case kForward: travel(false); break;
        case kZoomIn: zoom(2); break;
        case kZoomOut: zoom(-2); break;
        case kPanel: command("Panel"); break;
        case kFull:
            if (window)
                window->setFullScreen(!window->isFullScreen());
            break;
        case kForget: recent.clear(); break;
        case kPlay: command("Play"); break;
        case kStop: command("Stop"); break;
        case kMute: command("Mute"); break;
        case kStep: command("Step"); break;
        case kEvent: command("Event"); break;
        case kPanic: command("PANIC"); break;
        case kPrior: stepPart(-1); break;
        case kNext: stepPart(1); break;
        case kMinimise:
            if (window)
                window->setMinimised(true);
            break;
        case kGuide: web("/blob/main/docs/Keyboard.md"); break;
        case kLanguage: web("/blob/main/docs/Language.md"); break;
        case kLessons: web("/blob/main/examples/README.md"); break;
        case kSite: web(""); break;
        case kAbout:
            ui::AlertWindow::showMessageBoxAsync(ui::MessageBoxIconType::NoIcon, "Shoal " + S(SHOAL_VERSION),
                                                 "A synthesizer and sequencer played on a painted grid.\n\nCopyright (C) 2026 maetyu-d. Free software under the "
                                                 "GNU AGPL, version 3, with no warranty.\nSource: github.com/maetyu-d/shoal", "OK", this);
            break;
        case kSettings: settings(); break;
        default: check(false, "That menu item does nothing");
        }
    }
    struct Settings : ui::Component {
        Editor &e;
        ui::Label sizeName{{}, "Display size"}, reserveName{{}, "Playback reserve"}, hint;
        ui::ComboBox size, reserve;
        ui::ToggleButton still{"Reduced motion"}, grey{"Monochrome"};
        Settings(Editor &e) : e(e) {
            setLookAndFeel(&e.style);
            size.addItemList({"100%", "115%", "130%"}, 17);
            size.setSelectedId(17 + clamp(int(lround((ui::Desktop::getInstance().getGlobalScaleFactor() - 1) / .15f)), 0, 2), ui::dontSendNotification);
            reserve.addItem("Two blocks (quickest)", 20);
            reserve.addItem("32 ms", 21);
            reserve.addItem("128 ms", 22);
            reserve.addItem("500 ms (safest)", 24);
            bool made;
            {
                lock_guard guard(e.t.lock);
                made = bool(e.t.engine);
                reserve.setSelectedId(e.t.reserve == 32 ? 21 : e.t.reserve == 128 ? 22 : e.t.reserve == 500 ? 24 : 20, ui::dontSendNotification);
            }
            reserve.setEnabled(!made);
            hint.setText(made ? "Stop playing to change the reserve." : "Raise the reserve if you hear gaps in the sound.", ui::dontSendNotification);
            still.setToggleState(e.reduced, ui::dontSendNotification);
            grey.setToggleState(e.mono, ui::dontSendNotification);
            for (auto *box : {&size, &reserve})
                box->onChange = [this, box] { this->e.menuItemSelected(box->getSelectedId(), 0); };
            still.onClick = [this] { this->e.menuItemSelected(16, 0); };
            grey.onClick = [this] { this->e.menuItemSelected(10, 0); };
            for (auto *l : {&sizeName, &reserveName, &hint})
                l->setColour(ui::Label::textColourId, ink);
            for (auto *b : {&still, &grey}) {
                b->setColour(ui::ToggleButton::textColourId, ink);
                b->setColour(ui::ToggleButton::tickColourId, teal);
                b->setColour(ui::ToggleButton::tickDisabledColourId, ink);
            }
            for (auto *c : vector<ui::Component *>{&sizeName, &size, &reserveName, &reserve, &hint, &still, &grey})
                addAndMakeVisible(c);
            setSize(428, 236);
        }
        ~Settings() override { setLookAndFeel(nullptr); }
        void paint(ui::Graphics &g) override { g.fillAll(white); }
        void resized() override {
            sizeName.setBounds(20, 20, 160, 32), size.setBounds(196, 20, 212, 32);
            reserveName.setBounds(20, 64, 160, 32), reserve.setBounds(196, 64, 212, 32);
            hint.setBounds(20, 100, 388, 28);
            still.setBounds(20, 144, 388, 32), grey.setBounds(20, 184, 388, 32);
        }
    };
    void settings() {
        ui::DialogWindow::LaunchOptions o;
        o.content.setOwned(new Settings(*this));
        o.dialogTitle = "Settings";
        o.dialogBackgroundColour = white;
        o.componentToCentreAround = this;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }
    void fileChoice(int k) {
                if (k)
                    safe([&] {
                        if (k >= 100 && k < 600) {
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
                        else if (k == 40)
                            bendParts();
                        else if (k == 43)
                            keepWake();
                        else if (k == 44)
                            askExport();
                        else if (k == 45)
                            askImport();
                        else if (k >= 600 && k < 900)
                            newPart(k == 600 ? -1 : int(next(p.ins.begin(), k - 601)->first));
                        else if (k == 41)
                            confirm([this] { rowsDemo(); });
                        else if (k >= 950 && k < 950 + int(lessons().size()))
                            confirm([this, k] { learn(k - 950); });
                        else if (k == 46)
                            confirm([this] { acidDemo(); });
                        else if (k == 47)
                            confirm([this] { reefDemo(); });
                        else if (k == 49)
                            confirm([this] { radioDemo(); });
                        else if (k == 48)
                            confirm([this] { choppedDemo(); });
                        else if (k == 39)
                            packParts();
                        else if (k == 38)
                            confirm([this] { bandsDemo(); });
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
                                writeProject(file);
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
    }
    void change(J j, int direction = 0, bool dialEdit = false, bool merge = false) {
        if (j == doc)
            return;
        pruneLanes(j);
        if (!dialEdit && j.contains("instruments") &&
            ranges::any_of(j["instruments"], [](auto &z) { return z.at("expr").template get<string>().find("(dial") != string::npos; }))
            notes::growDials(j); // A dial written in a sound gets its squares.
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
            if (!wakeLeft.empty())
                notice += "    /    The fish changed " + to_string(wakeLeft.size()) + " squares. Play → Keep What the fish changed writes them in.";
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
                to_string(p.seed) + " " + (p.small ? "i8" : "checked") + " " + to_string(p.room);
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
            choice.addItem("Play a part from here", 10);
            choice.addItem("Start on the beat", 11);
            choice.addItem("Written below", 6);
            if (p.actions.count(p.c[cell].action))
                s = say::write(p.actions.at(p.c[cell].action), p);
            if (s.empty())
                s = "(push depth)";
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
            if (f.wake)
                s += " wake";
        }
        if (mode == "Trace")
            s = to_string(filter);
        if (mode == "Look")
            s = to_string(cell % p.w) + " " + to_string(cell / p.w) + " " + to_string(selected);
        if (auto [who, node] = pickedOperator(); who) // The chosen piece of a sound, to edit as text.
            s = Graph(p.ins.at(who).expr).print(node);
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
            string a[] = {"", "", "(push depth)", "(wait 1)", "(yield)", "(trigger)"};
            if (k >= 7 && k <= 11)
                entry.setText(k == 7    ? "(heading 2 1)"
                              : k == 8  ? "(tune 1 0 127)"
                              : k == 10 ? p.ins.empty() ? string("(play 1 4)") : say::write(parseAction(J{{"op", "play"}, {"args", {p.ins.begin()->first, 4}}}), p)
                              : k == 11 ? "(cue 16)"
                                        : "(jump 0 0)");
            if (k >= 2 && k <= 5)
                entry.setText(a[k]);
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
        } else if (auto [who, node] = pickedOperator(); who) {
            rewriteOperator(who, node, s);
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
                if (double room; in >> room) // The size of the shared room, from 0 to 1.
                    j["settings"]["room"] = room;
            }
        } else if (mode == "Act") {
            if (choice.getSelectedId() == 1)
                c.action = 0;
            else if (!s.empty() && isdigit((unsigned char)s[0])) { // The older form: ID, operation, arguments as JSON.
                string op, args;
                check(bool(in >> c.action >> op));
                getline(in >> ws, args, '\0');
                upsert(j["actions"], c.action,
                       J{{"id", c.action}, {"op", op}, {"args", J::parse(args)}});
            } else {
                c.action = say::place(j, say::read(s, p));
                notice = "This square does " + say::write(parseAction(say::read(s, p)), p);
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
                    if (val == "wake") { // A drifting fish that changes the squares it plays.
                        f["wake"] = f["drift"] = true;
                        continue;
                    }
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
                // Among the sounds, a fish without a part of its own drifts.
                if (!ins && (aimed.drift || fieldPart(cell)))
                    f["drift"] = true;
            }
            upsert(j["fish"], selected, f);
        }
        putCells(j, grid);
        change(j);
        grabKeyboardFocus();
    }
    int index(ui::Point<int> pt) {
        int x = pt.x - canvas.getX() - padX() + ox, y = pt.y - canvas.getY() - padY() + oy;
        return !canvas.contains(pt) || x < 0 || y < 0 ? -1 : p.at(x / sz, y / sz, false);
    }
    R box(int i) const {
        return {canvas.getX() + padX() + i % p.w * sz - ox, canvas.getY() + padY() + i / p.w * sz - oy, sz, sz};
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
        if (i < 0) {
            if (mode == "Look" && panel && !e.mods.isPopupMenu() && partListDown(e.getPosition()))
                return;
            if (mode == "Look" && panel)
                safe([&] { fieldDown(e.getPosition(), e.mods.isPopupMenu()); });
            return;
        }
        if (soundMode() && e.mods.isPopupMenu() && squareMenu(i, inStrip(e.getPosition())))
            return;
        if (soundMode() && !e.mods.isPopupMenu() && soundDown(i, e.getPosition(), e.getNumberOfClicks()))
            return;
        if (soundMode() && (e.mods.isPopupMenu() ? soundMenu(i) : laneDown(i, e.getPosition(), e.getNumberOfClicks())))
            return;
        if (i != cell)
            layer = 0;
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
        if (laneStroke.part) {
            laneDrag(e.getPosition());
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
        if (laneStroke.part) {
            laneUp();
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
        if (e.mods.isShiftDown() || e.mods.isAltDown() || abs(w.deltaX) > abs(w.deltaY)) {
            // Shift scrolls across, Alt scrolls up and down.
            float across = e.mods.isAltDown() ? 0 : abs(w.deltaX) > abs(w.deltaY) ? w.deltaX : w.deltaY;
            float down = e.mods.isAltDown() ? (abs(w.deltaX) > abs(w.deltaY) ? w.deltaX : w.deltaY) : 0;
            ox = clamp(ox - int(across * 400), 0, max(0, p.w * sz + 32 - canvas.getWidth()));
            oy = clamp(oy - int(down * 400), 0, max(0, p.h * sz + 32 - canvas.getHeight()));
            repaint();
            return;
        }
        zoomAt(w.deltaY > 0 ? max(1, sz / 8) : -max(1, sz / 8), e.getPosition());
    }
    // Keeps the cell under the pointer where it is.
    void zoomAt(int delta, ui::Point<int> pt) {
        int n = clamp(sz + delta, 3, 128);
        double x = double(pt.x - canvas.getX() - padX() + ox) / sz, y = double(pt.y - canvas.getY() - padY() + oy) / sz;
        sz = n; // The margins depend on the new size.
        ox = max(0, int(lround(x * n)) - (pt.x - canvas.getX() - padX()));
        oy = max(0, int(lround(y * n)) - (pt.y - canvas.getY() - padY()));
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
            // Commands work while typing too. The box has already had its own, such as Copy.
            if (int id = mods.isCommandDown() ? menuKey(k) : 0; id && (id < kUndo || id > kFlip)) {
                safe([&] { run(id); });
                repaint();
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
            if (key == K::upKey || key == K::downKey)
                safe([&] { stepPart(key == K::upKey ? -1 : 1); });
            else if (int id = menuKey(k))
                safe([&] { run(id); });
            else
                return false;
            repaint();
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
        // Top row: the file and history on the left, the transport in the middle of the window, the side panel on the right.
        for (auto name : top)
            buttons[name]->setVisible(ranges::count(shownTop, name));
        int middle = max(8, (w / 2 - gap + pitch / 2) / pitch - 3), column = 2;
        for (auto name : menuBar ? vector<string>{"Undo", "Redo"} : vector<string>{"File", "Undo", "Redo"})
            buttons[name]->setBounds(fromLeft(column, 2, 8)), column += 2;
        for (auto name : {"Play", "Stop", "Mute"})
            buttons[name]->setBounds(fromLeft(middle, 2, 8)), middle += 2;
        buttons["Panel"]->setBounds(fromRight(0, 2, 8));
        int rail = pitch + gap;
        layoutPanes(rail, w, h);
        // Second row: the views on the left. On the right the part chooser spans the side panel exactly.
        backButton.setBounds(fromLeft(0, 1, 46));
        forwardButton.setBounds(fromLeft(1, 1, 46));
        column = 2;
        for (auto name : views)
            buttons[name]->setBounds(fromLeft(column, 2, 46)), column += 2;
        int across = (side.getWidth() + gap) / pitch;
        nextPart.setBounds(fromRight(0, 1, 46));
        parts.setBounds(fromRight(1, across - 2, 46));
        priorPart.setBounds(fromRight(across - 1, 1, 46));
        fitButton.setBounds(fromRight(across, 1, 46));
        int y = 56 + strip;
        auto &current = ranges::count(tools, mode) ? mode : tool;
        for (auto &group : groups) {
            bool open = group.head == current || ranges::count(group.rest, current);
            auto &head = *buttons[group.head];
            head.setButtonText(open || group.closed.empty() ? group.head : group.closed);
            int step = min(36, (h - 90 - strip) / int(tools.size()));
            head.setVisible(true);
            head.setBounds(4, y, 44, step - 3);
            y += step;
            for (auto &name : group.rest) {
                auto &b = *buttons[name];
                b.setVisible(open);
                if (!open)
                    continue;
                b.setBounds(10, y - 2, 38, step - 5); // Set in a little, so the group reads as one.
                y += step - 2;
            }
            y += 6;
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
    // The window is named after the document, with the Mac's dot in the close button while there are unsaved changes.
    string titled;
    void nameWindow() {
        string name = file.empty() ? "Untitled" : file.filename().string();
        bool changed = doc != saved;
        if (string now = name + (changed ? "*" : ""); now != titled)
            if (auto *w = dynamic_cast<ui::DocumentWindow *>(getTopLevelComponent())) {
                titled = now;
                w->setName(S::fromUTF8((name + (changed && !menuBar ? " *" : "")).c_str()));
                if (auto *peer = w->getPeer()) {
                    peer->setHasChangedSinceSaved(changed);
                    peer->setRepresentedFile(file.empty() ? ui::File() : ui::File(S::fromUTF8(file.string().c_str())));
                }
            }
    }
    void timerCallback() override {
        nameWindow();
        if (pendingDial >= 0)
            safe([&] { commitDial(pendingDial); });
        soundTick();
        laneTick();
        if (mode == "Nest")
            selectAtCaret();
        describe();
        exportTick();
        shared_ptr<const Transport::Inspection> snapshot;
        vector<Event> visible;
        {
            unique_lock guard(t.lock, try_to_lock);
            if (!guard)
                return;
            bool debugging = t.engine && !t.running && !t.ring.fill() && !t.ring.tail;
            U audible = debugging ? t.engine->frame : t.displayOrigin + t.ring.tail.load();
            {
                // Where the piece has got to, in plain terms. Trouble with the sound is named only when there is some.
                U seconds = audible / U(t.fs), bar = audible * U(p.bpm) / (U(t.fs) * 240) + 1, drops = t.ring.underruns.load();
                string clock = to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + to_string(seconds % 60);
                stats = (t.running ? "Playing    " : audible ? "Paused    " : "Stopped    ") + clock + "    bar " + to_string(bar) + "    level " +
                        to_string(t.peak).substr(0, 4) + (drops ? "    sound dropped out " + to_string(drops) + (drops == 1 ? " time" : " times") : "");
            }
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
        playing.clear();
        queued.clear();
        liveValues.clear();
        if (snapshot && snapshot->values && snapshot->values->size() == p.c.size())
            liveValues = *snapshot->values;
        if (snapshot) {
            tuned = snapshot->tuned;
            paints = *snapshot->paint;
            for (auto &f : snapshot->fish) {
                if (!reduced && f.status != "dead")
{
                    auto age = [&](U at) { return at && snapshot->frame + 1 >= at ? float(snapshot->frame + 1 - at) / float(t.fs) : -1.f; };
                    moving.push_back({f.pos, f.dir, f.hx, f.hy, p.starts.count(f.id) && p.starts.at(f.id).drift, f.id, f.ins,
                                      age(f.steered), age(f.met), f.steerWay});
                    if (f.ins && !f.held && f.status != "sync" && f.status != "suspended")
                        playing.insert(f.ins);
                    else if (f.ins && f.held && snapshot->visited.count(f.ins))
                        queued.insert(f.ins);
                }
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
    void drawLines(ui::Graphics &g, C colour) {
        auto whole = box(0).withSize(p.w * sz, p.h * sz);
        auto seen = whole.getIntersection(canvas);
        g.setColour(colour);
        int step = sz >= 7 ? 1 : 4; // Every fourth line is enough when cells are tiny.
        for (int x = max(0, (seen.getX() - whole.getX()) / sz / step * step); x <= p.w; x += step)
            if (int px = whole.getX() + x * sz; px <= seen.getRight())
                g.fillRect(px, seen.getY(), 1, seen.getHeight());
        for (int y = max(0, (seen.getY() - whole.getY()) / sz / step * step); y <= p.h; y += step)
            if (int py = whole.getY() + y * sz; py <= seen.getBottom())
                g.fillRect(seen.getX(), py, seen.getWidth(), 1);
    }
    void drawGrid(ui::Graphics &g, bool plain) {
        {
            ui::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(canvas);
            drawLines(g, sz >= 7 ? line : line.withAlpha(.55f));
            for (int y = max(0, (oy - 16) / sz); y < min(p.h, (oy + canvas.getHeight()) / sz + 1); y++)
                for (int x = max(0, (ox - 16) / sz); x < min(p.w, (ox + canvas.getWidth()) / sz + 1);
                     x++) {
                    int i = y * p.w + x;
                    auto a = drag ? preview[i] : p.c[i];
                    int paint = !drag && paints.size() == p.c.size() ? paints[i] : a.p;
                    if (!paint && a == Cell{})
                        continue; // The grid lines are drawn once below, so large grids stay quick.
                    auto own = strand(i);
                    if (fieldPart(i) || (own && (own->loop || (a.v[0] && a.p >= 2 && paint == a.p))))
                        continue; // Drawn with its other layers.
                    if (!paint && own && own->notes && sz < 24)
                        continue; // Note endings are clear from the notes themselves.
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
                        // One mark is enough for a run of squares that do the same.
                        bool same = a.action && ((x && p.c[i - 1].action == a.action) || (y && p.c[i - p.w].action == a.action));
                        if (a.action && !same)
                            g.fillRect(r.getRight() - 6, r.getY() + 2, 4, 4);
                        if (mono && paint >= 2) {
                            g.setFont(10.f);
                            g.drawText(S(1 + (paint - 2) % 6), r, ui::Justification::topLeft);
                        }
                    }
                }
            drawSounds(g);
            drawLanes(g);
            if (trails && !reduced) {
                int count = 0;
                for (auto it = events.rbegin(); it != events.rend() && count < 40; it++)
                    if (it->phase == "boundary") {
                        auto r = box(it->pos);
                        g.setColour(teal.withAlpha(.65f - .014f * count++));
                        g.fillEllipse(r.toFloat().withSizeKeepingCentre(5, 5));
                    }
            }
            auto fish = [&](int i, float angle, bool filled, bool big = false) {
                auto r = box(i).toFloat();
                float a = clamp(sz * (big ? .62f : .36f), 3.f, 16.f);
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
                fish(f.pos, headingAngle(f.d, f.hx, f.hy), false, f.drift && moving.empty());
            for (auto &f : moving)
                fish(f.pos, headingAngle(f.d, f.hx, f.hy), true, f.drift);
            if (plain) // A picture of the project has no cursor or selection.
                return;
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
                if (mode == "Look" && hasSound(cell))
                    r = onSound ? r.withTrimmedTop(sz - footer()) : r.withTrimmedBottom(footer());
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
    }
    // The whole grid as it was written, whatever the view shows or the fish have done.
    ui::Image picture() {
        auto keep = tuple(canvas, sz, ox, oy, mode, layer, trails, drag, laneStroke.waiting);
        auto swimmers = std::exchange(moving, {});
        auto values = std::exchange(liveValues, {});
        auto colours = std::exchange(paints, {});
        auto numbers = std::exchange(tuned, {});
        struct Restore {
            function<void()> f;
            ~Restore() { f(); }
        } restore{[&] {
            tie(canvas, sz, ox, oy, mode, layer, trails, drag, laneStroke.waiting) = keep;
            moving = swimmers, liveValues = values, paints = colours, tuned = numbers;
        }};
        sz = clamp(2400 / max(p.w, p.h), 4, 32);
        canvas = {0, 0, p.w * sz + 32, p.h * sz + 32};
        ox = oy = layer = 0;
        mode = "Look";
        trails = drag = laneStroke.waiting = false;
        ui::Image image(ui::Image::RGB, canvas.getWidth(), canvas.getHeight(), false, ui::SoftwareImageType());
        ui::Graphics g(image);
        g.fillAll(white);
        drawGrid(g, true);
        return image;
    }
    void writeProject(const filesystem::path &path) {
        if (S(path.extension().string()).equalsIgnoreCase(".png")) {
            ui::MemoryOutputStream out;
            check(ui::PNGImageFormat().writeImageToStream(picture(), out), "E_IO image");
            save(path, doc, string(static_cast<const char *>(out.getData()), out.getDataSize()));
        } else
            save(path, doc);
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
        drawGrid(g, false);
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
            else if (showsPaint())
                title += "    /    paint " + to_string(color);
            text(title, side.withHeight(headHeight).reduced(16, 0), 14, teal);
            string label = mode == "Trace" ? "Filter by fish ID   /   0 shows all"
                           : mode == "Grid"
                               ? "Width Height Wrap X/Y BPM Units Gain   Travel Seed Arithmetic"
                           : mode == "Act"   ? "What the square does, such as (cue 16)"
                           : mode == "Fish"  ? "Fish ID   Instrument   Rate   Stack"
                           : mode == "Look"  ? pickedOperator().first ? "This piece of the sound. Edit it and Apply" : "Go to   column   row   fish"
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
            if (auto lane = linkedLane(cell); lane.part) {
                auto &c = control(lane);
                int h = soundAt(cell).first ? 0 : levelAt(c, cell);
                info = p.ins.at(lane.part).name + "   " + laneName(lane) + "\nLane " + tidy(c.low) + " to " + tidy(c.high) +
                       (h ? "      Here " + tidy(c.value(h)) : "") + "\nDraw bars to shape it. Right-click for more";
            }
            fieldsShown.clear();
            if (mode == "Look" && layered(cell)) {
                drawSquarePanel(g, text, x, y);
                drawPartList(g);
                frame(g, canvas.getUnion(canvasHead));
                frame(g, side);
                text(notice, {10, getHeight() - 28, getWidth() / 2 - 16, 28}, 13, teal);
                g.setColour(ink), g.setFont(ui::FontOptions(13.f)), g.drawFittedText(S::fromUTF8(stats.c_str()), {getWidth() / 2, getHeight() - 28, getWidth() / 2 - 10, 28}, ui::Justification::centredRight, 1, .8f);
                return;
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
                text(live, {x, y + 6, inner(), max(1, min(94, panelBottom() - y - 8))}, 14, ink, 5);
                contentNeed = y + (live.empty() ? 0 : 100);
            }
        }
        if (mode == "Look")
            drawPartList(g);
        else
            partRows.clear();
        frame(g, canvas.getUnion(canvasHead));
        if (panel)
            frame(g, side);
        int w = getWidth(), h = getHeight();
        text(notice, {10, h - 28, w / 2 - 16, 28}, 13, teal);
        g.setColour(ink), g.setFont(ui::FontOptions(13.f)), g.drawFittedText(S::fromUTF8(stats.c_str()), {w / 2, h - 28, w / 2 - 10, 28}, ui::Justification::centredRight, 1, .8f);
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
    const ui::String getApplicationVersion() override { return SHOAL_VERSION; }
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
#if JUCE_MAC
        auto apple = window->editor->appleMenu();
        ui::MenuBarModel::setMacMainMenu(window->editor, &apple);
#endif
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
        if (int at = args.indexOf("--learn "); !test && at >= 0)
            window->editor->learn(clamp(args.substring(at + 8).getIntValue(), 1, int(Editor::lessons().size())) - 1);
        if (!test && args.contains("--acid"))
            window->editor->acidDemo();
        if (!test && args.contains("--chopped"))
            window->editor->choppedDemo();
        if (!test && args.contains("--radio"))
            window->editor->radioDemo();
        if (!test && args.contains("--reef"))
            window->editor->reefDemo();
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
#if JUCE_MAC
        ui::MenuBarModel::setMacMainMenu(nullptr);
#endif
        window.reset();
    }
};
START_JUCE_APPLICATION(App)
