# Editing a program

Click the canvas to focus it. Right-click a cell to inspect it. The outlined arrow marks an authored start. A filled arrow marks a running fish. A corner square marks an action.

* Space plays or pauses. Shift+Space stops. F12 panics. Mute leaves the clock running.
* Return advances one phase. Shift+Return completes a timestamp and advances toward the next event. Stop before stepping out of playback.
* Arrows move the cursor. X applies the current tool. For a keyboard rectangle press X at each corner. Dragging a brush makes a single undo entry.
* P selects Pen. 1 through 6 set hue. Brackets lower or raise the level. G opens Glyph. F opens Fish. Escape returns to inspection. H toggles the panel.
* WASD pans. Minus and equals change zoom. View → Zoom to Fit resets the view. In Trace, the wheel scrolls recent events.
* Use Tab to traverse controls. Command or Control plus Return submits a text field. Escape cancels its candidate. Standard S, Shift+S, O, Z and Shift+Z shortcuts with Command or Control save, save as, open, undo and redo.

## The menu bar

On a Mac every command is in the menu bar at the top of the screen. On Windows and Linux the same menus are under the **Menu** button, and Command is Control.

| Menu | What is there |
| --- | --- |
| **Shoal** | About, Settings (display size, playback reserve, reduced motion, monochrome) |
| **File** | New, Open, Open Recent, Close, Save, Save As, Import Sound, Export Audio, Export Recorded Run |
| **Edit** | Undo, Redo, Cut, Copy, Paste, Delete, Select All, move, rotate or flip a selection, Command Palette |
| **View** | Canvas, Nest, Trace, Grid Setup, Back, Forward, zoom, Fish Trails, side panel, Full Screen |
| **Tools** | Every tool |
| **Part** | New Part, next and previous part, sounds on the grid, rows and loops |
| **Play** | Play, Stop, Mute, stepping, keeping what the fish changed |
| **Examples** | The eight lessons, songs, sounds and earlier pieces |

| Shortcut | Does | Shortcut | Does |
| --- | --- | --- | --- |
| ⌘N | New | ⌘1 to ⌘4 | Canvas, Nest, Trace, Grid Setup |
| ⌘O | Open | ⌘[ and ⌘] | Back and forward |
| ⌘S, ⇧⌘S | Save, Save As | ⇧⌘[ and ⇧⌘] | Previous and next part |
| ⌘E | Export Audio | ⌘+, ⌘-, ⌘0 | Zoom in, out, to fit |
| ⌘W | Close | ⌥⌘S | Side panel |
| ⌘Z, ⇧⌘Z | Undo, Redo | ⌃⌘F | Full screen (Mac) |
| ⌘X, ⌘C, ⌘V | Cut, Copy, Paste | ⌘. | Stop |
| ⌘A | Select All | ⌘K | Command Palette |
| ⌘D | Duplicate selection to cursor | ⌘, | Settings |

Cut, Copy and Paste work on text while you are typing in a box, and on the selected squares otherwise. Paste puts the squares at the cursor and never covers anything. They carry paint, notes, values and actions, but not fish.

## Moving between views

The row under the main buttons shows one project in four ways. Ctrl replaces Command on other systems.

| View | Shows | Shortcut |
|---|---|---|
| Canvas | Paint, notes and fish | Command+1 |
| Nest | The sound of one part | Command+2 |
| Trace | What the fish did | Command+3 |
| Grid setup | Size, tempo and gain | Command+4 |

* **Back and Forward** (`<` and `>` on the left, Command+[ and Command+]) retrace your steps, including the zoom, scroll position and selected node.
* **The part list** on the right works in every view. It scrolls the canvas to the part, opens its sound in Nest, or filters Trace to its fish. Command+Up and Command+Down step through the parts.
* **Double-click a shape** in Look to open its sound. Any note works. Other shapes work if their paint matches the anchor of exactly one part. In Nest, Escape returns to the canvas.
* **Fit** (0) shows the whole grid. Press it again to go closer to the current part. Shift with scroll moves across and Alt with scroll moves up and down.
* **Unapplied sound edits are kept** when you change part or view, and the part list marks them. They are not in the saved file until you choose Apply instrument. Shoal asks before discarding them.

## Aiming fish in any direction

Choose **Fish** (F) while stopped, press on a fish and drag. It points at the cell where you let go, and dots show its course. Drag from an empty cell to place the selected fish there and aim it in one move. A click on a fish selects it.

Arrow keys choose left, right, up or down. Shift with an arrow leans the current heading by one cell, so Right then Shift+Down gives a diagonal. Press X to place the fish with that heading. The list in the panel also offers the eight compass directions.

To steer a fish as it swims, choose **Act → Turn to a heading** and place it on a cell. `heading [2, 1]` means two cells across for each one down. Negative numbers go left and up. These can be placed or changed during playback. The arrow glyphs still turn a fish to the four main directions. Mirrors and walls work at every angle.

Every step takes the same time at any angle, so slanted fish stay on the beat. They cover more ground than straight ones.

## Resizing the panels

Each panel has a title bar and a frame. Drag the bar with a grip between two panels to resize them.

* **Side panel**: the bar between the canvas and the panel on the right, in every view.
* **Bodies**: the bar above the painted shapes in Nest. Drag it up for more rows or down to leave only the title.
* **Expression**: the bar below the instrument text in Nest.

Double-click a bar to return it to its usual size, or choose View → Reset Panel Sizes for all of them. You can also Tab to a bar and use the arrow keys. Shoal remembers the sizes when you quit. The Panel button (H) hides the side panel. Below 1050 pixels wide the window starts with it hidden.

## Sounds on the grid

Choose **Part → Show Sounds on the Grid** to lay every instrument out in ordinary cells beside the notes. Demo Spring Tide, spread out opens this way. Each row is one operator, indented under the one it feeds. Numbers are white boxes. A small coloured square is an input that continues on a row below.

With **Look** or **Note** chosen:

| Do this | Result |
|---|---|
| Drag a number up or down | Changes it. Hold Shift for fine steps |
| Comma or Period | Steps the number under the cursor |
| Drag a sound's title | Moves the sound |
| Double-click | Opens that operator or number in Nest |

One drag is one undo entry and works while playing. Scroll to zoom toward the pointer. Words appear in cells from 9 pixels wide.

**Fish can play a sound.** Send one across a number and place **Act → Change the number here** on it. `tune [4, 50, 78]` adds 4 each time and returns to 50 after 78. **Act → Jump to a cell** (`jump [0, 5]`) sends the fish back for another pass. Changed numbers turn yellow. They last until Stop and are never written into the project. Grey numbers, such as the size of a delay, cannot change while sounding.

Where there is no room the grid grows past an edge that does not wrap, behind two black lines, so fish keep their old paths. A grid that wraps both ways cannot grow. **Part → Hide Sounds on the Grid** removes the display and keeps the sounds.

## Several layers in one square

In a packed row or a loop each square can hold a note, up to seven lane values and one operator of the part's sound. Demo Spring Tide, in rows opens this way. **Part → Pack Each Part into One Row** does the same to a project laid out in rows of notes. It sounds the same and Undo spreads it out again.

| In the square | Shows |
|---|---|
| Coloured fill | The note. Its level is the pitch, and a dark left edge marks the start |
| Line across | A lane: how one number of the sound changes from step to step |
| Strip at the bottom | One operator of the sound. A small corner marks a number that has a lane |

With **Look**, click a square and the panel lists everything in it. Drag any value there up or down. Then:

* **Draw a lane**: drag from the upper part of a square, up or down for the level and along for more steps. The highlighted lane is the one drawn. Click another in the panel to switch.
* **Choose an operator**: click the strip. Double-click opens it in Nest.
* **Right-click** the upper part for the lanes, or the strip to give one of its numbers a lane.

With **Note**, the whole square is the note. Drag up or down for pitch, sideways to move it, and either end for its length.

Packing needs one fish per part and a plain row of notes. Empty rows are removed only when no fish turns and no action uses grid positions that would shift.

## Loops and fields

A part does not have to run left to right. If its fish follows arrows back to its first square, the whole way round is one phrase. A longer loop is a longer phrase. **Notes and lanes follow the loop.** Drag along it, corners included. On the upright sides, along is up and down, so drag right to raise a pitch or level and left to lower it. Arrows turn the fish at corners. A ring marks the square where it waits for its turn.

**A loop owns every square it encloses.** That one rule joins notes to sound. Nothing is placed inside to connect them. In Spring Tide a few drifting fish, drawn larger, roam the whole grid. While one is inside a loop:

* **The part plays.** Its loop goes round again at the next bar if a fish has been inside since it last started. With no drifting fish on the grid, loops simply play.
* **The square under the fish sets the sound.** Colour depth is one number, such as drive or detune, and the label names it. The size of the dot is a second number. Where the fish swims is how the sound moves.
* **The melody steers the fish.** A note above the middle of the part's range turns it right, a lower note turns it left. A rest leaves it straight. Changing a melody therefore changes where fish go and which parts come next.

**Loops can sit inside loops.** A fish inside the inner one plays both at once, so parts layer by where you draw them. In Spring Tide the kick sits inside the bass, and the hats inside the arp. The inner loop's colours are drawn over the outer one's. To edit the outer part's values on a shared square, right-click it and choose **Edit Bass here**. A square holds seven values in all, shared by the loops round it.

With **Look**, click a square inside a loop to see what it sets. Then:

* **Spread a value**: drag from a square in any direction. The squares you cross take its value.
* **Set one square**: drag its value in the panel, or press Comma and Period.
* **Add a number**: right-click and choose **Let fish play another number here**, then drag across some squares. A part can have seven lanes in all.
* **Move the fish**: press Stop, choose **Fish** and drag from one to aim it elsewhere. A new fish placed inside a loop with instrument 0 drifts too.

To build one by hand, place an arrow glyph at each corner so the way round closes, give the part a fish on it, and paint notes with `!`. Add a fish with instrument 0 anywhere, which drifts. That is all. Two optional extras remain in **Act**: **Start on the beat** on a loop's first square makes it wait longer than a bar (`cue [128]` is eight bars), and **Play a part from here** lets a square outside a loop play it.

### Tools and buttons

The tool column shows five tools: **Look**, **Note**, **Paint**, **Place** and **Select**. Three of them open into a group when chosen:

* **Paint** opens Pen, Rect, Fill, Erase and Pick.
* **Place** opens Glyph, Act and Fish.
* **Select** opens Move, Copy, Turn and Flip, which act on the selection.

The top bar keeps Undo, Redo, Play, Stop, Mute and Panel. Everything else is in the [menu bar](#the-menu-bar).

### Editing a sound on the grid

A sound's pieces sit along its part's squares, and they can be edited there without opening Nest.

- **Rewrite a piece.** In **Look**, click a piece of a sound. The box at the top of the side panel shows that piece as text, such as `(xsaw 16 64 64)`. Edit it and press **Apply**. A mistyped piece is refused and nothing changes.
- **Change it.** Right-click the piece and choose **Change … to** to swap it for another kind, keeping the inputs it already has where they suit.
- **Pass it through something.** Right-click and choose **Pass it through** to put a filter, shaper, delay or any other piece after it.
- **Remove it.** Right-click and choose **Remove …, keep what feeds it**.

Each is one step of Undo, and works while the piece plays. Nest is still there for seeing a whole sound at once.

### The part list

In **Look**, the lower part of the side panel lists every part with its colour. Click a row to go to that part. While the piece plays, a filled mark and bold name mean the part is going round now, a ring means it starts on its next bar, and a greyed name means it is waiting for a fish. The count shows how many fish are inside it. When stopped, each row shows how many steps the part's loop has. The chosen square's own details come first, so the list takes the room left below them.

### Layout

The window is laid out on columns 48 wide. Every top button is two columns, tools and arrows are one, and the side panel is a whole number of columns that the part chooser above it spans exactly. Undo and Redo sit on the left, Play, Stop and Mute in the middle of the window, and Panel, which hides or shows the side panel, on the right. A piece smaller than the canvas sits in its middle. Dragging the side panel's edge moves it one column at a time.

### While it plays

The status line at the bottom right shows whether it is playing, the time, the bar and the level. It mentions sound dropouts only if there have been any. Labels on the grid never cover each other: part names come first, then what each fish is setting, then the names of values where there is room.

* **A solid frame** marks a loop that is going round. **A dashed frame** marks one that a fish has visited and that starts on its next beat.
* **A label beside each drifting fish** names the values it is setting at that moment.
* **An orange line and arc** flash when a note turns a fish. The line runs from the note to the fish.
* **An orange ring** spreads when two fish meet. They trade headings.

### Wakes and meetings

A drifting fish with a **wake** carries each square's values on to the next square it plays, so the sound inside a loop slowly shifts along the routes the fish take. Stop puts everything back. To keep the changes instead, choose **Play → Keep What the Fish Changed**, while it plays or just after Stop. Undo restores the old values. To give a fish a wake, choose **Fish**, add the word `wake` to the end of its line and press Apply. Remove the word to take it away.

Two drifting fish **meet** when they come within one square of each other. They trade headings. A loop whose first square holds `meet [64]` in place of `cue` starts at the next 64 steps after any meeting. In Spring Tide that is the crash.

### A new part in one step

Choose **Select** and drag over empty squares, at least 5 by 5. Then choose **Part → New Part** and pick **Plucked string** or **Like** one of your parts. Shoal draws the loop with a starter melody, fills the inside with its sound, connects them, and adds a drifting fish if the grid has none. Press Play. Then use **Note** for the melody, click inside to shape the sound, and open the part in **Nest** to change the sound itself. Stop first. The longer the way round, the longer the phrase.

### One way of writing

Everything you write uses the same brackets: the first word says what to do, the rest are its values.

**What a square does.** Choose **Act**, click a square, type and press Apply. The list above the box fills in common ones.

| You type | The square |
|---|---|
| `(cue 16)` | holds a loop until the next 16 steps after a fish visits |
| `(meet 64)` | holds it until fish have met |
| `(play Bass 4)` | plays the part called Bass from outside its loop |
| `(heading 2 1)` | sends a fish two across for each one down |
| `(wait 1/2)` | waits half a step |
| `(push depth)` | puts a measurement of the shape under the fish on its stack |

Parts are called by name. Put a name with a space in quotes, as in `(play "Lead A" 6)`. The outer brackets are optional. Squares that say the same thing share one action, so there are no action numbers to keep track of. Mistakes are explained in plain words and change nothing.

**A number the grid can play.** In a sound, wrap a number as `(dial drive 1.5 0.8 3)`: its name, its value, then the lowest and highest values the grid may set. On Apply the dial gets squares of its own, and you draw it with Look as before. A dial alone does not change the sound. Setting a range from the grid rewrites the dial, so the sound's text is always the full description. Removing the wrapper leaves the lane in place.

### Projects as images

**Save** and **Save As** write a new project as a PNG picture of its grid. The whole project is stored inside the picture, so **File → Open** brings it back exactly, sounds included. End the name with `.shoal` to save plain project text instead. A project opened from a `.shoal` file keeps that format until you choose Save As.

The picture shows the project as written, not what the fish have changed while playing. Send the original file when you share it. Apps that resize an image, turn it into a JPEG or re-save it usually remove the project, and only the picture is left. Shoal tells you if that has happened.

### Export audio

**File → Import Sound…** brings a WAV file into the project as a sound that a part can play with `(sample name (strike) 1 0)`. The status line gives the name it was stored under. See [Recorded sounds](Language.md#recorded-sounds).

**File → Export Audio…** records the piece from its start to a WAV file. Enter the length in seconds and choose where to save. The status line shows progress, and you can keep working meanwhile. It records the saved state of the grid, not what the fish have changed in the current run.

**Part → Bend Rows into Loops** turns a project made of rows into loops of the same length. It sounds the same and Undo straightens it. Stop first. It works only when every row jumps back to its start and nothing else is on the grid.

## Lanes: composing the sound

A lane sets one number of a sound, step by step. The fish that plays the notes reads both, so each step can have its own filter, decay or echo.

* **Add one**: right-click a number and choose to give it a lane. It is stacked in the squares of the part's notes, so it needs no space and works while playing. Nothing changes until you draw.
* **Draw**: with Look, drag along the notes. Comma and Period change the value at the cursor. Zero clears it.
* **Range and removal**: right-click the lane. The range sets what the lowest and highest levels mean.

A square without a value keeps the last one. A new note starts directly on its value and a held note glides to it. Lanes may also be rows of painted bars, as in Demo Spring Tide, spread out. Those are ordinary paint, so a fish that paints can rewrite them.

## Editing notes

Choose **Note** (N) in a project laid out as rows of bars or as loops, such as either Spring Tide. Click a bar to select it. The panel names its pitch when height selects one from the instrument's scale or chord list.

| Drag | Changes |
|---|---|
| Top edge | Pitch |
| Right edge | Length |
| Left edge | Start, keeping the end |
| Middle | Position and pitch together |
| Empty space in a row | Adds a note |

With a note selected, Up and Down change pitch, Left and Right move it, and Shift with Left or Right changes its length. Comma and Period select the previous and next note. Delete removes it. X adds a note at the cursor. Alt with the arrows moves only the cursor. Escape cancels a drag. Right-click opens a menu.

Shoal moves the `!` start marker, the release action and the instrument's anchor with the bar. Notes that release need one free step after them, so a drag stops at the last length that fits. The shaded band shows how tall the row's bars can be. A row must keep at least one note. Each edit is one undo entry and works while playing.

A row counts as notes when an instrument's fish starts facing east and every painted shape in its path is a plain bar standing on that row with `!` in its first cell. A loop counts when its way round has no jumps, mirrors or choices. Other grids are left alone. Use Pen and Glyph there.

## Recreate Geometry

Choose Grid setup. Enter `5 1 0 0 120 4 0.125` and Apply. The fields give width, height, wrap flags, BPM, subdivisions and gain. The box then shows four more that may be left off: travel, seed, arithmetic, and the size of the shared room from 0 to 1. Fit the grid. Starting at the left, use 1 X, Right X, Right 2 X, Right ] X. Choose Glyph and select the colon, apply, move right and place @. Stop then Event should reach frame 6000. Step executes the colon. Trace shows the stack change.

## Recreate Orientation

On a new project use Grid setup with `3 2 1 1 120 4 0.125`. Choose green then Fill. On (0,0) and (2,0) apply Act with its initial Push depth definition. Place @ on (1,0) and (2,1). In Fish select South and enter `2 0 1/1` then click (2,0). Event executes both fish. The last two pushes have values 3 and 2. Fish fields accept an ID, instrument ID (zero unbound), duration multiplier, then optional space-separated starting stack values.

The four bundled examples are conformance tests. They are silent or nearly silent. For sustained playback, include explicit waits. A fish crossing white cells with no wait will suspend at the instruction limit.

## Selection

Click Select and drag a rectangle or click its opposite corners. Move the cursor with arrows and choose Move or Copy to set the destination top-left corner. Turn (R) rotates the selection clockwise and Flip (M) mirrors its columns. Move, Turn and Flip relocate anchored definitions and authored starts. Copy duplicates cell layers and retains shared action references.

## Nest and play

Inspect a painted cell, then choose Nest. Select New instrument or an existing definition. The upper field holds the ID and name. Anchor here associates the instrument with the current body. Use Apply after editing the expression. On the canvas choose a rectangle or use left and right arrows to select its text. Type a new subtree into the lower field and press Replace. Drag an input onto another, then choose a placement action. Apply commits the candidate as one undo entry.

Use Fish to assign the definition by ID, then Glyph to place ! on the start and . on another cell along its path. The gate starts low and ! raises it. A graph that ignores gate may keep sounding after release. Begin with low gain. A release differs from termination, which fades the whole voice. Panic silences and resets the transport.

Changes to paint, instructions, BPM and expressions can be applied while playing. Starting positions and grid dimensions require Stop. Play → Keep the Grid as It Is Now copies the runtime paint back into the document. Save writes authored state.

## Access and recording

Command or Control + K opens the command palette. Edit → Assign Shortcut lets you assign a letter, with Escape to cancel. T toggles recent trails. File offers indexed monochrome, reduced motion and scale. The canvas description follows the selected cell. In Trace enter a fish ID and Apply, or zero for all. Right-click a start to inspect that fish. The third Look field chooses the fish by ID.

Grid also accepts travel as a fraction, seed and arithmetic mode after gain. For example, append `1/4 1 checked` to charge a quarter unit for travel. File → Export Recorded Run saves the starting project and a timeline of accepted live edits. Use the CLI replay flag and the same sample rate. A new run replaces the previous recording. Debug edits between phases are outside the sample-level replay contract.

## Playback and debugging in 0.1.1

Stop, then choose Shoal → Settings → Playback reserve. Two blocks follows the device size. The 32 ms, 128 ms and 500 ms options increase pre-rendering to tolerate delays but increase the time until a live edit is heard. They are minimums rounded up to a control boundary. The status bar distinguishes consumed and rendered frames. The inspector uses the most recent published state at or before the consumed position. Panic always flushes buffered sound.

Use Play → Retry Selected Fish after correcting a recoverable fault. The command retries the pending phase with a fresh budget. A captured instruction does not change when its cell is repainted. Use Stop to start again from edited source when recovery needs a new initial state.

In Nest, painted bodies appear beneath the tree. Drag a body to an argument or select a node and click a body. The menu can replace the argument with a live anchor or copy the value as a number. Use 1–9 for the visible bodies and Page Up / Page Down for more. Placement actions update the draft. Apply commits. A red outline during a drag indicates an invalid replacement.

## Editing a sound in 0.1.2

![Selecting the oscillator frequency](Nest-preview.png)

Open Crosscurrent and choose Nest. Click **440 Hz** to highlight its source. Drag the slider to change the draft or type an exact value and press Return in the value field. With the canvas focused, press Up to select the oscillator. Choose **Wrap** (W) and pick a processor to keep the oscillator as its input. **Choose operator** (I or right-click) replaces the selection.

Use Down to enter a child, **Focus** (Z) to enlarge a subtree, **Parent** to back out and **Show all** to restore the full diagram. Moving the caret in valid source selects the corresponding card. A syntax error disables Apply and leaves the last valid diagram visible. **Revert** reloads the saved definition. **Apply instrument** commits the draft.

## Placing branches in Nest

![Choosing a destination in Crosscurrent](Placement.png)

1. Drag the **wave** header onto **env**, or select **wave**, click **Pick up** (P) and select **env**. Use the arrow keys to select either branch. The orange border marks the source.
2. Hover over each available action to preview its result. The expression still shows your current draft. Invalid operations are disabled, including moves into descendants and edits that break references.
3. Choose an action to update the draft. Escape cancels a pending placement. Outside placement, Escape discards the draft. **Apply instrument** commits the draft in one undo step.

| Action | Key | Result |
| --- | --- | --- |
| Swap | S | Exchange the branches and preserve their IDs. |
| Move here | R | Replace the target with the source. Leave zero in the original slot. |
| Mix here | M | Append the source to a mixer or wrap the target and source in a new mixer. Leave zero in the original slot. |

For Crosscurrent, try Swap first. Move and Mix put zero into a multiplier in this example, silencing its output until you change that zero to 1. The mixer accepts up to 16 inputs.
