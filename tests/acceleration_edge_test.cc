#include "geometry/aabb.h"
#include "geometry/kdtree.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace {
Triangle triangle_at_x(double x) {
    return {{x,0,0},{x+1,0,0},{x,1,0}};
}
}

// Prüft, dass NaN- und Unendlichkeitswerte nicht als gültige Box-Treffer gelten.
TEST(AABBIntersection, RejectsNonFiniteRays) {
    const AABB box{{0,0,0},{1,1,1}};
    const double infinity = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();

    EXPECT_FALSE(box.intersect({{nan,0.5,0.5},{1,0,0}},0.0,1.0));
    EXPECT_FALSE(box.intersect({{0.5,0.5,0.5},{infinity,0,0}},0.0,1.0));
    EXPECT_FALSE(box.intersect({{0.5,0.5,0.5},{1,0,0}},nan,1.0));
    EXPECT_FALSE(box.intersect({{0.5,0.5,0.5},{1,0,0}},0.0,nan));
}

// Prüft, dass Treffer genau auf dem Eintritts- oder Austrittspunkt erhalten bleiben.
TEST(AABBIntersection, IncludesExactEntryAndExitBoundaries) {
    const AABB box{{0,0,0},{1,1,1}};

    EXPECT_TRUE(box.intersect({{-1,0.5,0.5},{1,0,0}},1.0,1.0));
    EXPECT_TRUE(box.intersect({{-1,0.5,0.5},{1,0,0}},1.0,2.0));
    EXPECT_TRUE(box.intersect({{2,0.5,0.5},{-1,0,0}},1.0,2.0));
    EXPECT_FALSE(box.intersect({{-1,0.5,0.5},{1,0,0}},1.000001,2.0));
}

// Prüft Median-Split, Schwerpunktkoordinaten und den Achsenwechsel von X nach Y.
TEST(KDTreeConstruction, UsesCentroidMedianAndCyclesFromRootAxis) {
    const std::vector<Triangle> triangles{
        triangle_at_x(0.0), triangle_at_x(10.0),
        triangle_at_x(20.0), triangle_at_x(30.0)};
    const KDTree tree(triangles,1,20);

    ASSERT_NE(tree.root(),nullptr);
    EXPECT_EQ(tree.root()->split_axis,0);
    EXPECT_DOUBLE_EQ(tree.root()->split_value,20.0 + 1.0/3.0);
    ASSERT_NE(tree.root()->left,nullptr);
    ASSERT_NE(tree.root()->right,nullptr);
    EXPECT_EQ(tree.root()->left->split_axis,1);
    EXPECT_EQ(tree.root()->right->split_axis,1);
}

// Prüft, dass ein verfehlter Baum die zuvor gespeicherten Trefferwerte nicht verändert.
TEST(KDTreeTraversal, PreservesHitRecordOnMiss) {
    const KDTree tree({triangle_at_x(0.0)},1,20);
    Hit hit{7.5,0.25,0.5,42};

    EXPECT_FALSE(tree.hit({{5,5,1},{0,0,-1}},0.0,10.0,hit));
    EXPECT_DOUBLE_EQ(hit.t,7.5);
    EXPECT_DOUBLE_EQ(hit.u,0.25);
    EXPECT_DOUBLE_EQ(hit.v,0.5);
    EXPECT_EQ(hit.triangle_index,42u);
}

// Prüft, dass AABB-Pruning entfernte Dreiecke von tatsächlichen Tests ausschließt.
TEST(KDTreeTraversal, CountsOnlyTrianglesInIntersectedLeaves) {
    std::vector<Triangle> triangles;
    for (int i = 0; i < 32; ++i) triangles.push_back(triangle_at_x(i * 10.0));
    const KDTree tree(triangles,1,20);
    RenderStats stats;
    Hit hit;

    ASSERT_TRUE(tree.hit({{0.25,0.25,1},{0,0,-1}},0.0,10.0,hit,
                         &Triangle::intersect_badouel,&stats));
    EXPECT_LT(stats.triangle_tests.load(),triangles.size());
    EXPECT_GT(stats.aabb_tests.load(),0u);
    EXPECT_EQ(hit.triangle_index,0u);
}

// Prüft, dass Badouel und Möller-Trumbore im k-d-Baum denselben Treffer liefern.
TEST(KDTreeTraversal, UsesTheSameResultForBothIntersectionMethods) {
    const std::vector<Triangle> triangles{
        triangle_at_x(-2.0), triangle_at_x(0.0), triangle_at_x(2.0)};
    const KDTree tree(triangles,1,20);
    const Ray ray{{0.25,0.25,3},{0,0,-1}};
    Hit badouel_hit, moeller_hit;

    ASSERT_TRUE(tree.hit(ray,0.0,10.0,badouel_hit,
                         &Triangle::intersect_badouel));
    ASSERT_TRUE(tree.hit(ray,0.0,10.0,moeller_hit,
                         &Triangle::intersect_moeller));
    EXPECT_EQ(badouel_hit.triangle_index,moeller_hit.triangle_index);
    EXPECT_DOUBLE_EQ(badouel_hit.t,moeller_hit.t);
    EXPECT_DOUBLE_EQ(badouel_hit.u,moeller_hit.u);
    EXPECT_DOUBLE_EQ(badouel_hit.v,moeller_hit.v);
}
