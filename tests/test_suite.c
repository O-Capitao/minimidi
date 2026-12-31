#define _POSIX_C_SOURCE 200809L

#include "audio/minimidi-audio.h"
#include "project/minimidi-proj-file.h"
#include "project/minimidi-proj.h"
#include "common/minimidi-rb.h"
#include "midi/minimidi.h"
#include "common/minimidi-log.h"
#include "project/minimidi-sample.h"
#include "sampler-fixtures.h"

#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sched.h>
#include <dirent.h>
#include <unistd.h>

static unsigned int checks;
static unsigned int failures;
static char temp_dir[] = "/tmp/minimidi-test-XXXXXX";
static char midi_path[256];
static char midi_simple_path[256];

#define CHECK(condition) do { \
    checks++; \
    if (!(condition)) { \
        failures++; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    } \
} while (0)

#define CHECK_EQ(actual, expected) CHECK((actual) == (expected))

static void put_be16(FILE *file, uint16_t value)
{
    fputc((value >> 8) & 0xff, file);
    fputc(value & 0xff, file);
}

static void put_be32(FILE *file, uint32_t value)
{
    fputc((value >> 24) & 0xff, file);
    fputc((value >> 16) & 0xff, file);
    fputc((value >> 8) & 0xff, file);
    fputc(value & 0xff, file);
}

static int write_smf(const char *path, uint16_t format, uint16_t ppqn,
                     const uint8_t *const tracks[], const size_t lengths[],
                     size_t count)
{
    FILE *file = fopen(path, "wb");
    size_t i;
    if (!file) return -1;
    if (fwrite("MThd", 1, 4, file) != 4) goto error;
    put_be32(file, 6);
    put_be16(file, format);
    put_be16(file, (uint16_t)count);
    put_be16(file, ppqn);
    for (i = 0; i < count; i++) {
        if (fwrite("MTrk", 1, 4, file) != 4) goto error;
        put_be32(file, (uint32_t)lengths[i]);
        if (fwrite(tracks[i], 1, lengths[i], file) != lengths[i]) goto error;
    }
    return fclose(file);
error:
    fclose(file);
    return -1;
}

static int write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");
    int result;
    if (!file) return -1;
    result = fputs(text, file) < 0 ? -1 : 0;
    if (fclose(file) != 0) result = -1;
    return result;
}

static void fixture_paths(char *project, size_t size, const char *name)
{
    snprintf(project, size, "%s/%s", temp_dir, name);
}

static const char *basic_yaml =
    "name: Test Project\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      tone:\n"
    "        wave: SQUARE\n"
    "        gain: 0.5\n"
    "    sequences:\n"
    "      - name: one\n"
    "        length: 1B\n"
    "        n_repeats: 1\n"
    "        tracks:\n"
    "          tone:\n"
    "            - midi: notes.mid\n"
    "              loop: false\n"
    "              length: 1B\n";

static void create_fixtures(void)
{
    static const uint8_t track_multi_a[] = {
        0x00, 0x90, 60, 100,
        0x30, 0x80, 60, 0,
        0x00, 0x91, 64, 90,
        0x30, 64, 0,
        0x00, 0xff, 0x2f, 0x00
    };
    static const uint8_t track_multi_b[] = {
        0x00, 0xff, 0x03, 0x04, 't', 'e', 's', 't',
        0x30, 0x90, 67, 80,
        0x60, 0x80, 67, 0,
        0x00, 0xff, 0x2f, 0x00
    };
    static const uint8_t track_simple[] = {
        0x00, 0x90, 60, 100,
        0x30, 0x80, 60, 0,
        0x81, 0x20, 0xff, 0x2f, 0x00
    };
    static const uint8_t *multi_tracks[] = {track_multi_a, track_multi_b};
    static const size_t multi_lengths[] = {sizeof(track_multi_a), sizeof(track_multi_b)};
    static const uint8_t *simple_tracks[] = {track_simple};
    static const size_t simple_lengths[] = {sizeof(track_simple)};

    snprintf(midi_path, sizeof(midi_path), "%s/notes.mid", temp_dir);
    snprintf(midi_simple_path, sizeof(midi_simple_path), "%s/simple.mid", temp_dir);
    CHECK_EQ(write_smf(midi_path, 1, 48, multi_tracks, multi_lengths, 2), 0);
    CHECK_EQ(write_smf(midi_simple_path, 0, 48, simple_tracks, simple_lengths, 1), 0);
}

static void test_time_and_wave_helpers(void)
{
    uint64_t ticks = 0;
    double beats = -1.0;
    MM_WaveType wave = MM_WAVE_SIN;

    CHECK_EQ(MM_Proj_File_parse_time("2B3b4t", 4, 96, &ticks, &beats), 0);
    CHECK_EQ(ticks, 1060U);
    CHECK(fabs(beats - (1060.0 / 96.0)) < 0.000001);
    CHECK_EQ(MM_Proj_File_parse_time("0", 4, 96, &ticks, &beats), 0);
    CHECK_EQ(ticks, 0U);
    CHECK_EQ(beats, 0.0);
    CHECK_EQ(MM_Proj_File_parse_time("4B", 4, 96, &ticks, &beats), 0);
    CHECK_EQ(ticks, 1536U);
    CHECK(MM_Proj_File_parse_time(NULL, 4, 96, &ticks, &beats) != 0);
    CHECK(MM_Proj_File_parse_time("", 4, 96, &ticks, &beats) != 0);
    CHECK(MM_Proj_File_parse_time("1b1B", 4, 96, &ticks, &beats) != 0);
    CHECK(MM_Proj_File_parse_time("1B1B", 4, 96, &ticks, &beats) != 0);
    CHECK(MM_Proj_File_parse_time("1x", 4, 96, &ticks, &beats) != 0);
    CHECK(MM_Proj_File_parse_time("12", 4, 96, &ticks, &beats) != 0);
    CHECK(MM_Proj_File_parse_time("18446744073709551616t", 4, 96,
                                  &ticks, &beats) != 0);
    CHECK(MM_Proj_File_parse_time("1t", 0, 96, &ticks, &beats) != 0);
    CHECK(MM_Proj_File_parse_time("1t", 4, 0, &ticks, &beats) != 0);

    CHECK(mm_wave_from_str("SQUARE", &wave));
    CHECK_EQ(wave, MM_WAVE_SQUARE);
    CHECK(mm_wave_from_str("TRIANGLE", &wave));
    CHECK_EQ(wave, MM_WAVE_TRIANGLE);
    CHECK(mm_wave_from_str("SIN", &wave));
    CHECK_EQ(wave, MM_WAVE_SIN);
    CHECK(!mm_wave_from_str("square", &wave));
    CHECK(!mm_wave_from_str(NULL, &wave));
    CHECK(!mm_wave_from_str("SIN", NULL));
    CHECK(strcmp(mm_wave_to_str(MM_WAVE_SQUARE), "SQUARE") == 0);
    CHECK(strcmp(mm_wave_to_str(MM_WAVE_TRIANGLE), "TRIANGLE") == 0);
    CHECK(strcmp(mm_wave_to_str(MM_WAVE_SIN), "SIN") == 0);
}

static void test_midi_parser(void)
{
    MM_Midi_File midi;
    MM_MidiEvent_LList range;
    MM_MidiEvent *events;

    memset(&midi, 0, sizeof(midi));
    CHECK_EQ(MM_File_init(&midi, midi_path), 0);
    CHECK_EQ(midi.header.format, 1);
    CHECK_EQ(midi.header.ntrks, 2);
    CHECK_EQ(midi.header.ppqn, 48);
    CHECK_EQ(midi.track.n_events, 6U);
    CHECK_EQ(midi.track.total_ticks, 144U);
    CHECK(fabs(midi.track.total_beats - 3.0) < 0.000001);
    events = midi.track.event_arr;
    CHECK_EQ(events[0].abs_ticks, 0U);
    CHECK_EQ(events[0].status_code, MIDI_NOTE_ON);
    CHECK_EQ(events[0].note_number, 60);
    CHECK_EQ(events[0].note.note, C);
    CHECK_EQ(events[0].note.octave, 4);
    CHECK(events[0].next != NULL);
    CHECK_EQ(events[0].next->status_code, MIDI_NOTE_OFF);
    CHECK_EQ(events[0].next->abs_ticks, 48U);
    CHECK(events[0].next->prev == &events[0]);
    CHECK_EQ(events[1].abs_ticks, 48U);
    CHECK_EQ(events[1].status_code, MIDI_NOTE_OFF);

    CHECK_EQ(MM_MidiEvent_LList_init(&range), 0);
    CHECK_EQ(MM_File_get_events_in_range(&midi, &range, 48, 96, 60, 67), 0);
    CHECK_EQ(range.length, 4U);
    CHECK(range.first != NULL && range.last != NULL);
    CHECK(MM_File_get_events_in_range(&midi, &range, 97, 96, 0, 127) != 0);
    CHECK_EQ(MM_File_get_events_in_range(&midi, &range, 0, 0, 61, 60), -1);
    CHECK_EQ(range.length, 4U);
    CHECK_EQ(MM_MidiEvent_LList_destroy(&range), 0);
    CHECK_EQ(MM_MidiEvent_LList_destroy(&range), 0);
    MM_File_free(&midi);
    MM_File_free(&midi);
    CHECK_EQ(midi.track.n_events, 0U);
    CHECK_EQ(MM_File_init(NULL, midi_path), -1);
    CHECK_EQ(MM_File_init(&midi, "/no/such/midi/file.mid"), -1);
}

static void test_midi_rejections(void)
{
    char path[256];
    static const uint8_t malformed_vlq[] = {0x80, 0x80, 0x80, 0x80, 0x80};
    static const uint8_t empty_track[] = {0x00, 0xff, 0x2f, 0x00};
    static const uint8_t *tracks[] = {malformed_vlq};
    size_t lengths[] = {sizeof(malformed_vlq)};
    MM_Midi_File midi;
    FILE *file;

    fixture_paths(path, sizeof(path), "bad-vlq.mid");
    CHECK_EQ(write_smf(path, 0, 96, tracks, lengths, 1), 0);
    CHECK_EQ(MM_File_init(&midi, path), -1);
    tracks[0] = empty_track;
    lengths[0] = sizeof(empty_track);
    fixture_paths(path, sizeof(path), "bad-format.mid");
    CHECK_EQ(write_smf(path, 2, 96, tracks, lengths, 1), 0);
    CHECK_EQ(MM_File_init(&midi, path), -1);
    fixture_paths(path, sizeof(path), "bad-division.mid");
    CHECK_EQ(write_smf(path, 0, 0x8001, tracks, lengths, 1), 0);
    CHECK_EQ(MM_File_init(&midi, path), -1);

    fixture_paths(path, sizeof(path), "truncated.mid");
    file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        fwrite("MThd", 1, 4, file);
        fclose(file);
    }
    CHECK_EQ(MM_File_init(&midi, path), -1);
}

static void test_project_file_and_roundtrip(void)
{
    MM_File_Project file_project;
    MM_File_Project roundtrip;
    char path[256];
    char output[256];

    fixture_paths(path, sizeof(path), "basic.yaml");
    fixture_paths(output, sizeof(output), "roundtrip.yaml");
    CHECK_EQ(write_text(path, basic_yaml), 0);
    memset(&file_project, 0, sizeof(file_project));
    CHECK_EQ(MM_Proj_File_read(path, &file_project), 0);
    CHECK_EQ(file_project.songs[0].tempo, 120U);
    CHECK_EQ(file_project.sample_rate, 8000U);
    CHECK_EQ(file_project.ppqn, 96U);
    CHECK_EQ(file_project.songs[0].num_track_configs, 1U);
    CHECK_EQ(file_project.songs[0].num_sequences, 1U);
    CHECK_EQ(file_project.songs[0].sequences[0].length_ticks, 384U);
    CHECK_EQ(file_project.songs[0].sequences[0].n_repeats, 1U);
    CHECK_EQ(file_project.songs[0].sequences[0].tracks[0].num_assignments, 1U);
    CHECK_EQ(file_project.songs[0].sequences[0].tracks[0].assignments[0].length_ticks, 384U);
    CHECK(strcmp(file_project.songs[0].sequences[0].tracks[0].assignments[0].resolved_midi_path,
                 midi_path) == 0);
    CHECK_EQ(MM_Proj_File_write(&file_project, output), 0);
    memset(&roundtrip, 0, sizeof(roundtrip));
    CHECK_EQ(MM_Proj_File_read(output, &roundtrip), 0);
    CHECK(strcmp(roundtrip.name, file_project.name) == 0);
    CHECK_EQ(roundtrip.songs[0].sequences[0].n_repeats, 1U);
    CHECK(strcmp(roundtrip.songs[0].sequences[0].tracks[0].assignments[0].midi_path,
                 "notes.mid") == 0);
    MM_Proj_File_free(&roundtrip);
    MM_Proj_File_free(&file_project);
    MM_Proj_File_free(&file_project);
}

static void test_project_file_rejections(void)
{
    static const char *invalid[] = {
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 0\n"
    "    beat_per_bar: 4\n"
    "    track_config: {}\n"
    "    sequences: []\n",
        "name: x\n"
    "sample_rate: 7999\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config: {}\n"
    "    sequences: []\n",
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 32768\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config: {}\n"
    "    sequences: []\n",
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "unknown: true\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config: {}\n"
    "    sequences: []\n",
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      t:\n"
    "        wave: NOPE\n"
    "        gain: 1\n"
    "    sequences: []\n",
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      t:\n"
    "        wave: SIN\n"
    "        gain: nan\n"
    "    sequences: []\n",
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      t:\n"
    "        wave: SIN\n"
    "        gain: 1\n"
    "    sequences:\n"
    "      - name: s\n"
    "        length: 1x\n"
    "        tracks: {}\n"
    };
    char path[256];
    size_t i;
    MM_File_Project project;

    for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        snprintf(path, sizeof(path), "%s/invalid-%zu.yaml", temp_dir, i);
        CHECK_EQ(write_text(path, invalid[i]), 0);
        CHECK_EQ(MM_Proj_File_read(path, &project), -1);
    }
    CHECK_EQ(MM_Proj_File_read(NULL, &project), -1);
    CHECK_EQ(MM_Proj_File_read("/no/such/project.yaml", &project), -1);
}

static void test_project_compilation(void)
{
    MM_Project project;
    char path[256];

    fixture_paths(path, sizeof(path), "basic.yaml");
    CHECK_EQ(MM_Project_init(&project, path), 0);
    CHECK_EQ(project.ppqn, 96U);
    CHECK_EQ(project.n_tracks, 1U);
    CHECK_EQ(project.n_sequences, 1U);
    CHECK(strcmp(project.tracks_arr[0].name, "tone") == 0);
    CHECK_EQ(project.tracks_arr[0].wave, MM_WAVE_SQUARE);
    CHECK(fabs(project.tracks_arr[0].gain - 0.5) < 0.000001);
    CHECK_EQ(project.sequence_arr[0].length_ticks, 384U);
    CHECK_EQ(project.sequence_arr[0].tracks[0].n_clips, 1U);
    CHECK_EQ(project.sequence_arr[0].tracks[0].clips[0].source_duration_ticks, 288U);
    CHECK_EQ(project.sequence_arr[0].tracks[0].clips[0].duration_ticks, 384U);
    CHECK_EQ(project.sequence_arr[0].tracks[0].clips[0].end_tick, 384U);
    CHECK(project.sequence_arr[0].tracks[0].clips[0].midi->track.n_events == 6);
    MM_Project_free(&project);
    MM_Project_free(&project);

    fixture_paths(path, sizeof(path), "missing-midi.yaml");
    CHECK_EQ(write_text(path,
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      t:\n"
    "        wave: SIN\n"
    "        gain: 1\n"
    "    sequences:\n"
    "      - name: s\n"
    "        length: 1B\n"
    "        tracks:\n"
    "          t:\n"
    "            - midi: does-not-exist.mid\n"
    "              length: 1B\n"), 0);
    CHECK_EQ(MM_Project_init(&project, path), -1);

    fixture_paths(path, sizeof(path), "overflow-clip.yaml");
    CHECK_EQ(write_text(path,
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      t:\n"
    "        wave: SIN\n"
    "        gain: 1\n"
    "    sequences:\n"
    "      - name: s\n"
    "        length: 1B\n"
    "        tracks:\n"
    "          t:\n"
    "            - midi: notes.mid\n"
    "              start: 1B\n"
    "              length: 1B\n"), 0);
    CHECK_EQ(MM_Project_init(&project, path), -1);

    fixture_paths(path, sizeof(path), "overlap.yaml");
    CHECK_EQ(write_text(path,
        "name: x\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      t:\n"
    "        wave: SIN\n"
    "        gain: 1\n"
    "    sequences:\n"
    "      - name: s\n"
    "        length: 1B\n"
    "        tracks:\n"
    "          t:\n"
    "            - midi: notes.mid\n"
    "              start: 0\n"
    "              length: 1b\n"
    "            - midi: notes.mid\n"
    "              start: 0t\n"
    "              length: 1b\n"), 0);
    CHECK_EQ(MM_Project_init(&project, path), -1);
}

static void test_multitrack_project(void)
{
    static const char *yaml =
        "name: Multitrack\n"
    "sample_rate: 22050\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 140\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      lead_one:\n"
    "        wave: SQUARE\n"
    "        gain: 0.3\n"
    "      lead_two:\n"
    "        wave: TRIANGLE\n"
    "        gain: 0.25\n"
    "    sequences:\n"
    "      - name: forever\n"
    "        length: 2B\n"
    "        n_repeats: 0\n"
    "        tracks:\n"
    "          lead_one:\n"
    "            - midi: notes.mid\n"
    "              start: 1b\n"
    "              length: 1b\n"
    "            - midi: notes.mid\n"
    "              start: 0\n"
    "              length: 1b\n"
    "          lead_two:\n"
    "            - midi: notes.mid\n"
    "              start: 0\n"
    "              loop: true\n"
    "              length: 2B\n";
    MM_Project project;
    char path[256];

    fixture_paths(path, sizeof(path), "multitrack.yaml");
    CHECK_EQ(write_text(path, yaml), 0);
    if (MM_Project_init(&project, path) != 0) {
        CHECK(false);
        return;
    }
    CHECK_EQ(project.n_tracks, 2U);
    CHECK_EQ(project.n_sequences, 1U);
    CHECK(strcmp(project.tracks_arr[0].name, "lead_one") == 0);
    CHECK(strcmp(project.tracks_arr[1].name, "lead_two") == 0);
    CHECK_EQ(project.sequence_arr[0].n_repeats, 0U);
    CHECK_EQ(project.sequence_arr[0].tracks[0].n_clips, 2U);
    CHECK_EQ(project.sequence_arr[0].tracks[1].n_clips, 1U);
    CHECK_EQ(project.sequence_arr[0].tracks[0].clips[0].start_tick, 0U);
    CHECK_EQ(project.sequence_arr[0].tracks[0].clips[1].start_tick, 96U);
    CHECK(project.sequence_arr[0].tracks[0].clips[0].midi
          == project.sequence_arr[0].tracks[1].clips[0].midi);
    CHECK(project.sequence_arr[0].tracks[0].clips[0].midi
          == project.sequence_arr[0].tracks[0].clips[1].midi);
    CHECK(project.sequence_arr[0].tracks[1].clips[0].loop);
    MM_Project_free(&project);
}

static void test_tick_conversions(void)
{
    CHECK(fabs(MM_Util_tick_to_s(96, 120, 96) - 0.5) < 0.000001);
    CHECK(fabs(MM_Util_tick_to_s(0, 120, 96)) < 0.000001);
    CHECK_EQ(MM_Util_tick_to_s(100, 0, 96), 0.0);
    CHECK_EQ(MM_Util_tick_to_s(100, 120, 0), 0.0);
    CHECK_EQ(MM_Util_s_to_tick(0.5, 120, 96), 96U);
    CHECK_EQ(MM_Util_s_to_tick(0.499, 120, 96), 95U);
    CHECK_EQ(MM_Util_s_to_tick(-1.0, 120, 96), 0U);
    CHECK_EQ(MM_Util_s_to_tick(1.0, 0, 96), 0U);
    CHECK_EQ(MM_Util_s_to_tick(1.0, 120, 0), 0U);
}

static void test_ring_buffer(void)
{
    MM_Ring_Buffer *rb = MM_Ring_Buffer__init(2, sizeof(int));
    int a = 11, b = 22, c = 33, value = 0;

    CHECK(rb != NULL);
    CHECK_EQ(MM_Ring_Buffer__capacity(rb), 2U);
    CHECK(MM_Ring_Buffer__is_empty(rb));
    CHECK(!MM_Ring_Buffer__pop(rb, &value));
    CHECK(MM_Ring_Buffer__push(rb, &a));
    CHECK(MM_Ring_Buffer__push(rb, &b));
    CHECK(!MM_Ring_Buffer__push(rb, &c));
    CHECK(!MM_Ring_Buffer__is_empty(rb));
    CHECK(MM_Ring_Buffer__pop(rb, &value));
    CHECK_EQ(value, a);
    CHECK(MM_Ring_Buffer__push(rb, &c));
    CHECK(MM_Ring_Buffer__pop(rb, &value));
    CHECK_EQ(value, b);
    CHECK(MM_Ring_Buffer__pop(rb, &value));
    CHECK_EQ(value, c);
    CHECK(MM_Ring_Buffer__is_empty(rb));
    CHECK(!MM_Ring_Buffer__push(NULL, &a));
    CHECK(!MM_Ring_Buffer__push(rb, NULL));
    CHECK(!MM_Ring_Buffer__pop(NULL, &value));
    CHECK(!MM_Ring_Buffer__pop(rb, NULL));
    MM_Ring_Buffer__free(rb);
    CHECK(MM_Ring_Buffer__init(0, sizeof(int)) == NULL);
    CHECK(MM_Ring_Buffer__init(1, 0) == NULL);
}

typedef struct {
    MM_Ring_Buffer *buffer;
    int count;
} RingThreadData;

static void *ring_producer(void *context)
{
    RingThreadData *data = context;
    int i;
    for (i = 0; i < data->count; i++)
        while (!MM_Ring_Buffer__push(data->buffer, &i)) sched_yield();
    return NULL;
}

static void *ring_consumer(void *context)
{
    RingThreadData *data = context;
    int expected;
    for (expected = 0; expected < data->count; expected++) {
        int actual;
        while (!MM_Ring_Buffer__pop(data->buffer, &actual)) sched_yield();
        if (actual != expected) {
            failures++;
            fprintf(stderr, "FAIL ring order: expected %d, got %d\n", expected, actual);
        }
        checks++;
    }
    return NULL;
}

static void test_ring_buffer_concurrency(void)
{
    MM_Ring_Buffer *rb = MM_Ring_Buffer__init(31, sizeof(int));
    RingThreadData data = {rb, 20000};
    pthread_t producer;
    pthread_t consumer;

    CHECK(rb != NULL);
    if (!rb) return;
    CHECK_EQ(pthread_create(&producer, NULL, ring_producer, &data), 0);
    CHECK_EQ(pthread_create(&consumer, NULL, ring_consumer, &data), 0);
    CHECK_EQ(pthread_join(producer, NULL), 0);
    CHECK_EQ(pthread_join(consumer, NULL), 0);
    CHECK(MM_Ring_Buffer__is_empty(rb));
    MM_Ring_Buffer__free(rb);
}

static void test_offline_audio(void)
{
    MM_Project project;
    MM_AudioEngine engine;
    MM_Ring_Buffer *commands;
    MM_AudioCommand command;
    float *output;
    char path[256];
    size_t i;
    bool heard_signal = false;

    fixture_paths(path, sizeof(path), "basic.yaml");
    CHECK_EQ(write_text(path,
        "name: Audio Test\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      tone:\n"
    "        wave: SQUARE\n"
    "        gain: 0.5\n"
    "    sequences:\n"
    "      - name: one\n"
    "        length: 1B\n"
    "        n_repeats: 1\n"
    "        tracks:\n"
    "          tone:\n"
    "            - midi: simple.mid\n"
    "              loop: false\n"
    "              length: 1B\n"), 0);
    if (MM_Project_init(&project, path) != 0) {
        CHECK(false);
        return;
    }
    commands = MM_Ring_Buffer__init(8, sizeof(command));
    CHECK(commands != NULL);
    if (!commands) {
        MM_Project_free(&project);
        return;
    }
    if (MM_AudioEngine_init_offline(&engine, &project, commands) != 0) {
        CHECK(false);
        MM_Ring_Buffer__free(commands);
        MM_Project_free(&project);
        return;
    }
    output = calloc(4002, sizeof(*output));
    CHECK(output != NULL);
    if (!output) goto cleanup_engine;

    command.cmd_type = MM_CMD_PLAY;
    CHECK(MM_Ring_Buffer__push(commands, &command));
    MM_AudioEngine_render(&engine, output, 4001);
    for (i = 0; i < 4000; i++) if (fabsf(output[i]) > 0.01f) heard_signal = true;
    CHECK(heard_signal);
    CHECK(fabsf(output[4000]) < 0.0001f);
    CHECK(atomic_load(&engine.posted_playing));
    CHECK_EQ(atomic_load(&engine.posted_sequence_index), 0U);
    CHECK(atomic_load(&engine.posted_sequence_tick) >= 96U);
    CHECK(fabs(atomic_load(&engine.posted_audio_time) - (4001.0 / 8000.0)) < 0.00001);
    CHECK(atomic_load(&engine.posted_output_peak) > 0.0);

    command.cmd_type = MM_CMD_PAUSE;
    CHECK(MM_Ring_Buffer__push(commands, &command));
    MM_AudioEngine_render(&engine, output, 2);
    CHECK(!atomic_load(&engine.posted_playing));
    CHECK_EQ(output[0], 0.0f);
    CHECK_EQ(output[1], 0.0f);

    command.cmd_type = MM_CMD_STOP;
    CHECK(MM_Ring_Buffer__push(commands, &command));
    MM_AudioEngine_render(&engine, output, 1);
    CHECK_EQ(engine.total_samples, 0U);
    CHECK_EQ(atomic_load(&engine.posted_sequence_tick), 0U);
    CHECK_EQ(atomic_load(&engine.posted_audio_time), 0.0);
    free(output);
cleanup_engine:
    CHECK_EQ(MM_AudioEngine_destroy(&engine), 0);
    MM_Ring_Buffer__free(commands);
    MM_Project_free(&project);
}

static void test_audio_sequence_transitions(void)
{
    static const char *finite_yaml =
        "name: Sequence Test\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      tone:\n"
    "        wave: SIN\n"
    "        gain: 0.25\n"
    "    sequences:\n"
    "      - name: intro\n"
    "        length: 1b\n"
    "        n_repeats: 2\n"
    "        tracks:\n"
    "          tone:\n"
    "            - midi: simple.mid\n"
    "              loop: true\n"
    "              length: 1b\n"
    "      - name: ending\n"
    "        length: 1b\n"
    "        n_repeats: 1\n"
    "        tracks:\n"
    "          tone:\n"
    "            - midi: simple.mid\n"
    "              loop: true\n"
    "              length: 1b\n";
    static const char *infinite_yaml =
        "name: Infinite Test\n"
    "sample_rate: 8000\n"
    "ppqn: 96\n"
    "songs:\n"
    "  main:\n"
    "    name: Main\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    track_config:\n"
    "      tone:\n"
    "        wave: TRIANGLE\n"
    "        gain: 0.25\n"
    "    sequences:\n"
    "      - name: loop\n"
    "        length: 1b\n"
    "        n_repeats: 0\n"
    "        tracks:\n"
    "          tone:\n"
    "            - midi: simple.mid\n"
    "              loop: true\n"
    "              length: 1b\n";
    char path[256];
    MM_Project project;
    MM_AudioEngine engine;
    MM_Ring_Buffer *commands;
    MM_AudioCommand command = {MM_CMD_PLAY};
    float block[12000];

    fixture_paths(path, sizeof(path), "finite-sequences.yaml");
    CHECK_EQ(write_text(path, finite_yaml), 0);
    if (MM_Project_init(&project, path) != 0) {
        CHECK(false);
        return;
    }
    commands = MM_Ring_Buffer__init(4, sizeof(command));
    CHECK(commands != NULL);
    if (!commands) {
        MM_Project_free(&project);
        return;
    }
    if (MM_AudioEngine_init_offline(&engine, &project, commands) != 0) {
        CHECK(false);
        MM_Ring_Buffer__free(commands);
        MM_Project_free(&project);
        return;
    }
    CHECK(MM_Ring_Buffer__push(commands, &command));
    MM_AudioEngine_render(&engine, block, 4000);
    CHECK_EQ(engine.active_sequence_index, 0U);
    CHECK_EQ(engine.active_sequence_play, 2U);
    MM_AudioEngine_render(&engine, block, 4000);
    CHECK_EQ(engine.active_sequence_index, 1U);
    CHECK_EQ(engine.active_sequence_play, 1U);
    MM_AudioEngine_render(&engine, block, 4000);
    CHECK(engine.finished);
    CHECK(!atomic_load(&engine.posted_playing));

    command.cmd_type = MM_CMD_PLAY;
    CHECK(MM_Ring_Buffer__push(commands, &command));
    MM_AudioEngine_render(&engine, block, 1);
    CHECK(!engine.finished);
    CHECK_EQ(engine.active_sequence_index, 0U);
    CHECK(atomic_load(&engine.posted_playing));
    CHECK_EQ(MM_AudioEngine_destroy(&engine), 0);
    MM_Ring_Buffer__free(commands);
    MM_Project_free(&project);

    fixture_paths(path, sizeof(path), "infinite-sequence.yaml");
    CHECK_EQ(write_text(path, infinite_yaml), 0);
    if (MM_Project_init(&project, path) != 0) {
        CHECK(false);
        return;
    }
    commands = MM_Ring_Buffer__init(4, sizeof(command));
    CHECK(commands != NULL);
    if (!commands) {
        MM_Project_free(&project);
        return;
    }
    if (MM_AudioEngine_init_offline(&engine, &project, commands) != 0) {
        CHECK(false);
        MM_Ring_Buffer__free(commands);
        MM_Project_free(&project);
        return;
    }
    command.cmd_type = MM_CMD_PLAY;
    CHECK(MM_Ring_Buffer__push(commands, &command));
    MM_AudioEngine_render(&engine, block, 12000);
    CHECK(!engine.finished);
    CHECK_EQ(engine.active_sequence_index, 0U);
    CHECK_EQ(engine.active_sequence_play, 1U);
    CHECK(atomic_load(&engine.posted_playing));
    CHECK_EQ(MM_AudioEngine_destroy(&engine), 0);
    MM_Ring_Buffer__free(commands);
    MM_Project_free(&project);
}

static const char *songs_yaml =
    "name: Song Tests\n"
    "songs:\n"
    "  first:\n"
    "    name: First Song\n"
    "    tempo: 120\n"
    "    beat_per_bar: 4\n"
    "    sequences:\n"
    "      - name: one\n"
    "        length: 1B\n"
    "        tracks:\n"
    "          tone: [{midi: notes.mid, length: 1B}]\n"
    "    track_config:\n"
    "      tone: {wave: SHARED, gain: 0.5}\n"
    "  second:\n"
    "    name: Second Song\n"
    "    tempo: 180\n"
    "    beat_per_bar: 3\n"
    "    track_config:\n"
    "      tone: {wave: SHARED, gain: 0.25}\n"
    "      pad: {wave: TRIANGLE, gain: 0.2}\n"
    "    sequences:\n"
    "      - name: one\n"
    "        length: 1B\n"
    "        tracks:\n"
    "          tone: [{midi: notes.mid, length: 1B, loop: true}]\n"
    "  silence:\n"
    "    name: Silent Song\n"
    "    tempo: 90\n"
    "    beat_per_bar: 2\n"
    "    track_config:\n"
    "      a: {}\n"
    "      b: {}\n"
    "      c: {}\n"
    "      d: {}\n"
    "    sequences:\n"
    "      - name: one\n"
    "        length: 1B\n"
    "        tracks: {}\n"
    "ppqn: 96\n"
    "sample_rate: 8000\n"
    "wave_shapes:\n"
    "  SHARED:\n"
    "    sum:\n"
    "      fundamental: {type: SIN, amplitude: 0.8, freq_multiplier: 1, phase: 0}\n"
    "      upper: {type: TRIANGLE, amplitude: 0.2, freq_multiplier: 2, phase: 10, tilt: -0.25}\n";

static char *replace_text(const char *text, const char *from, const char *to)
{
    const char *found = strstr(text, from);
    if (!found) return NULL;
    size_t before = (size_t)(found - text);
    char *result = malloc(strlen(text) - strlen(from) + strlen(to) + 1);
    if (!result) return NULL;
    memcpy(result, text, before);
    strcpy(result + before, to);
    strcpy(result + before + strlen(to), found + strlen(from));
    return result;
}

static void test_song_rejections(void)
{
    static const char *invalid[] = {
        "name: x\nsample_rate: 8000\nppqn: 96\nsongs: {}\n",
        "name: x\nsample_rate: 8000\nppqn: 96\nsongs: []\n",
        "name: x\nsample_rate: 8000\nppqn: 96\n",
        "name: x\nsample_rate: 8000\nppqn: 96\nsongs: {s: 123}\n",
        "name: x\ntempo: 120\nsample_rate: 8000\nppqn: 96\nbeat_per_bar: 4\ntrack-config: {t: {}}\nsequence: []\n"
    };
    static const struct { const char *from, *to; } mutations[] = {
        {"  second:", "  first:"},
        {"  first:", "  '':"},
        {"    name: First Song", "    name: ''"},
        {"    name: First Song\n", ""},
        {"    tempo: 120\n", ""},
        {"    tempo: 120", "    tempo: 0"},
        {"    tempo: 120", "    tempo: 501"},
        {"    tempo: 120", "    tempo: fast"},
        {"    tempo: 120", "    tempo: 120\n    tempo: 140"},
        {"    beat_per_bar: 4", "    beat_per_bar: 0"},
        {"    beat_per_bar: 4", "    beat_per_bar: 33"},
        {"    beat_per_bar: 4\n", ""},
        {"    beat_per_bar: 4", "    sample_rate: 8000\n    beat_per_bar: 4"},
        {"    track_config:", "    track-config:"},
        {"    sequences:", "    sequence:"},
        {"      tone: {wave: SHARED, gain: 0.5}", "      tone: {wave: MISSING}"},
        {"          tone: [{midi: notes.mid, length: 1B}]", "          pad: []"},
        {"      d: {}", "      d: {}\n      e: {}"},
        {"        tracks: {}", "        tracks: {}\n      - name: one\n        length: 1b\n        tracks: {}"},
        {"ppqn: 96", "ppqn: 96\nppqn: 48"},
        {"        tracks: {}", "        tracks: {tone: []}"}
    };
    char path[256];
    MM_File_Project file;
    fixture_paths(path, sizeof(path), "invalid-song.yaml");
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        CHECK_EQ(write_text(path, invalid[i]), 0);
        CHECK_EQ(MM_Proj_File_read(path, &file), -1);
        MM_Proj_File_free(&file);
    }
    for (size_t i = 0; i < sizeof(mutations) / sizeof(*mutations); i++) {
        char *text = replace_text(songs_yaml, mutations[i].from, mutations[i].to);
        CHECK(text != NULL);
        if (!text) continue;
        CHECK_EQ(write_text(path, text), 0);
        CHECK_EQ(MM_Proj_File_read(path, &file), -1);
        MM_Proj_File_free(&file);
        free(text);
    }
    /* A bad arrangement in a later song must fail and clean earlier songs too. */
    char *text = replace_text(songs_yaml, "midi: notes.mid, length: 1B, loop: true",
                             "midi: missing.mid, length: 1B, loop: true");
    CHECK(text != NULL);
    if (text) {
        MM_Project project;
        CHECK_EQ(write_text(path, text), 0);
        CHECK_EQ(MM_Project_init(&project, path), -1);
        MM_Project_free(&project);
        free(text);
    }
}

static void test_songs_and_switching(void)
{
    char path[256], output[256];
    MM_File_Project file, copy;
    MM_Project project;
    MM_AudioEngine engine;
    MM_Ring_Buffer *queue = MM_Ring_Buffer__init(8, sizeof(MM_AudioCommand));
    float samples[32];
    fixture_paths(path, sizeof(path), "songs.yaml");
    fixture_paths(output, sizeof(output), "songs-copy.yaml");
    CHECK_EQ(write_text(path, songs_yaml), 0);
    CHECK_EQ(MM_Proj_File_read(path, &file), 0);
    CHECK_EQ(file.num_songs, 3U);
    CHECK_EQ(MM_Proj_File_write(&file, output), 0);
    CHECK_EQ(MM_Proj_File_read(output, &copy), 0);
    CHECK_EQ(copy.num_songs, 3U);
    for (size_t i = 0; i < file.num_songs; i++) {
        CHECK(strcmp(file.songs[i].id, copy.songs[i].id) == 0);
        CHECK(strcmp(file.songs[i].name, copy.songs[i].name) == 0);
        CHECK_EQ(file.songs[i].tempo, copy.songs[i].tempo);
        CHECK_EQ(file.songs[i].beat_per_bar, copy.songs[i].beat_per_bar);
        CHECK_EQ(file.songs[i].num_track_configs, copy.songs[i].num_track_configs);
        CHECK_EQ(file.songs[i].sequences[0].length_ticks, copy.songs[i].sequences[0].length_ticks);
    }
    CHECK_EQ(copy.songs[0].sequences[0].length_ticks, 384U);
    CHECK_EQ(copy.songs[1].sequences[0].length_ticks, 288U);
    CHECK_EQ(copy.songs[2].sequences[0].length_ticks, 192U);
    CHECK_EQ(copy.num_wave_shapes, 1U);
    CHECK_EQ(copy.wave_shapes[0].expression->n_children, 2U);
    CHECK_EQ(copy.wave_shapes[0].expression->children[1]->tilt, -0.25);
    CHECK(copy.songs[0].sequences[0].tracks[0].config == &copy.songs[0].track_configs[0]);
    CHECK(copy.songs[1].sequences[0].tracks[0].config == &copy.songs[1].track_configs[0]);
    CHECK(strcmp(copy.songs[1].sequences[0].tracks[0].assignments[0].midi_path, "notes.mid") == 0);
    MM_Proj_File_free(&copy);
    MM_Proj_File_free(&file);

    CHECK_EQ(MM_Project_init(&project, path), 0);
    CHECK_EQ(project.n_songs, 3U);
    CHECK_EQ(project.active_song, 0U);
    CHECK_EQ(project.n_tracks, 1U);
    CHECK_EQ(project.n_wave_tables, 1U);
    CHECK(project.songs[0].tracks_arr[0].wavetable == project.songs[1].tracks_arr[0].wavetable);
    CHECK(project.songs[0].sequence_arr[0].tracks[0].clips[0].midi
          == project.songs[1].sequence_arr[0].tracks[0].clips[0].midi);
    CHECK_EQ(HASH_COUNT(project.midi_map), 1U);
    CHECK_EQ(MM_AudioEngine_init_offline(&engine, &project, queue), 0);
    MM_AudioCommand play = {.cmd_type = MM_CMD_PLAY};
    CHECK(MM_Ring_Buffer__push(queue, &play));
    MM_AudioEngine_render(&engine, samples, 32);
    CHECK(engine.playing);
    atomic_store(&engine.tempo, 150);
    atomic_store(&engine.tracks_arr[0].gain, 0.75);
    MM_Wavetable session_wave = {0};
    project.tracks_arr[0].wavetable = &session_wave;
    /* This seek belongs to the old song and must not reach the new song. */
    MM_AudioCommand seek = {.cmd_type = MM_CMD_SEEK, .sequence = 0, .tick = 200,
                           .serial = 10, .play = true};
    CHECK(MM_Ring_Buffer__push(queue, &seek));
    CHECK_EQ(MM_AudioEngine_select_song(&engine, 99), -1);
    CHECK_EQ(project.active_song, 0U);
    CHECK_EQ(MM_AudioEngine_select_song(&engine, 1), 0);
    CHECK_EQ(project.active_song, 1U);
    CHECK_EQ(engine.n_tracks, 2U);
    CHECK_EQ(atomic_load(&engine.tempo), 180U);
    CHECK_EQ(engine.sequence_length_samples, 8000U);
    CHECK_EQ(engine.total_samples, 0U);
    CHECK_EQ(engine.active_sequence_play, 1U);
    CHECK_EQ(atomic_load(&engine.posted_seek), 0U);
    CHECK_EQ(atomic_load(&engine.posted_sequence_tick), 0U);
    CHECK_EQ(atomic_load(&engine.posted_output_peak), 0.0);
    CHECK(!atomic_load(&engine.posted_playing));
    CHECK(MM_Ring_Buffer__is_empty(queue));
    for (size_t i = 0; i < MM_MAX_TRACKS; i++) CHECK_EQ(atomic_load(&engine.posted_active_notes[i]), -1);
    MM_AudioEngine_render(&engine, samples, 32);
    for (size_t i = 0; i < 32; i++) CHECK_EQ(samples[i], 0.0f);
    CHECK_EQ(engine.tracks_arr[1].synth.wave, MM_WAVE_TRIANGLE);
    CHECK_EQ(MM_AudioEngine_select_song(&engine, 2), 0);
    CHECK_EQ(engine.n_tracks, 4U);
    CHECK(MM_Ring_Buffer__push(queue, &play));
    MM_AudioEngine_render(&engine, samples, 32);
    CHECK(engine.playing);
    for (size_t i = 0; i < 32; i++) CHECK_EQ(samples[i], 0.0f);
    uint64_t position = engine.sequence_samples;
    CHECK_EQ(MM_AudioEngine_select_song(&engine, 2), 0);
    CHECK_EQ(engine.sequence_samples, position);
    CHECK(engine.playing);
    CHECK_EQ(MM_AudioEngine_select_song(&engine, 0), 0);
    CHECK_EQ(engine.n_tracks, 1U);
    CHECK_EQ(atomic_load(&engine.tempo), 150U);
    CHECK_EQ(atomic_load(&engine.tracks_arr[0].gain), 0.75);
    CHECK(engine.tracks_arr[0].synth.wavetable == &session_wave);
    CHECK(!engine.playing);
    CHECK_EQ(engine.sequence_length_samples, 12800U);
    for (size_t i = 1; i < MM_MAX_TRACKS; i++) {
        CHECK(engine.tracks_arr[i].arrangement == NULL);
        CHECK_EQ(atomic_load(&engine.tracks_arr[i].gain), 0.0);
    }
    CHECK_EQ(MM_AudioEngine_destroy(&engine), 0);
    MM_Ring_Buffer__free(queue);
    MM_Project_free(&project);
    MM_Project_free(&project);
}

static const char *sampler_yaml =
    "name: Sampler Test\nsample_rate: 8000\nppqn: 96\n"
    "songs:\n"
    "  one:\n    name: One\n    tempo: 120\n    beat_per_bar: 4\n"
    "    track_config:\n      drums: {generator: KIT, gain: 0.5}\n"
    "      synth: {generator: BLEND, gain: 0.1}\n"
    "    sequences:\n      - name: test\n        length: 1B\n"
    "        tracks: {drums: [{midi: pads.mid}]}\n"
    "  two:\n    name: Two\n    tempo: 150\n    beat_per_bar: 3\n"
    "    track_config: {drums: {generator: KIT}}\n"
    "    sequences: [{name: test, length: 1B, tracks: {}}]\n"
    "generators:\n"
    "  KIT:\n    type: SAMPLER\n    sample_map:\n"
    "      - {note: C2, sample: HIT, mpc_mode_keybind: k, gain: 0.5}\n"
    "      - {note: D2, sample: HIT, mpc_mode_keybind: s}\n"
    "      - {note: Eb2, sample: PROCESSED, mpc_mode_keybind: h}\n"
    "  BLEND:\n    sum:\n"
    "      a: {type: SIN, amplitude: 0.5, freq_multiplier: 1, phase: 0}\n"
    "      b: {type: SQUARE, amplitude: 0.1, freq_multiplier: 2, phase: 0}\n"
    "samples:\n  HIT: {sample: hit.wav}\n"
    "  PROCESSED: {sample: hit.wav, semitones_shift: 12, trim_start_ms: 1, trim_end_ms: 1, "
    "fade_in_ms: 1, fade_out_ms: 1, fade_curve: EXP}\n";

static void test_sample_processing(void)
{
    char path[256];
    fixture_paths(path, sizeof(path), "process.wav");
    MM_File_Sample config = {.resolved_sample_path = path};
    MM_Sample sample;
    unsigned int formats[][2] = {{1, 8}, {1, 16}, {1, 24}, {1, 32}, {3, 32}, {3, 64}};
    for (size_t i = 0; i < sizeof(formats) / sizeof(*formats); i++) {
        CHECK_EQ(sample_fixture(path, formats[i][0], formats[i][1], 2, 80), 0);
        CHECK_EQ(MM_Sample_load(&sample, &config, 8000), 0);
        CHECK_EQ(sample.n_frames, 80U);
        if (sample.frames) for (size_t j = 0; j < sample.n_frames; j++) CHECK_EQ(sample.frames[j], 0.375f);
        free(sample.frames);
    }
    /* Signed samples and interpolation preserve values across zero and trimming. */
    CHECK_EQ(sample_fixture(path, 1, 16, 1, 8), 0);
    FILE *ramp = fopen(path, "r+b");
    CHECK(ramp != NULL);
    if (ramp) {
        const int16_t values[] = {-32768, -16384, 0, 16384, 32767, 16384, 0, -16384};
        CHECK_EQ(fseek(ramp, 54, SEEK_SET), 0);
        for (size_t i = 0; i < 8; i++) sample_le(ramp, (uint16_t)values[i], 2);
        fclose(ramp);
    }
    config.trim_start_ms = config.trim_end_ms = 0.125;
    CHECK_EQ(MM_Sample_load(&sample, &config, 16000), 0);
    CHECK_EQ(sample.n_frames, 12U);
    if (sample.frames) {
        CHECK_EQ(sample.frames[0], -0.5f);
        CHECK_EQ(sample.frames[1], -0.25f);
        CHECK_EQ(sample.frames[2], 0.0f);
        CHECK_EQ(sample.frames[3], 0.25f);
        CHECK_EQ(sample.frames[11], 0.0f);
    }
    free(sample.frames);
    config.semitones_shift = 12;
    CHECK_EQ(MM_Sample_load(&sample, &config, 8000), 0);
    CHECK_EQ(sample.n_frames, 3U);
    if (sample.frames) {
        CHECK_EQ(sample.frames[0], -0.5f);
        CHECK_EQ(sample.frames[1], 0.5f);
        CHECK_EQ(sample.frames[2], 0.5f);
    }
    free(sample.frames);
    config = (MM_File_Sample){.resolved_sample_path = path};
    CHECK_EQ(sample_fixture(path, 1, 16, 1, 80), 0);
    config.trim_start_ms = 1;
    config.trim_end_ms = 2;
    config.semitones_shift = 12;
    CHECK_EQ(MM_Sample_load(&sample, &config, 8000), 0);
    CHECK_EQ(sample.n_frames, 28U);
    CHECK(sample.frames && sample.frames[0] == 0.5f);
    free(sample.frames);
    config.semitones_shift = -12;
    CHECK_EQ(MM_Sample_load(&sample, &config, 16000), 0);
    CHECK_EQ(sample.n_frames, 224U);
    free(sample.frames);
    config = (MM_File_Sample){.resolved_sample_path = path, .fade_in_ms = 1, .fade_out_ms = 1};
    double mid[3];
    for (int curve = MM_FADE_LINEAR; curve <= MM_FADE_EXP; curve++) {
        config.fade_curve = (MM_FadeCurve)curve;
        CHECK_EQ(MM_Sample_load(&sample, &config, 8000), 0);
        CHECK_EQ(sample.n_frames, 80U);
        CHECK(sample.frames != NULL);
        if (sample.frames) {
            CHECK_EQ(sample.frames[0], 0.0f);
            CHECK_EQ(sample.frames[79], 0.0f);
            CHECK_EQ(sample.frames[8], 0.5f);
            CHECK_EQ(sample.frames[71], 0.5f);
            mid[curve] = sample.frames[3];
            CHECK(fabs(sample.frames[3] - sample.frames[76]) < 0.00001);
        } else mid[curve] = 0;
        free(sample.frames);
    }
    CHECK(mid[MM_FADE_LOG] > mid[MM_FADE_LINEAR]);
    CHECK(mid[MM_FADE_LINEAR] > mid[MM_FADE_EXP]);
    config.fade_in_ms = config.fade_out_ms = 100000;
    CHECK_EQ(MM_Sample_load(&sample, &config, 8000), 0);
    CHECK_EQ(sample.n_frames, 80U);
    free(sample.frames);
    config.trim_start_ms = 10;
    CHECK(MM_Sample_load(&sample, &config, 8000) != 0);
    config.trim_start_ms = 0;
    config.resolved_sample_path = "/no/such/sample.wav";
    CHECK(MM_Sample_load(&sample, &config, 8000) != 0);
    config.resolved_sample_path = path;
    CHECK_EQ(write_text(path, "RIFFinvalid"), 0);
    CHECK(MM_Sample_load(&sample, &config, 8000) != 0);
    /* Valid header claiming more data than exists must fail, rather than read padding. */
    CHECK_EQ(sample_fixture(path, 1, 16, 1, 80), 0);
    CHECK_EQ(truncate(path, 70), 0);
    CHECK(MM_Sample_load(&sample, &config, 8000) != 0);
    CHECK_EQ(sample_fixture(path, 3, 32, 1, 8), 0);
    FILE *stream = fopen(path, "r+b");
    CHECK(stream != NULL);
    if (stream) { fseek(stream, 54, SEEK_SET); sample_le(stream, 0x7fc00000, 4); fclose(stream); }
    CHECK(MM_Sample_load(&sample, &config, 8000) != 0);
}

static void test_provided_samples(void)
{
    const char *paths[] = {"samples/kick.wav", "samples/snare.wav", "samples/hat.wav"};
    for (size_t i = 0; i < 3; i++) {
        MM_File_Sample config = {.resolved_sample_path = (char *)paths[i]};
        MM_Sample original, processed;
        int result = MM_Sample_load(&original, &config, 44100);
        CHECK_EQ(result, 0);
        if (result) continue;
        CHECK(original.n_frames > 100U);
        double peak = 0;
        for (size_t j = 0; j < original.n_frames; j++) peak = fmax(peak, fabs(original.frames[j]));
        CHECK(peak > 0.001 && peak <= 1);
        config.semitones_shift = 12;
        config.fade_in_ms = 2;
        config.fade_out_ms = 2;
        config.fade_curve = (MM_FadeCurve)i;
        result = MM_Sample_load(&processed, &config, 44100);
        CHECK_EQ(result, 0);
        if (!result) {
            CHECK_EQ(processed.n_frames, (original.n_frames + 1) / 2);
            CHECK_EQ(processed.frames[0], 0.0f);
            CHECK_EQ(processed.frames[processed.n_frames - 1], 0.0f);
            free(processed.frames);
        }
        free(original.frames);
    }
}

static void test_sampler_project(void)
{
    char path[256], wav[256], midi[256], copy_path[256];
    fixture_paths(path, sizeof(path), "sampler.yaml");
    fixture_paths(wav, sizeof(wav), "hit.wav");
    fixture_paths(midi, sizeof(midi), "pads.mid");
    fixture_paths(copy_path, sizeof(copy_path), "sampler-copy.yaml");
    CHECK_EQ(sample_fixture(wav, 1, 16, 1, 128), 0);
    /* C2 at zero, D2 at tick one, note-off and unmapped note at tick two. */
    const uint8_t events[] = {0, 0x90, 36, 100, 1, 0x90, 38, 100,
                              1, 0x80, 36, 0, 0, 0x90, 60, 100,
                              1, 0x90, 38, 0, 5, 0xff, 0x2f, 0};
    const uint8_t *tracks[] = {events};
    size_t lengths[] = {sizeof(events)};
    CHECK_EQ(write_smf(midi, 0, 96, tracks, lengths, 1), 0);
    CHECK_EQ(write_text(path, sampler_yaml), 0);
    MM_Project project;
    int status = MM_Project_init(&project, path);
    CHECK_EQ(status, 0);
    if (status) return;
    CHECK_EQ(project.n_samples, 2U);
    CHECK_EQ(project.samples[1].n_frames, 56U);
    CHECK_EQ(project.n_wave_tables, 1U);
    CHECK_EQ(project.tracks_arr[0].n_pads, 3U);
    CHECK_EQ(project.file->samplers[0].pads[2].note, 39U);
    CHECK(project.songs[0].tracks_arr[0].pads[0].sample == project.songs[1].tracks_arr[0].pads[0].sample);
    CHECK(project.songs[0].tracks_arr[0].pads != project.songs[1].tracks_arr[0].pads);
    CHECK_EQ(MM_Proj_File_write(project.file, copy_path), 0);
    MM_Project copy;
    CHECK_EQ(MM_Project_init(&copy, copy_path), 0);
    CHECK_EQ(copy.file->num_samplers, 1U);
    CHECK_EQ(copy.file->num_samples, 2U);
    CHECK_EQ(copy.file->samples[1].fade_curve, MM_FADE_EXP);
    CHECK_EQ(copy.file->samples[1].trim_start_ms, 1);
    CHECK_EQ(copy.file->samples[1].trim_end_ms, 1);
    CHECK_EQ(copy.file->samples[1].semitones_shift, 12);
    CHECK_EQ(copy.file->samples[1].fade_in_ms, 1);
    CHECK_EQ(copy.file->samples[1].fade_out_ms, 1);
    CHECK_EQ(copy.samples[1].n_frames, 56U);
    CHECK_EQ(copy.file->num_wave_shapes, 1U);
    CHECK(strcmp(copy.file->samples[0].sample_path, "hit.wav") == 0);
    CHECK_EQ(copy.tracks_arr[0].pads[0].gain, 0.5);
    MM_Project_free(&copy);
    MM_Ring_Buffer *queue = MM_Ring_Buffer__init(64, sizeof(MM_AudioCommand));
    MM_AudioEngine engine;
    CHECK_EQ(MM_AudioEngine_init_offline(&engine, &project, queue), 0);
    float out[256];
    MM_AudioCommand command = {.cmd_type = MM_CMD_PLAY};
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 256);
    CHECK_EQ(out[0], 0.125f);
    CHECK_EQ(out[41], 0.125f);
    CHECK_EQ(out[42], 0.375f);
    CHECK_EQ(out[100], 0.375f); /* note-off does not truncate one-shot */
    CHECK_EQ(out[127], 0.375f);
    CHECK_EQ(out[128], 0.25f);
    CHECK_EQ(out[169], 0.25f);
    CHECK_EQ(out[170], 0.0f);
    /* Seek after the hits' tails must not audition historical note-ons. */
    command = (MM_AudioCommand){.cmd_type = MM_CMD_SEEK, .sequence = 0, .tick = 6, .play = true};
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 1);
    CHECK_EQ(out[0], 0.0f);
    /* Seeking into a hit starts partway through it, preserving the original end. */
    command.tick = 2;
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 87);
    CHECK_EQ(out[0], 0.375f);
    CHECK_EQ(out[43], 0.375f);
    CHECK_EQ(out[44], 0.25f);
    CHECK_EQ(out[85], 0.25f);
    CHECK_EQ(out[86], 0.0f);
    command.cmd_type = MM_CMD_STOP;
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 1);
    command = (MM_AudioCommand){.cmd_type = MM_CMD_TRIGGER_SAMPLE, .track = 0, .note = 36};
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 64);
    CHECK_EQ(out[0], 0.125f);
    CHECK_EQ(out[63], 0.125f);
    CHECK(!engine.playing && engine.sequence_samples == 0);
    CHECK(MM_Ring_Buffer__push(queue, &command)); /* Restart same pad. */
    command.note = 38;
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 129);
    CHECK_EQ(out[127], 0.375f);
    CHECK_EQ(out[128], 0.0f);
    /* Live audition mixes with sequenced hits, without advancing paused time. */
    command = (MM_AudioCommand){.cmd_type = MM_CMD_SEEK, .sequence = 0, .tick = 0, .play = true};
    CHECK(MM_Ring_Buffer__push(queue, &command));
    command = (MM_AudioCommand){.cmd_type = MM_CMD_TRIGGER_SAMPLE, .track = 0, .note = 38};
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 1);
    CHECK_EQ(out[0], 0.375f);
    command.cmd_type = MM_CMD_STOP;
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 1);
    CHECK_EQ(out[0], 0.0f);
    command.cmd_type = MM_CMD_TRIGGER_SAMPLE;
    command.track = 99; /* Out-of-range and synth tracks ignore preview commands. */
    CHECK(MM_Ring_Buffer__push(queue, &command));
    command.track = 1;
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 1);
    CHECK_EQ(out[0], 0.0f);
    command.track = 0;
    CHECK(MM_Ring_Buffer__push(queue, &command));
    MM_AudioEngine_render(&engine, out, 1);
    CHECK_EQ(out[0], 0.25f);
    CHECK_EQ(MM_AudioEngine_select_song(&engine, 1), 0);
    MM_AudioEngine_render(&engine, out, 1);
    CHECK_EQ(out[0], 0.0f); /* Switching clears live and sequenced voices. */
    project.tracks_arr[0].pads[0].gain = 0.25;
    CHECK_EQ(MM_AudioEngine_select_song(&engine, 0), 0);
    CHECK_EQ(project.tracks_arr[0].pads[0].gain, 0.5);
    CHECK_EQ(MM_AudioEngine_select_song(&engine, 1), 0);
    CHECK_EQ(project.tracks_arr[0].pads[0].gain, 0.25);
    MM_AudioEngine_destroy(&engine);
    MM_Ring_Buffer__free(queue);
    MM_Project_free(&project);
}

static void test_sampler_rejections(void)
{
    const struct { const char *from, *to; } invalid[] = {
        {"note: D2", "note: C2"}, {"mpc_mode_keybind: s", "mpc_mode_keybind: k"},
        {"note: Eb2", "note: C10"}, {"note: Eb2", "note: C-2"},
        {"note: Eb2", "note: H2"}, {"sample: HIT, mpc", "sample: MISSING, mpc"},
        {"mpc_mode_keybind: k", "mpc_mode_keybind: kk"},
        {"mpc_mode_keybind: k", "mpc_mode_keybind: ''"},
        {"mpc_mode_keybind: k", "mpc_mode_keybind: ' '"},
        {"gain: 0.5}", "gain: 2}"}, {"gain: 0.5}", "gain: .nan}"},
        {"mpc_mode_keybind: k, gain: 0.5", "mpc_mode_keybind: k, gain: 2"},
        {"mpc_mode_keybind: k, gain: 0.5", "mpc_mode_keybind: k, gain: .nan"},
        {"mpc_mode_keybind: k, gain: 0.5", "gain: 0.5"},
        {"sample: HIT, mpc_mode_keybind: k", "mpc_mode_keybind: k"},
        {"note: C2, sample: HIT", "sample: HIT"},
        {"generator: KIT", "generator: UNKNOWN"},
        {"generator: KIT", "generator: KIT, wave: SIN"},
        {"type: SAMPLER", "type: SAMPLER\n    amplitude: 1"},
        {"type: SAMPLER", "type: SAMPLER\n    sum: {}"},
        {"type: SAMPLER", "type: SAMPLER\n    multiply: {}"},
        {"type: SAMPLER", "type: SAMPLER\n    type: SAMPLER"},
        {"{sample: hit.wav}", "{sample: hit.wav, fade_curve: NOPE}"},
        {"{sample: hit.wav}", "{sample: hit.wav, trim_start_ms: -1}"},
        {"{sample: hit.wav}", "{sample: hit.wav, semitones_shift: 97}"},
        {"{sample: hit.wav}", "{sample: hit.wav, fade_in_ms: .inf}"},
        {"{sample: hit.wav}", "{sample: hit.wav, sample: hit.wav}"},
        {"{sample: hit.wav}", "{sample: hit.wav, unknown: 0}"},
        {"{sample: hit.wav}", "{fade_curve: LINEAR}"},
        {"samples:\n", "wave_shapes: {}\nsamples:\n"},
        {"  BLEND:\n", "  KIT:\n"},
    };
    char path[256];
    fixture_paths(path, sizeof(path), "invalid-sampler.yaml");
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        const char *where = strstr(sampler_yaml, invalid[i].from);
        CHECK(where != NULL);
        if (!where) continue;
        size_t prefix = (size_t)(where - sampler_yaml);
        size_t size = strlen(sampler_yaml) + strlen(invalid[i].to) + 1;
        char *text = malloc(size);
        CHECK(text != NULL);
        if (!text) continue;
        memcpy(text, sampler_yaml, prefix);
        strcpy(text + prefix, invalid[i].to);
        strcat(text, where + strlen(invalid[i].from));
        CHECK_EQ(write_text(path, text), 0);
        MM_File_Project file;
        CHECK(MM_Proj_File_read(path, &file) != 0);
        MM_Proj_File_free(&file);
        free(text);
    }
}

static void test_bundled_projects(void)
{
    const char *paths[] = {"chiptune_project.yaml", "chiptune_wave_shapes.yaml",
                           "splash_screen.yaml", "chiptune_songs.yaml", "sampler_project.yaml"};
    for (size_t i = 0; i < sizeof(paths) / sizeof(*paths); i++) {
        MM_Project project;
        int result = MM_Project_init(&project, paths[i]);
        CHECK_EQ(result, 0);
        if (result != 0) continue;
        CHECK_EQ(project.n_songs, i == 3 ? 3U : 1U);
        CHECK_EQ(project.active_song, 0U);
        MM_Project_free(&project);
    }
}

static void cleanup_temp_directory(void)
{
    DIR *directory = opendir(temp_dir);
    struct dirent *entry;
    if (!directory) return;
    while ((entry = readdir(directory)) != NULL) {
        char path[512];
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        snprintf(path, sizeof(path), "%s/%s", temp_dir, entry->d_name);
        unlink(path);
    }
    closedir(directory);
    rmdir(temp_dir);
}

int main(void)
{
    char log_path[256];
    if (!mkdtemp(temp_dir)) {
        perror("mkdtemp");
        return 2;
    }
    snprintf(log_path, sizeof(log_path), "%s/test.log", temp_dir);
    if (log_init(log_path) != 0) {
        fprintf(stderr, "cannot initialize test log\n");
        return 2;
    }

    create_fixtures();
    test_time_and_wave_helpers();
    test_midi_parser();
    test_midi_rejections();
    test_project_file_and_roundtrip();
    test_project_file_rejections();
    test_project_compilation();
    test_multitrack_project();
    test_song_rejections();
    test_songs_and_switching();
    test_bundled_projects();
    test_sample_processing();
    test_provided_samples();
    test_sampler_project();
    test_sampler_rejections();
    test_tick_conversions();
    test_ring_buffer();
    test_ring_buffer_concurrency();
    test_offline_audio();
    test_audio_sequence_transitions();

    log_deinit();
    printf("%u checks, %u failures\n", checks, failures);
    cleanup_temp_directory();
    return failures == 0 ? 0 : 1;
}
