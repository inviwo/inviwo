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
#pragma once

#include <modules/animation/animationmoduledefine.h>
#include <inviwo/core/algorithm/easing.h>
#include <inviwo/core/datastructures/transferfunction.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <modules/animation/datastructures/animationtime.h>
#include <modules/animation/interpolation/interpolation.h>
#include <modules/animation/datastructures/valuekeyframe.h>
#include <modules/animation/datastructures/valuekeyframesequence.h>

#include <memory>
#include <string>
#include <vector>

namespace inviwo {

class Deserializer;
class Serializer;

namespace animation {

class IVW_MODULE_ANIMATION_API TFInterpolationOptimalTransport
    : public InterpolationTyped<ValueKeyframe<TransferFunction>, TransferFunction> {
public:
    explicit TFInterpolationOptimalTransport(InviwoApplication* app = nullptr);
    TFInterpolationOptimalTransport(const TFInterpolationOptimalTransport&);
    virtual ~TFInterpolationOptimalTransport() = default;
    virtual TFInterpolationOptimalTransport* clone() const override;

    virtual std::string_view getDisplayName() const override;
    virtual std::string_view getIdentifier() const override {
        return "TFInterpolationOptimalTransport";
    }

    static std::string_view classIdentifier();
    virtual std::string_view getClassIdentifier() const override;

    virtual bool equal(const Interpolation& other) const override;

    virtual void operator()(
        const std::vector<std::unique_ptr<ValueKeyframe<TransferFunction>>>& keys, Seconds from,
        Seconds to, TransferFunction& out) const override;

    OrdinalProperty<size_t> segments;
    OrdinalProperty<double> simplify;
};

class IVW_MODULE_ANIMATION_API TFInterpolationOptimalTransportClosedForm
    : public InterpolationTyped<ValueKeyframe<TransferFunction>, TransferFunction> {
public:
    TFInterpolationOptimalTransportClosedForm(InviwoApplication* app = nullptr);
    TFInterpolationOptimalTransportClosedForm(const TFInterpolationOptimalTransportClosedForm&);
    virtual ~TFInterpolationOptimalTransportClosedForm() = default;
    virtual TFInterpolationOptimalTransportClosedForm* clone() const override;

    virtual std::string_view getDisplayName() const override;
    virtual std::string_view getIdentifier() const override {
        return "TFInterpolationOptimalTransportClosedForm";
    }

    static std::string_view classIdentifier();
    virtual std::string_view getClassIdentifier() const override;

    virtual bool equal(const Interpolation& other) const override;

    virtual void operator()(
        const std::vector<std::unique_ptr<ValueKeyframe<TransferFunction>>>& keys, Seconds from,
        Seconds to, TransferFunction& out) const override;

    OrdinalProperty<double> relativeTolerance;
    OrdinalProperty<size_t> maxQuantileLevels;
    OrdinalProperty<size_t> maxRefinementIterations;
};

class IVW_MODULE_ANIMATION_API TFInterpolationOptimalTransportOptimalSampling
    : public InterpolationTyped<ValueKeyframe<TransferFunction>, TransferFunction> {
public:
    TFInterpolationOptimalTransportOptimalSampling(InviwoApplication* app = nullptr);
    TFInterpolationOptimalTransportOptimalSampling(
        const TFInterpolationOptimalTransportOptimalSampling&);
    virtual ~TFInterpolationOptimalTransportOptimalSampling() = default;
    virtual TFInterpolationOptimalTransportOptimalSampling* clone() const override;

    virtual std::string_view getDisplayName() const override;
    virtual std::string_view getIdentifier() const override {
        return "TFInterpolationOptimalTransportOptimalSampling";
    }

    static std::string_view classIdentifier();
    virtual std::string_view getClassIdentifier() const override;

    virtual bool equal(const Interpolation& other) const override;

    virtual void operator()(
        const std::vector<std::unique_ptr<ValueKeyframe<TransferFunction>>>& keys, Seconds from,
        Seconds to, TransferFunction& out) const override;

    OrdinalProperty<double> relativeTolerance;
    OrdinalProperty<size_t> maxQuantileLevels;
    OrdinalProperty<size_t> maxRefinementIterations;
};

class IVW_MODULE_ANIMATION_API TFInterpolationBlend
    : public InterpolationTyped<ValueKeyframe<TransferFunction>, TransferFunction> {
public:
    explicit TFInterpolationBlend(InviwoApplication* app = nullptr);
    TFInterpolationBlend(const TFInterpolationBlend&);
    virtual ~TFInterpolationBlend() = default;
    virtual TFInterpolationBlend* clone() const override;

    virtual std::string_view getDisplayName() const override;
    virtual std::string_view getIdentifier() const override { return "TFInterpolationBlend"; }

    static std::string_view classIdentifier();
    virtual std::string_view getClassIdentifier() const override;

    virtual bool equal(const Interpolation& other) const override;

    virtual void operator()(
        const std::vector<std::unique_ptr<ValueKeyframe<TransferFunction>>>& keys, Seconds from,
        Seconds to, TransferFunction& out) const override;
};

namespace detail {

template <>
struct DefaultInterpolationCreator<ValueKeyframe<TransferFunction>> {
    static std::unique_ptr<TFInterpolationOptimalTransport> create() {
        return std::make_unique<TFInterpolationOptimalTransport>();
    }
};

}  // namespace detail

}  // namespace animation
}  // namespace inviwo
