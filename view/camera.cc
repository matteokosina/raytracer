#include "view/camera.h"

#include <algorithm>

Camera::Camera(const Vector3& bounds_min, const Vector3& bounds_max, double aspect_ratio) {
    // The scene bounds determine the camera center and distance.
    const Vector3 center = (bounds_min+bounds_max)*0.5;
    const Vector3 extent = bounds_max-bounds_min;
    const double radius = std::max({extent.x,extent.y,extent.z,1e-3})*0.5;
    origin_ = center + Vector3{0.0, radius*1.05, -radius*3.2};
    const Vector3 forward = (center-origin_).normalized();
    const Vector3 right = forward.cross({0.0,1.0,0.0}).normalized();
    const Vector3 up = right.cross(forward).normalized();
    const double half_height = radius*0.62;
    const double half_width = half_height*aspect_ratio;
    horizontal_ = right*(2.0*half_width);
    vertical_ = up*(2.0*half_height);
    lower_left_ = origin_ + forward*(radius*2.5) - horizontal_*0.5 - vertical_*0.56;
}

Ray Camera::ray(double u, double v) const {
    // u and v lie on the image plane; the direction points from the origin to that position.
    return {origin_, lower_left_+horizontal_*u+vertical_*v-origin_};
}

RayPacket4 Camera::generate_ray_packet_2x2(int x, int y, int width, int height) const {
    const auto pixel_ray = [this,width,height](int px, int py) {
        return ray((px+0.5)/width,1.0-(py+0.5)/height);
    };
    return RayPacket4({pixel_ray(x,y),pixel_ray(x+1,y),pixel_ray(x,y+1),pixel_ray(x+1,y+1)});
}
