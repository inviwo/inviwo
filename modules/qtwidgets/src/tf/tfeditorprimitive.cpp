/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2018-2026 Inviwo Foundation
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

#include <modules/qtwidgets/tf/tfeditorprimitive.h>

#include <inviwo/core/datastructures/datamapper.h>
#include <inviwo/core/datastructures/tfprimitive.h>
#include <inviwo/core/datastructures/unitsystem.h>
#include <inviwo/core/util/glmvec.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/tf/tfeditor.h>
#include <modules/qtwidgets/tf/tfcontrolpointconnection.h>

#include <cmath>
#include <cstdlib>

#include <QBrush>
#include <QColor>
#include <QFlags>
#include <QFont>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGuiApplication>
#include <QObject>
#include <QPainter>
#include <QPen>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <Qt>
#include <fmt/base.h>
#include <glm/vec4.hpp>

class QGraphicsSceneMouseEvent;
class QStyleOptionGraphicsItem;
class QWidget;

namespace inviwo {

TFEditorPrimitive::TFEditorPrimitive(TFPrimitive& primitive, PrimitiveSetMode mode)
    : data_(primitive)
    , mode_{mode}
    , isEditing_(false)
    , hovered_(false)
    , label_{nullptr}
    , cachedPosition_{} {

    setFlags(ItemIgnoresTransformations | ItemIsFocusable | ItemIsMovable | ItemIsSelectable |
             ItemSendsGeometryChanges);
    setAcceptHoverEvents(true);

    primitive.addObserver(this);
}

TFPrimitive& TFEditorPrimitive::getPrimitive() { return data_; }

const TFPrimitive& TFEditorPrimitive::getPrimitive() const { return data_; }

void TFEditorPrimitive::setPosition(double pos) { data_.setPosition(pos); }

double TFEditorPrimitive::getPosition() const { return data_.getPosition(); }

void TFEditorPrimitive::setColor(const vec4& color) { data_.setColor(color); }

void TFEditorPrimitive::setColor(const vec3& color) { data_.setColor(color); }

void TFEditorPrimitive::setAlpha(float alpha) { data_.setAlpha(alpha); }

const vec4& TFEditorPrimitive::getColor() const { return data_.getColor(); }

void TFEditorPrimitive::setMode(PrimitiveSetMode mode) { mode_ = mode; }
PrimitiveSetMode TFEditorPrimitive::getMode() const { return mode_; }

void TFEditorPrimitive::onTFPrimitiveChange(const TFPrimitive& p) {
    if (!isEditing_) {
        isEditing_ = true;
        const QPointF newPos(p.getPosition(), p.getAlpha());
        if (newPos != pos()) {
            setPos(newPos);
        }
        isEditing_ = false;
        update();
    }
}

double TFEditorPrimitive::getSize() const { return hovered_ ? 14.0 + 5.0 : 14.0; }

void TFEditorPrimitive::setHovered(bool hover) {
    prepareGeometryChange();
    hovered_ = hover;

    if (hovered_ && !label_) {
        // create label for annotating TF primitives
        label_ = std::make_unique<QGraphicsSimpleTextItem>(this);
        QFont font(label_->font());
        font.setPixelSize(14);
        label_->setFont(font);
    }

    if (label_) {
        label_->setVisible(hover);
        updateLabel();
    }

    update();
}

void TFEditorPrimitive::beginMouseDrag() { cachedPosition_ = scenePos(); }

QPointF TFEditorPrimitive::constrainPosToXorY(QPointF pos) const {
    const bool shiftPressed =
        ((QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier) == Qt::ShiftModifier);
    // restrict movement to either horizontal or vertical direction while shift is pressed
    if (shiftPressed && QGuiApplication::mouseButtons() == Qt::LeftButton) {
        // adjust position of mouse event
        const auto delta = pos - cachedPosition_;
        if (std::abs(delta.x()) > std::abs(delta.y())) {
            // horizontal movement is dominating
            pos.setY(cachedPosition_.y());
        } else {
            // vertical movement is dominating
            pos.setX(cachedPosition_.x());
        }
    }
    return pos;
}

QVariant TFEditorPrimitive::itemChange(GraphicsItemChange change, const QVariant& value) {
    // check for scene() here in order to avoid callbacks as long as item is not added to scene
    if ((change == QGraphicsItem::ItemPositionChange) && scene()) {
        // constrain positions to valid view positions
        const auto r =
            (mode_ == PrimitiveSetMode::Absolute)
                ? QRectF{scene()->sceneRect().x(), 0.0, scene()->sceneRect().width(), 1.0}
                : QRectF{0.0, 0.0, 1.0, 1.0};
        return utilqt::clamp(constrainPosToXorY(value.toPointF()), r);
    } else if (change == QGraphicsItem::ItemPositionHasChanged) {
        if (!isEditing_) {
            isEditing_ = true;
            // update the associated transfer function primitive
            data_.setPositionAlpha(dvec2{scenePos().x(), scenePos().y()});
            isEditing_ = false;
        }

        updateLabel();

    } else if (change == QGraphicsItem::ItemSceneHasChanged) {
        setPos(QPointF(data_.getPosition(), data_.getAlpha()));
    }

    return QGraphicsItem::itemChange(change, value);
}

void TFEditorPrimitive::hoverEnterEvent(QGraphicsSceneHoverEvent*) {
    // ensure that this primitive is showing up on top for the duration of the hover
    setZValue(1000);
    setHovered(true);
}

void TFEditorPrimitive::hoverLeaveEvent(QGraphicsSceneHoverEvent*) {
    setHovered(false);
    setZValue(zLevel());
}

void TFEditorPrimitive::updateLabel() {
    if (!label_ || !label_->isVisible()) {
        return;
    }

    QString label;
#ifdef Q_OS_WASM
    // The embedded graph can be narrower than the desktop's one-line label.
    // Keep both coordinates visible next to the point while dragging.
    label_->setBrush(Qt::white);
    label = QString("x %1\nα %2").arg(getPosition(), 0, 'g', 3).arg(getColor().a, 0, 'g', 3);
#else
    if (const auto* tfe = qobject_cast<TFEditor*>(scene())) {
        if (mode_ == PrimitiveSetMode::Absolute) {
            // In absolute mode, position is already in data space
            label =
                utilqt::toQString(fmt::format("{:0.6g}{: [} / {:0.3g}", getPosition(),
                                              tfe->getDataMapper().valueAxis.unit, getColor().a));
        } else {
            label = utilqt::toQString(
                fmt::format("{:0.6g}{: [} ({:0.3g}) / {:0.3g}",
                            tfe->getDataMapper().mapFromNormalizedToValue(getPosition()),
                            tfe->getDataMapper().valueAxis.unit, getPosition(), getColor().a));
        }
    } else {
        label = QString("%1 / %2").arg(getPosition(), 0, 'g', 3).arg(getColor().a, 0, 'g', 3);
    }
#endif

    label_->setText(label);

    const double distFromCenter = getSize() * 0.7;
    QPointF pos(distFromCenter, distFromCenter);

    // adjust position based on quadrant the primitive is located in
    const auto rect = label_->boundingRect();
    if (scenePos().x() > scene()->sceneRect().width() * 0.5) {
        pos.rx() = -rect.width() - distFromCenter;
    }
    if (scenePos().y() < scene()->sceneRect().height() * 0.5) {
        pos.ry() = -rect.height() - distFromCenter;
    }

    label_->setPos(pos);
}

bool operator==(const TFEditorPrimitive& lhs, const TFEditorPrimitive& rhs) {
    return (lhs.getPosition() == rhs.getPosition()) && (lhs.getColor() == rhs.getColor());
}

bool operator!=(const TFEditorPrimitive& lhs, const TFEditorPrimitive& rhs) {
    return !operator==(lhs, rhs);
}

bool operator<(const TFEditorPrimitive& lhs, const TFEditorPrimitive& rhs) {
    return lhs.getPosition() < rhs.getPosition();
}

bool operator>(const TFEditorPrimitive& lhs, const TFEditorPrimitive& rhs) { return rhs < lhs; }

bool operator<=(const TFEditorPrimitive& lhs, const TFEditorPrimitive& rhs) { return !(rhs < lhs); }

bool operator>=(const TFEditorPrimitive& lhs, const TFEditorPrimitive& rhs) { return !(lhs < rhs); }

}  // namespace inviwo
