# REQUIRES: native && x86_64-linux

# RUN: llvm-mc -triple=x86_64-unknown-linux -filetype=obj -o %t.o %s
# RUN: not llvm-jitlink -slab-allocate=1000000Gb %t.o 2>&1 | FileCheck %s

# Check that the link error is reported if there is no debug object. The slab
# is too large, so first allocating the debug object fails and then the link.

# CHECK-COUNT-2: llvm-jitlink error: Cannot allocate memory

	.globl	main
main:
	retq
