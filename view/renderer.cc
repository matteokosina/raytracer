#include "view/renderer.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr int kMaxReflectionDepth = 4;
constexpr double kRayOffset = 1e-4;

Vector3 background(const Ray& ray) {
    const double blend = 0.5*(ray.direction.normalized().y+1.0);
    const Vector3 horizon{0.025,0.032,0.048};
    const Vector3 sky{0.16,0.23,0.33};
    return horizon*(1.0-blend)+sky*blend;
}

Vector3 offset_origin(const Vector3& point, const Vector3& geometric_normal,
                      const Vector3& outgoing) {
    const double side = outgoing.dot(geometric_normal) >= 0.0 ? 1.0 : -1.0;
    return point+geometric_normal*(side*kRayOffset);
}

double schlick_fresnel(double cosine, double refractive_index) {
    const double ratio = (refractive_index-1.0)/(refractive_index+1.0);
    const double f0 = ratio*ratio;
    return f0+(1.0-f0)*std::pow(1.0-std::clamp(cosine,0.0,1.0),5.0);
}

template<WorldIntersectFn Traversal>
Vector3 light_visibility(const World& world, const Vector3& point,
                        const Vector3& geometric_normal, const Vector3& light,
                        TriangleIntersectFn intersect_fn, RenderStats* stats) {
    // Collect transparent blockers successively along the shadow ray.
    // These queries use the same preselected triangle method as camera rays.
    const Ray shadow_ray{offset_origin(point,geometric_normal,light),light};
    Vector3 visibility{1.0,1.0,1.0};
    double t_min = 1e-6;
    for (int layer=0;layer<16;++layer) {
        Hit blocker;
        if (!(world.*Traversal)(shadow_ray,t_min,1e30,blocker,intersect_fn,stats)) break;
        const double opacity = std::clamp(world.triangles()[blocker.triangle_index].material.opacity,0.0,1.0);
        visibility = visibility*(1.0-opacity);
        if (visibility.x<0.01 && visibility.y<0.01 && visibility.z<0.01) return {};
        t_min = blocker.t+kRayOffset;
    }
    return visibility;
}

bool refract(const Vector3& incoming, const Vector3& normal, double eta,
             Vector3& transmitted) {
    const double cosine = std::min(-incoming.dot(normal),1.0);
    const Vector3 perpendicular = eta*(incoming+normal*cosine);
    const double parallel_squared = 1.0-perpendicular.length_squared();
    if (parallel_squared < 0.0) return false;
    transmitted = (perpendicular-normal*std::sqrt(parallel_squared)).normalized();
    return true;
}

template<WorldIntersectFn Traversal>
Vector3 trace(const World& world, const Ray& ray, int depth, RenderStats* stats,
              TriangleIntersectFn intersect_fn, const Hit* initial_hit = nullptr) {
    Hit hit;
    // A ray without a hit contributes only the background color to the pixel.
    // Pass intersect_fn unchanged through reflection and refraction rays.
    if (initial_hit) hit = *initial_hit;
    else if (!(world.*Traversal)(ray,1e-6,1e30,hit,intersect_fn,stats)) return background(ray);

    const Triangle& triangle = world.triangles()[hit.triangle_index];
    const Material& material = triangle.material;
    const Vector3 point = ray.at(hit.t);
    const Vector3 geometric_normal = triangle.normal();
    const bool entering = geometric_normal.dot(ray.direction)<0.0;
    const Vector3 interface_normal = entering ? geometric_normal : -geometric_normal;
    Vector3 normal = triangle.shading_normal(hit.u,hit.v);
    if (normal.dot(geometric_normal)<0.0) normal = -normal;
    if (normal.dot(ray.direction)>0.0) normal = -normal;

    const Vector3 light = Vector3{-0.5,0.8,0.6}.normalized();
    const Vector3 visibility = light_visibility<Traversal>(world,point,geometric_normal,light,intersect_fn,stats);
    const Vector3 view = (-ray.direction).normalized();
    const double diffuse = std::max(0.0,normal.dot(light));
    const Vector3 half_vector = (light+view).normalized();
    const double highlight = std::pow(std::max(0.0,normal.dot(half_vector)),
                                      std::max(1.0,material.shininess));
    const Vector3 local_color = material.diffuse*0.12
                              + (material.diffuse*(0.86*diffuse)).hadamard(visibility)
                              + (material.specular*highlight).hadamard(visibility);

    // Fresnel values distribute the material color among local shading, reflection, and refraction.
    const double opacity = std::clamp(material.opacity,0.0,1.0);
    const double specular_level = std::clamp(std::max({material.specular.x,
        material.specular.y,material.specular.z}),0.0,0.95);
    const double eta = std::clamp(material.refractive_index,1.0,3.0);
    const double cosine = std::clamp(-ray.direction.normalized().dot(interface_normal),0.0,1.0);
    const double fresnel = schlick_fresnel(cosine,entering ? eta : 1.0/eta);
    double reflection_weight = opacity > 0.999
        ? specular_level
        : specular_level+(1.0-specular_level)*fresnel;
    double transmission_weight = (1.0-opacity)*(1.0-reflection_weight);
    const double local_weight = opacity*(1.0-reflection_weight);

    // Limit reflection and refraction so the recursion remains finite.
    if (depth >= kMaxReflectionDepth ||
        (reflection_weight < 0.001 && transmission_weight < 0.001))
        return local_color*local_weight + background(ray)*
               (reflection_weight+transmission_weight);

    const Vector3 incoming = ray.direction.normalized();
    const Vector3 reflected = (incoming-normal*(2.0*incoming.dot(normal))).normalized();
    const Ray reflection_ray{offset_origin(point,geometric_normal,reflected),reflected};
    // Every secondary ray queries the same scene with the same intersection method.
    const Vector3 reflected_color = trace<Traversal>(world,reflection_ray,depth+1,stats,intersect_fn);
    Vector3 color = local_color*local_weight + reflected_color*reflection_weight;

    if (transmission_weight > 0.001) {
        const double relative_eta = entering ? 1.0/eta : eta;
        Vector3 transmitted;
        if (refract(incoming,interface_normal,relative_eta,transmitted)) {
            const Ray transmission_ray{offset_origin(point,geometric_normal,transmitted),transmitted};
            color = color+trace<Traversal>(world,transmission_ray,depth+1,stats,intersect_fn)*transmission_weight;
        } else {
            color = color+reflected_color*transmission_weight;
        }
    }
    return color;
}

template<WorldIntersectFn Traversal>
std::vector<Vector3> render_impl(const World& world, const Camera& camera,
                                 int width, int height, RenderStats* stats,
                                 TriangleIntersectFn intersect_fn,
                                 const Renderer::ProgressCallback& progress) {
    // Select the traversal before entering the pixel and triangle loops.
    std::vector<Vector3> pixels(static_cast<std::size_t>(width)*height);
    int last_percent = -1;
    // Trace one ray through the center of each pixel.
    for (int y=0;y<height;++y) {
        for (int x=0;x<width;++x) {
            if (stats) stats->primary_rays.fetch_add(1, std::memory_order_relaxed);
            const double u = (x+0.5)/width;
            const double v = 1.0-(y+0.5)/height;
            pixels[static_cast<std::size_t>(y)*width+x] = trace<Traversal>(world,camera.ray(u,v),0,stats,intersect_fn);
        }
        const int percent = (100*(y+1))/height;
        if (progress && percent != last_percent) {
            progress(percent);
            last_percent = percent;
        }
    }
    return pixels;
}

template<WorldIntersectFn Traversal>
std::vector<Vector3> render_packet_impl(const World& world, const Camera& camera,
                                        int width, int height, RenderStats* stats,
                                        TriangleIntersectFn intersect_fn,
                                        const Renderer::ProgressCallback& progress) {
    std::vector<Vector3> pixels(static_cast<std::size_t>(width)*height);
    int last_percent = -1;
    for (int y=0; y<height; y+=2) {
        for (int x=0; x<width; x+=2) {
            const int x1 = std::min(x+1,width-1), y1 = std::min(y+1,height-1);
            const RayPacket4 packet = camera.generate_ray_packet_2x2(x,y,width,height);
            Hit hits[4];
            const int mask = world.intersect_packet(packet,1e-6,1e30,hits,intersect_fn,stats);
            const int px[4] = {x,x1,x,x1}, py[4] = {y,y,y1,y1};
            for (int lane=0; lane<4; ++lane) {
                if (lane == 1 && x1 == x) continue;
                if (lane == 2 && y1 == y) continue;
                if (lane == 3 && (x1 == x || y1 == y)) continue;
                if (stats) stats->primary_rays.fetch_add(1,std::memory_order_relaxed);
                const Ray ray = packet.ray(lane);
                pixels[static_cast<std::size_t>(py[lane])*width+px[lane]] =
                    (mask & (1<<lane)) ? trace<Traversal>(world,ray,0,stats,intersect_fn,&hits[lane])
                                       : background(ray);
            }
        }
        const int percent = (100*std::min(y+2,height))/height;
        if (progress && percent != last_percent) { progress(percent); last_percent = percent; }
    }
    return pixels;
}
}

std::vector<Vector3> Renderer::render(const World& world, const Camera& camera,
                                      int width, int height, RenderStats* stats,
                                      TriangleIntersectFn intersect_fn,
                                      ProgressCallback progress, bool avx) {
    if (world.kdtree_enabled())
        return avx ? render_packet_impl<&World::intersect_kdtree>(world,camera,width,height,stats,intersect_fn,progress)
                   : render_impl<&World::intersect_kdtree>(world,camera,width,height,stats,intersect_fn,progress);
    return avx ? render_packet_impl<&World::intersect_bruteforce>(world,camera,width,height,stats,intersect_fn,progress)
               : render_impl<&World::intersect_bruteforce>(world,camera,width,height,stats,intersect_fn,progress);
}
