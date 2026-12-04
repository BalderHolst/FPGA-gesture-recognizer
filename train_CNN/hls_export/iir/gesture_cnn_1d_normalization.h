#ifndef GESTURE_CNN_1D_NORMALIZATION_H_IIR
#define GESTURE_CNN_1D_NORMALIZATION_H_IIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -108.182945f, -408.495331f, 39.7127953f
};

static const float cnn_normalization_std[3] = {
    2465.96533f, 1827.96606f, 2823.16333f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_IIR
