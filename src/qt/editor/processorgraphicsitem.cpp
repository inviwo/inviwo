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

#include <inviwo/qt/editor/processorgraphicsitem.h>

#include <inviwo/core/ports/inport.h>
#include <inviwo/core/ports/outport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/metadata/processormetadata.h>
#include <inviwo/core/util/clock.h>
#include <inviwo/core/util/chronoutils.h>
#include <inviwo/core/util/document.h>
#include <inviwo/core/util/docutils.h>
#include <inviwo/core/util/stdextensions.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/modulemanager.h>
#include <inviwo/core/common/inviwomodule.h>

#include <inviwo/qt/editor/networkeditor.h>
#include <inviwo/qt/editor/connectiongraphicsitem.h>
#include <inviwo/qt/editor/processorlinkgraphicsitem.h>
#include <inviwo/qt/editor/processorportgraphicsitem.h>
#include <inviwo/qt/editor/linkgraphicsitem.h>
#include <modules/qtwidgets/propertylistwidget.h>
#include <modules/qtwidgets/processors/processorwidgetqt.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/qstringhelper.h>

#include <QApplication>
#include <QGraphicsDropShadowEffect>
#include <QPainter>
#include <QGradient>
#include <QStyleOptionGraphicsItem>
#include <QVector2D>
#include <QTextCursor>
#include <QGraphicsView>
#include <QGraphicsSceneMouseEvent>
#include <QBrush>
#include <QPen>
#include <QFont>
#include <QFontDatabase>

#include <fmt/format.h>

namespace inviwo {

namespace {

int pointSizeToPixelSize(const int pointSize) {
    // compute pixel size for fonts by assuming 96 dpi as basis
    return ((pointSize * 4) / 3);
}

constexpr double labelMargin = 8.0;
constexpr double tagMargin = 4.0;

constexpr QRectF countRect{ProcessorGraphicsItem::itemRect.adjusted(120.0, -40.0, -5.0, 0.0)};

constexpr QRectF progressRect{
    QPointF{-((ProcessorGraphicsItem::size.width() / 2.0) - labelMargin), 9.0 - 2.5},
    QPointF{(ProcessorGraphicsItem::size.width() / 2.0) - labelMargin, 9.0 + 2.5}};

constexpr QPointF statusPosition{ProcessorGraphicsItem::itemRect.topRight() + QPointF(-9.0f, 9.0f)};

class UpdateStatusEvent : public QEvent {
public:
    static QEvent::Type type() {
        static const int t = QEvent::registerEventType();
        return static_cast<QEvent::Type>(t);
    }

    UpdateStatusEvent() : QEvent(type()) {}
};

enum class FontType : std::uint8_t { Name, Identifier, Tag, Count };

const QFont& getFont(FontType type) {
    static const QFont name = []() {
        QFont f{QFontDatabase::systemFont(QFontDatabase::GeneralFont)};
        f.setWeight(QFont::ExtraBold);
        f.setPixelSize(pointSizeToPixelSize(8));
        return f;
    }();

    static const QFont identifier = [&]() {
        QFont f{name};
        f.setWeight(QFont::Normal);
        return f;
    }();

    static const QFont tag = []() {
        QFont f{name};
        f.setWeight(QFont::Bold);
        return f;
    }();

    switch (type) {
        using enum FontType;
        case Name:       return name;
        case Identifier: return identifier;
        case Tag:        return tag;
        case Count:      return identifier;
    }
    return identifier;
}

QString elide(std::string_view text, double width, FontType type) {
    const QFontMetricsF fm{getFont(type)};
    return fm.elidedText(utilqt::toQString(text), Qt::ElideMiddle, width);
}

void drawStatus(ProcessorGraphicsItem::State state, QPointF position, QPainter& p) {
    static constexpr float size{10.0f};
    static constexpr float lineWidth{1.0f};
    static constexpr qreal ledRadius = size / 2.0f;
    static constexpr QColor readyColor{68, 243, 68};
    static constexpr QColor invalidColor{30, 81, 30};
    static constexpr QColor errorColor{241, 49, 49};
    static constexpr QColor runningColor{253, 211, 37};
    static constexpr QColor borderColor{124, 124, 124};

    const auto ledColor = [&]() {
        switch (state) {
            using enum ProcessorGraphicsItem::State;
            case Ready:   return readyColor;
            case Running: return runningColor;
            case Invalid: return invalidColor;
            case Error:   return errorColor;
        }
        return invalidColor;
    }();

    p.setPen(QPen(borderColor, lineWidth));
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QBrush(ledColor));
    p.drawEllipse(position, ledRadius, ledRadius);
}

void drawCount(size_t count, QRectF position, QPainter& p) {
    p.setFont(getFont(FontType::Count));
    p.drawText(position, Qt::AlignRight | Qt::AlignBottom, QString::number(count));
}

void drawProgress(double progress, QRectF progressBarRect, QPainter& p) {
    static constexpr QColor progressColor{192, 192, 192};
    static constexpr QColor shadeColor1{76, 76, 76, 120};
    static constexpr QColor shadeColor2{128, 128, 128, 120};

    QLinearGradient progressGrad(progressBarRect.topLeft(), progressBarRect.topRight());
    progressGrad.setColorAt(0.0f, progressColor);
    const auto left = std::max(0.0, progress - 0.001);
    const auto right = std::min(1.0, progress + 0.001);
    progressGrad.setColorAt(left, progressColor);
    progressGrad.setColorAt(right, Qt::black);
    progressGrad.setColorAt(1.0, Qt::black);
    p.setPen(Qt::black);
    p.setBrush(progressGrad);
    p.drawRoundedRect(progressBarRect, 2.0, 2.0);

    QLinearGradient shadingGrad(progressBarRect.topLeft(), progressBarRect.bottomLeft());
    shadingGrad.setColorAt(0.0, shadeColor1);
    shadingGrad.setColorAt(0.3, shadeColor2);
    shadingGrad.setColorAt(1.0, shadeColor2);
    p.setPen(Qt::NoPen);
    p.setBrush(shadingGrad);
    p.drawRoundedRect(progressBarRect, 2.0, 2.0);
}

}  // namespace

#if IVW_PROFILING
bool ProcessorGraphicsItem::showCount_{true};  // NOLINT
#endif

ProcessorGraphicsItem::ProcessorGraphicsItem(Processor* processor)
    : ProcessorObserver()
    , processor_(processor)
    , processorMeta_{processor->getMetaData<ProcessorMetaData>(ProcessorMetaData::classIdentifier)}
    , nameText_{}
    , identifierText_{}
    , identifierSize_{}
    , tagText_{}
    , tagSize_{}
    , animation_{nullptr}
    , linkItem_{new ProcessorLinkGraphicsItem(this, (size.width() / 2.0) + 1.0)}
    , highlight_(false)
    , backgroundColor_(
          processor_->getProcessorInfo().codeState == CodeState::Deprecated ? "#562e14" : "#3b3d3d")
    , backgroundJobs_{0}
#if IVW_PROFILING
    , processCount_{0}
    , currentProcessCount_{0}
    , maxEvalTime_(0.0)
    , evalTime_(0.0)
    , totEvalTime_(0.0)
#endif
    , state_{processor_->isReady() ? State::Ready : State::Invalid}
    , currentState_{state_}
    , errorText_{nullptr}
    , progress_{std::nullopt}
    , currentProgress_{std::nullopt}
    , dirty_{false}
    , limitedUpdate_{[](QGraphicsItem* p) { p->update(); }} {

    setZValue(depth::processor);
    setFlags(ItemIsMovable | ItemIsSelectable | ItemIsFocusable | ItemSendsGeometryChanges);
    setRect(itemRect);

    const auto setLabels = [&]() {
        nameText_.setTextFormat(Qt::PlainText);
        identifierText_.setTextFormat(Qt::PlainText);
        tagText_.setTextFormat(Qt::PlainText);

        const auto tag = utilqt::toQString(util::getPlatformTag(processor_->getTags()).getString());
        tagSize_ = [&]() {
            const QFontMetricsF fm{getFont(FontType::Tag)};
            return fm.tightBoundingRect(tag).width();
        }();

        nameText_.setText(elide(processor_->getDisplayName(), size.width() - (2.0 * labelMargin),
                                FontType::Name));

        identifierText_.setText(elide(processor_->getIdentifier(),
                                      size.width() - (2.0 * labelMargin) - tagSize_ - tagMargin,
                                      FontType::Identifier));
        identifierSize_ = [&]() {
            const QFontMetricsF fm{getFont(FontType::Identifier)};
            return fm.tightBoundingRect(identifierText_.text()).width();
        }();

        tagText_.setText(tag);

        QTextOption opts{Qt::AlignLeft | Qt::AlignBaseline};
        opts.setWrapMode(QTextOption::NoWrap);
        nameText_.setTextOption(opts);
        identifierText_.setTextOption(opts);
        tagText_.setTextOption(opts);
    };
    setLabels();
    nameChange_ =
        processor->onDisplayNameChange([this, setLabels](std::string_view, std::string_view) {
            setLabels();
            update();
        });
    idChange_ =
        processor_->onIdentifierChange([this, setLabels](std::string_view, std::string_view) {
            setLabels();
            update();
        });

    processor_->ProcessorObservable::addObserver(this);
    processorMeta_->addObserver(this);

    for (const auto& inport : processor_->getInports()) {
        addInport(inport);
    }
    for (const auto& outport : processor_->getOutports()) {
        addOutport(outport);
    }

    setVisible(processorMeta_->isVisible());
    setSelected(processorMeta_->isSelected());
    setPos(QPointF(processorMeta_->getPosition().x, processorMeta_->getPosition().y));

    updateStatus();
}

QPointF ProcessorGraphicsItem::portOffset(PortType type, size_t index) {
    const QPointF offset = {12.5f, (type == PortType::In ? 1.0f : -1.0f) * 4.5f};
    static constexpr QPointF delta{12.5f, 0.0f};
    const QPointF rowDelta = {0.0f, (type == PortType::In ? -1.0f : 1.0f) * 12.5f};
    static constexpr size_t portsPerRow = 10;

    const auto poffset =
        QPointF{-size.width() / 2, (type == PortType::In ? -size.height() / 2 : size.height() / 2)};

    return poffset + offset + rowDelta * static_cast<qreal>(index / portsPerRow) +
           delta * static_cast<qreal>(index % portsPerRow);
}

QPointF ProcessorGraphicsItem::portPosition(PortType type, size_t index) {
    return rect().center() + portOffset(type, index);
}

void ProcessorGraphicsItem::addInport(Inport* port) {
    const auto pos = portPosition(PortType::In, inportItems_.size());
    inportItems_[port] = new ProcessorInportGraphicsItem(this, pos, port);
}

void ProcessorGraphicsItem::addOutport(Outport* port) {
    const auto pos = portPosition(PortType::Out, outportItems_.size());
    outportItems_[port] = new ProcessorOutportGraphicsItem(this, pos, port);
}

void ProcessorGraphicsItem::removeInport(Inport* port) {
    delete inportItems_[port];
    inportItems_.erase(port);

    size_t count = 0;
    for (const auto& item : inportItems_) {
        item.second->setPos(portPosition(PortType::In, count));
        count++;
    }
    update();
}

void ProcessorGraphicsItem::removeOutport(Outport* port) {
    delete outportItems_[port];
    outportItems_.erase(port);
    size_t count = 0;
    for (const auto& item : outportItems_) {
        item.second->setPos(portPosition(PortType::Out, count));
        count++;
    }
    update();
}

void ProcessorGraphicsItem::onProcessorMetaDataPositionChange() {
    if (!animation_) {
        animation_ = new QPropertyAnimation{this, "pos", this};
    }

    const auto iPos = processorMeta_->getPosition();
    const auto qPos = QPointF(iPos.x, iPos.y);

    if (animation_->state() == QAbstractAnimation::Running) {
        if (animation_->endValue().toPointF() == qPos) {
            return;
        } else {
            animation_->setCurrentTime(0);
            animation_->setStartValue(pos());
            animation_->setEndValue(qPos);
        }
    } else if (qPos != pos()) {
        animation_->setDuration(500);
        animation_->setStartValue(pos());
        animation_->setEndValue(qPos);
        animation_->setEasingCurve(QEasingCurve::InOutQuad);
        animation_->start();
    }
}

void ProcessorGraphicsItem::onProcessorMetaDataVisibilityChange() {
    if (processorMeta_->isVisible() != isVisible()) {
        setVisible(processorMeta_->isVisible());
    }
}

void ProcessorGraphicsItem::onProcessorMetaDataSelectionChange() {
    if (processorMeta_->isSelected() != isSelected()) {
        setSelected(processorMeta_->isSelected());
    }
}

ProcessorInportGraphicsItem* ProcessorGraphicsItem::getInportGraphicsItem(Inport* port) const {
    return util::map_find_or_null(inportItems_, port);
}
ProcessorOutportGraphicsItem* ProcessorGraphicsItem::getOutportGraphicsItem(Outport* port) const {
    return util::map_find_or_null(outportItems_, port);
}

ProcessorGraphicsItem::~ProcessorGraphicsItem() = default;

Processor* ProcessorGraphicsItem::getProcessor() const { return processor_; }

void ProcessorGraphicsItem::paint(QPainter* p,
                                  [[maybe_unused]] const QStyleOptionGraphicsItem* options,
                                  [[maybe_unused]] QWidget* widget) {

    static constexpr float roundedCorners = 9.0f;
    static constexpr QColor selectionColor{122, 25, 27};
    static constexpr QColor borderColor{40, 40, 40};

    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);

    if (highlight_) {
        QLinearGradient gradient{QPointF{0, 0},
                                 QPointF{ProcessorGraphicsItem::size.width() / 2.0,
                                         ProcessorGraphicsItem::size.height() / 2.0}};
        gradient.setColorAt(0.0, backgroundColor_);
        gradient.setColorAt(0.3, backgroundColor_);
        gradient.setColorAt(0.3000001, selectionColor);
        gradient.setColorAt(1.0, selectionColor);
        gradient.setSpread(QGradient::PadSpread);
        p->setBrush(gradient);
    } else if (isSelected()) {
        p->setBrush(selectionColor);
    } else {
        p->setBrush(backgroundColor_);
    }
    p->setPen(QPen(QBrush(borderColor), 2.0));

    p->drawRoundedRect(rect(), roundedCorners, roundedCorners);

    p->setFont(getFont(FontType::Name));
    p->setPen(Qt::white);
    p->drawStaticText(QPointF{rect().left() + labelMargin, -14.0}, nameText_);

    if (!progress_) {
        p->setFont(getFont(FontType::Identifier));
        p->setPen(Qt::lightGray);
        p->drawStaticText(QPointF{rect().left() + labelMargin, 2.0}, identifierText_);

        p->setFont(getFont(FontType::Tag));
        p->drawStaticText(QPointF{rect().left() + labelMargin + identifierSize_ + tagMargin, 2.0},
                          tagText_);
    }

    drawStatus(state_, statusPosition, *p);
    currentState_ = state_;

    if (progress_) drawProgress(progress_.value(), progressRect, *p);
    currentProgress_ = progress_;

#if IVW_PROFILING
    if (showCount_) drawCount(processCount_, countRect, *p);
    currentProcessCount_ = processCount_;
#endif
    dirty_ = false;

    p->restore();
}

void ProcessorGraphicsItem::snapToGrid() {
    const QPointF newpos = NetworkEditor::snapToGrid(pos());
    if (newpos != pos()) {
        setPos(newpos);
    }
}

QVariant ProcessorGraphicsItem::itemChange(GraphicsItemChange change, const QVariant& value) {
#include <warn/push>
#include <warn/ignore/switch-enum>
    const auto isAnimating = [this]() {
        return animation_ != nullptr && animation_->state() == QAbstractAnimation::Running;
    };

    switch (change) {
        case QGraphicsItem::ItemPositionHasChanged: {
            QPointF newPos = value.toPointF();
            newPos.setX(round(newPos.x()));
            newPos.setY(round(newPos.y()));
            if (processorMeta_ && !isAnimating() &&
                QApplication::mouseButtons() == Qt::MouseButton::NoButton) {
                processorMeta_->setPosition(ivec2(newPos.x(), newPos.y()));
            }
            if (auto* editor = getNetworkEditor()) {
                editor->updateSceneSize();
            }
            return newPos;
        }
        case QGraphicsItem::ItemSelectedHasChanged:
            updateWidgets();
            if (processorMeta_) {
                processorMeta_->setSelected(isSelected());
            }
            if (errorText_) {
                errorText_->setActive(isSelected() && scene()->selectedItems().size() == 1);
            }
            break;
        case QGraphicsItem::ItemVisibleHasChanged: {
            if (processorMeta_) {
                processorMeta_->setVisible(isVisible());
            }
            if (auto* editor = getNetworkEditor()) {
                editor->updateSceneSize();
            }
            break;
        }
        case QGraphicsItem::ItemSceneHasChanged:
            updateWidgets();
            updateStatus();
            break;
        default: break;
    }
#include <warn/pop>
    return QGraphicsItem::itemChange(change, value);
}

void ProcessorGraphicsItem::mousePressEvent(QGraphicsSceneMouseEvent* e) {
    if (auto* editor = getNetworkEditor()) {
        if (QApplication::keyboardModifiers() & Qt::AltModifier) {
            editor->showProcessorHelp(processor_->getClassIdentifier(), true);
            return;
        }
    }
    QGraphicsItem::mousePressEvent(e);
}
void ProcessorGraphicsItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* e) {
    if (auto* editor = getNetworkEditor()) {
        if (QApplication::keyboardModifiers() & Qt::AltModifier) {
            editor->showProcessorHelp(processor_->getClassIdentifier(), true);
            return;
        }
    }
    QGraphicsItem::mouseReleaseEvent(e);
}

void ProcessorGraphicsItem::updateWidgets() {
    if (isSelected()) {
        setZValue(depth::processorSelected);
        if (auto* editor = getNetworkEditor()) {
            editor->addPropertyWidgets(processor_);
        }
    } else {
        setZValue(depth::processor);
        if (auto* editor = getNetworkEditor()) {
            editor->removePropertyWidgets(processor_);
        }
    }
}

ProcessorLinkGraphicsItem* ProcessorGraphicsItem::getLinkGraphicsItem() const { return linkItem_; }

void ProcessorGraphicsItem::onProcessorReadyChanged(Processor*) { updateStatus(); }

void ProcessorGraphicsItem::onProcessorPortAdded(Processor*, Port* port) {
    if (auto* inport = dynamic_cast<Inport*>(port)) {
        addInport(inport);
    } else if (auto* outport = dynamic_cast<Outport*>(port)) {
        addOutport(outport);
    }
}

void ProcessorGraphicsItem::onProcessorPortRemoved(Processor*, Port* port) {
    if (auto* inport = dynamic_cast<Inport*>(port)) {
        removeInport(inport);
    } else if (auto* outport = dynamic_cast<Outport*>(port)) {
        removeOutport(outport);
    }
}

void ProcessorGraphicsItem::onProcessorAboutToProcess(Processor*) {
#if IVW_PROFILING
    processCount_++;
    clock_.reset();
    clock_.start();
#endif

    updateStatus();
}

void ProcessorGraphicsItem::onProcessorFinishedProcess(Processor*) {
#if IVW_PROFILING
    clock_.stop();
    evalTime_ = clock_.getElapsedMilliseconds();
    maxEvalTime_ = maxEvalTime_ < evalTime_ ? evalTime_ : maxEvalTime_;
    totEvalTime_ += evalTime_;
#endif
}

void ProcessorGraphicsItem::onProcessorStartBackgroundWork(Processor*, size_t jobs) {
    backgroundJobs_ += jobs;
    updateStatus();
}

void ProcessorGraphicsItem::onProcessorFinishBackgroundWork(Processor*, size_t jobs) {
    backgroundJobs_ -= jobs;
    updateStatus();
}

void ProcessorGraphicsItem::onProcessorProgressChanged(Processor*, std::optional<double> progress) {
    progress_ = progress;
    updateStatus();
}

#if IVW_PROFILING

void ProcessorGraphicsItem::resetTimeMeasurements() {
    processCount_ = 0;
    maxEvalTime_ = 0.0;
    evalTime_ = 0.0;
    totEvalTime_ = 0.0;

    updateStatus();
}

void ProcessorGraphicsItem::setShowCount(bool show) { showCount_ = show; }
#endif

void ProcessorGraphicsItem::showToolTip(QGraphicsSceneHelpEvent* e) {
    using P = Document::PathComponent;
    using H = utildoc::TableBuilder::Header;

    Document doc;
    auto b = doc.append("html").append("body");
    b.append("b", processor_->getDisplayName(), {{"style", "color:white;"}});
    utildoc::TableBuilder tb(b, P::end());

    tb(H("Identifier"), processor_->getIdentifier());
    tb(H("Class"), processor_->getClassIdentifier());
    tb(H("Category"), processor_->getCategory());
    tb(H("Code"), processor_->getCodeState());
    tb(H("Tags"), processor_->getTags().getString());
    tb(H("Status"), fmt::to_string(processor_->status()));
    if (auto* error = processor_->getMetaData<StringMetaData>("ProcessError")) {
        tb(H("Error"), error->get());
    }
    tb(H("Valid"), processor_->getInvalidationLevel());
    tb(H("Source"), processor_->isSource() ? "Yes" : "No");
    tb(H("Sink"), processor_->isSink() ? "Yes" : "No");
    tb(H("Jobs"), fmt::to_string(backgroundJobs_));

#if IVW_PROFILING
    tb(H("Eval Count"), processCount_);
    tb(H("Eval Time"), util::msToString(evalTime_, true, true));
    tb(H("Mean Time"),
       util::msToString(totEvalTime_ / std::max(static_cast<double>(processCount_), 1.0), true,
                        true));
    tb(H("Max Time"), util::msToString(maxEvalTime_, true, true));
#endif

    if (const auto* net = processor_->getNetwork()) {
        if (auto* app = net->getApplication()) {
            const std::filesystem::path processorFile{processor_->getProcessorInfo().file};

            std::filesystem::path best;
            std::string bestModule;
            for (const auto& m : app->getModuleManager().getInviwoModules()) {
                const auto relpath = processorFile.lexically_relative(m.getPath());
                if ((!relpath.empty() && !relpath.string().starts_with("..")) &&
                    (best.empty() || relpath.string().length() < best.string().length())) {
                    best = relpath;
                    bestModule = m.getIdentifier();
                }
            }

            if (!best.empty()) {
                tb(H("Module"), bestModule);
                tb(H("File"), best.generic_string());
            }
        }
    }

    showToolTipHelper(e, utilqt::toLocalQString(doc));
}

void ProcessorGraphicsItem::setHighlight(bool val) {
    if (val != highlight_) {
        highlight_ = val;
        update();
    }
}

bool ProcessorGraphicsItem::isHighlighted() const { return highlight_; }

void ProcessorGraphicsItem::processorException(std::string_view message) {
    updateStatus(std::string{message});
}

void ProcessorGraphicsItem::setErrorText(std::string_view error) {
    // Avoid adding the error text when we use generateProcessorPreview
    if (!scene() || utilqt::fromQString(scene()->objectName()) != NetworkEditor::name) return;
    if (!errorText_) {
        errorText_ = std::make_unique<ProcessorErrorItem>(this);
    }

    errorText_->setText(error);
    errorText_->setActive(isSelected());
}

bool ProcessorGraphicsItem::needsUpdate() const {
#if IVW_PROFILING
    return currentState_ != state_ || currentProgress_ != progress_ ||
           (showCount_ && currentProcessCount_ != processCount_);
#else
    return currentState_ != state_ || currentProgress_ != progress_;
#endif
}

void ProcessorGraphicsItem::updateStatus(std::optional<std::string> exception) {
    if (exception) {
        state_ = State::Error;
    } else if (backgroundJobs_ > 0) {
        state_ = State::Running;
    } else {
        switch (processor_->status().status()) {
            case ProcessorStatus::Ready:    state_ = State::Ready; break;
            case ProcessorStatus::NotReady: state_ = State::Invalid; break;
            case ProcessorStatus::Error:    state_ = State::Error; break;
        }
    }
    if (exception) {
        setErrorText(*exception);
        update();
    } else if (state_ == State::Error) {
        setErrorText(processor_->status().reason());
        update();
    } else if (errorText_) {
        errorText_->clear();
        update();
    } else if (needsUpdate()) {
        delayedUpdate();
    }
}

void ProcessorGraphicsItem::delayedUpdate() {
    if (!dirty_) {
        dirty_ = true;
        QCoreApplication::postEvent(this, new UpdateStatusEvent(), Qt::LowEventPriority);
    }
}

bool ProcessorGraphicsItem::event(QEvent* e) {
    if (e->type() == UpdateStatusEvent::type()) {
        if (needsUpdate()) {
            limitedUpdate_(this, this);
        }
        return true;  // event handled
    }
    return QObject::event(e);
}

}  // namespace inviwo
