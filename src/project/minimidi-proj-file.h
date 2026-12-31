#ifndef MM_PROJ_FILE_H
#define MM_PROJ_FILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>



typedef enum {
    MM_WAVE_SQUARE = 0,
    MM_WAVE_TRIANGLE,
    MM_WAVE_SIN
} MM_WaveType;

typedef enum { MM_WAVE_EXPR_PRIMITIVE, MM_WAVE_EXPR_SUM, MM_WAVE_EXPR_MULTIPLY } MM_WaveExprType;
typedef struct MM_WaveExpr {
    MM_WaveExprType kind;
    MM_WaveType primitive;
    double amplitude, frequency_multiplier, phase, tilt, split, lean;
    struct MM_WaveExpr **children;
    char **child_names;
    size_t n_children;
} MM_WaveExpr;

typedef struct MM_File_WaveShape {
    char *name;
    MM_WaveExpr *expression;
} MM_File_WaveShape;

typedef enum { MM_FADE_LINEAR, MM_FADE_LOG, MM_FADE_EXP } MM_FadeCurve;

typedef struct MM_File_Sample {
    char *name;
    char *sample_path;          /* YAML spelling; owned */
    char *resolved_sample_path; /* relative to YAML; owned */
    double semitones_shift;
    double trim_start_ms, trim_end_ms, fade_in_ms, fade_out_ms;
    MM_FadeCurve fade_curve;
} MM_File_Sample;

typedef struct MM_File_SampleMap {
    uint8_t note;
    char *sample_name;
    char keybind; /* one printable ASCII character */
    double gain;
} MM_File_SampleMap;

typedef struct MM_File_Sampler {
    char *name;
    MM_File_SampleMap *pads;
    size_t n_pads;
} MM_File_Sampler;

const char *mm_wave_to_str(MM_WaveType type);
bool mm_wave_from_str(const char *text, MM_WaveType *type);

typedef struct MM_File_Sequence_Track_Midi_Assignment {
    char *midi_path;          /* spelling used in YAML */
    char *resolved_midi_path; /* relative to the project file */
    char *start;
    uint64_t start_ticks;
    double start_beats;
    bool loop;
    char *length;             /* NULL means natural MIDI duration */
    bool has_length;
    uint64_t length_ticks;
    double length_beats;
} MM_File_Sequence_Track_Midi_Assignment;

typedef struct MM_File_TrackConfig {
    char *name;
    MM_WaveType wave;
    char *wave_name;
    double gain;
} MM_File_TrackConfig;

typedef struct MM_File_Sequence_Track {
    MM_File_TrackConfig *config;
    char *track_name;
    MM_File_Sequence_Track_Midi_Assignment *assignments;
    size_t num_assignments;
} MM_File_Sequence_Track;

typedef struct MM_File_Sequence {
    char *name;
    char *length;
    uint64_t length_ticks;
    double length_beats;
    unsigned int n_repeats; /* total plays; zero means infinite */
    MM_File_Sequence_Track *tracks;
    size_t num_tracks;
} MM_File_Sequence;

typedef struct MM_File_Song {
    char *id; /* unique YAML mapping key; owned */
    char *name;
    unsigned int tempo;
    unsigned int beat_per_bar;
    MM_File_TrackConfig *track_configs;
    size_t num_track_configs;
    MM_File_Sequence *sequences;
    size_t num_sequences;
} MM_File_Song;

typedef struct MM_File_Project {
    char *name;
    char *filepath;
    unsigned int sample_rate;
    unsigned int ppqn;
    MM_File_WaveShape *wave_shapes;
    size_t num_wave_shapes;
    MM_File_Sample *samples;
    size_t num_samples;
    MM_File_Sampler *samplers;
    size_t num_samplers;
    MM_File_Song *songs;
    size_t num_songs;
} MM_File_Project;

int MM_Proj_File_parse_time(const char *text, unsigned int beats_per_bar,
                            unsigned int ppqn, uint64_t *ticks, double *beats);
int MM_Proj_File_read(const char *filepath, MM_File_Project *project);
void MM_Proj_File_free(MM_File_Project *project);
int MM_Proj_File_write(const MM_File_Project *project, const char *filepath);
void MM_WaveExpr_free(MM_WaveExpr *expression);

#endif
