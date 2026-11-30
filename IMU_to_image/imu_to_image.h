#include <math.h>
#include <stdint.h>

#define IMG_W 50
#define IMG_H 50

#define WORLD_W 5000
#define WORLD_H 5000

#define LEAK 0.05
#define BRIGHTEN 20
#define MAX_BRIGHTNESS 255

static float field[IMG_W*IMG_H] = {0};
static char  image[IMG_W*IMG_H] = {0};

inline void update_field(char * field, int x, int y) {

    // Dim current image
    for (int i = 0; i < IMG_W * IMG_H; i++) {
        field[i] = LEAK * field[i];
    }

    // Brighten current 
    int idx = y * IMG_W + x;
    field[idx] = fmin(field[idx] + BRIGHTEN, MAX_BRIGHTNESS);

}
