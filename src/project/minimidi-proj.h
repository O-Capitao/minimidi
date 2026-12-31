#ifndef MM_PROJ_H
#define MM_PROJ_H

#include "project/minimidi-proj-file.h"
#include "midi/minimidi.h"
#include "uthash.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct MM_Mid_Map_Entry {
    char *key;
    MM_Midi_File value;
    uint64_t *project_event_ticks;
    UT_hash_handle hh;
} MM_Mid_Map_Entry;

typedef struct MM_Sample {
    const MM_File_Sample *file; /* borrowed */
    float *frames;             /* owned processed mono samples */
    size_t n_frames;
} MM_Sample;

typedef struct MM_SamplerPad {
    const MM_File_SampleMap *file; /* borrowed */
    const MM_Sample *sample;      /* borrowed project buffer */
    double gain;                 /* session value; edit with callback suspended */
} MM_SamplerPad;

typedef struct MM_Track {
    MM_File_TrackConfig *config_file;
    const char *name;
    MM_WaveType wave;
    const struct MM_Wavetable *wavetable;
    double gain;
    MM_SamplerPad *pads; /* owned per-track session settings */
    size_t n_pads; /* nonzero identifies a sampler track */
} MM_Track;

#define MM_WAVETABLE_SIZE 2048
typedef struct MM_Wavetable {
    const char *name;
    double samples[MM_WAVETABLE_SIZE];
} MM_Wavetable;

typedef struct MM_Clip {
    MM_Midi_File *midi;
    const uint64_t *project_event_ticks;
    uint64_t start_tick;
    uint64_t duration_ticks;
    uint64_t end_tick;
    uint64_t source_duration_ticks; /* rescaled to project PPQN */
    bool owns_midi; /* session edits own the event array and tick offsets */
    bool loop;
} MM_Clip;

typedef struct MM_SequenceTrack {
    MM_Clip *clips;
    size_t n_clips;
} MM_SequenceTrack;

typedef struct MM_Sequence {
    const char *name;
    uint64_t length_ticks;
    double length_beats;
    unsigned int n_repeats; /* total plays; zero means infinite */
    MM_SequenceTrack *tracks; /* n_tracks entries */
} MM_Sequence;

typedef struct MM_Song {
    MM_File_Song *file; /* borrowed from the project file model */
    unsigned int tempo; /* session tempo */
    MM_Sequence *sequence_arr;
    size_t n_sequences;
    MM_Track *tracks_arr;
    size_t n_tracks;
} MM_Song;

typedef struct MM_Project {
    unsigned int ppqn;
    MM_File_Project *file;
    MM_Mid_Map_Entry *midi_map;
    MM_Song *songs; /* owns every song's runtime arrays */
    size_t n_songs;
    size_t active_song;
    MM_Song *song; /* borrowed active song; arrays below are borrowed views */
    MM_Sequence *sequence_arr;
    size_t n_sequences;
    MM_Track *tracks_arr;
    size_t n_tracks;
    MM_Sample *samples;
    size_t n_samples;
    MM_Wavetable *wave_tables;
    size_t n_wave_tables;
} MM_Project;

int MM_Wavetable_compile(MM_Wavetable *table, const MM_WaveExpr *expr);
int MM_Project_init(MM_Project *project, const char *filepath);
/* Main thread only, with audio callback suspended. Does not reset the engine. */
int MM_Project_select_song(MM_Project *project, size_t index);
void MM_Project_free(MM_Project *project);

#endif
