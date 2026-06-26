#include <math.h>
#include <stdio.h>
#include <string.h>

#include "memory.h"
#include "object.h"
#include "value.h"

void initValueArray(ValueArray* array) {
  array->values = NULL;
  array->capacity = 0;
  array->count = 0;
}

void writeValueArray(ValueArray* array, Value value) {
  if (array->capacity < array->count + 1) {
    int oldCapacity = array->capacity;
    array->capacity = GROW_CAPACITY(oldCapacity);
    array->values =
        GROW_ARRAY(Value, array->values, oldCapacity, array->capacity);
  }

  array->values[array->count] = value;
  array->count++;
}

void freeValueArray(ValueArray* array) {
  FREE_ARRAY(Value, array->values, array->capacity);
  initValueArray(array);
}

bool valuesEqual(Value a, Value b) {
  if (a.type != b.type) return false;
  switch (a.type) {
    case VAL_BOOL:
      return AS_BOOL(a) == AS_BOOL(b);
    case VAL_NIL:
      return true;
    case VAL_NUMBER:
      return AS_NUMBER(a) == AS_NUMBER(b);
    // Strings are interned, so identical strings share a pointer and object
    // identity is enough. Other objects compare by reference.
    case VAL_OBJ:
      return AS_OBJ(a) == AS_OBJ(b);
    default:
      return false;  // Unreachable.
  }
}

void printValue(Value value) {
  switch (value.type) {
    case VAL_BOOL:
      printf(AS_BOOL(value) ? "true" : "false");
      break;
    case VAL_NIL:
      printf("nil");
      break;
    case VAL_NUMBER: {
      double n = AS_NUMBER(value);
      // Print integers without a trailing ".0" for readable output. The
      // isfinite guard avoids the undefined behavior of casting NaN/inf to
      // long long; those fall through to "%g" (prints "nan"/"inf").
      if (isfinite(n) && n == (long long)n && n < 1e15 && n > -1e15) {
        printf("%lld", (long long)n);
      } else {
        printf("%g", n);
      }
      break;
    }
    case VAL_OBJ:
      printObject(value);
      break;
  }
}
