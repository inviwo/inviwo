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

#include <modules/qtwidgets/properties/multifilepropertywidgetqt.h>

#include <inviwo/core/properties/multifileproperty.h>
#include <inviwo/core/util/filedialogstate.h>
#include <inviwo/core/util/fileextension.h>
#include <inviwo/core/util/filesystem.h>
#include <inviwo/core/util/assertion.h>  // IWYU pragma: keep
#include <modules/qtwidgets/editablelabelqt.h>
#include <modules/qtwidgets/filepathlineeditqt.h>
#ifdef Q_OS_WASM
#include <emscripten/emscripten.h>
#endif
#include <modules/qtwidgets/inviwofiledialog.h>
#include <modules/qtwidgets/properties/propertywidgetqt.h>
#include <modules/qtwidgets/inviwoqtutils.h>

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
#include <QStringList>
#include <QToolButton>
#include <QUrl>
#include <QWidget>

class QHBoxLayout;

namespace inviwo {

#ifdef Q_OS_WASM
EM_JS(void, showMultiFilePicker, (const char* path), { Module['showFiles'](UTF8ToString(path)); });
#endif

MultiFilePropertyWidgetQt::MultiFilePropertyWidgetQt(MultiFileProperty* property)
    : PropertyWidgetQt(property), property_(property), lineEdit_{new FilePathLineEditQt(this)} {

    setFocusPolicy(lineEdit_->focusPolicy());
    setFocusProxy(lineEdit_);
    setAcceptDrops(true);

    auto* hLayout = new QHBoxLayout();
    setSpacingAndMargins(hLayout);
    setLayout(hLayout);
    hLayout->addWidget(new EditableLabelQt(this, property_));
    auto* hWidgetLayout = new QHBoxLayout();

    {
        hWidgetLayout->setContentsMargins(0, 0, 0, 0);
        auto* widget = new QWidget();
        widget->setLayout(hWidgetLayout);
        setHorizontalStretch(widget);
        hLayout->addWidget(widget);
    }

    {
        connect(lineEdit_, &FilePathLineEditQt::pathChanged, this,
                [this](const std::filesystem::path& path) {
                    util::exceptionGuard([&]() { property_->set(path); });
                });
        setHorizontalStretch(lineEdit_);
        hWidgetLayout->addWidget(lineEdit_);
    }

#ifndef Q_OS_WASM
    {
        auto* revealButton = new QToolButton(this);
        revealButton->setIcon(QIcon(":/svgicons/about-enabled.svg"));
        hWidgetLayout->addWidget(revealButton);
        connect(revealButton, &QToolButton::pressed, this, [&]() {
            const auto fileName = (!property_->get().empty() ? property_->get().front() : "");
            const auto dir =
                std::filesystem::is_directory(fileName) ? fileName : fileName.parent_path();

            QDesktopServices::openUrl(
                QUrl(QString::fromStdString("file:///" + dir.string()), QUrl::TolerantMode));
        });
    }
#endif
    {
        auto* openButton = new QToolButton(this);
        openButton->setIcon(QIcon(":/svgicons/open.svg"));
        hWidgetLayout->addWidget(openButton);
#ifdef Q_OS_WASM
        openButton->setVisible(property_->getAcceptMode() == AcceptMode::Open);
        connect(openButton, &QToolButton::clicked, this,
                &MultiFilePropertyWidgetQt::setPropertyValue);
#else
        connect(openButton, &QToolButton::pressed, this,
                &MultiFilePropertyWidgetQt::setPropertyValue);
#endif
    }

    updateFromProperty();
}

void MultiFilePropertyWidgetQt::setPropertyValue() {
#ifdef Q_OS_WASM
    showMultiFilePicker(property_->getPath().data());
#else
    const auto fileName = property_->front() ? *property_->front() : std::filesystem::path{};

    InviwoFileDialog fileDialog(nullptr, property_->getDisplayName(), property_->getContentType(),
                                fileName);

    fileDialog.setAcceptMode(property_->getAcceptMode());
    fileDialog.setFileMode(property_->getFileMode());
    fileDialog.addExtensions(property_->getNameFilters());
    fileDialog.setSelectedExtension(property_->getSelectedExtension());

    if (fileDialog.exec()) {
        util::exceptionGuard([&]() {
            property_->set(fileDialog.getSelectedFiles(), fileDialog.getSelectedFileExtension());
        });
    }
#endif
}

void MultiFilePropertyWidgetQt::dropEvent(QDropEvent* drop) {
    const auto* mimeData = drop->mimeData();
    if (!mimeData->urls().empty()) {
        std::vector<std::filesystem::path> paths;
        for (auto&& url : mimeData->urls()) {
            paths.push_back(utilqt::toPath(url.toLocalFile()));
        }
        util::exceptionGuard([&]() { property_->set(paths); });
        drop->accept();
    } else {
        drop->ignore();
    }
}

void MultiFilePropertyWidgetQt::dragEnterEvent(QDragEnterEvent* event) {
    const auto* mimeData = event->mimeData();
    bool matches = !mimeData->urls().empty();
    for (auto&& url : mimeData->urls()) {
        const auto file = utilqt::toPath(url.toLocalFile());

        switch (property_->getFileMode()) {
            case FileMode::AnyFile:
            case FileMode::ExistingFile:
            case FileMode::ExistingFiles: {
                if (!property_->matchesAnyNameFilter(file)) {
                    matches = false;
                }
                break;
            }
            case FileMode::Directory: {
                if (!std::filesystem::is_directory(file)) {
                    matches = false;
                }
                break;
            }
        }
    }

    event->setAccepted(matches);
}

void MultiFilePropertyWidgetQt::dragMoveEvent(QDragMoveEvent* event) {
    event->setAccepted(event->mimeData()->hasUrls());
}

bool MultiFilePropertyWidgetQt::requestFile() {
    setPropertyValue();
    return !property_->get().empty();
}

void MultiFilePropertyWidgetQt::updateFromProperty() {
    lineEdit_->setPath(property_->front() ? *property_->front() : std::filesystem::path{});
    lineEdit_->setAcceptMode(property_->getAcceptMode());
    lineEdit_->setFileMode(property_->getFileMode());
}

}  // namespace inviwo
