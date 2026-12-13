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

#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/buffer/bufferwebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/volume/volumewebgpu.h>

#include <inviwo/core/datastructures/buffer/buffer.h>
#include <inviwo/core/datastructures/buffer/bufferram.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/image/layerram.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <inviwo/core/datastructures/representationconverter.h>
#include <inviwo/core/datastructures/representationfactoryobject.h>

#include <type_traits>

namespace inviwo {

namespace {

template <typename Base, typename GPU>
class WebGPUFactory : public RepresentationFactoryObjectTemplate<Base, GPU> {
public:
    explicit WebGPUFactory(webgpu::Runtime& runtime) : runtime_{runtime} {}

    std::unique_ptr<Base> create(const typename Base::ReprOwner* owner) override {
        if constexpr (std::is_same_v<Base, BufferRepresentation>) {
            return std::make_unique<GPU>(runtime_, owner->getSize(), owner->getDataFormat(),
                                         owner->getBufferUsage(), owner->getBufferTarget());
        } else {
            return std::make_unique<GPU>(runtime_, owner->config().reprConfig());
        }
    }

private:
    webgpu::Runtime& runtime_;
};

template <typename Src, typename Dst>
void updateLayout(const Src& src, Dst& dst) {
    if (src.getDataFormat() != dst.getDataFormat()) {
        throw ConverterException("Cannot change format when updating a WebGPU representation");
    }
    if constexpr (std::is_base_of_v<BufferRepresentation, Src>) {
        dst.setSize(src.getSize());
    } else {
        dst.setDimensions(src.getDimensions());
        dst.setSwizzleMask(src.getSwizzleMask());
        dst.setWrapping(src.getWrapping());
        dst.setInterpolation(src.getInterpolation());
    }
}

template <typename Base, typename RAM, typename GPU>
class Upload : public RepresentationConverterType<Base, RAM, GPU> {
public:
    explicit Upload(webgpu::Runtime& runtime) : runtime_{runtime} {}

    std::shared_ptr<GPU> createFrom(std::shared_ptr<const RAM> src) const override {
        std::shared_ptr<GPU> dst;
        if constexpr (std::is_same_v<Base, BufferRepresentation>) {
            dst = std::make_shared<GPU>(runtime_, src->getSize(), src->getDataFormat(),
                                        src->getBufferUsage(), src->getBufferTarget());
        } else {
            dst = std::make_shared<GPU>(runtime_, src->config());
        }
        update(src, dst);
        return dst;
    }

    void update(std::shared_ptr<const RAM> src, std::shared_ptr<GPU> dst) const override {
        updateLayout(*src, *dst);
        dst->upload({static_cast<const std::byte*>(src->getData()), dst->sizeInBytes()});
    }

private:
    webgpu::Runtime& runtime_;
};

template <typename Base, typename GPU, typename RAM>
class Download : public RepresentationConverterType<Base, GPU, RAM> {
public:
    std::shared_ptr<RAM> createFrom(std::shared_ptr<const GPU> src) const override {
        std::shared_ptr<RAM> dst;
        if constexpr (std::is_same_v<Base, BufferRepresentation>) {
            dst = createBufferRAM(src->getSize(), src->getDataFormat(), src->getBufferUsage(),
                                  src->getBufferTarget());
        } else if constexpr (std::is_same_v<Base, LayerRepresentation>) {
            dst = createLayerRAM(src->config());
        } else {
            dst =
                createVolumeRAM(src->getDimensions(), src->getDataFormat(), nullptr,
                                src->getSwizzleMask(), src->getInterpolation(), src->getWrapping());
        }
        if (!dst) throw ConverterException("Could not allocate RAM for WebGPU download");
        update(src, dst);
        return dst;
    }

    void update(std::shared_ptr<const GPU> src, std::shared_ptr<RAM> dst) const override {
        updateLayout(*src, *dst);
        src->download({static_cast<std::byte*>(dst->getData()), src->sizeInBytes()});
    }
};

}  // namespace

void WebGPUModule::registerRepresentations() {
    const auto add = [this]<typename Base, typename RAM, typename GPU>() {
        registerRepresentationFactoryObject<Base>(
            std::make_unique<WebGPUFactory<Base, GPU>>(*runtime_));
        registerRepresentationConverter<Base>(std::make_unique<Upload<Base, RAM, GPU>>(*runtime_));
        registerRepresentationConverter<Base>(std::make_unique<Download<Base, GPU, RAM>>());
    };
    add.operator()<BufferRepresentation, BufferRAM, BufferWebGPU>();
    add.operator()<LayerRepresentation, LayerRAM, LayerWebGPU>();
    add.operator()<VolumeRepresentation, VolumeRAM, VolumeWebGPU>();
}

}  // namespace inviwo
