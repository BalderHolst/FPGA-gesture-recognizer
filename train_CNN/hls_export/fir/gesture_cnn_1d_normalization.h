#ifndef GESTURE_CNN_1D_NORMALIZATION_H_FIR
#define GESTURE_CNN_1D_NORMALIZATION_H_FIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -104.359039f, -407.655487f, 38.4699783f
};

static const float cnn_normalization_std[3] = {
    2436.44751f, 1816.03345f, 2748.23901f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_FIR
