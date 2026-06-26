#ifndef cinder_common_h
#define cinder_common_h

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Compile-time switches. Flip these on with -D flags (see `make debug`) to
// surface bugs early:
//   DEBUG_TRACE_EXECUTION  - disassemble and dump the stack every instruction
//   DEBUG_PRINT_CODE       - disassemble each function after it compiles
//   DEBUG_STRESS_GC        - run a full collection before every allocation
//   DEBUG_LOG_GC           - log every GC allocation/free/mark

// Maximum number of local variables in scope and call frames in flight.
#define UINT8_COUNT (UINT8_MAX + 1)
#define FRAMES_MAX 64
#define STACK_MAX (FRAMES_MAX * UINT8_COUNT)

#endif
