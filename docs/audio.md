# MIDI timing, audio, and transport

MiniMIDI accepts Standard MIDI Files with:

- format 0 or format 1 headers;
- metrical PPQN timing; and
- one or more `MTrk` chunks.

Format 1 tracks are flattened into one event stream and sorted by absolute
tick. If note-off and note-on events share a tick, note-off is processed first.
Source ticks are rescaled to the project PPQN, while the selected song's `tempo`
determines wall-clock playback. SMPTE time divisions and format 2 files are rejected.

Only note-on and note-off messages affect synthesis. A note-on with velocity
zero is treated as note-off. Other channel messages, meta events (including
tempo changes), and SysEx data are skipped. Their timing still contributes to
the source track duration.

Synth tracks have one oscillator per logical song track, so playback is monophonic
within that track even if its MIDI contains chords or multiple channels. The
latest note-on becomes active; a note-off silences it only when it matches the
currently active note. Velocity, program changes, controllers, pitch bend,
aftertouch, envelopes, and program-selected instruments are not modeled. Sampler playback
is described below.

The audio callback mixes all configured tracks into a single floating-point
mono channel and clamps the result to `[-1.0, 1.0]`. The mixer screen shows a
vertical peak meter in dBFS, measured on the mixed signal before that clamp, so
readings above 0 dBFS indicate that the mix is being clipped. The meter uses
green below -12 dBFS, yellow from -12 to -3 dBFS, and red at -3 dBFS and above.
At a sequence boundary the engine either restarts the sequence, advances to
the next one, or stops after the last finite sequence. Pressing play after the
complete arrangement has ended rewinds first.

Distinct MIDI paths are cached in the runtime project, so reusing a file across
songs or multiple assignments does not parse or store it more than once.

## Sampler playback

Each sampler track owns one sequenced voice and one live audition voice per
mapped pad (at most 128). Each voice reads a project-owned processed mono buffer.
MIDI note-ons trigger one-shots independently of note duration and velocity;
unmapped notes and note-offs are ignored. Different pads overlap; retriggering
the same pad restarts it. Pad gain multiplies track gain before the mix is clamped.
Synth tracks and sampler tracks can play together in a song.

Sample tails continue across clip and clip-loop boundaries, and sequenced voices
clear at sequence boundaries and arrangement completion. Pausing freezes
sequenced voices. Seeking clears voices and resumes hits at their elapsed
sample position in the selected clip, so expired hits are not replayed. A seek
does not reconstruct tails from earlier clips or earlier loop iterations.

MPC audition uses separate voices and runs even while paused or after arrangement
completion, without advancing the transport. Closing MPC lets audition finish.
Live voices continue across automatic sequence changes; stop, rewind, seek, and
song changes clear them. The queue retains its one-producer/one-consumer contract.
Samples are decoded, downmixed, trimmed, resampled, and faded before audio starts;
rendering only advances fixed voice cursors and mixes existing buffer values.
Pad gain edits stop the PortAudio stream while updating per-track session data.

## Threading and transport

The main/UI thread produces `MM_AudioCommand` values and the PortAudio callback
consumes them through `MM_Ring_Buffer`. This is a single-producer,
single-consumer queue; adding producers or consumers requires a design change.
Push/pop copy fixed-size values and return false for full/empty queues. Storage
reserves one extra internal slot, so the public capacity remains the requested
number of commands. Release/acquire operations publish queue contents.

Commands cover play, pause, stop, return to beginning, seek, and live sample
triggers carrying a track index and MIDI note. Seek carries a
sequence index, tick, serial, and requested playback state. The published seek
serial lets the UI wait for callback acknowledgement before following position.
The callback owns playback cursors, sequence repeats, oscillator phases, and
note dispatch. Tempo and track gain are atomics; published atomics expose audio
time, sequence, tick, play state, active notes, seek acknowledgement, and peak.
Separate atomic fields are not a transactional snapshot of the entire engine.

Keep allocation, file access, terminal calls, blocking locks, and logging out
of the render path. Structural runtime edits must stop the stream before
replacing storage the callback reads. Do not equate transport pause with callback
suspension: a paused transport still has an active stream.

## Song changes

`MM_AudioEngine_select_song` runs on the main thread and requires a stopped
PortAudio stream (or an offline engine with no concurrent render). Transport
pause alone is insufficient. The caller stops the stream, selects the song,
resets the UI's sequence/track references, and restarts the stream. The function
rejects a live stream or an invalid song index without changing the song.

Switching saves session tempo and gains on the outgoing song and restores the
incoming song's settings and wave pointers. It drains pending commands while
both queue endpoints are quiescent, resets all track cursors, oscillators, and sample voices,
clears posted notes/peak/seek acknowledgement, and rewinds the new song paused.
Audio track storage has four slots allocated at initialization, so selecting a
song with more tracks requires no callback allocation. Selecting the current
song changes nothing. Sequence completion remains within the selected song.

## Offline rendering

`MM_AudioEngine_init_offline` initializes rendering state without opening an
audio device. `MM_AudioEngine_render` fills a caller-provided mono float buffer;
commands still enter through the queue. Destroy the engine before releasing its
project and queue. Automated tests use this path for deterministic playback and
sequence-transition checks. It does not validate device support or audible output.
