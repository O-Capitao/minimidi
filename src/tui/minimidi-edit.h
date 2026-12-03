#ifndef MM_EDIT_H
#define MM_EDIT_H

#include "project/minimidi-proj.h"

/* Sequence positions are in project ticks. End is exclusive. */
typedef struct MM_EditNote {
    size_t clip, event;
    uint64_t cycle, start, end, lower, upper;
    int pitch;
} MM_EditNote;

/* Value snapshot, independent of the source file and its event pointers. */
typedef struct MM_NoteClipboard {
    bool valid;
    uint64_t duration_ticks;
    uint8_t note_number;
    uint8_t channel;
    uint8_t velocity;
    uint8_t release_velocity;
} MM_NoteClipboard;

bool MM_Edit_copy(const MM_SequenceTrack *track, const MM_EditNote *note,
                  MM_NoteClipboard *clipboard);
bool MM_Edit_paste(MM_SequenceTrack *track, uint64_t length, uint64_t tick,
                   int pitch, const MM_NoteClipboard *clipboard, MM_EditNote *note);
bool MM_Edit_find(const MM_SequenceTrack *track, uint64_t tick, int pitch,
                  bool allow_next, MM_EditNote *result);
bool MM_Edit_insert(MM_SequenceTrack *track, uint64_t length, uint64_t tick,
                    int pitch, unsigned int step, MM_EditNote *note);
/* Delete the selected note-on/off pair from this clip, preserving shared files. */
bool MM_Edit_delete(MM_SequenceTrack *track, const MM_EditNote *note);
bool MM_Edit_replace(MM_SequenceTrack *track, MM_EditNote *note);
#endif
