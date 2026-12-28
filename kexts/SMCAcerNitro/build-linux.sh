#!/bin/bash
# Cross-builds SMCAcerNitro.kext on Linux with clang and cctools-port ld64 (toolchain/prefix).
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
# Dependencies (override with env): acidanthera MacKernelSDK, Lilu and VirtualSMC sources, cctools-port ld64.
A=..; SDK=${SDK:-$A/../airdrop/src/MacKernelSDK}; LILU=${LILU:-$A/src/Lilu/Lilu}; VSMC=${VSMC:-$A/src/VirtualSMC}
LD=${LD:-$A/toolchain/prefix/bin/x86_64-apple-darwin-ld}
NAME=SMCAcerNitro; VER=1.0.0; ID=local.acernitro.SMCAcerNitro
OUT=build; rm -rf "$OUT"; mkdir -p "$OUT/obj" "$OUT/$NAME.kext/Contents/MacOS"
CXXFLAGS=(-target x86_64-apple-macos10.15 -std=c++14 -O2 -g0
  -fapple-kext -mkernel -nostdinc -nostdinc++ -fno-builtin -fno-common -fno-exceptions -fno-rtti
  -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-stack-protector -fno-strict-aliasing -mno-red-zone
  -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT
  -DPRODUCT_NAME=$NAME -DMODULE_VERSION=$VER -DLILU_CUSTOM_IOKIT_INIT=1 -DLILU_CUSTOM_KMOD_INIT=1
  -isystem "$SDK/Headers" -I "$LILU" -I "$VSMC" -Wno-unknown-warning-option -Wno-ossharedptr-misuse -Wno-vla)
for src in SMCAcerNitro.cpp kern_start.cpp "$LILU/Library/plugin_start.cpp"; do
  clang++ "${CXXFLAGS[@]}" -c "$src" -o "$OUT/obj/$(basename "${src%.cpp}").o"
done
cat > "$OUT/obj/kmod_info.c" <<C
#include <mach/mach_types.h>
extern kern_return_t _start(kmod_info_t *, void *);
extern kern_return_t _stop(kmod_info_t *, void *);
extern kern_return_t ${NAME}_kern_start(kmod_info_t *, void *);
extern kern_return_t ${NAME}_kern_stop(kmod_info_t *, void *);
__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL($ID, "$VER", _start, _stop)
__private_extern__ kmod_start_func_t *_realmain = ${NAME}_kern_start;
__private_extern__ kmod_stop_func_t *_antimain = ${NAME}_kern_stop;
__private_extern__ int _kext_apple_cc = __APPLE_CC__;
/* ponytail: upstream LLVM lowers C++ static destructors on Mach-O through __cxa_atexit, which the kernel lacks
 * (Apple clang puts them in __mod_term_func). An OpenCore-injected kext is never unloaded, so the destructors are
 * simply not registered. Upgrade path: build with Apple clang/Xcode. */
__private_extern__ int __cxa_atexit(void (*f)(void *), void *p, void *d) { (void)f; (void)p; (void)d; return 0; }
C
clang -target x86_64-apple-macos10.15 -mkernel -nostdinc -fno-builtin -fno-common -fno-asynchronous-unwind-tables -DKERNEL -DKERNEL_PRIVATE \
  -D__APPLE_CC__=6000 -isystem "$SDK/Headers" -c "$OUT/obj/kmod_info.c" -o "$OUT/obj/kmod_info.o"
"$LD" -arch x86_64 -kext -static -macosx_version_min 10.15 -o "$OUT/$NAME.kext/Contents/MacOS/$NAME" \
  "$OUT"/obj/*.o "$SDK/Library/x86_64/libkmod.a"
cp Info.plist "$OUT/$NAME.kext/Contents/Info.plist"
echo "ok: $OUT/$NAME.kext"
