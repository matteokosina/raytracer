#include "world/world.h"

#include <algorithm>
#include <limits>

void World::add_triangle(const Triangle& triangle) {
    triangles_.push_back(triangle);

    // The existing tree becomes invalid after the scene changes.
    kdtree_.reset();
}

void World::build_kdtree(std::size_t max_leaf_triangles, int max_depth) {
    // Build the acceleration structure after the scene has been fully loaded.
    kdtree_ = std::make_unique<KDTree>(triangles_, max_leaf_triangles, max_depth);
}

bool World::intersect(const Ray& ray, double t_min, double t_max, Hit& hit,
                      TriangleIntersectFn intersect_fn, RenderStats* stats) const {
    // Select the k-d tree or brute-force traversal according to the CLI options.
    return kdtree_ ? intersect_kdtree(ray, t_min, t_max, hit, intersect_fn, stats)
                   : intersect_bruteforce(ray, t_min, t_max, hit, intersect_fn, stats);
}

bool World::intersect_kdtree(const Ray& ray, double t_min, double t_max, Hit& hit,
                             TriangleIntersectFn intersect_fn, RenderStats* stats) const {
    return kdtree_->hit(ray, t_min, t_max, hit, intersect_fn, stats);
}

bool World::intersect_bruteforce(const Ray& ray, double t_min, double t_max, Hit& hit,
                                 TriangleIntersectFn intersect_fn, RenderStats* stats) const {
    bool found = false;
    double closest = t_max;

    // Baseline: test every triangle in the scene directly.
    // Brute force tightens the upper bound after each hit; the function pointer
    // stays the same for all triangles and avoids algorithm selection in this loop.
    for (std::size_t i = 0; i < triangles_.size(); ++i) {
        if (stats) stats->triangle_tests.fetch_add(1, std::memory_order_relaxed);
        double t = 0.0, u = 0.0, v = 0.0;
        if ((triangles_[i].*intersect_fn)(ray, t_min, closest, t, u, v)) {
            found = true;
            closest = t;
            hit = {t, u, v, i};
        }
    }
    return found;
}

int World::intersect_packet(const RayPacket4& packet, double t_min, double t_max,
                            Hit (&hits)[4], TriangleIntersectFn intersect_fn,
                            RenderStats* stats) const {
    if (intersect_fn != &Triangle::intersect_moeller) {
        int mask = 0;
        for (int lane=0; lane<4; ++lane)
            if (intersect(packet.ray(lane),t_min,t_max,hits[lane],intersect_fn,stats)) mask |= 1<<lane;
        return mask;
    }
    if (kdtree_) {
        int mask = 0;
        for (int lane=0; lane<4; ++lane) {
            if (intersect_kdtree(packet.ray(lane),t_min,t_max,hits[lane],intersect_fn,stats)) mask |= 1<<lane;
        }
        return mask;
    }
    int mask = 0;
    double closest[4] = {t_max,t_max,t_max,t_max};
    for (std::size_t i=0; i<triangles_.size(); ++i) {
        double t[4], u[4], v[4];
        if (stats) stats->triangle_tests.fetch_add(4,std::memory_order_relaxed);
        const int candidates = triangles_[i].intersect_moeller_packet(packet,t_min,t_max,t,u,v);
        for (int lane=0; lane<4; ++lane) if ((candidates & (1<<lane)) && t[lane] <= closest[lane]) {
            closest[lane] = t[lane]; hits[lane] = {t[lane],u[lane],v[lane],i}; mask |= 1<<lane;
        }
    }
    return mask;
}

Vector3 World::bounds_min() const {
    Vector3 result{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    for (const auto& tri : triangles_) for (const auto& p : {tri.a, tri.b, tri.c}) {
        result.x = std::min(result.x,p.x); result.y = std::min(result.y,p.y); result.z = std::min(result.z,p.z);
    }
    return result;
}

Vector3 World::bounds_max() const {
    Vector3 result{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    for (const auto& tri : triangles_) for (const auto& p : {tri.a, tri.b, tri.c}) {
        result.x = std::max(result.x,p.x); result.y = std::max(result.y,p.y); result.z = std::max(result.z,p.z);
    }
    return result;
}
