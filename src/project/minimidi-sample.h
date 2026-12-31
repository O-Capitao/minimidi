#ifndef MM_SAMPLE_H
#define MM_SAMPLE_H

#include "project/minimidi-proj.h"

/* Load/process on the main thread only. Caller owns result->frames. */
int MM_Sample_load(MM_Sample *result, const MM_File_Sample *config,
                   unsigned int output_rate);

#endif
