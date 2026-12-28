#!/bin/sh
# Builds OpenSSL for each processor and joins the results.
# Usage: openssl-macos.sh VERSION_OF_MACOS arm64|x86_64 OPTIONS...; run in OpenSSL's source folder.
set -eu
target=$1 architectures=$2
shift 2
for option in "$@"; do case $option in --prefix=*) prefix=${option#--prefix=} ;; esac; done
first=
for arch in $(echo "$architectures" | tr '|;' '  '); do
  mkdir -p "build-$arch"
  (cd "build-$arch"
   ../Configure "darwin64-$arch-cc" "$@" "-mmacosx-version-min=$target"
   make -s -j"$(sysctl -n hw.ncpu)" build_libs
   if [ -z "$first" ]; then make -s install_dev; fi)
  first=${first:-$arch}
done
for library in libssl.a libcrypto.a; do
  lipo -create build-*/$library -output "$prefix/lib/$library"
done
