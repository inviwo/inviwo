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
#include <inviwo/core/datastructures/transferfunction.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/histogram.h>
#include <inviwo/core/datastructures/histogramtools.h>

#include <inviwo/core/datastructures/tfdata.h>
#include <inviwo/core/datastructures/tflookuptable.h>

#include <inviwo/core/ports/volumeport.h>

#include <utility>

namespace inviwo {

class IsoTFProperty;

class IVW_CORE_API TFPropertyObserver : public Observer {
public:
    virtual void onZoomHChange(const dvec2& zoomH);
    virtual void onZoomVChange(const dvec2& zoomV);
    virtual void onHistogramModeChange(HistogramMode mode);
    virtual void onHistogramSelectionChange(HistogramSelection selection);
};
class IVW_CORE_API TFPropertyObservable : public Observable<TFPropertyObserver> {
protected:
    void notifyZoomHChange(const dvec2& zoomH);
    void notifyZoomVChange(const dvec2& zoomV);
    void notifyHistogramModeChange(HistogramMode mode);
    void notifyHistogramSelectionChange(HistogramSelection selection);
};

template <>
struct ValueWrapper<TransferFunction> {
    ValueWrapper(std::string_view name, TransferFunction transferFunction)
        : value{std::move(transferFunction)}, defaultPoints{value.get()}, name{name} {}

    ValueWrapper(const ValueWrapper& rhs) = default;
    ValueWrapper(ValueWrapper&& rhs) = default;
    ValueWrapper& operator=(const ValueWrapper& that) = default;
    ValueWrapper& operator=(ValueWrapper&& that) = default;
    ~ValueWrapper() = default;

    ValueWrapper& operator=(const TransferFunction& val) {
        value = val;
        return *this;
    }

    operator const TransferFunction&() const { return value; }

    const TransferFunction& operator*() const { return value; }
    const TransferFunction* operator->() const { return &value; }

    bool isDefault() const { return value == defaultPoints; }

    void reset() { value.set(defaultPoints); }
    void setAsDefault() { defaultPoints = value.get(); }

    void serialize(Serializer& s,
                   PropertySerializationMode mode = PropertySerializationMode::Default) const {
        switch (mode) {
            case PropertySerializationMode::Default:
                if (!isDefault()) s.serialize(name, value);
                break;
            case PropertySerializationMode::All:  s.serialize(name, value); break;
            case PropertySerializationMode::None: break;
        }
    }

    // observers will track if we change the tf
    void deserialize(Deserializer& d,
                     PropertySerializationMode mode = PropertySerializationMode::Default) {
        switch (mode) {
            case PropertySerializationMode::Default: {
                if (d.hasElement(name)) {
                    d.deserialize(name, value);
                } else {
                    // Need to call reset here since we might not deserialize if default. I.e.
                    // the lack of a serialized element means we should set the state to the
                    // default.
                    reset();
                }
                break;
            }
            case PropertySerializationMode::All: {
                d.deserialize(name, value);
                break;
            }
            case PropertySerializationMode::None: break;
            default:                              break;
        }
    }

    bool update(const ValueWrapper& src) {
        if (value != src.value) {
            value = src.value;
            return true;
        } else {
            return false;
        }
    }
    bool update(const TransferFunction& src) {
        if (value != src) {
            value = src;
            return true;
        } else {
            return false;
        }
    }

    bool operator==(const ValueWrapper& rhs) const { return value == rhs.value; }
    bool operator==(const TransferFunction& rhs) const { return value == rhs; }

    TransferFunction value;
    std::vector<TFPrimitiveData> defaultPoints;
    std::string name;
};

/**
 * @ingroup properties
 * A property holding a TransferFunction data structure
 */
class IVW_CORE_API TransferFunctionProperty final : public Property,
                                                    public TFPrimitiveSetObserver,
                                                    public TFPropertyObservable {

public:
    virtual std::string_view getClassIdentifier() const override;
    static constexpr std::string_view classIdentifier{"org.inviwo.TransferFunctionProperty"};
    using value_type = TransferFunction;

    TransferFunctionProperty(std::string_view identifier, std::string_view displayName,
                             Document help,
                             const TransferFunction& value = TransferFunction(
                                 {{.pos = 0.0, .color = vec4(0.0f, 0.0f, 0.0f, 0.0f)},
                                  {.pos = 1.0, .color = vec4(1.0f, 1.0f, 1.0f, 1.0f)}}),
                             TFData port = {},
                             InvalidationLevel invalidationLevel = InvalidationLevel::InvalidOutput,
                             PropertySemantics semantics = PropertySemantics::Default);

    TransferFunctionProperty(std::string_view identifier, std::string_view displayName,
                             const TransferFunction& value = TransferFunction(
                                 {{.pos = 0.0, .color = vec4(0.0f, 0.0f, 0.0f, 0.0f)},
                                  {.pos = 1.0, .color = vec4(1.0f, 1.0f, 1.0f, 1.0f)}}),
                             TFData port = {},
                             InvalidationLevel invalidationLevel = InvalidationLevel::InvalidOutput,
                             PropertySemantics semantics = PropertySemantics::Default);

    TransferFunctionProperty(std::string_view identifier, std::string_view displayName, TFData port,
                             InvalidationLevel invalidationLevel = InvalidationLevel::InvalidOutput,
                             PropertySemantics semantics = PropertySemantics::Default);

    TransferFunctionProperty(const TransferFunctionProperty& rhs);
    TransferFunctionProperty(TransferFunctionProperty&& rhs) = delete;
    TransferFunctionProperty& operator=(const TransferFunctionProperty& rhs) = delete;
    TransferFunctionProperty& operator=(TransferFunctionProperty&& rhs) = delete;
    virtual TransferFunctionProperty* clone() const override;
    virtual ~TransferFunctionProperty();

    TransferFunction& get();
    const TransferFunction& get() const;
    TransferFunctionProperty& set(const TransferFunction& tf);

    const TransferFunction& operator*() const;
    TransferFunction& operator*();
    const TransferFunction* operator->() const;
    TransferFunction* operator->();

    TransferFunctionProperty& setZoomH(double zoomHMin, double zoomHMax);
    const dvec2& getZoomH() const;

    TransferFunctionProperty& setZoomV(double zoomVMin, double zoomVMax);
    const dvec2& getZoomV() const;

    /**
     * Set the HistogramMode to control how to scale the histogram
     * The options are:
     *
     * * Off Don't show any histograms
     * * All Make sure all the bars are fully visible
     * * P99 Make sure 99% of the bars are fully visible
     * * P95 Make sure 95% of the bars are fully visible
     * * P90 Make sure 90% of the bars are fully visible
     * * Log Apply logarithmic scaling to each bar.
     *
     */
    TransferFunctionProperty& setHistogramMode(HistogramMode mode);
    HistogramMode getHistogramMode() const;

    /**
     * Set the HistogramSelection. The selection determine which of the histograms from the
     * volume in the optional volume port to show. The selection is a bitset, up to 32
     * histograms are supported. By default all available histograms will be shown.
     */
    TransferFunctionProperty& setHistogramSelection(HistogramSelection selection);
    HistogramSelection getHistogramSelection() const;

    const TFData& data() const { return data_; }

    template <typename T>
    const T* getRepresentation() {
        if (invalidLookup_) {
            lookup_.calculate(tf_);
            invalidLookup_ = false;
        }
        return lookup_.getRepresentation<T>();
    }
    size_t getLookUpTableSize() const { return lookup_.getSize(); }
    void setLookUpTableSize(size_t size) { lookup_.setSize(size); }

    virtual TransferFunctionProperty& setCurrentStateAsDefault() override;
    TransferFunctionProperty& setDefault(const TransferFunction& tf);
    virtual TransferFunctionProperty& resetToDefaultState() override;

    virtual void serialize(Serializer& s) const override;
    virtual void deserialize(Deserializer& d) override;

    virtual void set(const Property* property) override;
    void set(const TransferFunctionProperty* p);
    void set(const IsoTFProperty* p);

    // Override TFPrimitiveSetObserver
    virtual void onTFPrimitiveAdded(const TFPrimitiveSet& set, TFPrimitive& p) override;
    virtual void onTFPrimitiveRemoved(const TFPrimitiveSet& set, TFPrimitive& p) override;
    virtual void onTFPrimitiveChanged(const TFPrimitiveSet& set, const TFPrimitive& p) override;
    virtual void onTFModeChanged(const TFPrimitiveSet& set, PrimitiveSetMode type) override;

    virtual void onTFBeginBulkUpdate(const TFPrimitiveSet& set) override;
    virtual void onTFEndBulkUpdate(const TFPrimitiveSet& set) override;

private:
    ValueWrapper<TransferFunction> tf_;

    ValueWrapper<dvec2> zoomH_;
    ValueWrapper<dvec2> zoomV_;
    ValueWrapper<HistogramMode> histogramMode_;
    ValueWrapper<HistogramSelection> histogramSelection_;

    TFLookupTable lookup_;
    TFData data_;
    bool invalidLookup_;
    int bulkUpdateDepth_;
    bool bulkModified_;
};

}  // namespace inviwo
