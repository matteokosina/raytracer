#pragma once

#include "geometry/ray.h"

#include <array>
#if defined(RAYTRACER_USE_AVX2)
#include <immintrin.h>
#endif

/** Four rays stored component-wise for AVX2 packet operations.
 * @invariant Each member is 32-byte aligned and contains lanes in pixel order.
 */
struct alignas(32) RayPacket4 {
#if defined(RAYTRACER_USE_AVX2)
    __m256d ox, oy, oz;
    __m256d dx, dy, dz;
    __m256d inv_dx, inv_dy, inv_dz;
#else
    alignas(32) double ox[4], oy[4], oz[4];
    alignas(32) double dx[4], dy[4], dz[4];
    alignas(32) double inv_dx[4], inv_dy[4], inv_dz[4];
#endif

    /** Packs four scalar rays and precomputes reciprocal directions. */
    explicit RayPacket4(const std::array<Ray, 4>& rays);

    /** Extracts one lane without changing the packet. */
    [[nodiscard]] Ray ray(int lane) const;
};
