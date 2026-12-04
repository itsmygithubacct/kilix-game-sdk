#ifndef KILIX_TOP_DOWN_MOTION_H
#define KILIX_TOP_DOWN_MOTION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Caller-owned, allocation-free visual motion for a fixed-step simulation.
 * Retargeting starts at the current position; teleporting resets both samples.
 * Render with the game clock's alpha, or 1 for the latest simulation sample.
 * Invalid coordinates are ignored. A zero-duration move is a teleport. */
typedef struct ki_td_motion {
    float previous_x, previous_y;
    float x, y;
    float start_x, start_y;
    float target_x, target_y;
    uint32_t elapsed, duration;
} ki_td_motion;

/* Approach a digital eight-way target velocity by at most max_delta units
 * per step. Axes are interpreted by sign. A zero input brakes to rest. */
void ki_td_steer(float *vx, float *vy, int axis_x, int axis_y,
                 float speed, float max_delta);

void ki_td_motion_reset(ki_td_motion *motion, float x, float y);
void ki_td_motion_target(ki_td_motion *motion, float x, float y,
                         uint32_t ticks);
void ki_td_motion_step(ki_td_motion *motion);
void ki_td_motion_sample(const ki_td_motion *motion, double alpha,
                         float *x, float *y);

#ifdef __cplusplus
}
#endif
#endif
