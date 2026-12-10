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

missing=0
for n in "${names[@]}"; do
  src=$(ls -t "$runs"/impl_1/"$n" "$runs"/child_*_impl_1/"$n" 2>/dev/null | head -n1) || true
  if [[ -z "${src:-}" ]]; then
    echo "MISSING  $n"; missing=$((missing + 1)); continue
  fi
  cp -f "$src" "$out/$n"
  echo "ok       $n  <- $(basename "$(dirname "$src")")  ($(date -r "$src" '+%F %H:%M'))"
done
echo "missing: $missing"