#ifndef cinder_vm_h
#define cinder_vm_h

#include <setjmp.h>

#include "object.h"
#include "table.h"
#include "value.h"

// A call frame: a closure being executed, its instruction pointer, and a
// pointer to the base of its window into the shared value stack.
typedef struct {
  ObjClosure* closure;
  uint8_t* ip;
  Value* slots;
} CallFrame;

typedef struct {
  CallFrame frames[FRAMES_MAX];
  int frameCount;

  Value stack[STACK_MAX];
  Value* stackTop;
  Table globals;       // global variables, by name
  Table strings;       // interned strings
  ObjUpvalue* openUpvalues;  // sorted list of upvalues still on the stack
  jmp_buf onError;     // unwind target for a fatal stack overflow

  // GC bookkeeping.
  size_t bytesAllocated;
  size_t nextGC;
  Obj* objects;        // intrusive list of every live heap object
  int grayCount;
  int grayCapacity;
  Obj** grayStack;
} VM;

typedef enum {
  INTERPRET_OK,
  INTERPRET_COMPILE_ERROR,
  INTERPRET_RUNTIME_ERROR,
} InterpretResult;

extern VM vm;

void initVM(void);
void freeVM(void);
InterpretResult interpret(const char* source);
void push(Value value);
Value pop(void);

#endif
