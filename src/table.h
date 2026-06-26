#ifndef cinder_table_h
#define cinder_table_h

#include "common.h"
#include "value.h"

// An open-addressing hash table keyed by interned strings. Used for the global
// variable namespace and the string-interning pool.
typedef struct {
  ObjString* key;
  Value value;
} Entry;

typedef struct {
  int count;  // includes tombstones
  int capacity;
  Entry* entries;
} Table;

void initTable(Table* table);
void freeTable(Table* table);
bool tableGet(Table* table, ObjString* key, Value* value);
bool tableSet(Table* table, ObjString* key, Value value);
bool tableDelete(Table* table, ObjString* key);
void tableAddAll(Table* from, Table* to);
ObjString* tableFindString(Table* table, const char* chars, int length,
                           uint32_t hash);
void tableRemoveWhite(Table* table);
void markTable(Table* table);

#endif
