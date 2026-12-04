#ifndef GESTURE_CNN_1D_NORMALIZATION_H_FIR
#define GESTURE_CNN_1D_NORMALIZATION_H_FIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -32.2720528f, -550.514526f, 66.8781433f
};

static const float cnn_normalization_std[3] = {
    2467.20728f, 1932.57812f, 2783.16943f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_FIR
