# REQUIRES: asserts
# RUN: rm -rf %t && mkdir %t
# RUN: llvm-mc -triple=x86_64-unknown-linux -filetype=obj -g -o %t/debug.o %s
# RUN: llvm-jitlink -num-threads=0 -debug-only=jitlink -noexec \
# RUN:              -debugger-support %t/debug.o 2>&1 | FileCheck %s
# RUN: llvm-mc -triple=x86_64-unknown-linux -filetype=obj -o %t/nodebug.o %s
# RUN: llvm-jitlink -num-threads=0 -debug-only=jitlink -noexec \
# RUN:              -debugger-support %t/nodebug.o 2>&1 \
# RUN:              | FileCheck --check-prefix=NODEBUG %s
#
# Check that the debug object is allocated together with the LinkGraph, and that
# there is none without debug info.
#
# CHECK-LABEL: Link graph before post-allocation passes:
# CHECK:       section __jitlink_elf_debug_object:
# CHECK-EMPTY:
# CHECK-NEXT:    block 0x{{0*[1-9a-f][0-9a-f]*}} size =
#
# NODEBUG:     Link graph before post-allocation passes:
# NODEBUG-NOT: section __jitlink_elf_debug_object:

	.text
	.globl	main
	.p2align	4
	.type	main,@function
main:
	xorl	%eax, %eax
	retq
	.size	main, .-main
