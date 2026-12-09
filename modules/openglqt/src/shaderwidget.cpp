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

#include <modules/openglqt/shaderwidget.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/util/colorconversion.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/logcentral.h>
#include <inviwo/core/util/raiiutils.h>
#include <modules/opengl/shader/shadermanager.h>
#include <modules/opengl/shader/shaderobject.h>
#include <modules/opengl/shader/shaderresource.h>
#include <modules/opengl/shader/stringshaderresource.h>
#include <modules/opengl/shader/fileshaderresource.h>
#include <modules/openglqt/glslsyntaxhighlight.h>
#include <modules/qtwidgets/codeedit.h>
#include <modules/qtwidgets/inviwodockwidget.h>
#include <modules/qtwidgets/inviwoqtutils.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <QAction>
#include <QDockWidget>
#include <QEvent>
#include <QFlags>
#include <QIcon>
#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QSizeF>
#include <QString>
#include <QTextDocument>
#include <QWidget>
#include <Qt>
#include <fmt/base.h>
#include <fmt/format.h>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <QMainWindow>
#include <QMessageBox>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QToolBar>

class QCloseEvent;

namespace inviwo {

ShaderWidget::ShaderWidget(ShaderObject* obj, std::string_view label, QWidget* parent)
    : InviwoDockWidget(
          utilqt::toQString(fmt::format("{}{}[*]", obj->getFileName(),
                                        (label.empty() ? "" : fmt::format(" ({})", label)))),
          parent, "ShaderEditorWidget")
    , obj_{obj}
    , shaderObjOnChange_{obj->onChange([this](ShaderObject*) { shaderObjectChanged(); })}
    , shaderCode_(new CodeEdit{this}) {
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    resize(utilqt::emToPx(this, QSizeF(50, 70)));  // default size
    setFloating(true);
    setSticky(false);

    auto* mainWindow = new QMainWindow();
    mainWindow->setContextMenuPolicy(Qt::NoContextMenu);
    auto* toolBar = new QToolBar();
    toolBar->setObjectName("ShaderWidgetToolBar");
    mainWindow->addToolBar(toolBar);
    toolBar->setFloatable(false);
    toolBar->setMovable(false);
    setWidget(mainWindow);

    auto settings = InviwoApplication::getPtr()->getSettingsByType<GLSLSyntaxHighlight>();
    codeCallbacks_ = utilqt::setGLSLSyntaxHighlight(shaderCode_->syntaxHighlighter(), *settings);

    shaderCode_->setObjectName("shaderwidgetcode");
    shaderCode_->setPlainText(utilqt::toQString(obj->print(false, false)));

    apply_ = toolBar->addAction(QIcon(":/svgicons/run-script.svg"), tr("&Apply Changes"));
    apply_->setToolTip(
        "Replace the ShaderResource in the shader with a with this content. The "
        "changes will only affect this shader and will not be persistent.");
    apply_->setShortcut(Qt::CTRL | Qt::Key_R);
    apply_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    mainWindow->addAction(apply_);
    connect(apply_, &QAction::triggered, this, &ShaderWidget::apply);

    save_ = toolBar->addAction(QIcon(":/svgicons/save.svg"), tr("&Save Shader"));
    save_->setToolTip(
        "If a FileShaderResource saves changes to disk, changes will be persistent "
        "and all shaders using the file will be reloaded. If a StringShaderResource "
        "updates the string, changes will affect all shaders using the resource but will not be "
        "persistent.");
    save_->setShortcut(QKeySequence::Save);
    save_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    mainWindow->addAction(save_);
    connect(save_, &QAction::triggered, this, &ShaderWidget::save);

    revert_ = toolBar->addAction(QIcon(":/svgicons/revert.svg"), tr("Revert"));
    revert_->setToolTip("Revert changes");
    revert_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    revert_->setEnabled(false);
    QObject::connect(shaderCode_, &QPlainTextEdit::modificationChanged, revert_,
                     &QAction::setEnabled);
    QObject::connect(revert_, &QAction::triggered, this, &ShaderWidget::revert);

    const QPixmap enabled(":/svgicons/precompiled-enabled.svg");
    const QPixmap disabled(":/svgicons/precompiled-disabled.svg");
    QIcon preicon;
    preicon.addPixmap(enabled, QIcon::Normal, QIcon::Off);
    preicon.addPixmap(disabled, QIcon::Normal, QIcon::On);

    preprocess_ = toolBar->addAction(preicon, "Show Preprocessed Shader");
    preprocess_->setChecked(false);
    preprocess_->setCheckable(true);

    auto* replaceWithPreprocess = toolBar->addAction(QIcon(":/svgicons/precompiled-replace.svg"),
                                                     "Replace with Preprocessed Shader");
    replaceWithPreprocess->setChecked(false);
    replaceWithPreprocess->setCheckable(false);

    QObject::connect(
        preprocess_, &QAction::toggled, this, [this, replaceWithPreprocess](bool checked) {
            if (checked && shaderCode_->document()->isModified()) {
                QMessageBox msgBox(
                    QMessageBox::Question, "Shader Editor", "Do you want to save unsaved changes?",
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);

                const auto ret = msgBox.exec();
                if (ret == static_cast<int>(QMessageBox::Save)) {
                    this->save();
                } else if (ret == static_cast<int>(QMessageBox::Cancel)) {
                    const QSignalBlocker block(preprocess_);
                    preprocess_->setChecked(false);
                    return;
                }
            }
            replaceWithPreprocess->setEnabled(!checked);
            updateState();
        });

    QObject::connect(replaceWithPreprocess, &QAction::triggered, this, [this]() {
        shaderCode_->setPlainText(utilqt::toQString(obj_->getPreprocessed()));
    });

    toolBar->addSeparator();
    auto undo = toolBar->addAction(QIcon(":/svgicons/undo.svg"), "&Undo");
    undo->setShortcut(QKeySequence::Undo);
    undo->setEnabled(false);
    QObject::connect(undo, &QAction::triggered, this, [this]() { shaderCode_->undo(); });
    QObject::connect(shaderCode_, &QPlainTextEdit::undoAvailable, undo, &QAction::setEnabled);

    auto redo = toolBar->addAction(QIcon(":/svgicons/redo.svg"), "&Redo");
    redo->setShortcut(QKeySequence::Redo);
    redo->setEnabled(false);
    QObject::connect(redo, &QAction::triggered, this, [this]() { shaderCode_->redo(); });
    QObject::connect(shaderCode_, &QPlainTextEdit::redoAvailable, redo, &QAction::setEnabled);

    QObject::connect(shaderCode_, &QPlainTextEdit::modificationChanged, this,
                     &QDockWidget::setWindowModified);

    shaderCode_->installEventFilter(this);
    mainWindow->setCentralWidget(shaderCode_);

    updateState();
    loadState();
}

ShaderWidget::~ShaderWidget() = default;

void ShaderWidget::closeEvent(QCloseEvent* event) {
    if (shaderCode_->document()->isModified()) {
        QMessageBox msgBox(QMessageBox::Question, "Shader Editor",
                           "Do you want to save unsaved changes?",
                           QMessageBox::Save | QMessageBox::Discard, this);

        const auto ret = msgBox.exec();
        if (ret == static_cast<int>(QMessageBox::Save)) {
            save();
        } else if (ret == static_cast<int>(QMessageBox::Cancel)) {
            return;
        }
    }
    InviwoDockWidget::closeEvent(event);
}

bool ShaderWidget::eventFilter(QObject* obj, QEvent* event) {
    if (event->type() == QEvent::FocusIn) {
        if (fileChangedInBackground_) {
            queryReloadFile();
        }
        return false;
    } else {
        // standard event processing
        return QObject::eventFilter(obj, event);
    }
}

void ShaderWidget::save() {
    ignoreNextUpdate_ = true;

    // get the non-const version from the manager.
    if (const auto resource =
            ShaderManager::getPtr()->getShaderResource(obj_->getResource()->key())) {
        resource->setSource(utilqt::fromQString(shaderCode_->toPlainText()));
        shaderCode_->document()->setModified(false);
    } else {
        log::warn(
            "Could not save. The ShaderResource \"{}\" was not found in the ShaderManager. It "
            "needs to be registered with the ShaderManager for saving to work.",
            obj_->getResource()->key());
    }
}

void ShaderWidget::apply() {
    ignoreNextUpdate_ = true;

    if (!orignal_) {
        orignal_ = obj_->getResource();
    }

    const auto tmp = std::make_shared<StringShaderResource>(
        "[tmp]", utilqt::fromQString(shaderCode_->toPlainText()));
    obj_->setResource(tmp);
    setWindowTitle("<tmp file>[*]");
    revert_->setEnabled(true);
    shaderCode_->document()->setModified(false);
}

void ShaderWidget::revert() {
    if (orignal_) {
        ignoreNextUpdate_ = true;
        obj_->setResource(orignal_);
        setWindowTitle(utilqt::toQString(obj_->getFileName()) + "[*]");
        orignal_ = nullptr;
    }
    updateState();
}

void ShaderWidget::updateState() {
    const bool checked = preprocess_->isChecked();
    const auto code = obj_->print(false, checked);

    const auto vPosition = shaderCode_->verticalScrollBar()->value();
    const auto hPosition = shaderCode_->horizontalScrollBar()->value();
    shaderCode_->setPlainText(utilqt::toQString(code));
    shaderCode_->verticalScrollBar()->setValue(vPosition);
    shaderCode_->horizontalScrollBar()->setValue(hPosition);

    if (checked) {
        const auto lines = std::count(code.begin(), code.end(), '\n') + 1;
        std::string::size_type width = 0;
        for (size_t l = 0; std::cmp_less(l, lines); ++l) {
            const auto info = obj_->resolveLine(l);
            const auto pos = info.first.find_last_of('/');
            width = std::max(width, info.first.size() - (pos + 1));  // note string::npos+1==0
        }
        const auto numberSize = std::to_string(lines).size();
        shaderCode_->setLineAnnotation([this, width, numberSize](int line) {
            const auto&& [tag, num] = obj_->resolveLine(line - 1);
            const auto pos = tag.find_last_of('/');
            const auto file = std::string_view{tag}.substr(pos + 1);

            return fmt::format(FMT_STRING("{0:<{2}}{1:>{3}}"), file, num, width + 1u, numberSize);
        });
        shaderCode_->setAnnotationSpace(
            [width, numberSize](int) { return static_cast<int>(width + 1 + numberSize); });

        shaderCode_->setLineAnnotationColor([this](int line, vec4 org) {
            const auto&& [tag, num] = obj_->resolveLine(line - 1);
            if (const auto pos = tag.find_first_of('['); pos != std::string::npos) {
                const auto resource = std::string_view{tag}.substr(0, pos);

                const auto hsv = color::rgb2hsv(vec3(org));
                const auto randH = static_cast<double>(std::hash<std::string_view>{}(resource)) /
                                   static_cast<double>(std::numeric_limits<size_t>::max());

                const auto adjusted =
                    vec4{color::hsv2rgb(vec3(static_cast<float>(randH), std::max(0.75f, hsv.y),
                                             std::max(0.25f, hsv.z))),
                         org.w};
                return adjusted;
            } else {
                return org;
            }
        });

    } else {
        shaderCode_->setLineAnnotation([](int line) { return std::to_string(line); });
        shaderCode_->setLineAnnotationColor([](int, vec4 org) { return org; });
        shaderCode_->setAnnotationSpace([](int maxDigits) { return maxDigits; });
    }

    shaderCode_->setReadOnly(checked);
    save_->setEnabled(!checked);
    apply_->setEnabled(!checked);
    preprocess_->setText(checked ? "Show Plain Shader Only" : "Show Preprocessed Shader");
    shaderCode_->document()->setModified(false);
}

inline void ShaderWidget::queryReloadFile() {
    if (preprocess_->isChecked()) {
        const util::KeepTrueWhileInScope guard{&reloadQueryInProgress_};
        updateState();
        fileChangedInBackground_ = false;
        return;
    }

    auto children = findChildren<QWidget*>();
    const auto focus = std::ranges::any_of(children, [](auto w) { return w->hasFocus(); });
    if (focus && fileChangedInBackground_ && !reloadQueryInProgress_) {
        const util::KeepTrueWhileInScope guard{&reloadQueryInProgress_};
        const std::string msg =
            "The shader source has been modified, do you want to reload its content?";

        QMessageBox msgBox(QMessageBox::Question, "Shader Editor", utilqt::toQString(msg),
                           QMessageBox::Yes | QMessageBox::No, this);
        msgBox.setWindowModality(Qt::WindowModal);

        if (msgBox.exec() == QMessageBox::Yes) {
            updateState();
        } else {
            shaderCode_->document()->setModified(true);
        }
        fileChangedInBackground_ = false;
    }
}

void ShaderWidget::shaderObjectChanged() {
    if (ignoreNextUpdate_) {
        ignoreNextUpdate_ = false;
        return;
    }

    fileChangedInBackground_ = true;
    queryReloadFile();
}

}  // namespace inviwo
