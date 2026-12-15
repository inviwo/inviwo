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

#include <modules/qtwidgets/properties/tfpropertywidgetqt.h>

#include <inviwo/core/datastructures/transferfunction.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/properties/isotfproperty.h>
#include <inviwo/core/properties/isovalueproperty.h>
#include <inviwo/core/properties/property.h>
#include <inviwo/core/properties/transferfunctionproperty.h>
#include <modules/qtwidgets/editablelabelqt.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/inviwowidgetsqt.h>
#include <modules/qtwidgets/properties/propertywidgetqt.h>
#include <modules/qtwidgets/tf/tfpropertyconcept.h>
#include <modules/qtwidgets/tf/tfpropertydialog.h>
#include <modules/qtwidgets/tf/tfutils.h>

#include <QAction>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QSize>
#include <QSizePolicy>
#include <QWidget>

class QHBoxLayout;

namespace inviwo {

TFPropertyWidgetQt::TFPropertyWidgetQt(TransferFunctionProperty* property)
    : PropertyWidgetQt(property)
    , label_{new EditableLabelQt(this, property)}
    , btnOpenTF_{new TFPushButton(property, this)} {

    btnOpenTF_->setFocusPolicy(Qt::StrongFocus);
    setFocusPolicy(btnOpenTF_->focusPolicy());
    setFocusProxy(btnOpenTF_);

    auto* hLayout = new QHBoxLayout();
    setSpacingAndMargins(hLayout);

    hLayout->addWidget(label_);

    connect(btnOpenTF_, &TFPushButton::clicked, [this]() {
        if (!tfDialog_) {
            initEditor();
            tfDialog_->setVisible(true);
        } else {
            tfDialog_->setVisible(!tfDialog_->isVisible());
        }
    });

    {
        auto* widget = new QWidget(this);
        QSizePolicy sliderPol = widget->sizePolicy();
        sliderPol.setHorizontalStretch(3);
        widget->setSizePolicy(sliderPol);
        auto* vLayout = new QGridLayout();
        widget->setLayout(vLayout);
        vLayout->setContentsMargins(0, 0, 0, 0);
        vLayout->setSpacing(0);

        vLayout->addWidget(btnOpenTF_);
        hLayout->addWidget(widget);
    }

    setLayout(hLayout);
    TFPropertyWidgetQt::updateFromProperty();

    QSizePolicy sp = sizePolicy();
    sp.setVerticalPolicy(QSizePolicy::Fixed);
    setSizePolicy(sp);
}

TFPropertyWidgetQt::~TFPropertyWidgetQt() {
    if (tfDialog_) tfDialog_->hide();
}

TransferFunctionProperty* TFPropertyWidgetQt::tfProperty() const {
    return static_cast<TransferFunctionProperty*>(property_);
}

void TFPropertyWidgetQt::updateFromProperty() {}

bool TFPropertyWidgetQt::hasEditorWidget() const { return true; }

TFPropertyDialog* TFPropertyWidgetQt::getEditorWidget() {
    if (!tfDialog_) {
        initEditor();
    }
    return tfDialog_.get();
}

void TFPropertyWidgetQt::initEditor() {
    tfDialog_ = std::make_unique<TFPropertyDialog>(tfProperty());
}

void TFPropertyWidgetQt::setReadOnly(bool readonly) {
    // We only want to modify the label. The TF preview button needs to be enabled at all times.
    // Otherwise it will not be possible to open the TF editor for read-only TFs.
    // Do _not_ call the base class as this would disable the entire
    // widget.
    label_->setDisabled(readonly);
}

std::unique_ptr<QMenu> TFPropertyWidgetQt::getContextMenu() {
    auto menu = PropertyWidgetQt::getContextMenu();

    menu->addSeparator();

    auto* clearTF = menu->addAction("&Clear TF");
    clearTF->setDisabled(property_->getReadOnly());

    connect(clearTF, &QAction::triggered, this, [this]() {
        const NetworkLock lock(property_);
        tfProperty()->get().clear();
    });

    menu->addSeparator();

    util::addTFPresetsMenu(this, menu.get(), tfProperty());
    util::addTFColorbrewerPresetsMenu(this, menu.get(), tfProperty());
    util::addScientificColorMapsPresetsMenu(this, menu.get(), tfProperty());

    menu->addSeparator();

    auto* importTF = menu->addAction("&Import TF...");
    const auto* exportTF = menu->addAction("&Export TF...");
    importTF->setDisabled(property_->getReadOnly());
    connect(importTF, &QAction::triggered, this, [this]() {
        if (const auto tf = util::importTransferFunctionDialog()) {
            const NetworkLock lock{property_};
            tfProperty()->get() = *tf;
        }
    });
    connect(exportTF, &QAction::triggered, this,
            [this]() { util::exportTransferFunctionDialog(tfProperty()->get()); });

    return menu;
}

TFPushButton::TFPushButton(TransferFunctionProperty* property, QWidget* parent)
    : IvwPushButton(parent), property_{property}, bulkUpdateDepth_{0} {
    property->get().addObserver(this);
}

TFPushButton::TFPushButton(IsoValueProperty* property, QWidget* parent)
    : IvwPushButton(parent), property_{property}, bulkUpdateDepth_{0} {
    property->get().addObserver(this);
}

TFPushButton::TFPushButton(IsoTFProperty* property, QWidget* parent)
    : IvwPushButton(parent), property_{property}, bulkUpdateDepth_{0} {
    property->tf_.get().addObserver(this);
    property->isovalues_.get().addObserver(this);
}

void TFPushButton::updateIcon() {
    if (!isVisible()) return;
    const QSize size = this->size() - QSize(2, 2);
    std::visit([&](auto* prop) { setIcon(utilqt::toQPixmap(*prop, size)); }, property_);
    setIconSize(size);
}

void TFPushButton::onTFPrimitiveAdded(const TFPrimitiveSet&, TFPrimitive&) {
    if (bulkUpdateDepth_ == 0) {
        updateIcon();
    }
}
void TFPushButton::onTFPrimitiveRemoved(const TFPrimitiveSet&, TFPrimitive&) {
    if (bulkUpdateDepth_ == 0) {
        updateIcon();
    }
}
void TFPushButton::onTFPrimitiveChanged(const TFPrimitiveSet&, const TFPrimitive&) {
    if (bulkUpdateDepth_ == 0) {
        updateIcon();
    }
}
void TFPushButton::onTFModeChanged(const TFPrimitiveSet&, PrimitiveSetMode) {
    if (bulkUpdateDepth_ == 0) {
        updateIcon();
    }
}
void TFPushButton::onTFBeginBulkUpdate(const TFPrimitiveSet&) { ++bulkUpdateDepth_; }
void TFPushButton::onTFEndBulkUpdate(const TFPrimitiveSet&) {
    if (bulkUpdateDepth_ == 0) return;
    --bulkUpdateDepth_;
    if (bulkUpdateDepth_ > 0) return;
    updateIcon();
}

void TFPushButton::showEvent(QShowEvent* event) {
    updateIcon();
    IvwPushButton::showEvent(event);
}

void TFPushButton::resizeEvent(QResizeEvent* event) {
    updateIcon();
    IvwPushButton::resizeEvent(event);
}

}  // namespace inviwo
