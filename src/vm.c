#include <limits.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "common.h"
#include "compiler.h"
#include "debug.h"
#include "memory.h"
#include "object.h"
#include "vm.h"

VM vm;

static void resetStack(void) {
  vm.stackTop = vm.stack;
  vm.frameCount = 0;
  vm.openUpvalues = NULL;
}

static Value peek(int distance) { return vm.stackTop[-1 - distance]; }

// Report a runtime error with the message and a full call-stack trace, then
// unwind the VM so the REPL/runner can recover.
static void runtimeError(const char* format, ...) {
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fputs("\n", stderr);

  for (int i = vm.frameCount - 1; i >= 0; i--) {
    CallFrame* frame = &vm.frames[i];
    ObjFunction* function = frame->closure->function;
    size_t instruction = frame->ip - function->chunk.code - 1;
    fprintf(stderr, "[line %d] in ", function->chunk.lines[instruction]);
    if (function->name == NULL) {
      fprintf(stderr, "script\n");
    } else {
      fprintf(stderr, "%s()\n", function->name->chars);
    }
  }

  resetStack();
}

// ── Native function library ─────────────────────────────────────────────────

static char* cstrDup(const char* s) {
  size_t n = strlen(s);
  char* out = (char*)malloc(n + 1);
  memcpy(out, s, n + 1);
  return out;
}

// Render any value to a freshly malloc'd C string (caller frees). The depth cap
// prevents runaway recursion on pathological self-referential arrays.
static char* valueToCString(Value value, int depth) {
  switch (value.type) {
    case VAL_BOOL:
      return cstrDup(AS_BOOL(value) ? "true" : "false");
    case VAL_NIL:
      return cstrDup("nil");
    case VAL_NUMBER: {
      char buf[32];
      double n = AS_NUMBER(value);
      // isfinite guard: casting NaN/inf to long long is undefined behavior.
      if (isfinite(n) && n == (long long)n && n < 1e15 && n > -1e15) {
        snprintf(buf, sizeof(buf), "%lld", (long long)n);
      } else {
        snprintf(buf, sizeof(buf), "%g", n);
      }
      return cstrDup(buf);
    }
    case VAL_OBJ:
      switch (OBJ_TYPE(value)) {
        case OBJ_STRING:
          return cstrDup(AS_CSTRING(value));
        case OBJ_ARRAY: {
          if (depth > 16) return cstrDup("[...]");
          ObjArray* arr = AS_ARRAY(value);
          size_t cap = 2, len = 0;
          char* buf = (char*)malloc(cap);
          buf[len++] = '[';
          for (int i = 0; i < arr->elements.count; i++) {
            char* part = valueToCString(arr->elements.values[i], depth + 1);
            size_t pl = strlen(part);
            size_t extra = pl + 2;  // possible ", "
            while (len + extra + 2 > cap) {
              cap *= 2;
              buf = (char*)realloc(buf, cap);
            }
            if (i > 0) {
              buf[len++] = ',';
              buf[len++] = ' ';
            }
            memcpy(buf + len, part, pl);
            len += pl;
            free(part);
          }
          if (len + 2 > cap) {
            cap = len + 2;
            buf = (char*)realloc(buf, cap);
          }
          buf[len++] = ']';
          buf[len] = '\0';
          return buf;
        }
        case OBJ_CLOSURE: {
          ObjString* name = AS_CLOSURE(value)->function->name;
          char buf[128];
          snprintf(buf, sizeof(buf), "<fn %s>", name ? name->chars : "script");
          return cstrDup(buf);
        }
        case OBJ_FUNCTION: {
          ObjString* name = AS_FUNCTION(value)->name;
          char buf[128];
          snprintf(buf, sizeof(buf), "<fn %s>", name ? name->chars : "script");
          return cstrDup(buf);
        }
        case OBJ_NATIVE:
          return cstrDup("<native fn>");
        case OBJ_UPVALUE:
          return cstrDup("upvalue");
      }
      break;
  }
  return cstrDup("nil");  // Unreachable.
}

static bool clockNative(int argCount, Value* args) {
  (void)argCount;
  args[-1] = NUMBER_VAL((double)clock() / CLOCKS_PER_SEC);
  return true;
}

static bool lenNative(int argCount, Value* args) {
  (void)argCount;
  if (IS_STRING(args[0])) {
    args[-1] = NUMBER_VAL((double)AS_STRING(args[0])->length);
    return true;
  }
  if (IS_ARRAY(args[0])) {
    args[-1] = NUMBER_VAL((double)AS_ARRAY(args[0])->elements.count);
    return true;
  }
  runtimeError("len() expects a string or array.");
  return false;
}

static bool pushNative(int argCount, Value* args) {
  (void)argCount;
  if (!IS_ARRAY(args[0])) {
    runtimeError("push() expects an array as its first argument.");
    return false;
  }
  // args[0] (the array) and args[1] (the value) are live on the stack, so the
  // append's potential GC can't reclaim them.
  writeValueArray(&AS_ARRAY(args[0])->elements, args[1]);
  args[-1] = NIL_VAL;
  return true;
}

static bool popNative(int argCount, Value* args) {
  (void)argCount;
  if (!IS_ARRAY(args[0])) {
    runtimeError("pop() expects an array.");
    return false;
  }
  ValueArray* elements = &AS_ARRAY(args[0])->elements;
  if (elements->count == 0) {
    runtimeError("pop() from an empty array.");
    return false;
  }
  args[-1] = elements->values[--elements->count];
  return true;
}

static bool sqrtNative(int argCount, Value* args) {
  (void)argCount;
  if (!IS_NUMBER(args[0])) {
    runtimeError("sqrt() expects a number.");
    return false;
  }
  args[-1] = NUMBER_VAL(sqrt(AS_NUMBER(args[0])));
  return true;
}

static bool floorNative(int argCount, Value* args) {
  (void)argCount;
  if (!IS_NUMBER(args[0])) {
    runtimeError("floor() expects a number.");
    return false;
  }
  args[-1] = NUMBER_VAL(floor(AS_NUMBER(args[0])));
  return true;
}

static bool absNative(int argCount, Value* args) {
  (void)argCount;
  if (!IS_NUMBER(args[0])) {
    runtimeError("abs() expects a number.");
    return false;
  }
  args[-1] = NUMBER_VAL(fabs(AS_NUMBER(args[0])));
  return true;
}

static bool strNative(int argCount, Value* args) {
  (void)argCount;
  // A string is already a string; returning it directly also preserves any
  // embedded NUL bytes that a C-string round-trip would truncate.
  if (IS_STRING(args[0])) {
    args[-1] = args[0];
    return true;
  }
  char* c = valueToCString(args[0], 0);
  ObjString* s = copyString(c, (int)strlen(c));
  free(c);
  args[-1] = OBJ_VAL(s);
  return true;
}

static bool numNative(int argCount, Value* args) {
  (void)argCount;
  if (IS_NUMBER(args[0])) {
    args[-1] = args[0];
    return true;
  }
  if (!IS_STRING(args[0])) {
    runtimeError("num() expects a string or number.");
    return false;
  }
  const char* start = AS_CSTRING(args[0]);
  char* end;
  double value = strtod(start, &end);
  // nil if the string isn't a clean number.
  if (end == start || *end != '\0') {
    args[-1] = NIL_VAL;
  } else {
    args[-1] = NUMBER_VAL(value);
  }
  return true;
}

static bool typeNative(int argCount, Value* args) {
  (void)argCount;
  const char* name = "nil";
  switch (args[0].type) {
    case VAL_BOOL:   name = "bool"; break;
    case VAL_NIL:    name = "nil"; break;
    case VAL_NUMBER: name = "number"; break;
    case VAL_OBJ:
      switch (OBJ_TYPE(args[0])) {
        case OBJ_STRING: name = "string"; break;
        case OBJ_ARRAY:  name = "array"; break;
        case OBJ_CLOSURE:
        case OBJ_FUNCTION:
        case OBJ_NATIVE: name = "function"; break;
        default:         name = "object"; break;
      }
      break;
  }
  args[-1] = OBJ_VAL(copyString(name, (int)strlen(name)));
  return true;
}

static bool chrNative(int argCount, Value* args) {
  (void)argCount;
  if (!IS_NUMBER(args[0])) {
    runtimeError("chr() expects a number.");
    return false;
  }
  int code = (int)AS_NUMBER(args[0]);
  if (code < 0 || code > 255) {
    runtimeError("chr() expects a code in [0, 255].");
    return false;
  }
  char c = (char)code;
  args[-1] = OBJ_VAL(copyString(&c, 1));
  return true;
}

static bool ordNative(int argCount, Value* args) {
  (void)argCount;
  if (!IS_STRING(args[0]) || AS_STRING(args[0])->length < 1) {
    runtimeError("ord() expects a non-empty string.");
    return false;
  }
  args[-1] = NUMBER_VAL((double)(uint8_t)AS_CSTRING(args[0])[0]);
  return true;
}

static bool writeNative(int argCount, Value* args) {
  (void)argCount;
  printValue(args[0]);  // No trailing newline.
  args[-1] = NIL_VAL;
  return true;
}

// ── Closures & upvalues ─────────────────────────────────────────────────────

static void defineNative(const char* name, NativeFn function, int arity) {
  // Push the name and the native as temporary roots: tableSet may grow the
  // globals table and trigger a collection.
  push(OBJ_VAL(copyString(name, (int)strlen(name))));
  push(OBJ_VAL(newNative(function, name, arity)));
  tableSet(&vm.globals, AS_STRING(vm.stack[0]), vm.stack[1]);
  pop();
  pop();
}

static bool call(ObjClosure* closure, int argCount) {
  if (argCount != closure->function->arity) {
    runtimeError("%s() expected %d arguments but got %d.",
                 closure->function->name ? closure->function->name->chars
                                         : "fn",
                 closure->function->arity, argCount);
    return false;
  }

  if (vm.frameCount == FRAMES_MAX) {
    runtimeError("Stack overflow.");
    return false;
  }

  CallFrame* frame = &vm.frames[vm.frameCount++];
  frame->closure = closure;
  frame->ip = closure->function->chunk.code;
  frame->slots = vm.stackTop - argCount - 1;
  return true;
}

static bool callValue(Value callee, int argCount) {
  if (IS_OBJ(callee)) {
    switch (OBJ_TYPE(callee)) {
      case OBJ_CLOSURE:
        return call(AS_CLOSURE(callee), argCount);
      case OBJ_NATIVE: {
        ObjNative* native = (ObjNative*)AS_OBJ(callee);
        if (native->arity >= 0 && argCount != native->arity) {
          runtimeError("%s() expected %d arguments but got %d.", native->name,
                       native->arity, argCount);
          return false;
        }
        Value* args = vm.stackTop - argCount;
        if (native->function(argCount, args)) {
          // Result was written to args[-1] (the old callee slot); drop the args.
          vm.stackTop -= argCount;
          return true;
        }
        return false;  // Native already reported the error.
      }
      default:
        break;  // Non-callable object.
    }
  }
  runtimeError("Can only call functions.");
  return false;
}

// Capture a local at `local` into an upvalue, reusing an existing open upvalue
// for the same slot so all closures over one variable share it.
static ObjUpvalue* captureUpvalue(Value* local) {
  ObjUpvalue* prevUpvalue = NULL;
  ObjUpvalue* upvalue = vm.openUpvalues;
  // The list is kept sorted by stack slot, descending.
  while (upvalue != NULL && upvalue->location > local) {
    prevUpvalue = upvalue;
    upvalue = upvalue->next;
  }

  if (upvalue != NULL && upvalue->location == local) {
    return upvalue;
  }

  ObjUpvalue* createdUpvalue = newUpvalue(local);
  createdUpvalue->next = upvalue;

  if (prevUpvalue == NULL) {
    vm.openUpvalues = createdUpvalue;
  } else {
    prevUpvalue->next = createdUpvalue;
  }

  return createdUpvalue;
}

// Hoist every open upvalue at or above `last` off the stack into its own
// storage, so the closure keeps working after the frame returns.
static void closeUpvalues(Value* last) {
  while (vm.openUpvalues != NULL && vm.openUpvalues->location >= last) {
    ObjUpvalue* upvalue = vm.openUpvalues;
    upvalue->closed = *upvalue->location;
    upvalue->location = &upvalue->closed;
    vm.openUpvalues = upvalue->next;
  }
}

static bool isFalsey(Value value) {
  return IS_NIL(value) || (IS_BOOL(value) && !AS_BOOL(value));
}

static bool concatenate(void) {
  // peek (not pop) so both operands stay rooted across the allocation.
  ObjString* b = AS_STRING(peek(0));
  ObjString* a = AS_STRING(peek(1));

  // Guard the int length arithmetic against overflow before allocating.
  if (a->length > INT_MAX - 1 - b->length) {
    runtimeError("String too large to concatenate.");
    return false;
  }

  int length = a->length + b->length;
  char* chars = ALLOCATE(char, length + 1);
  memcpy(chars, a->chars, a->length);
  memcpy(chars + a->length, b->chars, b->length);
  chars[length] = '\0';

  ObjString* result = takeString(chars, length);
  pop();
  pop();
  push(OBJ_VAL(result));
  return true;
}

// ── The interpreter loop ────────────────────────────────────────────────────

static InterpretResult run(void) {
  // A stack overflow inside push() longjmps back here and aborts the program
  // with a runtime error, the same as any other recoverable runtime fault.
  if (setjmp(vm.onError) != 0) {
    return INTERPRET_RUNTIME_ERROR;
  }

  CallFrame* frame = &vm.frames[vm.frameCount - 1];

#define READ_BYTE() (*frame->ip++)
#define READ_SHORT() \
  (frame->ip += 2, (uint16_t)((frame->ip[-2] << 8) | frame->ip[-1]))
#define READ_CONSTANT() \
  (frame->closure->function->chunk.constants.values[READ_BYTE()])
#define READ_STRING() AS_STRING(READ_CONSTANT())
#define BINARY_OP(valueType, op)                      \
  do {                                                \
    if (!IS_NUMBER(peek(0)) || !IS_NUMBER(peek(1))) { \
      runtimeError("Operands must be numbers.");      \
      return INTERPRET_RUNTIME_ERROR;                 \
    }                                                 \
    double b = AS_NUMBER(pop());                      \
    double a = AS_NUMBER(pop());                      \
    push(valueType(a op b));                          \
  } while (false)

  for (;;) {
#ifdef DEBUG_TRACE_EXECUTION
    printf("          ");
    for (Value* slot = vm.stack; slot < vm.stackTop; slot++) {
      printf("[ ");
      printValue(*slot);
      printf(" ]");
    }
    printf("\n");
    disassembleInstruction(
        &frame->closure->function->chunk,
        (int)(frame->ip - frame->closure->function->chunk.code));
#endif

    uint8_t instruction;
    switch (instruction = READ_BYTE()) {
      case OP_CONSTANT: {
        Value constant = READ_CONSTANT();
        push(constant);
        break;
      }
      case OP_NIL:   push(NIL_VAL); break;
      case OP_TRUE:  push(BOOL_VAL(true)); break;
      case OP_FALSE: push(BOOL_VAL(false)); break;
      case OP_POP:   pop(); break;

      case OP_GET_LOCAL: {
        uint8_t slot = READ_BYTE();
        push(frame->slots[slot]);
        break;
      }
      case OP_SET_LOCAL: {
        uint8_t slot = READ_BYTE();
        frame->slots[slot] = peek(0);
        break;
      }
      case OP_GET_GLOBAL: {
        ObjString* name = READ_STRING();
        Value value;
        if (!tableGet(&vm.globals, name, &value)) {
          runtimeError("Undefined variable '%s'.", name->chars);
          return INTERPRET_RUNTIME_ERROR;
        }
        push(value);
        break;
      }
      case OP_DEFINE_GLOBAL: {
        ObjString* name = READ_STRING();
        tableSet(&vm.globals, name, peek(0));
        pop();
        break;
      }
      case OP_SET_GLOBAL: {
        ObjString* name = READ_STRING();
        if (tableSet(&vm.globals, name, peek(0))) {
          // Assigning to a name that wasn't defined first is an error; undo it.
          tableDelete(&vm.globals, name);
          runtimeError("Undefined variable '%s'.", name->chars);
          return INTERPRET_RUNTIME_ERROR;
        }
        break;
      }
      case OP_GET_UPVALUE: {
        uint8_t slot = READ_BYTE();
        push(*frame->closure->upvalues[slot]->location);
        break;
      }
      case OP_SET_UPVALUE: {
        uint8_t slot = READ_BYTE();
        *frame->closure->upvalues[slot]->location = peek(0);
        break;
      }
      case OP_EQUAL: {
        Value b = pop();
        Value a = pop();
        push(BOOL_VAL(valuesEqual(a, b)));
        break;
      }
      case OP_GREATER:       BINARY_OP(BOOL_VAL, >); break;
      case OP_GREATER_EQUAL: BINARY_OP(BOOL_VAL, >=); break;
      case OP_LESS:          BINARY_OP(BOOL_VAL, <); break;
      case OP_LESS_EQUAL:    BINARY_OP(BOOL_VAL, <=); break;
      case OP_ADD: {
        if (IS_STRING(peek(0)) && IS_STRING(peek(1))) {
          if (!concatenate()) return INTERPRET_RUNTIME_ERROR;
        } else if (IS_NUMBER(peek(0)) && IS_NUMBER(peek(1))) {
          double b = AS_NUMBER(pop());
          double a = AS_NUMBER(pop());
          push(NUMBER_VAL(a + b));
        } else {
          runtimeError("Operands must be two numbers or two strings.");
          return INTERPRET_RUNTIME_ERROR;
        }
        break;
      }
      case OP_SUBTRACT: BINARY_OP(NUMBER_VAL, -); break;
      case OP_MULTIPLY: BINARY_OP(NUMBER_VAL, *); break;
      case OP_DIVIDE:   BINARY_OP(NUMBER_VAL, /); break;
      case OP_MODULO: {
        if (!IS_NUMBER(peek(0)) || !IS_NUMBER(peek(1))) {
          runtimeError("Operands must be numbers.");
          return INTERPRET_RUNTIME_ERROR;
        }
        double b = AS_NUMBER(pop());
        double a = AS_NUMBER(pop());
        push(NUMBER_VAL(fmod(a, b)));
        break;
      }
      case OP_NOT:
        push(BOOL_VAL(isFalsey(pop())));
        break;
      case OP_NEGATE:
        if (!IS_NUMBER(peek(0))) {
          runtimeError("Operand must be a number.");
          return INTERPRET_RUNTIME_ERROR;
        }
        push(NUMBER_VAL(-AS_NUMBER(pop())));
        break;
      case OP_PRINT: {
        printValue(pop());
        printf("\n");
        break;
      }
      case OP_JUMP: {
        uint16_t offset = READ_SHORT();
        frame->ip += offset;
        break;
      }
      case OP_JUMP_IF_FALSE: {
        uint16_t offset = READ_SHORT();
        if (isFalsey(peek(0))) frame->ip += offset;
        break;
      }
      case OP_LOOP: {
        uint16_t offset = READ_SHORT();
        frame->ip -= offset;
        break;
      }
      case OP_CALL: {
        int argCount = READ_BYTE();
        if (!callValue(peek(argCount), argCount)) {
          return INTERPRET_RUNTIME_ERROR;
        }
        // A new frame is now on top; refresh the cached pointer.
        frame = &vm.frames[vm.frameCount - 1];
        break;
      }
      case OP_CLOSURE: {
        ObjFunction* function = AS_FUNCTION(READ_CONSTANT());
        ObjClosure* closure = newClosure(function);
        push(OBJ_VAL(closure));
        for (int i = 0; i < closure->upvalueCount; i++) {
          uint8_t isLocal = READ_BYTE();
          uint8_t index = READ_BYTE();
          if (isLocal) {
            closure->upvalues[i] = captureUpvalue(frame->slots + index);
          } else {
            closure->upvalues[i] = frame->closure->upvalues[index];
          }
        }
        break;
      }
      case OP_CLOSE_UPVALUE:
        closeUpvalues(vm.stackTop - 1);
        pop();
        break;
      case OP_RETURN: {
        Value result = pop();
        closeUpvalues(frame->slots);
        vm.frameCount--;
        if (vm.frameCount == 0) {
          pop();  // The top-level <script> function.
          return INTERPRET_OK;
        }

        vm.stackTop = frame->slots;
        push(result);
        frame = &vm.frames[vm.frameCount - 1];
        break;
      }
      case OP_BUILD_ARRAY: {
        int count = READ_BYTE();
        ObjArray* array = newArray();
        push(OBJ_VAL(array));  // Temp root across the appends below.
        for (int i = 0; i < count; i++) {
          // Elements sit just beneath the array we pushed.
          writeValueArray(&array->elements, vm.stackTop[-1 - count + i]);
        }
        pop();                 // Pop the array temp...
        vm.stackTop -= count;  // ...and the raw elements.
        push(OBJ_VAL(array));
        break;
      }
      case OP_INDEX_GET: {
        // Peek (don't pop) the operands so the container stays rooted on the
        // value stack across the allocation in the string branch — otherwise a
        // GC triggered by copyString could free a temporary container string
        // out from under us (use-after-free).
        Value indexVal = peek(0);
        Value container = peek(1);
        if (!IS_NUMBER(indexVal)) {
          runtimeError("Index must be a number.");
          return INTERPRET_RUNTIME_ERROR;
        }
        int index = (int)AS_NUMBER(indexVal);
        if (IS_ARRAY(container)) {
          ObjArray* array = AS_ARRAY(container);
          if (index < 0 || index >= array->elements.count) {
            runtimeError("Array index %d out of bounds (length %d).", index,
                         array->elements.count);
            return INTERPRET_RUNTIME_ERROR;
          }
          Value result = array->elements.values[index];
          pop();  // index
          pop();  // container
          push(result);
        } else if (IS_STRING(container)) {
          ObjString* str = AS_STRING(container);
          if (index < 0 || index >= str->length) {
            runtimeError("String index %d out of bounds (length %d).", index,
                         str->length);
            return INTERPRET_RUNTIME_ERROR;
          }
          // container is still on the stack, so this allocation is GC-safe.
          ObjString* ch = copyString(&str->chars[index], 1);
          pop();  // index
          pop();  // container
          push(OBJ_VAL(ch));
        } else {
          runtimeError("Only arrays and strings can be indexed.");
          return INTERPRET_RUNTIME_ERROR;
        }
        break;
      }
      case OP_INDEX_SET: {
        Value value = pop();
        Value indexVal = pop();
        Value container = pop();
        if (!IS_ARRAY(container)) {
          runtimeError("Only arrays support index assignment.");
          return INTERPRET_RUNTIME_ERROR;
        }
        if (!IS_NUMBER(indexVal)) {
          runtimeError("Index must be a number.");
          return INTERPRET_RUNTIME_ERROR;
        }
        ObjArray* array = AS_ARRAY(container);
        int index = (int)AS_NUMBER(indexVal);
        if (index < 0 || index >= array->elements.count) {
          runtimeError("Array index %d out of bounds (length %d).", index,
                       array->elements.count);
          return INTERPRET_RUNTIME_ERROR;
        }
        array->elements.values[index] = value;
        push(value);  // Assignment evaluates to the assigned value.
        break;
      }
    }
  }

#undef READ_BYTE
#undef READ_SHORT
#undef READ_CONSTANT
#undef READ_STRING
#undef BINARY_OP
}

// ── Public API ──────────────────────────────────────────────────────────────

void initVM(void) {
  resetStack();
  vm.objects = NULL;
  vm.bytesAllocated = 0;
  vm.nextGC = 1024 * 1024;

  vm.grayCount = 0;
  vm.grayCapacity = 0;
  vm.grayStack = NULL;

  initTable(&vm.globals);
  initTable(&vm.strings);

  defineNative("clock", clockNative, 0);
  defineNative("len", lenNative, 1);
  defineNative("push", pushNative, 2);
  defineNative("pop", popNative, 1);
  defineNative("sqrt", sqrtNative, 1);
  defineNative("floor", floorNative, 1);
  defineNative("abs", absNative, 1);
  defineNative("str", strNative, 1);
  defineNative("num", numNative, 1);
  defineNative("type", typeNative, 1);
  defineNative("chr", chrNative, 1);
  defineNative("ord", ordNative, 1);
  defineNative("write", writeNative, 1);
}

void freeVM(void) {
  freeTable(&vm.globals);
  freeTable(&vm.strings);
  freeObjects();
}

void push(Value value) {
  // Guard against value-stack overflow. Deeply nested expressions across many
  // recursive frames can outgrow the stack even though the frame count is
  // bounded, so we check here rather than only at call boundaries. On overflow
  // we report and unwind to the interpreter loop via longjmp instead of writing
  // past the end of vm.stack.
  if (vm.stackTop - vm.stack >= STACK_MAX) {
    runtimeError("Stack overflow.");
    longjmp(vm.onError, 1);
  }
  *vm.stackTop = value;
  vm.stackTop++;
}

Value pop(void) {
  vm.stackTop--;
  return *vm.stackTop;
}

InterpretResult interpret(const char* source) {
  ObjFunction* function = compile(source);
  if (function == NULL) return INTERPRET_COMPILE_ERROR;

  // Wrap the script in a closure and invoke it as the bottom call frame.
  push(OBJ_VAL(function));
  ObjClosure* closure = newClosure(function);
  pop();
  push(OBJ_VAL(closure));
  call(closure, 0);

  return run();
}
