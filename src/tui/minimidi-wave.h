#ifndef MM_WAVE_EDITOR_H
#define MM_WAVE_EDITOR_H
#include "project/minimidi-proj.h"
#include <ncurses.h>

typedef struct {
    MM_WaveExpr *root;
    size_t preset, node;
    int field;
    char input[40];
    MM_Wavetable table;
} MM_WaveEditor;

bool MM_WaveEditor_equal(const MM_WaveEditor *left, const MM_WaveEditor *right);
bool MM_WaveEditor_copy(MM_WaveEditor *editor, const MM_WaveEditor *source);
bool MM_WaveEditor_open(MM_WaveEditor *editor, const MM_Project *project, size_t track);
void MM_WaveEditor_key(MM_WaveEditor *editor, const MM_Project *project, int key);
void MM_WaveEditor_draw(MM_WaveEditor *editor, const MM_Project *project, WINDOW *win);
#endif
