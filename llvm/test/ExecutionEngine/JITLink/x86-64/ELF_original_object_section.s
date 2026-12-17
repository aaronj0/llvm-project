# REQUIRES: asserts
# RUN: llvm-mc -triple=x86_64-unknown-linux -filetype=obj -o %t.o %s
# RUN: llvm-jitlink -num-threads=0 -debug-only=jitlink -noexec %t.o 2>&1 \
# RUN:              | FileCheck %s
#
# Check that the LinkGraph has a section for the original object, and that
# pruning removes its block if no pass uses it.
#
# CHECK-LABEL: Link graph pre-pruning:
# CHECK:       section .jitlink.original_object_content:
# CHECK-EMPTY:
# CHECK-NEXT:    block 0x0 size =
# CHECK-LABEL: Link graph post-pruning:
# CHECK:       section .jitlink.original_object_content:
# CHECK-EMPTY:
# CHECK-NOT:     block
# CHECK:       section

	.text
	.globl	main
	.p2align	4
	.type	main,@function
main:
	xorl	%eax, %eax
	retq
	.size	main, .-main
