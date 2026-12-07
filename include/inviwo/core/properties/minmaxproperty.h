/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2013-2026 Inviwo Foundation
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

#include <inviwo/core/common/inviwocoredefine.h>
#include <inviwo/core/properties/property.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/caseconvertion.h>
#include <inviwo/core/util/docutils.h>

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

namespace inviwo {

/**
 * A helper struct to construct minmax properties @see MinMaxProperty
 */
template <typename T>
struct MinMaxPropertyState {
    using value_type = glm::tvec2<T, glm::defaultp>;

    T valueMin{};
    T valueMax{};
    T rangeMin = Defaultvalues<T>::getMin();
    T rangeMax = Defaultvalues<T>::getMax();
    T increment = Defaultvalues<T>::getInc();
    T minSeparation = T{0};
    InvalidationLevel invalidationLevel = InvalidationLevel::InvalidOutput;
    PropertySemantics semantics = defaultSemantics();
    Document help = {};
    ReadOnly readOnly = ReadOnly::No;

    auto set(T start, T end) -> MinMaxPropertyState& {
        valueMin = start;
        valueMax = end;
        return *this;
    }
    auto set(value_type value) -> MinMaxPropertyState& {
        valueMin = value.x;
        valueMax = value.y;
        return *this;
    }
    auto setRange(value_type range) -> MinMaxPropertyState& {
        rangeMin = range.x;
        rangeMax = range.y;
        return *this;
    }
    auto setRangeMin(T newMin) -> MinMaxPropertyState& {
        rangeMin = newMin;
        return *this;
    }
    auto setRangeMax(T newMax) -> MinMaxPropertyState& {
        rangeMax = newMax;
        return *this;
    }
    auto setInc(T newIncrement) -> MinMaxPropertyState& {
        increment = newIncrement;
        return *this;
    }
    auto set(InvalidationLevel newInvalidationLevel) -> MinMaxPropertyState& {
        invalidationLevel = newInvalidationLevel;
        return *this;
    }
    auto set(PropertySemantics newSemantics) -> MinMaxPropertyState& {
        semantics = std::move(newSemantics);
        return *this;
    }
    auto set(Document newHelp) -> MinMaxPropertyState& {
        help = std::move(newHelp);
        return *this;
    }
    auto set(ReadOnly newReadOnly) -> MinMaxPropertyState& {
        readOnly = newReadOnly;
        return *this;
    }

    static PropertySemantics defaultSemantics() {
        if constexpr (util::extent<T, 1>::value > 1) {
            return PropertySemantics::Text;
        } else {
            return PropertySemantics::Default;
        }
    }
};

/**
 * @ingroup properties
 * A property representing a range.
 */
template <typename T>
class MinMaxProperty final : public Property {
public:
    using value_type = glm::tvec2<T, glm::defaultp>;
    virtual std::string_view getClassIdentifier() const override;

    MinMaxProperty(std::string_view identifier, std::string_view displayName, Document help,
                   T valueMin = Defaultvalues<T>::getMin(), T valueMax = Defaultvalues<T>::getMax(),
                   T rangeMin = Defaultvalues<T>::getMin(), T rangeMax = Defaultvalues<T>::getMax(),
                   T increment = Defaultvalues<T>::getInc(), T minSeparation = 0,
                   InvalidationLevel invalidationLevel = InvalidationLevel::InvalidOutput,
                   PropertySemantics semantics = MinMaxPropertyState<T>::defaultSemantics(),
                   ReadOnly readOnly = ReadOnly::No);

    MinMaxProperty(std::string_view identifier, std::string_view displayName,
                   T valueMin = Defaultvalues<T>::getMin(), T valueMax = Defaultvalues<T>::getMax(),
                   T rangeMin = Defaultvalues<T>::getMin(), T rangeMax = Defaultvalues<T>::getMax(),
                   T increment = Defaultvalues<T>::getInc(), T minSeparation = 0,
                   InvalidationLevel invalidationLevel = InvalidationLevel::InvalidOutput,
                   PropertySemantics semantics = MinMaxPropertyState<T>::defaultSemantics());

    MinMaxProperty(std::string_view identifier, std::string_view displayName,
                   const MinMaxPropertyState<T>& state);

    MinMaxProperty(const MinMaxProperty& rhs) = default;
    MinMaxProperty(MinMaxProperty&& rhs) = delete;
    MinMaxProperty& operator=(const MinMaxProperty&) = delete;
    MinMaxProperty& operator=(MinMaxProperty&&) = delete;
    MinMaxProperty& operator=(const value_type& value);

    virtual MinMaxProperty<T>* clone() const override;
    virtual ~MinMaxProperty() = default;

    const value_type& get() const;
    MinMaxProperty<T>& set(const value_type& value);
    operator const value_type&() const;
    const value_type& operator*() const;
    const value_type* operator->() const;

    T getRangeMin() const;
    T getRangeMax() const;
    T getIncrement() const;
    T getMinSeparation() const;

    T getStart() const;
    T getEnd() const;

    value_type getRange() const;

    virtual void set(const Property* srcProperty) override;
    void set(const MinMaxProperty<T>* srcProperty);

    MinMaxProperty<T>& setStart(const T& value);
    MinMaxProperty<T>& setEnd(const T& value);

    MinMaxProperty<T>& setRangeMin(const T& newMin);
    MinMaxProperty<T>& setRangeMax(const T& newMax);
    MinMaxProperty<T>& setIncrement(const T& newIncrement);
    MinMaxProperty<T>& setMinSeparation(const T& newMinSeparation);

    MinMaxProperty<T>& setRange(const value_type& newRange);

    /**
     * @brief set all parameters of the range property at the same time with only a
     * single validation.
     * This circumvents problems when updating both range and value, e.g. changing them
     * from 0 - 100 to 1000 - 2000.
     */
    MinMaxProperty<T>& set(const value_type& value, const value_type& range, const T& increment,
                           const T& minSep);
    MinMaxProperty<T>& set(const T& start, const T& end, const T& rangeMin, const T& rangeMax,
                           const T& increment, const T& minSep);

    // set a new range, and maintains the same relative values as before.
    MinMaxProperty<T>& setRangeNormalized(const value_type& newRange);

    const BaseCallBack* onRangeChange(std::function<void()> callback);
    void removeOnRangeChange(const BaseCallBack* callback);

    virtual MinMaxProperty<T>& setCurrentStateAsDefault() override;
    MinMaxProperty<T>& setDefault(const value_type& value);
    MinMaxProperty<T>& setDefault(const value_type& value, const value_type& range,
                                  const T& increment, const T& minSep);
    virtual MinMaxProperty<T>& resetToDefaultState() override;
    virtual bool isDefaultState() const override;

    virtual void serialize(Serializer& s) const override;
    virtual void deserialize(Deserializer& d) override;

    static uvec2 getDim() { return Defaultvalues<T>::getDim(); }

    virtual Document getDescription() const override;

    /**
     * @brief clamp the given value against the set min/max range
     *
     * @param v   value to be clamped
     * @return returns a valid value within the min max range
     */
    value_type clamp(const value_type& v) const;

protected:
    T limitSeparation(T sep) const;

private:
    ValueWrapper<value_type> value_;
    ValueWrapper<value_type> range_;
    ValueWrapper<T> increment_;
    ValueWrapper<T> minSeparation_;

    CallBackList onRangeChangeCallback_;
};

using FloatMinMaxProperty = MinMaxProperty<float>;
using DoubleMinMaxProperty = MinMaxProperty<double>;
using IntSizeTMinMaxProperty = MinMaxProperty<size_t>;
using Int64MinMaxProperty = MinMaxProperty<glm::i64>;
using IntMinMaxProperty = MinMaxProperty<int>;

template <typename T>
struct PropertyTraits<MinMaxProperty<T>> {
    static std::string_view classIdentifier() {
        static const auto identifier =
            "org.inviwo." + Defaultvalues<T>::getName() + "MinMaxProperty";
        return identifier;
    }
};

template <typename T>
MinMaxProperty<T>::MinMaxProperty(std::string_view identifier, std::string_view displayName,
                                  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                                  Document help, T valueMin, T valueMax, T rangeMin, T rangeMax,
                                  T increment, T minSeparation, InvalidationLevel invalidationLevel,
                                  PropertySemantics semantics, ReadOnly readOnly)
    : Property{identifier,        displayName,          std::move(help),
               invalidationLevel, std::move(semantics), readOnly}
    , value_{"value", value_type(valueMin, valueMax)}
    , range_{"range", value_type(rangeMin, rangeMax)}
    , increment_{"increment", increment}
    , minSeparation_{"minSeparation", minSeparation} {
    // invariant: range_.x <= value_.x <= value_.y + minseparation <= range_.y
    // Assume minimum range, i.e. range_.x, is correct.
    value_.value.x = std::max(value_.value.x, range_.value.x);
    value_.value.y = std::max(value_.value.y, value_.value.x + minSeparation_.value);
    range_.value.y = std::max(range_.value.y, value_.value.y);
}

template <typename T>
MinMaxProperty<T>::MinMaxProperty(std::string_view identifier, std::string_view displayName,
                                  T valueMin, T valueMax, T rangeMin, T rangeMax, T increment,
                                  T minSeparation, InvalidationLevel invalidationLevel,
                                  PropertySemantics semantics)
    : MinMaxProperty{identifier,
                     displayName,
                     {},
                     valueMin,
                     valueMax,
                     rangeMin,
                     rangeMax,
                     increment,
                     minSeparation,
                     invalidationLevel,
                     std::move(semantics)} {}

template <typename T>
MinMaxProperty<T>::MinMaxProperty(std::string_view identifier, std::string_view displayName,
                                  const MinMaxPropertyState<T>& state)
    : MinMaxProperty{identifier,          displayName,
                     state.help,          state.valueMin,
                     state.valueMax,      state.rangeMin,
                     state.rangeMax,      state.increment,
                     state.minSeparation, state.invalidationLevel,
                     state.semantics,     state.readOnly} {}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::operator=(const value_type& value) {
    set(value);
    return *this;
}

template <typename T>
MinMaxProperty<T>* MinMaxProperty<T>::clone() const {
    return new MinMaxProperty<T>(*this);
}

template <typename T>
std::string_view MinMaxProperty<T>::getClassIdentifier() const {
    return PropertyTraits<MinMaxProperty<T>>::classIdentifier();
}

template <typename T>
T MinMaxProperty<T>::getStart() const {
    return value_.value.x;
}

template <typename T>
T MinMaxProperty<T>::getEnd() const {
    return value_.value.y;
}

template <typename T>
T MinMaxProperty<T>::getRangeMin() const {
    return range_.value.x;
}

template <typename T>
T MinMaxProperty<T>::getRangeMax() const {
    return range_.value.y;
}

template <typename T>
T MinMaxProperty<T>::getIncrement() const {
    return increment_;
}

template <typename T>
T MinMaxProperty<T>::getMinSeparation() const {
    return minSeparation_;
}

template <typename T>
glm::tvec2<T, glm::defaultp> MinMaxProperty<T>::getRange() const {
    return range_;
}

template <typename T>
auto MinMaxProperty<T>::get() const -> const value_type& {
    return value_.value;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::set(const value_type& value) {
    if (value_.update(clamp(value))) this->propertyModified();
    return *this;
}

template <typename T>
MinMaxProperty<T>::operator const value_type&() const {
    return value_.value;
}

template <typename T>
auto MinMaxProperty<T>::operator*() const -> const value_type& {
    return value_.value;
}

template <typename T>
auto MinMaxProperty<T>::operator->() const -> const value_type* {
    return &value_.value;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setStart(const T& value) {
    set(value_type{value, this->value_.value.y});
    return *this;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setEnd(const T& value) {
    set(value_type{this->value_.value.x, value});
    return *this;
}

template <typename T>
void MinMaxProperty<T>::set(const Property* srcProperty) {
    if (auto prop = dynamic_cast<const MinMaxProperty<T>*>(srcProperty)) {
        set(prop);
    }
}

template <typename T>
void MinMaxProperty<T>::set(const MinMaxProperty<T>* srcProperty) {
    bool modified = false;
    modified |= range_.update(srcProperty->range_);
    const bool rangeChanged = modified;
    modified |= increment_.update(srcProperty->increment_);
    modified |= minSeparation_.update(srcProperty->minSeparation_);
    modified |= value_.update(clamp(srcProperty->value_));
    if (modified) this->propertyModified();
    if (rangeChanged) onRangeChangeCallback_.invokeAll();
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setRangeMin(const T& newMin) {
    return setRange({newMin, std::max(newMin, range_.value.y)});
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setRangeMax(const T& newMax) {
    return setRange({std::min(range_.value.x, newMax), newMax});
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setIncrement(const T& newIncrement) {
    if (increment_.update(newIncrement)) this->propertyModified();
    return *this;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setMinSeparation(const T& newMinSeparation) {
    bool modified = false;
    modified |= minSeparation_.update(limitSeparation(newMinSeparation));
    modified |= value_.update(clamp(value_.value));
    if (modified) this->propertyModified();
    return *this;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setRange(const value_type& newRange) {
    if (range_.update({glm::min(newRange.x, newRange.y), glm::max(newRange.x, newRange.y)})) {
        value_.update(clamp(value_));

        this->propertyModified();
        onRangeChangeCallback_.invokeAll();
    }
    return *this;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::set(const value_type& newValue, const value_type& newRange,
                                          const T& newIncrement, const T& newMinSep) {

    bool modified = false;
    modified |= range_.update({glm::min(newRange.x, newRange.y), glm::max(newRange.x, newRange.y)});
    const bool rangeModified = modified;

    modified |= increment_.update(newIncrement);
    modified |= minSeparation_.update(limitSeparation(newMinSep));
    modified |= value_.update(clamp(newValue));

    if (modified) this->propertyModified();
    if (rangeModified) onRangeChangeCallback_.invokeAll();

    return *this;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::set(const T& start, const T& end, const T& rangeMin,
                                          const T& rangeMax, const T& increment, const T& minSep) {
    set(value_type(start, end), value_type(rangeMin, rangeMax), increment, minSep);
    return *this;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setRangeNormalized(const value_type& newRange) {

    const auto normalizedValue = [&]() {
        const auto r = static_cast<double>(range_.value.y) - static_cast<double>(range_.value.x);
        if (r == 0.0) return dvec2{0.0, 1.0};
        return (dvec2{value_.value} - static_cast<double>(range_.value.x)) / r;
    }();

    if (range_.update({glm::min(newRange.x, newRange.y), glm::max(newRange.x, newRange.y)})) {
        const value_type newVal = normalizedValue * (static_cast<double>(range_.value.y) -
                                                     static_cast<double>(range_.value.x)) +
                                  static_cast<double>(range_.value.x);

        value_.update(clamp(newVal));
        this->propertyModified();
        onRangeChangeCallback_.invokeAll();
    }

    return *this;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::resetToDefaultState() {
    bool modified = false;
    modified |= range_.reset();
    modified |= increment_.reset();
    modified |= minSeparation_.reset();
    modified |= value_.reset();
    if (modified) this->propertyModified();
    return *this;
}

template <typename T>
inline bool MinMaxProperty<T>::isDefaultState() const {
    return value_.isDefault() && increment_.isDefault() && minSeparation_.isDefault() &&
           range_.isDefault();
}

template <typename T>
const BaseCallBack* MinMaxProperty<T>::onRangeChange(std::function<void()> callback) {
    return onRangeChangeCallback_.addLambdaCallback(std::move(callback));
}

template <typename T>
void MinMaxProperty<T>::removeOnRangeChange(const BaseCallBack* callback) {
    onRangeChangeCallback_.remove(callback);
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setCurrentStateAsDefault() {
    Property::setCurrentStateAsDefault();
    value_.setAsDefault();
    range_.setAsDefault();
    increment_.setAsDefault();
    minSeparation_.setAsDefault();
    return *this;
}
template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setDefault(const value_type& value) {
    value_.defaultValue = value;
    return *this;
}

template <typename T>
MinMaxProperty<T>& MinMaxProperty<T>::setDefault(const value_type& value, const value_type& range,
                                                 const T& increment, const T& minSep) {
    value_.defaultValue = value;
    range_.defaultValue = range;
    increment_.defaultValue = increment;
    minSeparation_.defaultValue = minSep;
    return *this;
}

template <typename T>
void MinMaxProperty<T>::serialize(Serializer& s) const {
    Property::serialize(s);

    range_.serialize(s, this->serializationMode_);
    increment_.serialize(s, this->serializationMode_);
    minSeparation_.serialize(s, this->serializationMode_);
    value_.serialize(s, this->serializationMode_);
}

template <typename T>
void MinMaxProperty<T>::deserialize(Deserializer& d) {
    Property::deserialize(d);

    bool modified = false;
    modified |= range_.deserialize(d, serializationMode_);
    modified |= increment_.deserialize(d, serializationMode_);
    modified |= minSeparation_.deserialize(d, serializationMode_);
    modified |= value_.deserialize(d, serializationMode_);
    if (modified) propertyModified();
}

template <typename T>
auto MinMaxProperty<T>::clamp(const value_type& v) const -> value_type {
    value_type val(glm::clamp(v, value_type(range_.value.x), value_type(range_.value.y)));
    if (val.x > val.y) std::swap(val.x, val.y);

    // check whether updated min/max values are separated properly, i.e. > minSeparation_
    if (val.x + minSeparation_ > val.y) {
        if (val.x < range_.value.y - minSeparation_) {
            val.y = val.x + minSeparation_;
        } else {
            // otherwise adjust min value (min separation is at most rangeMax - rangeMin)
            val.y = range_.value.y;
            val.x = range_.value.y - minSeparation_;
        }
    }
    return val;
}

template <typename T>
T MinMaxProperty<T>::limitSeparation(T sep) const {
    const auto& min = range_.value.x;
    const auto& max = range_.value.y;
    if (min > max) {
        throw Exception(SourceContext{}, "Invalid value range, min > max [{}, {}]", min, max);
    }

    // ensure that min separation is not larger than the entire range
    T maxsep{0};
    if ((min >= 0 && max > 0) || (min < 0 && max <= 0)) {
        maxsep = max - min;
    } else {
        if (std::numeric_limits<T>::max() - max > min) {
            maxsep = std::numeric_limits<T>::max();
        } else {
            maxsep = max - min;
        }
    }
    return std::clamp<T>(sep, 0, maxsep);
}

template <typename T>
Document MinMaxProperty<T>::getDescription() const {
    using P = Document::PathComponent;
    using H = utildoc::TableBuilder::Header;

    Document doc = Property::getDescription();

    utildoc::TableBuilder tb(doc.handle(), P::end());
    tb(H("Min"), range_.value[0]);
    tb(H("Start"), value_.value[0]);
    tb(H("Stop"), value_.value[1]);
    tb(H("Max"), range_.value[1]);

    util::for_each_argument([&tb](const auto& p) { tb(H(camelCaseToHeader(p.name)), p.value); },
                            increment_, minSeparation_);

    return doc;
}

// Scalar properties
extern template class IVW_CORE_TMPL_EXP MinMaxProperty<float>;
extern template class IVW_CORE_TMPL_EXP MinMaxProperty<int>;
extern template class IVW_CORE_TMPL_EXP MinMaxProperty<size_t>;
extern template class IVW_CORE_TMPL_EXP MinMaxProperty<glm::i64>;
extern template class IVW_CORE_TMPL_EXP MinMaxProperty<double>;

}  // namespace inviwo
