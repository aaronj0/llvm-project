// REQUIRES: x86_64-linux
// UNSUPPORTED: msan
//
// Every input with exceptions refers to the DW.ref.__gxx_personality_v0 of the
// first one through a 32-bit PC-relative fixup. Check that a later input links
// when new mappings are placed more than 2 GiB away from the first one.
//
// RUN: cat %s | clang-repl | FileCheck %s
// RUN: cat %s | clang-repl -slab-allocate=16Mb | FileCheck %s

#include <sys/mman.h>
extern "C" int printf(const char *, ...);

int f1() { try { throw 1; } catch (int e) { return e; } }
printf("f1: %d\n", f1());
// CHECK: f1: 1

// Reserve 3 GiB, then fill the holes above it.
void *reserve(size_t n) { return mmap(nullptr, n, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); }
void *gap = reserve(3ULL << 30);
for (void *p = gap; p != MAP_FAILED && p >= gap; p = reserve(4096));

int f2() { try { throw 2; } catch (int e) { return e; } }
printf("f2: %d\n", f2());
// CHECK: f2: 2

%quit
