#ifndef MM_TUI_H
#define MM_TUI_H

#include "audio/minimidi-audio.h"
#include "common/globals.h"
#include "project/minimidi-proj.h"
#include "common/minimidi-rb.h"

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
    unsigned int playhead_ticks;
    int playhead_note[MM_MAX_TRACKS];

    bool is_running;
    bool is_playing;
    bool modal_shown;
    bool mixer_shown;
    bool bpm_focused;
    bool bpm_editing;
    bool start_screen;
    bool is_editing;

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
