# Cinder

Cinder is a small, dynamically typed programming language with a **bytecode compiler** and a **stack-based virtual machine**, written from scratch in C. No parser generators and no libraries, just a hand-written lexer, a single-pass Pratt compiler, a stack VM, and a **mark-and-sweep garbage collector**.

```
fn makeCounter() {
  let count = 0;
  fn increment() {
    count = count + 1;       // captured by closure, lives past makeCounter()
    return count;
  }
  return increment;
}

let next = makeCounter();
print next();  // 1
print next();  // 2
print next();  // 3
```

The implementation runs clean under **AddressSanitizer** with **GC stress mode** (a full collection before every allocation) across the entire test suite and every example program.

---

## Why this exists

It's a study in how a real language runtime works, end to end:

```
source text
   │  scanner.c      hand-written lexer → token stream
   ▼
tokens
   │  compiler.c     single-pass Pratt parser that emits bytecode directly
   ▼                 (resolves locals to stack slots and upvalues for closures)
bytecode chunk
   │  vm.c           stack-based virtual machine, a switch-dispatch loop
   ▼
result
       memory.c      mark-and-sweep GC underneath all of it
```

Everything is built from primitives: a tagged-union value type, an open-addressing hash table for globals and string interning, geometric-growth dynamic arrays, and an intrusive linked list of every heap object for the collector to walk.

---

## Features

- **Values**: numbers (IEEE-754 doubles), strings, booleans, `nil`, functions, closures, and arrays
- **Arithmetic & logic**: `+ - * / %`, comparisons, `and`/`or` with short-circuit evaluation
- **Variables**: `let` bindings with proper lexical block scoping and shadowing
- **Control flow**: `if`/`else`, `while`, C-style `for`
- **Functions**: first-class, recursive, with **closures** that correctly capture variables by reference (real open/closed upvalues, not copies)
- **Arrays**: literals `[1, 2, 3]`, indexing `a[i]`, index assignment `a[i] = x`, nesting
- **Strings**: concatenation, indexing, escape sequences (`\n`, `\t`, `\"`, ...)
- **Garbage collection**: precise mark-and-sweep with automatic, heap-growth-driven scheduling
- **A standard library** of native functions (below)
- **Tooling**: a REPL, a file runner, and a bytecode disassembler (`--dump`)

---

## Build & run

Requires a C11 compiler (`cc`/`clang`/`gcc`) and `make`. No other dependencies.

```bash
git clone https://github.com/arya51-ai/cinder.git
cd cinder
make                       # → build/cinder

./build/cinder                      # start the REPL
./build/cinder examples/mandelbrot.cin
./build/cinder --dump examples/fib.cin   # print compiled bytecode
```

| Command | Description |
|---|---|
| `make` | Optimized release build → `build/cinder` |
| `make debug` | AddressSanitizer + GC stress build → `build/cinder-debug` |
| `make test` | Build and run the full test suite |
| `make examples` | Run every program in `examples/` |
| `make clean` | Remove build artifacts |

---

## The language

```rust
// Variables and arithmetic
let x = 10;
let y = x * 2 + 5;          // 25

// Strings
let name = "Cinder";
print "Hello, " + name + "!";
print name[0];              // C
print len(name);            // 6

// Control flow
for (let i = 0; i < 5; i = i + 1) {
  if (i % 2 == 0) print str(i) + " is even";
  else print str(i) + " is odd";
}

// Functions and recursion
fn factorial(n) {
  if (n <= 1) return 1;
  return n * factorial(n - 1);
}
print factorial(10);        // 3628800

// Closures and higher-order functions
fn compose(f, g) {
  fn h(x) { return f(g(x)); }
  return h;
}

// Arrays
let xs = [5, 3, 8, 1];
push(xs, 9);
xs[0] = 50;
print xs;                   // [50, 3, 8, 1, 9]
```

### Built-in functions

| Function | Description |
|---|---|
| `clock()` | Seconds of CPU time, for benchmarking |
| `len(x)` | Length of a string or array |
| `push(arr, v)` | Append `v` to an array |
| `pop(arr)` | Remove and return the last element |
| `str(x)` | Convert any value to its string form |
| `num(s)` | Parse a string to a number (`nil` if invalid) |
| `type(x)` | Type name: `"number"`, `"string"`, `"bool"`, `"nil"`, `"array"`, `"function"` |
| `abs(n)`, `sqrt(n)`, `floor(n)` | Math |
| `chr(n)` / `ord(s)` | Code point ↔ character |
| `write(x)` | Print without a trailing newline |

---

## Examples

Everything in [`examples/`](examples/) is runnable:

| File | What it shows |
|---|---|
| [`mandelbrot.cin`](examples/mandelbrot.cin) | Renders the Mandelbrot set as ASCII art, floats, nested loops, short-circuit logic |
| [`brainfuck.cin`](examples/brainfuck.cin) | A complete **Brainfuck interpreter written in Cinder**, proof the language is Turing-complete |
| [`closures.cin`](examples/closures.cin) | Counters, adders, and function composition built from closures |
| [`sort.cin`](examples/sort.cin) | Recursive quicksort with in-place array partitioning |
| [`primes.cin`](examples/primes.cin) | Sieve of Eratosthenes |
| [`fib.cin`](examples/fib.cin) | Fibonacci, recursive and iterative |
| [`fizzbuzz.cin`](examples/fizzbuzz.cin) | The classic |

```
$ ./build/cinder examples/mandelbrot.cin
                                                            ..
                                                           ...:....
                                                          .....:-....
                                                        ...:.:-@%*...
                                                    .......:@@@@@@%:...
                                               ............+@@@@@@=............
                                            ....:+:-..-@*@@@@@@@@@@@@-@@=.....@..
   ...                                    ......:#@@%@@@@@@@@@@@@@@@@@@@@@%@@@*=.
```

---

## How the closures work

The trickiest part of any closure implementation is letting an inner function keep using a variable after the outer function returns. Cinder uses the classic **open/closed upvalue** model:

1. While the captured variable is still alive on the VM's value stack, its upvalue is *open*, it holds a pointer directly into the stack slot, so reads and writes from the closure and the original scope stay in sync.
2. When that stack slot is about to be discarded (the scope ends, or the function returns), the upvalue is *closed*: the value is copied into the upvalue's own storage and the pointer is redirected there.

Open upvalues are kept in a single list sorted by stack position, so multiple closures capturing the same variable share one upvalue and see each other's writes. See `captureUpvalue` and `closeUpvalues` in [`src/vm.c`](src/vm.c).

---

## The garbage collector

A precise tri-color mark-and-sweep collector lives in [`src/memory.c`](src/memory.c):

- Every allocation flows through one `reallocate()` chokepoint, which tracks total live bytes and triggers a collection when usage crosses a threshold that grows with the live set.
- **Mark**: roots (the value stack, every call frame's closure, open upvalues, globals, and any function still being compiled) are grayed, then traced transitively until nothing gray remains.
- **Sweep**: the intrusive object list is walked once; unmarked objects are freed and surviving marks are cleared for the next cycle.
- Interned strings are held as **weak references** and pruned before the sweep so the string pool never dangles.

Build with `make debug` to run everything under AddressSanitizer with `DEBUG_STRESS_GC`, which forces a full collection before *every* allocation, the harshest possible test for rooting bugs.

---

## Project layout

```
src/
├── common.h     Shared config and limits
├── value.{h,c}  Tagged-union Value type, equality, printing
├── chunk.{h,c}  Bytecode chunks: code, constants, line table
├── object.{h,c} Heap objects: strings, functions, closures, upvalues, arrays
├── table.{h,c}  Open-addressing hash table + string interning
├── memory.{h,c} Allocator and the mark-and-sweep garbage collector
├── scanner.{h,c} Hand-written lexer
├── compiler.{h,c} Single-pass Pratt parser → bytecode, scope/upvalue resolution
├── vm.{h,c}     The stack virtual machine and native function library
├── debug.{h,c}  Bytecode disassembler
└── main.c       REPL, file runner, CLI
examples/        Runnable Cinder programs
tests/           Behavioral tests (.cin + .expected) and error-case tests
```

The instruction set (35 opcodes) is documented inline in [`src/chunk.h`](src/chunk.h).

---

## Tests

```bash
make test
```

The suite runs each program in `tests/` and diffs its output against a checked-in expected result, plus a set of error cases that assert the right runtime error and exit code. It passes both in the normal build and under `make debug` (ASan + GC stress).

---

## License

MIT, see [LICENSE](LICENSE).
