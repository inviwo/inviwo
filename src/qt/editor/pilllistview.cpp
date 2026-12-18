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

#include <inviwo/qt/editor/pilllistview.h>
#include <modules/qtwidgets/inviwoqtutils.h>

#include <QMouseEvent>
#include <QStyledItemDelegate>
#include <QPainter>

namespace inviwo {

TagModel::TagModel(const Tags& tags, QObject* parent) : QAbstractListModel(parent) {
    for (const auto& t : tags.tags_) {
        tags_.push_back({.tag = t, .text = utilqt::toQString(t.getString()), .checked = true});
    }
}

int TagModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(tags_.size());
}

QVariant TagModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid()) return {};

    const Item& tag = tags_[index.row()];

    switch (role) {
        case Qt::DisplayRole:    return tag.text;
        case Qt::CheckStateRole: return tag.checked ? Qt::Checked : Qt::Unchecked;
        default:                 return {};
    }
}

Tags TagModel::checkedTags() const {
    Tags checked;
    for (const auto& tag : tags_) {
        if (tag.checked) checked.addTag(tag.tag);
    }
    return checked;
}

bool TagModel::setData(const QModelIndex& index, const QVariant& value, int role) {
    if (!index.isValid()) return false;

    Item& tag = tags_[index.row()];
    if (role == Qt::CheckStateRole) {
        tag.checked = (value.toInt() == Qt::Checked);
        emit dataChanged(index, index, {Qt::CheckStateRole});
        return true;
    }

    return false;
}

Qt::ItemFlags TagModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) return Qt::NoItemFlags;

    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable;
}

class PillDelegate : public QStyledItemDelegate {
public:
    explicit PillDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    static constexpr int hPad = 2;
    static constexpr int vPad = 2;
    static constexpr int radius = 8;

    bool editorEvent(QEvent* event, QAbstractItemModel* model, const QStyleOptionViewItem& option,
                     const QModelIndex& index) override {
        // The entire tag represents the check state. The default delegate only
        // handles clicks in the small checkbox area at the start of the row.
        if (event->type() == QEvent::MouseButtonRelease) {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() != Qt::LeftButton ||
                !option.rect.contains(mouse->position().toPoint()))
                return false;
            const auto state = index.data(Qt::CheckStateRole).toInt();
            return model->setData(index, state == Qt::Checked ? Qt::Unchecked : Qt::Checked,
                                  Qt::CheckStateRole);
        }
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);

        const bool checked = index.data(Qt::CheckStateRole) == Qt::Checked;
        const bool hovered = option.state & QStyle::State_MouseOver;

        const auto bg = checked ? QColor(38, 86, 115) : QColor("#4f555b");
        const auto fg = checked || hovered ? Qt::white : QColor("#9d9995");

        const auto r = option.rect.adjusted(2, 2, -2, -2);

        painter->setBrush(bg);
        painter->setPen(QPen{hovered ? QColor(7, 55, 84) : QColor(30, 30, 30), 1.0f});
        painter->drawRoundedRect(r, radius, radius);

        painter->setPen(fg);
        painter->drawText(r.adjusted(hPad, vPad, -hPad, -vPad), Qt::AlignCenter,
                          index.data().toString());

        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const auto text = index.data().toString();
        const auto textSize = option.fontMetrics.size(Qt::TextSingleLine, text);
        return {textSize.width() + hPad * 2 + radius, textSize.height() + vPad * 2 + radius / 2};
    }
};

PillListView::PillListView(QWidget* parent)
    : QListView(parent), pillDelegate_{new PillDelegate(this)} {
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    setItemDelegate(pillDelegate_);

    setFlow(QListView::LeftToRight);
    setWrapping(true);
    setResizeMode(QListView::Adjust);
    setSelectionMode(QAbstractItemView::NoSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::StrongFocus);
    setSpacing(0);
    QFont f = font();
    if (f.pixelSize() > 0) {
        f.setPixelSize(qMax(1, qRound(f.pixelSize() * 0.8)));
    } else {
        f.setPointSizeF(f.pointSizeF() * 0.8);
    }
    setFont(f);
}

int PillListView::heightForWidth(int viewWidth) const {
    QStyleOptionViewItem option;
    initViewItemOption(&option);

    int rows = 1;
    int rowWidth = 0;
    for (int i = 0; i < model()->rowCount(); ++i) {
        const auto size = pillDelegate_->sizeHint(option, model()->index(i, 0));
        if (rowWidth + size.width() + 2 >= viewWidth) {  // 2 is from testing on macOS
            ++rows;
            rowWidth = 0;
        }
        rowWidth += size.width();
    }
    const auto size = pillDelegate_->sizeHint(option, model()->index(0, 0));
    return rows * size.height();
}

QSize PillListView::viewportSizeHint() const {
    // Ensures wrapping reacts to width changes
    return {viewport()->width(), heightForWidth(width())};
}

}  // namespace inviwo
