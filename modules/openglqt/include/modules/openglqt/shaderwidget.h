/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2015-2026 Inviwo Foundation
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

#include <modules/openglqt/openglqtmoduledefine.h>

#include <modules/opengl/shader/shaderobject.h>
#include <modules/qtwidgets/inviwodockwidget.h>

#include <functional>
#include <memory>
#include <vector>

class QAction;
class QCloseEvent;
class QEvent;
class QObject;
class QWidget;

namespace inviwo {

class ShaderResource;
class CodeEdit;

class IVW_MODULE_OPENGLQT_API ShaderWidget : public InviwoDockWidget {
public:
    explicit ShaderWidget(ShaderObject* obj, std::string_view label = {},
                          QWidget* parent = nullptr);
    virtual ~ShaderWidget();

    virtual bool eventFilter(QObject* obj, QEvent* event) override;

protected:
    virtual void closeEvent(QCloseEvent* event) override;

private:
    void save();
    void apply();
    void revert();

    void updateState();
    void queryReloadFile();

    void shaderObjectChanged();

    ShaderObject* obj_;
    std::shared_ptr<ShaderObject::Callback> shaderObjOnChange_;
    CodeEdit* shaderCode_;
    std::vector<std::shared_ptr<std::function<void()>>> codeCallbacks_;
    QAction* preprocess_;
    QAction* save_;
    QAction* apply_;
    QAction* revert_;
    std::shared_ptr<const ShaderResource> orignal_;

    bool fileChangedInBackground_ = false;
    bool reloadQueryInProgress_ = false;
    bool ignoreNextUpdate_ = false;
};

}  // namespace inviwo
