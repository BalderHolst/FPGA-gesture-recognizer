#ifndef SNN_IMU_PREPROC_H_IIR
#define SNN_IMU_PREPROC_H_IIR
static const float SNN_NORM_MEAN[6] = {-40.1444206f, -515.907288f, -7921.33789f, 137.830597f, 64.799118f, -167.87262f};

static const float SNN_NORM_STD[6] = {2331.27197f, 1816.45581f, 2689.97754f, 4573.49414f, 2655.59644f, 5770.50293f};

static const float SNN_DELTA_THRESHOLD = 0.3f;
static const float SNN_FILTER_B[3] = {0.0431067313f, 0.0862134627f, 0.0431067313f};

static const float SNN_FILTER_A[3] = {1.0f, -1.33290695f, 0.50533388f};

static const char* const snn_channel_names[6] = {"ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"};
static const char* const snn_gesture_names[5] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // SNN_IMU_PREPROC_H_IIR
