#ifndef CNN_VITIS_H
#define CNN_VITIS_H

#include <ap_fixed.h>

#include "gesture_cnn_1d_network.h"

using cnn_data_t = ap_fixed<16, 8, AP_RND, AP_SAT>;
using cnn_acc_t = ap_fixed<20, 12, AP_RND, AP_WRAP>;

// Input is row-major, normalized, fixed-point data in the exported channel order.
// Returns the argmax class index and writes fixed-point class logits.
int hls_network(
    const cnn_data_t input[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS],
    cnn_data_t logits[CNN_CLASS_COUNT]
);

#endif
