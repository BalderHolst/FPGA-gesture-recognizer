#ifndef GESTURE_CNN_1D_NORMALIZATION_H_RAW
#define GESTURE_CNN_1D_NORMALIZATION_H_RAW
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -109.276962f, -408.069153f, 40.1017761f
};

static const float cnn_normalization_std[3] = {
    2520.53491f, 1842.03503f, 2963.67993f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_RAW
