/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2026 Inviwo Foundation
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *********************************************************************************/

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <inviwo/core/algorithm/optimaltransport.h>
#include <inviwo/core/datastructures/tfprimitive.h>
#include <inviwo/core/datastructures/transferfunction.h>

#include <cmath>
#include <numeric>
#include <algorithm>

namespace inviwo {

namespace {

using TF = std::vector<TFPrimitiveData>;

// Helper: compute total alpha mass of a piecewise-linear TF via trapezoidal integration.
double totalMass(std::span<const TFPrimitiveData> tf) {
    if (tf.size() < 2) return 0.0;
    double mass = 0.0;
    for (std::size_t i = 1; i < tf.size(); ++i) {
        const double dx = tf[i].pos - tf[i - 1].pos;
        if (dx <= 0.0) continue;
        mass += 0.5 *
                (std::max(0.0, static_cast<double>(tf[i - 1].color.a)) +
                 std::max(0.0, static_cast<double>(tf[i].color.a))) *
                dx;
    }
    return mass;
}

// A TF that is a single spike (triangle) centered at `center` with half-width `hw`.
TF spikeTF(double center, double hw, vec4 color) {
    vec4 zero = vec4{vec3{color}, 0.0f};
    return {{.pos = center - hw, .color = zero},
            {.pos = center, .color = color},
            {.pos = center + hw, .color = zero}};
}

}  // namespace

// -------------------------------------------------------------------
// Identity tests: interpolating a TF with itself should return itself.
// -------------------------------------------------------------------

TEST(OptimalTransport, IdentityInterpolation) {
    TF tf = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.8f}},
             {.pos = 0.5, .color = vec4{0.0f, 1.0f, 0.0f, 1.0f}},
             {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.5f}}};

    auto result = algorithm::optimalTransportInterpolationUniformQ(tf, tf, 0.5);

    // The result should have the same total mass as the input.
    const double massTF = totalMass(tf);
    const double massResult = totalMass(result);
    EXPECT_NEAR(massResult, massTF, 1e-3) << "Self-interpolation should preserve total mass";
}

// -------------------------------------------------------------------
// Boundary tests: t=0 returns A, t=1 returns B.
// -------------------------------------------------------------------

TEST(OptimalTransport, BoundaryT0ReturnsA) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.0);

    // Should be identical to a.
    ASSERT_EQ(result.size(), a.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_DOUBLE_EQ(result[i].pos, a[i].pos);
        EXPECT_EQ(result[i].color, a[i].color);
    }
}

TEST(OptimalTransport, BoundaryT1ReturnsB) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 1.0);

    ASSERT_EQ(result.size(), b.size());
    for (std::size_t i = 0; i < b.size(); ++i) {
        EXPECT_DOUBLE_EQ(result[i].pos, b[i].pos);
        EXPECT_EQ(result[i].color, b[i].color);
    }
}

// -------------------------------------------------------------------
// Mass conservation: interpolation should conserve total alpha mass
// via linear interpolation of masses.
// -------------------------------------------------------------------

TEST(OptimalTransport, MassConservationUniform) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.5f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.5f}}};

    const double massA = totalMass(a);
    const double massB = totalMass(b);

    for (const double t : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, t);
        const double expected = (1.0 - t) * massA + t * massB;
        const double actual = totalMass(result);
        EXPECT_NEAR(actual, expected, 1e-3)
            << "Mass not conserved at t=" << t << " expected=" << expected << " actual=" << actual;
    }
}

TEST(OptimalTransport, MassConservationSpikes) {
    TF a = spikeTF(0.25, 0.1, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.75, 0.1, vec4{0.0f, 0.0f, 1.0f, 1.0f});

    const double massA = totalMass(a);
    const double massB = totalMass(b);

    for (const double t : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, t);
        const double expected = (1.0 - t) * massA + t * massB;
        const double actual = totalMass(result);
        EXPECT_NEAR(actual, expected, 1e-2) << "Mass not conserved for spikes at t=" << t;
    }
}

// -------------------------------------------------------------------
// Translation test: OT should translate a spike from one location
// to another without splitting.
// -------------------------------------------------------------------

TEST(OptimalTransport, SpikeTranslation) {
    // Two identical spikes at different positions.
    TF a = spikeTF(0.2, 0.05, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.8, 0.05, vec4{1.0f, 0.0f, 0.0f, 1.0f});

    const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);

    // At t=0.5, the spike should be centered around 0.5.
    // Find position of maximum alpha.
    double maxAlpha = 0.0;
    double maxPos = 0.0;
    for (const auto& p : result) {
        if (static_cast<double>(p.color.a) > maxAlpha) {
            maxAlpha = static_cast<double>(p.color.a);
            maxPos = p.pos;
        }
    }

    EXPECT_NEAR(maxPos, 0.5, 0.05) << "Spike center should be at 0.5 for t=0.5";
}

TEST(OptimalTransport, SpikeTranslationMonotone) {
    // The center of mass should move monotonically from A to B.
    TF a = spikeTF(0.2, 0.05, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.8, 0.05, vec4{1.0f, 0.0f, 0.0f, 1.0f});

    double prevCenter = 0.0;
    for (int step = 0; step <= 10; ++step) {
        const double t = step / 10.0;
        auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, t);

        // Compute center of mass.
        double massWeighted = 0.0;
        double mass = 0.0;
        for (std::size_t i = 1; i < result.size(); ++i) {
            const double dx = result[i].pos - result[i - 1].pos;
            if (dx <= 0.0) continue;
            const double a0 = std::max(0.0, static_cast<double>(result[i - 1].color.a));
            const double a1 = std::max(0.0, static_cast<double>(result[i].color.a));
            const double segMass = 0.5 * (a0 + a1) * dx;
            const double segCenter = 0.5 * (result[i - 1].pos + result[i].pos);
            massWeighted += segMass * segCenter;
            mass += segMass;
        }
        const double center = (mass > 1e-12) ? massWeighted / mass : 0.0;

        if (step > 0) {
            EXPECT_GE(center, prevCenter - 1e-6)
                << "Center of mass should move monotonically, failed at t=" << t;
        }
        prevCenter = center;
    }
}

// -------------------------------------------------------------------
// Symmetry test: interpolating A->B at t should equal B->A at (1-t).
// -------------------------------------------------------------------

TEST(OptimalTransport, Symmetry) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {.pos = 0.3, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 0.5, .color = vec4{1.0f, 1.0f, 0.0f, 0.5f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {.pos = 0.5, .color = vec4{0.0f, 0.0f, 1.0f, 0.8f}},
            {.pos = 0.7, .color = vec4{0.0f, 1.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    const double t = 0.3;
    auto resultAB = algorithm::optimalTransportInterpolationUniformQ(a, b, t);
    auto resultBA = algorithm::optimalTransportInterpolationUniformQ(b, a, 1.0 - t);

    // Total mass should be the same.
    const double massAB = totalMass(resultAB);
    const double massBA = totalMass(resultBA);
    EXPECT_NEAR(massAB, massBA, 1e-3) << "Symmetric interpolations should have the same total mass";
}

// -------------------------------------------------------------------
// Empty / degenerate input handling.
// -------------------------------------------------------------------

TEST(OptimalTransport, EmptyAReturnsB) {
    TF a;
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);
    ASSERT_EQ(result.size(), b.size());
}

TEST(OptimalTransport, EmptyBReturnsA) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b;

    const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);
    ASSERT_EQ(result.size(), a.size());
}

TEST(OptimalTransport, BothEmpty) {
    TF a;
    TF b;

    const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);
    EXPECT_TRUE(result.empty());
}

TEST(OptimalTransport, SinglePointTF) {
    TF a = {{.pos = 0.5, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b = {{.pos = 0.5, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    // Single-point TFs have zero mass (need at least two points for area).
    // Should fall back to linear blend or handle gracefully.
    const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);
    EXPECT_FALSE(result.empty());
}

// -------------------------------------------------------------------
// Zero alpha: if both TFs have zero alpha everywhere, result should too.
// -------------------------------------------------------------------

TEST(OptimalTransport, ZeroAlphaFallback) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);

    const double mass = totalMass(result);
    EXPECT_NEAR(mass, 0.0, 1e-12) << "Zero-alpha TFs should produce zero-alpha result";
}

// -------------------------------------------------------------------
// Non-negative alpha: the result should never have negative alpha.
// -------------------------------------------------------------------

TEST(OptimalTransport, NonNegativeAlpha) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {.pos = 0.2, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 0.4, .color = vec4{1.0f, 1.0f, 0.0f, 0.0f}},
            {.pos = 0.6, .color = vec4{0.0f, 1.0f, 0.0f, 0.8f}},
            {.pos = 1.0, .color = vec4{0.0f, 1.0f, 0.0f, 0.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {.pos = 0.5, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    for (const double t : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, t);
        for (const auto& p : result) {
            EXPECT_GE(p.color.a, 0.0f) << "Negative alpha at pos=" << p.pos << " t=" << t;
        }
    }
}

// -------------------------------------------------------------------
// Positions in [0,1]: the result positions should stay within
// the convex hull of the input domains.
// -------------------------------------------------------------------

TEST(OptimalTransport, PositionsWithinDomain) {
    TF a = {{.pos = 0.1, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 0.4, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b = {{.pos = 0.6, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 0.9, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    for (const double t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, t);
        for (const auto& p : result) {
            EXPECT_GE(p.pos, 0.1 - 1e-6) << "Position below domain min at t=" << t;
            EXPECT_LE(p.pos, 0.9 + 1e-6) << "Position above domain max at t=" << t;
        }
    }
}

// -------------------------------------------------------------------
// Monotone positions: result TF positions should be non-decreasing.
// -------------------------------------------------------------------

TEST(OptimalTransport, MonotonePositions) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {.pos = 0.3, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 0.6, .color = vec4{0.5f, 0.5f, 0.0f, 0.5f}},
            {.pos = 1.0, .color = vec4{0.0f, 1.0f, 0.0f, 0.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {.pos = 0.4, .color = vec4{0.0f, 0.0f, 1.0f, 0.8f}},
            {.pos = 0.7, .color = vec4{0.0f, 1.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    for (const double t : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, t);
        for (std::size_t i = 1; i < result.size(); ++i) {
            EXPECT_GE(result[i].pos, result[i - 1].pos - 1e-12)
                << "Non-monotone positions at index " << i << " t=" << t;
        }
    }
}

// -------------------------------------------------------------------
// Earth Mover's Distance tests.
// -------------------------------------------------------------------

TEST(OptimalTransport, EMDIdenticalIsZero) {
    TF tf = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
             {.pos = 0.5, .color = vec4{0.0f, 1.0f, 0.0f, 0.5f}},
             {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    const double d = algorithm::earthMoversDistance(tf, tf);
    EXPECT_NEAR(d, 0.0, 1e-10) << "Distance from a TF to itself should be zero";
}

TEST(OptimalTransport, EMDSymmetric) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 0.5, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b = {{.pos = 0.5, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    const double dAB = algorithm::earthMoversDistance(a, b);
    const double dBA = algorithm::earthMoversDistance(b, a);
    EXPECT_NEAR(dAB, dBA, 1e-10) << "EMD should be symmetric";
}

TEST(OptimalTransport, EMDNonNegative) {
    TF a = spikeTF(0.3, 0.1, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.7, 0.1, vec4{0.0f, 0.0f, 1.0f, 1.0f});

    const double d = algorithm::earthMoversDistance(a, b);
    EXPECT_GE(d, 0.0) << "EMD should be non-negative";
}

TEST(OptimalTransport, EMDTriangleInequality) {
    TF a = spikeTF(0.2, 0.05, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.5, 0.05, vec4{0.0f, 1.0f, 0.0f, 1.0f});
    TF c = spikeTF(0.8, 0.05, vec4{0.0f, 0.0f, 1.0f, 1.0f});

    const double dAB = algorithm::earthMoversDistance(a, b);
    const double dBC = algorithm::earthMoversDistance(b, c);
    const double dAC = algorithm::earthMoversDistance(a, c);

    EXPECT_LE(dAC, dAB + dBC + 1e-6) << "EMD should satisfy triangle inequality";
}

TEST(OptimalTransport, EMDTranslatedSpikes) {
    // Two uniform-mass spikes separated by distance d should have EMD = d.
    // Spike: triangle with half-width 0.05, peak alpha 1.0.
    // Mass = 0.5 * 1.0 * 0.1 = 0.05 per spike.
    // After normalization (both have equal mass), the Wasserstein-1 distance
    // equals the separation between the centers.
    TF a = spikeTF(0.3, 0.05, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.7, 0.05, vec4{1.0f, 0.0f, 0.0f, 1.0f});

    const double d = algorithm::earthMoversDistance(a, b);
    // Expected: 0.4 (distance between centers).
    EXPECT_NEAR(d, 0.4, 0.02) << "EMD of translated identical spikes should equal separation";
}

TEST(OptimalTransport, EMDEmptyInput) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b;

    const double d = algorithm::earthMoversDistance(a, b);
    EXPECT_DOUBLE_EQ(d, 0.0) << "EMD with empty input should be 0";
}

// -------------------------------------------------------------------
// Color interpolation: at t=0.5 between red and blue uniform TFs,
// color should be a blend.
// -------------------------------------------------------------------

TEST(OptimalTransport, ColorInterpolation) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);

    // Check that result colors are approximately purple (0.5, 0, 0.5).
    for (const auto& p : result) {
        if (p.color.a > 0.1f) {
            EXPECT_NEAR(p.color.r, 0.5f, 0.1f) << "Red channel should be ~0.5 at pos=" << p.pos;
            EXPECT_NEAR(p.color.b, 0.5f, 0.1f) << "Blue channel should be ~0.5 at pos=" << p.pos;
        }
    }
}

// -------------------------------------------------------------------
// Continuity: small changes in t should produce small changes in mass
// distribution (no sudden jumps).
// -------------------------------------------------------------------

TEST(OptimalTransport, ContinuityInT) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {.pos = 0.2, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 0.4, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {.pos = 0.6, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {.pos = 0.8, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    const int steps = 20;
    double prevMass = totalMass(a);

    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, t);
        const double mass = totalMass(result);

        // Mass should change smoothly (bounded by total mass difference / steps + tolerance).
        const double maxMassDelta = std::abs(totalMass(b) - totalMass(a)) / steps + 0.05;
        EXPECT_NEAR(mass, prevMass, maxMassDelta)
            << "Mass changed too abruptly between steps at t=" << t;
        prevMass = mass;
    }
}

// -------------------------------------------------------------------
// Unsorted input: the algorithm should handle unordered TF points.
// -------------------------------------------------------------------

TEST(OptimalTransport, UnsortedInput) {
    TF a = {{.pos = 0.5, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.2f}}};
    TF aSorted = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
                  {.pos = 0.5, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
                  {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.2f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.8f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.8f}}};

    auto result1 = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);
    auto result2 = algorithm::optimalTransportInterpolationUniformQ(aSorted, b, 0.5);

    // Both should produce the same total mass.
    EXPECT_NEAR(totalMass(result1), totalMass(result2), 1e-6)
        << "Unsorted and sorted input should produce equivalent results";
}

// -------------------------------------------------------------------
// Samples per segment parameter: more samples should not change mass.
// -------------------------------------------------------------------
TEST(OptimalTransport, SamplesPerSegmentMass) {
    TF a = {{0.0, vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {0.3, vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {0.6, vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {1.0, vec4{1.0f, 0.0f, 0.0f, 0.0f}}};
    TF b = {{0.0, vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {0.4, vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {0.7, vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {1.0, vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {.pos = 0.3, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 0.6, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 0.0f}}};
    TF b = {{.pos = 0.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {.pos = 0.4, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {.pos = 0.7, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    auto result4 = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5, 4);
    auto result32 = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5, 32);
    auto result64 = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5, 64);

    const double mass4 = totalMass(result4);
    const double mass32 = totalMass(result32);
    const double mass64 = totalMass(result64);

    const double expected = 0.5 * totalMass(a) + 0.5 * totalMass(b);

    EXPECT_NEAR(mass4, expected, 0.06) << "Mass with 4 samples/segment";
    EXPECT_NEAR(mass32, expected, 0.03) << "Mass with 32 samples/segment";
    EXPECT_NEAR(mass64, expected, 0.02) << "Mass with 64 samples/segment";
}

TEST(OptimalTransport, UniformQExactMatchesUniformQQuantileGrid) {
    const auto secant = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5, 16);
    const auto exact = algorithm::optimalTransportInterpolationUniformQExact(a, b, 0.5, 16);



}

    EXPECT_EQ(secant.size(), exact.size());
    for (std::size_t i = 0; i < secant.size(); ++i) {
        EXPECT_NEAR(secant[i].pos, exact[i].pos, 1e-9);
    }
}
TEST(OptimalTransport, EvaluateInterpolatedAlphaClampsOutsideSupport) {
    TF a = {{0.25, vec4{1.0f, 0.0f, 0.0f, 0.9f}}, {0.75, vec4{1.0f, 0.0f, 0.0f, 0.1f}}};
    TF b = {{0.35, vec4{1.0f, 0.0f, 0.0f, 0.2f}}, {0.65, vec4{1.0f, 0.0f, 0.0f, 0.8f}}};
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, 0.0, 0.0), 0.9, 1e-6);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, 1.0, 0.0), 0.2, 1e-6);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, 0.0, 1.0), 0.1, 1e-6);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, 1.0, 1.0), 0.8, 1e-6);

    constexpr double t = 0.5;
    const double leftBoundary = algorithm::evaluateInterpolatedAlpha(a, b, t, 0.0);
    const double rightBoundary = algorithm::evaluateInterpolatedAlpha(a, b, t, 1.0);

    // Exterior on [0, 1] is flat at the reconstructed opacity on each support boundary.
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, t, 0.05), leftBoundary, 1e-9);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, t, 0.95), rightBoundary, 1e-9);
    EXPECT_GT(leftBoundary, 0.01);
    EXPECT_GT(rightBoundary, 0.01);
}

TEST(OptimalTransport, ClampSupportRightBoundaryPreservesOpacity) {
    TF a = {{0.027757775, vec4{0.0f, 0.0f, 0.0f, 0.0f}},
            {0.041636664, vec4{0.03529412f, 0.03529412f, 0.03529412f, 0.0f}},
            {0.1078887, vec4{0.05490196f, 0.05490196f, 0.05490196f, 0.0f}},
            {0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.01f}},
            {0.25378102, vec4{0.62f, 0.29f, 0.08f, 0.18f}},
            {0.30132559, vec4{1.0f, 0.57f, 0.16f, 0.82f}},
            {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
            {0.67508572, vec4{0.11372549f, 0.11372549f, 0.11372549f, 0.0f}},
            {0.74351382, vec4{0.19641413f, 0.62441444f, 0.80784315f, 0.0f}}};
    TF b = {{0.027757775, vec4{0.0f, 0.0f, 0.0f, 0.0f}},
            {0.041636664, vec4{0.03529412f, 0.03529412f, 0.03529412f, 0.0f}},
            {0.1078887, vec4{0.05490196f, 0.05490196f, 0.05490196f, 0.0f}},
            {0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.0f}},
            {0.25378102, vec4{0.34117648f, 0.33180743f, 0.32111084f, 0.0f}},
            {0.30132559, vec4{0.5529412f, 0.5529412f, 0.5529412f, 0.0f}},
            {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
            {0.67508572, vec4{0.12f, 0.42f, 0.72f, 0.12f}},
            {0.74351382, vec4{0.10f, 0.68f, 1.0f, 0.86f}}};

    const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);
    const TransferFunction interpolated{result};

    EXPECT_NEAR(interpolated.sample(0.9).a, interpolated.sample(1.0).a, 1e-5);
    EXPECT_GT(interpolated.sample(1.0).a, 0.0f);
    if (std::abs(result.back().pos - 1.0) <= 1e-9) {
        ASSERT_GT(result.size(), 1);
        EXPECT_NEAR(result.back().color.a, result[result.size() - 2].color.a, 1e-5);
    }
}

TEST(OptimalTransport, ClampSupportDoesNotSaturateOpacity) {
    const TF a{{0.027757775, vec4{0.0f, 0.0f, 0.0f, 0.0f}},
               {0.041636664, vec4{0.03529412f, 0.03529412f, 0.03529412f, 0.0f}},
               {0.1078887, vec4{0.05490196f, 0.05490196f, 0.05490196f, 0.0f}},
               {0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.01f}},
               {0.30132559, vec4{1.0f, 0.57f, 0.16f, 0.82f}},
               {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
               {0.25378102, vec4{0.62f, 0.29f, 0.08f, 0.18f}},
               {0.67508572, vec4{0.11372549f, 0.11372549f, 0.11372549f, 0.0f}},
               {0.74351382, vec4{0.19641413f, 0.62441444f, 0.80784315f, 0.0f}}};
    const TF b{{0.027757775, vec4{0.0f, 0.0f, 0.0f, 0.0f}},
               {0.041636664, vec4{0.03529412f, 0.03529412f, 0.03529412f, 0.0f}},
               {0.1078887, vec4{0.05490196f, 0.05490196f, 0.05490196f, 0.0f}},
               {0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.0f}},
               {0.25378102, vec4{0.34117648f, 0.33180743f, 0.32111084f, 0.0f}},
               {0.30132559, vec4{0.5529412f, 0.5529412f, 0.5529412f, 0.0f}},
               {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
               {0.67508572, vec4{0.12f, 0.42f, 0.72f, 0.12f}},
               {0.74351382, vec4{0.10f, 0.68f, 1.0f, 0.86f}}};

    for (const auto& result : {algorithm::optimalTransportInterpolationUniformQ(a, b, 0.75),
                               algorithm::optimalTransportInterpolationUniformQExact(a, b, 0.75)}) {
        double maxAlpha = 0.0;
        for (const auto& p : result) {
            maxAlpha = std::max(maxAlpha, static_cast<double>(p.color.a));
        }
        EXPECT_LT(maxAlpha, 1.0);
    }
}

TEST(OptimalTransport, ClampToEdgeDoesNotDropRightEndpointOpacityImmediately) {
    const TF a{{0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.0f}},
               {0.25378102, vec4{0.34117648f, 0.33180743f, 0.32111084f, 0.12881356f}},
               {0.30132559, vec4{0.5529412f, 0.5529412f, 0.5529412f, 0.5084746f}},
               {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
               {0.67508572, vec4{0.11372549f, 0.11372549f, 0.11372549f, 0.0f}},
               {0.74351382, vec4{0.19641413f, 0.62441444f, 0.80784315f, 0.5762712f}}};
    const TF b{{0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.01f}},
               {0.25378102, vec4{0.62f, 0.29f, 0.08f, 0.18f}},
               {0.30132559, vec4{1.0f, 0.57f, 0.16f, 0.82f}},
               {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}}};

    const auto atStart = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.0);
    const auto justAfterStart = algorithm::optimalTransportInterpolationUniformQ(a, b, 1e-4);
    const TransferFunction start{atStart};
    const TransferFunction interpolated{justAfterStart};

    EXPECT_NEAR(start.sample(1.0).a, 0.5762712, 1e-5);
    ASSERT_DOUBLE_EQ(atStart.back().pos, a.back().pos);
    const double expectedMax = (1.0 - 1e-4) + 1e-4 * b.back().pos;
    EXPECT_NEAR(justAfterStart.back().pos, expectedMax, 1e-9);
    EXPECT_GT(justAfterStart.back().color.a, 0.5f);
    EXPECT_GT(interpolated.sample(1.0).a, 0.5f);
    EXPECT_NEAR(interpolated.sample(1.0).a, justAfterStart.back().color.a, 1e-5);

    const auto later = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.75);
    const double laterExpectedMax = 0.25 + 0.75 * b.back().pos;
    EXPECT_NEAR(later.back().pos, laterExpectedMax, 1e-9);
    EXPECT_NEAR(TransferFunction{later}.sample(1.0).a, later.back().color.a, 1e-5);
}

TEST(OptimalTransport, NonzeroRightClampShelfApproachesEndpointOpacity) {
    const TF tf2{{0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.01f}},
                 {0.25378102, vec4{0.62f, 0.29f, 0.08f, 0.18f}},
                 {0.30132559, vec4{1.0f, 0.57f, 0.16f, 0.82f}},
                 {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}}};
    const TF tf3{{0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
                 {0.67508572, vec4{0.12f, 0.42f, 0.72f, 0.12f}},
                 {0.74351382, vec4{0.10f, 0.68f, 1.0f, 0.86f}}};

    const std::vector<TF> almostEnds{
        algorithm::optimalTransportInterpolationUniformQ(tf2, tf3, 1.0 - 1e-3),
        algorithm::optimalTransportInterpolationUniformQExact(tf2, tf3, 1.0 - 1e-3),
        algorithm::optimalTransportInterpolationAdaptiveQSecant(tf2, tf3, 1.0 - 1e-3),
        algorithm::optimalTransportInterpolationAdaptiveQExact(tf2, tf3, 1.0 - 1e-3),
        algorithm::optimalTransportInterpolationOpacityOptimalQExact(tf2, tf3, 1.0 - 1e-3)};

    for (std::size_t strategy = 0; strategy < almostEnds.size(); ++strategy) {
        const auto& almostEnd = almostEnds[strategy];
        SCOPED_TRACE(strategy);
        ASSERT_FALSE(almostEnd.empty());
        const TransferFunction interpolated{almostEnd};
        EXPECT_NEAR(interpolated.sample(1.0).a, 0.86f, 1e-2);
        EXPECT_NEAR(almostEnd.back().pos, 1.0, 1e-3);
        EXPECT_NEAR(almostEnd.back().color.a, 0.86f, 1e-2);
        for (const auto& point : almostEnd) {
            EXPECT_LT(point.color.a, 0.9f) << "at position " << point.pos;
        }
    }

    for (const double t : {1.0 - 1e-3, 1.0 - 1e-4, 1.0 - 1e-5}) {
        const auto almostEnd =
            algorithm::optimalTransportInterpolationOpacityOptimalQExact(tf2, tf3, t);
        ASSERT_FALSE(almostEnd.empty());
        for (const auto& point : almostEnd) {
            EXPECT_LT(point.color.a, 0.9f) << "t=" << t << ", position=" << point.pos;
        }
        EXPECT_NEAR(almostEnd.back().color.a, t * 0.86f, 1e-3);
    }
}

TEST(OptimalTransport, ClimateTransferFunctionInterpolationKeepsOpacityInRange) {
    const TF extreme{{0.0, vec4{0.02f, 0.03f, 0.12f, 0.03f}},
                     {0.45, vec4{0.03f, 0.16f, 0.42f, 0.04f}},
                     {0.69, vec4{0.08f, 0.4f, 0.62f, 0.07f}},
                     {0.8, vec4{0.3f, 0.68f, 0.68f, 0.1f}},
                     {0.85, vec4{0.82f, 0.8f, 0.34f, 0.14f}},
                     {0.89, vec4{1.0f, 0.56f, 0.12f, 0.35f}},
                     {0.915385, vec4{1.0f, 0.22f, 0.04f, 0.95f}},
                     {0.961538, vec4{0.78f, 0.02f, 0.08f, 1.0f}},
                     {1.0, vec4{0.35f, 0.01f, 0.12f, 0.72f}}};
    const TF heatwave{{0.0, vec4{0.02f, 0.04f, 0.16f, 1.0f}},
                      {0.208846, vec4{0.03f, 0.15f, 0.4f, 1.0f}},
                      {0.350385, vec4{0.04f, 0.35f, 0.65f, 1.0f}},
                      {0.538462, vec4{0.12f, 0.62f, 0.75f, 1.0f}},
                      {0.692308, vec4{0.42f, 0.78f, 0.7f, 1.0f}},
                      {0.769231, vec4{0.94f, 0.82f, 0.34f, 1.0f}},
                      {0.831923, vec4{1.0f, 0.56f, 0.14f, 1.0f}},
                      {0.879231, vec4{0.86f, 0.12f, 0.08f, 1.0f}},
                      {0.923077, vec4{0.55f, 0.03f, 0.2f, 1.0f}},
                      {1.0, vec4{0.25f, 0.01f, 0.13f, 1.0f}}};
    const double massExtreme = totalMass(extreme);
    const double massHeatwave = totalMass(heatwave);

    for (const double t : {0.1, 0.5, 0.9}) {
        const std::vector<TF> results{
            algorithm::optimalTransportInterpolationUniformQ(extreme, heatwave, t),
            algorithm::optimalTransportInterpolationUniformQExact(extreme, heatwave, t),
            algorithm::optimalTransportInterpolationAdaptiveQSecant(extreme, heatwave, t),
            algorithm::optimalTransportInterpolationAdaptiveQExact(extreme, heatwave, t),
            algorithm::optimalTransportInterpolationOpacityOptimalQExact(extreme, heatwave, t)};

        for (std::size_t strategy = 0; strategy < results.size(); ++strategy) {
            SCOPED_TRACE(::testing::Message() << "t=" << t << ", strategy=" << strategy);
            const auto& result = results[strategy];
            ASSERT_FALSE(result.empty());
            for (const auto& point : result) {
                EXPECT_TRUE(std::isfinite(point.color.a));
                EXPECT_GE(point.color.a, 0.0f);
                EXPECT_LE(point.color.a, 1.0f);
            }
            EXPECT_NEAR(totalMass(result), (1.0 - t) * massExtreme + t * massHeatwave, 1e-3);
        }
    }
TEST(OptimalTransport, UniformQExactMatchesUniformQQuantileGrid) {
    TF a = {{0.0, vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {0.3, vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {0.6, vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {1.0, vec4{1.0f, 0.0f, 0.0f, 0.0f}}};
    TF b = {{0.0, vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {0.4, vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {0.7, vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {1.0, vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    const auto secant = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5, 16);
    const auto exact = algorithm::optimalTransportInterpolationUniformQExact(a, b, 0.5, 16);

    EXPECT_EQ(secant.size(), exact.size());
    for (std::size_t i = 0; i < secant.size(); ++i) {
        EXPECT_NEAR(secant[i].pos, exact[i].pos, 1e-9);
    }
}

TEST(OptimalTransport, EvaluateInterpolatedAlphaClampsOutsideSupport) {
    TF a = {{0.25, vec4{1.0f, 0.0f, 0.0f, 0.9f}}, {0.75, vec4{1.0f, 0.0f, 0.0f, 0.1f}}};
    TF b = {{0.35, vec4{1.0f, 0.0f, 0.0f, 0.2f}}, {0.65, vec4{1.0f, 0.0f, 0.0f, 0.8f}}};

    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, 0.0, 0.0), 0.9, 1e-6);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, 1.0, 0.0), 0.2, 1e-6);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, 0.0, 1.0), 0.1, 1e-6);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, 1.0, 1.0), 0.8, 1e-6);

    constexpr double t = 0.5;
    const double leftBoundary = algorithm::evaluateInterpolatedAlpha(a, b, t, 0.0);
    const double rightBoundary = algorithm::evaluateInterpolatedAlpha(a, b, t, 1.0);

    // Exterior on [0, 1] is flat at the reconstructed opacity on each support boundary.
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, t, 0.05), leftBoundary, 1e-9);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(a, b, t, 0.95), rightBoundary, 1e-9);
    EXPECT_GT(leftBoundary, 0.01);
    EXPECT_GT(rightBoundary, 0.01);
}

TEST(OptimalTransport, ClampSupportRightBoundaryPreservesOpacity) {
    TF a = {{0.027757775, vec4{0.0f, 0.0f, 0.0f, 0.0f}},
            {0.041636664, vec4{0.03529412f, 0.03529412f, 0.03529412f, 0.0f}},
            {0.1078887, vec4{0.05490196f, 0.05490196f, 0.05490196f, 0.0f}},
            {0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.01f}},
            {0.25378102, vec4{0.62f, 0.29f, 0.08f, 0.18f}},
            {0.30132559, vec4{1.0f, 0.57f, 0.16f, 0.82f}},
            {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
            {0.67508572, vec4{0.11372549f, 0.11372549f, 0.11372549f, 0.0f}},
            {0.74351382, vec4{0.19641413f, 0.62441444f, 0.80784315f, 0.0f}}};
    TF b = {{0.027757775, vec4{0.0f, 0.0f, 0.0f, 0.0f}},
            {0.041636664, vec4{0.03529412f, 0.03529412f, 0.03529412f, 0.0f}},
            {0.1078887, vec4{0.05490196f, 0.05490196f, 0.05490196f, 0.0f}},
            {0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.0f}},
            {0.25378102, vec4{0.34117648f, 0.33180743f, 0.32111084f, 0.0f}},
            {0.30132559, vec4{0.5529412f, 0.5529412f, 0.5529412f, 0.0f}},
            {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
            {0.67508572, vec4{0.12f, 0.42f, 0.72f, 0.12f}},
            {0.74351382, vec4{0.10f, 0.68f, 1.0f, 0.86f}}};

    const auto result = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5);
    const TransferFunction interpolated{result};

    EXPECT_NEAR(interpolated.sample(0.9).a, interpolated.sample(1.0).a, 1e-5);
    EXPECT_GT(interpolated.sample(1.0).a, 0.0f);
    if (std::abs(result.back().pos - 1.0) <= 1e-9) {
        ASSERT_GT(result.size(), 1);
        EXPECT_NEAR(result.back().color.a, result[result.size() - 2].color.a, 1e-5);
    }
}

TEST(OptimalTransport, ClampSupportDoesNotSaturateOpacity) {
    const TF a{{0.027757775, vec4{0.0f, 0.0f, 0.0f, 0.0f}},
               {0.041636664, vec4{0.03529412f, 0.03529412f, 0.03529412f, 0.0f}},
               {0.1078887, vec4{0.05490196f, 0.05490196f, 0.05490196f, 0.0f}},
               {0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.01f}},
               {0.30132559, vec4{1.0f, 0.57f, 0.16f, 0.82f}},
               {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
               {0.25378102, vec4{0.62f, 0.29f, 0.08f, 0.18f}},
               {0.67508572, vec4{0.11372549f, 0.11372549f, 0.11372549f, 0.0f}},
               {0.74351382, vec4{0.19641413f, 0.62441444f, 0.80784315f, 0.0f}}};
    const TF b{{0.027757775, vec4{0.0f, 0.0f, 0.0f, 0.0f}},
               {0.041636664, vec4{0.03529412f, 0.03529412f, 0.03529412f, 0.0f}},
               {0.1078887, vec4{0.05490196f, 0.05490196f, 0.05490196f, 0.0f}},
               {0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.0f}},
               {0.25378102, vec4{0.34117648f, 0.33180743f, 0.32111084f, 0.0f}},
               {0.30132559, vec4{0.5529412f, 0.5529412f, 0.5529412f, 0.0f}},
               {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
               {0.67508572, vec4{0.12f, 0.42f, 0.72f, 0.12f}},
               {0.74351382, vec4{0.10f, 0.68f, 1.0f, 0.86f}}};

    for (const auto& result : {algorithm::optimalTransportInterpolationUniformQ(a, b, 0.75),
                               algorithm::optimalTransportInterpolationUniformQExact(a, b, 0.75)}) {
        double maxAlpha = 0.0;
        for (const auto& p : result) {
            maxAlpha = std::max(maxAlpha, static_cast<double>(p.color.a));
        }
        EXPECT_LT(maxAlpha, 1.0);
    }
}

TEST(OptimalTransport, ClampToEdgeDoesNotDropRightEndpointOpacityImmediately) {
    const TF a{{0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.0f}},
               {0.25378102, vec4{0.34117648f, 0.33180743f, 0.32111084f, 0.12881356f}},
               {0.30132559, vec4{0.5529412f, 0.5529412f, 0.5529412f, 0.5084746f}},
               {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
               {0.67508572, vec4{0.11372549f, 0.11372549f, 0.11372549f, 0.0f}},
               {0.74351382, vec4{0.19641413f, 0.62441444f, 0.80784315f, 0.5762712f}}};
    const TF b{{0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.01f}},
               {0.25378102, vec4{0.62f, 0.29f, 0.08f, 0.18f}},
               {0.30132559, vec4{1.0f, 0.57f, 0.16f, 0.82f}},
               {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}}};

    const auto atStart = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.0);
    const auto justAfterStart = algorithm::optimalTransportInterpolationUniformQ(a, b, 1e-4);
    const TransferFunction start{atStart};
    const TransferFunction interpolated{justAfterStart};

    EXPECT_NEAR(start.sample(1.0).a, 0.5762712, 1e-5);
    ASSERT_DOUBLE_EQ(atStart.back().pos, a.back().pos);
    const double expectedMax = (1.0 - 1e-4) + 1e-4 * b.back().pos;
    EXPECT_NEAR(justAfterStart.back().pos, expectedMax, 1e-9);
    EXPECT_GT(justAfterStart.back().color.a, 0.5f);
    EXPECT_GT(interpolated.sample(1.0).a, 0.5f);
    EXPECT_NEAR(interpolated.sample(1.0).a, justAfterStart.back().color.a, 1e-5);

    const auto later = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.75);
    const double laterExpectedMax = 0.25 + 0.75 * b.back().pos;
    EXPECT_NEAR(later.back().pos, laterExpectedMax, 1e-9);
    EXPECT_NEAR(TransferFunction{later}.sample(1.0).a, later.back().color.a, 1e-5);
}

TEST(OptimalTransport, NonzeroRightClampShelfApproachesEndpointOpacity) {
    const TF tf2{{0.14599018, vec4{0.08627451f, 0.08627451f, 0.08627451f, 0.01f}},
                 {0.25378102, vec4{0.62f, 0.29f, 0.08f, 0.18f}},
                 {0.30132559, vec4{1.0f, 0.57f, 0.16f, 0.82f}},
                 {0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}}};
    const TF tf3{{0.41459855, vec4{0.098108366f, 0.098108366f, 0.098108366f, 0.0f}},
                 {0.67508572, vec4{0.12f, 0.42f, 0.72f, 0.12f}},
                 {0.74351382, vec4{0.10f, 0.68f, 1.0f, 0.86f}}};

    const std::vector<TF> almostEnds{
        algorithm::optimalTransportInterpolationUniformQ(tf2, tf3, 1.0 - 1e-3),
        algorithm::optimalTransportInterpolationUniformQExact(tf2, tf3, 1.0 - 1e-3),
        algorithm::optimalTransportInterpolationAdaptiveQSecant(tf2, tf3, 1.0 - 1e-3),
        algorithm::optimalTransportInterpolationAdaptiveQExact(tf2, tf3, 1.0 - 1e-3),
        algorithm::optimalTransportInterpolationOpacityOptimalQExact(tf2, tf3, 1.0 - 1e-3)};

    for (std::size_t strategy = 0; strategy < almostEnds.size(); ++strategy) {
        const auto& almostEnd = almostEnds[strategy];
        SCOPED_TRACE(strategy);
        ASSERT_FALSE(almostEnd.empty());
        const TransferFunction interpolated{almostEnd};
        EXPECT_NEAR(interpolated.sample(1.0).a, 0.86f, 1e-2);
        EXPECT_NEAR(almostEnd.back().pos, 1.0, 1e-3);
        EXPECT_NEAR(almostEnd.back().color.a, 0.86f, 1e-2);
        for (const auto& point : almostEnd) {
            EXPECT_LT(point.color.a, 0.9f) << "at position " << point.pos;
        }
    }

    for (const double t : {1.0 - 1e-3, 1.0 - 1e-4, 1.0 - 1e-5}) {
        const auto almostEnd =
            algorithm::optimalTransportInterpolationOpacityOptimalQExact(tf2, tf3, t);
        ASSERT_FALSE(almostEnd.empty());
        for (const auto& point : almostEnd) {
            EXPECT_LT(point.color.a, 0.9f) << "t=" << t << ", position=" << point.pos;
        }
        EXPECT_NEAR(almostEnd.back().color.a, t * 0.86f, 1e-3);
    }
}

TEST(OptimalTransport, ClimateTransferFunctionInterpolationKeepsOpacityInRange) {
    const TF extreme{{0.0, vec4{0.02f, 0.03f, 0.12f, 0.03f}},
                     {0.45, vec4{0.03f, 0.16f, 0.42f, 0.04f}},
                     {0.69, vec4{0.08f, 0.4f, 0.62f, 0.07f}},
                     {0.8, vec4{0.3f, 0.68f, 0.68f, 0.1f}},
                     {0.85, vec4{0.82f, 0.8f, 0.34f, 0.14f}},
                     {0.89, vec4{1.0f, 0.56f, 0.12f, 0.35f}},
                     {0.915385, vec4{1.0f, 0.22f, 0.04f, 0.95f}},
                     {0.961538, vec4{0.78f, 0.02f, 0.08f, 1.0f}},
                     {1.0, vec4{0.35f, 0.01f, 0.12f, 0.72f}}};
    const TF heatwave{{0.0, vec4{0.02f, 0.04f, 0.16f, 1.0f}},
                      {0.208846, vec4{0.03f, 0.15f, 0.4f, 1.0f}},
                      {0.350385, vec4{0.04f, 0.35f, 0.65f, 1.0f}},
                      {0.538462, vec4{0.12f, 0.62f, 0.75f, 1.0f}},
                      {0.692308, vec4{0.42f, 0.78f, 0.7f, 1.0f}},
                      {0.769231, vec4{0.94f, 0.82f, 0.34f, 1.0f}},
                      {0.831923, vec4{1.0f, 0.56f, 0.14f, 1.0f}},
                      {0.879231, vec4{0.86f, 0.12f, 0.08f, 1.0f}},
                      {0.923077, vec4{0.55f, 0.03f, 0.2f, 1.0f}},
                      {1.0, vec4{0.25f, 0.01f, 0.13f, 1.0f}}};
    const double massExtreme = totalMass(extreme);
    const double massHeatwave = totalMass(heatwave);

    for (const double t : {0.1, 0.5, 0.9}) {
        const std::vector<TF> results{
            algorithm::optimalTransportInterpolationUniformQ(extreme, heatwave, t),
            algorithm::optimalTransportInterpolationUniformQExact(extreme, heatwave, t),
            algorithm::optimalTransportInterpolationAdaptiveQSecant(extreme, heatwave, t),
            algorithm::optimalTransportInterpolationAdaptiveQExact(extreme, heatwave, t),
            algorithm::optimalTransportInterpolationOpacityOptimalQExact(extreme, heatwave, t)};

        for (std::size_t strategy = 0; strategy < results.size(); ++strategy) {
            SCOPED_TRACE(::testing::Message() << "t=" << t << ", strategy=" << strategy);
            const auto& result = results[strategy];
            ASSERT_FALSE(result.empty());
            for (const auto& point : result) {
                EXPECT_TRUE(std::isfinite(point.color.a));
                EXPECT_GE(point.color.a, 0.0f);
                EXPECT_LE(point.color.a, 1.0f);
            }
            EXPECT_NEAR(totalMass(result), (1.0 - t) * massExtreme + t * massHeatwave, 1e-3);
        }
    }
}

namespace {
struct OTConf {
    static constexpr double epsilon = 2e-2;
    static constexpr size_t segments = 64;
    static constexpr int numSamples = 100;

    static const TransferFunction tfSinglePeakLeft;
    static const TransferFunction tfSinglePeakMid;
    static const TransferFunction tfSinglePeakRight;
    static const TransferFunction tfDoublePeakLeft;
    static const TransferFunction tfDoublePeakMid;
    static const TransferFunction tfDoublePeakRight;

    static void check(const TransferFunction& interpolated, const TransferFunction& reference) {
        for (int i = 0; i < OTConf::numSamples; ++i) {
            const double x = i / static_cast<double>(OTConf::numSamples - 1);
            const auto interpolatedSample = interpolated.sample(x);
            const auto refSample = reference.sample(x);
            EXPECT_NEAR(interpolatedSample.a, refSample.a, OTConf::epsilon);
            EXPECT_NEAR(interpolatedSample.r, refSample.r, OTConf::epsilon);
            EXPECT_NEAR(interpolatedSample.g, refSample.g, OTConf::epsilon);
            EXPECT_NEAR(interpolatedSample.b, refSample.b, OTConf::epsilon);
        }
    }
};

const TransferFunction OTConf::tfSinglePeakLeft{
    {{.pos = 0.1, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.2, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.3, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}}}};

const TransferFunction OTConf::tfSinglePeakMid{
    {{.pos = 0.3, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.4, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.5, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}}}};

const TransferFunction OTConf::tfSinglePeakRight{
    {{.pos = 0.5, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.6, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.7, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}}}};

const TransferFunction OTConf::tfDoublePeakLeft{
    {{.pos = 0.1, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.15, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.2, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.8, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.85, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.9, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}}}};

const TransferFunction OTConf::tfDoublePeakMid{
    {{.pos = 0.15, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.2, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.25, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.75, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.80, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.85, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}}}};

const TransferFunction OTConf::tfDoublePeakRight{
    {{.pos = 0.2, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.25, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.3, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.7, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}},
     {.pos = 0.75, .color = vec4{1.0f, 0.0f, 0.0f, 0.5f}},
     {.pos = 0.8, .color = vec4{0.0f, 0.0f, 0.0f, 0.0f}}}};

}  // namespace

TEST(OptimalTransport, TFInterpolate1PeekMidpoint) {

    const auto res = algorithm::optimalTransportInterpolationUniformQ(
        OTConf::tfSinglePeakLeft.get(), OTConf::tfSinglePeakRight.get(), 0.5, OTConf::segments);
    const TransferFunction interpolated{res};
    OTConf::check(interpolated, OTConf::tfSinglePeakMid);
}

TEST(OptimalTransport, TFInterpolate1PeekStart) {
    const auto res = algorithm::optimalTransportInterpolationUniformQ(
        OTConf::tfSinglePeakLeft.get(), OTConf::tfSinglePeakRight.get(), 0.00001, OTConf::segments);
    const TransferFunction interpolated{res};
    OTConf::check(interpolated, OTConf::tfSinglePeakLeft);
}

TEST(OptimalTransport, TFInterpolate1PeekEnd) {
    const auto res = algorithm::optimalTransportInterpolationUniformQ(
        OTConf::tfSinglePeakLeft.get(), OTConf::tfSinglePeakRight.get(), 0.99999, OTConf::segments);
    const TransferFunction interpolated{res};
    OTConf::check(interpolated, OTConf::tfSinglePeakRight);
}

TEST(OptimalTransport, TFInterpolate2PeekMid) {
    const auto res = algorithm::optimalTransportInterpolationUniformQ(
        OTConf::tfDoublePeakLeft.get(), OTConf::tfDoublePeakRight.get(), 0.5, OTConf::segments);
    const TransferFunction interpolated{res};
    OTConf::check(interpolated, OTConf::tfDoublePeakMid);
}

TEST(OptimalTransport, TFInterpolate2PeekStart) {
    const auto res = algorithm::optimalTransportInterpolationUniformQ(
        OTConf::tfDoublePeakLeft.get(), OTConf::tfDoublePeakRight.get(), 0.00001, OTConf::segments);
    const TransferFunction interpolated{res};
    OTConf::check(interpolated, OTConf::tfDoublePeakLeft);
}

TEST(OptimalTransport, TFInterpolate2PeekEnd) {
    const auto res = algorithm::optimalTransportInterpolationUniformQ(
        OTConf::tfDoublePeakLeft.get(), OTConf::tfDoublePeakRight.get(), 0.99999, OTConf::segments);
    const TransferFunction interpolated{res};
    OTConf::check(interpolated, OTConf::tfDoublePeakRight);
}

// -------------------------------------------------------------------
// Opacity-optimal q sampling (optimalTransportInterpolationOpacityOptimalQExact).
// -------------------------------------------------------------------

namespace {
// Maximum absolute deviation of the piecewise-linear interpolation result from the
// exact transported opacity alpha_t(x) = m_t / X_t'(q), sampled on a dense grid.
// Endpoints of the support are skipped because alpha is generally discontinuous there
// (the PWL output and the exact oracle can momentarily disagree at a vertex/edge).
double maxAlphaDeviation(std::span<const TFPrimitiveData> a, std::span<const TFPrimitiveData> b,
                         std::span<const TFPrimitiveData> result, double t, int samples = 400) {
    const double lo = (1.0 - t) * a.front().pos + t * b.front().pos;
    const double hi = (1.0 - t) * a.back().pos + t * b.back().pos;
    std::vector<double> xs;
    xs.reserve(static_cast<std::size_t>(samples));
    for (int i = 1; i < samples - 1; ++i) {
        xs.push_back(lo + (hi - lo) * (static_cast<double>(i) / (samples - 1)));
    }
    const auto exact = algorithm::evaluateInterpolatedAlphaGrid(a, b, t, xs);
    const TransferFunction tf{std::vector<TFPrimitiveData>(result.begin(), result.end())};
    double maxDev = 0.0;
    for (std::size_t i = 0; i < xs.size(); ++i) {
        const double approx = tf.sample(xs[i]).a;
        maxDev = std::max(maxDev, std::abs(approx - exact[i]));
    }
    return maxDev;
}
}  // namespace

TEST(OptimalTransport, OptimalSamplingIdentity) {
    TF a = spikeTF(0.5, 0.2, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    auto res = algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, a, 0.5);
    const TransferFunction interpolated{res};
    const TransferFunction reference{a};
    for (int i = 0; i < 100; ++i) {
        const double x = i / 99.0;
        EXPECT_NEAR(interpolated.sample(x).a, reference.sample(x).a, 1e-3);
    }
}

TEST(OptimalTransport, OptimalSamplingBoundaries) {
    TF a = spikeTF(0.3, 0.15, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.7, 0.15, vec4{0.0f, 0.0f, 1.0f, 1.0f});

    auto res0 = algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, b, 0.0);
    auto res1 = algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, b, 1.0);

    EXPECT_EQ(res0.size(), a.size());
    EXPECT_EQ(res1.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_NEAR(res0[i].pos, a[i].pos, 1e-9);
        EXPECT_NEAR(res0[i].color.a, a[i].color.a, 1e-6f);
    }
    for (std::size_t i = 0; i < b.size(); ++i) {
        EXPECT_NEAR(res1[i].pos, b[i].pos, 1e-9);
        EXPECT_NEAR(res1[i].color.a, b[i].color.a, 1e-6f);
    }
}

TEST(OptimalTransport, OptimalSamplingMassConservation) {
    TF a = {{0.0, vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {0.3, vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {0.6, vec4{1.0f, 0.0f, 0.0f, 0.0f}},
            {1.0, vec4{1.0f, 0.0f, 0.0f, 0.0f}}};
    TF b = {{0.0, vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {0.4, vec4{0.0f, 0.0f, 1.0f, 0.0f}},
            {0.7, vec4{0.0f, 0.0f, 1.0f, 1.0f}},
            {1.0, vec4{0.0f, 0.0f, 1.0f, 0.0f}}};

    const double t = 0.5;
    auto res = algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, b, t);

    const double expected = (1.0 - t) * totalMass(a) + t * totalMass(b);
    EXPECT_NEAR(totalMass(res), expected, 0.02);
}

TEST(OptimalTransport, OptimalSamplingMeetsTolerance) {
    // Opposite segment slopes on the merged interval produce an interior extremum of
    // X_t'(q), which is exactly where midpoint bisection is weakest. Verify the
    // error-optimal placement drives the worst opacity deviation below the requested
    // tolerance.
    TF a = spikeTF(0.25, 0.2, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.75, 0.1, vec4{0.0f, 0.0f, 1.0f, 1.0f});

    const double t = 0.5;
    const algorithm::QuantileRefinementOptions opts{
        .relativeTolerance = 1e-3,
        .maxQuantileLevels = 2048,
        .maxRefinementIterations = 256,
    };

    auto res = algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, b, t, opts);
    const double dev = maxAlphaDeviation(a, b, res, t);

    // The reconstructed opacities are exact at vertices; the residual is the chord error
    // between them. With error-driven placement it must be small in absolute opacity.
    EXPECT_LT(dev, 0.05) << "max |alpha_approx - alpha_exact| = " << dev;
}

TEST(OptimalTransport, OptimalSamplingAtLeastAsAccurateAsMidpoint) {
    // For the same control-point budget, inserting at the error maximiser should not be
    // worse than midpoint bisection on a curved (asymmetric-width) transport.
    TF a = spikeTF(0.2, 0.18, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.8, 0.06, vec4{0.0f, 0.0f, 1.0f, 1.0f});

    const double t = 0.5;
    const std::size_t budget = 24;
    const algorithm::QuantileRefinementOptions opts{
        .relativeTolerance = 1e-9,  // force refinement up to the level cap
        .maxQuantileLevels = budget,
        .maxRefinementIterations = budget,
    };

    auto resOptimal = algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, b, t, opts);
    auto resMidpoint = algorithm::optimalTransportInterpolationAdaptiveQExact(a, b, t, opts);

    const double devOptimal = maxAlphaDeviation(a, b, resOptimal, t);
    const double devMidpoint = maxAlphaDeviation(a, b, resMidpoint, t);

    // Allow a small slack for grid-sampling noise; the error-optimal placement should be
    // at least competitive with midpoint bisection at the same budget.
    EXPECT_LE(devOptimal, devMidpoint * 1.10 + 1e-6)
        << "optimal=" << devOptimal << " midpoint=" << devMidpoint;
}

TEST(OptimalTransport, OptimalSamplingNonNegativeAlpha) {
    TF a = spikeTF(0.3, 0.15, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.7, 0.15, vec4{0.0f, 0.0f, 1.0f, 1.0f});

    auto res = algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, b, 0.5);
    ASSERT_FALSE(res.empty());
    for (const auto& p : res) {
        EXPECT_GE(p.color.a, 0.0f);
    }
}

TEST(OptimalTransport, OptimalSamplingMonotonePositions) {
    TF a = spikeTF(0.3, 0.15, vec4{1.0f, 0.0f, 0.0f, 1.0f});
    TF b = spikeTF(0.7, 0.15, vec4{0.0f, 0.0f, 1.0f, 1.0f});

    auto res = algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, b, 0.5);
    ASSERT_GE(res.size(), 2u);
    for (std::size_t i = 1; i < res.size(); ++i) {
        EXPECT_GE(res[i].pos, res[i - 1].pos);
    }
}

namespace {

class FeatureTransport : public ::testing::TestWithParam<int> {
protected:
    TF interpolate(const TF& a, const TF& b, double t) const {
        switch (GetParam()) {
            case 0:
                return algorithm::optimalTransportInterpolationUniformQ(a, b, t);
            case 1:
                return algorithm::optimalTransportInterpolationUniformQExact(a, b, t);
            case 2:
                return algorithm::optimalTransportInterpolationAdaptiveQSecant(a, b, t);
            case 3:
                return algorithm::optimalTransportInterpolationAdaptiveQExact(a, b, t);
            default:
                return algorithm::optimalTransportInterpolationOpacityOptimalQExact(a, b, t);
        }
    }

    static TF join(TF a, const TF& b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    }

    void checkIndependentGroups(const TF& leftA, const TF& rightA, const TF& leftB,
                                const TF& rightB) const {
        const auto a = join(leftA, rightA);
        const auto b = join(leftB, rightB);
        for (double t : {0.25, 0.5, 0.75}) {
            const auto result = interpolate(a, b, t);
            ASSERT_FALSE(result.empty());
            const TransferFunction tf{result};
            const TransferFunction left{interpolate(leftA, leftB, t)};
            const TransferFunction right{interpolate(rightA, rightB, t)};
            const TransferFunction reverse{interpolate(b, a, 1.0 - t)};
            EXPECT_NEAR(totalMass(result), (1.0 - t) * totalMass(a) + t * totalMass(b),
                        2e-3);
            for (std::size_t i = 1; i < result.size(); ++i) {
                EXPECT_GT(result[i].pos, result[i - 1].pos);
                EXPECT_TRUE(std::isfinite(result[i].color.a));
                EXPECT_GE(result[i].color.a, 0.0f);
            }
            for (int i = 0; i <= 100; ++i) {
                const double x = i / 100.0;
                const auto actual = tf.sample(x);
                const auto expected = x < 0.5 ? left.sample(x) : right.sample(x);
                EXPECT_NEAR(actual.a, expected.a, 1e-5) << "x=" << x << " t=" << t;
                EXPECT_NEAR(actual.a, reverse.sample(x).a, 1e-5);
                if (actual.a > 1e-5f) {
                    EXPECT_NEAR(actual.r, expected.r, 1e-5);
                    EXPECT_NEAR(actual.b, expected.b, 1e-5);
                }
            }
        }
    }
};

TEST_P(FeatureTransport, OpacityChangesDoNotMixFeatures) {
    checkIndependentGroups(spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.8f}),
                           spikeTF(0.8, 0.1, vec4{0, 0, 1, 0.2f}),
                           spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.2f}),
                           spikeTF(0.8, 0.1, vec4{0, 0, 1, 0.8f}));
}

TEST_P(FeatureTransport, SplitAndMergeRightKeepLeftIndependent) {
    const auto split = join(spikeTF(0.65, 0.05, vec4{0, 0, 1, 0.8f}),
                            spikeTF(0.85, 0.05, vec4{0, 0, 1, 0.8f}));
    checkIndependentGroups(spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.4f}),
                           spikeTF(0.75, 0.15, vec4{0, 0, 1, 0.8f}),
                           spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.8f}), split);
    const auto merged = spikeTF(0.75, 0.15, vec4{0, 0, 1, 0.8f});
    for (double t : {0.25, 0.5, 0.75}) {
        const TransferFunction forward{interpolate(merged, split, t)};
        const TransferFunction reverse{interpolate(split, merged, 1.0 - t)};
        EXPECT_NEAR(forward.sample(0.75).a, 0.0f, 1e-6);
        EXPECT_NEAR(reverse.sample(0.75).a, 0.0f, 1e-6);
    }
}

TEST_P(FeatureTransport, SplitAndMergeLeftKeepRightIndependent) {
    const auto split = join(spikeTF(0.15, 0.05, vec4{1, 0, 0, 0.8f}),
                            spikeTF(0.35, 0.05, vec4{1, 0, 0, 0.8f}));
    checkIndependentGroups(spikeTF(0.25, 0.15, vec4{1, 0, 0, 0.8f}),
                           spikeTF(0.8, 0.1, vec4{0, 0, 1, 0.4f}), split,
                           spikeTF(0.8, 0.1, vec4{0, 0, 1, 0.8f}));
}

TEST_P(FeatureTransport, FeatureGroupingPrefersSpatialOverlap) {
    const auto a = join(spikeTF(0.3, 0.2, vec4{1, 0, 0, 0.8f}),
                        spikeTF(0.8, 0.1, vec4{0, 0, 1, 0.8f}));
    const auto b = join(join(spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.8f}),
                             spikeTF(0.5, 0.1, vec4{1, 0, 0, 0.8f})),
                        spikeTF(0.8, 0.1, vec4{0, 0, 1, 0.8f}));

    const TransferFunction result{interpolate(a, b, 0.5)};
    EXPECT_NEAR(result.sample(0.65).a, 0.0f, 1e-5f);
}

TEST_P(FeatureTransport, FeatureGroupingUsesMassWeightedColorToBreakOverlapTies) {
    // IoU of the two order-preserving cuts is exactly equal. The earliest cut pairs the
    // heavy red features at a modest Lab distance; the other cut pairs them with a much
    // larger Lab distance on a very small spike. An unweighted color sum keeps the earliest
    // cut, which is still red at x=0.84. Weighting by the
    // smaller mass selects the second cut: A's right triangle against only the blue spike.
    // That spike's zero delimiter is red, so the foot of the feature stays red; the blue
    // appears at the transported peak, (1-t)*0.75 + t*0.875 = 0.84375 when t=0.75.
    const vec4 red0{1.f, 0.f, 0.f, 0.f};
    const vec4 red1{1.f, 0.f, 0.f, 1.f};
    const TF a{{0.0, red0}, {0.25, red1}, {0.5, red0}, {0.75, red1}, {1.0, red0}};
    const TF b{{0.0, vec4{0.7f, 0.f, 0.f, 0.f}},
               {0.125, vec4{0.7f, 0.f, 0.f, 1.f}},
               {0.25, vec4{0.7f, 0.f, 0.f, 0.f}},
               {0.5, red1},
               {0.75, red0},
               {0.875, vec4{0.f, 0.f, 1.f, 0.05f}},
               {1.0, vec4{0.f, 0.f, 1.f, 0.f}}};

    const TransferFunction result{interpolate(a, b, 0.75)};
    const auto color = result.sample(0.84);
    EXPECT_GT(color.a, 0.02f);
    EXPECT_GT(color.b, color.r + 0.2f);
}

TEST_P(FeatureTransport, FeatureGroupingTieAttachesSurplusToTheRight) {
    // Equal IoU and equal color. The earliest cut wins, so the extra feature joins the
    // right-hand feature of the smaller list: B0 alone, then B1 with B2.
    const vec4 red0{1.f, 0.f, 0.f, 0.f};
    const vec4 red1{1.f, 0.f, 0.f, 1.f};
    const TF a{{0.0, red0}, {0.25, red1}, {0.5, red0}, {0.75, red1}, {1.0, red0}};
    const TF b{{0.0, red0}, {0.125, red1}, {0.25, red0}, {0.5, red1},
               {0.75, red0}, {0.875, red1}, {1.0, red0}};
    const TF aLeft{{0.0, red0}, {0.25, red1}, {0.5, red0}};
    const TF aRight{{0.5, red0}, {0.75, red1}, {1.0, red0}};
    const TF bLeft{{0.0, red0}, {0.125, red1}, {0.25, red0}};
    const TF bRight{{0.25, red0}, {0.5, red1}, {0.75, red0}, {0.875, red1}, {1.0, red0}};

    const TransferFunction result{interpolate(a, b, 0.5)};
    const TransferFunction left{interpolate(aLeft, bLeft, 0.5)};
    const TransferFunction right{interpolate(aRight, bRight, 0.5)};
    for (int i = 0; i <= 100; ++i) {
        const double x = i / 100.0;
        const auto expected = x < 0.375 ? left.sample(x) : right.sample(x);
        EXPECT_NEAR(result.sample(x).a, expected.a, 1e-4) << "x=" << x;
    }
}

TEST_P(FeatureTransport, MultipleSplitsAndMerges) {
    const auto left = join(spikeTF(0.15, 0.05, vec4{1, 0, 0, 0.8f}),
                           spikeTF(0.35, 0.05, vec4{1, 0, 0, 0.4f}));
    const auto right = join(spikeTF(0.65, 0.05, vec4{0, 0, 1, 0.4f}),
                            spikeTF(0.85, 0.05, vec4{0, 0, 1, 0.8f}));
    checkIndependentGroups(spikeTF(0.25, 0.15, vec4{1, 0, 0, 0.4f}),
                           spikeTF(0.75, 0.15, vec4{0, 0, 1, 0.8f}), left, right);
}

TEST_P(FeatureTransport, SharedZeroBoundarySeparatesFeatures) {
    const TF a{{0.0, vec4{1, 0, 0, 0}}, {0.2, vec4{1, 0, 0, 0.8f}},
               {0.5, vec4{0, 0, 0, 0}}, {0.8, vec4{0, 0, 1, 0.2f}},
               {1.0, vec4{0, 0, 1, 0}}};
    auto b = a;
    b[1].color.a = 0.2f;
    b[3].color.a = 0.8f;
    const TransferFunction tf{interpolate(a, b, 0.5)};
    EXPECT_FLOAT_EQ(tf.sample(0.5).a, 0.0f);
    EXPECT_NEAR(tf.sample(0.2).a, 0.5f, 0.02f);
    EXPECT_NEAR(tf.sample(0.8).a, 0.5f, 0.02f);
}

TEST_P(FeatureTransport, NonzeroOuterEndpointsRemainFeatureBoundaries) {
    const TF a{{0.15, vec4{1, 0, 0, 0.8f}}, {0.4, vec4{1, 0, 0, 0}},
               {0.6, vec4{0, 0, 1, 0}}, {0.85, vec4{0, 0, 1, 0.2f}}};
    auto b = a;
    b.front().color.a = 0.2f;
    b.back().color.a = 0.8f;
    const TransferFunction tf{interpolate(a, b, 0.5)};
    const TransferFunction left{interpolate(TF{a.begin(), a.begin() + 2},
                                            TF{b.begin(), b.begin() + 2}, 0.5)};
    const TransferFunction right{interpolate(TF{a.begin() + 2, a.end()},
                                             TF{b.begin() + 2, b.end()}, 0.5)};
    EXPECT_GT(tf.sample(0.0).a, 0.0f);
    EXPECT_NEAR(tf.sample(0.0).a, left.sample(0.0).a, 1e-5);
    EXPECT_FLOAT_EQ(tf.sample(0.5).a, 0.0f);
    EXPECT_GT(tf.sample(1.0).a, 0.0f);
    EXPECT_NEAR(tf.sample(1.0).a, right.sample(1.0).a, 1e-5);
}

TEST_P(FeatureTransport, TransparentMarginsAndUnsortedInputs) {
    auto a = join(spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.8f}),
                  spikeTF(0.8, 0.1, vec4{0, 0, 1, 0.2f}));
    auto b = a;
    b[1].color.a = 0.2f;
    b[4].color.a = 0.8f;
    const TransferFunction expected{interpolate(a, b, 0.5)};
    a.insert(a.begin(), {0.0, vec4{1, 0, 0, 0}});
    a.push_back({1.0, vec4{0, 0, 1, 0}});
    a.insert(a.begin() + 4, {0.5, vec4{0}});
    std::reverse(a.begin(), a.end());
    std::reverse(b.begin(), b.end());
    const TransferFunction actual{interpolate(a, b, 0.5)};
    for (int i = 0; i <= 100; ++i) {
        EXPECT_NEAR(actual.sample(i / 100.0).a, expected.sample(i / 100.0).a, 1e-5);
    }
}

TEST_P(FeatureTransport, DegenerateInputsAndExactEndpoints) {
    const auto a = spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.8f});
    const auto b = join(spikeTF(0.65, 0.05, vec4{0, 0, 1, 0.4f}),
                        spikeTF(0.85, 0.05, vec4{0, 0, 1, 0.8f}));
    EXPECT_EQ(interpolate(a, b, 0.0), a);
    EXPECT_EQ(interpolate(a, b, 1.0), b);
    EXPECT_TRUE(interpolate({}, {}, 0.5).empty());
    EXPECT_EQ(interpolate({}, a, 0.5), a);
    EXPECT_EQ(interpolate(a, {}, 0.5), a);
    const TF transparent{{0.0, vec4{0}}, {0.5, vec4{0}}, {1.0, vec4{0}}};
    const TransferFunction tf{interpolate(transparent, transparent, 0.5)};
    EXPECT_FLOAT_EQ(tf.sample(0.5).a, 0.0f);
}

INSTANTIATE_TEST_SUITE_P(AllInterpolators, FeatureTransport, ::testing::Values(0, 1, 2, 3, 4));

}  // namespace

TEST(OptimalTransport, FeatureAwareAlphaEvaluators) {
    TF a = spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.8f});
    const auto right = spikeTF(0.8, 0.1, vec4{0, 0, 1, 0.2f});
    a.insert(a.end(), right.begin(), right.end());
    auto b = a;
    b[1].color.a = 0.2f;
    b[4].color.a = 0.8f;
    const std::vector<double> xs{0.8, 0.5, 0.2, 0.0, 1.0};
    const auto values = algorithm::evaluateInterpolatedAlphaGrid(a, b, 0.5, xs);
    ASSERT_EQ(values.size(), xs.size());
    EXPECT_NEAR(values[0], 0.5, 1e-6);
    EXPECT_DOUBLE_EQ(values[1], 0.0);
    EXPECT_NEAR(values[2], 0.5, 1e-6);
    EXPECT_DOUBLE_EQ(values[3], 0.0);
    EXPECT_DOUBLE_EQ(values[4], 0.0);
    for (std::size_t i = 0; i < xs.size(); ++i) {
        EXPECT_DOUBLE_EQ(values[i], algorithm::evaluateInterpolatedAlpha(a, b, 0.5, xs[i]));
    }
}

TEST(OptimalTransport, FeatureAwareAlphaEvaluatorSplitsMergesAndSupport) {
    const TF leftA = spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.8f});
    const TF rightA = spikeTF(0.75, 0.15, vec4{0, 0, 1, 0.8f});
    const TF leftB = spikeTF(0.2, 0.1, vec4{1, 0, 0, 0.4f});
    TF rightB = spikeTF(0.65, 0.05, vec4{0, 0, 1, 0.8f});
    const auto rightFar = spikeTF(0.85, 0.05, vec4{0, 0, 1, 0.8f});
    rightB.insert(rightB.end(), rightFar.begin(), rightFar.end());
    TF a = leftA;
    a.insert(a.end(), rightA.begin(), rightA.end());
    TF b = leftB;
    b.insert(b.end(), rightB.begin(), rightB.end());

    const double t = 0.5;
    const double gap = algorithm::evaluateInterpolatedAlpha(a, b, t, 0.75);
    const double outsideLeft = algorithm::evaluateInterpolatedAlpha(a, b, t, 0.0);
    const double outsideRight = algorithm::evaluateInterpolatedAlpha(a, b, t, 1.0);
    const double leftPeak = algorithm::evaluateInterpolatedAlpha(a, b, t, 0.2);
    const double leftOnly = algorithm::evaluateInterpolatedAlpha(leftA, leftB, t, 0.2);
    EXPECT_DOUBLE_EQ(gap, 0.0);
    EXPECT_DOUBLE_EQ(outsideLeft, 0.0);
    EXPECT_DOUBLE_EQ(outsideRight, 0.0);
    EXPECT_NEAR(leftPeak, leftOnly, 1e-9);

    const std::vector<double> xs{0.85, 0.0, 0.75, 0.2, 1.0, 0.65};
    const auto grid = algorithm::evaluateInterpolatedAlphaGrid(a, b, t, xs);
    ASSERT_EQ(grid.size(), xs.size());
    for (std::size_t i = 0; i < xs.size(); ++i) {
        EXPECT_DOUBLE_EQ(grid[i], algorithm::evaluateInterpolatedAlpha(a, b, t, xs[i]))
            << "x=" << xs[i];
    }
    EXPECT_GT(grid[0], 0.05);
    EXPECT_DOUBLE_EQ(grid[2], 0.0);
    EXPECT_GT(grid[3], 0.05);

    const auto pwl = algorithm::optimalTransportInterpolationUniformQExact(a, b, t, 32);
    const TransferFunction tf{pwl};
    EXPECT_NEAR(tf.sample(0.75).a, 0.0f, 1e-4f);
    EXPECT_NEAR(static_cast<double>(tf.sample(0.2).a), leftOnly, 0.05);

    const TF shelfA{{0.1, vec4{1, 0, 0, 0.8f}},
                    {0.3, vec4{1, 0, 0, 0}},
                    {0.7, vec4{0, 0, 1, 0}},
                    {0.9, vec4{0, 0, 1, 0.4f}}};
    TF shelfB = shelfA;
    shelfB.front().color.a = 0.2f;
    shelfB.back().color.a = 0.8f;
    const TF shelfLeftA{shelfA.begin(), shelfA.begin() + 2};
    const TF shelfLeftB{shelfB.begin(), shelfB.begin() + 2};
    EXPECT_GT(algorithm::evaluateInterpolatedAlpha(shelfA, shelfB, t, 0.0), 0.2);
    EXPECT_DOUBLE_EQ(algorithm::evaluateInterpolatedAlpha(shelfA, shelfB, t, 0.5), 0.0);
    EXPECT_GT(algorithm::evaluateInterpolatedAlpha(shelfA, shelfB, t, 1.0), 0.2);
    EXPECT_NEAR(algorithm::evaluateInterpolatedAlpha(shelfA, shelfB, t, 0.0),
                algorithm::evaluateInterpolatedAlpha(shelfLeftA, shelfLeftB, t, 0.0), 1e-9);
}

TEST(OptimalTransport, SecantTwoKnotFeatureKeepsZeroDelimiter) {
    const TF a{{0.0, vec4{1, 0, 0, 1}},
               {0.4, vec4{1, 0, 0, 0}},
               {0.6, vec4{0, 0, 1, 0}},
               {1.0, vec4{0, 0, 1, 1}}};
    TF b = a;
    b.front().color.a = 0.5f;
    b.back().color.a = 0.5f;

    const auto secant = algorithm::optimalTransportInterpolationUniformQ(a, b, 0.5, 1);
    const auto exact = algorithm::optimalTransportInterpolationUniformQExact(a, b, 0.5, 1);
    const TransferFunction secantTf{secant};
    const TransferFunction exactTf{exact};
    EXPECT_NEAR(secantTf.sample(0.5).a, 0.0f, 1e-5f);
    EXPECT_NEAR(exactTf.sample(0.5).a, 0.0f, 1e-5f);
    EXPECT_GT(secantTf.sample(0.0).a, 0.2f);
    EXPECT_GT(secantTf.sample(1.0).a, 0.2f);
    // 0.5 * ((0.2 + 0.1) + (0.2 + 0.1)) at the two ramps.
    EXPECT_NEAR(totalMass(secant), 0.3, 0.02);
}

TEST(OptimalTransport, RefinementBudgetAppliesPerFeatureGroup) {
    // Symmetric triangles transport to a piecewise-linear opacity, so the chord error is
    // zero and refinement never runs. Peaks at different mass fractions pair a falling
    // flank with a rising one. That interval has an interior opacity extremum, and
    // midpoint refinement keeps splitting it until the level cap. The cap is per group.
    const algorithm::QuantileRefinementOptions opts{
        .relativeTolerance = 1e-12,
        .maxQuantileLevels = 8,
        .maxRefinementIterations = 32,
    };
    const auto bump = [](double left, double peak, double right, vec4 color) {
        auto zero = color;
        zero.a = 0.f;
        return TF{{left, zero}, {peak, color}, {right, zero}};
    };
    const auto transport = [&](const TF& a, const TF& b) {
        return algorithm::optimalTransportInterpolationAdaptiveQExact(a, b, 0.5, opts);
    };
    const auto one = transport(bump(0.05, 0.10, 0.40, vec4{1, 0, 0, 1}),
                               bump(0.10, 0.35, 0.45, vec4{0, 0, 1, 1}));

    auto a = bump(0.05, 0.10, 0.40, vec4{1, 0, 0, 1});
    const auto aRight = bump(0.55, 0.60, 0.90, vec4{1, 0, 0, 1});
    a.insert(a.end(), aRight.begin(), aRight.end());
    auto b = bump(0.10, 0.35, 0.45, vec4{0, 0, 1, 1});
    const auto bRight = bump(0.60, 0.85, 0.95, vec4{0, 0, 1, 1});
    b.insert(b.end(), bRight.begin(), bRight.end());
    const auto two = transport(a, b);

    EXPECT_GT(one.size(), 4u);
    EXPECT_GT(two.size(), opts.maxQuantileLevels);
    EXPECT_GT(two.size(), one.size());
}

}  // namespace inviwo
