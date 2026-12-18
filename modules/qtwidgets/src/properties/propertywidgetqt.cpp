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

#include <modules/qtwidgets/properties/propertywidgetqt.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwoapplicationutil.h>
#include <inviwo/core/common/inviwomodule.h>
#include <inviwo/core/common/moduleaction.h>
#include <inviwo/core/io/serialization/deserializer.h>
#include <inviwo/core/io/serialization/serializer.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/properties/property.h>
#include <inviwo/core/properties/propertypresetmanager.h>
#include <inviwo/core/properties/propertysemantics.h>
#include <inviwo/core/properties/propertywidget.h>
#include <inviwo/core/properties/propertywidgetfactory.h>
#include <inviwo/core/properties/scopedpropertyserializationmode.h>
#include <inviwo/core/util/document.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/rendercontext.h>
#include <inviwo/core/util/stringconversion.h>
#include <inviwo/core/util/typetraits.h>
#include <inviwo/core/util/unindent.h>
#include <modules/qtwidgets/inviwoqtutils.h>

#include <algorithm>
#include <array>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QByteArray>
#include <QClipboard>
#include <QDrag>
#include <QEvent>
#include <QFlags>
#include <QHelpEvent>
#include <QIcon>
#include <QInputDialog>
#include <QLayout>
#include <QList>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QObject>
#include <QPainter>
#include <QString>
#include <QStringList>
#include <QStyle>
#include <QStyleOption>
#include <QToolTip>
#include <QVariant>
#include <Qt>

class QHelpEvent;
class QMouseEvent;
class QPaintEvent;

namespace inviwo {

const int PropertyWidgetQt::minimumWidth = 200;
const int PropertyWidgetQt::spacing = 7;
const int PropertyWidgetQt::margin = 0;

// The factor should be 16.0 at font size 12pt, we use the default system font at 9pt which gives an
// em at 9.0px
const double PropertyWidgetQt::minimumWidthEm =
    PropertyWidgetQt::minimumWidth / static_cast<double>(utilqt::refEm());
const double PropertyWidgetQt::spacingEm = utilqt::refSpaceEm();
const double PropertyWidgetQt::marginEm =
    PropertyWidgetQt::margin / static_cast<double>(utilqt::refEm());

PropertyWidgetQt::PropertyWidgetQt(Property* property)
    : QWidget()
    , PropertyWidget(property)
    , parent_(nullptr)
    , nestedDepth_(0) {

    if (property_) {
        property_->addObserver(this);
    }

    setNestedDepth(nestedDepth_);
    setObjectName("PropertyWidget");
    setContextMenuPolicy(Qt::PreventContextMenu);
}

PropertyWidgetQt::~PropertyWidgetQt() = default;

void PropertyWidgetQt::initState() {
    if (property_) {
        setReadOnly(property_->getReadOnly());
        setVisible(property_->getVisible());
    }
}

void PropertyWidgetQt::setVisible(bool visible) {
    const bool wasVisible = QWidget::isVisible();
    QWidget::setVisible(visible);
    if (visible != wasVisible && parent_) parent_->onChildVisibilityChange(this);
}

void PropertyWidgetQt::onChildVisibilityChange(PropertyWidgetQt* /*child*/) {
    if (property_) {
        setVisible(property_->getVisible());
    }
}

void PropertyWidgetQt::setReadOnly(bool readonly) { setDisabled(readonly); }

void PropertyWidgetQt::onSetVisible(Property*, bool visible) {
    setVisible(visible);
    RenderContext::getPtr()->activateDefaultRenderContext();
}

void PropertyWidgetQt::onSetReadOnly(Property*, bool readonly) {
    setReadOnly(readonly);
    RenderContext::getPtr()->activateDefaultRenderContext();
}

std::unique_ptr<QMenu> PropertyWidgetQt::getContextMenu() {
    std::unique_ptr<QMenu> menu = std::make_unique<QMenu>();

    if (auto* app = util::getInviwoApplication(property_)) {
        // need to replace all '&' with '&&'. Otherwise Qt will interpret it as keyboard shortcut.
        menu->addAction(utilqt::toQString(property_->getDisplayName()).replace("&", "&&"));
        menu->addSeparator();

        {
            auto* copyAction = menu->addAction(QIcon(":/svgicons/edit-copy.svg"), "&Copy");
            connect(copyAction, &QAction::triggered, this, [this]() {
                if (!property_) return;
                QApplication::clipboard()->setMimeData(getPropertyMimeData().release());
            });

            auto* pasteAction = menu->addAction(QIcon(":/svgicons/edit-paste.svg"), "&Paste");
            if (property_->getReadOnly()) pasteAction->setEnabled(false);
            connect(pasteAction, &QAction::triggered, this, [this, app]() {
                if (!property_) return;

                auto* clipboard = QApplication::clipboard();
                const auto* mimeData = clipboard->mimeData();
                if (!mimeData) return;
                QByteArray data;
                if (mimeData->formats().contains(
                        QString("application/x.vnd.inviwo.property+xml"))) {
                    data = mimeData->data(QString("application/x.vnd.inviwo.property+xml"));
                } else if (mimeData->formats().contains(QString("text/plain"))) {
                    data = mimeData->data(QString("text/plain"));
                }

                const std::pmr::string xml{data.constData(), static_cast<size_t>(data.length())};
                try {
                    auto [d, info] =
                        app->getWorkspaceManager()->createWorkspaceDeserializerAndInfo(xml, "");
                    std::vector<std::unique_ptr<Property>> properties;
                    d.deserialize("Properties", properties, "Property");
                    if (!properties.empty() && properties.front()) {
                        const NetworkLock lock(property_);
                        property_->set(properties.front().get());
                        PropertyPresetManager::appendPropertyPresets(property_,
                                                                     properties.front().get());
                    }
                } catch (const AbortException&) {
                } catch (const Exception& e) {
                    log::exception(e);
                } catch (const std::exception& e) {
                    log::exception(e);
                } catch (...) {
                    log::exception();
                }
            });

            auto* copyPathAction = menu->addAction("Copy Path");
            connect(copyPathAction, &QAction::triggered, this, [this]() {
                if (!property_) return;
                QApplication::clipboard()->setText(utilqt::toQString(property_->getPath()));
            });
        }

        menu->addSeparator();

        {
            auto* factory = app->getPropertyWidgetFactory();
            const auto semantics = factory->getSupportedSemanicsForProperty(property_);
            if (semantics.size() > 1) {
                auto* semanicsMenu = menu->addMenu(tr("&Semantics"));
                auto* semanticsGroup = new QActionGroup(semanicsMenu);

                for (const auto& semantic : semantics) {
                    auto* action = semanicsMenu->addAction(utilqt::toQString(semantic.getString()));
                    semanticsGroup->addAction(action);
                    action->setCheckable(true);
                    action->setChecked(semantic == property_->getSemantics());
                    action->setData(utilqt::toQString(semantic.getString()));
                }

                connect(semanticsGroup, &QActionGroup::triggered, this,
                        [prop = property_](QAction* action) {
                            const PropertySemantics semantics(
                                utilqt::fromQString(action->data().toString()));
                            prop->setSemantics(semantics);
                        });
            }
        }

        addPresetMenuActions(menu.get(), app);

        auto* resetAction = menu->addAction(tr("&Reset to default"));
        resetAction->setToolTip(tr("&Reset the property back to it's initial state"));
        connect(resetAction, &QAction::triggered, this,
                [this]() { property_->resetToDefaultState(); });

        // Module actions.
        addModuleMenuActions(menu.get(), app);
    }

    return menu;
}

std::unique_ptr<QMimeData> PropertyWidgetQt::getPropertyMimeData() const {
    auto mimeData = std::make_unique<QMimeData>();
    if (!property_) return mimeData;

    Serializer serializer("");
    {
        // Need to set the serialization mode to all temporarily to be able to copy the
        // property.
        const auto reset =
            ScopedPropertySerializationMode{PropertySerializationMode::All, *property_};

        const std::vector<Property*> properties = {property_};
        serializer.serialize("Properties", properties, "Property");
    }
    std::pmr::string xml;
    serializer.write(xml);
    const QByteArray dataArray(xml.c_str(), static_cast<int>(xml.length()));

    mimeData->setData(QString("application/x.vnd.inviwo.property+xml"), dataArray);
    mimeData->setData(QString("text/plain"), dataArray);
    return mimeData;
}

int PropertyWidgetQt::getSpacing() const { return utilqt::emToPx(this, spacingEm); }

void PropertyWidgetQt::addModuleMenuActions(QMenu* menu, InviwoApplication* app) {
    using ActionAndState =
        std::pair<std::reference_wrapper<const ModuleAction>, ModuleAction::State>;
    std::map<std::string, std::vector<ActionAndState>> groupedModuleActions;
    for (auto& moduleAction : app->getModuleActions()) {
        if (property_ && moduleAction.type() == ModuleAction::Type::Property &&
            !moduleAction.expired()) {
            const auto state = moduleAction.state(*property_);
            if (state != ModuleAction::State::Unavailable) {
                groupedModuleActions[moduleAction.group].emplace_back(std::cref(moduleAction),
                                                                      state);
            }
        }
    }

    for (const auto& [group, actions] : groupedModuleActions) {
        auto* submenu = menu->addMenu(QString::fromStdString(group));
        for (const auto& [moduleAction, state] : actions) {
            auto* action = submenu->addAction(utilqt::toQString(moduleAction.get().name));
            action->setDisabled(state == ModuleAction::State::Disabled);
            connect(action, &QAction::triggered, this,
                    [this, ma = moduleAction.get()](bool /*checked*/) {
                        if (property_) {
                            if (auto fun = ma.get<ModuleAction::Type::Property>()) {
                                (*fun)(*property_);
                            }
                        }
                    });
        }
    }
}

void PropertyWidgetQt::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        mousePressedPosition_ = event->pos();
    }
    QWidget::mousePressEvent(event);
}

void PropertyWidgetQt::mouseMoveEvent(QMouseEvent* event) {
    if (property_ && (event->buttons() & Qt::LeftButton) &&
        ((event->pos() - mousePressedPosition_).manhattanLength() <
         QApplication::startDragDistance())) {

        event->accept();

        auto* drag = new QDrag(this);
        auto mimeData = getPropertyMimeData();
        // Displayed while dragging property
        mimeData->setText(utilqt::toLocalQString(property_->getDisplayName()));
        drag->setMimeData(mimeData.release());
        drag->exec();
    } else {
        QWidget::mouseMoveEvent(event);
    }
}

void PropertyWidgetQt::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton) {
        if (auto menu = getContextMenu()) {
            utilqt::showContextMenu(std::move(menu), this, event->globalPosition().toPoint());
            event->accept();
            return;
        }
    }
    QWidget::mouseReleaseEvent(event);
}

namespace {

// Keep the dialogs tied to the property widget. The popup closes as soon as an action runs.
void savePresetDialog(QWidget* owner, PropertyPresetManager* manager, Property* property,
                      PropertyPresetType type) {
    auto* input = new QInputDialog(owner, Qt::MSWindowsFixedSizeDialogHint);
    input->setAttribute(Qt::WA_DeleteOnClose);
    input->setWindowTitle(QObject::tr("Save Preset"));
    input->setLabelText(QObject::tr("Name:"));
    QObject::connect(input, &QInputDialog::textValueSelected, owner, [=](const QString& text) {
        if (text.isEmpty()) return;
        const auto name = text.toStdString();
        if (!std::ranges::contains(manager->getAvailablePresets(property, type), name)) {
            manager->savePreset(name, property, type);
            return;
        }

        auto* confirm =
            new QMessageBox(QMessageBox::Question, "Overwrite Preset?",
                            QString("Preset named \"%1\" already exists.\n\nOverwrite?").arg(text),
                            QMessageBox::Yes | QMessageBox::No, owner);
        confirm->setTextFormat(Qt::PlainText);
        confirm->setAttribute(Qt::WA_DeleteOnClose);
        QObject::connect(confirm, &QDialog::finished, owner, [=](int result) {
            if (result == QMessageBox::Yes) {
                manager->savePreset(name, property, type);
            } else {
                savePresetDialog(owner, manager, property, type);
            }
        });
        confirm->open();
    });
    input->open();
}

}  // namespace

void PropertyWidgetQt::addPresetMenuActions(QMenu* menu, InviwoApplication* app) {
    if (!property_) return;

    auto* presetMenu = menu->addMenu("Presets");
    auto* presetManager = app->getPropertyPresetManager();

    {
        const auto addPresetToMenu = [presetManager, this](QMenu* menu, const std::string& name,
                                                           Property* property,
                                                           PropertyPresetType type) {
            auto* action = menu->addAction(QString::fromStdString(name));
            if (property->getReadOnly()) action->setEnabled(false);
            action->setToolTip(utilqt::toQString(fmt::format("{} Preset", type)));
            this->connect(action, &QAction::triggered, menu,
                          [presetManager, name, property, type]() {
                              presetManager->loadPreset(name, property, type);
                          });
        };
        const auto clearPresets = [presetManager, property = property_](PropertyPresetType type) {
            switch (type) {
                case PropertyPresetType::Property:
                    presetManager->clearPropertyPresets(property);
                    break;
                case PropertyPresetType::Workspace:   presetManager->clearWorkspacePresets(); break;
                case PropertyPresetType::Application: break;
                default:                              return;
            }
        };
        std::array<PropertyPresetType, 3> types = {PropertyPresetType::Property,
                                                   PropertyPresetType::Workspace,
                                                   PropertyPresetType::Application};
        auto* saveMenu = presetMenu->addMenu("Save");
        for (auto& type : types) {
            const auto* saveAction =
                saveMenu->addAction(utilqt::toQString(fmt::format("{} Preset...", type)));
            connect(saveAction, &QAction::triggered, this, [this, presetManager, type]() {
                savePresetDialog(this, presetManager, property_, type);
            });
        }

        auto* clearMenu = presetMenu->addMenu("Clear");
        for (const auto& type : {PropertyPresetType::Property, PropertyPresetType::Workspace}) {
            const auto* clearAction =
                clearMenu->addAction(utilqt::toQString(fmt::format("{} Preset...", type)));
            connect(clearAction, &QAction::triggered, [=]() { clearPresets(type); });
        }

        presetMenu->addSeparator();
        for (const auto& type : types) {
            for (const auto& preset : presetManager->getAvailablePresets(property_, type)) {
                addPresetToMenu(presetMenu, preset, property_, type);
            }
        }
    }
}

bool PropertyWidgetQt::event(QEvent* event) {
    if (event->type() == QEvent::ToolTip && property_) {
        event->accept();
        auto* helpEvent = static_cast<QHelpEvent*>(event);

        Document desc{};
        auto html = desc.append("html");
        html.append("head").append("style", R"(
            div.name {
                font-size: 13pt;
                color: #c8ccd0;;
                font-weight: bold;
            }
            div.help {
                font-size: 12pt;
                margin: 10px 0px 10px 0px;
                padding: 0px 0px 0px 0px;
            }
            table {
                margin: 10px 0px 0px 0px;
                padding: 0px 0px 0px 0px;
            }
        )"_unindent);

        try {
            html.append("body").append(property_->getDescription());
        } catch (const Exception& e) {
            log::exception(e);
        }

        QToolTip::showText(helpEvent->globalPos(), utilqt::toQString(desc));
        return true;
    }
    return QWidget::event(event);
}

void PropertyWidgetQt::setSpacingAndMargins(QLayout* layout) { setSpacingAndMargins(this, layout); }

void PropertyWidgetQt::setSpacingAndMargins(QWidget* w, QLayout* layout) {
    const auto m = utilqt::emToPx(w, marginEm);
    layout->setContentsMargins(m, m, m, m);
    layout->setSpacing(utilqt::emToPx(w, spacingEm));
}

void PropertyWidgetQt::setHorizontalStretch(QWidget* w, int stretch) {
    auto sp = w->sizePolicy();
    sp.setHorizontalStretch(stretch);
    sp.setHorizontalPolicy(QSizePolicy::Expanding);
    w->setSizePolicy(sp);
}

QSize PropertyWidgetQt::minimumSizeHint() const { return PropertyWidgetQt::sizeHint(); }

QSize PropertyWidgetQt::sizeHint() const { return layout()->sizeHint(); }

void PropertyWidgetQt::setNestedDepth(int depth) {
    nestedDepth_ = depth;
    if (nestedDepth_ == 0) {
        // special case for depth zero
        QObject::setProperty("bgType", "toplevel");
    } else {
        QObject::setProperty("bgType", nestedDepth_ % maxNumNestedShades_);
    }
}

int PropertyWidgetQt::getNestedDepth() const { return nestedDepth_; }

PropertyWidgetQt* PropertyWidgetQt::getParentPropertyWidget() const { return parent_; }

void PropertyWidgetQt::setParentPropertyWidget(PropertyWidgetQt* parent) { parent_ = parent; }

void PropertyWidgetQt::paintEvent(QPaintEvent*) {
    QStyleOption o;
    o.initFrom(this);
    QPainter p(this);
    style()->drawPrimitive(QStyle::PE_Widget, &o, &p, this);
}

}  // namespace inviwo
