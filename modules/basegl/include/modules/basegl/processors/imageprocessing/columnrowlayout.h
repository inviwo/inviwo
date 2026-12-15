/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2021-2026 Inviwo Foundation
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

#include <modules/basegl/baseglmoduledefine.h>
#include <modules/base/processors/columnrowlayoutbase.h>
#include <inviwo/core/processors/processorinfo.h>
#include <inviwo/core/properties/boolcompositeproperty.h>
#include <inviwo/core/properties/stringproperty.h>
#include <modules/basegl/rendering/splitterrenderer.h>
#include <modules/fontrendering/properties/fontproperty.h>
#include <modules/fontrendering/textrenderer.h>
#include <modules/opengl/shader/shader.h>
#include <modules/opengl/rendering/texturequadrenderer.h>

namespace inviwo {

class IVW_MODULE_BASEGL_API Layout : public ColumnRowLayoutBase {
public:
    void process() override;

protected:
    explicit Layout(layout::Arrangement arrangement = layout::Arrangement::Row);

private:
    void updateLabelTextures();
    SplitterRenderer horizontalRenderer_;
    SplitterRenderer verticalRenderer_;

    BoolCompositeProperty labels_;
    StringProperty format_;
    FontProperty font_;
    FloatVec4Property color_;
    FloatVec2Property position_;
    IntVec2Property offset_;

    Shader shader_;
    std::vector<float> splits_;

    TextRenderer textRenderer_;
    std::vector<std::string> textLabels_;
    std::vector<TextTextureObject> textObjects_;
    TextureQuadRenderer textureRenderer_;
};

class IVW_MODULE_BASEGL_API ColumnLayout : public Layout {
public:
    ColumnLayout();
    ColumnLayout(const ColumnLayout&) = delete;
    ColumnLayout(ColumnLayout&&) = delete;
    ColumnLayout& operator=(const ColumnLayout&) = delete;
    ColumnLayout& operator=(ColumnLayout&&) = delete;

    virtual ~ColumnLayout() = default;

    virtual const ProcessorInfo& getProcessorInfo() const override;
    static const ProcessorInfo processorInfo_;
};

class IVW_MODULE_BASEGL_API RowLayout : public Layout {
public:
    RowLayout();
    RowLayout(const RowLayout&) = delete;
    RowLayout(RowLayout&&) = delete;
    RowLayout& operator=(const RowLayout&) = delete;
    RowLayout& operator=(RowLayout&&) = delete;
    virtual ~RowLayout() = default;

    virtual const ProcessorInfo& getProcessorInfo() const override;
    static const ProcessorInfo processorInfo_;
};

class IVW_MODULE_BASEGL_API GridLayout : public Layout {
public:
    GridLayout();
    GridLayout(const GridLayout&) = delete;
    GridLayout(GridLayout&&) = delete;
    GridLayout& operator=(const GridLayout&) = delete;
    GridLayout& operator=(GridLayout&&) = delete;
    virtual ~GridLayout() = default;

    virtual const ProcessorInfo& getProcessorInfo() const override;
    static const ProcessorInfo processorInfo_;
};

}  // namespace inviwo
