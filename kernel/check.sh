#!/bin/sh
set -eu
config=${1:?path to generated kernel .config}
for flag in NAMESPACES USER_NS UTS_NS IPC_NS PID_NS NET_NS SECURITY SECURITY_LANDLOCK SECCOMP SECCOMP_FILTER SND_SOC_APPLE_S5L_AUDIO DRM_APPLE_SGX PREEMPT HZ_250 ZRAM ZRAM_DEF_COMP_LZ4; do
    grep -qx "CONFIG_$flag=y" "$config" || { echo "Missing CONFIG_$flag" >&2; exit 1; }
done
grep '^CONFIG_LSM=' "$config" | cut -d'"' -f2 | tr ',' '\n' | grep -qx landlock
echo 'P105 kernel configuration checks passed'
