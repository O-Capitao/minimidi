# Terminal controls and session editing

MiniMIDI opens to a splash screen. Press any key to enter READ mode with
playback paused and the time cursor at the start of the first song's first sequence.
The header shows both the project and selected song names.
The top pane shows track 1 and has focus. Additional panes show subsequent
tracks when there is enough terminal space.

The controls below are the official keyboard map. Commands use ordinary
keys and the terminal's standard arrow and function keys.

The lower-right corner shows the current mode in bold. EDIT uses red text,
PUNCH uses purple text, and READ uses the standard footer text color.
The label gains `(dirty)` after a committed MIDI, wave, tempo, or gain edit.
The marker remains for the rest of the session. Navigation, canceled entries,
and unchanged settings leave a clean session clean.

### READ and EDIT

| Action | READ | EDIT |
| --- | --- | --- |
| Play or pause from the time cursor | Space | — |
| Enter or leave EDIT | `e` enters EDIT | `e` or Esc returns to READ |
| Select an event for editing | — | Space enters PUNCH |
| Copy the note under the cursor | — | `c` |
| Paste the clipboard note at the cursor | — | `v` |
| Pan the view | Arrows | — |
| Move the cursor | — | Arrows |
| Zoom in or out | `+` / `-` | Same |
| Focus the next or previous pane | Tab / Shift+Tab | Same |
| Load a track into the focused pane | `1`–`4` | Same |
| Select a song | `G` (Shift+g) | — |
| Previous or next sequence | `[` / `]` | Same |
| Go to a specific sequence | `g`, type number, Enter | Same |
| Open mixer | `m` | Same |
| Set tempo | `t` | Same |
| Configure the focused synth track's wave | `w` | Same |
| Open focused sampler track's MPC pads | `d` | — |
| Show help for the current mode | `?` or F1 | Same |
| Move time cursor to sequence start | Home | Same |
| Stop playback and return to sequence start | `s` | — |
| Quit | `q` | `q` |

Entering EDIT pauses playback and preserves the time cursor. Leaving EDIT
preserves the position where editing ended, so Space in READ plays from there.
Home returns to the start of the current sequence and preserves playback state.

In READ, Left/Right pans by one bar and Up/Down pans by one semitone.
Panning changes the view while the time cursor keeps its position.
In EDIT, Left/Right moves the time cursor by one grid step and Up/Down moves
the pitch cursor by one semitone. Zoom determines the size of a grid step.
The view scrolls to keep the edit cursor visible.

The EDIT pitch cursor starts on an event intersecting the time cursor.
Otherwise it uses the next note on the focused track, or A4 if there is no
remaining note. The horizontal pitch guide runs beneath the displayed notes.

Tab and Shift+Tab cycle through visible panes, wrapping at either end.
Track numbers choose which track appears in the focused pane.
Sequence numbers start at 1. The `g` prompt supports multiple digits,
Backspace edits the number, and Esc cancels. Sequence selection places the
cursor at the selected sequence's start and preserves playback state.

### Song selection

In READ, `G` (Shift+g) opens a modal listing every song's display name and ID
in file order. The current song has an asterisk and is initially highlighted.
Up/Down moves the highlight and scrolls the list when needed; Enter selects it.
Esc cancels. EDIT and PUNCH do not open this modal. Lowercase `g` continues to
select a sequence within the current song.

Opening or canceling the modal leaves playback running if it was already
running. Selecting another song stops playback and opens its first sequence at
tick zero, focuses the first track, and rebuilds the panes for that song's track
count. Selecting the current song simply closes the modal, preserving position
and playback. Resizing cancels the modal.

MIDI edits, tempo, mixer gains, and applied wave changes remain attached to their
songs until exit. Switching back restores those edits but starts paused at the
beginning. Song navigation does not mark the project dirty or clear an existing
dirty marker. The note clipboard remains available across songs.

### Note clipboard

In EDIT, `c` copies the note intersecting both the cursor's time and pitch.
In PUNCH, `c` copies the selected note, including its current edits.
Copying from the middle of a note stores the whole selected note's duration.

In EDIT, `v` adds a new note at the cursor's time and pitch using the copied
duration, MIDI channel, velocity, and release velocity. It stays in EDIT
with the cursor in place and leaves existing notes present, allowing repeated
pastes. Duration is shortened to fit the destination clip or loop boundary.
Pasting into empty space creates an editable clip when needed.

The clipboard stores a value snapshot shared across tracks, panes, and
sequences for the current session. Changing or deleting the source note
leaves the snapshot intact. Copying empty space keeps the previous clipboard
contents and beeps. Pasting an empty clipboard beeps.
Copy leaves the dirty flag unchanged, and a successful paste marks it dirty.

### PUNCH

Press Space in EDIT to select the event under the cursor and enter PUNCH.
The selected event is highlighted. Pressing Space over empty space creates
a note one grid step long, limited by the available clip or sequence space.

| Action | Keys |
| --- | --- |
| Copy the selected note | `c` |
| Move cursor within the selected event | Left / Right |
| Move event backward or forward by one grid step | `h` / `l` |
| Move event down or up one semitone | `j` / `k` |
| Remove the event portion before the cursor | `s`, then Left |
| Remove the event portion after the cursor | `s`, then Right |
| Resize the event shorter by one grid step | `r`, then Left |
| Resize the event longer by one grid step | `r`, then Right |
| Delete the selected note and return to EDIT | Delete or Backspace |
| Quit | `q` |
| Finish editing and return to EDIT | Esc |
| Show PUNCH help | `?` or F1 |

Trimming and resizing use two-key sequences. Resizing moves the event's end,
preserving its start and pitch, with a minimum duration of one tick.
If shortening would leave the cursor outside the event, the cursor moves to
the event's last tick. Event movement and resizing stay within the
clip's reserved window, or within the current repetition for a looping clip.
Pitch stays within MIDI notes 0–127. Editing a looping clip changes its source
event, so that edit appears in every repetition of the clip.
Delete or Backspace removes the selected note and its paired note-off event,
marks the session dirty, and returns to EDIT at the same time and pitch.
Deleting from a looping clip removes that source note from all its repetitions.
Esc from PUNCH returns to EDIT. A second Esc returns to READ.

### MPC sampler pads

In READ with a sampler track focused, `d` opens MPC. Each rectangle shows the
original sample filename, configured keyboard binding, and current pad gain.
Arrow keys move focus through the grid, scrolling to additional pads as needed.
The grid adapts to terminal width. Press a configured key to play one repetition
of its sample, whether the transport is paused or playing. Live hits are audition
only; they do not insert MIDI events or mark the session dirty. EDIT/PUNCH use
the same note-editing controls on sampler tracks as on synth tracks.

`+`/`-` or Page Up/Page Down change the focused pad's gain in 1 dB steps from
-60 dB (mute) through +6 dB. Gain changes apply immediately, mark the session
dirty, and persist per song/track until exit. Configured bindings take priority
over printable controls, including `+`, `-`, and `q`; Page Up/Page Down remain
available for gain. Esc closes MPC; exit MPC before using normal transport,
song selection, or quit controls. Resizing closes MPC. Closing the view lets
live sample tails finish. Wave configuration (`w`) is unavailable on sampler tracks.

### Mixer and configuration

| Action | Keys |
| --- | --- |
| Select track in mixer | Left / Right, or `1`–`4` |
| Adjust selected track gain | Up / Down |
| Close mixer | `m` or Esc |
| Open tempo entry | `t` |
| Open selected track's wave configuration | `w` |
| Select a configuration field | Up / Down |
| Adjust a field or choose an option | Left / Right |
| Enter a numeric value | Type the value, then Enter |
| Apply and close wave configuration | Enter when no value is being entered |
| Cancel a pending entry or close a dialog | Esc |

The mixer adjusts gain in 1 dB steps from -60 dB (mute) through +6 dB.
Tempo entry accepts 20–300 BPM. Enter applies a valid tempo and closes the
entry, and Esc cancels. Backspace edits numeric entries.

Wave configuration starts with the selected track's current settings.
Choose a built-in or named preset, select a component, and adjust its type,
amplitude, frequency multiplier, phase, or waveform-specific parameters.
Within this dialog, `a` adds a component and `d` removes the selected
operation's last child. A numeric entry takes one Enter to accept the value
and a second Enter to apply the complete configuration and close the dialog.
Esc first cancels a pending numeric entry. With no pending entry, Esc closes
the dialog and discards its changes.

Help shows commands for READ, EDIT, PUNCH, or the mixer as appropriate.
Esc, `?`, or F1 closes help and returns to the previous view.
Resizing the terminal cancels an open wave draft and recreates the windows.
Terminals smaller than 40 columns by 12 rows show a size warning.

MIDI edits, wave changes, tempo, and gain changes last for the current session.
Saving session edits to MIDI or YAML files is planned for later.
