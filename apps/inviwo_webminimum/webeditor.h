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

#include <QWidget>
#include <memory>

class QBoxLayout;
class QButtonGroup;
class QLabel;
class QSplitter;

namespace inviwo {

class HelpWidget;
class InviwoApplication;
class NetworkEditor;
class NetworkEditorView;
class Processor;
class ProcessorListWidget;
class PropertyListWidget;
class UndoManager;

class WebEditor : public QWidget {
public:
    explicit WebEditor(InviwoApplication& app);
    void workspaceLoaded();
    void filesChanged();

private:
    enum class Panel { None, Processors, Properties, Help };
    void showPanel(Panel panel);
    Processor* selectedProcessor() const;
    void addProcessor(const std::shared_ptr<Processor>& processor);
    void resizeEvent(QResizeEvent* event) override;

    NetworkEditor* scene_;
    NetworkEditorView* view_;
    UndoManager* undo_;
    QBoxLayout* toolbar_;
    QSplitter* sidebar_;
    PropertyListWidget* properties_;
    QWidget* browser_;
    QLabel* addHint_;
    ProcessorListWidget* processors_;
    HelpWidget* help_;
    QButtonGroup* panels_;
    Panel panel_ = Panel::None;
    bool listBuilt_ = false;
};

}  // namespace inviwo
