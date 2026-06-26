#ifndef cinder_chunk_h
#define cinder_chunk_h

#include "common.h"
#include "value.h"

// The instruction set for the Cinder VM. Each opcode is one byte; some are
// followed by operand bytes in the bytecode stream.
typedef enum {
  OP_CONSTANT,       // [const_idx]   push constants[idx]
  OP_NIL,            //               push nil
  OP_TRUE,           //               push true
  OP_FALSE,          //               push false
  OP_POP,            //               discard top of stack
  OP_GET_LOCAL,      // [slot]        push the local at frame slot
  OP_SET_LOCAL,      // [slot]        store top into the local at frame slot
  OP_GET_GLOBAL,     // [const_idx]   push the named global
  OP_DEFINE_GLOBAL,  // [const_idx]   define a new global from top
  OP_SET_GLOBAL,     // [const_idx]   assign to an existing global
  OP_GET_UPVALUE,    // [idx]         push captured variable
  OP_SET_UPVALUE,    // [idx]         store into captured variable
  OP_EQUAL,          //               a == b
  OP_GREATER,        //               a > b
  OP_GREATER_EQUAL,  //               a >= b (IEEE: false if either is NaN)
  OP_LESS,           //               a < b
  OP_LESS_EQUAL,     //               a <= b (IEEE: false if either is NaN)
  OP_ADD,            //               a + b (numbers) or string concat
  OP_SUBTRACT,       //               a - b
  OP_MULTIPLY,       //               a * b
  OP_DIVIDE,         //               a / b
  OP_MODULO,         //               a % b
  OP_NOT,            //               logical not
  OP_NEGATE,         //               arithmetic negation
  OP_PRINT,          //               print top, with newline
  OP_JUMP,           // [hi][lo]      unconditional forward jump
  OP_JUMP_IF_FALSE,  // [hi][lo]      jump if top is falsey (top stays)
  OP_LOOP,           // [hi][lo]      jump backward
  OP_CALL,           // [argc]        call a callable with argc args
  OP_CLOSURE,        // [const_idx] {[isLocal][index]}*  wrap a function
  OP_CLOSE_UPVALUE,  //               hoist a captured local off the stack
  OP_RETURN,         //               return from the current function
  OP_BUILD_ARRAY,    // [count]       pop count values into a new array
  OP_INDEX_GET,      //               container[index]
  OP_INDEX_SET,      //               container[index] = value
} OpCode;

// A chunk holds compiled bytecode, the constant pool it references, and a
// parallel line-number table for error reporting.
typedef struct {
  int count;
  int capacity;
  uint8_t* code;
  int* lines;
  ValueArray constants;
} Chunk;

void initChunk(Chunk* chunk);
void freeChunk(Chunk* chunk);
void writeChunk(Chunk* chunk, uint8_t byte, int line);
int addConstant(Chunk* chunk, Value value);

#endif
