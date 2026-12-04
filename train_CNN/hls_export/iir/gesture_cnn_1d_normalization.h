#ifndef GESTURE_CNN_1D_NORMALIZATION_H_IIR
#define GESTURE_CNN_1D_NORMALIZATION_H_IIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -34.4003639f, -554.983459f, 67.9753799f
};

static const float cnn_normalization_std[3] = {
    2493.34229f, 1937.93567f, 2849.29272f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_IIR
