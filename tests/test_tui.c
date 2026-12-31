#define _POSIX_C_SOURCE 200809L

#include "tui/minimidi-tui.h"
#include "sampler-fixtures.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned int checks, failures;

#define CHECK(condition) do { \
    checks++; \
    if (!(condition)) { \
        failures++; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    } \
} while (0)

static void key(MM_TUI *tui, int value)
{
    CHECK(ungetch(value) != ERR);
    CHECK(MM_TUI_step(tui) == 0);
}

static void test_mpc(MM_TUI *tui, MM_Project *project, MM_AudioEngine *engine)
{
    char label[128];
    float out[16];
    key(tui, 'd');
    CHECK(tui->dialog == MM_DIALOG_NONE); /* Synth track. */
    key(tui, 'G');
    key(tui, KEY_UP);
    key(tui, '\n');
    CHECK(project->active_song == 38);
    CHECK(project->tracks_arr[0].n_pads == 12);
    key(tui, 'e'); key(tui, 'd');
    CHECK(tui->dialog == MM_DIALOG_NONE); /* EDIT gating. */
    key(tui, ' '); key(tui, 'd');
    CHECK(tui->punching && tui->dialog == MM_DIALOG_NONE);
    key(tui, 27); key(tui, 27);
    tui->is_dirty = false;
    key(tui, 'w');
    CHECK(tui->dialog == MM_DIALOG_NONE); /* No wave draft for sampler. */
    key(tui, 'd');
    CHECK(tui->dialog == MM_DIALOG_MPC);
    CHECK(tui->mpc_selection == 0);
    CHECK(mvwinnstr(tui->modal_win, 2, 3, label, sizeof(label) - 1) != ERR);
    CHECK(strstr(label, ".wav") != NULL);
    CHECK(mvwinnstr(tui->modal_win, 3, 3, label, sizeof(label) - 1) != ERR);
    CHECK(strstr(label, "Key: q") != NULL);
    key(tui, 'q'); /* Binding overrides normal quit in MPC. */
    CHECK(tui->is_running);
    MM_AudioEngine_render(engine, out, 16);
    CHECK(!engine->playing && out[0] == 0.125f);
    CHECK(engine->sequence_samples == 0);
    CHECK(!tui->is_dirty);
    key(tui, '+'); /* '+' is another pad binding. */
    MM_AudioEngine_render(engine, out, 1);
    CHECK(out[0] == 0.25f); /* Overlapping pads. */
    CHECK(!tui->is_dirty);
    double before = project->tracks_arr[0].pads[0].gain;
    CHECK(before == 0.5);
    key(tui, KEY_PPAGE);
    CHECK(project->tracks_arr[0].pads[0].gain > before);
    CHECK(tui->is_dirty);
    double edited = project->tracks_arr[0].pads[0].gain;
    key(tui, KEY_RIGHT); CHECK(tui->mpc_selection == 1);
    key(tui, KEY_DOWN); CHECK(tui->mpc_selection == 2); /* Minimum width has one column. */
    for (size_t i = 0; i < 10; i++) key(tui, KEY_DOWN);
    CHECK(tui->mpc_selection == 11);
    CHECK(mvwinnstr(tui->modal_win, 0, 2, label, sizeof(label) - 1) != ERR);
    CHECK(strstr(label, "MPC 12/12") != NULL);
    key(tui, KEY_UP); CHECK(tui->mpc_selection == 10);
    key(tui, KEY_LEFT); CHECK(tui->mpc_selection == 9);
    key(tui, 27);
    CHECK(tui->dialog == MM_DIALOG_NONE);
    key(tui, 'G'); key(tui, KEY_DOWN); key(tui, '\n');
    CHECK(project->active_song == 39);
    key(tui, 'G'); key(tui, KEY_UP); key(tui, '\n');
    CHECK(project->tracks_arr[0].pads[0].gain == edited);
    key(tui, 'd');
    CHECK(resizeterm(40, 100) == OK);
    key(tui, KEY_RESIZE);
    CHECK(tui->dialog == MM_DIALOG_NONE);
    key(tui, 'd'); key(tui, KEY_DOWN);
    CHECK(tui->mpc_selection == 3); /* Three columns on a wide terminal. */
    key(tui, KEY_RIGHT); CHECK(tui->mpc_selection == 4);
    key(tui, 'k');
    MM_AudioEngine_render(engine, out, 1);
    CHECK(out[0] > 0);

    key(tui, 27);
}

int main(void)
{
    char path[] = "/tmp/minimidi-tui-XXXXXX";
    int fd = mkstemp(path);
    FILE *fixture = fd >= 0 ? fdopen(fd, "w") : NULL;
    FILE *screen = tmpfile();
    char wav_path[128];
    snprintf(wav_path, sizeof(wav_path), "%s.wav", path);
    if (sample_fixture(wav_path, 1, 16, 1, 128)) return 2;
    if (!fixture || !screen) return 2;
    fprintf(fixture, "samples:\n  HIT: {sample: '%s'}\ngenerators:\n  KIT:\n"
            "    type: SAMPLER\n    sample_map:\n", wav_path);
    const char *notes[] = {"C2", "C#2", "D2", "D#2", "E2", "F2", "F#2", "G2", "G#2", "A2", "A#2", "B2"};
    const char *bindings = "q+ksabcdefgh";
    for (size_t i = 0; i < 12; i++)
        fprintf(fixture, "      - {note: '%s', sample: HIT, mpc_mode_keybind: '%c', gain: 0.5}\n", notes[i], bindings[i]);
    fputs("name: Selector Test\nsample_rate: 8000\nppqn: 96\nsongs:\n", fixture);
    /* Enough songs to scroll even on a large terminal; varying track counts. */
    for (size_t i = 0; i < 40; i++) {
        fprintf(fixture, "  song%zu:\n    name: Song %zu\n    tempo: %zu\n"
                "    beat_per_bar: %zu\n    track_config:\n", i, i, 120 + i, 2 + i % 3);
        for (size_t t = 0; t <= i % MM_MAX_TRACKS; t++)
            fprintf(fixture, "      track%zu: {generator: %s, gain: 0.5}\n", t, i == 38 && t == 0 ? "KIT" : "SIN");
        fputs("    sequences:\n      - name: one\n        length: 1B\n        tracks: {}\n", fixture);
    }
    fclose(fixture);
    /* Real ncurses windows and key dispatch, with output kept off the test log. */
    int saved_output = dup(STDOUT_FILENO);
    if (saved_output < 0 || dup2(fileno(screen), STDOUT_FILENO) < 0) return 2;
    setenv("TERM", "xterm", 1);
    setenv("LINES", "40", 1);
    setenv("COLUMNS", "100", 1);
    MM_Project project;
    MM_AudioEngine engine;
    MM_TUI tui;
    MM_Ring_Buffer *queue = MM_Ring_Buffer__init(64, sizeof(MM_AudioCommand));
    if (MM_Project_init(&project, path) != 0 || !queue
        || MM_AudioEngine_init_offline(&engine, &project, queue) != 0
        || MM_TUI_init(&tui, &project, queue, &engine) != 0) return 2;
    key(&tui, 'x'); /* Dismiss splash. */
    CHECK(!tui.start_screen);
    CHECK(!tui.is_editing);
    key(&tui, 'G');
    CHECK(tui.dialog == MM_DIALOG_SONG);
    CHECK(tui.song_selection == 0);
    char label[128];
    CHECK(mvwinnstr(tui.modal_win, 2, 2, label, sizeof(label) - 1) != ERR);
    CHECK(strstr(label, "* Song 0 (song0)") != NULL);
    CHECK(mvwinch(tui.modal_win, 2, 2) & A_REVERSE);
    key(&tui, KEY_UP);
    CHECK(tui.song_selection == 0);
    key(&tui, KEY_DOWN);
    key(&tui, 27);
    CHECK(tui.dialog == MM_DIALOG_NONE);
    CHECK(project.active_song == 0);
    CHECK(!tui.is_dirty);
    key(&tui, 'g');
    CHECK(tui.sequence_editing && tui.dialog == MM_DIALOG_NONE);
    key(&tui, '1'); key(&tui, '\n');
    CHECK(!tui.sequence_editing && project.active_song == 0);

    /* Pending transport commands must not carry into a selected song. */
    key(&tui, ' ');
    CHECK(tui.is_playing);
    key(&tui, 'G');
    key(&tui, KEY_DOWN);
    key(&tui, '\n');
    CHECK(project.active_song == 1);
    CHECK(project.n_tracks == 2);
    CHECK(tui.beats_in_bar == 3);
    CHECK(atomic_load(&engine.tempo) == 121);
    CHECK(!tui.is_playing && !engine.playing);
    CHECK(tui.sequence == 0 && tui.edit_cursor_tick == 0);
    CHECK(MM_Ring_Buffer__is_empty(queue));
    CHECK(!tui.is_dirty);

    key(&tui, 'e');
    CHECK(tui.is_editing);
    key(&tui, 'G');
    CHECK(tui.dialog == MM_DIALOG_NONE);
    key(&tui, ' '); /* Insert one diagnostic note into the otherwise silent track. */
    CHECK(tui.punching);
    key(&tui, 'G');
    CHECK(tui.dialog == MM_DIALOG_NONE);
    key(&tui, 27);
    key(&tui, 27);
    CHECK(!tui.is_editing);
    CHECK(tui.is_dirty);
    CHECK(project.sequence_arr[0].tracks[0].n_clips == 1);
    CHECK(project.songs[0].sequence_arr[0].tracks[0].n_clips == 0);

    key(&tui, 't');
    key(&tui, '1'); key(&tui, '7'); key(&tui, '5'); key(&tui, '\n');
    CHECK(atomic_load(&engine.tempo) == 175);
    key(&tui, 'm');
    key(&tui, KEY_UP);
    double gain = atomic_load(&engine.tracks_arr[0].gain);
    CHECK(gain > 0.5);
    key(&tui, 'm');
    key(&tui, 'w');
    CHECK(tui.dialog == MM_DIALOG_WAVE);
    key(&tui, KEY_RIGHT); /* Change the preset; applying creates a private wave. */
    key(&tui, '\n');
    CHECK(tui.dialog == MM_DIALOG_NONE);
    CHECK(tui.waves[0] != NULL);
    const MM_Wavetable *wave = engine.tracks_arr[0].synth.wavetable;
    CHECK(wave != NULL);

    key(&tui, 'G');
    for (size_t i = 1; i < 40; i++) key(&tui, KEY_DOWN);
    CHECK(tui.song_selection == 39);
    CHECK(mvwinnstr(tui.modal_win, getmaxy(tui.modal_win) - 4, 2, label,
                    sizeof(label) - 1) != ERR);
    CHECK(strstr(label, "Song 39 (song39)") != NULL);
    CHECK(mvwinch(tui.modal_win, getmaxy(tui.modal_win) - 4, 2) & A_REVERSE);
    key(&tui, KEY_DOWN);
    CHECK(tui.song_selection == 39);
    key(&tui, KEY_ENTER);
    CHECK(project.active_song == 39 && project.n_tracks == 4);
    CHECK(tui.selected_track_index < project.n_tracks);
    CHECK(tui.focused_pane < tui.n_panes);
    CHECK(tui.waves[0] == NULL);
    CHECK(tui.is_dirty);
    /* Focus a high track before switching to a smaller song. */
    key(&tui, '4');
    CHECK(tui.selected_track_index == 3);
    key(&tui, 'G');
    for (size_t i = 39; i > 0; i--) key(&tui, KEY_UP);
    key(&tui, '\n');
    CHECK(project.active_song == 0 && project.n_tracks == 1);
    CHECK(tui.selected_track_index == 0 && tui.focused_pane == 0);
    for (size_t i = 0; i < tui.n_panes; i++) CHECK(tui.panes[i].track_index == 0);
    CHECK(tui.waves[0] == NULL);
    CHECK(project.sequence_arr[0].tracks[0].n_clips == 0);

    key(&tui, 'G'); key(&tui, KEY_DOWN); key(&tui, '\n');
    CHECK(project.active_song == 1);
    CHECK(project.sequence_arr[0].tracks[0].n_clips == 1);
    CHECK(atomic_load(&engine.tempo) == 175);
    CHECK(atomic_load(&engine.tracks_arr[0].gain) == gain);
    CHECK(engine.tracks_arr[0].synth.wavetable == wave);
    CHECK(tui.waves[0] != NULL);

    key(&tui, ' ');
    key(&tui, 'G'); key(&tui, '\n'); /* Current song: preserve transport. */
    CHECK(tui.is_playing);
    CHECK(tui.dialog == MM_DIALOG_NONE);
    key(&tui, 'G'); key(&tui, KEY_DOWN); key(&tui, 27);
    CHECK(tui.is_playing && project.active_song == 1);
    /* Test scrolling and resize cancellation at the minimum supported size. */
    key(&tui, 'G');
    CHECK(resizeterm(12, 40) == OK);
    key(&tui, KEY_RESIZE);
    CHECK(tui.dialog == MM_DIALOG_NONE);
    key(&tui, 'G');
    for (size_t i = 1; i < 40; i++) key(&tui, KEY_DOWN);
    CHECK(tui.song_selection == 39);
    key(&tui, '\n');
    CHECK(project.active_song == 39);
    CHECK(tui.rows == 12 && tui.cols == 40);

    test_mpc(&tui, &project, &engine);

    MM_AudioEngine_destroy(&engine);
    MM_TUI_destroy(&tui);
    MM_Ring_Buffer__free(queue);
    MM_Project_free(&project);
    fflush(stdout);
    dup2(saved_output, STDOUT_FILENO);
    close(saved_output);
    fclose(screen);
    unlink(path);
    unlink(wav_path);
    printf("TUI: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
