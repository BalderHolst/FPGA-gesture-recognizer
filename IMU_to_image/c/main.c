#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef IMU_TO_IMAGE_RAYLIB
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "raylib.h"
#endif

#include "imu_to_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "thirdparty/stb_image_write.h"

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

static int handle_server_command(char *line) {
    char command[32];
    float acc_x, acc_y, gyro_x, gyro_y, dt;

    if (sscanf(line, "%31s", command) != 1) {
        return 0;
    }

    if (strcmp(command, "EXIT") == 0) {
        printf("EXIT OK\n");
        return 1;
    }

    if (strcmp(command, "RESET") == 0) {
        clear_field(&acc_field);
        clear_field(&gyro_field);
        reset_imu_integrators();
        printf("RESET OK\n");
        return 0;
    }

    if (strcmp(command, "SAMPLE") == 0) {
        int values = sscanf(line, "SAMPLE %f %f %f %f",
                            &acc_x, &acc_y, &gyro_x, &gyro_y);
        if (values != 4) {
            printf("SAMPLE ERROR invalid format\n");
            return 0;
        }

        dt = INT_DT;
        update_field_from_imu(&acc_field, &gyro_field,
                              acc_x, acc_y, gyro_x, gyro_y, dt);
        printf("SAMPLE OK\n");
        return 0;
    }

    if (strcmp(command, "PNG") == 0) {
        char acc_output[256];
        char gyro_output[256];
        if (sscanf(line, "PNG %255s %255s", acc_output, gyro_output) != 2) {
            printf("PNG ERROR invalid format\n");
            return 0;
        }

        ensure_output_directory(acc_output);
        ensure_output_directory(gyro_output);

        if (write_png(acc_output, &acc_field) != 0 ||
            write_png(gyro_output, &gyro_field) != 0) {
            printf("PNG ERROR write failed\n");
            return 0;
        }

        printf("PNG OK %s %s\n", acc_output, gyro_output);
        return 0;
    }

    printf("ERROR unknown command: %s\n", command);
    return 0;
}

static void reset_server_fields(void) {
    clear_field(&acc_field);
    clear_field(&gyro_field);
    reset_imu_integrators();
    setvbuf(stdout, NULL, _IONBF, 0);
}

static int run_server(void) {
    char line[LINE_SIZE];

    reset_server_fields();
    while (fgets(line, sizeof(line), stdin) != NULL) {
        if (handle_server_command(line)) {
            return 0;
        }
    }

    return 0;
}

#ifdef IMU_TO_IMAGE_RAYLIB
static void raylib_log_to_stderr(int log_level, const char *text, va_list args) {
    (void)log_level;
    vfprintf(stderr, text, args);
}

static Texture2D create_field_texture(void) {
    Image image = GenImageColor(IMG_W, IMG_H, BLACK);
    if (image.data == NULL) {
        return (Texture2D){ 0 };
    }

    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);
    if (texture.id != 0) {
        SetTextureFilter(texture, TEXTURE_FILTER_POINT);
    }
    return texture;
}

static void draw_field(const Field *field, Texture2D texture, Color *pixels,
                       float x, float y, float cell_size, const char *title,
                       Color color) {
    float width = IMG_W * cell_size;
    float height = IMG_H * cell_size;

    DrawText(title, (int)x, (int)y - 28, 20, RAYWHITE);
    for (int row = 0; row < IMG_H; row++) {
        for (int column = 0; column < IMG_W; column++) {
            float value = fminf(fmaxf(field->data[row * IMG_W + column],
                                      0.0f),
                                MAX_BRIGHTNESS);
            unsigned char intensity = (unsigned char)(value + 0.5f);
            Color cell_color = {
                (unsigned char)((unsigned int)color.r * intensity / 255),
                (unsigned char)((unsigned int)color.g * intensity / 255),
                (unsigned char)((unsigned int)color.b * intensity / 255),
                255
            };
            pixels[row * IMG_W + column] = cell_color;
        }
    }

    UpdateTexture(texture, pixels);
    DrawTexturePro(texture,
                   (Rectangle){ 0, 0, (float)IMG_W, (float)IMG_H },
                   (Rectangle){ x, y, width, height },
                   (Vector2){ 0, 0 }, 0.0f, WHITE);

    if (cell_size >= 3.0f) {
        Color grid_color = { 24, 28, 36, 180 };
        for (int column = 0; column <= IMG_W; column++) {
            float grid_x = x + column * cell_size;
            DrawLineV((Vector2){ grid_x, y },
                      (Vector2){ grid_x, y + height }, grid_color);
        }
        for (int row = 0; row <= IMG_H; row++) {
            float grid_y = y + row * cell_size;
            DrawLineV((Vector2){ x, grid_y },
                      (Vector2){ x + width, grid_y }, grid_color);
        }
    }
}

static int run_live_server(void) {
    char line[LINE_SIZE];
    size_t line_length = 0;
    int discard_line = 0;
    int input_closed = 0;
    int should_exit = 0;
    int stdin_flags;

    reset_server_fields();
    stdin_flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    if (stdin_flags == -1 ||
        fcntl(STDIN_FILENO, F_SETFL, stdin_flags | O_NONBLOCK) == -1) {
        perror("Could not configure live server input");
        return 1;
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    SetTraceLogCallback(raylib_log_to_stderr);
    InitWindow(800, 440, "IMU Field");
    if (!IsWindowReady()) {
        fprintf(stderr, "Could not initialize Raylib window\n");
        return 1;
    }
    SetWindowMinSize(480, 320);
    SetTargetFPS(60);

    Color *pixels = malloc((size_t)IMG_W * IMG_H * sizeof(*pixels));
    Texture2D acc_texture = create_field_texture();
    Texture2D gyro_texture = create_field_texture();
    if (pixels == NULL || acc_texture.id == 0 || gyro_texture.id == 0) {
        fprintf(stderr, "Could not allocate Raylib field textures\n");
        free(pixels);
        if (acc_texture.id != 0) {
            UnloadTexture(acc_texture);
        }
        if (gyro_texture.id != 0) {
            UnloadTexture(gyro_texture);
        }
        CloseWindow();
        return 1;
    }

    while (!should_exit && !input_closed && !WindowShouldClose()) {
        char input[LINE_SIZE];
        ssize_t bytes_read;

        do {
            bytes_read = read(STDIN_FILENO, input, sizeof(input));
            if (bytes_read > 0) {
                for (ssize_t i = 0; i < bytes_read; i++) {
                    if (input[i] == '\n') {
                        if (discard_line) {
                            printf("ERROR command too long\n");
                        } else {
                            line[line_length] = '\0';
                            should_exit = handle_server_command(line);
                        }
                        line_length = 0;
                        discard_line = 0;
                        if (should_exit) {
                            break;
                        }
                    } else if (!discard_line) {
                        if (line_length + 1 < sizeof(line)) {
                            line[line_length++] = input[i];
                        } else {
                            discard_line = 1;
                        }
                    }
                }
            } else if (bytes_read == 0) {
                input_closed = 1;
            } else if (errno != EAGAIN && errno != EWOULDBLOCK &&
                       errno != EINTR) {
                perror("Could not read live server input");
                should_exit = 1;
            }
        } while (bytes_read > 0 && !should_exit);

        if (should_exit || input_closed || WindowShouldClose()) {
            break;
        }

        BeginDrawing();
        ClearBackground((Color){ 24, 28, 36, 255 });
        const float margin = 24.0f;
        const float panel_gap = 24.0f;
        const float grid_top = 56.0f;
        const float grid_bottom = 24.0f;
        float available_width =
            (GetScreenWidth() - 2.0f * margin - panel_gap) / 2.0f;
        float available_height =
            GetScreenHeight() - grid_top - grid_bottom;
        float cell_size = fminf(
            12.0f,
            fminf(available_width / IMG_W, available_height / IMG_H)
        );
        float grid_width = IMG_W * cell_size;
        float grid_height = IMG_H * cell_size;
        float first_x = (GetScreenWidth() - 2.0f * grid_width - panel_gap) / 2.0f;
        float grid_y = grid_top + (available_height - grid_height) / 2.0f;

        draw_field(&acc_field, acc_texture, pixels, first_x, grid_y, cell_size,
                   "Accelerometer field", (Color){ 80, 190, 255, 255 });
        draw_field(&gyro_field, gyro_texture, pixels,
                   first_x + grid_width + panel_gap, grid_y, cell_size,
                   "Gyroscope field", (Color){ 255, 145, 90, 255 });
        EndDrawing();
    }

    free(pixels);
    UnloadTexture(acc_texture);
    UnloadTexture(gyro_texture);
    CloseWindow();
    return 0;
}
#endif

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--server") == 0) {
            return run_server();
        }
        if (strcmp(argv[i], "--live-server") == 0) {
#ifdef IMU_TO_IMAGE_RAYLIB
            return run_live_server();
#else
            fprintf(stderr, "This executable was built without Raylib support\n");
            return 1;
#endif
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
