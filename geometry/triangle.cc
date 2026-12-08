#include "geometry/triangle.h"

#include <cmath>
#include <utility>

int Triangle::intersect_moeller_packet(const RayPacket4& packet, double t_min, double t_max,
                                       double (&t_out)[4], double (&u_out)[4],
                                       double (&v_out)[4]) const {
#if !defined(RAYTRACER_USE_AVX2)
    int mask = 0;
    for (int lane=0; lane<4; ++lane)
        if (intersect_moeller(packet.ray(lane),t_min,t_max,t_out[lane],u_out[lane],v_out[lane])) mask |= 1<<lane;
    return mask;
#else
    const __m256d e1x = _mm256_set1_pd(b.x-a.x), e1y = _mm256_set1_pd(b.y-a.y), e1z = _mm256_set1_pd(b.z-a.z);
    const __m256d e2x = _mm256_set1_pd(c.x-a.x), e2y = _mm256_set1_pd(c.y-a.y), e2z = _mm256_set1_pd(c.z-a.z);
    const __m256d px = _mm256_sub_pd(_mm256_mul_pd(packet.dy,e2z), _mm256_mul_pd(packet.dz,e2y));
    const __m256d py = _mm256_sub_pd(_mm256_mul_pd(packet.dz,e2x), _mm256_mul_pd(packet.dx,e2z));
    const __m256d pz = _mm256_sub_pd(_mm256_mul_pd(packet.dx,e2y), _mm256_mul_pd(packet.dy,e2x));
    const __m256d det = _mm256_add_pd(_mm256_add_pd(_mm256_mul_pd(e1x,px), _mm256_mul_pd(e1y,py)), _mm256_mul_pd(e1z,pz));
    const __m256d inv = _mm256_div_pd(_mm256_set1_pd(1.0), det);
    const __m256d tx = _mm256_sub_pd(packet.ox,_mm256_set1_pd(a.x));
    const __m256d ty = _mm256_sub_pd(packet.oy,_mm256_set1_pd(a.y));
    const __m256d tz = _mm256_sub_pd(packet.oz,_mm256_set1_pd(a.z));
    const __m256d u = _mm256_mul_pd(_mm256_add_pd(_mm256_add_pd(_mm256_mul_pd(tx,px),_mm256_mul_pd(ty,py)),_mm256_mul_pd(tz,pz)),inv);
    const __m256d qx = _mm256_sub_pd(_mm256_mul_pd(ty,e1z),_mm256_mul_pd(tz,e1y));
    const __m256d qy = _mm256_sub_pd(_mm256_mul_pd(tz,e1x),_mm256_mul_pd(tx,e1z));
    const __m256d qz = _mm256_sub_pd(_mm256_mul_pd(tx,e1y),_mm256_mul_pd(ty,e1x));
    const __m256d v = _mm256_mul_pd(_mm256_add_pd(_mm256_add_pd(_mm256_mul_pd(packet.dx,qx),_mm256_mul_pd(packet.dy,qy)),_mm256_mul_pd(packet.dz,qz)),inv);
    const __m256d t = _mm256_mul_pd(_mm256_add_pd(_mm256_add_pd(_mm256_mul_pd(e2x,qx),_mm256_mul_pd(e2y,qy)),_mm256_mul_pd(e2z,qz)),inv);
    const __m256d eps = _mm256_set1_pd(1e-12), zero = _mm256_setzero_pd(), one = _mm256_set1_pd(1.0);
    __m256d valid = _mm256_cmp_pd(_mm256_andnot_pd(_mm256_set1_pd(-0.0),det),eps,_CMP_GT_OQ);
    valid = _mm256_and_pd(valid,_mm256_cmp_pd(u,zero,_CMP_GE_OQ));
    valid = _mm256_and_pd(valid,_mm256_cmp_pd(u,one,_CMP_LE_OQ));
    valid = _mm256_and_pd(valid,_mm256_cmp_pd(v,zero,_CMP_GE_OQ));
    valid = _mm256_and_pd(valid,_mm256_cmp_pd(_mm256_add_pd(u,v),one,_CMP_LE_OQ));
    valid = _mm256_and_pd(valid,_mm256_cmp_pd(t,_mm256_set1_pd(t_min),_CMP_GE_OQ));
    valid = _mm256_and_pd(valid,_mm256_cmp_pd(t,_mm256_set1_pd(t_max),_CMP_LE_OQ));
    _mm256_store_pd(t_out,t); _mm256_store_pd(u_out,u); _mm256_store_pd(v_out,v);
    return _mm256_movemask_pd(valid);
#endif
}

bool Triangle::intersect(const Ray& ray, double t_min, double t_max,
                         double& t_out, double& u_out, double& v_out,
                         TriangleIntersectionAlgorithm algorithm) const {
    // Convenience API for individual queries and tests; the renderer selects the pointer beforehand.
    const TriangleIntersectFn selected = algorithm == TriangleIntersectionAlgorithm::MollerTrumbore
        ? &Triangle::intersect_moeller : &Triangle::intersect_badouel;
    return (this->*selected)(ray, t_min, t_max, t_out, u_out, v_out);
}

bool Triangle::intersect_moeller(const Ray& ray, double t_min, double t_max,
                                 double& t_out, double& u_out, double& v_out) const {
    // Edge vectors span the triangle; p and determinant solve the 3D equation.
    const Vector3 e1 = b-a;
    const Vector3 e2 = c-a;
    const Vector3 p = ray.direction.cross(e2);
    const double determinant = e1.dot(p);
    if (std::abs(determinant) <= 1e-12) return false;
    const double inverse = 1.0/determinant;
    const Vector3 offset = ray.origin-a;
    const double u = offset.dot(p)*inverse;
    // u lies outside the triangle, so v and t do not need to be computed.
    if (u < 0.0 || u > 1.0) return false;
    const Vector3 q = offset.cross(e1);
    const double v = ray.direction.dot(q)*inverse;
    if (v < 0.0 || u+v > 1.0) return false;
    const double t = e2.dot(q)*inverse;
    if (t < t_min || t > t_max) return false;
    t_out = t;
    u_out = u;
    v_out = v;
    return true;
}

bool Triangle::intersect_badouel(const Ray& ray, double t_min, double t_max,
                                 double& t_out, double& u_out, double& v_out) const {
    // First intersect the triangle plane; then compute barycentric coordinates in 2D.
    const Vector3 e1 = b-a;
    const Vector3 e2 = c-a;
    const Vector3 n = e1.cross(e2);
    const double n2 = n.length_squared();
    if (n2 <= 1e-24) return false;

    const double denominator = n.dot(ray.direction);
    if (std::abs(denominator) <= 1e-12) return false;
    const double t = n.dot(a-ray.origin)/denominator;
    if (t < t_min || t > t_max) return false;

    const Vector3 point = ray.at(t);
    const int dropped_axis = std::abs(n.x) > std::abs(n.y)
        ? (std::abs(n.x) > std::abs(n.z) ? 0 : 2)
        : (std::abs(n.y) > std::abs(n.z) ? 1 : 2);
    // The largest normal component selects the projection with the least area loss.
    auto coordinates = [dropped_axis](const Vector3& p) {
        if (dropped_axis == 0) return std::pair{p.y,p.z};
        if (dropped_axis == 1) return std::pair{p.x,p.z};
        return std::pair{p.x,p.y};
    };
    const auto [ax,ay] = coordinates(a);
    const auto [bx,by] = coordinates(b);
    const auto [cx,cy] = coordinates(c);
    const auto [px,py] = coordinates(point);
    const double area = (bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
    if (std::abs(area) <= 1e-18) return false;
    // Area ratios in the projection provide u and v in the original triangle.
    const double u = ((px-ax)*(cy-ay)-(py-ay)*(cx-ax))/area;
    const double v = ((bx-ax)*(py-ay)-(by-ay)*(px-ax))/area;
    if (u < 0.0 || v < 0.0 || u+v > 1.0) return false;

    t_out = t;
    u_out = u;
    v_out = v;
    return true;
}
