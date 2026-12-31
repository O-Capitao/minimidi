#include "audio/minimidi-audio.h"

#include "common/globals.h"
#include "common/minimidi-log.h"

#include <math.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define BUFFER_SIZE 512

static uint64_t ticks_to_samples(const MM_AudioEngine *engine, uint64_t ticks)
{
    long double numerator = (long double)ticks * 60.0L * engine->project->file->sample_rate;
    long double denominator = (long double)engine->project->ppqn
                           * engine->rendered_tempo;
    return (uint64_t)ceill(numerator / denominator);
}

static uint64_t samples_to_ticks(const MM_AudioEngine *engine, uint64_t samples)
{
    long double numerator = (long double)samples
                          * engine->rendered_tempo
                          * engine->project->ppqn;
    long double denominator = 60.0L * engine->project->file->sample_rate;
    return (uint64_t)(numerator / denominator);
}

static void synth_reset(MM_Synth *synth)
{
    synth->phase = 0.0;
    synth->note_on = false;
}

static void synth_note_on(MM_Synth *synth, uint8_t note)
{
    synth->active_note = note;
    synth->note_on = true;
}

static void synth_note_off(MM_Synth *synth, uint8_t note)
{
    if (synth->note_on && synth->active_note == note) synth->note_on = false;
}
static double synth_sample(MM_Synth *synth)
{
    double sample;
    double frequency;
    if (!synth->note_on) return 0.0;

    frequency = 440.0 * pow(2.0, ((int)synth->active_note - 69) / 12.0);
    
    if (synth->wavetable) {
        double position = synth->phase * MM_WAVETABLE_SIZE;
        size_t index = (size_t)position;
        size_t next = (index + 1) % MM_WAVETABLE_SIZE;
        double fraction = position - (double)index;
        sample = synth->wavetable->samples[index] * (1.0 - fraction)
               + synth->wavetable->samples[next] * fraction;
    } else switch (synth->wave) {
        case MM_WAVE_SQUARE:
            sample = synth->phase < 0.5 ? 1.0 : -1.0;
            break;
        case MM_WAVE_TRIANGLE:
            sample = 1.0 - 4.0 * fabs(synth->phase - 0.5);
            break;
        case MM_WAVE_SIN:
            sample = sin(2.0 * PI * synth->phase);
            break;
        default:
            sample = 0.0;
            break;
    }
    
    synth->phase += frequency / synth->sample_rate;
    synth->phase -= floor(synth->phase);
    return sample;
}

static void audio_track_reset(MM_AudioTrack *track, MM_SequenceTrack *arrangement)
{
    track->arrangement = arrangement;
    track->clip_index = 0;
    track->event_index = 0;
    track->cycle_index = 0;
    track->active_clip = NULL;
    synth_reset(&track->synth);
    memset(track->sample_voices, 0, sizeof(track->sample_voices));
}

static void engine_load_sequence(MM_AudioEngine *engine, size_t index)
{
    size_t i;
    MM_Sequence *sequence = &engine->project->sequence_arr[index];
    engine->active_sequence_index = index;
    engine->sequence_samples = 0;
    engine->sequence_length_samples = ticks_to_samples(engine, sequence->length_ticks);
    for (i = 0; i < engine->n_tracks; i++)
        audio_track_reset(&engine->tracks_arr[i], &sequence->tracks[i]);
    atomic_store_explicit(&engine->posted_sequence_index, index, memory_order_relaxed);
    atomic_store_explicit(&engine->posted_sequence_tick, 0, memory_order_relaxed);
}

static void clear_previews(MM_AudioEngine *engine)
{
    for (size_t i = 0; i < engine->n_tracks; i++)
        memset(engine->tracks_arr[i].preview_voices, 0, sizeof(engine->tracks_arr[i].preview_voices));
}

static void engine_rewind(MM_AudioEngine *engine)
{
    clear_previews(engine);
    engine->total_samples = 0;
    engine->finished = false;
    engine->active_sequence_play = 1;
    engine_load_sequence(engine, 0);
    atomic_store_explicit(&engine->posted_audio_time, 0.0, memory_order_relaxed);
}

static void trigger_sample(const MM_Track *track, MM_SampleVoice *voices, uint8_t note, uint64_t elapsed)
{
    for (size_t i = 0; i < track->n_pads; i++) {
        if (track->pads[i].file->note != note) continue;
        voices[i].active = elapsed < track->pads[i].sample->n_frames;
        voices[i].position = voices[i].active ? (size_t)elapsed : 0;
        break;
    }
}

static double sampler_sample(const MM_Track *track, MM_SampleVoice *voices)
{
    double mixed = 0;
    for (size_t i = 0; i < track->n_pads; i++) {
        MM_SampleVoice *voice = &voices[i];
        if (!voice->active) continue;
        const MM_SamplerPad *pad = &track->pads[i];
        mixed += pad->sample->frames[voice->position++] * pad->gain;
        if (voice->position >= pad->sample->n_frames) voice->active = false;
    }
    return mixed;
}

static double audio_track_sample(MM_AudioEngine *engine, MM_AudioTrack *track, uint64_t sequence_tick, size_t track_index)
{
    const MM_Track *config = &engine->project->tracks_arr[track_index];
    MM_SequenceTrack *arrangement = track->arrangement;
    const MM_Clip *clip;
    uint64_t local_tick;
    uint64_t cycle;
    uint64_t source_position;

    while (track->clip_index < arrangement->n_clips
           && sequence_tick >= arrangement->clips[track->clip_index].end_tick) {
        synth_reset(&track->synth);
        track->clip_index++;
        track->active_clip = NULL;
        track->event_index = 0;
        track->cycle_index = 0;
    }
    if (track->clip_index >= arrangement->n_clips) goto render_sample;
    clip = &arrangement->clips[track->clip_index];
    if (sequence_tick < clip->start_tick) goto render_sample;

    if (track->active_clip != clip) {
        track->active_clip = clip;
        track->event_index = 0;
        track->cycle_index = 0;
        synth_reset(&track->synth);
    }
    local_tick = sequence_tick - clip->start_tick;
    if (!clip->loop && local_tick >= clip->source_duration_ticks) {
        synth_reset(&track->synth);
        goto render_sample;
    }
    cycle = clip->loop ? local_tick / clip->source_duration_ticks : 0;
    source_position = clip->loop ? local_tick % clip->source_duration_ticks : local_tick;
    if (cycle != track->cycle_index) {
        track->cycle_index = cycle;
        track->event_index = 0;
        synth_reset(&track->synth);
    }

    while (track->event_index < clip->midi->track.n_events) {

        MM_MidiEvent *event = &clip->midi->track.event_arr[track->event_index];
        uint64_t event_tick = clip->project_event_ticks[track->event_index];
        if (event_tick > source_position) break;
        if (event->status_code == MIDI_NOTE_ON){
            if (config->n_pads) {
                uint64_t trigger_tick = clip->start_tick + cycle * clip->source_duration_ticks + event_tick;
                uint64_t trigger_frame = ticks_to_samples(engine, trigger_tick);
                uint64_t elapsed = engine->sequence_samples > trigger_frame
                    ? engine->sequence_samples - trigger_frame : 0;
                trigger_sample(config, track->sample_voices, event->note_number, elapsed);
            } else synth_note_on(&track->synth, event->note_number);

            // emmit note for TUI
            atomic_store_explicit( &engine->posted_active_notes[track_index],
                event->note_number,
                memory_order_relaxed );

        } else if (event->status_code == MIDI_NOTE_OFF){
            synth_note_off(&track->synth, event->note_number);
            
            // emmit note for TUI
            atomic_store_explicit( &engine->posted_active_notes[track_index],
                -1,
                memory_order_relaxed );
        }
        track->event_index++;
     }
render_sample:
    return (config->n_pads ? sampler_sample(config, track->sample_voices) : synth_sample(&track->synth))
         * atomic_load_explicit(&track->gain, memory_order_relaxed);
}

static void process_commands(MM_AudioEngine *engine)
{
    MM_AudioCommand command;
    unsigned int serial = atomic_load_explicit(&engine->posted_seek, memory_order_relaxed);
    while (MM_Ring_Buffer__pop(engine->cmd_queue, &command)) {
        switch (command.cmd_type) {
            case MM_CMD_TRIGGER_SAMPLE:
                if (command.track < engine->n_tracks)
                    trigger_sample(&engine->project->tracks_arr[command.track],
                        engine->tracks_arr[command.track].preview_voices, command.note, 0);
                break;
            case MM_CMD_SEEK:
                if (command.sequence >= engine->project->n_sequences) break;
                engine->finished = false;
                engine->playing = command.play;
                serial = command.serial;
                engine->active_sequence_play = 1;
                clear_previews(engine);
                engine_load_sequence(engine, command.sequence);
                engine->sequence_samples = ticks_to_samples(engine, command.tick);
                engine->total_samples = engine->sequence_samples;
                atomic_store(&engine->posted_sequence_tick, command.tick);
                break;
            case MM_CMD_PLAY:
                if (engine->finished) engine_rewind(engine);
                engine->playing = true;
                break;
            case MM_CMD_PAUSE:
                engine->playing = false;
                break;
            case MM_CMD_STOP:
                engine->playing = false;
                engine_rewind(engine);
                break;
            case MM_CMD_BACK_TO_BEGINNING:
                engine_rewind(engine);
                break;
        }
    }
    atomic_store_explicit(&engine->posted_playing, engine->playing, memory_order_relaxed);
    atomic_store_explicit(&engine->posted_seek, serial, memory_order_release);
}

static void advance_sequence(MM_AudioEngine *engine)
{
    MM_Sequence *sequence = &engine->project->sequence_arr[engine->active_sequence_index];
    if (sequence->n_repeats == 0 || engine->active_sequence_play < sequence->n_repeats) {
        if (sequence->n_repeats != 0) engine->active_sequence_play++;
        engine_load_sequence(engine, engine->active_sequence_index);
    } else if (engine->active_sequence_index + 1 < engine->project->n_sequences) {
        engine->active_sequence_play = 1;
        engine_load_sequence(engine, engine->active_sequence_index + 1);
    } else {
        size_t i;
        engine->playing = false;
        engine->finished = true;
        for (i = 0; i < engine->n_tracks; i++)
            audio_track_reset(&engine->tracks_arr[i], engine->tracks_arr[i].arrangement);
        atomic_store_explicit(&engine->posted_playing, false, memory_order_relaxed);
    }
}

static int pa_stream_callback(const void *input, void *output,
                              unsigned long frames_per_buffer,
                              const PaStreamCallbackTimeInfo *time_info,
                              PaStreamCallbackFlags flags, void *user_data)
{
    MM_AudioEngine *engine = user_data;
    (void)input;
    (void)time_info;
    (void)flags;
    MM_AudioEngine_render(engine, output, frames_per_buffer);
    return paContinue;
}

void MM_AudioEngine_render(MM_AudioEngine *engine, float *out, size_t frames)
{
    size_t frame;
    double block_peak = 0.0;
    if (!engine || !out) return;
    process_commands(engine);

    unsigned int tempo = atomic_load_explicit(&engine->tempo, memory_order_relaxed);
    if (engine->rendered_tempo != tempo) {
        MM_Sequence *sequence = &engine->project->sequence_arr[engine->active_sequence_index];
        uint64_t tick = atomic_load_explicit(&engine->posted_sequence_tick, memory_order_relaxed);
        engine->rendered_tempo = tempo;
        engine->sequence_samples = ticks_to_samples(engine, tick);
        engine->sequence_length_samples = ticks_to_samples(engine, sequence->length_ticks);
    }
    for (frame = 0; frame < frames; frame++) {
        double mixed = 0.0;
        if (engine->playing) {
            uint64_t tick = samples_to_ticks(engine, engine->sequence_samples);
            size_t track_index;
            for (track_index = 0; track_index < engine->n_tracks; track_index++)
                mixed += audio_track_sample(engine, &engine->tracks_arr[track_index], tick, track_index);
            engine->sequence_samples++;
            engine->total_samples++;
            atomic_store_explicit(&engine->posted_sequence_tick, tick, memory_order_relaxed);
            if (engine->sequence_samples >= engine->sequence_length_samples)
                advance_sequence(engine);
        }
        for (size_t i = 0; i < engine->n_tracks; i++)
            mixed += sampler_sample(&engine->project->tracks_arr[i], engine->tracks_arr[i].preview_voices)
                * atomic_load_explicit(&engine->tracks_arr[i].gain, memory_order_relaxed);
        if (fabs(mixed) > block_peak) block_peak = fabs(mixed);
        if (mixed > 1.0) mixed = 1.0;
        else if (mixed < -1.0) mixed = -1.0;
        out[frame] = (float)mixed;
    }

    {
        double peak = atomic_load_explicit(&engine->posted_output_peak,
                                           memory_order_relaxed) * 0.85;
        if (block_peak > peak) peak = block_peak;
        atomic_store_explicit(&engine->posted_output_peak, peak, memory_order_relaxed);
    }
    atomic_store_explicit(&engine->posted_audio_time,
        (double)engine->total_samples / engine->project->file->sample_rate,
        memory_order_relaxed);
}

int MM_AudioEngine_init_offline(MM_AudioEngine *engine, MM_Project *project,
                                MM_Ring_Buffer *cmd_queue)
{
    size_t i;
    if (!engine || !project || !cmd_queue || project->n_sequences == 0) return -1;
    memset(engine, 0, sizeof(*engine));
    engine->project = project;
    engine->cmd_queue = cmd_queue;
    engine->n_tracks = project->n_tracks;
    engine->tracks_arr = calloc(MM_MAX_TRACKS, sizeof(*engine->tracks_arr));
    if (!engine->tracks_arr) return -1;
    for (i = 0; i < MM_MAX_TRACKS; i++) {
        atomic_init(&engine->tracks_arr[i].gain, i < engine->n_tracks ? project->tracks_arr[i].gain : 0.0);
        if (i >= engine->n_tracks) continue;
        engine->tracks_arr[i].synth.wave = project->tracks_arr[i].wave;
        engine->tracks_arr[i].synth.wavetable = project->tracks_arr[i].wavetable;
        engine->tracks_arr[i].synth.sample_rate = project->file->sample_rate;
    }
    atomic_init(&engine->posted_audio_time, 0.0);
    atomic_init(&engine->posted_output_peak, 0.0);
    atomic_init(&engine->tempo, project->song->tempo);
    engine->rendered_tempo = project->song->tempo;
    atomic_init(&engine->posted_sequence_index, 0);
    atomic_init(&engine->posted_sequence_tick, 0);
    atomic_init(&engine->posted_playing, false);
    atomic_init(&engine->posted_seek, 0);

    // disarm all emmited notes
    for (size_t i = 0; i < MM_MAX_TRACKS; i++){
        atomic_init(&engine->posted_active_notes[i], -1);
    }

    engine_rewind(engine);
    return 0;
}

int MM_AudioEngine_select_song(MM_AudioEngine *engine, size_t index)
{
    MM_AudioCommand discarded;
    if (!engine || !engine->project || index >= engine->project->n_songs
        || (engine->pa_st && Pa_IsStreamStopped(engine->pa_st) != 1)) return -1;
    if (index == engine->project->active_song) return 0;
    /* Both ends of the SPSC queue are quiescent while the stream is stopped. */
    while (MM_Ring_Buffer__pop(engine->cmd_queue, &discarded)) {}
    engine->project->song->tempo = atomic_load_explicit(&engine->tempo, memory_order_relaxed);
    for (size_t i = 0; i < engine->n_tracks; i++)
        engine->project->tracks_arr[i].gain = atomic_load_explicit(&engine->tracks_arr[i].gain,
                                                                  memory_order_relaxed);
    clear_previews(engine);
    MM_Project_select_song(engine->project, index);
    engine->n_tracks = engine->project->n_tracks;
    for (size_t i = 0; i < MM_MAX_TRACKS; i++) {
        MM_AudioTrack *track = &engine->tracks_arr[i];
        audio_track_reset(track, NULL);
        atomic_store_explicit(&track->gain, i < engine->n_tracks
            ? engine->project->tracks_arr[i].gain : 0.0, memory_order_relaxed);
        track->synth.wave = i < engine->n_tracks ? engine->project->tracks_arr[i].wave : MM_WAVE_SQUARE;
        track->synth.wavetable = i < engine->n_tracks ? engine->project->tracks_arr[i].wavetable : NULL;
        track->synth.sample_rate = engine->project->file->sample_rate;
        atomic_store_explicit(&engine->posted_active_notes[i], -1, memory_order_relaxed);
    }
    engine->playing = false;
    engine->rendered_tempo = engine->project->song->tempo;
    atomic_store_explicit(&engine->tempo, engine->rendered_tempo, memory_order_relaxed);
    atomic_store_explicit(&engine->posted_playing, false, memory_order_relaxed);
    atomic_store_explicit(&engine->posted_output_peak, 0.0, memory_order_relaxed);
    atomic_store_explicit(&engine->posted_seek, 0, memory_order_release);
    engine_rewind(engine);
    return 0;
}

int MM_AudioEngine_init(MM_AudioEngine *engine, MM_Project *project,
                        MM_Ring_Buffer *cmd_queue)
{
    PaError error;
    if (MM_AudioEngine_init_offline(engine, project, cmd_queue) != 0) return -1;

    error = Pa_Initialize();
    if (error != paNoError) {
        log_error("PortAudio initialization failed: %s", Pa_GetErrorText(error));
        fprintf(stderr, "PortAudio initialization failed: %s\n", Pa_GetErrorText(error));
        MM_AudioEngine_destroy(engine);
        return -1;
    }
    engine->pa_initialized = true;
    error = Pa_OpenDefaultStream(&engine->pa_st, 0, N_CHANNELS, paFloat32,
                                 project->file->sample_rate, BUFFER_SIZE,
                                 pa_stream_callback, engine);
    if (error != paNoError) {
        log_error("cannot open audio output at %u Hz: %s",
                  project->file->sample_rate, Pa_GetErrorText(error));
        fprintf(stderr, "cannot open audio output at %u Hz: %s\n",
                project->file->sample_rate, Pa_GetErrorText(error));
        MM_AudioEngine_destroy(engine);
        return -1;
    }
    error = Pa_StartStream(engine->pa_st);
    if (error != paNoError) {
        log_error("cannot start audio stream: %s", Pa_GetErrorText(error));
        fprintf(stderr, "cannot start audio stream: %s\n", Pa_GetErrorText(error));
        MM_AudioEngine_destroy(engine);
        return -1;
    }
    return 0;
}

int MM_AudioEngine_destroy(MM_AudioEngine *engine)
{
    int result = 0;
    if (!engine) return -1;
    if (engine->pa_st) {
        PaError error;
        if (Pa_IsStreamActive(engine->pa_st) == 1) {
            error = Pa_StopStream(engine->pa_st);
            if (error != paNoError) result = -1;
        }
        error = Pa_CloseStream(engine->pa_st);
        if (error != paNoError) result = -1;
        engine->pa_st = NULL;
    }
    if (engine->pa_initialized) {
        if (Pa_Terminate() != paNoError) result = -1;
        engine->pa_initialized = false;
    }
    free(engine->tracks_arr);
    engine->tracks_arr = NULL;
    engine->n_tracks = 0;
    return result;
}
