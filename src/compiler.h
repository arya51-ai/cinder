#ifndef cinder_compiler_h
#define cinder_compiler_h

#include "object.h"
#include "vm.h"

// Compile `source` into a top-level function, or return NULL on a syntax error.
ObjFunction* compile(const char* source);

// Lets the GC mark functions that are still mid-compilation.
void markCompilerRoots(void);

#endif
