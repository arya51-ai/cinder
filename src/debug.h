#ifndef cinder_debug_h
#define cinder_debug_h

#include "chunk.h"

// Human-readable dump of a chunk's bytecode. Drives the `--dump` CLI flag and
// the DEBUG_PRINT_CODE / DEBUG_TRACE_EXECUTION build switches.
void disassembleChunk(Chunk* chunk, const char* name);
int disassembleInstruction(Chunk* chunk, int offset);

#endif
