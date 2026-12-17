# RUN: llvm-mc -triple=x86_64-unknown-linux -filetype=obj -o %t.o %s
# RUN: not llvm-jitlink -noexec %t.o 2>&1 | FileCheck %s
#
# Check that an object is rejected if it has a section with the name that
# JITLink uses for the original object.
#
# CHECK: llvm-jitlink error: In {{.*}}, section name .jitlink.original_object_content is reserved

	.text
	.globl	main
	.p2align	4
	.type	main,@function
main:
	xorl	%eax, %eax
	retq
	.size	main, .-main

	.section	.jitlink.original_object_content,"",@progbits
	.byte	0
