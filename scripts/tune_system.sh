#!/usr/bin/env bash
# ==============================================================================
#  EPSILON-NANOENGINE: Production Linux HFT Tuning Script (NSE BKC Colocation)
# ==============================================================================

set -euo pipefail

echo "================================================================================"
echo "  Applying Kernel & Hardware Low-Latency Tuning for HFT Execution Engine"
echo "================================================================================"

# Check if running as root
if [ "$EUID" -ne 0 ]; then
  echo "[-] Note: Running in non-root / macOS user mode. Displaying recommended Linux sysctl settings:"
fi

# 1. 2MB HugePages Configuration
echo "[+] 1. Configuring 2MB HugePages (Zero TLB Misses)..."
if [ -d "/sys/kernel/mm/hugepages/hugepages-2048kB" ]; then
    echo 2048 > /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages
    echo "    Allocated 2048 x 2MB HugePages (4 GB RAM reserved)"
fi

# 2. CPU Governor & Clock Frequency (Eliminate C-States & SpeedStep Jitter)
echo "[+] 2. Locking CPU Frequency to Performance Governor..."
if command -v cpupower &> /dev/null; then
    cpupower frequency-set -g performance
    cpupower idle-set -D 0
fi

# 3. Network Stack Sysctl Tuning
echo "[+] 3. Tuning Network Buffers & Socket Queues..."
cat << 'EOF' > /tmp/hft_sysctl.conf || true
# Max socket receive and send buffers
net.core.rmem_max = 67108864
net.core.wmem_max = 67108864
net.core.rmem_default = 33554432
net.core.wmem_default = 33554432
net.core.netdev_max_backlog = 250000

# Disable TCP slow start after idle
net.ipv4.tcp_slow_start_after_idle = 0
net.ipv4.tcp_low_latency = 1
net.ipv4.tcp_timestamps = 0
net.ipv4.tcp_sack = 0

# Disable kernel swappiness
vm.swappiness = 0
vm.zone_reclaim_mode = 0
EOF

if [ "$EUID" -eq 0 ] && [ -f "/sbin/sysctl" ]; then
    sysctl -p /tmp/hft_sysctl.conf
fi

echo "================================================================================"
echo "  Recommended Linux Bootloader GRUB Arguments (/etc/default/grub):"
echo '  GRUB_CMDLINE_LINUX_DEFAULT="isolcpus=2-7 nohz_full=2-7 rcu_nocbs=2-7 processor.max_cstate=0 intel_idle.max_cstate=0 idle=poll transparent_hugepage=never default_hugepagesz=2M"'
echo "================================================================================"
