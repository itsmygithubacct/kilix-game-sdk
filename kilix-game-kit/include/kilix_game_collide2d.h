#ifndef KILIX_GAME_COLLIDE2D_H
#define KILIX_GAME_COLLIDE2D_H

/*
 * Continuous 2D collision for fast round bodies (balls, pucks, bullets with
 * radius) against static or slowly moving geometry: capsules (segments with
 * an optional thickness), circles, and circular arcs.
 *
 * Every sweep moves the centre of a circle of radius `radius` from p0 by d
 * during one step and reports the earliest time of impact t in [0, 1], the
 * centre at contact, and the unit surface normal pointing from the surface
 * toward the moving circle. A sweep only reports surfaces the body is
 * approaching (d . normal < 0), so a body resting against or leaving a
 * surface is never re-hit. A body that already overlaps a surface it is
 * moving into reports t = 0 with `overlapping` set, so callers can resolve
 * penetration created by moving geometry.
 *
 * Because each test solves for the exact contact time instead of sampling
 * positions, a body cannot tunnel through thin walls however fast it moves.
 * All functions are pure, allocation-free, and deterministic for identical
 * inputs within one build. Non-finite inputs report no hit.
 */

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct kilix_vec2 {
    double x;
    double y;
} kilix_vec2;

/* Segment a-b thickened by radius (radius 0 is a thin two-sided wall). */
typedef struct kilix_capsule2d {
    kilix_vec2 a;
    kilix_vec2 b;
    double radius;
} kilix_capsule2d;

/* Arc of a circle: centre, radius, start angle and signed sweep in radians
 * (positive is counter-clockwise in a y-up frame, i.e. increasing atan2),
 * stroked with half-width thickness. Both faces and both end caps collide. */
typedef struct kilix_arc2d {
    kilix_vec2 center;
    double radius;
    double start;
    double sweep;
    double thickness;
} kilix_arc2d;

/* Convex hull of two circles: a tapered capsule such as a pinball flipper. */
typedef struct kilix_taper2d {
    kilix_vec2 a;
    kilix_vec2 b;
    double radius_a;
    double radius_b;
} kilix_taper2d;

typedef struct kilix_hit2d {
    double t;            /* fraction of d travelled before contact */
    kilix_vec2 point;    /* moving centre at contact */
    kilix_vec2 normal;   /* unit, surface toward moving body */
    bool hit;
    bool overlapping;    /* already penetrating at t = 0 */
} kilix_hit2d;

static inline kilix_vec2 kilix_v2(double x, double y)
{
    kilix_vec2 v;
    v.x = x;
    v.y = y;
    return v;
}

kilix_vec2 kilix_v2_add(kilix_vec2 a, kilix_vec2 b);
kilix_vec2 kilix_v2_sub(kilix_vec2 a, kilix_vec2 b);
kilix_vec2 kilix_v2_scale(kilix_vec2 a, double k);
double kilix_v2_dot(kilix_vec2 a, kilix_vec2 b);
double kilix_v2_cross(kilix_vec2 a, kilix_vec2 b);
double kilix_v2_length(kilix_vec2 a);
/* Unit vector, or (0, 0) for a zero or non-finite input. */
kilix_vec2 kilix_v2_normalize(kilix_vec2 a);
/* Counter-clockwise perpendicular (-y, x). */
kilix_vec2 kilix_v2_perp(kilix_vec2 a);

/* Closest point to p on segment a-b. */
kilix_vec2 kilix_closest_on_segment(kilix_vec2 p, kilix_vec2 a, kilix_vec2 b);

/* True when angle lies within the arc from start through start + sweep. */
bool kilix_angle_in_sweep(double angle, double start, double sweep);

/* Earliest approaching contact of a moving circle; *hit is always written. */
bool kilix_sweep_circle_circle(kilix_vec2 p0, kilix_vec2 d, double radius,
                               kilix_vec2 center, double target_radius,
                               kilix_hit2d *hit);
bool kilix_sweep_circle_capsule(kilix_vec2 p0, kilix_vec2 d, double radius,
                                const kilix_capsule2d *capsule,
                                kilix_hit2d *hit);
bool kilix_sweep_circle_arc(kilix_vec2 p0, kilix_vec2 d, double radius,
                            const kilix_arc2d *arc, kilix_hit2d *hit);

/*
 * Static penetration queries for discrete resolution (e.g. against geometry
 * that moved this step). Each returns true when the circle at p overlaps the
 * shape, writing the penetration depth (> 0) and the unit push-out normal.
 * The closest surface point is written when contact is non-NULL.
 */
bool kilix_penetration_circle(kilix_vec2 p, double radius, kilix_vec2 center,
                              double target_radius, double *depth,
                              kilix_vec2 *normal);
bool kilix_penetration_capsule(kilix_vec2 p, double radius,
                               const kilix_capsule2d *capsule, double *depth,
                               kilix_vec2 *normal);
bool kilix_penetration_arc(kilix_vec2 p, double radius,
                           const kilix_arc2d *arc, double *depth,
                           kilix_vec2 *normal);
bool kilix_penetration_taper(kilix_vec2 p, double radius,
                             const kilix_taper2d *taper, double *depth,
                             kilix_vec2 *normal, kilix_vec2 *contact);

/* Signed distance from p to the tapered capsule surface (negative inside). */
double kilix_taper_distance(kilix_vec2 p, const kilix_taper2d *taper,
                            kilix_vec2 *normal);

/*
 * Impulse response against a surface moving with surface_velocity at the
 * contact. The normal component of the relative velocity is reversed and
 * scaled by restitution; Coulomb friction removes up to
 * friction * (1 + restitution) * |vn| of the tangential relative speed, never
 * reversing it. Velocities already separating are returned unchanged.
 */
kilix_vec2 kilix_collide2d_respond(kilix_vec2 velocity, kilix_vec2 normal,
                                   kilix_vec2 surface_velocity,
                                   double restitution, double friction);

/* Velocity of a point on a body rotating about pivot with angular velocity
 * omega (radians per second, counter-clockwise positive in a y-up frame). */
kilix_vec2 kilix_rotating_point_velocity(kilix_vec2 pivot, double omega,
                                         kilix_vec2 point);

#ifdef __cplusplus
}
#endif

#endif
