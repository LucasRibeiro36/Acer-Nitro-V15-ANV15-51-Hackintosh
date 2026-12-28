#!/bin/bash
# 2 min of load on every core, logging every 5 s: package temp, Acer EC temps, fans, package power, clock, PL1.
# Root only to read RAPL energy_uj. Changes nothing. Run: sudo bash carga-log.sh
set -u
[ "$(id -u)" = 0 ] || { echo "rode com sudo"; exit 1; }
command -v stress-ng >/dev/null || { echo "falta stress-ng: sudo pacman -S --needed stress-ng"; exit 1; }
OUT=$(dirname "$(realpath "$0")")/carga-$(date +%Y%m%d-%H%M%S).csv
hw() { for h in /sys/class/hwmon/hwmon*; do [ "$(cat $h/name)" = "$1" ] && echo $h && return; done; }
CT=$(hw coretemp); AC=$(dirname /sys/devices/platform/acer-wmi/hwmon/hwmon*/name)
E=/sys/class/powercap/intel-rapl:0/energy_uj
IDLE=15; LOAD=120; COOL=45
echo "t_s,fase,pkg_C,acer_t1_C,acer_t3_C,fan1_rpm,fan2_rpm,pkg_W,mhz_med,profile,pl1_msr_W,pl1_mmio_W" > "$OUT"
e0=$(cat $E); t0=$(date +%s.%N); start=$(date +%s)
( sleep $IDLE; stress-ng --cpu "$(nproc)" --cpu-method matrixprod --timeout ${LOAD}s --quiet ) &
for ((i=0; i<=(IDLE+LOAD+COOL)/5; i++)); do
  sleep 5
  e1=$(cat $E); t1=$(date +%s.%N)
  w=$(awk -v a=$e0 -v b=$e1 -v x=$t0 -v y=$t1 'BEGIN{d=b-a; if(d<0)d+=2^32*1000; printf "%.1f", d/1e6/(y-x)}')
  e0=$e1; t0=$t1; el=$(( $(date +%s) - start ))
  f=idle; [ $el -gt $IDLE ] && f=carga; [ $el -gt $((IDLE+LOAD)) ] && f=resfria
  mhz=$(awk '{s+=$1;n++} END{printf "%d", s/n/1000}' /sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq)
  row="$el,$f,$(( $(cat $CT/temp1_input)/1000 )),$(( $(cat $AC/temp1_input)/1000 )),$(( $(cat $AC/temp3_input)/1000 )),$(cat $AC/fan1_input),$(cat $AC/fan2_input),$w,$mhz,$(cat /sys/firmware/acpi/platform_profile),$(( $(cat /sys/class/powercap/intel-rapl:0/constraint_0_power_limit_uw)/1000000 )),$(( $(cat /sys/class/powercap/intel-rapl-mmio:0/constraint_0_power_limit_uw)/1000000 ))"
  echo "$row" | tee -a "$OUT"
done
wait
chown "${SUDO_USER:-root}": "$OUT"
echo "salvo em $OUT"
