#ifndef SNN_IMU_PREPROC_H_RAW
#define SNN_IMU_PREPROC_H_RAW
static const float SNN_NORM_MEAN[6] = {-40.2214355f, -515.237854f, -8016.14648f, 138.534241f, 65.5998535f, -168.732071f};

static const float SNN_NORM_STD[6] = {2379.58838f, 1827.4165f, 2666.51147f, 4602.64404f, 2775.35864f, 5778.02734f};

static const float SNN_DELTA_THRESHOLD = 0.3f;
static const float SNN_FILTER_B[1] = {1.0f};

static const float SNN_FILTER_A[1] = {1.0f};

static const char* const snn_channel_names[6] = {"ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"};
static const char* const snn_gesture_names[5] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // SNN_IMU_PREPROC_H_RAW
