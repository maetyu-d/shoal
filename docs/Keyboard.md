# Editing a program

Click the canvas to focus it. Right-click a cell to inspect it. The outlined arrow marks an authored start. A filled arrow marks a running fish. A corner square marks an action.

* Space plays or pauses. Shift+Space stops. F12 panics. Mute leaves the clock running.
* Return advances one phase. Shift+Return completes a timestamp and advances toward the next event. Stop before stepping out of playback.
* Arrows move the cursor. X applies the current tool. For a keyboard rectangle press X at each corner. Dragging a brush makes a single undo entry.
* P selects Pen. 1 through 6 set hue. Brackets lower or raise the level. G opens Glyph. F opens Fish. Escape returns to inspection. H toggles the panel.
* WASD pans. Minus and equals change zoom. File → Fit grid resets the view. In Trace, the wheel scrolls recent events.
* Use Tab to traverse controls. Command or Control plus Return submits a text field. Escape cancels its candidate. Standard S, Shift+S, O, Z and Shift+Z shortcuts with Command or Control save, save as, open, undo and redo.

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
* **Fit** (0) shows the whole grid.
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

Double-click a bar to return it to its usual size, or choose File → Reset panel sizes for all of them. You can also Tab to a bar and use the arrow keys. Shoal remembers the sizes when you quit. The Panel button (H) hides the side panel. Below 1050 pixels wide the window starts with it hidden.

## Sounds on the grid

Choose **File → Put sounds on the grid** to lay every instrument out in ordinary cells beside the notes. Spring Tide opens this way. Each row is one operator, indented under the one it feeds. Numbers are white boxes. A small coloured square is an input that continues on a row below.

With **Look** or **Note** chosen:

| Do this | Result |
|---|---|
| Drag a number up or down | Changes it. Hold Shift for fine steps |
| Comma or Period | Steps the number under the cursor |
| Drag a sound's title | Moves the sound |
| Double-click | Opens that operator or number in Nest |

One drag is one undo entry and works while playing. Scroll to zoom toward the pointer. Words appear in cells from 9 pixels wide.

**Fish can play a sound.** Send one across a number and place **Act → Change the number here** on it. `tune [4, 50, 78]` adds 4 each time and returns to 50 after 78. **Act → Jump to a cell** (`jump [0, 5]`) sends the fish back for another pass. Changed numbers turn yellow. They last until Stop and are never written into the project. Grey numbers, such as the size of a delay, cannot change while sounding.

Where there is no room the grid grows past an edge that does not wrap, behind two black lines, so fish keep their old paths. A grid that wraps both ways cannot grow. **File → Take sounds off the grid** removes the display and keeps the sounds.

## Editing notes

Choose **Note** (N) in a project laid out as rows of bars, such as Spring Tide. Click a bar to select it. The panel names its pitch when height selects one from the instrument's scale or chord list.

| Drag | Changes |
|---|---|
| Top edge | Pitch |
| Right edge | Length |
| Left edge | Start, keeping the end |
| Middle | Position and pitch together |
| Empty space in a row | Adds a note |

With a note selected, Up and Down change pitch, Left and Right move it, and Shift with Left or Right changes its length. Comma and Period select the previous and next note. Delete removes it. X adds a note at the cursor. Alt with the arrows moves only the cursor. Escape cancels a drag. Right-click opens a menu.

Shoal moves the `!` start marker, the release action and the instrument's anchor with the bar. Notes that release need one free step after them, so a drag stops at the last length that fits. The shaded band shows how tall the row's bars can be. A row must keep at least one note. Each edit is one undo entry and works while playing.

A row counts as notes when an instrument's fish starts facing east and every painted shape in its path is a plain bar standing on that row with `!` in its first cell. Other grids are left alone. Use Pen and Glyph there.

## Recreate Geometry

Choose Grid setup. Enter `5 1 0 0 120 4 0.125` and Apply. The fields give width, height, wrap flags, BPM, subdivisions and gain. Fit the grid. Starting at the left, use 1 X, Right X, Right 2 X, Right ] X. Choose Glyph and select the colon, apply, move right and place @. Stop then Event should reach frame 6000. Step executes the colon. Trace shows the stack change.

## Recreate Orientation

On a new project use Grid setup with `3 2 1 1 120 4 0.125`. Choose green then Fill. On (0,0) and (2,0) apply Act with its initial Push depth definition. Place @ on (1,0) and (2,1). In Fish select South and enter `2 0 1/1` then click (2,0). Event executes both fish. The last two pushes have values 3 and 2. Fish fields accept an ID, instrument ID (zero unbound), duration multiplier, then optional space-separated starting stack values.

The four bundled examples are conformance tests. They are silent or nearly silent. For sustained playback, include explicit waits. A fish crossing white cells with no wait will suspend at the instruction limit.

## Selection

Click Select and drag a rectangle or click its opposite corners. Move the cursor with arrows and choose Move or Copy to set the destination top-left corner. Turn (R) rotates the selection clockwise and Flip (M) mirrors its columns. Move, Turn and Flip relocate anchored definitions and authored starts. Copy duplicates cell layers and retains shared action references.

## Nest and play

Inspect a painted cell, then choose Nest. Select New instrument or an existing definition. The upper field holds the ID and name. Anchor here associates the instrument with the current body. Use Apply after editing the expression. On the canvas choose a rectangle or use left and right arrows to select its text. Type a new subtree into the lower field and press Replace. Drag an input onto another, then choose a placement action. Apply commits the candidate as one undo entry.

Use Fish to assign the definition by ID, then Glyph to place ! on the start and . on another cell along its path. The gate starts low and ! raises it. A graph that ignores gate may keep sounding after release. Begin with low gain. A release differs from termination, which fades the whole voice. Panic silences and resets the transport.

Changes to paint, instructions, BPM and expressions can be applied while playing. Starting positions and grid dimensions require Stop. File → Capture current grid copies the runtime paint back into the document. Save writes authored state.

## Access and recording

Command or Control + K opens the command palette. File → Assign shortcut lets you assign a letter, with Escape to cancel. T toggles recent trails. File offers indexed monochrome, reduced motion and scale. The canvas description follows the selected cell. In Trace enter a fish ID and Apply, or zero for all. Right-click a start to inspect that fish. The third Look field chooses the fish by ID.

Grid also accepts travel as a fraction, seed and arithmetic mode after gain. For example, append `1/4 1 checked` to charge a quarter unit for travel. File → Export recorded run saves the starting project and a timeline of accepted live edits. Use the CLI replay flag and the same sample rate. A new run replaces the previous recording. Debug edits between phases are outside the sample-level replay contract.

## Playback and debugging in 0.1.1

Stop, then choose File → Playback reserve. Two blocks follows the device size. The 32 ms, 128 ms and 500 ms options increase pre-rendering to tolerate delays but increase the time until a live edit is heard. They are minimums rounded up to a control boundary. The status bar distinguishes consumed and rendered frames. The inspector uses the most recent published state at or before the consumed position. Panic always flushes buffered sound.

Use File → Retry selected suspended fish after correcting a recoverable fault. The command retries the pending phase with a fresh budget. A captured instruction does not change when its cell is repainted. Use Stop to start again from edited source when recovery needs a new initial state.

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
