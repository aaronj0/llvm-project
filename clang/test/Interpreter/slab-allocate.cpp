// Check that an input that does not fit into the slab gets a new one.
//
// RUN: cat %s | clang-repl -slab-allocate=1Mb | FileCheck %s

extern "C" int printf(const char *, ...);

char buf[2 << 20];
buf[sizeof(buf) - 1] = 42;
printf("buf: %d\n", buf[sizeof(buf) - 1]);
// CHECK: buf: 42

%quit
