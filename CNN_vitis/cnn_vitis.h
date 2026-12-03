#ifndef CNN_VITIS_H
#define CNN_VITIS_H

#include "gesture_cnn_1d_network.h"

// input is row-major, already normalized, in the exported channel order.
// Returns the argmax class index and writes the unnormalized class logits.
int cnn_vitis(
    const float input[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS],
    float logits[CNN_CLASS_COUNT]
);

#endif
