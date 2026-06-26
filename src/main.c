#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chunk.h"
#include "common.h"
#include "compiler.h"
#include "debug.h"
#include "object.h"
#include "vm.h"

#define CINDER_VERSION "1.0.0"

// Read-eval-print loop. Each line is compiled and run on its own; globals
// persist across lines so the session accumulates state.
static void repl(void) {
  printf("Cinder %s  —  a bytecode-compiled language\n", CINDER_VERSION);
  printf("Type expressions or statements. Ctrl-D to exit.\n\n");

  char line[1024];
  for (;;) {
    printf("> ");

    if (!fgets(line, sizeof(line), stdin)) {
      printf("\n");
      break;
    }

    interpret(line);
  }
}

static char* readFile(const char* path) {
  FILE* file = fopen(path, "rb");
  if (file == NULL) {
    fprintf(stderr, "Cinder: could not open file \"%s\".\n", path);
    exit(74);
  }

  fseek(file, 0L, SEEK_END);
  size_t fileSize = ftell(file);
  rewind(file);

  char* buffer = (char*)malloc(fileSize + 1);
  if (buffer == NULL) {
    fprintf(stderr, "Cinder: not enough memory to read \"%s\".\n", path);
    exit(74);
  }

  size_t bytesRead = fread(buffer, sizeof(char), fileSize, file);
  if (bytesRead < fileSize) {
    fprintf(stderr, "Cinder: could not read file \"%s\".\n", path);
    exit(74);
  }

  buffer[bytesRead] = '\0';
  fclose(file);
  return buffer;
}

static void runFile(const char* path) {
  char* source = readFile(path);
  InterpretResult result = interpret(source);
  free(source);

  // Exit codes follow the UNIX sysexits convention.
  if (result == INTERPRET_COMPILE_ERROR) exit(65);
  if (result == INTERPRET_RUNTIME_ERROR) exit(70);
}

// Compile a file and print its disassembled bytecode without executing it.
static void dumpFile(const char* path) {
  char* source = readFile(path);
  ObjFunction* function = compile(source);
  free(source);

  if (function == NULL) exit(65);
  disassembleChunk(&function->chunk,
                   function->name ? function->name->chars : "<script>");
}

static void usage(void) {
  printf("Cinder %s\n\n", CINDER_VERSION);
  printf("Usage:\n");
  printf("  cinder              Start the REPL\n");
  printf("  cinder <file.cin>   Run a script\n");
  printf("  cinder --dump <f>   Compile a script and print its bytecode\n");
  printf("  cinder --version    Print the version\n");
  printf("  cinder --help       Show this message\n");
}

int main(int argc, const char* argv[]) {
  initVM();

  if (argc == 1) {
    repl();
  } else if (argc == 2 &&
             (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
    usage();
  } else if (argc == 2 && strcmp(argv[1], "--version") == 0) {
    printf("Cinder %s\n", CINDER_VERSION);
  } else if (argc == 2) {
    runFile(argv[1]);
  } else if (argc == 3 && strcmp(argv[1], "--dump") == 0) {
    dumpFile(argv[2]);
  } else {
    usage();
    freeVM();
    return 64;
  }

  freeVM();
  return 0;
}
