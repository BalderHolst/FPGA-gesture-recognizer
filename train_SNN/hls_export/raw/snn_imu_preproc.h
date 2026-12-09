#ifndef SNN_IMU_PREPROC_H_RAW
#define SNN_IMU_PREPROC_H_RAW
static const float SNN_NORM_MEAN[3] = {-35.9099159f, -556.601379f, 68.7817535f};

static const float SNN_NORM_STD[3] = {2544.24146f, 1947.00647f, 2972.02466f};

static const float SNN_DELTA_THRESHOLD = 0.3f;
static const float SNN_FILTER_B[1] = {1.0f};

static const float SNN_FILTER_A[1] = {1.0f};

static const char* const snn_channel_names[3] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const snn_gesture_names[5] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // SNN_IMU_PREPROC_H_RAW
