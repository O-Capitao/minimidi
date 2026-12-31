#ifndef MM_TUI_TRANSPORT
#define MM_TUI_TRANSPORT

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum CommandType {
    MM_CMD_PLAY,
    MM_CMD_PAUSE,
    MM_CMD_STOP,
    MM_CMD_BACK_TO_BEGINNING,
    MM_CMD_TRIGGER_SAMPLE,
    MM_CMD_SEEK
} CommandType;

typedef struct MM_AudioCommand {
    CommandType cmd_type;
    size_t sequence;
    uint64_t tick;
    unsigned int serial;
    bool play;
    size_t track;
    uint8_t note;
} MM_AudioCommand;

#endif
