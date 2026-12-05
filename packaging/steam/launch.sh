#!/bin/sh
arch=$(uname -m)

if [ "$arch" = x86_64 ] && [ -e /lib/ld-linux-aarch64.so.1 ]; then
    arch=aarch64
fi

cd "$(dirname "$0")" || exit 1
exec "./$arch/metrics_overlay" "$@"
