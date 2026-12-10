#ifndef GESTURE_CNN_1D_NORMALIZATION_H_IIR
#define GESTURE_CNN_1D_NORMALIZATION_H_IIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -49.1716537f, -734.349243f, 64.8826141f
};

static const float cnn_normalization_std[3] = {
    2794.10205f, 2096.56958f, 3209.15601f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_IIR
