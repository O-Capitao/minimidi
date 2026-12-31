#ifndef MM_TUI_H
#define MM_TUI_H

#include "audio/minimidi-audio.h"
#include "common/globals.h"
#include "project/minimidi-proj.h"
#include "common/minimidi-rb.h"

#include "minimidi-edit.h"
#include "minimidi-wave.h"

#include <ncurses.h>
#include <panel.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct MM_TUI_TrackPane {
    WINDOW *window;
    size_t track_index;
    uint64_t start_tick;
    int start_note;
    bool initialized;
} MM_TUI_TrackPane;

typedef struct MM_TUI {
    MM_Project *project;
    MM_Ring_Buffer *cmd_queue;
    MM_AudioEngine *audio_engine;

    WINDOW *active_track_pane_win_ptr;
    MM_TUI_TrackPane panes[MM_MAX_TRACKS];

    size_t n_panes;
    size_t focused_pane;
    WINDOW *playback_derwin;
    WINDOW *modal_win;
    PANEL *modal_panel;

    size_t selected_track_index;
    uint64_t logical_start_tick;
    uint64_t logical_width_ticks;
    unsigned int ticks_per_col;
    unsigned int beats_in_bar;
    unsigned int fps;

    int logical_start_note;
    int visible_notes;
    int rows;
    int cols;

    // edit mode - cursor
    uint64_t edit_cursor_tick;
    int edit_cursor_note;

    bool is_running;
    bool is_playing;
    enum { MM_DIALOG_NONE, MM_DIALOG_HELP, MM_DIALOG_WAVE, MM_DIALOG_SONG, MM_DIALOG_MPC } dialog;
    MM_WaveEditor *(*song_waves)[MM_MAX_TRACKS]; /* owned per-song session waves */
    MM_WaveEditor **waves; /* borrowed active song's wave slots */
    size_t song_selection;
    size_t mpc_selection;
    MM_WaveEditor *wave_draft;
    size_t help_scroll;
    size_t sequence;
    unsigned int seek_serial;
    bool punching, trim_pending, resize_pending, sequence_editing;
    char sequence_input[24];
    size_t sequence_input_length;
    MM_EditNote punch_note;
    MM_NoteClipboard clipboard;
    bool mixer_shown;
    bool bpm_editing;
    bool start_screen;
    bool is_editing;
    bool is_dirty; /* Set by committed session edits, cleared when a project is loaded. */

    unsigned int splash_frame;
    char bpm_input[5];
    size_t bpm_input_length;
    bool curses_initialized;

} MM_TUI;

int MM_TUI_init(MM_TUI *tui, MM_Project *project,
                MM_Ring_Buffer *cmd_queue, MM_AudioEngine *audio_engine);
int MM_TUI_step(MM_TUI *tui);
int MM_TUI_render(MM_TUI *tui);
int MM_TUI_destroy(MM_TUI *tui);

#endif
