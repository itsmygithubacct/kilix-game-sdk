#include "kilix_game_wayland.h"
#include <assert.h>

static void check(const kilix_game_outputs *outputs, int expected_width, int expected_height)
{
    int width = 1600, height = 1000;
    kilix_game_initial_size(outputs, 480, 320, &width, &height);
    assert(width == expected_width && height == expected_height);
}

int main(void)
{
    kilix_game_outputs outputs = {0};
    kilix_game_output *o = &outputs.screens[0];
    check(&outputs, 939, 586);
    kilix_game_output_mode(o, NULL, WL_OUTPUT_MODE_CURRENT, 1920, 1200, 60000);
    kilix_game_output_mode(o, NULL, WL_OUTPUT_MODE_PREFERRED, 300, 180, 60000);
    check(&outputs, 1600, 1000);
    kilix_game_output_scale(o, NULL, 2);
    check(&outputs, 840, 525);
    o->transform = WL_OUTPUT_TRANSFORM_FLIPPED_90;
    check(&outputs, 550, 343);
    outputs.screens[1].width = 640;
    outputs.screens[1].height = 400;
    check(&outputs, 550, 343);
    outputs.screens[1].height = 330;
    check(&outputs, 480, 320);
    outputs.bound_width = 1280;
    outputs.bound_height = 800;
    check(&outputs, 1280, 800);
    return 0;
}
