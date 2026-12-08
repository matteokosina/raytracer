#include "geometry/ray_packet.h"

#include <limits>

RayPacket4::RayPacket4(const std::array<Ray, 4>& rays) {
#if defined(RAYTRACER_USE_AVX2)
    alignas(32) double ox_values[4], oy_values[4], oz_values[4];
    alignas(32) double dx_values[4], dy_values[4], dz_values[4];
    for (int i = 0; i < 4; ++i) {
        ox_values[i] = rays[i].origin.x; oy_values[i] = rays[i].origin.y; oz_values[i] = rays[i].origin.z;
        dx_values[i] = rays[i].direction.x; dy_values[i] = rays[i].direction.y; dz_values[i] = rays[i].direction.z;
    }
    ox = _mm256_load_pd(ox_values); oy = _mm256_load_pd(oy_values); oz = _mm256_load_pd(oz_values);
    dx = _mm256_load_pd(dx_values); dy = _mm256_load_pd(dy_values); dz = _mm256_load_pd(dz_values);
    const __m256d one = _mm256_set1_pd(1.0);
    inv_dx = _mm256_div_pd(one, dx); inv_dy = _mm256_div_pd(one, dy); inv_dz = _mm256_div_pd(one, dz);
#else
    for (int i = 0; i < 4; ++i) {
        ox[i] = rays[i].origin.x; oy[i] = rays[i].origin.y; oz[i] = rays[i].origin.z;
        dx[i] = rays[i].direction.x; dy[i] = rays[i].direction.y; dz[i] = rays[i].direction.z;
        inv_dx[i] = 1.0/dx[i]; inv_dy[i] = 1.0/dy[i]; inv_dz[i] = 1.0/dz[i];
    }
#endif
}

Ray RayPacket4::ray(int lane) const {
#if defined(RAYTRACER_USE_AVX2)
    alignas(32) double ox_values[4], oy_values[4], oz_values[4];
    alignas(32) double dx_values[4], dy_values[4], dz_values[4];
    _mm256_store_pd(ox_values, ox); _mm256_store_pd(oy_values, oy); _mm256_store_pd(oz_values, oz);
    _mm256_store_pd(dx_values, dx); _mm256_store_pd(dy_values, dy); _mm256_store_pd(dz_values, dz);
    return {{ox_values[lane], oy_values[lane], oz_values[lane]},
            {dx_values[lane], dy_values[lane], dz_values[lane]}};
#else
    return {{ox[lane],oy[lane],oz[lane]},{dx[lane],dy[lane],dz[lane]}};
#endif
}
