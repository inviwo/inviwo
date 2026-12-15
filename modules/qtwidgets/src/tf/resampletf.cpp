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

#include <modules/qtwidgets/tf/resampletf.h>

#include <inviwo/core/io/serialization/serializer.h>
#include <inviwo/core/io/serialization/deserializer.h>

#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/tf/tfutils.h>

#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QCheckBox>
#include <QButtonGroup>
#include <QRadioButton>
#include <QComboBox>

#include <limits>
#include <random>

namespace inviwo {

void ResampleTF::State::serialize(Serializer& s) const {
    s.serialize("source", source);
    s.serialize("dstMode", dstMode);
    s.serialize("srcRange", srcRange);
    s.serialize("dstRange", dstRange);
    if (alphaRange.has_value()) s.serialize("alphaRange", *alphaRange);
    s.serialize("steps", steps);
    s.serialize("type", type);
    s.serialize("coverage", coverage);
    if (zero.has_value()) s.serialize("zero", *zero);
    s.serialize("seed", seed);
}
void ResampleTF::State::deserialize(Deserializer& d) {
    d.deserialize("source", source);
    d.deserialize("dstMode", dstMode);
    d.deserialize("srcRange", srcRange);
    d.deserialize("dstRange", dstRange);
    if (d.hasElement("alphaRange")) {
        alphaRange.emplace();
        d.deserialize("alphaRange", *alphaRange);
    } else {
        alphaRange.reset();
    }
    d.deserialize("steps", steps);
    d.deserialize("type", type);
    d.deserialize("coverage", coverage);
    if (d.hasElement("zero")) {
        zero.emplace();
        d.deserialize("zero", *zero);
    } else {
        zero.reset();
    }
    d.deserialize("seed", seed);
}

ResampleTF::ResampleTF(TransferFunctionProperty& destination, QWidget* parent)
    : ResampleTF{State{
                     .source = destination.get(),
                     .dstMode = destination.get().getMode(),
                     .srcRange = destination.get().getRange(),
                     .dstRange = destination.get().getRange(),
                 },
                 destination, parent} {}

ResampleTF::ResampleTF(State initial, TransferFunctionProperty& destination, QWidget* parent)
    : QDialog{parent}
    , state{std::move(initial)}
    , original{destination.get()}
    , destination{destination}
    , type{new QComboBox{this}}
    , mode{new QButtonGroup{this}}
    , relative{new QRadioButton{"Relative"}}
    , absolute{new QRadioButton{"Absolute"}}
    , srcStart{new NumberWidget<double>{}}
    , srcStop{new NumberWidget<double>{}}
    , dstStart{new NumberWidget<double>{}}
    , dstStop{new NumberWidget<double>{}}
    , alphaStart{new NumberWidget<double>{}}
    , alphaStop{new NumberWidget<double>{}}
    , steps{new NumberWidget<int>{}}
    , alpha{new QCheckBox{}}
    , coverage{new NumberWidget<double>{}}
    , customZero{new QCheckBox{}}
    , zero{new ColorLineEdit{}}
    , seed{new NumberWidget<int>{}} {

    for (auto t : types) {
        type->addItem(utilqt::toQString(format_as(t)));
    }

    const auto srcCb = state.source.getMode() == PrimitiveSetMode::Relative
                           ? ConstraintBehavior::Immutable
                           : ConstraintBehavior::Ignore;
    const auto dstCb = state.dstMode == PrimitiveSetMode::Relative ? ConstraintBehavior::Immutable
                                                                   : ConstraintBehavior::Ignore;

    srcStart->setMinValue(0.0, srcCb);
    srcStop->setMinValue(0.0, srcCb);
    srcStart->setMaxValue(1.0, srcCb);
    srcStop->setMaxValue(1.0, srcCb);

    dstStart->setMinValue(0.0, dstCb);
    dstStop->setMinValue(0.0, dstCb);
    dstStart->setMaxValue(1.0, dstCb);
    dstStop->setMaxValue(1.0, dstCb);

    alphaStart->setMinValue(0.0, ConstraintBehavior::Immutable);
    alphaStop->setMinValue(0.0, ConstraintBehavior::Immutable);
    alphaStart->setMaxValue(1.0, ConstraintBehavior::Immutable);
    alphaStop->setMaxValue(1.0, ConstraintBehavior::Immutable);

    coverage->setMinValue(0.0, ConstraintBehavior::Immutable);
    coverage->setMaxValue(1.0, ConstraintBehavior::Immutable);

    steps->setMinValue(1, ConstraintBehavior::Immutable);
    steps->setMaxValue(30, ConstraintBehavior::Ignore);

    seed->setMinValue(0, ConstraintBehavior::Immutable);
    seed->setMaxValue(std::numeric_limits<int>::max(), ConstraintBehavior::Ignore);

    srcStart->setValue(state.srcRange.x);
    srcStop->setValue(state.srcRange.y);
    dstStart->setValue(state.dstRange.x);
    dstStop->setValue(state.dstRange.y);
    alphaStart->setValue(state.alphaRange.value_or(dvec2{0.0, 1.0}).x);
    alphaStop->setValue(state.alphaRange.value_or(dvec2{0.0, 1.0}).y);

    srcStart->setIncrement(0.01);
    srcStop->setIncrement(0.01);
    dstStart->setIncrement(0.01);
    dstStop->setIncrement(0.01);
    alphaStart->setIncrement(0.01);
    alphaStop->setIncrement(0.01);

    type->setCurrentIndex(std::to_underlying(state.type));
    relative->setChecked(state.dstMode == PrimitiveSetMode::Relative);
    steps->setValue(state.steps);
    alpha->setChecked(state.alphaRange.has_value());
    coverage->setValue(state.coverage);
    customZero->setChecked(state.zero.has_value());
    zero->setColor(state.zero.value_or(vec4{0.0}), ColorLineEdit::ColorRepresentation::Hexadecimal);
    seed->setValue(state.seed);

    setWindowTitle("Resample TF");
    auto* layout = new QGridLayout(this);
    const auto space = utilqt::emToPx(this, 15.0 / 9.0);
    layout->setContentsMargins(space, space, space, space);

    const auto addRow = [&](std::string_view label, auto... items) {
        constexpr int count = sizeof...(items);
        const auto row = layout->rowCount();
        layout->addWidget(new QLabel(utilqt::toQString(label)), row, 0, 1, 1, Qt::AlignRight);
        auto add = [&, col = 1](auto item) mutable {
            const int span = col == count ? 3 - col : 1;
            layout->addWidget(item, row, col++, 1, span);
        };
        (add(items), ...);
    };
    addRow("Sample Type", type);
    addRow("Destination Mode", relative, absolute);
    addRow("Source Range", srcStart, srcStop);
    addRow("Destination Range", dstStart, dstStop);
    addRow("Override alpha", alpha);
    addRow("Alpha Range", alphaStart, alphaStop);
    addRow("Number of Samples", steps);
    addRow("Coverage", coverage);
    addRow("Custom Zero", customZero);
    addRow("Zero Color", zero);
    addRow("Random Seed", seed);

    auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttonBox, layout->rowCount(), 0, 1, 3, Qt::AlignRight);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &ResampleTF::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &ResampleTF::reject);

    connect(relative, &QRadioButton::toggled, this, [this]() {
        const auto cb =
            relative->isChecked() ? ConstraintBehavior::Immutable : ConstraintBehavior::Ignore;
        dstStart->setMinValue(0.0, cb);
        dstStop->setMinValue(0.0, cb);
        dstStart->setMaxValue(1.0, cb);
        dstStop->setMaxValue(1.0, cb);
    });

    connect(type, &QComboBox::currentIndexChanged, this, &ResampleTF::process);
    connect(srcStart, &NumberWidget<double>::valueChanged, this, &ResampleTF::process);
    connect(srcStop, &NumberWidget<double>::valueChanged, this, &ResampleTF::process);
    connect(dstStart, &NumberWidget<double>::valueChanged, this, &ResampleTF::process);
    connect(dstStop, &NumberWidget<double>::valueChanged, this, &ResampleTF::process);
    connect(alphaStart, &NumberWidget<double>::valueChanged, this, &ResampleTF::process);
    connect(alphaStop, &NumberWidget<double>::valueChanged, this, &ResampleTF::process);
    connect(steps, &NumberWidget<int>::valueChanged, this, &ResampleTF::process);
    connect(alpha, &QCheckBox::toggled, this, &ResampleTF::process);
    connect(coverage, &NumberWidget<double>::valueChanged, this, &ResampleTF::process);
    connect(customZero, &QCheckBox::toggled, this, &ResampleTF::process);
    connect(zero, &ColorLineEdit::colorChanged, this, &ResampleTF::process);
    connect(seed, &NumberWidget<int>::valueChanged, this, &ResampleTF::process);
    connect(relative, &QRadioButton::toggled, this, &ResampleTF::process);
}

TransferFunction ResampleTF::resample(const State& s) {
    const auto dstRange =
        s.dstMode == PrimitiveSetMode::Relative ? glm::clamp(s.dstRange, 0.0, 1.0) : s.dstRange;

    const auto srcMap = LinearMap::from(dvec2{0.0, static_cast<double>(s.steps)}, s.srcRange);
    const auto dstMap = LinearMap::from(dvec2{0.0, static_cast<double>(s.steps)}, dstRange);

    const auto alphaMap = LinearMap::from(dvec2{0.0, static_cast<double>(s.steps)},
                                          s.alphaRange.value_or(dvec2{1.0, 1.0}));

    // Separation between adjacent primitives, expressed in sample-index units (the domain of
    // dstMap). It has to stay representable both for the indices themselves and for the mapped
    // destination positions, hence the scaling by the destination magnitude relative to its span.
    const auto eps = [&]() {
        const auto span = std::abs(dstRange.y - dstRange.x);
        const auto magnitude = std::max(std::abs(dstRange.x), std::abs(dstRange.y));
        const auto scale = span > 0.0 ? std::max(1.0, magnitude / span) : 1.0;
        return 10.0 * static_cast<double>(s.steps) * scale * std::numeric_limits<double>::epsilon();
    }();

    const auto band = [&](int i, vec4 color) {
        return std::array<TFPrimitiveData, 2>{
            {{.pos = dstMap.map(static_cast<double>(i)), .color = color},
             {.pos = dstMap.map(static_cast<double>(i + 1) - eps), .color = color}}};
    };
    const auto alternatingBand = [&](int i, vec4 color) {
        const auto coverage = std::max(s.coverage, 4.0 * eps);
        const auto zero = s.zero.value_or(vec4{vec3{color}, 0.0f});
        const auto mid = static_cast<double>(i) + 0.5;
        return std::array<TFPrimitiveData, 4>{{
            {.pos = dstMap.map(mid - coverage / 2.0), .color = zero},
            {.pos = dstMap.map(mid - coverage / 2.0 + eps), .color = color},
            {.pos = dstMap.map(mid + coverage / 2.0 - 2.0 * eps), .color = color},
            {.pos = dstMap.map(mid + coverage / 2.0 - eps), .color = zero},
        }};
    };
    const auto peak = [&](int i, vec4 color) {
        const auto coverage = std::max(s.coverage, 4.0 * eps);
        const auto zero = s.zero.value_or(vec4{vec3{color}, 0.0f});
        const auto mid = static_cast<double>(i) + 0.5;
        return std::array<TFPrimitiveData, 3>{
            {{.pos = dstMap.map(mid - coverage / 2.0), .color = zero},
             {.pos = dstMap.map(mid), .color = color},
             {.pos = dstMap.map(mid + coverage / 2.0 - eps), .color = zero}}};
    };

    auto forceAlpha = [&](double i, vec4 color) {
        if (s.alphaRange.has_value()) {
            color.a = static_cast<float>(alphaMap.map(i));
        }
        return color;
    };

    const auto points = [&]() -> std::vector<TFPrimitiveData> {
        switch (s.type) {
            using enum ResampleTF::Type;
            case Interval: {
                // Single samples evenly spaced over the range, including both endpoints
                const auto scale = s.steps > 1 ? static_cast<double>(s.steps) / (s.steps - 1) : 0.0;
                const auto offset = s.steps > 1 ? 0.0 : 0.5;
                return std::views::iota(0, s.steps) | std::views::transform([&](int v) {
                           const auto i = static_cast<double>(v) * scale + offset;
                           const auto color = forceAlpha(i, s.source.sample(srcMap.map(i)));
                           return TFPrimitiveData{.pos = dstMap.map(i), .color = color};
                       }) |
                       std::ranges::to<std::vector>();
            }
            case Bands: {
                return std::views::iota(0, s.steps) | std::views::transform([&](int v) {
                           const auto i = static_cast<double>(v) + 0.5;
                           const auto color = forceAlpha(i, s.source.sample(srcMap.map(i)));
                           return band(v, color);
                       }) |
                       std::views::join | std::ranges::to<std::vector>();
            }
            case BandsShuffle: {
                auto shuffled = std::views::iota(0, s.steps) | std::ranges::to<std::vector>();
                std::seed_seq seed{s.seed};
                std::mt19937 gen{seed};
                std::ranges::shuffle(shuffled, gen);

                return std::views::zip(shuffled, std::views::iota(0, s.steps)) |
                       std::views::transform([&](auto item) {
                           auto [srcV, dstV] = item;
                           const auto srcI = static_cast<double>(srcV) + 0.5;
                           const auto dstI = static_cast<double>(dstV) + 0.5;
                           const auto color = forceAlpha(dstI, s.source.sample(srcMap.map(srcI)));
                           return band(dstV, color);
                       }) |
                       std::views::join | std::ranges::to<std::vector>();
            }
            case AlternatingBands: {
                return std::views::iota(0, s.steps) | std::views::transform([&](int v) {
                           const auto i = static_cast<double>(v) + 0.5;
                           const auto color = forceAlpha(i, s.source.sample(srcMap.map(i)));
                           return alternatingBand(v, color);
                       }) |
                       std::views::join | std::ranges::to<std::vector>();
            }
            case Comb: {
                return std::views::iota(0, s.steps) | std::views::transform([&](int v) {
                           const auto i = static_cast<double>(v) + 0.5;
                           const auto color = forceAlpha(i, s.source.sample(srcMap.map(i)));
                           return peak(v, color);
                       }) |
                       std::views::join | std::ranges::to<std::vector>();
            }
        }
        throw Exception{"Invalid resample type"};
    }();

    return TransferFunction{points, s.dstMode};
}

void ResampleTF::process() {

    state.dstMode = relative->isChecked() ? PrimitiveSetMode::Relative : PrimitiveSetMode::Absolute;
    state.srcRange = dvec2{srcStart->getValue(), srcStop->getValue()};
    state.dstRange = dvec2{dstStart->getValue(), dstStop->getValue()};
    state.alphaRange = alpha->isChecked() ? dvec2{alphaStart->getValue(), alphaStop->getValue()}
                                          : std::optional<dvec2>{};
    state.steps = steps->getValue();
    state.type = static_cast<Type>(type->currentIndex());
    state.coverage = coverage->getValue();
    state.zero = customZero->isChecked() ? vec4{zero->getColor()} : std::optional<vec4>{};
    state.seed = seed->getValue();

    util::exceptionGuard([&]() { destination.set(resample(state)); });
}

auto ResampleTF::load(const TransferFunctionProperty& tf) -> std::optional<State> {
    if (const auto* meta = tf.getMetaData<MetaDataType<std::pmr::string>>("ResampleState")) {
        Deserializer deserializer(meta->get(), std::filesystem::path{}, "ResampleState");
        State state{};
        state.deserialize(deserializer);
        return state;
    } else {
        return std::nullopt;
    }
}
void ResampleTF::save(const State& state, TransferFunctionProperty& tf) {
    Serializer serializer(std::filesystem::path{}, "ResampleState", 0);
    state.serialize(serializer);
    auto* meta = tf.createMetaData<MetaDataType<std::pmr::string>>("ResampleState");
    meta->get().clear();
    serializer.write(meta->get());
}

void ResampleTF::open() {
    ResampleTF::process();
    QDialog::open();
}
int ResampleTF::exec() {
    ResampleTF::process();
    return QDialog::exec();
}
void ResampleTF::accept() {
    save(state, destination);
    QDialog::accept();
}
void ResampleTF::reject() {
    destination.set(original);
    QDialog::reject();
}

}  // namespace inviwo
