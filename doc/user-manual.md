# DrumKick User Manual

DrumKick is a drum practice and timing monitor for Android, Linux and Windows. It listens to MIDI drum hits, plots them on a scrolling timeline with a metronome and practice grid, and measures how tightly you played against the beat or an active practice pattern. DrumKick does not synthesize drum sounds; it plays metronome or pattern clicks while you play an electronic drum kit or MIDI pads.

This manual describes DrumKick **v0.2.3**. The screenshots use the default kit with `Samples/lesson_1.drumsess` and `Samples/pattern_1.drumpat` loaded.

> **Quick start:** choose a files folder, connect a MIDI input, set the BPM, press **Start**, and play. Press **Stop** to freeze the take for inspection, then open **Session** to save it.

## Main screen

![DrumKick main screen with the sample session and pattern loaded](images/main-screen.png)

*Main screen with `lesson_1.drumsess` and `pattern_1.drumpat` loaded.*

The main screen has four horizontal regions:

- **Top bar:** branding, version, tempo, metronome, transport, editors and options.
- **Status row:** MIDI input state, loaded session, active pattern and live timing summary.
- **Drum lanes:** one row per enabled drum in the current kit, in kit-editor order.
- **Timeline graph:** MIDI hits, metronome grid, pattern overlay, markers, timing bars and statistics.

### Top bar controls

| Control | Function |
| --- | --- |
| **DrumKick logo / v0.2.3** | Application identity and current version. |
| **BPM** | Tempo slider with numeric field. Range `40–240 BPM`, step `1 BPM`. Changes update the grid and metronome immediately and are saved. |
| **Metronome button** | Cycles through `Off`, `On`, `Bar` and `Pattern`. The current mode is shown on the button. |
| **Beat dots** | One dot per beat in the current meter. The active beat pulses; beat 1 uses a distinct red-orange color. |
| **Start / Stop** | Starts a fresh take or stops and freezes the current take. Starting clears the previous take's hits and markers. Highlighted as the primary action. |
| **Session** | Opens the session dialog for load, save, save-as and clear. Disabled while a take is running. |
| **Pattern** | Opens the full-screen pattern editor. Disabled while a take is running. |
| **Kit** | Opens the full-screen drum kit editor. Disabled while a take is running. |
| **SIM** | Toggles replay of the loaded session's note timing while a take is running. |
| **Exit** | Closes the application. |
| **Options (hamburger)** | Opens the options dialog. Not available while the pattern or kit editor is open. |

### Status row

The status row is split into four columns:

- **MIDI status:** detected MIDI input, or a prompt to connect a drum kit. Warnings are appended for unknown audio latency, variable Bluetooth audio latency and variable Bluetooth MIDI latency.
- **Session:** loaded session file name, or `none`. Starting a new take returns this label to `none`.
- **Pattern:** active pattern name, `unsaved *` for a modified pattern without a file, or `none`. An asterisk marks unsaved changes.
- **Timing:** `Metronome timing: stopped` while stopped; during a take it shows `Hit`, `Mean`, `Cons`, `n` and latency compensation (`comp`), for example `Hit +15 ms  Mean -7 ms  Cons 26 ms  n=23  comp 52 ms`.

### Metronome modes

| Mode | Behavior |
| --- | --- |
| **Off** | No click. Timing feedback is still recorded when a pattern is active because pattern events are matched from the timeline. |
| **On** | Clicks on every beat. Beat 1 uses a higher tone (`1760 Hz`) than the other beats (`1100 Hz`). |
| **Bar** | Clicks only on beat 1 of each bar. |
| **Pattern** | Clicks on every step used by the active pattern, using one uniform tone. Requires pattern hits on enabled kit drums. |

The metronome mode is persisted in settings.

### Playing a take

1. Connect a MIDI drum kit or pads over USB or Bluetooth. The left status text shows the detected input and any latency warnings.
2. Set the BPM and, if needed, change the signature (`4/4` or `3/4`), grid or time axis in **Options**.
3. Load a pattern if you want pattern-guided practice.
4. Press **Start**. The button changes to **Stop**, a fresh take begins and the timeline follows the live cursor.
5. Play along. Hits appear on the matching drum lane; with a pattern active, expected steps are drawn as crosses and timing feedback is calculated against the pattern.
6. Press **Stop** to freeze the take and fit the recorded content to the graph. The take can then be inspected, panned, zoomed and annotated with markers.

## Running take

![Live take in progress with pattern overlay and timing feedback](images/running-take.png)

*A running take with the sample pattern active.*

While a take is running:

- The transport button reads **Stop**; **Session**, **Pattern** and **Kit** are disabled.
- The timeline scrolls with the live cursor at the right edge of the recording position.
- Incoming hits are drawn as colored dots on their lanes. Pattern-matched hits also get a vertical timing bar whose length represents the timing error.
- The active pattern is tiled across the graph as crosses in each drum lane.
- A live **Consistency** bar grows to the right of the cursor and a **mean** bar grows left or right depending on the sign of the average offset.
- The timing column shows the latest hit offset (`Hit`), average offset (`Mean`), consistency (`Cons`, standard deviation of offsets in milliseconds), sample count (`n`) and output latency compensation (`comp`). The live statistics use a rolling five-second window.
- The beat dots and metronome button show the current playback position and mode.

Latency compensation combines the audio device's reported output latency with **Audio trim**. The status shows `comp ?` when latency is unknown and trim is zero, and `comp ~N ms?` when the device reports unknown or Bluetooth-variable latency. **MIDI delay** is subtracted from incoming MIDI timestamps to compensate late MIDI input.

## Timeline graph and timing feedback

### Drum lanes and colors

Each row corresponds to an enabled drum. Drum families use consistent colors:

| Drum family | Color |
| --- | --- |
| Kick | Red |
| Snare | Orange |
| Hi-hat | Yellow |
| Toms | Blue |
| Cymbals | Purple |
| Other / unmapped note | Gray |

Pattern overlay crosses use a darker shade of the same drum color. Plain hits use a filled dot; pattern-matched hits while running use a dot plus a vertical timing bar.

### Grid and axis

- The grid is built on a high-resolution `1/48` note grid (`12` steps per beat).
- **Grid** offers `1/4` (12 steps), `1/4T` (8), `1/8` (6), `1/8T` (4), `1/16` (3) and `1/16T` (2). `T` marks triplets. The active grid controls timeline subdivisions, pattern snapping and pattern clicks.
- The grid is selectable in **Options > Timing > Grid** or in the pattern editor's **Grid** button, and is shared between both views and persisted.
- **Time axis** switches the timeline labels between **Bars** (`1`, `2`, `3`, …) and **Secs** (seconds).
- Bars are drawn as brighter solid lines, quarter-note beats as solid lines, and grid subdivisions as dotted lines.

### Pattern overlay and matching

When a pattern is active it loops from the start of the take. Pattern length is rounded up to whole bars, so an empty pattern still loops one bar. Only hits for enabled kit drums drive the overlay, pattern clicks and timing feedback; hits for disabled drums remain stored in the pattern and reappear when the drum is enabled again.

While running with a pattern:

- Each incoming note is matched to the nearest unused pattern event for the same drum within `±100 ms`.
- Each pattern event can be matched once per loop.
- Incoming hits without a nearby pattern event are recorded as hits and counted as **extra** in the stopped statistics.

### Timing classes

| Class | Offset | Live / stopped color |
| --- | --- | --- |
| **Perfect** | `< 12 ms` | Green |
| **Good** | `12–24.9 ms` | Yellow-green |
| **Ok** | `25–39.9 ms` | Amber |
| **Bad** | `40–100 ms` | Red |
| **Missed** | `> 100 ms` | Red |

A vertical timing bar's height scales with the absolute error up to `100 ms` (capped at 70% of the lane height). Early hits draw the bar downward; late hits draw it upward.

### Stopped view

When a take is stopped:

- Hits are plain filled dots unless a pattern is active. With an active pattern, matched hits are colored by timing class and get error bars; unmatched expected events are drawn as red hollow circles (**missed**), and hits with no expected event are drawn as orange hollow circles (**extra**).
- Consecutive hits on the same lane display interval labels. In **Bars** mode the interval is shown in beats; in **Secs** mode it is shown in seconds.
- With a pattern active, each bar that contains expected/matched events shows a statistics box with `min`/`max` offset, `cons` (consistency), `mean` offset, `missed` and `extra` counts. A second summary box covers each full pattern repetition.
- Expected events later than the last recorded hit are not counted as missed.

### Markers and intervals

Markers are available on the stopped main graph and in the pattern editor:

- Tap the graph background to add a marker. On the main graph, tapping near a hit uses that hit's time; otherwise the position snaps to the active grid when close enough. Pattern markers snap to the active pattern grid.
- Tap a marker line to select it. Up to two markers can be selected; the interval between a selected pair is displayed separately in the selected color.
- Intervals between adjacent markers are also displayed automatically along the axis.
- Tap a marker label to open **Edit marker**: change the label, **OK**, **Delete**, **Delete before**, **Delete after** or **Cancel**. **Delete before** and **Delete after** also remove hits on that side of the marker; deleting the marker itself leaves hits intact.
- New markers receive sequential labels `M1`, `M2`, …; an empty label falls back to `M`.

### Pan, zoom and keyboard

- **Touch:** two-finger pinch to zoom. The stopped main graph pans with a horizontal drag (movement beyond a small threshold); a tap still adds a marker.
- **Mouse/touchpad:** pinch or magnify to zoom. On Linux, the mouse wheel zooms directly; on other desktop builds use `Ctrl`/`Cmd` + wheel.
- **Keyboard:** `+` / `=` zooms in, `-` zooms out, and `Ctrl`/`Cmd` + `0` resets zoom. The pattern editor is targeted when open; otherwise the main graph is targeted. Shortcuts are ignored while a modal dialog is open.
- Zoom range is `0.5–120 s` of visible time; the last zoom level is saved after it settles.
- On Android, **Back** dismisses an open modal dialog first, then closes the pattern or kit editor, then exits.

## Sessions

![Session dialog](images/session-menu.png)

*The Session dialog.*

The **Session** dialog manages recorded takes:

| Button | Function |
| --- | --- |
| **Load** | Opens the file picker for `.drumsess` files in the `Sessions` folder. Loading stops a running take, restores BPM, meter and time-axis mode, fits the take and active pattern, and shows the take in the stopped view. |
| **Save** | Writes to the current session file, or opens **Save As** if no file is associated yet. Highlighted as the primary button. |
| **Save As** | Prompts for a new `.drumsess` file name (prefilled with a timestamp). |
| **Clear** | Removes all hits and markers from the graph, detaches the current session file and clears the last-read session reference. |
| **Close** | Returns to the main screen. Tapping outside the dialog also closes it. |

A session file stores BPM, meter (`3` or `4`), bar-axis mode, note hits with times relative to the take origin, and markers. Starting a new take clears the previous take's hits and markers and resets the session label to `none` before recording.

### File picker

Opening or saving a file uses the in-app picker when the library folder is set:

- The list shows matching files from the `Sessions`, `Patterns` or `Kits` subfolder.
- **Open** / **Save** confirms the selected item; double-tapping a row also opens or saves it.
- **Other Location...** opens the platform picker (Android system document picker or the desktop native file dialog) to choose a file outside the current folder.
- In save mode a file-name field is shown, prefilled with a timestamp and the correct extension. The expected extension is appended automatically if omitted; empty names and names containing `/` or `\` are rejected.
- **Cancel** dismisses the picker without changes.

## Patterns

![Pattern editor with pattern_1.drumpat loaded](images/pattern-editor.png)

*Pattern editor with `pattern_1.drumpat` loaded; the title reads `Pattern: pattern_1.drumpat`.*

Open the pattern editor with **Pattern**. It is a full-screen, fixed-view overlay for a looping practice pattern. The title shows `Pattern: <file>` when a pattern file is loaded; an asterisk marks unsaved changes. Without a current file, a modified pattern shows `Pattern *`.

### Pattern grid

- The pattern is edited on a `1/48` note grid with `12` steps per beat (`48` steps per 4/4 bar).
- **Grid** selects `1/4`, `1/4T`, `1/8`, `1/8T`, `1/16` or `1/16T`.
- Changing the grid changes snapping and grid lines without removing existing hits; hits placed on other grids are preserved.
- The pattern loops automatically. Its length is rounded up to whole bars, so an empty pattern loops one bar.

### Editing a pattern

- Tap a drum lane to add a hit at the snapped grid step, or tap an existing hit to remove it. Hit detection uses a small pixel tolerance around placed hits.
- Tap an empty area of the graph to add a marker at the snapped active-grid position.
- Tap a marker line to select it; select two markers to show their interval. Tap a marker label to open the marker editor (rename, delete, delete before/after).
- Pinch, mouse-wheel/magnify and `+`/`-` zoom the pattern view; `Ctrl`/`Cmd` + `0` fits the pattern back to the full loop.
- Clearing or editing marks the pattern dirty; the main screen shows the active pattern name or `unsaved *`.

### Pattern buttons

| Button | Function |
| --- | --- |
| **Import Session** | Opens a `.drumsess` session and converts its notes into pattern steps, snapped to the current grid. The imported pattern has no file association yet and is marked unsaved. |
| **Load** | Opens a `.drumpat` file from the `Patterns` folder. Version 1 patterns are migrated to the current 1/48 step grid. |
| **Save** | Saves to the current pattern file, or prompts with **Save As** if none is associated. |
| **Save As** | Saves to a new `.drumpat` file name (timestamp prefilled). |
| **Grid** | Chooses the editing/snapping grid. |
| **Clear** | Removes all pattern hits and markers and marks the pattern dirty. |
| **Done** | Returns to the main screen. |

Hits belonging to currently disabled kit drums stay in the pattern file but are hidden and ignored for clicks/matching until that drum is enabled again.

## Drum kit

![Drum kit editor](images/kit-editor.png)

*The drum kit editor with the default kit.*

Open the kit editor with **Kit**. Changes apply to the main graph, pattern editor and pattern overlay immediately and are persisted.

Each row is one drum:

| Control | Function |
| --- | --- |
| **Checkbox** | Enables or disables the drum. Disabled drums are hidden from the graph and pattern editor; their notes and pattern hits are retained. |
| **Drag handle** | Drag vertically to reorder lanes. Order is saved. |
| **Name** | Drum name from the built-in catalog. |
| **Note NN** | Tap to edit the MIDI note directly. Enter a number `0–127` and press Enter; Escape cancels. Notes already assigned to another drum are rejected. |
| **Learn** | Arms MIDI learn (`Press pad...`); the next incoming MIDI note is assigned to this drum. Duplicate notes are rejected while learning stays armed; tap **Learn** again to cancel. |
| **X** | Removes the drum from the kit. |
| **+** | Opens the catalog menu. Entries already in the kit are omitted; entries whose default note is already in use are disabled. The menu is grouped into Drums, Hi-Hat and Cymbals. |

Top buttons: **+** (add drum), **Load** (open a `.drumkit` file from `Kits`), **Save** (write a `.drumkit` file) and **Done** (return to the main screen). The status line below the bar shows reorder/learn instructions and action feedback.

### Built-in drum catalog

| Category | Drums (default MIDI note) |
| --- | --- |
| **Drums** | Kick (36), Snare Head (38), Snare Rim (40), Snare Cross Stick (37), Snare Brush (23), High Tom (50), Mid Tom (47), Low Tom (45), Floor Tom (43) |
| **Hi-Hat** | Closed Bow (42), Closed Edge (22), Open Bow (46), Open Edge (26), Pedal (44) |
| **Cymbals** | Crash 1 Bow (49), Crash 1 Edge (55), Crash 1 Bell (54), Crash 2 Bow (57), Crash 2 Edge (52), Crash 2 Bell (56), Ride Bow (51), Ride Edge (59), Ride Bell (53) |

The default kit contains, in lane order: Ride Bow (51), Hi-Hat Open Bow (46), Crash 1 Bow (49), Hi-Hat Pedal (44), High Tom (50), Low Tom (45), Floor Tom (43), Hi-Hat Closed Bow (42), Snare Head (38), Kick (36).

## Options

![Options dialog](images/options.png)

*The Options dialog with Timing, Files, Audio & MIDI and Reset sections.*

Open Options with the hamburger button at the top right. Options are grouped into four sections:

| Section | Control | Function |
| --- | --- | --- |
| **Timing** | `Signature: 4/4` / `Signature: 3/4` | Toggles the meter between 4/4 and 3/4. Updates beat dots, bars and grid; saved and stored in sessions. |
| **Timing** | `Time axis: Bars` / `Time axis: Secs` | Toggles timeline labels between bars and seconds. Saved and stored in sessions. |
| **Timing** | `Grid: 1/4` … `Grid: 1/16T` | Selects the timeline and pattern grid from `1/4`, `1/4T`, `1/8`, `1/8T`, `1/16` or `1/16T`. Saved. |
| **Files** | Folder label | Shows the current files folder. On Android it also notes that only the selected folder is accessible. |
| **Files** | **Change Files Folder...** | Selects a new library folder. DrumKick creates/uses `Sessions`, `Patterns` and `Kits` subfolders inside it. |
| **Audio & MIDI** | **Audio trim** | Adjusts output latency compensation from `-100 ms` to `+300 ms` (step `1 ms`). |
| **Audio & MIDI** | **MIDI delay** | Adjusts the timestamp correction for late MIDI input from `0 ms` to `100 ms` (step `1 ms`). |
| **Reset** | **Factory Reset** | Asks for confirmation, then restores default settings and kit (120 BPM, 4/4, bars axis, 1/16 grid, metronome off, SIM off, default zoom, zero audio/MIDI offsets), detaches the loaded session file and clears the saved Android MIDI device. Files are not deleted. |
| **Reset** | **Close** | Closes Options. Tapping outside the dialog also closes it. |

### Files and folders

DrumKick stores sessions, patterns and kits in three subfolders under one library folder:

- `Sessions/` for `.drumsess` files
- `Patterns/` for `.drumpat` files
- `Kits/` for `.drumkit` files

On first use, Android asks you to pick a folder (for example `Documents/DrumKit`); Android grants access only to that tree. Desktop uses `Documents/DrumKit` by default, or lets you choose another folder. When a folder is first initialized, DrumKick copies the bundled sample files `lesson_1.drumsess` and `pattern_1.drumpat` into it if they do not already exist. The folder can be changed later from **Options > Files**.

## Sample files

| File | Open from | Contents |
| --- | --- | --- |
| `lesson_1.drumsess` | **Session > Load** | Recorded take at 90 BPM in 4/4, with markers `M1` at the start and `M2` at the end. |
| `pattern_1.drumpat` | **Pattern > Load** | Four-bar practice pattern for the default kit, including a tom fill and an `M4` marker. |

These files are in the `Samples` folder of the repository and are also copied into a newly selected library folder on first setup.

## File formats

All three formats are JSON with a `format` field used for validation.

### `.drumsess` — `DrumKickSession` version 1

```json
{
  "format": "DrumKickSession",
  "version": 1,
  "bpm": 90.0,
  "meter": 4,
  "barsMode": true,
  "notes": [ { "note": 36, "time": 0.0 } ],
  "markers": [ { "time": 0.0, "label": "M1" } ]
}
```

`time` values are milliseconds relative to the take origin. `meter` is `3` or `4`. Loading clamps BPM to `40–240` and fits the take to the graph.

### `.drumpat` — `DrumKickPattern` version 2

```json
{
  "format": "DrumKickPattern",
  "version": 2,
  "hits": [ { "note": 36, "step": 0 } ],
  "markers": [ { "step": 48.0, "label": "M2" } ]
}
```

`step` is counted on the `1/48` note grid (`12` steps per beat). Version 1 pattern files are migrated automatically by scaling steps and marker positions by 3. Malformed or out-of-range entries are skipped; duplicate note/step cells are collapsed.

### `.drumkit` — `DrumKickKit` version 1

```json
{
  "format": "DrumKickKit",
  "version": 1,
  "drums": [
    { "id": "kick", "name": "Kick", "note": 36, "enabled": true }
  ]
}
```

Kit import is tolerant: drums are resolved from the catalog by id and then by name, invalid notes and duplicate ids/notes are skipped, and legacy drum ids are migrated or dropped. `enabled` accepts JSON booleans/numbers as well as string forms such as `"0"` or `"false"`.

## Saved settings

DrumKick persists the following between launches: BPM, meter, time-axis mode, grid quantum, zoom level, metronome mode, kit definition, audio trim, MIDI delay, selected files folder, last pattern content and file reference, and last-read session reference. Zoom is saved only after it has been stable for about half a second.
