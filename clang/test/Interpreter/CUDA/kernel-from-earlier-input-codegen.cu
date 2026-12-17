// REQUIRES: lld
// The input whose device module holds a kernel emits the host stub and
// registers the kernel, also if a later input is the first to launch it.
// RUN: rm -rf %t
// RUN: mkdir -p %t/lib
// RUN: %clang --target=%host-jit-triple -nostdlib -fPIC -shared -fuse-ld=lld \
// RUN:   %S/Inputs/cudart.c -o %t/lib/libcudart.so
// RUN: cat %s | clang-repl --cuda --cuda-path=%t -Xcc -nocudainc \
// RUN:   -Xcc -nocudalib -Xcc -include -Xcc %S/Inputs/cuda.h \
// RUN:   -Xcc -Xclang -Xcc -emit-llvm | FileCheck %s

template <class T> __global__ void tmpl(T *p) { *p = 1; }

inline void launch_tmpl(int *p) { tmpl<int><<<1, 1>>>(p); }
// CHECK: define {{.*}}ptx_kernel void @_Z4tmplIiEvPT_(
// CHECK: define {{.*}}void @_Z19__device_stub__tmplIiEvPT_(
// CHECK: call i32 @__cudaRegisterFunction(

static __global__ void stat(int *p) { *p = 2; }
// CHECK: define {{.*}}ptx_kernel void @_ZL4statPi(
// CHECK: define {{.*}}void @_ZL19__device_stub__statPi(
// CHECK: call i32 @__cudaRegisterFunction(

struct M { static __global__ void member(int *p) { *p = 3; } };
// CHECK: define {{.*}}ptx_kernel void @_ZN1M6memberEPi(
// CHECK: define {{.*}}void @_ZN1M21__device_stub__memberEPi(
// CHECK: call i32 @__cudaRegisterFunction(

int *d = nullptr;
launch_tmpl(d);
stat<<<1, 1>>>(d);
M::member<<<1, 1>>>(d);
// CHECK-NOT: call i32 @__cudaRegisterFunction(

%quit
