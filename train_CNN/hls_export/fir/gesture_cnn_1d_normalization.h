#ifndef GESTURE_CNN_1D_NORMALIZATION_H_FIR
#define GESTURE_CNN_1D_NORMALIZATION_H_FIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[6] = {
    -40.3831482f, -517.0672f, -7595.45166f, 134.85405f, 62.8476944f, -165.134048f
};

static const float cnn_normalization_std[6] = {
    2303.3042f, 1792.29272f, 3074.70142f, 4549.58643f, 2598.01294f, 5746.09521f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_FIR
