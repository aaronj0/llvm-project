// REQUIRES: host-supports-cuda
// Launch kernels that an earlier input defined or instantiated.
// RUN: cat %s | clang-repl --cuda | FileCheck %s

extern "C" int printf(const char *, ...);

template <class T> __global__ void tmpl(T *p) { *p = 1; }
inline void launch_tmpl(int *p) { tmpl<int><<<1, 1>>>(p); }
static __global__ void stat(int *p) { *p = 2; }
struct M { static __global__ void member(int *p) { *p = 3; } };

int *d = nullptr; int h = 0;
cudaMalloc((void **)&d, sizeof(int));
cudaMemcpy(d, &h, sizeof(int), cudaMemcpyHostToDevice);

launch_tmpl(d);
printf("launch: %d\n", (int)cudaGetLastError());
// CHECK: launch: 0
cudaMemcpy(&h, d, sizeof(int), cudaMemcpyDeviceToHost);
printf("value: %d\n", h);
// CHECK-NEXT: value: 1

stat<<<1, 1>>>(d);
printf("launch: %d\n", (int)cudaGetLastError());
// CHECK: launch: 0
cudaMemcpy(&h, d, sizeof(int), cudaMemcpyDeviceToHost);
printf("value: %d\n", h);
// CHECK-NEXT: value: 2

M::member<<<1, 1>>>(d);
printf("launch: %d\n", (int)cudaGetLastError());
// CHECK: launch: 0
cudaMemcpy(&h, d, sizeof(int), cudaMemcpyDeviceToHost);
printf("value: %d\n", h);
// CHECK-NEXT: value: 3

%quit
