#!/usr/bin/env bash
# Usage: ./collect_bins.sh [runs_dir] [out_dir]
runs="${1:-/vivado/assign3_vivado/assign3_vivado.runs}"
out="${2:-.}"

names=(
  main_i_CNN_RAW_0_CNN_RAW_inst_0_partial.bin
  main_i_CNN_RAW_0_CNN_FIR_inst_0_partial.bin
  main_i_CNN_RAW_0_CNN_IIR_inst_0_partial.bin
  main_i_CNN_RAW_0_SNN_RAW_inst_0_partial.bin
  main_i_CNN_RAW_0_SNN_FIR_inst_0_partial.bin
  main_i_CNN_RAW_0_SNN_IIR_inst_0_partial.bin
  main_i_MANY_IIR_0_MANY_NONE_inst_0_partial.bin
  main_i_MANY_IIR_0_MANY_FIR_inst_0_partial.bin
  main_i_MANY_IIR_0_MANY_IIR_inst_1_partial.bin
)

# The Zynq PCAP needs byte-swapped 32-bit words. Vivado's own .bin files are NOT
# swapped and are silently ignored by the device, so convert the .bit with bootgen.
bootgen="$(command -v bootgen || ls -d /tools/*/Vitis/bin/bootgen 2>/dev/null | tail -n1)"
if [[ -z "$bootgen" ]]; then
  echo "error: bootgen not found; source the Vitis settings64.sh first" >&2
  exit 1
fi
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

missing=0
for n in "${names[@]}"; do
  bit="${n%.bin}.bit"
  src=$(ls -t "$runs"/impl_1/"$bit" "$runs"/child_*_impl_1/"$bit" 2>/dev/null | head -n1) || true
  if [[ -z "${src:-}" ]]; then
    echo "MISSING  $n"; missing=$((missing + 1)); continue
  fi
  cp -f "$src" "$tmp/$bit"
  printf 'all:\n{\n    %s\n}\n' "$tmp/$bit" > "$tmp/image.bif"
  if ! "$bootgen" -image "$tmp/image.bif" -arch zynq -process_bitstream bin -w on > "$tmp/bootgen.log" 2>&1; then
    cat "$tmp/bootgen.log" >&2
    exit 1
  fi
  mv -f "$tmp/$bit.bin" "$out/$n"
  echo "ok       $n  <- $(basename "$(dirname "$src")")  ($(date -r "$src" '+%F %H:%M'))"
done
echo "missing: $missing"