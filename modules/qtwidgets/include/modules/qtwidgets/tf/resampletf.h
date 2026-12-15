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

#include <modules/qtwidgets/qtwidgetsmoduledefine.h>

#include <inviwo/core/io/serialization/serializer.h>
#include <inviwo/core/io/serialization/deserializer.h>
#include <inviwo/core/properties/transferfunctionproperty.h>

#include <modules/qtwidgets/numberwidget.h>
#include <modules/qtwidgets/properties/colorlineedit.h>

#include <inviwo/core/util/glmvec.h>

#include <QDialog>

#include <array>
#include <optional>
#include <string_view>

class QComboBox;
class QRadioButton;
class QButtonGroup;
class QCheckBox;

namespace inviwo {

struct IVW_MODULE_QTWIDGETS_API ResampleTF : QDialog {

    enum class Type : std::uint8_t { Interval, Bands, BandsShuffle, AlternatingBands, Comb };
    static constexpr auto types = std::to_array({
        Type::Interval,
        Type::Bands,
        Type::BandsShuffle,
        Type::AlternatingBands,
        Type::Comb,
    });

    struct State {
        TransferFunction source{};
        PrimitiveSetMode dstMode{PrimitiveSetMode::Relative};
        dvec2 srcRange{0.0, 1.0};
        dvec2 dstRange{0.0, 1.0};
        std::optional<dvec2> alphaRange = std::nullopt;
        int steps = 10;
        Type type = Type::Bands;
        double coverage = 0.5;
        std::optional<vec4> zero = std::nullopt;
        int seed = 0;

        void serialize(Serializer& s) const;
        void deserialize(Deserializer& d);
    };

    ResampleTF(TransferFunctionProperty& destination, QWidget* parent);

    ResampleTF(State state, TransferFunctionProperty& destination, QWidget* parent);

    static TransferFunction resample(const State& s);

    void process();

    static auto load(const TransferFunctionProperty& tf) -> std::optional<State>;
    static void save(const State& state, TransferFunctionProperty& tf);

    virtual void open() override;
    virtual int exec() override;
    virtual void accept() override;
    virtual void reject() override;
    State state;
    // Snapshot of the destination when the dialog was opened, restored on reject
    TransferFunction original;

    TransferFunctionProperty& destination;

    QComboBox* type;
    QButtonGroup* mode;
    QRadioButton* relative;
    QRadioButton* absolute;

    NumberWidget<double>* srcStart;
    NumberWidget<double>* srcStop;

    NumberWidget<double>* dstStart;
    NumberWidget<double>* dstStop;

    NumberWidget<double>* alphaStart;
    NumberWidget<double>* alphaStop;

    NumberWidget<int>* steps;
    QCheckBox* alpha;
    NumberWidget<double>* coverage;
    QCheckBox* customZero;
    ColorLineEdit* zero;
    NumberWidget<int>* seed;
};

constexpr std::string_view format_as(ResampleTF::Type t) {
    switch (t) {
        using enum ResampleTF::Type;
        case Interval:         return "Interval";
        case Bands:            return "Bands";
        case BandsShuffle:     return "Bands Shuffle";
        case AlternatingBands: return "Alternating Bands";
        case Comb:             return "Comb";
    }
    throw Exception{"Invalid enum value"};
}

}  // namespace inviwo
