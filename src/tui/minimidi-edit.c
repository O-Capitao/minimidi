#include "minimidi-edit.h"
#include <stdlib.h>

bool MM_Edit_find(const MM_SequenceTrack *track, uint64_t tick, int pitch,
                  bool allow_next, MM_EditNote *result)
{
    bool found = false;
    for (size_t c = 0; c < track->n_clips; c++) {
        const MM_Clip *clip = &track->clips[c];
        uint64_t duration = clip->source_duration_ticks;
        uint64_t cycle = clip->start_tick;
        if (tick >= clip->end_tick || !duration) continue;
        if (clip->loop && tick > cycle) cycle += (tick - cycle) / duration * duration;
        /* The next repetition suffices even for very long looped clips. */
        for (int pass = 0; pass < 2; pass++) {
            uint64_t span = clip->end_tick - cycle;
            if (span > duration) span = duration;
            for (size_t i = 0; i < clip->midi->track.n_events; i++) {
                const MM_MidiEvent *e = &clip->midi->track.event_arr[i];
                if (e->status_code != MIDI_NOTE_ON || !e->next ||
                    (pitch >= 0 && e->note_number != pitch)) continue;
                uint64_t on = clip->project_event_ticks[i];
                uint64_t off = clip->project_event_ticks[e->next - clip->midi->track.event_arr];
                if (on >= span || off <= on) continue;
                uint64_t start = cycle + on, end = cycle + (off < span ? off : span);
                if (end <= tick || (!allow_next && start > tick)) continue;
                if (found) {
                    if (result->start <= tick && (start > tick || start < result->start)) continue;
                    if (result->start > tick && start >= result->start) continue;
                }
                *result = (MM_EditNote){c, i, cycle, start, end, cycle, clip->loop ? cycle + span : clip->end_tick,
                                        e->note_number};
                found = true;
            }
            if (found || !clip->loop || duration >= clip->end_tick - cycle) break;
            cycle += duration;
        }
        if (found) break;
    }
    return found;
}

typedef struct {
    MM_MidiEvent event;
    uint64_t tick;
    size_t id, partner;
} EditEvent;

static int compare(const void *left, const void *right)
{
    const EditEvent *a = left, *b = right;
    if (a->tick != b->tick) return a->tick < b->tick ? -1 : 1;
    if (a->event.status_code != b->event.status_code)
        return a->event.status_code < b->event.status_code ? -1 : 1;
    return (a->id > b->id) - (a->id < b->id);
}

typedef enum {
    EDIT_INSERT,
    EDIT_REPLACE,
    EDIT_DELETE
} EditOperation;

/* Build a private event array so editing one assignment never changes another
   assignment of the same file. Keep note pairs intact across sorting. */
static bool write_note(MM_Clip *clip, MM_EditNote *note, EditOperation operation,
                        const MM_NoteClipboard *clipboard)
{
    size_t old_count = clip->midi ? clip->midi->track.n_events : 0;
    bool insert = operation == EDIT_INSERT;
    bool deleting = operation == EDIT_DELETE;
    size_t capacity = old_count + (insert ? 2 : 0);
    size_t on = insert ? old_count : note->event;
    size_t off;
    if (insert) {
        off = on + 1;
    } else {
        if (on >= old_count) return false;
        const MM_MidiEvent *source = clip->midi->track.event_arr;
        if (source[on].status_code != MIDI_NOTE_ON || !source[on].next) return false;
        off = (size_t)(source[on].next - source);
        if (off >= old_count || off == on || source[off].status_code != MIDI_NOTE_OFF)
            return false;
    }
    size_t count = deleting ? old_count - 2 : capacity;
    EditEvent *work = calloc(capacity, sizeof(*work));
    size_t *index = malloc(capacity * sizeof(*index));
    MM_Midi_File *file = calloc(1, sizeof(*file));
    MM_MidiEvent *events = count ? calloc(count, sizeof(*events)) : NULL;
    uint64_t *ticks = count ? calloc(count, sizeof(*ticks)) : NULL;
    if (!work || !index || !file || (count && (!events || !ticks))) {
        free(work); free(index); free(file); free(events); free(ticks);
        return false;
    }
    for (size_t i = 0; i < capacity; i++) index[i] = SIZE_MAX;
    size_t kept = 0;
    for (size_t i = 0; i < old_count; i++) {
        if (deleting && (i == on || i == off)) continue;
        MM_MidiEvent *source = clip->midi->track.event_arr;
        MM_MidiEvent *pair = source[i].next ? source[i].next : source[i].prev;
        work[kept++] = (EditEvent){source[i], clip->project_event_ticks[i], i,
                                   pair ? (size_t)(pair - source) : SIZE_MAX};
    }
    if (!deleting) {
        work[on].id = on;
        work[off].id = off;
        work[on].partner = off;
        work[off].partner = on;
        work[on].event.status_code = MIDI_NOTE_ON;
        work[off].event.status_code = MIDI_NOTE_OFF;
        work[on].event.note_number = work[off].event.note_number = note->pitch;
        work[on].event.evt_data[0] = work[off].event.evt_data[0] = note->pitch;
        work[on].event.note = work[off].event.note =
            (MidiNote){(Note)(note->pitch % 12), (int8_t)(note->pitch / 12 - 1)};
        if (insert) {
            work[on].event.channel = work[off].event.channel = clipboard ? clipboard->channel : 0;
            work[on].event.evt_data[1] = clipboard ? clipboard->velocity : 100;
            work[off].event.evt_data[1] = clipboard ? clipboard->release_velocity : 0;
        }
        work[on].tick = note->start - note->cycle;
        work[off].tick = note->end - note->cycle;
    }
    qsort(work, count, sizeof(*work), compare);
    for (size_t i = 0; i < count; i++) index[work[i].id] = i;
    for (size_t i = 0; i < count; i++) {
        events[i] = work[i].event;
        events[i].prev = events[i].next = NULL;
        if (work[i].partner != SIZE_MAX && index[work[i].partner] != SIZE_MAX) {
            MM_MidiEvent *pair = &events[index[work[i].partner]];
            if (events[i].status_code == MIDI_NOTE_ON) events[i].next = pair;
            else events[i].prev = pair;
        }
        ticks[i] = events[i].abs_ticks = work[i].tick;
        events[i].delta_ticks = ticks[i] - (i ? ticks[i-1] : 0);
    }
    if (!deleting) note->event = index[on];
    file->track.event_arr = events;
    file->track.n_events = count;
    file->track.total_ticks = clip->source_duration_ticks;
    if (clip->owns_midi) {
        free(clip->midi->track.event_arr);
        free(clip->midi);
        free((void *)clip->project_event_ticks);
    }
    clip->midi = file;
    clip->project_event_ticks = ticks;
    clip->owns_midi = true;
    free(work);
    free(index);
    return true;
}

bool MM_Edit_replace(MM_SequenceTrack *track, MM_EditNote *note)
{
    MM_Clip *clip = &track->clips[note->clip];
    if (!write_note(clip, note, EDIT_REPLACE, NULL)) return false;
    if (!clip->loop && clip->source_duration_ticks < note->end - note->cycle)
        clip->source_duration_ticks = note->end - note->cycle;
    return true;
}

static bool insert_note(MM_SequenceTrack *track, uint64_t length, uint64_t tick,
                         int pitch, uint64_t duration, const MM_NoteClipboard *clipboard,
                         MM_EditNote *note)
{
    size_t c = 0;
    if (tick >= length || !duration || pitch < 0 || pitch > 127) return false;
    while (c < track->n_clips && track->clips[c].end_tick <= tick) c++;
    bool gap = c == track->n_clips || track->clips[c].start_tick > tick;
    MM_Clip draft = {0};
    MM_Clip *expanded = NULL;
    if (gap) {
        draft.start_tick = c ? track->clips[c-1].end_tick : 0;
        draft.end_tick = c < track->n_clips ? track->clips[c].start_tick : length;
        draft.duration_ticks = draft.source_duration_ticks = draft.end_tick - draft.start_tick;
        expanded = malloc((track->n_clips + 1) * sizeof(*expanded));
        if (!expanded) return false;
    }
    MM_Clip *clip = gap ? &draft : &track->clips[c];
    uint64_t cycle = clip->start_tick, limit = clip->end_tick;
    if (clip->loop) {
        cycle += (tick - cycle) / clip->source_duration_ticks * clip->source_duration_ticks;
        if (limit - cycle > clip->source_duration_ticks) limit = cycle + clip->source_duration_ticks;
    }
    *note = (MM_EditNote){c, 0, cycle, tick, limit - tick > duration ? tick + duration : limit,
                          cycle, limit, pitch};
    if (!write_note(clip, note, EDIT_INSERT, clipboard)) {
        free(expanded);
        return false;
    }
    if (!clip->loop && clip->source_duration_ticks < note->end - cycle)
        clip->source_duration_ticks = note->end - cycle;
    if (gap) {
        for (size_t i = 0; i < c; i++) expanded[i] = track->clips[i];
        expanded[c] = draft;
        for (size_t i = c; i < track->n_clips; i++) expanded[i+1] = track->clips[i];
        free(track->clips);
        track->clips = expanded;
        track->n_clips++;
    }
    return true;
}

bool MM_Edit_insert(MM_SequenceTrack *track, uint64_t length, uint64_t tick,
                    int pitch, unsigned int step, MM_EditNote *note)
{
    return insert_note(track, length, tick, pitch, step, NULL, note);
}

bool MM_Edit_copy(const MM_SequenceTrack *track, const MM_EditNote *note,
                  MM_NoteClipboard *clipboard)
{
    if (note->clip >= track->n_clips || note->end <= note->start) return false;
    const MM_Clip *clip = &track->clips[note->clip];
    if (!clip->midi || note->event >= clip->midi->track.n_events) return false;
    const MM_MidiEvent *on = &clip->midi->track.event_arr[note->event];
    if (on->status_code != MIDI_NOTE_ON || !on->next) return false;
    *clipboard = (MM_NoteClipboard){
        .valid = true,
        .duration_ticks = note->end - note->start,
        .note_number = on->note_number,
        .channel = on->channel,
        .velocity = on->evt_data[1],
        .release_velocity = on->next->evt_data[1]
    };
    return true;
}

bool MM_Edit_paste(MM_SequenceTrack *track, uint64_t length, uint64_t tick,
                   int pitch, const MM_NoteClipboard *clipboard, MM_EditNote *note)
{
    if (!clipboard->valid) return false;
    return insert_note(track, length, tick, pitch, clipboard->duration_ticks, clipboard, note);
}

bool MM_Edit_delete(MM_SequenceTrack *track, const MM_EditNote *note)
{
    if (note->clip >= track->n_clips) return false;
    MM_EditNote selected = *note;
    return write_note(&track->clips[note->clip], &selected, EDIT_DELETE, NULL);
}
