// C simulation testbench: runs all test windows through the SNN and compares
// prediction and scores with the Python integer model (train_SNNs.ipynb).
#include <stdio.h>
#include "snn_imu.h"
#include "snn_imu_preproc.h"    // snn_gesture_names
#include "snn_imu_testdata.h"   // SNN_TEST_SPIKES (uint8_t), labels, expected results

int main() {
    int correct = 0, pred_mismatch = 0, score_mismatch = 0;
    int cm[SNN_OUT][SNN_OUT] = {{0}};
    static uint16_t window[SNN_T];   // the IP reads 16-bit spike words

    for (int n = 0; n < SNN_N_TEST; n++) {
        for (int t = 0; t < SNN_T; t++) window[t] = SNN_TEST_SPIKES[n][t];   // uint8 -> uint16

        long long scores[SNN_OUT];
        int pred;
        SNN_TOP(window, scores, &pred);

        if (pred == SNN_TEST_LABELS[n]) correct++;
        cm[SNN_TEST_LABELS[n]][pred]++;
        if (pred != SNN_EXPECTED_PRED[n]) pred_mismatch++;
        for (int c = 0; c < SNN_OUT; c++)
            if (scores[c] != SNN_EXPECTED_SCORE[n][c]) { score_mismatch++; break; }
    }

    printf("\n===== SNN IMU C-simulation =====\n");
    printf("Test windows        : %d (T = %d, inputs = %d)\n", SNN_N_TEST, SNN_T, SNN_IN);
    printf("Accuracy            : %.2f %% (%d/%d)\n", 100.0 * correct / SNN_N_TEST, correct, SNN_N_TEST);
    printf("Pred. vs Python int : %d mismatches\n", pred_mismatch);
    printf("Score vs Python int : %d windows differ\n", score_mismatch);

    printf("\nConfusion matrix (rows = true, cols = predicted)\n%10s", "");
    for (int c = 0; c < SNN_OUT; c++) printf("%9.8s", snn_gesture_names[c]);
    printf("\n");
    for (int r = 0; r < SNN_OUT; r++) {
        printf("%10.9s", snn_gesture_names[r]);
        for (int c = 0; c < SNN_OUT; c++) printf("%9d", cm[r][c]);
        printf("\n");
    }

    if (pred_mismatch == 0 && score_mismatch == 0) {
        printf("\nPASS: HLS code is bit-exact with the Python integer model.\n");
        return 0;
    }
    printf("\nFAIL: HLS code differs from the Python integer model.\n");
    return 1;
}
