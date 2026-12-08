#include "geometry/aabb.h"
#include "geometry/triangle.h"

#include <gtest/gtest.h>
#include <array>
#include <random>

TEST(AVXPacket, MatchesScalarMollerTrumbore) {
    const Triangle triangle{{0,0,0},{1,0,0},{0,1,0}};
    std::mt19937 generator(20261206);
    std::uniform_real_distribution<double> xy(-1.5,1.5);
    std::uniform_real_distribution<double> height(0.1,5.0);
    std::uniform_real_distribution<double> slope(-0.5,0.5);
    for (int batch=0; batch<5000; ++batch) {
        std::array<Ray,4> rays;
        for (auto& ray : rays) ray = {{xy(generator),xy(generator),height(generator)},
                                      {slope(generator),slope(generator),-1.0}};
        const RayPacket4 packet(rays);
        double pt[4], pu[4], pv[4];
        const int mask = triangle.intersect_moeller_packet(packet,0.0,100.0,pt,pu,pv);
        for (int lane=0; lane<4; ++lane) {
            double st=0.0,su=0.0,sv=0.0;
            const bool hit = triangle.intersect_moeller(rays[lane],0.0,100.0,st,su,sv);
            ASSERT_EQ(hit,static_cast<bool>(mask & (1<<lane))) << "batch " << batch << ", lane " << lane;
            if (hit) {
                EXPECT_NEAR(st,pt[lane],1e-12);
                EXPECT_NEAR(su,pu[lane],1e-12);
                EXPECT_NEAR(sv,pv[lane],1e-12);
            }
        }
    }
}

TEST(AVXPacket, SlabMaskMatchesScalar) {
    const AABB box{{0,0,0},{1,1,1}};
    const std::array<Ray,4> rays{{{{-1,0.5,0.5},{1,0,0}},
                                  {{2,0.5,0.5},{-1,0,0}},
                                  {{-1,2,0.5},{1,0,0}},
                                  {{0.5,0.5,2},{0,0,-1}}}};
    const RayPacket4 packet(rays);
    const int mask = box.intersect_packet(packet,0.0,10.0);
    for (int lane=0; lane<4; ++lane)
        EXPECT_EQ(box.intersect(rays[lane],0.0,10.0),static_cast<bool>(mask & (1<<lane)));
}
