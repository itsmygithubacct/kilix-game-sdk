#include "kilix_game_collide2d.h"

#include <math.h>
#include <stddef.h>

#define KILIX_C2D_PI 3.14159265358979323846
#define KILIX_C2D_EPS 1e-12

kilix_vec2 kilix_v2_add(kilix_vec2 a, kilix_vec2 b)
{
    return kilix_v2(a.x + b.x, a.y + b.y);
}

kilix_vec2 kilix_v2_sub(kilix_vec2 a, kilix_vec2 b)
{
    return kilix_v2(a.x - b.x, a.y - b.y);
}

kilix_vec2 kilix_v2_scale(kilix_vec2 a, double k)
{
    return kilix_v2(a.x * k, a.y * k);
}

double kilix_v2_dot(kilix_vec2 a, kilix_vec2 b)
{
    return a.x * b.x + a.y * b.y;
}

double kilix_v2_cross(kilix_vec2 a, kilix_vec2 b)
{
    return a.x * b.y - a.y * b.x;
}

double kilix_v2_length(kilix_vec2 a)
{
    return sqrt(a.x * a.x + a.y * a.y);
}

kilix_vec2 kilix_v2_normalize(kilix_vec2 a)
{
    double length = kilix_v2_length(a);
    if (!isfinite(length) || length <= KILIX_C2D_EPS) return kilix_v2(0.0, 0.0);
    return kilix_v2(a.x / length, a.y / length);
}

kilix_vec2 kilix_v2_perp(kilix_vec2 a)
{
    return kilix_v2(-a.y, a.x);
}

static bool finite2(kilix_vec2 v)
{
    return isfinite(v.x) && isfinite(v.y);
}

kilix_vec2 kilix_closest_on_segment(kilix_vec2 p, kilix_vec2 a, kilix_vec2 b)
{
    kilix_vec2 ab = kilix_v2_sub(b, a);
    double length2 = kilix_v2_dot(ab, ab), t;
    if (length2 <= KILIX_C2D_EPS) return a;
    t = kilix_v2_dot(kilix_v2_sub(p, a), ab) / length2;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    return kilix_v2_add(a, kilix_v2_scale(ab, t));
}

bool kilix_angle_in_sweep(double angle, double start, double sweep)
{
    double twopi = 2.0 * KILIX_C2D_PI, delta;
    if (!isfinite(angle) || !isfinite(start) || !isfinite(sweep)) return false;
    if (fabs(sweep) >= twopi) return true;
    if (sweep < 0.0) {
        start += sweep;
        sweep = -sweep;
    }
    delta = fmod(angle - start, twopi);
    if (delta < 0.0) delta += twopi;
    return delta <= sweep;
}

static void clear_hit(kilix_hit2d *hit)
{
    hit->t = 1.0;
    hit->point = kilix_v2(0.0, 0.0);
    hit->normal = kilix_v2(0.0, 0.0);
    hit->hit = false;
    hit->overlapping = false;
}

/* Keep the earliest of two candidate hits in best. */
static void keep_earliest(kilix_hit2d *best, const kilix_hit2d *candidate)
{
    if (!candidate->hit) return;
    if (!best->hit || candidate->t < best->t ||
        (candidate->t == best->t && candidate->overlapping && !best->overlapping))
        *best = *candidate;
}

/* Point p0 + t d entering a circle of radius R (approaching only). */
static bool sweep_point_circle(kilix_vec2 p0, kilix_vec2 d, kilix_vec2 center,
                               double R, kilix_hit2d *hit)
{
    kilix_vec2 m = kilix_v2_sub(p0, center);
    double a = kilix_v2_dot(d, d), b = kilix_v2_dot(m, d);
    double c = kilix_v2_dot(m, m) - R * R, disc, t;
    clear_hit(hit);
    if (R <= 0.0) return false;
    if (c < 0.0) {
        /* Already inside: report an overlap only while approaching. */
        if (b >= 0.0) return false;
        hit->hit = true;
        hit->overlapping = true;
        hit->t = 0.0;
        hit->point = p0;
        hit->normal = kilix_v2_normalize(m);
        if (hit->normal.x == 0.0 && hit->normal.y == 0.0)
            hit->normal = kilix_v2_normalize(kilix_v2_scale(d, -1.0));
        return true;
    }
    if (a <= KILIX_C2D_EPS || b >= 0.0) return false;
    disc = b * b - a * c;
    if (disc < 0.0) return false;
    t = (-b - sqrt(disc)) / a;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) return false;
    hit->hit = true;
    hit->t = t;
    hit->point = kilix_v2_add(p0, kilix_v2_scale(d, t));
    hit->normal = kilix_v2_normalize(kilix_v2_sub(hit->point, center));
    return true;
}

bool kilix_sweep_circle_circle(kilix_vec2 p0, kilix_vec2 d, double radius,
                               kilix_vec2 center, double target_radius,
                               kilix_hit2d *hit)
{
    kilix_hit2d local;
    if (hit == NULL) hit = &local;
    clear_hit(hit);
    if (!finite2(p0) || !finite2(d) || !finite2(center) || !isfinite(radius) ||
        !isfinite(target_radius) || radius < 0.0 || target_radius < 0.0)
        return false;
    return sweep_point_circle(p0, d, center, radius + target_radius, hit);
}

bool kilix_sweep_circle_capsule(kilix_vec2 p0, kilix_vec2 d, double radius,
                                const kilix_capsule2d *capsule,
                                kilix_hit2d *hit)
{
    kilix_hit2d local, candidate;
    kilix_vec2 ab, u, n;
    double R, length, s0, s1, side;
    if (hit == NULL) hit = &local;
    clear_hit(hit);
    if (capsule == NULL || !finite2(p0) || !finite2(d) || !finite2(capsule->a) ||
        !finite2(capsule->b) || !isfinite(radius) || !isfinite(capsule->radius) ||
        radius < 0.0 || capsule->radius < 0.0)
        return false;
    R = radius + capsule->radius;
    ab = kilix_v2_sub(capsule->b, capsule->a);
    length = kilix_v2_length(ab);
    if (length > KILIX_C2D_EPS && R > 0.0) {
        u = kilix_v2_scale(ab, 1.0 / length);
        n = kilix_v2_perp(u);
        s0 = kilix_v2_dot(kilix_v2_sub(p0, capsule->a), n);
        s1 = s0 + kilix_v2_dot(d, n);
        side = s0 >= 0.0 ? 1.0 : -1.0;
        if (fabs(s0) < R) {
            /* Inside the slab: overlapping when also between the caps. */
            double along = kilix_v2_dot(kilix_v2_sub(p0, capsule->a), u);
            if (along >= 0.0 && along <= length && side * (s1 - s0) < 0.0) {
                candidate.hit = true;
                candidate.overlapping = true;
                candidate.t = 0.0;
                candidate.point = p0;
                candidate.normal = kilix_v2_scale(n, side);
                keep_earliest(hit, &candidate);
            }
        } else if (side * s1 < R) {
            double t = (fabs(s0) - R) / (fabs(s0) - side * s1);
            kilix_vec2 q = kilix_v2_add(p0, kilix_v2_scale(d, t));
            double along = kilix_v2_dot(kilix_v2_sub(q, capsule->a), u);
            if (t >= 0.0 && t <= 1.0 && along >= 0.0 && along <= length) {
                candidate.hit = true;
                candidate.overlapping = false;
                candidate.t = t;
                candidate.point = q;
                candidate.normal = kilix_v2_scale(n, side);
                keep_earliest(hit, &candidate);
            }
        }
    }
    if (sweep_point_circle(p0, d, capsule->a, R, &candidate))
        keep_earliest(hit, &candidate);
    if (length > KILIX_C2D_EPS &&
        sweep_point_circle(p0, d, capsule->b, R, &candidate))
        keep_earliest(hit, &candidate);
    return hit->hit;
}

static kilix_vec2 arc_point(const kilix_arc2d *arc, double angle)
{
    return kilix_v2(arc->center.x + cos(angle) * arc->radius,
                    arc->center.y + sin(angle) * arc->radius);
}

static bool arc_valid(const kilix_arc2d *arc)
{
    return arc != NULL && finite2(arc->center) && isfinite(arc->radius) &&
           isfinite(arc->start) && isfinite(arc->sweep) &&
           isfinite(arc->thickness) && arc->radius > 0.0 &&
           arc->thickness >= 0.0;
}

bool kilix_sweep_circle_arc(kilix_vec2 p0, kilix_vec2 d, double radius,
                            const kilix_arc2d *arc, kilix_hit2d *hit)
{
    kilix_hit2d local, candidate;
    kilix_vec2 m;
    double R, a, b, dist0, roots[2];
    int i;
    if (hit == NULL) hit = &local;
    clear_hit(hit);
    if (!arc_valid(arc) || !finite2(p0) || !finite2(d) || !isfinite(radius) ||
        radius < 0.0)
        return false;
    R = radius + arc->thickness;
    m = kilix_v2_sub(p0, arc->center);
    dist0 = kilix_v2_length(m);
    a = kilix_v2_dot(d, d);
    b = kilix_v2_dot(m, d);
    /* Already inside the stroked band and moving toward its centre line. */
    if (fabs(dist0 - arc->radius) < R && dist0 > KILIX_C2D_EPS &&
        kilix_angle_in_sweep(atan2(m.y, m.x), arc->start, arc->sweep)) {
        kilix_vec2 radial = kilix_v2_scale(m, 1.0 / dist0);
        double sign = dist0 >= arc->radius ? 1.0 : -1.0;
        kilix_vec2 normal = kilix_v2_scale(radial, sign);
        if (kilix_v2_dot(d, normal) < 0.0) {
            candidate.hit = true;
            candidate.overlapping = true;
            candidate.t = 0.0;
            candidate.point = p0;
            candidate.normal = normal;
            keep_earliest(hit, &candidate);
        }
    }
    /* Outer face: entering radius + R from outside. */
    roots[0] = arc->radius + R;
    /* Inner face: leaving radius - R from inside. */
    roots[1] = arc->radius - R;
    for (i = 0; i < 2; ++i) {
        double Rc = roots[i], c, disc, t;
        if (Rc <= 0.0 || a <= KILIX_C2D_EPS) continue;
        c = kilix_v2_dot(m, m) - Rc * Rc;
        disc = b * b - a * c;
        if (disc < 0.0) continue;
        if (i == 0) {
            if (c < 0.0 || b >= 0.0) continue;
            t = (-b - sqrt(disc)) / a;
        } else {
            if (c > 0.0) continue;
            t = (-b + sqrt(disc)) / a;
        }
        if (t < 0.0 || t > 1.0) continue;
        {
            kilix_vec2 q = kilix_v2_add(p0, kilix_v2_scale(d, t));
            kilix_vec2 rq = kilix_v2_sub(q, arc->center);
            kilix_vec2 radial = kilix_v2_normalize(rq);
            kilix_vec2 normal = i == 0 ? radial : kilix_v2_scale(radial, -1.0);
            if (!kilix_angle_in_sweep(atan2(rq.y, rq.x), arc->start, arc->sweep))
                continue;
            if (kilix_v2_dot(d, normal) >= 0.0) continue;
            candidate.hit = true;
            candidate.overlapping = false;
            candidate.t = t;
            candidate.point = q;
            candidate.normal = normal;
            keep_earliest(hit, &candidate);
        }
    }
    if (sweep_point_circle(p0, d, arc_point(arc, arc->start), R, &candidate))
        keep_earliest(hit, &candidate);
    if (sweep_point_circle(p0, d, arc_point(arc, arc->start + arc->sweep), R,
                           &candidate))
        keep_earliest(hit, &candidate);
    return hit->hit;
}

bool kilix_penetration_circle(kilix_vec2 p, double radius, kilix_vec2 center,
                              double target_radius, double *depth,
                              kilix_vec2 *normal)
{
    kilix_vec2 m = kilix_v2_sub(p, center);
    double dist = kilix_v2_length(m), R = radius + target_radius;
    if (!finite2(p) || !finite2(center) || !isfinite(R) || dist >= R)
        return false;
    if (depth) *depth = R - dist;
    if (normal) *normal = dist > KILIX_C2D_EPS ? kilix_v2_scale(m, 1.0 / dist)
                                                : kilix_v2(0.0, -1.0);
    return true;
}

bool kilix_penetration_capsule(kilix_vec2 p, double radius,
                               const kilix_capsule2d *capsule, double *depth,
                               kilix_vec2 *normal)
{
    kilix_vec2 q;
    if (capsule == NULL) return false;
    q = kilix_closest_on_segment(p, capsule->a, capsule->b);
    if (!kilix_penetration_circle(p, radius, q, capsule->radius, depth, normal))
        return false;
    if (normal && kilix_v2_length(kilix_v2_sub(p, q)) <= KILIX_C2D_EPS) {
        kilix_vec2 ab = kilix_v2_sub(capsule->b, capsule->a);
        *normal = kilix_v2_normalize(kilix_v2_perp(ab));
        if (normal->x == 0.0 && normal->y == 0.0) *normal = kilix_v2(0.0, -1.0);
    }
    return true;
}

bool kilix_penetration_arc(kilix_vec2 p, double radius,
                           const kilix_arc2d *arc, double *depth,
                           kilix_vec2 *normal)
{
    kilix_vec2 m, q, end0, end1;
    double dist, d0, d1;
    if (!arc_valid(arc) || !finite2(p)) return false;
    m = kilix_v2_sub(p, arc->center);
    dist = kilix_v2_length(m);
    if (dist > KILIX_C2D_EPS &&
        kilix_angle_in_sweep(atan2(m.y, m.x), arc->start, arc->sweep)) {
        q = kilix_v2_add(arc->center, kilix_v2_scale(m, arc->radius / dist));
    } else {
        end0 = arc_point(arc, arc->start);
        end1 = arc_point(arc, arc->start + arc->sweep);
        d0 = kilix_v2_length(kilix_v2_sub(p, end0));
        d1 = kilix_v2_length(kilix_v2_sub(p, end1));
        q = d0 <= d1 ? end0 : end1;
    }
    return kilix_penetration_circle(p, radius, q, arc->thickness, depth, normal);
}

double kilix_taper_distance(kilix_vec2 p, const kilix_taper2d *taper,
                            kilix_vec2 *normal)
{
    kilix_vec2 ab, u, n, rel;
    double h, px, py, sx, slope, cosine, k;
    if (taper == NULL) return INFINITY;
    ab = kilix_v2_sub(taper->b, taper->a);
    h = kilix_v2_length(ab);
    rel = kilix_v2_sub(p, taper->a);
    if (h <= fabs(taper->radius_a - taper->radius_b) + KILIX_C2D_EPS) {
        /* Degenerate: one circle contains the other. */
        bool use_a = taper->radius_a >= taper->radius_b;
        kilix_vec2 m = kilix_v2_sub(p, use_a ? taper->a : taper->b);
        double dist = kilix_v2_length(m);
        if (normal) *normal = dist > KILIX_C2D_EPS ? kilix_v2_scale(m, 1.0 / dist)
                                                   : kilix_v2(0.0, -1.0);
        return dist - (use_a ? taper->radius_a : taper->radius_b);
    }
    /* Local frame: y along a->b, x across; the shape is symmetric in x. */
    u = kilix_v2_scale(ab, 1.0 / h);
    n = kilix_v2_perp(u);
    px = kilix_v2_dot(rel, n);
    py = kilix_v2_dot(rel, u);
    sx = px >= 0.0 ? 1.0 : -1.0;
    px = fabs(px);
    slope = (taper->radius_a - taper->radius_b) / h;
    cosine = sqrt(1.0 - slope * slope);
    k = -slope * px + cosine * py;
    if (k < 0.0) {
        double dist = kilix_v2_length(rel);
        if (normal) *normal = dist > KILIX_C2D_EPS ? kilix_v2_scale(rel, 1.0 / dist)
                                                   : kilix_v2_scale(u, -1.0);
        return dist - taper->radius_a;
    }
    if (k > cosine * h) {
        kilix_vec2 m = kilix_v2_sub(p, taper->b);
        double dist = kilix_v2_length(m);
        if (normal) *normal = dist > KILIX_C2D_EPS ? kilix_v2_scale(m, 1.0 / dist) : u;
        return dist - taper->radius_b;
    }
    if (normal)
        *normal = kilix_v2_add(kilix_v2_scale(n, cosine * sx),
                               kilix_v2_scale(u, slope));
    return cosine * px + slope * py - taper->radius_a;
}

bool kilix_penetration_taper(kilix_vec2 p, double radius,
                             const kilix_taper2d *taper, double *depth,
                             kilix_vec2 *normal, kilix_vec2 *contact)
{
    kilix_vec2 n;
    double dist;
    if (taper == NULL || !finite2(p) || !finite2(taper->a) || !finite2(taper->b) ||
        !isfinite(radius) || !isfinite(taper->radius_a) ||
        !isfinite(taper->radius_b))
        return false;
    dist = kilix_taper_distance(p, taper, &n);
    if (!isfinite(dist) || dist >= radius) return false;
    if (depth) *depth = radius - dist;
    if (normal) *normal = n;
    if (contact) *contact = kilix_v2_sub(p, kilix_v2_scale(n, dist));
    return true;
}

kilix_vec2 kilix_collide2d_respond(kilix_vec2 velocity, kilix_vec2 normal,
                                   kilix_vec2 surface_velocity,
                                   double restitution, double friction)
{
    kilix_vec2 rel = kilix_v2_sub(velocity, surface_velocity), tangent;
    double vn = kilix_v2_dot(rel, normal), vt_length, reduce;
    if (!finite2(velocity) || !finite2(normal) || !finite2(surface_velocity) ||
        !isfinite(restitution) || !isfinite(friction) || vn >= 0.0)
        return velocity;
    if (restitution < 0.0) restitution = 0.0;
    if (friction < 0.0) friction = 0.0;
    tangent = kilix_v2_sub(rel, kilix_v2_scale(normal, vn));
    vt_length = kilix_v2_length(tangent);
    reduce = friction * (1.0 + restitution) * -vn;
    if (vt_length > KILIX_C2D_EPS) {
        double keep = reduce >= vt_length ? 0.0 : (vt_length - reduce) / vt_length;
        tangent = kilix_v2_scale(tangent, keep);
    }
    rel = kilix_v2_add(tangent, kilix_v2_scale(normal, -vn * restitution));
    return kilix_v2_add(rel, surface_velocity);
}

kilix_vec2 kilix_rotating_point_velocity(kilix_vec2 pivot, double omega,
                                         kilix_vec2 point)
{
    kilix_vec2 r = kilix_v2_sub(point, pivot);
    return kilix_v2_scale(kilix_v2_perp(r), omega);
}
