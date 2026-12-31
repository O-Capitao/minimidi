#include "tui/minimidi-tui.h"

#include "common/globals.h"
#include "common/minimidi-log.h"

#include <errno.h>
#include <inttypes.h>
#include <locale.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOP_BAR_HEIGHT 3
#define BOTT_BAR_HEIGHT 1
#define GRID_LEFT_LABELS_WIDTH 7
#define LINES_PER_SEMITONE 2
#define PIANO_HEADER_HEIGHT 2
#define MIN_PANE_GRID_ROWS (6 * LINES_PER_SEMITONE + 2)
#define FOCUSED_PANE_EXTRA_ROWS 3
#define MIN_ROWS 12
#define MIN_COLS 40
#define MAX_KEYS_PER_REDRAW 64
#define DEFAULT_ESCAPE_DELAY_MS 35

static const char *ALL_NOTES[] = {
    "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"
};

static const char *MINIMIDI_LOGO[] = {
    "#   ##.  ##.  #   ##.  ##.  #   ##.  ##.  #####.   ##.",
    "## ###.  ##.  ##  ##.  ##.  ## ###.  ##.  #   ##.  ##.",
    "# # ##.  ##.  #.# ##.  ##.  # # ##.  ##.  #   ##.  ##.",
    "#   ##.  ##.  #. ###.  ##.  #   ##.  ##.  #   ##.  ##.",
    "#   ##.  ##.  #.  ##.  ##.  #   ##.  ##.  #####.   ##."
};

enum {
    RED_ON_BLK = 1,
    GREEN_ON_BLK,
    BLACK_ON_CYAN,
    BLACK_ON_GREEN,
    BLACK_ON_YELLOW,
    BLACK_ON_RED,
    WHITE_ON_BLK,
    BLACK_ON_YELLOW_CURSOR,
    METER_GREEN,
    METER_YELLOW,
    METER_RED,
    SPLASH_WHITE,
    FAINT_GRAY,
    GRAY_BLOCK,
    MODE_EDIT,
    MODE_PUNCH
};

#define MIXER_MIN_GAIN_DB (-60.0)
#define MIXER_MAX_GAIN_DB 6.0
#define MIXER_METER_RANGE_DB 60.0

static double gain_to_db(double gain)
{
    if (gain <= 0.001) return MIXER_MIN_GAIN_DB;
    return fmax(MIXER_MIN_GAIN_DB, 20.0 * log10(gain));
}

static double db_to_gain(double db)
{
    return db <= MIXER_MIN_GAIN_DB ? 0.0 : pow(10.0, db / 20.0);
}

static double output_peak_to_db(double peak)
{
    return peak <= 0.000001 ? -120.0 : 20.0 * log10(peak);
}

static uint64_t active_sequence_tick(const MM_TUI *tui)
{
    return tui->edit_cursor_tick;
}

static size_t active_sequence_index(const MM_TUI *tui)
{
    return tui->sequence;
}

static MM_SequenceTrack *focused_track(const MM_TUI *tui)
{
    return &tui->project->sequence_arr[tui->sequence].tracks[tui->selected_track_index];
}

static int first_note_in_track(const MM_TUI *tui, size_t index, uint64_t *first_tick)
{
    MM_EditNote note;
    if (index >= tui->project->n_tracks) return -1;
    const MM_SequenceTrack *track = &tui->project->sequence_arr[tui->sequence].tracks[index];
    if (!MM_Edit_find(track, 0, -1, true, &note)) return -1;
    if (first_tick) *first_tick = note.start;
    return note.pitch;
}

static void select_pitch(MM_TUI *tui)
{
    MM_EditNote note;
    tui->edit_cursor_note = MM_Edit_find(focused_track(tui), tui->edit_cursor_tick,
                                         -1, true, &note) ? note.pitch : 69;
}

static void snap_to_first_event(MM_TUI *tui);

static void save_focused_pane(MM_TUI *tui)
{
    if (!tui->n_panes || tui->mixer_shown) return;
    MM_TUI_TrackPane *pane = &tui->panes[tui->focused_pane];
    pane->track_index = tui->selected_track_index;
    pane->start_tick = tui->logical_start_tick;
    pane->start_note = tui->logical_start_note;
}

static void load_focused_pane(MM_TUI *tui)
{
    MM_TUI_TrackPane *pane = &tui->panes[tui->focused_pane];
    tui->active_track_pane_win_ptr = pane->window;
    tui->selected_track_index = pane->track_index;
    tui->logical_start_tick = pane->start_tick;
    tui->logical_start_note = pane->start_note;
}

static void set_timeline_start(MM_TUI *tui, uint64_t tick)
{
    tui->logical_start_tick = tick;
    for (size_t i = 0; i < MM_MAX_TRACKS; i++) {
        if (tui->panes[i].initialized) tui->panes[i].start_tick = tick;
    }
}

static void destroy_windows(MM_TUI *tui)
{
    if (tui->modal_panel) {
        del_panel(tui->modal_panel);
        tui->modal_panel = NULL;
    }
    if (tui->modal_win) {
        delwin(tui->modal_win);
        tui->modal_win = NULL;
    }
    if (tui->playback_derwin) {
        delwin(tui->playback_derwin);
        tui->playback_derwin = NULL;
    }
    for (size_t i = 0; i < MM_MAX_TRACKS; i++) {
        if (tui->panes[i].window) {
            delwin(tui->panes[i].window);
            tui->panes[i].window = NULL;
        }
    }
    tui->active_track_pane_win_ptr = NULL;
}

static void update_sizes(MM_TUI *tui)
{
    int grid_rows;
    int grid_cols;
    uint64_t cursor;

    if (!tui->active_track_pane_win_ptr) return;
    getmaxyx(tui->active_track_pane_win_ptr, grid_rows, grid_cols);
    tui->visible_notes = (grid_rows - 2) / LINES_PER_SEMITONE;
    if (tui->visible_notes < 1) tui->visible_notes = 1;
    tui->logical_width_ticks = grid_cols > GRID_LEFT_LABELS_WIDTH + 1
        ? (uint64_t)(grid_cols - GRID_LEFT_LABELS_WIDTH - 1) * tui->ticks_per_col
        : 0;

    if (!tui->is_playing || tui->logical_width_ticks == 0) return;
    cursor = active_sequence_tick(tui);
    tui->logical_start_tick = cursor > tui->logical_width_ticks / 2
        ? cursor - tui->logical_width_ticks / 2 : 0;
}

static int create_windows(MM_TUI *tui)
{
    log_debug("%s", "tui -> create_windows");
    int modal_width = 64;

    int header_rows = PIANO_HEADER_HEIGHT;
    int available;
    size_t pane_count;

    save_focused_pane(tui);
    destroy_windows(tui);
    getmaxyx(stdscr, tui->rows, tui->cols);
    if (tui->rows < MIN_ROWS || tui->cols < MIN_COLS) return 0;

    available = tui->rows - header_rows - BOTT_BAR_HEIGHT;
    pane_count = (size_t)((available - FOCUSED_PANE_EXTRA_ROWS) / MIN_PANE_GRID_ROWS);
    if (pane_count < 1) pane_count = 1;
    if (pane_count > tui->project->n_tracks) pane_count = tui->project->n_tracks;
    if (pane_count > MM_MAX_TRACKS) pane_count = MM_MAX_TRACKS;
    tui->n_panes = pane_count;
    if (tui->focused_pane >= pane_count) tui->focused_pane = pane_count - 1;
    int pane_height = pane_count == 1 ? available
        : (available - FOCUSED_PANE_EXTRA_ROWS) / (int)pane_count;
    int gap_count = pane_count == 1 ? 0
        : (available - FOCUSED_PANE_EXTRA_ROWS) % (int)pane_count;
    int top = header_rows;
    for (size_t i = 0; i < pane_count; i++) {
        int height = pane_height;
        if (pane_count > 1 && i == tui->focused_pane) height += FOCUSED_PANE_EXTRA_ROWS;
        MM_TUI_TrackPane *pane = &tui->panes[i];
        pane->window = derwin(stdscr, height, tui->cols, top, 0);
        if (!pane->window) return -1;
        /* Use remainder rows as gaps to keep every inactive pane the same height. */
        top += height;
        if ((int)i < gap_count) top++;
        if (!pane->initialized) {
            pane->track_index = i;
            tui->active_track_pane_win_ptr = pane->window;
            tui->selected_track_index = i;
            tui->logical_start_tick = 0;
            tui->logical_start_note = 0;
            update_sizes(tui);
            snap_to_first_event(tui);
            pane->start_tick = tui->logical_start_tick;
            pane->start_note = tui->logical_start_note;
            pane->initialized = true;
        }
    }
    load_focused_pane(tui);
    tui->playback_derwin = derwin(stdscr, 4, 25, 5, 10);
    if (modal_width > tui->cols - 4) modal_width = tui->cols - 4;
    int height = tui->rows < 16 ? tui->rows - 2 : 14;
    tui->modal_win = newwin(height, modal_width, (tui->rows - height) / 2,
                            (tui->cols - modal_width) / 2);
    if (!tui->active_track_pane_win_ptr || !tui->playback_derwin || !tui->modal_win)
        return -1;
    tui->modal_panel = new_panel(tui->modal_win);
    if (!tui->modal_panel) return -1;
    if (!tui->dialog) hide_panel(tui->modal_panel);
    update_sizes(tui);
    return 0;
}

static bool seek(MM_TUI *tui, size_t sequence, uint64_t tick, bool play)
{
    MM_AudioCommand cmd = {.cmd_type = MM_CMD_SEEK, .sequence = sequence,
                           .tick = tick, .play = play, .serial = tui->seek_serial + 1};
    if (!MM_Ring_Buffer__push(tui->cmd_queue, &cmd)) {
        beep();
        return false;
    }
    tui->sequence = sequence;
    tui->edit_cursor_tick = tick;
    tui->seek_serial = cmd.serial;
    tui->is_playing = play;
    return true;
}

static bool suspend_audio(MM_TUI *tui)
{
    if (!tui->audio_engine->pa_st || Pa_StopStream(tui->audio_engine->pa_st) == paNoError)
        return true;
    beep();
    return false;
}

static void resume_audio(MM_TUI *tui)
{
    if (tui->audio_engine->pa_st && Pa_StartStream(tui->audio_engine->pa_st) != paNoError) {
        log_error("%s", "Cannot restart audio stream");
        tui->is_running = false;
    }
}

static int note_row(const MM_TUI *tui, int note)
{
    int grid_rows;
    int grid_cols;
    int offset = note - tui->logical_start_note;

    if (offset < 0 || offset >= tui->visible_notes) return -1;
    getmaxyx(tui->active_track_pane_win_ptr, grid_rows, grid_cols);
    (void)grid_cols;
    return grid_rows - 2 - offset * LINES_PER_SEMITONE;
}

static void snap_to_first_event(MM_TUI *tui)
{
    int pitch = first_note_in_track(tui, tui->selected_track_index, NULL);
    if (tui->is_editing) {
        select_pitch(tui);
        pitch = tui->edit_cursor_note;
    }
    if (pitch < 0) pitch = 69;
    tui->logical_start_note = pitch > tui->visible_notes / 2
        ? pitch - tui->visible_notes / 2 : 0;
}

static void punch(MM_TUI *tui)
{
    if (!suspend_audio(tui)) return;
    MM_SequenceTrack *track = focused_track(tui);
    uint64_t length = tui->project->sequence_arr[tui->sequence].length_ticks;
    tui->punching = MM_Edit_find(track, tui->edit_cursor_tick, tui->edit_cursor_note,
                                 false, &tui->punch_note);
    if (!tui->punching) {
        tui->punching = MM_Edit_insert(track, length, tui->edit_cursor_tick,
                                       tui->edit_cursor_note, tui->ticks_per_col, &tui->punch_note);
        if (tui->punching) tui->is_dirty = true;
    }
    if (!tui->punching) {
        beep();
        resume_audio(tui);
    }
}

static void copy_current_note(MM_TUI *tui)
{
    MM_EditNote note = tui->punch_note;
    MM_SequenceTrack *track = focused_track(tui);
    if (!tui->punching
        && !MM_Edit_find(track, tui->edit_cursor_tick, tui->edit_cursor_note, false, &note)) {
        beep();
        return;
    }
    if (!MM_Edit_copy(track, &note, &tui->clipboard)) beep();
}

static void paste_note(MM_TUI *tui)
{
    if (!tui->clipboard.valid) { beep(); return; }
    if (!suspend_audio(tui)) return;
    MM_EditNote note;
    uint64_t length = tui->project->sequence_arr[tui->sequence].length_ticks;
    if (MM_Edit_paste(focused_track(tui), length, tui->edit_cursor_tick,
                      tui->edit_cursor_note, &tui->clipboard, &note)) {
        tui->is_dirty = true;
    } else {
        beep();
    }
    resume_audio(tui);
}

static void punch_key(MM_TUI *tui, int key)
{
    MM_EditNote n = tui->punch_note;
    uint64_t x = tui->edit_cursor_tick;
    uint64_t step = tui->ticks_per_col;
    bool deleting = key == KEY_DC || key == KEY_BACKSPACE || key == 127 || key == '\b';
    if (key == 27 || deleting) {
        if (deleting) {
            if (!MM_Edit_delete(focused_track(tui), &n)) { beep(); return; }
            tui->is_dirty = true;
            tui->punch_note = (MM_EditNote){0};
        }
        tui->punching = tui->trim_pending = tui->resize_pending = false;
        resume_audio(tui);
        return;
    }
    if (key == 's' || key == 'S') {
        tui->trim_pending = true;
        tui->resize_pending = false;
        return;
    }
    if (key == 'r') {
        tui->resize_pending = true;
        tui->trim_pending = false;
        return;
    }
    bool trim = tui->trim_pending;
    bool resize = tui->resize_pending;
    tui->trim_pending = tui->resize_pending = false;
    if (key == KEY_LEFT || key == KEY_RIGHT) {
        if (resize) {
            if (key == KEY_LEFT) {
                uint64_t removable = n.end - n.start - 1;
                n.end -= step < removable ? step : removable;
                if (x >= n.end) x = n.end - 1;
            } else {
                uint64_t room = n.upper - n.end;
                n.end += step < room ? step : room;
            }
        } else if (trim) {
            if (key == KEY_LEFT) n.start = x;
            else if (x > n.start) { n.end = x; x--; }
            else { beep(); return; }
        } else {
            if (key == KEY_LEFT) x -= x - n.start > step ? step : x - n.start;
            else x += n.end - 1 - x > step ? step : n.end - 1 - x;
            tui->edit_cursor_tick = x;
            return;
        }
    } else if (key == 'h' || key == 'l') {
        if (key == 'h') {
            if (step > n.start - n.lower) step = n.start - n.lower;
            n.start -= step;
            n.end -= step;
            x -= step;
        } else {
            if (step > n.upper - n.end) step = n.upper - n.end;
            n.start += step;
            n.end += step;
            x += step;
        }
    } else if (key == 'k' && n.pitch < 127) n.pitch++;
    else if (key == 'j' && n.pitch > 0) n.pitch--;
    else return;
    if (n.start == tui->punch_note.start && n.end == tui->punch_note.end
        && n.pitch == tui->punch_note.pitch) return;
    if (!MM_Edit_replace(focused_track(tui), &n)) { beep(); return; }
    tui->is_dirty = true;
    tui->punch_note = n;
    tui->edit_cursor_note = n.pitch;
    tui->edit_cursor_tick = x;
}

static void close_dialog(MM_TUI *tui, bool apply)
{
    if (tui->dialog == MM_DIALOG_WAVE) {
        MM_WaveEditor *draft = tui->wave_draft;
        if (apply) {
            MM_WaveEditor baseline = {0};
            MM_WaveEditor *old = tui->waves[tui->selected_track_index];
            if (!old && !MM_WaveEditor_open(&baseline, tui->project, tui->selected_track_index)) {
                beep();
                return;
            }
            bool changed = !MM_WaveEditor_equal(draft, old ? old : &baseline);
            MM_WaveExpr_free(baseline.root);
            if (!changed) {
                close_dialog(tui, false);
                return;
            }
            MM_Wavetable table = {0};
            if (MM_Wavetable_compile(&table, draft->root)) { beep(); return; }
            if (!suspend_audio(tui)) return;
            draft->table = table;
            tui->waves[tui->selected_track_index] = draft;
            tui->audio_engine->tracks_arr[tui->selected_track_index].synth.wavetable = &draft->table;
            tui->project->tracks_arr[tui->selected_track_index].wavetable = &draft->table;
            if (old) MM_WaveExpr_free(old->root);
            free(old);
            tui->wave_draft = NULL;
            tui->is_dirty = true;
            resume_audio(tui);
        } else {
            MM_WaveExpr_free(draft->root);
            free(draft);
            tui->wave_draft = NULL;
        }
    }
    tui->dialog = MM_DIALOG_NONE;
    hide_panel(tui->modal_panel);
}

static void open_wave_dialog(MM_TUI *tui)
{
    if (tui->project->tracks_arr[tui->selected_track_index].n_pads) { beep(); return; }
    MM_WaveEditor *draft = calloc(1, sizeof(*draft));
    if (!draft) { beep(); return; }
    MM_WaveEditor *current = tui->waves[tui->selected_track_index];
    bool ready = current ? MM_WaveEditor_copy(draft, current)
        : MM_WaveEditor_open(draft, tui->project, tui->selected_track_index);
    if (!ready) {
        free(draft);
        beep();
        return;
    }
    tui->wave_draft = draft;
    tui->dialog = MM_DIALOG_WAVE;
    show_panel(tui->modal_panel);
}

static void toggle_mixer(MM_TUI *tui)
{
    save_focused_pane(tui);
    tui->mixer_shown = !tui->mixer_shown;
    if (!tui->mixer_shown) {
        load_focused_pane(tui);
        if (tui->is_editing) select_pitch(tui);
        update_sizes(tui);
    }
}

static void select_track(MM_TUI *tui, size_t index)
{
    if (index >= tui->project->n_tracks) { beep(); return; }
    tui->selected_track_index = index;
    if (tui->mixer_shown) tui->panes[tui->focused_pane].track_index = index;
    else snap_to_first_event(tui);
}

static void select_sequence(MM_TUI *tui, size_t index)
{
    if (index >= tui->project->n_sequences) { beep(); return; }
    if (seek(tui, index, 0, tui->is_playing)) {
        set_timeline_start(tui, 0);
        snap_to_first_event(tui);
    }
}

static void select_song(MM_TUI *tui)
{
    if (tui->song_selection == tui->project->active_song) {
        close_dialog(tui, false);
        return;
    }
    if (!suspend_audio(tui)) return;
    if (MM_AudioEngine_select_song(tui->audio_engine, tui->song_selection) != 0) {
        resume_audio(tui);
        beep();
        return;
    }
    close_dialog(tui, false);
    tui->waves = tui->song_waves[tui->project->active_song];
    tui->beats_in_bar = tui->project->song->file->beat_per_bar;
    tui->is_playing = false;
    tui->sequence = 0;
    tui->seek_serial = 0;
    tui->edit_cursor_tick = 0;
    tui->edit_cursor_note = 69;
    tui->logical_start_tick = 0;
    tui->logical_start_note = 0;
    tui->focused_pane = 0;
    tui->selected_track_index = 0;
    tui->mixer_shown = false;
    tui->punching = tui->trim_pending = tui->resize_pending = false;
    for (size_t i = 0; i < MM_MAX_TRACKS; i++) {
        tui->panes[i].initialized = false;
        tui->panes[i].track_index = 0;
        tui->panes[i].start_tick = 0;
        tui->panes[i].start_note = 0;
    }
    if (create_windows(tui) != 0) tui->is_running = false;
    else snap_to_first_event(tui);
    resume_audio(tui);
}

static size_t mpc_columns(const MM_TUI *tui)
{
    int width = tui->cols - 4 < 78 ? tui->cols - 4 : 78;
    return (size_t)(width - 2) / 24 ? (size_t)(width - 2) / 24 : 1;
}

static void mpc_key(MM_TUI *tui, int key)
{
    MM_Track *track = &tui->project->tracks_arr[tui->selected_track_index];
    size_t columns = mpc_columns(tui);
    if (key == 27) { close_dialog(tui, false); return; }
    for (size_t i = 0; i < track->n_pads; i++) {
        if (key != track->pads[i].file->keybind) continue;
        MM_AudioCommand command = {.cmd_type = MM_CMD_TRIGGER_SAMPLE,
            .track = tui->selected_track_index, .note = track->pads[i].file->note};
        if (!MM_Ring_Buffer__push(tui->cmd_queue, &command)) beep();
        return;
    }
    if (key == KEY_LEFT && tui->mpc_selection) tui->mpc_selection--;
    else if (key == KEY_RIGHT && tui->mpc_selection + 1 < track->n_pads) tui->mpc_selection++;
    else if (key == KEY_UP && tui->mpc_selection >= columns) tui->mpc_selection -= columns;
    else if (key == KEY_DOWN && tui->mpc_selection + columns < track->n_pads) tui->mpc_selection += columns;
    else if (key == '+' || key == '-' || key == KEY_PPAGE || key == KEY_NPAGE) {
        MM_SamplerPad *pad = &track->pads[tui->mpc_selection];
        double db = gain_to_db(pad->gain) + ((key == '+' || key == KEY_PPAGE) ? 1 : -1);
        double gain = db_to_gain(fmax(MIXER_MIN_GAIN_DB, fmin(MIXER_MAX_GAIN_DB, db)));
        if (gain != pad->gain && suspend_audio(tui)) {
            pad->gain = gain;
            tui->is_dirty = true;
            resume_audio(tui);
        }
    }
}

static void handle_input(MM_TUI *tui, int key)
{
    uint64_t bar = (uint64_t)tui->project->ppqn * tui->beats_in_bar;

    if (tui->start_screen) {
        tui->start_screen = false;
        return;
    }
    if (tui->dialog == MM_DIALOG_MPC) {
        mpc_key(tui, key);
        return;
    }
    if (key == 'q') {
        tui->is_running = false;
        return;
    }
    if (!tui->active_track_pane_win_ptr) {
        return;
    }
    if (tui->dialog) {
        if (tui->dialog == MM_DIALOG_HELP) {
            if (key == 27 || key == '?' || key == KEY_F(1)) close_dialog(tui, false);
            else if (key == KEY_UP && tui->help_scroll) tui->help_scroll--;
            else if (key == KEY_DOWN) tui->help_scroll++;
            else if (key == KEY_PPAGE) {
                size_t page = (size_t)(getmaxy(tui->modal_win) - 5);
                tui->help_scroll = tui->help_scroll > page ? tui->help_scroll - page : 0;
            } else if (key == KEY_NPAGE) {
                tui->help_scroll += (size_t)(getmaxy(tui->modal_win) - 5);
            }
        } else if (tui->dialog == MM_DIALOG_SONG) {
            if (key == 27) close_dialog(tui, false);
            else if (key == KEY_UP && tui->song_selection) tui->song_selection--;
            else if (key == KEY_DOWN && tui->song_selection + 1 < tui->project->n_songs)
                tui->song_selection++;
            else if (key == '\n' || key == KEY_ENTER) select_song(tui);
        } else {
            MM_WaveEditor *draft = tui->wave_draft;
            if (key == 27) {
                if (draft->input[0]) draft->input[0] = 0;
                else close_dialog(tui, false);
            } else if ((key == '\n' || key == KEY_ENTER) && !draft->input[0]) {
                close_dialog(tui, true);
            } else {
                MM_WaveEditor_key(draft, tui->project, key);
            }
        }
        return;
    }
    if (tui->bpm_editing) {
        if (key >= '0' && key <= '9' && tui->bpm_input_length < sizeof(tui->bpm_input) - 1) {
            tui->bpm_input[tui->bpm_input_length++] = (char)key;
            tui->bpm_input[tui->bpm_input_length] = 0;
        } else if (key == KEY_BACKSPACE || key == 127 || key == '\b') {
            if (tui->bpm_input_length) tui->bpm_input[--tui->bpm_input_length] = 0;
        } else if (key == 27) {
            tui->bpm_editing = false;
        } else if (key == '\n' || key == KEY_ENTER) {
            unsigned int bpm = (unsigned int)strtoul(tui->bpm_input, NULL, 10);
            if (bpm < 20 || bpm > 300) { beep(); return; }
            if (bpm != atomic_load_explicit(&tui->audio_engine->tempo, memory_order_relaxed))
                tui->is_dirty = true;
            atomic_store_explicit(&tui->audio_engine->tempo, bpm, memory_order_relaxed);
            tui->bpm_editing = false;
        }
        return;
    }
    if (tui->sequence_editing) {
        if (key >= '0' && key <= '9'
            && tui->sequence_input_length < sizeof(tui->sequence_input) - 1) {
            tui->sequence_input[tui->sequence_input_length++] = (char)key;
            tui->sequence_input[tui->sequence_input_length] = 0;
        } else if (key == KEY_BACKSPACE || key == 127 || key == '\b') {
            if (tui->sequence_input_length) tui->sequence_input[--tui->sequence_input_length] = 0;
        } else if (key == 27) {
            tui->sequence_editing = false;
        } else if (key == '\n' || key == KEY_ENTER) {
            errno = 0;
            unsigned long long number = strtoull(tui->sequence_input, NULL, 10);
            if (errno || !number || number > tui->project->n_sequences) { beep(); return; }
            select_sequence(tui, (size_t)number - 1);
            tui->sequence_editing = false;
        }
        return;
    }
    if (key == '?' || key == KEY_F(1)) {
        tui->dialog = MM_DIALOG_HELP;
        tui->help_scroll = 0;
        show_panel(tui->modal_panel);
        return;
    }
    if (key == 'c' && tui->is_editing && !tui->mixer_shown) {
        copy_current_note(tui);
        tui->trim_pending = tui->resize_pending = false;
        return;
    }
    if (tui->punching) {
        punch_key(tui, key);
        goto follow_cursor;
    }
    if (key >= '1' && key <= '4') {
        select_track(tui, (size_t)(key - '1'));
        goto follow_cursor;
    }
    switch (key) {
        case '\t':
        case KEY_BTAB:
            if (!tui->mixer_shown && tui->n_panes > 1) {
                save_focused_pane(tui);
                if (key == '\t') tui->focused_pane = (tui->focused_pane + 1) % tui->n_panes;
                else tui->focused_pane = (tui->focused_pane + tui->n_panes - 1) % tui->n_panes;
                load_focused_pane(tui);
                if (tui->is_editing) select_pitch(tui);
                update_sizes(tui);
            }
            break;
        case 27:
            if (tui->mixer_shown) { toggle_mixer(tui); break; }
            if (!tui->is_editing) break;
            /* Fall through. */
        case 'e':
            if (!seek(tui, tui->sequence, tui->edit_cursor_tick, false)) break;
            tui->is_editing = !tui->is_editing;
            if (tui->is_editing) select_pitch(tui);
            break;
        case 'v':
            if (tui->is_editing && !tui->mixer_shown) paste_note(tui);
            break;
        case ' ':
            if (tui->is_editing && !tui->mixer_shown) punch(tui);
            else if (!tui->is_editing)
                seek(tui, tui->sequence, tui->edit_cursor_tick, !tui->is_playing);
            break;
        case 's':
            if (tui->is_editing) break;
            /* Fall through. */
        case KEY_HOME:
            if (seek(tui, tui->sequence, 0, key == KEY_HOME && tui->is_playing)) {
                set_timeline_start(tui, 0);
                if (tui->is_editing) select_pitch(tui);
            }
            break;
        case '[':
            if (tui->sequence > 0) select_sequence(tui, tui->sequence - 1);
            break;
        case ']':
            if (tui->sequence + 1 < tui->project->n_sequences)
                select_sequence(tui, tui->sequence + 1);
            break;
        case 'G':
            if (!tui->is_editing) {
                tui->song_selection = tui->project->active_song;
                tui->dialog = MM_DIALOG_SONG;
                show_panel(tui->modal_panel);
            }
            break;
        case 'g':
            tui->sequence_editing = true;
            tui->sequence_input_length = 0;
            tui->sequence_input[0] = 0;
            break;
        case 't':
            tui->bpm_editing = true;
            tui->bpm_input_length = 0;
            tui->bpm_input[0] = 0;
            break;
        case 'd':
            if (!tui->is_editing && !tui->mixer_shown
                && tui->project->tracks_arr[tui->selected_track_index].n_pads) {
                tui->mpc_selection = 0;
                tui->dialog = MM_DIALOG_MPC;
                show_panel(tui->modal_panel);
            }
            break;
        case 'w':
            open_wave_dialog(tui);
            break;
        case 'm':
            toggle_mixer(tui);
            break;
        case KEY_LEFT:
            if (tui->mixer_shown) {
                if (tui->selected_track_index > 0) select_track(tui, tui->selected_track_index - 1);
            } else if (tui->is_editing) {
                tui->edit_cursor_tick = tui->edit_cursor_tick > tui->ticks_per_col
                    ? tui->edit_cursor_tick - tui->ticks_per_col : 0;
            } else {
                set_timeline_start(tui, tui->logical_start_tick > bar
                    ? tui->logical_start_tick - bar : 0);
            }
            break;
        case KEY_RIGHT:
            if (tui->mixer_shown) {
                if (tui->selected_track_index + 1 < tui->project->n_tracks)
                    select_track(tui, tui->selected_track_index + 1);
            } else if (tui->is_editing) {
                uint64_t last = tui->project->sequence_arr[tui->sequence].length_ticks - 1;
                if (tui->edit_cursor_tick < last)
                    tui->edit_cursor_tick += last - tui->edit_cursor_tick < tui->ticks_per_col
                        ? last - tui->edit_cursor_tick : tui->ticks_per_col;
            } else if (tui->logical_start_tick <= UINT64_MAX - bar) {
                set_timeline_start(tui, tui->logical_start_tick + bar);
            }
            break;
        case KEY_UP:
        case KEY_DOWN:
            if (tui->mixer_shown) {
                _Atomic(double) *gain = &tui->audio_engine->tracks_arr[tui->selected_track_index].gain;
                double previous = atomic_load_explicit(gain, memory_order_relaxed);
                double db = gain_to_db(previous);
                db += key == KEY_UP ? 1.0 : -1.0;
                double value = db_to_gain(fmax(MIXER_MIN_GAIN_DB, fmin(MIXER_MAX_GAIN_DB, db)));
                if (value != previous) tui->is_dirty = true;
                atomic_store_explicit(gain, value, memory_order_relaxed);
                tui->project->tracks_arr[tui->selected_track_index].gain = value;
            } else if (tui->is_editing) {
                if (key == KEY_UP && tui->edit_cursor_note < 127) tui->edit_cursor_note++;
                if (key == KEY_DOWN && tui->edit_cursor_note > 0) tui->edit_cursor_note--;
            } else {
                if (key == KEY_UP && tui->logical_start_note < 127) tui->logical_start_note++;
                if (key == KEY_DOWN && tui->logical_start_note > 0) tui->logical_start_note--;
            }
            break;
        case '+':
            if (tui->ticks_per_col > 1) tui->ticks_per_col /= 2;
            if (tui->ticks_per_col == 0) tui->ticks_per_col = 1;
            update_sizes(tui);
            break;
        case '-':
            if (tui->ticks_per_col <= UINT32_MAX / 2) tui->ticks_per_col *= 2;
            update_sizes(tui);
            break;
        default:
            break;
    }

follow_cursor:
    if (tui->is_editing && !tui->mixer_shown) {
        if (tui->logical_width_ticks != 0
            && (tui->edit_cursor_tick < tui->logical_start_tick
                || tui->edit_cursor_tick - tui->logical_start_tick
                    >= tui->logical_width_ticks)) {
            tui->logical_start_tick = tui->edit_cursor_tick
                > tui->logical_width_ticks / 2
                ? tui->edit_cursor_tick - tui->logical_width_ticks / 2 : 0;
        }
        if (tui->edit_cursor_note < tui->logical_start_note
            || tui->edit_cursor_note >= tui->logical_start_note + tui->visible_notes) {
            tui->logical_start_note = tui->edit_cursor_note > tui->visible_notes / 2
                ? tui->edit_cursor_note - tui->visible_notes / 2 : 0;
            if (tui->logical_start_note + tui->visible_notes > 128)
                tui->logical_start_note = tui->visible_notes < 128
                    ? 128 - tui->visible_notes : 0;
        }
    }
}

/* Size columns across every row, then spread spare space between columns. */
static void render_header(int cols, int rows, char fields[3][3][1024])
{
    int widths[3] = {0};
    int total = 0;
    int col = 0;
    int available = cols - 4; /* two gaps of at least two columns */

    if (available < 0) return;
    for (int i = 0; i < 3; i++) {
        for (int row = 0; row < rows; row++) {
            size_t length = strlen(fields[row][i]);
            int width = length > (size_t)available ? available : (int)length;
            if (width > widths[i]) widths[i] = width;
        }
        total += widths[i];
    }
    while (total > available) {
        int widest = 0;
        for (int i = 1; i < 3; i++) {
            if (widths[i] > widths[widest]) widest = i;
        }
        widths[widest]--;
        total--;
    }
    for (int i = 0; i < 3; i++) {
        for (int row = 0; row < rows; row++) {
            if (widths[i] > 0) mvaddnstr(row, col, fields[row][i], widths[i]);
        }
        col += widths[i];
        if (i < 2) col += (cols - total) / 2 + (i == 1 ? (cols - total) % 2 : 0);
    }
}

static void render_info(MM_TUI *tui, const MM_Sequence *sequence)
{
    char fields[3][3][1024] = {{{0}}};
    const MM_Track *track = &tui->project->tracks_arr[tui->selected_track_index];
    const MM_SequenceTrack *sequence_track = &sequence->tracks[tui->selected_track_index];
    uint64_t track_length_ticks = 0;
    attr_t header_style = has_colors() ? COLOR_PAIR(FAINT_GRAY) : 0;
    if (!has_colors() || COLORS < 256) header_style |= A_DIM;

    for (size_t i = 0; i < sequence_track->n_clips; i++) {
        if (sequence_track->clips[i].end_tick > track_length_ticks)
            track_length_ticks = sequence_track->clips[i].end_tick;
    }
    attron(header_style);
    snprintf(fields[0][0], sizeof(fields[0][0]), "Project: %s", tui->project->file->name);
    snprintf(fields[0][1], sizeof(fields[0][1]), "Song: %s", tui->project->song->file->name);
    snprintf(fields[0][2], sizeof(fields[0][2]), "File: %s", tui->project->file->filepath);

    snprintf(fields[1][0], sizeof(fields[1][0]), "Sequence: %s", sequence->name);
    snprintf(fields[1][1], sizeof(fields[1][1]), "Length: %g beats", sequence->length_beats);
    snprintf(fields[1][2], sizeof(fields[1][2]), "Sequences: %zu", tui->project->n_sequences);

    snprintf(fields[2][0], sizeof(fields[2][0]), "Track %zu / %zu",
             tui->selected_track_index + 1, tui->project->n_tracks);
    snprintf(fields[2][1], sizeof(fields[2][1]), "Name: %s", track->name);
    snprintf(fields[2][2], sizeof(fields[2][2]), "Length: %g beats",
             (double)track_length_ticks / tui->project->ppqn);
    render_header(tui->cols, tui->mixer_shown ? 3 : 2, fields);
    attroff(header_style);
}

static void render_note_labels(MM_TUI *tui)
{
    int offset;
    for (offset = 0; offset < tui->visible_notes; offset++) {
        int note = tui->logical_start_note + offset;
        int row;
        if (note > 127) break;
        row = note_row(tui, note);
        if (row > 0) {
            mvwprintw(tui->active_track_pane_win_ptr, row, 3, "%s", ALL_NOTES[note % 12]);
            mvwprintw(tui->active_track_pane_win_ptr, row, 5, "%d", note / 12 - 1);
        }
    }
}

static void render_grid(MM_TUI *tui, bool focused)
{
    int grid_cols;
    int offset;
    int col;
    uint64_t view_end;
    uint64_t bar_ticks = (uint64_t)tui->project->ppqn * tui->beats_in_bar;
    uint64_t first_bar;
    uint64_t bar_tick;

    grid_cols = getmaxx(tui->active_track_pane_win_ptr);
    view_end = tui->logical_start_tick + tui->logical_width_ticks;
    for (offset = 0; offset < tui->visible_notes; offset++) {
        int note = tui->logical_start_note + offset;
        int row;
        if (note > 127) break;
        row = note_row(tui, note);
        for (col = GRID_LEFT_LABELS_WIDTH; col < grid_cols - 1; col++) {
            uint64_t tick = tui->logical_start_tick
                          + (uint64_t)(col - GRID_LEFT_LABELS_WIDTH)
                          * tui->ticks_per_col;
            if ((tick / tui->project->ppqn) % 2 == 0)
                mvwaddch(tui->active_track_pane_win_ptr, row, col, '_');
        }
    }

    first_bar = tui->logical_start_tick / bar_ticks * bar_ticks;

    if (first_bar < tui->logical_start_tick) first_bar += bar_ticks;
    
    for (bar_tick = first_bar; bar_tick <= view_end; bar_tick += bar_ticks) {
        uint64_t bar_number = bar_tick / bar_ticks + 1;
        col = GRID_LEFT_LABELS_WIDTH
            + (int)((bar_tick - tui->logical_start_tick) / tui->ticks_per_col);

        if (col >= grid_cols - 1) break;

        wattron(tui->active_track_pane_win_ptr, COLOR_PAIR(GREEN_ON_BLK));

        for (offset = 0; offset < tui->visible_notes; offset++) {
            int row = note_row(tui, tui->logical_start_note + offset) - 1;
            if (row > 0) mvwaddch(tui->active_track_pane_win_ptr, row, col, '\'');
        }
        if (focused && col + 2 < grid_cols - 6)
            mvwprintw(tui->active_track_pane_win_ptr, 1, col + 2, "BAR%" PRIu64, bar_number);

        wattroff(tui->active_track_pane_win_ptr, COLOR_PAIR(GREEN_ON_BLK));

        if (UINT64_MAX - bar_tick < bar_ticks) break;
    }
}

static void render_midi(MM_TUI *tui, const MM_SequenceTrack *track, bool focused)
{
    int grid_rows;
    int grid_cols;
    uint64_t view_end;
    size_t clip_index;

    getmaxyx(tui->active_track_pane_win_ptr, grid_rows, grid_cols);
    (void)grid_rows;

    view_end = tui->logical_start_tick + tui->logical_width_ticks;

    for (clip_index = 0; clip_index < track->n_clips; clip_index++) {
        const MM_Clip *clip = &track->clips[clip_index];
        uint64_t cycle_start = clip->start_tick;

        if (clip->loop && tui->logical_start_tick > cycle_start)
            cycle_start += ((tui->logical_start_tick - cycle_start)
                         / clip->source_duration_ticks) * clip->source_duration_ticks;

        while (cycle_start < clip->end_tick && cycle_start < view_end) {
            size_t event_index;
            
            for (event_index = 0; event_index < clip->midi->track.n_events; event_index++) {
                const MM_MidiEvent *event = &clip->midi->track.event_arr[event_index];
                uint64_t start;
                uint64_t end;
                size_t end_event_index;
                int row;
                int start_col;
                int end_col;
                int col;
            
                if (event->status_code != MIDI_NOTE_ON || !event->next) continue;
            
                end_event_index = (size_t)(event->next - clip->midi->track.event_arr);
                start = cycle_start + clip->project_event_ticks[event_index];
                end = cycle_start + clip->project_event_ticks[end_event_index];
            
                if (start >= clip->end_tick || start >= view_end
                    || end <= tui->logical_start_tick || end <= start) continue;
            
                if (end > clip->end_tick) end = clip->end_tick;
            
                row = note_row(tui, event->note_number);
            
                if (row <= 0) continue;
            
                start_col = start <= tui->logical_start_tick
                    ? GRID_LEFT_LABELS_WIDTH
                    : GRID_LEFT_LABELS_WIDTH
                    + (int)((start - tui->logical_start_tick) / tui->ticks_per_col);
            
                end_col = end >= view_end ? grid_cols - 2
                    : GRID_LEFT_LABELS_WIDTH
                    + (int)((end - 1 - tui->logical_start_tick) / tui->ticks_per_col);
            
                if (start_col >= grid_cols - 1 || end_col < GRID_LEFT_LABELS_WIDTH)
                    continue;
            
                if (end_col < start_col) end_col = start_col;
            
                attr_t onset_style = has_colors()
                    ? COLOR_PAIR(focused ? BLACK_ON_CYAN : GRAY_BLOCK) : A_REVERSE;
                attr_t body_style = has_colors()
                    ? COLOR_PAIR(focused ? BLACK_ON_GREEN : GRAY_BLOCK) : A_REVERSE;
            
                if (focused && tui->punching && clip_index == tui->punch_note.clip
                    && cycle_start == tui->punch_note.cycle && event_index == tui->punch_note.event)
                    onset_style = body_style = has_colors() ? COLOR_PAIR(BLACK_ON_RED) : A_REVERSE | A_BOLD;
                wattron(tui->active_track_pane_win_ptr, onset_style);
                mvwaddch(tui->active_track_pane_win_ptr, row, start_col, ' ');
                wattroff(tui->active_track_pane_win_ptr, onset_style);
                wattron(tui->active_track_pane_win_ptr, body_style);

                for (col = start_col + 1; col <= end_col && col < grid_cols - 1; col++)
                    mvwaddch(tui->active_track_pane_win_ptr, row, col, ' ');
                wattroff(tui->active_track_pane_win_ptr, body_style);
            }

            if (!clip->loop
                || clip->source_duration_ticks >= clip->end_tick - cycle_start)
                break;
            cycle_start += clip->source_duration_ticks;
        }
    }
}

static void render_cursor(MM_TUI *tui)
{
    int grid_rows;
    int grid_cols;
    uint64_t tick = active_sequence_tick(tui);
    int col;

    if (tick < tui->logical_start_tick
        || tick >= tui->logical_start_tick + tui->logical_width_ticks) { return; }

    getmaxyx(tui->active_track_pane_win_ptr, grid_rows, grid_cols);

    col = GRID_LEFT_LABELS_WIDTH 
        + (int)((tick - tui->logical_start_tick) / tui->ticks_per_col);

    if (col < GRID_LEFT_LABELS_WIDTH || col >= grid_cols - 1) return;


    for (int row = 2; row < grid_rows - 1; row++) {

        chtype underlying = mvwinch(tui->active_track_pane_win_ptr, row, col);
        int pair = PAIR_NUMBER(underlying);
        if (pair == BLACK_ON_RED && tui->punching) {
            mvwaddch(tui->active_track_pane_win_ptr, row, col,
                     COLOR_PAIR(BLACK_ON_RED) | ACS_VLINE);
            continue;
        }
        int cursor_pair = pair == BLACK_ON_CYAN || pair == BLACK_ON_GREEN
            ? BLACK_ON_YELLOW_CURSOR : WHITE_ON_BLK;
        
        mvwaddch(tui->active_track_pane_win_ptr,
            row,
            col,
            (has_colors() ? COLOR_PAIR(cursor_pair) : A_REVERSE) | ' ');
    }

}

static void render_pitch_guide(MM_TUI *tui)
{
    WINDOW *win = tui->active_track_pane_win_ptr;
    int row = note_row(tui, tui->edit_cursor_note);
    if (row <= 0) return;
    chtype style = has_colors() ? COLOR_PAIR(WHITE_ON_BLK) : A_REVERSE;
    mvwhline(win, row, GRID_LEFT_LABELS_WIDTH, style | ' ',
             getmaxx(win) - GRID_LEFT_LABELS_WIDTH - 1);
}

static void render_transport_footer(MM_TUI *tui)
{
    uint64_t tick = active_sequence_tick(tui);
    uint64_t ticks_per_beat = tui->project->ppqn;
    uint64_t ticks_per_bar = ticks_per_beat * tui->beats_in_bar;
    uint64_t bar_number = tick / ticks_per_bar + 1;
    uint64_t beat_number = (tick % ticks_per_bar) / ticks_per_beat + 1;
    uint64_t beat_tick = tick % ticks_per_beat;
    
    double elapsed = atomic_load_explicit(&tui->audio_engine->posted_audio_time,
                                          memory_order_relaxed);
    unsigned int minutes = (unsigned int)(elapsed / 60.0);
    unsigned int seconds = (unsigned int)elapsed % 60;
    unsigned int centiseconds = (unsigned int)(elapsed * 100.0) % 100;
    unsigned int bpm = atomic_load_explicit(&tui->audio_engine->tempo,
                                            memory_order_relaxed);
    const char *mode = tui->punching ? "PUNCH" : tui->is_editing ? "EDIT" : "READ";
    char indicator[32];
    snprintf(indicator, sizeof(indicator), "%s%s", mode, tui->is_dirty ? " (dirty)" : "");
    int indicator_col = tui->cols - 1 - (int)strlen(indicator);
    int left_width = indicator_col - 2;
    char status[256];

    attron(A_REVERSE);
    mvhline(tui->rows - 1, 0, ' ', tui->cols);
    /* Reserve the right corner even while a numeric entry prompt is open. */
    if (tui->bpm_editing) {
        snprintf(status, sizeof(status), "Tempo 20-300: %s  Enter / Esc", tui->bpm_input);
        mvaddnstr(tui->rows - 1, 1, status, left_width);
    } else if (tui->sequence_editing) {
        snprintf(status, sizeof(status), "Sequence 1-%zu: %s  Enter / Esc",
                 tui->project->n_sequences, tui->sequence_input);
        mvaddnstr(tui->rows - 1, 1, status, left_width);
    } else {
        /* ncursesw decodes these UTF-8 symbols using the terminal locale. */
        mvaddstr(tui->rows - 1, 1, MB_CUR_MAX > 1
                 ? (tui->is_playing ? "▶" : "■")
                 : (tui->is_playing ? ">" : "#"));
        snprintf(status, sizeof(status), "%03" PRIu64 "|%02" PRIu64 "|%03" PRIu64
                 "  %02u:%02u.%02u  BPM %u", bar_number, beat_number, beat_tick,
                 minutes, seconds, centiseconds, bpm);
        mvaddnstr(tui->rows - 1, 3, status, left_width - 2);
    }
    attroff(A_REVERSE);

    attr_t style = A_BOLD | A_REVERSE;
    if (has_colors()) {
        short color = tui->punching ? MODE_PUNCH : tui->is_editing ? MODE_EDIT : WHITE_ON_BLK;
        style = A_BOLD | COLOR_PAIR(color);
    }
    attrset(style);
    mvaddstr(tui->rows - 1, indicator_col, indicator);
    attrset(A_NORMAL);
    wnoutrefresh(stdscr);
}

typedef struct {
    const char *keys;
    const char *description;
} MM_HelpEntry;

static void resize_dialog(MM_TUI *tui, int width, int height)
{
    if (width > tui->cols - 4) width = tui->cols - 4;
    if (height > tui->rows - 2) height = tui->rows - 2;
    if (width == getmaxx(tui->modal_win) && height == getmaxy(tui->modal_win)) return;
    if (wresize(tui->modal_win, height, width) == ERR) return;
    move_panel(tui->modal_panel, (tui->rows - height) / 2, (tui->cols - width) / 2);
}

static void render_help(MM_TUI *tui)
{
    const MM_HelpEntry common[] = {
        {"Space", tui->is_editing ? "Select or create note (PUNCH)" : "Play / pause from cursor"},
        {"e", tui->is_editing ? "Return to READ" : "Enter EDIT"},
        {"Arrows", tui->is_editing ? "Move cursor" : "Pan view"},
        {"+ / -", "Zoom in / out"},
        {"Tab / Shift+Tab", "Focus next / previous pane"},
        {"1-4", "Load track into focused pane"},
        {"[ / ]", "Previous / next sequence"},
        {"g <number> Enter", "Go to sequence"},
        {"G (READ)", "Select song"},
        {"m", "Open mixer"},
        {"t", "Set tempo"},
        {"w", "Configure track wave"},
        {"d (READ sampler)", "Open MPC pads"},
        {"Home", "Cursor to sequence start"},
        {tui->is_editing ? "Esc" : "s", tui->is_editing ? "Return to READ" : "Stop at sequence start"},
        {"q", "Quit"},
        {"? / F1", "Show / close help"},
        {"c", "Copy note under cursor"},
        {"v", "Paste note at cursor"}
    };
    const MM_HelpEntry punch[] = {
        {"c", "Copy selected note"},
        {"Left / Right", "Move cursor within event"},
        {"h / l", "Move event backward / forward"},
        {"j / k", "Move event down / up a semitone"},
        {"s then Left", "Trim before cursor"},
        {"s then Right", "Trim after cursor"},
        {"r then Left", "Resize: shorten by one grid step"},
        {"r then Right", "Resize: extend by one grid step"},
        {"Delete / Backspace", "Delete selected note; return to EDIT"},
        {"q", "Quit"},
        {"Esc", "Return to EDIT"},
        {"? / F1", "Show / close help"}
    };
    const MM_HelpEntry mixer[] = {
        {"Left / Right", "Select previous / next track"},
        {"1-4", "Select track"},
        {"Up / Down", "Adjust gain in dB"},
        {"t", "Set tempo"},
        {"w", "Configure selected track wave"},
        {"m / Esc", "Close mixer"},
        {"G (READ)", "Select song"},
        {"? / F1", "Show / close help"},
        {"q", "Quit"}
    };
    const MM_HelpEntry *entries = common;
    size_t count = sizeof(common) / sizeof(*common) - (tui->is_editing ? 0 : 2);
    const char *mode = tui->is_editing ? "EDIT" : "READ";
    if (tui->punching) {
        entries = punch;
        count = sizeof(punch) / sizeof(*punch);
        mode = "PUNCH";
    } else if (tui->mixer_shown) {
        entries = mixer;
        count = sizeof(mixer) / sizeof(*mixer);
        mode = "Mixer";
    }

    resize_dialog(tui, 78, (int)count + 5);
    WINDOW *w = tui->modal_win;
    int width = getmaxx(w);
    int height = getmaxy(w);
    int key_width = 0;
    for (size_t i = 0; i < count; i++) {
        int length = (int)strlen(entries[i].keys);
        if (length > key_width) key_width = length;
    }
    int divider = key_width + 3;
    int description_col = divider + 2;
    size_t visible = (size_t)(height - 5);
    size_t max_scroll = count > visible ? count - visible : 0;
    if (tui->help_scroll > max_scroll) tui->help_scroll = max_scroll;

    werase(w);
    box(w, 0, 0);
    mvwprintw(w, 0, 2, " %s help ", mode);
    mvwvline(w, 1, divider, ACS_VLINE, height - 3);
    mvwhline(w, 2, 1, ACS_HLINE, width - 2);
    mvwaddch(w, 2, divider, ACS_PLUS);
    wattron(w, A_BOLD);
    mvwaddstr(w, 1, 2, "Keys");
    mvwaddstr(w, 1, description_col, "Description");
    wattroff(w, A_BOLD);
    for (size_t row = 0; row < visible && tui->help_scroll + row < count; row++) {
        const MM_HelpEntry *entry = &entries[tui->help_scroll + row];
        wattron(w, A_BOLD);
        mvwaddnstr(w, 3 + (int)row, 2, entry->keys, key_width);
        wattroff(w, A_BOLD);
        mvwaddnstr(w, 3 + (int)row, description_col, entry->description,
                  width - description_col - 2);
    }
    const char *footer = max_scroll ? "Up/Down: scroll  Esc: close" : "Esc: close";
    mvwaddnstr(w, height - 2, 2, footer, width - 4);
}

static void render_songs(MM_TUI *tui)
{
    size_t count = tui->project->n_songs;
    int height = count > (size_t)(tui->rows - 7) ? tui->rows - 2 : (int)count + 5;
    resize_dialog(tui, 72, height);
    WINDOW *w = tui->modal_win;
    int width = getmaxx(w);
    height = getmaxy(w);
    size_t visible = (size_t)(height - 5);
    size_t start = tui->song_selection >= visible ? tui->song_selection - visible + 1 : 0;
    werase(w);
    box(w, 0, 0);
    mvwprintw(w, 0, 2, " Songs (%zu/%zu) ", tui->song_selection + 1, count);
    for (size_t row = 0; row < visible && start + row < count; row++) {
        size_t index = start + row;
        const MM_File_Song *song = tui->project->songs[index].file;
        char label[512];
        snprintf(label, sizeof(label), "%c %s (%s)",
                 index == tui->project->active_song ? '*' : ' ', song->name, song->id);
        if (index == tui->song_selection) wattron(w, A_REVERSE);
        mvwaddnstr(w, 2 + (int)row, 2, label, width - 4);
        if (index == tui->song_selection) wattroff(w, A_REVERSE);
    }
    mvwaddnstr(w, height - 2, 2, "Up/Down: select  Enter: open  Esc: cancel", width - 4);
}

static void render_mpc(MM_TUI *tui)
{
    const MM_Track *track = &tui->project->tracks_arr[tui->selected_track_index];
    size_t columns = mpc_columns(tui);
    size_t rows = (track->n_pads + columns - 1) / columns;
    size_t max_rows = (size_t)(tui->rows - 6) / 5;
    if (!max_rows) max_rows = 1;
    if (rows > max_rows) rows = max_rows;
    resize_dialog(tui, 78, (int)rows * 5 + 4);
    WINDOW *w = tui->modal_win;
    int width = getmaxx(w);
    int cell_width = (width - 2) / (int)columns;
    size_t visible = rows * columns;
    size_t start = (tui->mpc_selection / visible) * visible;
    werase(w);
    box(w, 0, 0);
    mvwprintw(w, 0, 2, " MPC %zu/%zu ", tui->mpc_selection + 1, track->n_pads);
    for (size_t slot = 0; slot < visible && start + slot < track->n_pads; slot++) {
        size_t index = start + slot;
        const MM_SamplerPad *pad = &track->pads[index];
        const char *path = pad->sample->file->sample_path;
        const char *filename = strrchr(path, '/');
        filename = filename ? filename + 1 : path;
        int y = 1 + (int)(slot / columns) * 5;
        int x = 1 + (int)(slot % columns) * cell_width;
        if (index == tui->mpc_selection) wattron(w, A_REVERSE);
        mvwhline(w, y, x, ACS_HLINE, cell_width);
        mvwhline(w, y + 4, x, ACS_HLINE, cell_width);
        mvwvline(w, y, x, ACS_VLINE, 5);
        mvwvline(w, y, x + cell_width - 1, ACS_VLINE, 5);
        mvwaddch(w, y, x, ACS_ULCORNER);
        mvwaddch(w, y, x + cell_width - 1, ACS_URCORNER);
        mvwaddch(w, y + 4, x, ACS_LLCORNER);
        mvwaddch(w, y + 4, x + cell_width - 1, ACS_LRCORNER);
        mvwaddnstr(w, y + 1, x + 2, filename, cell_width - 4);
        mvwprintw(w, y + 2, x + 2, "Key: %c", pad->file->keybind);
        mvwprintw(w, y + 3, x + 2, "Gain: %+.1f dB", gain_to_db(pad->gain));
        if (index == tui->mpc_selection) wattroff(w, A_REVERSE);
    }
    mvwaddnstr(w, getmaxy(w) - 2, 2, "Arrows: focus  +/- or PgUp/Dn: gain  Esc: close", width - 4);
}

static void render_dialog(MM_TUI *tui)
{
    if (!tui->dialog) return;
    if (tui->dialog == MM_DIALOG_MPC) {
        render_mpc(tui);
        return;
    }
    if (tui->dialog == MM_DIALOG_HELP) {
        render_help(tui);
        return;
    }
    if (tui->dialog == MM_DIALOG_SONG) {
        render_songs(tui);
        return;
    }
    resize_dialog(tui, 64, 14);
    WINDOW *w = tui->modal_win;
    werase(w);
    box(w, 0, 0);
    MM_WaveEditor_draw(tui->wave_draft, tui->project, w);
}

static void render_mixer(MM_TUI *tui)
{
    const int slot_count = MM_MAX_TRACKS;
    const int meter_width = 8;
    const int track_area_width = tui->cols - meter_width;
    const int meter_left = track_area_width;
    size_t i;
    int slot_top = TOP_BAR_HEIGHT + 1;
    int slot_bottom = tui->rows - 2;
    mvaddnstr(TOP_BAR_HEIGHT, 0, "Mixer  Up/Down: gain  Left/Right: track  t: tempo  m/Esc: close",
              tui->cols - 1);
    for (i = 0; i < MM_MAX_TRACKS; i++) {
        int left = (int)i * track_area_width / slot_count;
        int right = (int)(i + 1) * track_area_width / slot_count - 1;
        int width;
        int center;
        int bottom = tui->rows - 5;
        int bar_height = bottom - (slot_top + 3) + 1;
        int row;

        if (i + 1 == MM_MAX_TRACKS) right = tui->cols - 1;
        width = right - left + 1;
        center = left + width / 2;
        if (width < 1) continue;
        if (i < tui->project->n_tracks) {
            double gain = atomic_load_explicit(&tui->audio_engine->tracks_arr[i].gain,
                                               memory_order_relaxed);
            double gain_db = gain_to_db(gain);
            if (bar_height < 1) bar_height = 1;
            mvaddnstr(slot_top + 1, left + 2, tui->project->tracks_arr[i].name,
                      width > 4 ? width - 4 : 1);
            for (row = 0; row < bar_height; row++) {
                int y = bottom - row;
                double row_db = MIXER_MIN_GAIN_DB
                              + (double)(row + 1) / bar_height * -MIXER_MIN_GAIN_DB;
                if (gain_db >= row_db) {
                    wattron(stdscr, COLOR_PAIR(BLACK_ON_GREEN));
                    mvaddch(y, center, ' ');
                    wattroff(stdscr, COLOR_PAIR(BLACK_ON_GREEN));
                } else mvaddch(y, center, '|');
            }
            mvprintw(bottom + 1, center - 3, "%5.1fdB", gain_db);
            if (i == tui->selected_track_index) mvaddch(bottom + 2, center, '^');
        } else {
            mvprintw(slot_top + 1, left + 2, "Track %zu", i + 1);
            mvprintw(slot_top + 3, left + 2, "inactive");
        }

        mvaddch(slot_top, left, ACS_ULCORNER);
        mvaddch(slot_top, right, ACS_URCORNER);
        mvaddch(slot_bottom, left, ACS_LLCORNER);
        mvaddch(slot_bottom, right, ACS_LRCORNER);
        mvhline(slot_top, left + 1, ACS_HLINE, width - 2);
        mvhline(slot_bottom, left + 1, ACS_HLINE, width - 2);
        mvvline(slot_top + 1, left, ACS_VLINE, slot_bottom - slot_top - 1);
        mvvline(slot_top + 1, right, ACS_VLINE, slot_bottom - slot_top - 1);
    }

    {
        double peak = atomic_load_explicit(&tui->audio_engine->posted_output_peak,
                                           memory_order_relaxed);
        double peak_db = output_peak_to_db(peak);
        int meter_x = meter_left + meter_width / 2;
        int bottom = tui->rows - 5;
        int bar_height = bottom - (slot_top + 3) + 1;
        int filled;
        int row;
        if (bar_height < 1) bar_height = 1;
        filled = peak_db <= -MIXER_METER_RANGE_DB ? 0
            : (int)ceil((peak_db + MIXER_METER_RANGE_DB)
                        / MIXER_METER_RANGE_DB * bar_height);
        if (filled > bar_height) filled = bar_height;
        mvaddstr(slot_top + 1, meter_left + 1, "dBFS");
        for (row = 0; row < bar_height; row++) {
            int y = bottom - row;
            double row_db = -MIXER_METER_RANGE_DB
                          + (double)(row + 1) / bar_height * MIXER_METER_RANGE_DB;
            short color = row_db >= -3.0 ? METER_RED
                        : row_db >= -12.0 ? METER_YELLOW : METER_GREEN;
            if (row < filled) {
                wattron(stdscr, COLOR_PAIR(color));
                mvaddch(y, meter_x, ' ');
                wattroff(stdscr, COLOR_PAIR(color));
            } else mvaddch(y, meter_x, '|');
        }
        mvprintw(bottom + 1, meter_left, "%5.1fdB", peak_db);
        mvaddch(slot_top, meter_left, ACS_ULCORNER);
        mvaddch(slot_top, tui->cols - 1, ACS_URCORNER);
        mvaddch(slot_bottom, meter_left, ACS_LLCORNER);
        mvaddch(slot_bottom, tui->cols - 1, ACS_LRCORNER);
        mvvline(slot_top + 1, meter_left, ACS_VLINE, slot_bottom - slot_top - 1);
        mvvline(slot_top + 1, tui->cols - 1, ACS_VLINE, slot_bottom - slot_top - 1);
    }
}

int MM_TUI_render(MM_TUI *tui)
{
    size_t sequence_index;
    MM_Sequence *sequence;

    if (!tui || !tui->curses_initialized) return -1;
    erase();
    if (tui->rows < MIN_ROWS || tui->cols < MIN_COLS) {
        mvprintw(0, 0, "Terminal too small (minimum %dx%d)", MIN_COLS, MIN_ROWS);
        refresh();
        return 0;
    }
    if (!tui->active_track_pane_win_ptr || !tui->playback_derwin) return -1;

    if (tui->start_screen) {
        int logo_height = (int)(sizeof(MINIMIDI_LOGO) / sizeof(MINIMIDI_LOGO[0]));
        int logo_width = (int)strlen(MINIMIDI_LOGO[0]);
        int x = tui->cols > logo_width ? (tui->cols - logo_width) / 2 : 0;
        int y = tui->rows > logo_height ? (tui->rows - logo_height) / 2 - 1 : 0;
        erase();
        for (int col = 1; col < tui->cols - 1; col += 3) {
            unsigned int seed = (unsigned int)col * 17U + tui->splash_frame / 12U;
            int dot_y = 1 + (int)(seed % (unsigned int)(tui->rows - 2));
            if (has_colors()) attron(COLOR_PAIR(GREEN_ON_BLK) | A_DIM);
            else attron(A_DIM);
            mvaddch(dot_y, col, '.');
            if (has_colors()) attroff(COLOR_PAIR(GREEN_ON_BLK) | A_DIM);
            else attroff(A_DIM);
        }
        for (int row = 0; row < logo_height && y + row < tui->rows - 1; row++) {
            if (has_colors()) attron(COLOR_PAIR(SPLASH_WHITE) | A_BOLD);
            else attron(A_BOLD);
            mvaddnstr(y + row, x, MINIMIDI_LOGO[row], tui->cols - x);
            if (has_colors()) attroff(COLOR_PAIR(SPLASH_WHITE) | A_BOLD);
            else attroff(A_BOLD);
        }
        if (tui->rows > 1) {
            const char *prompt = "Press any key to continue";
            int prompt_x = tui->cols > (int)strlen(prompt)
                ? (tui->cols - (int)strlen(prompt)) / 2 : 0;
            mvaddnstr(tui->rows - 2, prompt_x, prompt, tui->cols - prompt_x);
        }
        tui->splash_frame++;
        refresh();
        return 0;
    }

    if (tui->is_playing && tui->seek_serial == atomic_load(&tui->audio_engine->posted_seek)) {
        tui->edit_cursor_tick = atomic_load(&tui->audio_engine->posted_sequence_tick);
        tui->sequence = atomic_load(&tui->audio_engine->posted_sequence_index);
        tui->is_playing = atomic_load(&tui->audio_engine->posted_playing);
    }
    update_sizes(tui);
    sequence_index = active_sequence_index(tui);
    sequence = &tui->project->sequence_arr[sequence_index];

    render_info(tui, sequence);
    if (tui->mixer_shown) {
        render_mixer(tui);
        render_dialog(tui);
        render_transport_footer(tui);
        wnoutrefresh(stdscr);
        update_panels();
        doupdate();
        return 0;
    }

    save_focused_pane(tui);
    wnoutrefresh(stdscr);
    for (size_t i = 0; i < tui->n_panes; i++) {
        MM_TUI pane_view = *tui;
        MM_TUI_TrackPane *pane = &tui->panes[i];
        char label[1024];
        uint64_t length_ticks = 0;
        const MM_SequenceTrack *track = &sequence->tracks[pane->track_index];
        pane_view.active_track_pane_win_ptr = pane->window;
        pane_view.selected_track_index = pane->track_index;
        pane_view.logical_start_tick = pane->start_tick;
        pane_view.logical_start_note = pane->start_note;
        update_sizes(&pane_view);
        pane->start_tick = pane_view.logical_start_tick;
        werase(pane->window);
        box(pane->window, '|', '=');
        render_note_labels(&pane_view);
        render_grid(&pane_view, i == tui->focused_pane);

        if (i != tui->focused_pane) render_cursor(&pane_view);

        for (size_t clip = 0; clip < track->n_clips; clip++) {
            if (track->clips[clip].end_tick > length_ticks)
                length_ticks = track->clips[clip].end_tick;
        }

        snprintf(label, sizeof(label), " %sTrack %zu / %zu | %s | Length: %g beats ",
                 i == tui->focused_pane ? "> " : "", pane->track_index + 1,
                 tui->project->n_tracks, tui->project->tracks_arr[pane->track_index].name,
                 (double)length_ticks / tui->project->ppqn);
        mvwaddnstr(pane->window, 0, 2, label, tui->cols - 4);

        if (i != tui->focused_pane) {
            attr_t style = has_colors() ? COLOR_PAIR(FAINT_GRAY) : 0;
            if (!has_colors() || COLORS < 256) style |= A_DIM;
            for (int row = 0; row < getmaxy(pane->window); row++)
                mvwchgat(pane->window, row, 0, -1, style & A_ATTRIBUTES,
                         has_colors() ? FAINT_GRAY : 0, NULL);
        }
        if (i == tui->focused_pane && tui->is_editing) render_pitch_guide(&pane_view);
        render_midi(&pane_view, track, i == tui->focused_pane);
        if (i == tui->focused_pane) render_cursor(&pane_view);
        wnoutrefresh(pane->window);
    }
    load_focused_pane(tui);
    update_sizes(tui);
    render_dialog(tui);

    render_transport_footer(tui);
    update_panels();
    doupdate();
    return 0;
}



int MM_TUI_init( MM_TUI *tui,
    MM_Project *project,
    MM_Ring_Buffer *cmd_queue,
    MM_AudioEngine *audio_engine )
{
    log_debug("%s", "MM_TUI_init() - entering");
    if (!tui || !project || !cmd_queue || !audio_engine || project->n_tracks == 0)
        return -1;
    
    memset(tui, 0, sizeof(*tui));
    
    tui->project = project;
    tui->cmd_queue = cmd_queue;
    tui->audio_engine = audio_engine;
    tui->ticks_per_col = project->ppqn / 4;
    
    if (tui->ticks_per_col == 0) tui->ticks_per_col = 1;
    
    tui->beats_in_bar = project->song->file->beat_per_bar;
    tui->fps = 30;
    tui->is_running = true;
    tui->start_screen = true;
    // always start in read mode.
    tui->is_editing = false;

    setlocale(LC_CTYPE, "");
    
    if (!initscr()) return -1;
    
    tui->curses_initialized = true;
    tui->song_waves = calloc(project->n_songs, sizeof(*tui->song_waves));
    if (!tui->song_waves) {
        MM_TUI_destroy(tui);
        return -1;
    }
    tui->waves = tui->song_waves[project->active_song];

    raw();
    noecho();
    keypad(stdscr, TRUE);
    if (!getenv("ESCDELAY")) set_escdelay(DEFAULT_ESCAPE_DELAY_MS);
    curs_set(0);

    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(RED_ON_BLK, COLOR_RED, COLOR_WHITE);
        init_pair(GREEN_ON_BLK, COLOR_GREEN, COLOR_BLACK);
        init_pair(BLACK_ON_CYAN, COLOR_BLACK, COLOR_CYAN);
        init_pair(BLACK_ON_GREEN, COLOR_BLACK, COLOR_MAGENTA);
        init_pair(BLACK_ON_YELLOW, COLOR_BLACK, COLOR_YELLOW);
        init_pair(BLACK_ON_RED, COLOR_BLACK, COLOR_RED);
        init_pair(WHITE_ON_BLK, COLOR_BLACK, COLOR_WHITE);
        init_pair(BLACK_ON_YELLOW_CURSOR, COLOR_BLACK, COLOR_YELLOW);
        init_pair(METER_GREEN, COLOR_BLACK, COLOR_GREEN);
        init_pair(METER_YELLOW, COLOR_BLACK, COLOR_YELLOW);
        init_pair(METER_RED, COLOR_BLACK, COLOR_RED);
        init_pair(SPLASH_WHITE, COLOR_WHITE, COLOR_BLACK);
        init_pair(FAINT_GRAY, COLORS >= 256 ? 244 : COLOR_WHITE, -1);
        init_pair(GRAY_BLOCK, COLOR_BLACK, COLORS >= 256 ? 244 : COLOR_WHITE);
        init_pair(MODE_EDIT, COLOR_RED, COLOR_WHITE);
        init_pair(MODE_PUNCH, COLOR_MAGENTA, COLOR_WHITE);
    }
    log_debug("%s", "MM_TUI_init() - init ncurses");
    
    if (create_windows(tui) != 0) {
        MM_TUI_destroy(tui);
        return -1;
    }
    snap_to_first_event(tui);
    log_debug("%s", "MM_TUI_init(): done");
    return 0;
}

int MM_TUI_step(MM_TUI *tui)
{
    int rows;
    int cols;
    if (!tui || !tui->curses_initialized) return -1;
    /* A key wakes us immediately. The timeout refreshes playback and the splash. */
    wtimeout(stdscr, tui->start_screen && !tui->splash_frame ? 0 : (int)(1000 / tui->fps));
    int key = getch();
    getmaxyx(stdscr, rows, cols);
    if (rows != tui->rows || cols != tui->cols) {
        if (tui->punching) punch_key(tui, 27);
        if (tui->dialog && tui->modal_panel) {
            close_dialog(tui, false);
            tui->dialog = MM_DIALOG_NONE;
        }
        if (create_windows(tui) != 0) return -1;
    }
    wtimeout(stdscr, 0);
    size_t previous_focus = tui->focused_pane;
    for (int count = 0; key != ERR; count++) {
        if (key == '\r') key = '\n';
        handle_input(tui, key);
        if (!tui->is_running) return 0;
        if (count + 1 == MAX_KEYS_PER_REDRAW || key == KEY_RESIZE) break;
        key = getch();
    }
    if (tui->focused_pane != previous_focus && create_windows(tui) != 0) return -1;
    return MM_TUI_render(tui);
}

int MM_TUI_destroy(MM_TUI *tui)
{
    if (!tui) return -1;
    for (size_t song = 0; tui->song_waves && song < tui->project->n_songs; song++) {
        for (size_t i = 0; i < MM_MAX_TRACKS; i++) {
            MM_WaveEditor *wave = tui->song_waves[song][i];
            if (wave) MM_WaveExpr_free(wave->root);
            free(wave);
        }
    }
    free(tui->song_waves);
    if (tui->wave_draft) MM_WaveExpr_free(tui->wave_draft->root);
    free(tui->wave_draft);
    destroy_windows(tui);
    if (tui->curses_initialized) {
        endwin();
        tui->curses_initialized = false;
    }
    return 0;
}
