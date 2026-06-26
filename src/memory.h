#ifndef cinder_memory_h
#define cinder_memory_h

#include "common.h"
#include "object.h"

#define ALLOCATE(type, count) \
  (type*)reallocate(NULL, 0, sizeof(type) * (count))

#define FREE(type, pointer) reallocate(pointer, sizeof(type), 0)

// Grow geometrically, starting at 8, to keep amortized appends O(1).
#define GROW_CAPACITY(capacity) ((capacity) < 8 ? 8 : (capacity) * 2)

#define GROW_ARRAY(type, pointer, oldCount, newCount)        \
  (type*)reallocate(pointer, sizeof(type) * (oldCount),      \
                    sizeof(type) * (newCount))

#define FREE_ARRAY(type, pointer, oldCount) \
  reallocate(pointer, sizeof(type) * (oldCount), 0)

// The single allocation chokepoint. Every heap byte the VM uses flows through
// here so the collector can track total usage and schedule collections.
void* reallocate(void* pointer, size_t oldSize, size_t newSize);

void markObject(Obj* object);
void markValue(Value value);
void collectGarbage(void);
void freeObjects(void);

#endif
