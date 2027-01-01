# DrumKick User Manual

DrumKick is a drum practice and timing monitor. It listens to MIDI drum hits, plots them on a timeline and metronome grid, and shows how tightly you played. It does not generate drum sounds; it plays metronome/pattern clicks while you play your drum kit or MIDI pads.

The screenshots in this manual were captured on a phone with `Samples/lesson_1.drumsess` and `Samples/pattern_1.drumpat` loaded.

## Main screen

![DrumKick main screen with a session and pattern loaded](images/main-screen.png)

The main screen is the live timeline:

- Left column: enabled drums in the current kit.
- Graph: MIDI hits, the metronome grid and any pattern overlay.
- Top bar: transport, tempo, metronome mode and navigation.
- Status row: MIDI input, loaded session/pattern names and timing status.

### Top bar controls

| Control | What it does |
| --- | --- |
| **BPM** slider and number box | Sets the tempo from 40 to 240 BPM. |
| **Metronome button** | Cycles through `Off`, `On`, `Bar` and `Pattern`. |
| **Beat dots** | Show the current beat within the bar. |
| **Start / Stop** | Starts a fresh take or stops and freezes the take. Starting clears the previous take's hits and markers. |
| **Session** | Opens the session menu to load, save or clear recorded takes. |
| **Pattern** | Opens the pattern editor. |
| **Grid** | Selects the timeline/editor grid: `1/4`, `1/4T`, `1/8`, `1/8T`, `1/16` or `1/16T`. `T` marks triplets. |
| **Kit** | Opens the drum kit editor. |
| **SIM** | When on, plays the loaded session's note timing while running. Useful for trying a session without a drum kit. |
| **Exit** | Closes DrumKick. |
| **Menu button** | Opens options: meter, axis mode and reset. |

### Metronome modes

- **Off**: no click.
- **On**: clicks on every beat.
- **Bar**: clicks only on the first beat of each bar.
- **Pattern**: clicks on every step used by the active pattern.

### Playing and recording

1. Connect a MIDI drum kit or pads over USB or Bluetooth. The status text on the left shows the detected MIDI input.
2. Set the BPM and, if needed, change the meter in the menu (4/4 or 3/4).
3. Press **Start**. The button changes to **Stop** and a new take begins.
4. Play along. Hits appear on the matching drum lane, with timing markers when a pattern is active.

Zoom the timeline with a two-finger touchscreen pinch, Linux touchpad scroll, `+`/`-`, or `Ctrl`/`Cmd` + `+`/`-`. `Ctrl`/`Cmd` + `0` resets the zoom.
5. Press **Stop** to freeze the take. You can then inspect, zoom and add markers.
6. Open **Session** to save the take.

## Running take

![Main screen while a take is running](images/running-take.png)

While a take is running, the main screen becomes a live view:

- The **Start** button changes to **Stop**.
- The timeline scrolls with the live cursor at the right.
- Incoming hits appear on their drum lanes with colored timing bars.
- The active pattern overlay shows expected steps as crosses.
- The graph displays the live **consistency** score as the primary bar, with **mean** offset below it.
- The status row shows the latest hit offset, mean, consistency, hit count and latency compensation, for example `Hit -16 ms  Mean -8 ms  Cons 9 ms  n=24  comp 40 ms`.
- The beat dots and metronome indicator show the current playback position.

Press **Stop** to freeze the take and inspect the bar statistics before saving it as a session.

## Sessions

![Session menu](images/session-menu.png)

The Session dialog manages recorded takes:

- **Load**: open a `.drumsess` file, for example `Samples/lesson_1.drumsess`.
- **Save**: overwrite the current session file.
- **Save As**: choose a new file name.
- **Clear**: remove the take's hits and markers.
- **Close**: return to the main screen.

A session stores the take at its recorded BPM, meter, bar display mode, hits and markers. Loading a session stops playback and fits the take to the graph.

On Android, the file chooser opens the app's sessions folder by default. On desktop, the native file dialog is used.

## Patterns

![Pattern editor with pattern_1.drumpat loaded](images/pattern-editor.png)

Open the pattern editor with **Pattern**. It is a looping practice pattern laid out in 1/16-note steps, one bar per line across the timeline. Use **Grid** to choose `1/4`, `1/4T`, `1/8`, `1/8T`, `1/16` or `1/16T`; hits already placed on any grid are kept.

### Editing a pattern

- Tap a drum lane to add a hit at the active grid step, or tap an existing hit to remove it.
- Tap an empty area of the graph to add a marker at the snapped active-grid position.
- Tap a marker line to select it. Select two markers to show the interval between them.
- Tap a marker label to rename it or use **Delete**, **Delete before** or **Delete after**.

### Pattern buttons

- **Import Session**: converts the notes of a `.drumsess` session into pattern steps.
- **Load**: open a `.drumpat` file, for example `Samples/pattern_1.drumpat`.
- **Save**: save changes to the current pattern file.
- **Save As**: save to a new `.drumpat` file.
- **Grid**: choose the editing and snapping grid (`1/4`, `1/4T`, `1/8`, `1/8T`, `1/16` or `1/16T`).
- **Clear**: remove all pattern hits and markers.
- **Done**: return to the main screen.

When a pattern is active, the main graph shows its overlay as crosses. While running, DrumKick matches your hits against the pattern and shows timing feedback.

Patterns loop automatically. Their length is rounded up to whole bars, so an empty pattern loops one bar.

## Drum kit

![Drum kit editor](images/kit-editor.png)

Open the kit editor with **Kit**. Each row is one drum:

- **Checkbox**: enable or disable the drum. Disabled drums are hidden from the graph and pattern editor.
- **Drag handle**: reorder the lanes.
- **Name**: drum name from the built-in catalog.
- **Note**: tap to edit the MIDI note number directly.
- **Learn**: arm learning, then hit a pad to assign its MIDI note.
- **X**: remove the drum from the kit.
- **+**: add a drum from the catalog. Notes already in use are disabled in the menu.

Top buttons:

- **Load**: open a `.drumkit` file.
- **Save**: save the kit.
- **Done**: return to the main screen.

## Options

![Options dialog](images/options.png)

Open the options dialog with the menu button at the top right:

- **Meter**: switches between 4/4 and 3/4.
- **Axis**: switches the timeline labels between `Bars` and `Secs`.
- **Reset**: restores the default kit and settings (120 BPM, 4/4, bars mode, default zoom).
- **Close**: returns to the main screen.

## Reading the graph

- Each drum lane shows hits as colored dots; the lane order follows the kit editor.
- With a pattern active, crosses show the expected pattern steps.
- While running with a pattern, hits are colored and tagged with a vertical timing bar:
  - green/yellow: close to the pattern
  - orange/red: late, early or missed
- In the stopped view, DrumKick shows bar statistics with `min`, `max`, `cons`, `mean`, `missed` and `extra` values.
- Drag horizontally on a stopped graph to pan. Pinch (or Ctrl+wheel on desktop) to zoom.

## Sample files

The `Samples` folder contains two ready-to-load examples:

| File | Load from | Contents |
| --- | --- | --- |
| `lesson_1.drumsess` | **Session > Load** | Example recorded drum take at 90 BPM in 4/4. |
| `pattern_1.drumpat` | **Pattern > Load** | Example looping practice pattern using the default kit. |

On desktop, browse to the `Samples` folder in the file chooser. On Android, copy the files into the app's sessions/patterns folders, or navigate to them from the file chooser.

## File formats

- `.drumsess`: DrumKick session JSON with BPM, meter, bars mode, notes and markers.
- `.drumpat`: DrumKick pattern JSON with hits and markers.
- `.drumkit`: DrumKick kit JSON with drum ids, notes and enabled states.
