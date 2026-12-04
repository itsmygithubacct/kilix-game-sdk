#include "kilix_top_down_motion.h"

#include <math.h>

void ki_td_motion_reset(ki_td_motion *motion, float x, float y)
{
    if (!motion || !isfinite(x) || !isfinite(y)) return;
    *motion = (ki_td_motion){x, y, x, y, x, y, x, y, 0u, 0u};
}

void ki_td_motion_target(ki_td_motion *motion, float x, float y,
                         uint32_t ticks)
{
    if (!motion || !isfinite(x) || !isfinite(y)) return;
    if (ticks == 0u) { ki_td_motion_reset(motion, x, y); return; }
    if (x == motion->target_x && y == motion->target_y) return;
    motion->start_x = motion->x;
    motion->start_y = motion->y;
    motion->target_x = x;
    motion->target_y = y;
    motion->elapsed = 0u;
    motion->duration = ticks;
}

void ki_td_motion_step(ki_td_motion *motion)
{
    double t;
    if (!motion) return;
    motion->previous_x = motion->x;
    motion->previous_y = motion->y;
    if (motion->elapsed >= motion->duration) return;
    motion->elapsed++;
    t = (double)motion->elapsed / (double)motion->duration;
    /* Convex sums avoid overflowing when finite endpoints have opposite signs. */
    motion->x = (float)((1.0 - t) * motion->start_x + t * motion->target_x);
    motion->y = (float)((1.0 - t) * motion->start_y + t * motion->target_y);
}

void ki_td_motion_sample(const ki_td_motion *motion, double alpha,
                         float *x, float *y)
{
    if (!motion || !x || !y) return;
    if (!isfinite(alpha) || alpha > 1.0) alpha = 1.0;
    if (alpha < 0.0) alpha = 0.0;
    *x = (float)((1.0 - alpha) * motion->previous_x + alpha * motion->x);
    *y = (float)((1.0 - alpha) * motion->previous_y + alpha * motion->y);
}

void ki_td_steer(float *vx, float *vy, int axis_x, int axis_y,
                 float speed, float max_delta)
{
    if (!vx || !vy || !isfinite(*vx) || !isfinite(*vy) ||
        !isfinite(speed) || !isfinite(max_delta) || speed < 0 || max_delta < 0)
        return;
    double component = axis_x && axis_y ? speed / sqrt(2.0) : speed;
    double tx = ((axis_x > 0) - (axis_x < 0)) * component;
    double ty = ((axis_y > 0) - (axis_y < 0)) * component;
    double dx = tx - *vx, dy = ty - *vy;
    double length = hypot(dx, dy);
    if (length <= max_delta) {
        *vx = (float)tx;
        *vy = (float)ty;
    } else {
        *vx = (float)(*vx + dx * max_delta / length);
        *vy = (float)(*vy + dy * max_delta / length);
    }
}
