// REQUIRES: host-supports-cuda
// Call a device function of an earlier input, which calls another one.
// RUN: cat %s | clang-repl --cuda | FileCheck %s

extern "C" int printf(const char *, ...);

__device__ int twice(int x) { return 2 * x; }
__device__ int twice_plus_one(int x) { return twice(x) + 1; }
__global__ void call(int *p) { *p = twice_plus_one(*p); }

int *d = nullptr; int h = 21;
cudaMalloc((void **)&d, sizeof(int));
cudaMemcpy(d, &h, sizeof(int), cudaMemcpyHostToDevice);

call<<<1, 1>>>(d);
printf("launch: %d\n", (int)cudaGetLastError());
// CHECK: launch: 0
cudaMemcpy(&h, d, sizeof(int), cudaMemcpyDeviceToHost);
printf("value: %d\n", h);
// CHECK-NEXT: value: 43

%quit
