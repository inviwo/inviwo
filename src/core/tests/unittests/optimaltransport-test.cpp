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
        auto result = algorithm::optimalTransportInterpolation(a, b, t);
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
        auto result = algorithm::optimalTransportInterpolation(a, b, t);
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

    const auto result = algorithm::optimalTransportInterpolation(a, b, 0.5);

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
        auto result = algorithm::optimalTransportInterpolation(a, b, t);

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
    auto resultAB = algorithm::optimalTransportInterpolation(a, b, t);
    auto resultBA = algorithm::optimalTransportInterpolation(b, a, 1.0 - t);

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

    const auto result = algorithm::optimalTransportInterpolation(a, b, 0.5);
    ASSERT_EQ(result.size(), b.size());
}

TEST(OptimalTransport, EmptyBReturnsA) {
    TF a = {{.pos = 0.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}},
            {.pos = 1.0, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b;

    const auto result = algorithm::optimalTransportInterpolation(a, b, 0.5);
    ASSERT_EQ(result.size(), a.size());
}

TEST(OptimalTransport, BothEmpty) {
    TF a;
    TF b;

    const auto result = algorithm::optimalTransportInterpolation(a, b, 0.5);
    EXPECT_TRUE(result.empty());
}

TEST(OptimalTransport, SinglePointTF) {
    TF a = {{.pos = 0.5, .color = vec4{1.0f, 0.0f, 0.0f, 1.0f}}};
    TF b = {{.pos = 0.5, .color = vec4{0.0f, 0.0f, 1.0f, 1.0f}}};

    // Single-point TFs have zero mass (need at least two points for area).
    // Should fall back to linear blend or handle gracefully.
    const auto result = algorithm::optimalTransportInterpolation(a, b, 0.5);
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
        const auto result = algorithm::optimalTransportInterpolation(a, b, t);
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
        const auto result = algorithm::optimalTransportInterpolation(a, b, t);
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
        auto result = algorithm::optimalTransportInterpolation(a, b, t);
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

    const auto result = algorithm::optimalTransportInterpolation(a, b, 0.5);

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
        auto result = algorithm::optimalTransportInterpolation(a, b, t);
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

}  // namespace inviwo
