// REQUIRES: host-supports-jit
// RUN: cat %s | clang-repl 2>&1 | FileCheck %s

// A link error in one input must not fail the inputs after it. The failed
// module's initializer used to stay registered with the JIT, and running the
// next input's initializers tripped over it. The module's other symbols stayed
// in the error state, and a later input that used one of them failed as well.

extern "C" int printf(const char *, ...);

inline int helper() { return 1; }
extern "C" int undefined_function();
int result = helper() + undefined_function();
// CHECK: Symbols not found: [ {{_?}}undefined_function ]
// CHECK: error: Failed to materialize symbols
// CHECK-NOT: error:

int x = 42;
printf("x = %d\n", x);
// CHECK: x = 42

int y = helper();
printf("y = %d\n", y);
// CHECK-NEXT: y = 1

%quit
