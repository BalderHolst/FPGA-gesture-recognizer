#!/usr/bin/env bash

set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

if ! command -v xxd >/dev/null 2>&1; then
    echo "error: xxd is required to generate the bitstream headers" >&2
    exit 1
fi

convert() {
    local input_name="$1"
    local output_name="$2"
    local symbol="$3"
    local input_path="$script_dir/$input_name"
    local output_path="$script_dir/$output_name"
    local guard="${symbol^^}_H"
    local temporary

    if [[ ! -f "$input_path" ]]; then
        echo "error: missing partial bitstream: $input_path" >&2
        exit 1
    fi

    temporary="$(mktemp "$output_path.tmp.XXXXXX")"
    trap 'rm -f "$temporary"' EXIT

    {
        printf '#ifndef %s\n#define %s\n\n' "$guard" "$guard"
        xxd -i -n "$symbol" "$input_path" |
            sed \
                -e "s/^unsigned char ${symbol}\\[\\]/static const unsigned char ${symbol}[] __attribute__((aligned(64)))/" \
                -e "s/^unsigned int ${symbol}_len/static const unsigned int ${symbol}_len/"
        printf '\n#endif /* %s */\n' "$guard"
    } >"$temporary"

    mv "$temporary" "$output_path"
    trap - EXIT
    printf 'generated %s from %s\n' "$output_name" "$input_name"
}

convert "main_i_CNN_RAW_0_CNN_RAW_inst_0_partial.bin" "cnn_raw.h" "cnn_raw_bit"
convert "main_i_CNN_RAW_0_CNN_FIR_inst_0_partial.bin" "cnn_fir.h" "cnn_fir_bit"
convert "main_i_CNN_RAW_0_CNN_IIR_inst_0_partial.bin" "cnn_iir.h" "cnn_iir_bit"
convert "main_i_CNN_RAW_0_SNN_RAW_inst_0_partial.bin" "snn_raw.h" "snn_raw_bit"
convert "main_i_CNN_RAW_0_SNN_FIR_inst_0_partial.bin" "snn_fir.h" "snn_fir_bit"
convert "main_i_CNN_RAW_0_SNN_IIR_inst_0_partial.bin" "snn_iir.h" "snn_iir_bit"
convert "main_i_MANY_IIR_0_MANY_NONE_inst_0_partial.bin" "many_none.h" "many_none_bit"
convert "main_i_MANY_IIR_0_MANY_FIR_inst_0_partial.bin" "many_fir.h" "many_fir_bit"
convert "main_i_MANY_IIR_0_MANY_IIR_inst_1_partial.bin" "many_iir.h" "many_iir_bit"
