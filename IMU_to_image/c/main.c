#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "imu_to_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#define LINE_SIZE 1024

static Field acc_field;
static Field gyro_field;

static void usage(const char *program) {
    fprintf(stderr,
            "Usage:\n"
            "  %s --csv FILE [--acc-out FILE] [--gyro-out FILE]\n"
            "  %s --stdin [--acc-out FILE] [--gyro-out FILE]\n\n"
            "CSV format: acc_x,acc_y,gyro_x,gyro_y\n"
            "The first line may be a header. dt is defined by INT_DT in the C code.\n",
            program, program);
}

static void ensure_output_directory(const char *path) {
    char directory[LINE_SIZE];
    const char *slash = strrchr(path, '/');

    if (slash == NULL) {
        return;
    }

    size_t length = (size_t)(slash - path);
    if (length == 0 || length >= sizeof(directory)) {
        return;
    }

    memcpy(directory, path, length);
    directory[length] = '\0';
    mkdir(directory, 0755);
}

static int process_stream(FILE *input, Field *acc_field, Field *gyro_field) {
    char line[LINE_SIZE];

    reset_imu_integrators();
    clear_field(acc_field);
    clear_field(gyro_field);

    while (fgets(line, sizeof(line), input) != NULL) {
        float acc_x, acc_y, gyro_x, gyro_y;

        char *comma = strchr(line, ',');
        if (comma == NULL) {
            continue;
        }

        if (strstr(line, "acc_x") != NULL ||
            strstr(line, "accel") != NULL) {
            continue;
        }

        int values = sscanf(line, "%f,%f,%f,%f",
                            &acc_x, &acc_y, &gyro_x, &gyro_y);

        if (values != 4) {
            fprintf(stderr, "Skipping invalid CSV line: %s", line);
            continue;
        }

        float dt = INT_DT;

        update_field_from_imu(acc_field, gyro_field,
                              acc_x, acc_y, gyro_x, gyro_y, dt);
    }

    return 0;
}

static int write_png(const char *path, const Field *field) {
    unsigned char image[IMG_W * IMG_H];

    ensure_output_directory(path);
    field_to_image(field, image);

    if (!stbi_write_png(path, IMG_W, IMG_H, 1, image, IMG_W)) {
        fprintf(stderr, "Could not write %s\n", path);
        return 1;
    }

    return 0;
}

static int run_server(void) {
    char line[LINE_SIZE];

    clear_field(&acc_field);
    clear_field(&gyro_field);
    reset_imu_integrators();
    setvbuf(stdout, NULL, _IONBF, 0);

    while (fgets(line, sizeof(line), stdin) != NULL) {
        char command[32];
        float acc_x, acc_y, gyro_x, gyro_y, dt;

        if (sscanf(line, "%31s", command) != 1) {
            continue;
        }

        if (strcmp(command, "EXIT") == 0) {
            printf("EXIT OK\n");
            return 0;
        }

        if (strcmp(command, "RESET") == 0) {
            clear_field(&acc_field);
            clear_field(&gyro_field);
            reset_imu_integrators();
            printf("RESET OK\n");
            continue;
        }

        if (strcmp(command, "SAMPLE") == 0) {
            int values = sscanf(line, "SAMPLE %f %f %f %f",
                                &acc_x, &acc_y, &gyro_x, &gyro_y);
            if (values != 4) {
                printf("SAMPLE ERROR invalid format\n");
                continue;
            }

            dt = INT_DT;

            update_field_from_imu(&acc_field, &gyro_field,
                                  acc_x, acc_y, gyro_x, gyro_y, dt);
            printf("SAMPLE OK\n");
            continue;
        }

        if (strcmp(command, "PNG") == 0) {
            char acc_output[256];
            char gyro_output[256];
            if (sscanf(line, "PNG %255s %255s", acc_output, gyro_output) != 2) {
                printf("PNG ERROR invalid format\n");
                continue;
            }

            ensure_output_directory(acc_output);
            ensure_output_directory(gyro_output);

            if (write_png(acc_output, &acc_field) != 0 ||
                write_png(gyro_output, &gyro_field) != 0) {
                printf("PNG ERROR write failed\n");
                continue;
            }

            printf("PNG OK %s %s\n", acc_output, gyro_output);
            continue;
        }

        printf("ERROR unknown command: %s\n", command);
    }

    return 0;
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--server") == 0) {
            return run_server();
        }
    }

    FILE *input = NULL;
    int close_input = 0;
    const char *acc_output = "generated/images/accelerometer.png";
    const char *gyro_output = "generated/images/gyro.png";
    const char *csv_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--stdin") == 0 || strcmp(argv[i], "-i") == 0) {
            input = stdin;
        } else if (strcmp(argv[i], "--csv") == 0 ||
                   strcmp(argv[i], "-f") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "Missing CSV filename\n");
                usage(argv[0]);
                return 1;
            }
            csv_path = argv[i];
        } else if (strcmp(argv[i], "--acc-out") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "Missing accelerometer output filename\n");
                return 1;
            }
            acc_output = argv[i];
        } else if (strcmp(argv[i], "--gyro-out") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "Missing gyroscope output filename\n");
                return 1;
            }
            gyro_output = argv[i];
        } else if (strcmp(argv[i], "--help") == 0 ||
                   strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            usage(argv[0]);
            return 1;
        }
    }

    if (csv_path != NULL) {
        input = fopen(csv_path, "r");
        if (input == NULL) {
            fprintf(stderr, "Could not open CSV file: %s\n", csv_path);
            return 1;
        }
        close_input = 1;
    } else if (input == NULL) {
        input = stdin;
    }

    int process_status = process_stream(
        input, &acc_field, &gyro_field
    );

    if (close_input) {
        fclose(input);
    }

    if (process_status != 0) {
        return 1;
    }

    ensure_output_directory(acc_output);
    ensure_output_directory(gyro_output);

    int status = write_png(acc_output, &acc_field) != 0 ||
                 write_png(gyro_output, &gyro_field) != 0;
    if (status == 0) {
        printf("Wrote %s and %s\n", acc_output, gyro_output);
    }

    return status;
}
