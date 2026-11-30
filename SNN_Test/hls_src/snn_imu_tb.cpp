// C simulation testbench: runs all test windows through snn_imu() and compares
// with the Python integer model (export_fpga.py). No file paths needed.
#include <stdio.h>
#include "snn_imu.h"
#include "snn_imu_testdata.h"

int main() {
    int correct = 0, pred_mismatch = 0, score_mismatch = 0;
    int cm[SNN_OUT][SNN_OUT] = {{0}};

    for (int n = 0; n < N_TEST; n++) {
        long long scores[SNN_OUT];
        int pred;
        snn_imu(TEST_SPIKES[n], scores, &pred);

        if (pred == TEST_LABELS[n]) correct++;
        cm[TEST_LABELS[n]][pred]++;
        if (pred != EXPECTED_PRED[n]) pred_mismatch++;
        for (int c = 0; c < SNN_OUT; c++)
            if (scores[c] != EXPECTED_SCORE[n][c]) { score_mismatch++; break; }
    }

    printf("\n===== SNN IMU C-simulation =====\n");
    printf("Test windows        : %d\n", N_TEST);
    printf("Accuracy            : %.2f %% (%d/%d)\n", 100.0 * correct / N_TEST, correct, N_TEST);
    printf("Pred. vs Python int : %d mismatches\n", pred_mismatch);
    printf("Score vs Python int : %d windows differ\n", score_mismatch);
    printf("\nConfusion matrix (rows = true, cols = predicted)\n%10s", "");
    for (int c = 0; c < SNN_OUT; c++) printf("%9.8s", SNN_CLASSES[c]);
    printf("\n");
    for (int r = 0; r < SNN_OUT; r++) {
        printf("%10.9s", SNN_CLASSES[r]);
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
