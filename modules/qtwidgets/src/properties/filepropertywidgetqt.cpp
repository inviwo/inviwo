/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2012-2026 Inviwo Foundation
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

#include <modules/qtwidgets/properties/filepropertywidgetqt.h>

#include <inviwo/core/properties/fileproperty.h>
#include <inviwo/core/properties/propertysemantics.h>
#include <inviwo/core/util/filedialogstate.h>
#include <inviwo/core/util/fileextension.h>
#include <inviwo/core/util/filesystem.h>
#include <modules/qtwidgets/editablelabelqt.h>
#include <modules/qtwidgets/filepathlineeditqt.h>
#ifdef Q_OS_WASM
#include <emscripten/emscripten.h>
#endif
#include <modules/qtwidgets/inviwofiledialog.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/properties/propertywidgetqt.h>
#include <modules/qtwidgets/properties/texteditorwidgetqt.h>

#include <string>
#include <vector>

#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QList>
#include <QMimeData>
#include <QSizePolicy>
#include <QString>
#include <QToolButton>
#include <QUrl>
#include <QWidget>

namespace inviwo {

#ifdef Q_OS_WASM
EM_JS(void, showFilePicker, (const char* path), { Module['showFiles'](UTF8ToString(path)); });
#endif

class PropertyEditorWidget;

FilePropertyWidgetQt::FilePropertyWidgetQt(FileProperty* property)
    : PropertyWidgetQt(property)
    , property_(property)
    , lineEdit_{new FilePathLineEditQt(this)}
    , hWidgetLayout_(new QHBoxLayout()) {

    setFocusPolicy(lineEdit_->focusPolicy());
    setFocusProxy(lineEdit_);
    setAcceptDrops(true);

    auto* hLayout = new QHBoxLayout();
    setSpacingAndMargins(hLayout);
    setLayout(hLayout);
    hLayout->addWidget(new EditableLabelQt(this, property_));

    {
        hWidgetLayout_->setContentsMargins(0, 0, 0, 0);
        auto* widget = new QWidget();
        widget->setLayout(hWidgetLayout_);
        setHorizontalStretch(widget);
        hLayout->addWidget(widget);
    }

    {
        connect(lineEdit_, &FilePathLineEditQt::pathChanged, this,
                [this](const std::filesystem::path& path) {
                    util::exceptionGuard([&]() { property_->set(path); });
                });
        setHorizontalStretch(lineEdit_);
        hWidgetLayout_->addWidget(lineEdit_);
    }

#ifndef Q_OS_WASM
    {
        auto* revealButton = new QToolButton(this);
        revealButton->setIcon(QIcon(":/svgicons/about-enabled.svg"));
        hWidgetLayout_->addWidget(revealButton);
        connect(revealButton, &QToolButton::pressed, this, [&]() {
            const auto dir = std::filesystem::is_directory(property_->get())
                                 ? property_->get()
                                 : property_->get().parent_path();

            QDesktopServices::openUrl(
                QUrl(utilqt::toQString("file:///" + dir.string()), QUrl::TolerantMode));
        });
    }

#endif

    {
        auto* openButton = new QToolButton(this);
        openButton->setIcon(QIcon(":/svgicons/open.svg"));
        hWidgetLayout_->addWidget(openButton);
#ifdef Q_OS_WASM
        openButton->setVisible(property_->getAcceptMode() == AcceptMode::Open);
        connect(openButton, &QToolButton::clicked, this, &FilePropertyWidgetQt::setPropertyValue);
#else
        connect(openButton, &QToolButton::pressed, this, &FilePropertyWidgetQt::setPropertyValue);
#endif
    }

    if (property_->getSemantics() == PropertySemantics::TextEditor) {
        addEditor();
    }

    updateFromProperty();
}

void FilePropertyWidgetQt::initEditor() {
    editor_ = std::make_unique<TextEditorDockWidget>(property_);
}

void FilePropertyWidgetQt::addEditor() {
    auto* edit = new QToolButton();
    edit->setIcon(QIcon(":/svgicons/edit.svg"));
    edit->setToolTip("Edit String");
    hWidgetLayout_->addWidget(edit);
    connect(edit, &QToolButton::clicked, this, [this]() {
        if (!editor_) initEditor();
        editor_->updateFromProperty();
        editor_->setVisible(true);
    });
}

void FilePropertyWidgetQt::setPropertyValue() {
#ifdef Q_OS_WASM
    showFilePicker(property_->getPath().data());
#else
    InviwoFileDialog fileDialog(nullptr, property_->getDisplayName(), property_->getContentType(),
                                property_->get());

    fileDialog.setAcceptMode(property_->getAcceptMode());
    fileDialog.setFileMode(property_->getFileMode());
    fileDialog.addExtensions(property_->getNameFilters());
    fileDialog.setSelectedExtension(property_->getSelectedExtension());

    if (fileDialog.exec()) {
        util::exceptionGuard([&]() {
            property_->set(fileDialog.getSelectedFile(), fileDialog.getSelectedFileExtension());
        });
    }
#endif
}

void FilePropertyWidgetQt::dropEvent(QDropEvent* drop) {
    const auto* mimeData = drop->mimeData();
    if (!mimeData->urls().empty()) {
        auto url = mimeData->urls().front();
        util::exceptionGuard([&]() { property_->set(utilqt::toPath(url.toLocalFile())); });
        drop->accept();
    } else {
        drop->ignore();
    }
}

void FilePropertyWidgetQt::dragEnterEvent(QDragEnterEvent* event) {
    const auto* mimeData = event->mimeData();
    if (!mimeData->urls().empty()) {
        const auto url = mimeData->urls().front();
        const auto file = utilqt::toPath(url.toLocalFile());

        switch (property_->getFileMode()) {
            case FileMode::AnyFile:
            case FileMode::ExistingFile:
            case FileMode::ExistingFiles: {
                if (property_->matchesAnyNameFilter(file)) {
                    event->accept();
                    return;
                }
                break;
            }
            case FileMode::Directory: {
                if (std::filesystem::is_directory(file)) {
                    event->accept();
                    return;
                }
                break;
            }
        }
    }

    event->ignore();
}

void FilePropertyWidgetQt::dragMoveEvent(QDragMoveEvent* event) {
    event->setAccepted(event->mimeData()->hasUrls());
}

bool FilePropertyWidgetQt::requestFile() {
    setPropertyValue();
    return !property_->get().empty();
}

bool FilePropertyWidgetQt::hasEditorWidget() const { return true; }

PropertyEditorWidget* FilePropertyWidgetQt::getEditorWidget() {
    if (!editor_) {
        initEditor();
    }
    return editor_.get();
}

void FilePropertyWidgetQt::updateFromProperty() {
    lineEdit_->setPath(property_->get());
    lineEdit_->setAcceptMode(property_->getAcceptMode());
    lineEdit_->setFileMode(property_->getFileMode());
}

}  // namespace inviwo
