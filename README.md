# tiny-compiler

A compiler from a small C-like language to real x86-64 assembly. It reads a `.mc` source file,
emits assembly, assembles it with `cc`, and you get a native executable. No interpreter, no bytecode,
no VM: actual machine code that runs on the CPU.

1,093 lines of C across four stages: a lexer, a recursive-descent parser, an AST, and a code
generator. It compiles programs that recurse, loop, branch, call functions with up to six
arguments, and print integers.

```
$ cat add.mc
int add(int a, int b) {
    return a + b;
}
int main() {
    print(add(20, 22));
    return 0;
}

$ ./tinyc add.mc && ./add
42
```

## The language

Small on purpose, but a real language rather than an expression evaluator:

```
int gcd(int a, int b) {
    while (b != 0) {
        int t = b;
        b = a % b;
        a = t;
    }
    return a;
}

int main() {
    print(gcd(48, 18));
    return 0;
}
```

- `int` variables, declared anywhere in a block, optionally with an initial value
- functions with `int` parameters and an `int` return value
- `if` / `else`, `while`, `return`
- arithmetic `+ - * / %`, comparison `== != < <= > >=`, unary `-` and `!`
- calls, including calls inside arguments and inside arithmetic
- `print(expr)` writes one integer and a newline
- `main`'s return value becomes the process exit status

Everything is a 64-bit signed integer. Comments are `//` and `/* */`.

## How it works

```
source.mc --lexer--> tokens --parser--> AST --codegen--> source.s --cc--> executable
```

| file | lines | what it does |
| --- | --- | --- |
| `src/tinyc.h` | 120 | tokens, AST nodes, and the declarations the four stages share |
| `src/lexer.c` | 166 | turns text into tokens; handles comments, two-character operators, and reports the line of a bad character |
| `src/parser.c` | 304 | recursive descent, one function per precedence level, so the grammar is readable from the code |
| `src/codegen.c` | 403 | walks the AST and prints x86-64 assembly; owns the symbol table and stack alignment |
| `src/main.c` | 100 | driver: read the file, run the stages, invoke `cc` |
| `tests/run_tests.sh` | | compiles and runs every test, compares output with the `// expect:` lines in the test file; run with `sh`, so a clone without the executable bit still works |

**Lexer.** Straightforward scanner. Two-character operators (`==`, `!=`, `<=`, `>=`) are matched
before single characters, so `<=` never gets read as `<` followed by `=`.

**Parser.** The precedence ladder is one function per level, so reading top to bottom is reading the
grammar: `parse_equality` calls `parse_relational`, which calls `parse_additive`, and so on down to
`parse_primary`. Assignment and declaration are statements, not expressions, which removes a whole
class of questions (`x = y = 1` is a syntax error here).

**Codegen.** A stack machine: every expression leaves its value in `%rax`, and a binary operator
pushes the left side, computes the right side, pops the left back, and combines. Not the fastest
code possible, but small and easy to check by reading. Locals get one 8-byte slot each, found in a
single walk over the function before any assembly is written, so the frame size is known up front.
Function arguments go in the System V registers (`%rdi`, `%rsi`, `%rdx`, `%rcx`, `%r8`, `%r9`).

Here is the whole of `add` above, compiled:

```asm
add:
  pushq %rbp
  movq %rsp, %rbp
  subq $16, %rsp
  movq %rdi, -8(%rbp)      # a
  movq %rsi, -16(%rbp)     # b
  movq -8(%rbp), %rax
  pushq %rax               # left operand
  movq -16(%rbp), %rax
  movq %rax, %rcx          # right operand
  popq %rax                # left operand back
  addq %rcx, %rax
  leave
  ret
```

**Stack alignment.** The System V ABI wants `%rsp` to be a multiple of 16 at every `call`, and
glibc's `printf` really does crash when it is not. The code generator tracks how many bytes it has
pushed below the frame base and pads each call site to alignment. That is why a call sitting inside
a larger expression (`1 + add(2, 3)`) still works.

## Run it

```bash
make                # builds ./tinyc
make test           # compiles and runs every test

./tinyc prog.mc          # -> ./prog plus prog.s
./tinyc -o out prog.mc   # -> ./out
./tinyc -S prog.mc       # assembly on stdout, nothing assembled
```

Requires a C compiler (`cc`) for the final assemble-and-link step; that is all.

## Tests

Thirteen cases: six programs and seven programs that must be *rejected*.

```
$ make test
ok   arith
ok   control
ok   deep
ok   fib
ok   funcs
ok   loops
ok   errors/duplicate-function
ok   errors/syntax
ok   errors/too-many-args
ok   errors/too-many-params
ok   errors/undeclared
ok   errors/undefined-function
ok   errors/wrong-arity
13 passed, 0 failed
```

Each program test carries its own expectations at the top of the file, so a test is a program plus
the output it should produce:

```
// expect: 6765
// expect: 0
// expect: 3628800
// expect: 1
```

Error tests do the same with `// expect-error:`, and check that the compiler refuses the program
with that message rather than compiling something wrong:

```
$ ./tinyc tests/errors/wrong-arity.mc
tests/errors/wrong-arity.mc:5: error: function 'add' takes 2 arguments but 3 were given
```

## How fast is the code it makes

`bench/fib.mc` is recursive `fib(32)`, compiled by tinyc and by `gcc -O2` from the equivalent C:

| | runtime | assembly lines |
| --- | --- | --- |
| tinyc | 18 ms | 86 |
| gcc -O2 | 4 ms | 263 |

The 4.5x gap is the honest cost of no register allocation and no optimiser: every operand goes
through memory and every expression round-trips through the stack, where gcc keeps values in
registers and inlines the recursive call. Producing correct code was the goal here, not fast code.

Compile time is the other direction: tinyc takes about 16 ms on that file, gcc about 39 ms, though
tinyc's number includes `cc` doing the assembling and linking.

## Four bugs this caught in itself

All four were found by running it, and all are the kind that a passing smoke test hides.

**1. `strdup` without a declaration silently truncated a pointer.** Building with `-std=c11` hid
`strdup` behind a feature-test macro, so it was implicitly declared as returning `int`. On a 64-bit
machine that truncates the returned pointer, and the compiler would have corrupted or crashed on any
program with a local variable. The fix was one line (`#define _POSIX_C_SOURCE 200809L`) and a comment
saying why, because the warning is easy to scroll past.

**2. The duplicate-function check segfaulted on every program.** I sized the function table to the
final count and then filled it in as I went, checking each name against the whole table first. The
unwritten slots were still NULL, so the first `strcmp` read through a NULL pointer. The compiler
crashed on `int main() {}`. AddressSanitizer pointed straight at the line; the fix was to count only
the entries actually filled in.

**3. Wrong argument counts compiled, and a missing function only failed at link time.** `add(1, 2, 3)`
against `int add(int a, int b)` compiled happily and printed a plausible number, because the third
argument was pushed and then ignored. A call to a function that does not exist produced a linker
error (`undefined reference to 'nosuch'`) with no line number. Both are now compile errors with the
line of the call.

**4. The test runner worked here and not on a fresh clone.** `make test` ran
`./tests/run_tests.sh`, which needs the executable bit. Files created through GitHub's web editor
arrive as mode 100644, so cloning the published repository and running `make test` failed with
`Permission denied`, even though the same command passed on the machine that built it. The fix is to
stop depending on the mode bit: the Makefile now runs `sh tests/run_tests.sh`. Found by cloning the
published repo and running its tests in the clone, which is now part of how this gets checked.

## Limits

- No register allocation, so the generated code is several times slower than a real compiler's.
- No dead code: every function still ends with an unreachable `movl $0, %eax; leave; ret`.
- One type. No pointers, arrays, structs, strings or `char`.
- At most six parameters and six arguments, because arguments only go in registers; nothing is
  passed on the stack.
- No `&&`, `||`, `break`, `continue`, or `for`.
- One source file per program, and `main` must exist or the linker complains.
- Division by zero traps at run time with SIGFPE, exactly like C, rather than being checked.
- No optimiser at all, so `6 * 7` is two `movq` and an `imulq` in the output.

## What I learned

- The bug is almost never in the interesting part. Alignment and register allocation were the parts
  I worried about; the failures were a missing feature-test macro and an off-by-one in a table fill.
- Recursive descent is worth it for a language this size: the parser and the grammar stay the same
  shape, and adding `else if` chains needed no changes anywhere.
- A stack machine is a good first target because it is obviously correct, and it makes the cost of
  every construct visible in the assembly: you can see exactly where a real compiler would have used
  a register instead.
- Tracking stack depth by hand works, but it is the kind of state a bug hides in. If I extended
  this, the next step would be to make the emitter track it rather than trusting call sites to.

## AI assistance

Built with an AI coding agent (Instinct), directed and reviewed by Amrithesh Mt: the language
design, the four compiler stages, the test suite and this README were produced in that session, and
every output above is copied from real runs of this code. It is not a copy of an existing compiler.
The three bugs described above were real failures hit while building it and are left in rather than
tidied away.
