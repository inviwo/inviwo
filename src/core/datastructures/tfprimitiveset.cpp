/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2018-2026 Inviwo Foundation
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

#include <inviwo/core/datastructures/tfprimitiveset.h>

#include <inviwo/core/util/zip.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/vectoroperations.h>
#include <inviwo/core/util/raiiutils.h>
#include <inviwo/core/datastructures/datamapper.h>

#include <algorithm>
#include <ranges>
#include <set>

namespace inviwo {

void TFPrimitiveSetObserver::onTFPrimitiveAdded(const TFPrimitiveSet&, TFPrimitive&) {}

void TFPrimitiveSetObserver::onTFPrimitiveRemoved(const TFPrimitiveSet&, TFPrimitive&) {}

void TFPrimitiveSetObserver::onTFPrimitiveChanged(const TFPrimitiveSet&, const TFPrimitive&) {}

void TFPrimitiveSetObserver::onTFModeChanged(const TFPrimitiveSet&, PrimitiveSetMode) {}

void TFPrimitiveSetObserver::onTFBeginBulkUpdate(const TFPrimitiveSet&) {}
void TFPrimitiveSetObserver::onTFEndBulkUpdate(const TFPrimitiveSet&) {}

void TFPrimitiveSetObservable::notifyTFPrimitiveAdded(const TFPrimitiveSet& set, TFPrimitive& p) {
    forEachObserver([&](TFPrimitiveSetObserver* o) { o->onTFPrimitiveAdded(set, p); });
}

void TFPrimitiveSetObservable::notifyTFPrimitiveRemoved(const TFPrimitiveSet& set, TFPrimitive& p) {
    forEachObserver([&](TFPrimitiveSetObserver* o) { o->onTFPrimitiveRemoved(set, p); });
}

void TFPrimitiveSetObservable::notifyTFPrimitiveChanged(const TFPrimitiveSet& set,
                                                        const TFPrimitive& p) {
    forEachObserver([&](TFPrimitiveSetObserver* o) { o->onTFPrimitiveChanged(set, p); });
}

void TFPrimitiveSetObservable::notifyTFModeChanged(const TFPrimitiveSet& set,
                                                   PrimitiveSetMode mode) {
    forEachObserver([&](TFPrimitiveSetObserver* o) { o->onTFModeChanged(set, mode); });
}

void TFPrimitiveSetObservable::notifyTFBeginBulkUpdate(const TFPrimitiveSet& set) {
    forEachObserver([&](TFPrimitiveSetObserver* o) { o->onTFBeginBulkUpdate(set); });
}
void TFPrimitiveSetObservable::notifyTFEndBulkUpdate(const TFPrimitiveSet& set) {
    forEachObserver([&](TFPrimitiveSetObserver* o) { o->onTFEndBulkUpdate(set); });
}

TFPrimitiveSet::TFPrimitiveSet(const std::vector<TFPrimitiveData>& values, PrimitiveSetMode mode)
    : mode_(mode) {
    add(values);
}

// NOLINTNEXTLINE(bugprone-copy-constructor-init)
TFPrimitiveSet::TFPrimitiveSet(const TFPrimitiveSet& rhs)
    : Serializable{rhs}, TFPrimitiveSetObservable{rhs}, TFPrimitiveObserver{}, mode_{rhs.mode_} {
    // do not copy the TFPrimitiveObserver from rhs here!

    for (const auto& v : rhs.values_) {
        add(*v);
    }
}

TFPrimitiveSet& TFPrimitiveSet::operator=(const TFPrimitiveSet& rhs) {
    if (this != &rhs) {
        Serializable::operator=(rhs);
        // do not change TFPrimitiveObserver here
        setMode(rhs.mode_);
        set(rhs.values_ | std::views::transform([](const auto& v) { return v->getData(); }));
    }
    return *this;
}

TFPrimitiveSet& TFPrimitiveSet::operator=(TFPrimitiveSet&& rhs) noexcept {
    if (this != &rhs) {
        TFPrimitiveSetObservable::operator=(std::move(rhs));
        // do not change TFPrimitiveObserver here
        setMode(rhs.mode_);
        set(rhs.values_ | std::views::transform([](const auto& v) { return v->getData(); }));
    }
    return *this;
}

void TFPrimitiveSet::setMode(PrimitiveSetMode mode) {
    if (mode_ != mode) {
        // We have to ensure that all points are in 0-1 range before changing mode
        if (mode == PrimitiveSetMode::Relative) {
            const DataMapper dm{getRange()};
            setMode(mode, dm);
        } else {
            mode_ = mode;
            notifyTFModeChanged(*this, mode_);
        }
    }
}

void TFPrimitiveSet::setMode(PrimitiveSetMode mode, const DataMapper& dm) {
    if (mode_ != mode) {

        beginBulkUpdate();
        const util::OnScopeExit endBulk{[this]() { endBulkUpdate(); }};

        if (mode == PrimitiveSetMode::Absolute) {
            // Change the mode before updating values.
            mode_ = mode;
            notifyTFModeChanged(*this, mode_);

            // The displacement of a point, newPos - oldPos, is affine in its position and
            // increasing iff the width of the value range is >= 1.0. The pivot separates the
            // points moving left from the points moving right.
            const bool increasing = dm.valueRange.y - dm.valueRange.x >= 1.0;
            const auto displacement = [&](const auto& prim) {
                return dm.mapFromNormalizedToValue(prim.getPosition()) - prim.getPosition();
            };
            const auto pivot =
                increasing
                    ? std::ranges::lower_bound(*this, 0.0, std::ranges::less{}, displacement)
                    : std::ranges::lower_bound(*this, 0.0, std::ranges::greater{}, displacement);
            const auto left = std::ranges::subrange(begin(), pivot);
            const auto right = std::ranges::subrange(pivot, end());

            const auto toValue = [&dm](TFPrimitive& prim) {
                prim.setPosition(dm.mapFromNormalizedToValue(prim.getPosition()));
            };

            if (increasing) {
                // Points left of the pivot move left and are updated in ascending order, points
                // right of the pivot move right and are updated in descending order, so that the
                // relative order of the points is preserved at every step.
                std::ranges::for_each(left, toValue);
                std::ranges::for_each(right | std::views::reverse, toValue);
            } else {
                // Points left of the pivot move right, points right of the pivot move left.
                std::ranges::for_each(left | std::views::reverse, toValue);
                std::ranges::for_each(right, toValue);
            }
        } else {

            // The displacement of a point, newPos - oldPos, is affine in its position and
            // increasing iff the width of the value range is < 1.0. The pivot separates the
            // points moving left from the points moving right.
            const bool increasing = dm.valueRange.y - dm.valueRange.x < 1.0;
            const auto displacement = [&](const auto& prim) {
                return dm.mapFromValueToNormalized(prim.getPosition()) - prim.getPosition();
            };
            const auto pivot =
                increasing
                    ? std::ranges::lower_bound(*this, 0.0, std::ranges::less{}, displacement)
                    : std::ranges::lower_bound(*this, 0.0, std::ranges::greater{}, displacement);
            const auto left = std::ranges::subrange(begin(), pivot);
            const auto right = std::ranges::subrange(pivot, end());

            auto toNormalized = [&dm](TFPrimitive& prim) {
                prim.setPosition(dm.mapFromValueToNormalized(prim.getPosition()));
            };
            // Change Values before updating the mode
            if (increasing) {
                // Points left of the pivot move left and are updated in ascending order, points
                // right of the pivot move right and are updated in descending order, so that the
                // relative order of the points is preserved at every step.
                std::ranges::for_each(left, toNormalized);
                std::ranges::for_each(right | std::views::reverse, toNormalized);
            } else {
                // Points left of the pivot move right, points right of the pivot move left.
                std::ranges::for_each(left | std::views::reverse, toNormalized);
                std::ranges::for_each(right, toNormalized);
            }

            // Clamp range to 0,1 before changing mode, and without changing the order of points.
            std::ranges::for_each(*this, [](TFPrimitive& prim) {
                prim.setPosition(glm::min(prim.getPosition(), 1.0));
            });
            std::ranges::for_each(*this | std::views::reverse, [](TFPrimitive& prim) {
                prim.setPosition(glm::max(prim.getPosition(), 0.0));
            });

            mode_ = mode;
            notifyTFModeChanged(*this, mode_);
        }
    }
}

dvec2 TFPrimitiveSet::getRange() const {
    switch (mode_) {
        case PrimitiveSetMode::Absolute: {
            if (sorted_.empty()) {
                return {0.0, 0.0};
            } else {
                return {sorted_.front()->getPosition(), sorted_.back()->getPosition()};
            }
        }
        case PrimitiveSetMode::Relative:
        default:                         return {0.0, 1.0};
    }
}

size_t TFPrimitiveSet::size() const { return values_.size(); }

bool TFPrimitiveSet::empty() const { return values_.empty(); }

TFPrimitive& TFPrimitiveSet::operator[](size_t i) { return *sorted_[i]; }

const TFPrimitive& TFPrimitiveSet::operator[](size_t i) const { return *sorted_[i]; }

auto TFPrimitiveSet::begin() -> iterator {
    return iterator{[](TFPrimitive* p) -> TFPrimitive& { return *p; }, sorted_.begin()};
}

auto TFPrimitiveSet::end() -> iterator {
    return iterator{[](TFPrimitive* p) -> TFPrimitive& { return *p; }, sorted_.end()};
}

auto TFPrimitiveSet::begin() const -> const_iterator {
    return const_iterator{[](const TFPrimitive* const p) -> const TFPrimitive& { return *p; },
                          sorted_.cbegin()};
}

auto TFPrimitiveSet::end() const -> const_iterator {
    return const_iterator{[](const TFPrimitive* const p) -> const TFPrimitive& { return *p; },
                          sorted_.cend()};
}

auto TFPrimitiveSet::cbegin() const -> const_iterator {
    return const_iterator{[](const TFPrimitive* const p) -> const TFPrimitive& { return *p; },
                          sorted_.cbegin()};
}

auto TFPrimitiveSet::cend() const -> const_iterator {
    return const_iterator{[](const TFPrimitive* const p) -> const TFPrimitive& { return *p; },
                          sorted_.cend()};
}

TFPrimitive& TFPrimitiveSet::get(size_t i) { return *sorted_[i]; }

const TFPrimitive& TFPrimitiveSet::get(size_t i) const { return *sorted_[i]; }

TFPrimitive& TFPrimitiveSet::front() { return *sorted_.front(); }

const TFPrimitive& TFPrimitiveSet::front() const { return *sorted_.front(); }

TFPrimitive& TFPrimitiveSet::back() { return *sorted_.back(); }

const TFPrimitive& TFPrimitiveSet::back() const { return *sorted_.back(); }

std::vector<TFPrimitiveData> TFPrimitiveSet::get() const {
    std::vector<TFPrimitiveData> result;
    result.reserve(sorted_.size());
    std::ranges::transform(sorted_, std::back_inserter(result),
                           [](auto& v) { return v->getData(); });
    return result;
}

std::vector<TFPrimitiveData> TFPrimitiveSet::getUnsorted() const {
    std::vector<TFPrimitiveData> result;
    result.reserve(values_.size());
    std::ranges::transform(values_, std::back_inserter(result),
                           [](auto& v) { return v->getData(); });
    return result;
}

std::pair<std::vector<double>, std::vector<vec4>> TFPrimitiveSet::getVectors() const {
    return {getPositions(), getColors()};
}

std::pair<std::vector<float>, std::vector<vec4>> TFPrimitiveSet::getVectorsf() const {
    return {getPositionsf(), getColors()};
}

std::vector<double> TFPrimitiveSet::getPositions() const {
    std::vector<double> result;
    result.reserve(sorted_.size());
    std::ranges::transform(sorted_, std::back_inserter(result),
                           [](const TFPrimitive* p) { return p->getPosition(); });
    return result;
}

std::vector<float> TFPrimitiveSet::getPositionsf() const {
    std::vector<float> result;
    result.reserve(sorted_.size());
    std::ranges::transform(sorted_, std::back_inserter(result), [](const TFPrimitive* p) {
        return static_cast<float>(p->getPosition());
    });
    return result;
}

std::vector<vec4> TFPrimitiveSet::getColors() const {
    std::vector<vec4> result;
    result.reserve(sorted_.size());
    std::ranges::transform(sorted_, std::back_inserter(result),
                           [](const TFPrimitive* p) { return p->getColor(); });
    return result;
}

TFPrimitive& TFPrimitiveSet::add(const TFPrimitive& primitive) {
    return add(std::make_unique<TFPrimitive>(primitive));
}

TFPrimitive& TFPrimitiveSet::add(double pos, const vec4& color) {
    return add(std::make_unique<TFPrimitive>(pos, color));
}

TFPrimitive& TFPrimitiveSet::add(double pos, double alpha) {
    const vec4 color(vec3(interpolateColor(pos)), static_cast<float>(alpha));
    return add(std::make_unique<TFPrimitive>(pos, color));
}

TFPrimitive& TFPrimitiveSet::add(const dvec2& pos) {
    const vec4 color(vec3(interpolateColor(pos.x)), static_cast<float>(pos.y));
    return add(std::make_unique<TFPrimitive>(pos.x, color));
}

TFPrimitive& TFPrimitiveSet::add(const TFPrimitiveData& data) {
    return add(std::make_unique<TFPrimitive>(data));
}

void TFPrimitiveSet::add(const std::vector<TFPrimitiveData>& primitives) {
    for (const auto& v : primitives) {
        add(v);
    }
}

bool TFPrimitiveSet::remove(const TFPrimitive& primitive) {
    const auto it =
        std::ranges::find_if(values_, [&](const auto& v) { return &primitive == v.get(); });

    return remove(it);
}

void TFPrimitiveSet::verifyPoint(double pos) const {
    if ((mode_ == PrimitiveSetMode::Relative) && (pos < 0.0f || pos > 1.0f)) {
        throw RangeException(
            SourceContext{},
            "TFPrimitive at {} outside of valid range [0,1] for a relative TFPrimitiveSet", pos);
    }
}

void TFPrimitiveSet::verifyPoint(const TFPrimitiveData& primitive) const {
    verifyPoint(primitive.pos);
}

void TFPrimitiveSet::verifyPoint(const TFPrimitive& primitive) const {
    verifyPoint(primitive.getPosition());
}

TFPrimitive& TFPrimitiveSet::add(std::unique_ptr<TFPrimitive> primitive) {
    verifyPoint(*primitive);

    primitive->addObserver(this);
    const auto it = std::ranges::upper_bound(sorted_, primitive.get(), comparePtr{});
    sorted_.insert(it, primitive.get());
    values_.push_back(std::move(primitive));

    notifyTFPrimitiveAdded(*this, *values_.back());

    return *values_.back();
}

bool TFPrimitiveSet::remove(std::vector<std::unique_ptr<TFPrimitive>>::iterator it) {
    if (it != values_.end()) {
        // make sure we call the destructor after we have removed the point from points_
        auto dp = std::move(*it);
        values_.erase(it);
        std::erase(sorted_, dp.get());
        notifyTFPrimitiveRemoved(*this, *dp);
        return true;
    } else {
        return false;
    }
}

void TFPrimitiveSet::clear() {
    beginBulkUpdate();
    const util::OnScopeExit endBulk{[this]() { endBulkUpdate(); }};
    while (!values_.empty()) {
        remove(--values_.end());
    }
}

void TFPrimitiveSet::setPosition(std::span<TFPrimitive*> primitives, double pos) {
    verifyPoint(pos);

    // selected primitives need to be moved in correct order to maintain overall order of TF
    // That is, TF primitives closest to pos must be moved first
    std::set<TFPrimitive*> primitiveSet(primitives.begin(), primitives.end());

    std::vector<TFPrimitive*> sortedSelection;
    std::ranges::copy_if(sorted_, std::back_inserter(sortedSelection),
                         [&primitiveSet](auto item) { return primitiveSet.count(item) > 0; });

    // partition set of primitives at position pos
    const auto partition = std::ranges::lower_bound(sortedSelection, pos, std::ranges::less{},
                                                    [](const auto& p) { return p->getPosition(); });

    beginBulkUpdate();
    const util::OnScopeExit endBulk{[this]() { endBulkUpdate(); }};
    // update upper half, i.e. all elements to the right of pos in ascending order
    for (auto& elem : std::ranges::subrange(partition, sortedSelection.end())) {
        elem->setPosition(pos);
    }

    // update lower half, i.e. all elements to the left of pos in descending order
    // to do this reverse sorted primitives from begin to the partition point
    for (auto& elem :
         std::ranges::subrange(sortedSelection.begin(), partition) | std::views::reverse) {
        elem->setPosition(pos);
    }
}

void TFPrimitiveSet::onTFPrimitiveChange(const TFPrimitive& p) {
    sort();
    notifyTFPrimitiveChanged(*this, p);
}

void TFPrimitiveSet::serialize(Serializer& s) const {
    s.serialize("mode", mode_, SerializationTarget::Attribute);
    s.serialize(serializationKey(), values_, serializationItemKey());
}

void TFPrimitiveSet::deserialize(Deserializer& d) {
    beginBulkUpdate();
    const util::OnScopeExit endBulk{[this]() { endBulkUpdate(); }};
    if (d.deserialize("mode", mode_, SerializationTarget::Attribute)) {
        notifyTFModeChanged(*this, mode_);
    }

    d.deserialize(
        serializationKey(), values_, serializationItemKey(),
        deserializer::IndexFunctions{.makeNew = []() { return std::unique_ptr<TFPrimitive>{}; },
                                     .onNew =
                                         [&](std::unique_ptr<TFPrimitive>& p, size_t) {
                                             p->addObserver(this);
                                             const auto it = std::ranges::upper_bound(
                                                 sorted_, p.get(), comparePtr{});
                                             sorted_.insert(it, p.get());
                                             notifyTFPrimitiveAdded(*this, *p);
                                         },
                                     .onRemove =
                                         [&](std::unique_ptr<TFPrimitive>& p, size_t) {
                                             std::erase(sorted_, p.get());
                                             notifyTFPrimitiveRemoved(*this, *p);
                                         }});
}

void TFPrimitiveSet::sort() { std::ranges::stable_sort(sorted_, comparePtr{}); }

vec4 TFPrimitiveSet::interpolateColor(double t) const {
    if (empty()) return vec4(0.0f);

    auto it = std::ranges::upper_bound(*this, t, {}, &TFPrimitive::getPosition);

    if (it == begin()) {
        return front().getColor();
    } else if (it == end()) {
        return back().getColor();
    }

    const auto next = it--;
    return util::interpolateColor(it->getData(), next->getData(), t);
}

void TFPrimitiveSet::interpolateAndStoreColors(std::span<vec4> data) const {
    if (empty()) {  // in case of 0 points
        std::ranges::fill(data, vec4(0.0f));
    } else if (size() == 1) {  // in case of 1 point
        std::ranges::fill(data, front().getColor());
    } else {  // in case of more than 1 points
        const auto sizeM1 = static_cast<double>(data.size() - 1);
        const auto range = getRange();
        const auto rangeInv = (range.y > range.x) ? 1.0 / (range.y - range.x) : 1.0;
        // Map position to normalized [0,1] within the TF range, then to pixel index
        const auto toNorm = [&](const TFPrimitive& p) {
            return (p.getPosition() - range.x) * rangeInv;
        };
        const auto toInd = [&](const TFPrimitive& p) {
            return static_cast<std::ptrdiff_t>(ceil(toNorm(p) * sizeM1));
        };

        const auto leftX = toInd(front());
        const auto rightX = toInd(back());

        std::fill(data.begin(), data.begin() + leftX + 1, front().getColor());
        std::fill(data.begin() + rightX, data.end(), back().getColor());

        auto pLeft = begin();
        auto pRight = ++begin();

        while (pRight != end()) {
            const auto lrgba = pLeft->getColor();
            const auto rrgba = pRight->getColor();
            const auto lx = toNorm(*pLeft) * sizeM1;
            const auto rx = toNorm(*pRight) * sizeM1;

            for (std::ptrdiff_t n = toInd(*pLeft); n < toInd(*pRight); ++n) {
                const auto x = static_cast<float>((static_cast<double>(n) - lx) / (rx - lx));
                data[n] = glm::mix(lrgba, rrgba, x);
            }
            ++pLeft;
            ++pRight;
        }
    }
}

std::string_view TFPrimitiveSet::serializationKey() const { return "TFPrimitives"; }

std::string_view TFPrimitiveSet::serializationItemKey() const { return "TFPrimitive"; }

bool operator==(const TFPrimitiveSet& lhs, const TFPrimitiveSet& rhs) {
    return lhs.mode_ == rhs.mode_ &&
           std::ranges::equal(rhs.sorted_, lhs.sorted_,
                              [](TFPrimitive* a, TFPrimitive* b) { return *a == *b; });
}

bool operator!=(const TFPrimitiveSet& lhs, const TFPrimitiveSet& rhs) {
    return !operator==(lhs, rhs);
}

bool TFPrimitiveSet::contains(const TFPrimitive* primitive) const {
    if (!primitive) return false;
    return util::contains(sorted_, primitive);
}

void TFPrimitiveSet::beginBulkUpdate() { notifyTFBeginBulkUpdate(*this); }
void TFPrimitiveSet::endBulkUpdate() { notifyTFEndBulkUpdate(*this); }

void util::distributeAlphaEvenly(std::vector<TFPrimitive*> selection) {
    if (selection.size() < 2) {
        return;
    }
    const auto [min, max] = std::ranges::minmax_element(
        selection, [](auto a, auto b) { return a->getAlpha() < b->getAlpha(); });
    const auto minAlpha = (*min)->getAlpha();
    const auto maxAlpha = (*max)->getAlpha();

    std::ranges::stable_sort(selection, comparePtr{});

    for (auto&& [index, elem] : util::enumerate(selection)) {
        elem->setAlpha(
            glm::mix(minAlpha, maxAlpha,
                     static_cast<float>(index) / static_cast<float>(selection.size() - 1)));
    }
}

void util::distributePositionEvenly(std::vector<TFPrimitive*> selection) {
    if (selection.size() < 2) {
        return;
    }
    const auto [min, max] = std::ranges::minmax_element(
        selection, [](auto a, auto b) { return a->getPosition() < b->getPosition(); });
    const auto minPosition = (*min)->getPosition();
    const auto maxPosition = (*max)->getPosition();

    std::ranges::stable_sort(selection, comparePtr{});

    for (auto&& [index, elem] : util::enumerate(selection)) {
        elem->setPosition(
            glm::mix(minPosition, maxPosition,
                     static_cast<double>(index) / static_cast<double>(selection.size() - 1)));
    }
}

void util::alignAlphaToMean(const std::vector<TFPrimitive*>& selection) {
    if (selection.size() < 2) {
        return;
    }
    const auto alpha =
        std::transform_reduce(selection.begin(), selection.end(), 0.0f, std::plus<>{},
                              [](TFPrimitive* p) { return p->getAlpha(); }) /
        static_cast<float>(selection.size());
    std::ranges::for_each(selection, [&](TFPrimitive* p) { p->setAlpha(alpha); });
}

void util::alignAlphaToTop(const std::vector<TFPrimitive*>& selection) {
    if (selection.size() < 2) {
        return;
    }

    const float alpha = (*std::ranges::max_element(selection, [](auto a, auto b) {
                            return a->getAlpha() < b->getAlpha();
                        }))->getAlpha();
    std::ranges::for_each(selection, [&](TFPrimitive* p) { p->setAlpha(alpha); });
}

void util::alignAlphaToBottom(const std::vector<TFPrimitive*>& selection) {
    if (selection.size() < 2) {
        return;
    }
    const float alpha = (*std::ranges::min_element(selection, [](auto a, auto b) {
                            return a->getAlpha() < b->getAlpha();
                        }))->getAlpha();
    std::ranges::for_each(selection, [&](TFPrimitive* p) { p->setAlpha(alpha); });
}

void util::alignPositionToMean(std::vector<TFPrimitive*> selection) {
    if (selection.size() < 2) {
        return;
    }

    const auto pos = std::transform_reduce(selection.begin(), selection.end(), 0.0, std::plus<>{},
                                           [](TFPrimitive* p) { return p->getPosition(); }) /
                     static_cast<float>(selection.size());

    std::ranges::stable_sort(selection, [&](const TFPrimitive* a, const TFPrimitive* b) {
        return std::abs(a->getPosition() - pos) < std::abs(b->getPosition() - pos);
    });
    std::ranges::for_each(selection, [&](TFPrimitive* p) { p->setPosition(pos); });
}

void util::alignPositionToLeft(std::vector<TFPrimitive*> selection) {
    if (selection.size() < 2) {
        return;
    }

    const auto pos = (*std::ranges::min_element(selection, [](auto a, auto b) {
                         return a->getPosition() < b->getPosition();
                     }))->getPosition();

    std::ranges::stable_sort(selection, [&](const TFPrimitive* a, const TFPrimitive* b) {
        return std::abs(a->getPosition() - pos) < std::abs(b->getPosition() - pos);
    });
    std::ranges::for_each(selection, [&](TFPrimitive* p) { p->setPosition(pos); });
}

void util::alignPositionToRight(std::vector<TFPrimitive*> selection) {
    if (selection.size() < 2) {
        return;
    }

    const auto pos = (*std::ranges::max_element(selection, [](auto a, auto b) {
                         return a->getPosition() < b->getPosition();
                     }))->getPosition();

    std::ranges::sort(selection, [&](const TFPrimitive* a, const TFPrimitive* b) {
        return std::abs(a->getPosition() - pos) < std::abs(b->getPosition() - pos);
    });
    std::ranges::for_each(selection, [&](TFPrimitive* p) { p->setPosition(pos); });
}

void util::interpolateAlpha(const std::vector<TFPrimitive*>& selection) {
    if (selection.size() < 2) {
        return;
    }
    const auto [min, max] = std::ranges::minmax_element(
        selection, [](auto a, auto b) { return a->getAlpha() < b->getAlpha(); });
    const auto minAlpha = (*min)->getAlpha();
    const auto maxAlpha = (*max)->getAlpha();
    const auto minPosition = (*min)->getPosition();
    const auto maxPosition = (*max)->getPosition();

    std::ranges::for_each(selection, [&](TFPrimitive* p) {
        const auto t = static_cast<std::remove_const_t<decltype(minAlpha)>>(
            (p->getPosition() - minPosition) / (maxPosition - minPosition));
        p->setAlpha(glm::mix(minAlpha, maxAlpha, t));
    });
}

void util::flipPositions(const std::vector<TFPrimitive*>& selection) {
    if (selection.size() < 2) {
        return;
    }

    const auto [min, max] = std::ranges::minmax_element(
        selection, [](auto a, auto b) { return a->getPosition() < b->getPosition(); });
    const auto minPosition = (*min)->getPosition();
    const auto maxPosition = (*max)->getPosition();

    std::ranges::for_each(selection, [&](TFPrimitive* p) {
        p->setPosition(maxPosition - (p->getPosition() - minPosition));
    });
}

}  // namespace inviwo
