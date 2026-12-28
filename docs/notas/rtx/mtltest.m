// mtltest: lists every MTLDevice and runs one compute kernel on each (y = x*2+1 over 16M floats), checking the result.
// Build: clang -fobjc-arc -O2 -o mtltest mtltest.m -framework Metal -framework Foundation
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
static NSString *src = @"#include <metal_stdlib>\nusing namespace metal;\n"
  "kernel void k(device const float *a [[buffer(0)]], device float *b [[buffer(1)]], uint i [[thread_position_in_grid]]) { b[i] = a[i] * 2.0f + 1.0f; }";
int main(int argc, char **argv) {
  @autoreleasepool {
    printf("pid %d\n", getpid());
    id<MTLDevice> def = MTLCreateSystemDefaultDevice();
    printf("default: %s\n", def ? def.name.UTF8String : "(nil)");
    NSArray<id<MTLDevice>> *all = MTLCopyAllDevices();
    printf("devices: %lu\n", (unsigned long)all.count);
    const NSUInteger n = 16u << 20;
    int reps = argc > 1 ? atoi(argv[1]) : 20;
    for (id<MTLDevice> d in all) {
      printf("\n== %s  registryID=0x%llx lowPower=%d removable=%d headless=%d unified=%d maxBuf=%llu MB\n", d.name.UTF8String,
             d.registryID, d.lowPower, d.removable, d.headless, d.hasUnifiedMemory, (unsigned long long)(d.maxBufferLength >> 20));
      NSError *e = nil;
      id<MTLLibrary> lib = [d newLibraryWithSource:src options:nil error:&e];
      if (!lib) { printf("  library FAILED: %s\n", e.localizedDescription.UTF8String); continue; }
      id<MTLComputePipelineState> ps = [d newComputePipelineStateWithFunction:[lib newFunctionWithName:@"k"] error:&e];
      if (!ps) { printf("  pipeline FAILED: %s\n", e.localizedDescription.UTF8String); continue; }
      id<MTLBuffer> a = [d newBufferWithLength:n * 4 options:MTLResourceStorageModeShared];
      id<MTLBuffer> b = [d newBufferWithLength:n * 4 options:MTLResourceStorageModeShared];
      if (!a || !b) { printf("  buffer FAILED\n"); continue; }
      float *pa = a.contents; for (NSUInteger i = 0; i < n; i++) pa[i] = (float)(i & 1023);
      memset(b.contents, 0, n * 4);
      id<MTLCommandQueue> q = [d newCommandQueue];
      double t0 = CFAbsoluteTimeGetCurrent(); id<MTLCommandBuffer> last = nil;
      for (int r = 0; r < reps; r++) {
        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLComputeCommandEncoder> ce = [cb computeCommandEncoder];
        [ce setComputePipelineState:ps]; [ce setBuffer:a offset:0 atIndex:0]; [ce setBuffer:b offset:0 atIndex:1];
        [ce dispatchThreads:MTLSizeMake(n, 1, 1) threadsPerThreadgroup:MTLSizeMake(MIN(256, ps.maxTotalThreadsPerThreadgroup), 1, 1)];
        [ce endEncoding]; [cb commit]; last = cb;
      }
      [last waitUntilCompleted];
      double dt = CFAbsoluteTimeGetCurrent() - t0;
      float *pb = b.contents; NSUInteger bad = 0;
      for (NSUInteger i = 0; i < n; i++) if (pb[i] != (float)(i & 1023) * 2.0f + 1.0f) bad++;
      double gpuMs = (last.GPUEndTime - last.GPUStartTime) * 1e3;
      printf("  status=%ld err=%s  %d dispatches in %.1f ms (last GPU %.2f ms)  wrong=%lu/%lu -> %s\n", (long)last.status,
             last.error ? last.error.localizedDescription.UTF8String : "none", reps, dt * 1e3, gpuMs,
             (unsigned long)bad, (unsigned long)n, bad == 0 && last.status == MTLCommandBufferStatusCompleted ? "OK" : "FAIL");
    }
  }
  return 0;
}
