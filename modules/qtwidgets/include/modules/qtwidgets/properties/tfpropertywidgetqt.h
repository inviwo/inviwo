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

#include <modules/qtwidgets/qtwidgetsmoduledefine.h>

#include <modules/qtwidgets/inviwowidgetsqt.h>
#include <modules/qtwidgets/properties/propertywidgetqt.h>
#include <modules/qtwidgets/tf/tfpropertydialog.h>

#include <memory>
#include <variant>

class QMenu;
class QResizeEvent;
class QShowEvent;
class QWidget;

namespace inviwo {

class EditableLabelQt;
class IsoTFProperty;
class IsoValueProperty;
class TFPushButton;
class TransferFunctionProperty;

class IVW_MODULE_QTWIDGETS_API TFPropertyWidgetQt : public PropertyWidgetQt {
public:
    explicit TFPropertyWidgetQt(TransferFunctionProperty* property);
    virtual ~TFPropertyWidgetQt();

    virtual void updateFromProperty() override;
    virtual bool hasEditorWidget() const override;
    virtual TFPropertyDialog* getEditorWidget() override;

    virtual void setReadOnly(bool readonly) override;

protected:
    virtual std::unique_ptr<QMenu> getContextMenu() override;

    TransferFunctionProperty* tfProperty() const;

private:
    void initEditor();
    EditableLabelQt* label_ = nullptr;
    TFPushButton* btnOpenTF_ = nullptr;
    std::unique_ptr<TFPropertyDialog> tfDialog_ = nullptr;
};

class IVW_MODULE_QTWIDGETS_API TFPushButton : public IvwPushButton, public TFPrimitiveSetObserver {
public:
    explicit TFPushButton(TransferFunctionProperty* property, QWidget* parent = nullptr);
    explicit TFPushButton(IsoValueProperty* property, QWidget* parent = nullptr);
    explicit TFPushButton(IsoTFProperty* property, QWidget* parent = nullptr);

    TFPushButton(const TFPushButton& rhs) = delete;
    TFPushButton& operator=(const TFPushButton& rhs) = delete;
    TFPushButton(TFPushButton&& rhs) = delete;
    TFPushButton& operator=(TFPushButton&& rhs) = delete;

    virtual ~TFPushButton() = default;

private:
    void updateIcon();

    void onTFPrimitiveAdded(const TFPrimitiveSet& set, TFPrimitive& p) override;
    void onTFPrimitiveRemoved(const TFPrimitiveSet& set, TFPrimitive& p) override;
    void onTFPrimitiveChanged(const TFPrimitiveSet& set, const TFPrimitive& p) override;
    void onTFModeChanged(const TFPrimitiveSet& set, PrimitiveSetMode mode) override;
    void onTFBeginBulkUpdate(const TFPrimitiveSet& set) override;
    void onTFEndBulkUpdate(const TFPrimitiveSet& set) override;

    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    std::variant<TransferFunctionProperty*, IsoValueProperty*, IsoTFProperty*> property_;
    int bulkUpdateDepth_;
};

}  // namespace inviwo
