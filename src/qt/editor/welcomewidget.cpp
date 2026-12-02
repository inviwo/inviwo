/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2019-2026 Inviwo Foundation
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

#include <inviwo/qt/editor/welcomewidget.h>

#include <inviwo/core/util/document.h>
#include <inviwo/core/io/serialization/deserializer.h>
#include <inviwo/core/util/raiiutils.h>
#include <inviwo/core/util/logfilter.h>
#include <inviwo/core/util/stringconversion.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/properties/propertyfactory.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/filesystem.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/algorithm/searchdsl.h>
#include <inviwo/core/algorithm/markdown.h>

#include <inviwo/qt/editor/workspacetreemodel.h>
#include <inviwo/qt/editor/workspacetreeview.h>
#include <inviwo/qt/editor/workspacegridview.h>
#include <inviwo/qt/editor/workspaceannotationsqt.h>
#include <inviwo/qt/editor/lineediteventfilter.h>
#include <inviwo/qt/editor/verticallabel.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/keyboardutils.h>

#include <QScreen>
#include <QTabWidget>
#include <QToolBar>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QSpacerItem>
#include <QCheckBox>
#include <QLineEdit>
#include <QLabel>
#include <QFrame>
#include <QSettings>
#include <QToolButton>
#include <QPixmap>
#include <QByteArray>
#include <QFileInfo>
#include <QDateTime>
#include <QShowEvent>
#include <QTextEdit>
#include <QStackedWidget>
#include <QKeyEvent>
#include <QAction>
#include <QFile>
#include <QImage>
#include <QScrollArea>
#include <QSortFilterProxyModel>
#include <QSvgWidget>
#include <QSvgRenderer>
#include <QItemSelectionModel>
#include <QApplication>
#include <QSplitterHandle>
#include <QMainWindow>
#include <QFileSystemWatcher>
#include <QDesktopServices>
#include <QTextBrowser>
#include <QTextCursor>
#include <QScrollBar>
#include <QTimer>
#include <QDir>

#include <md4c-html.h>

#include <string_view>
#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <span>
#include <array>
#include <vector>
#include <optional>
#include <cctype>

#ifndef INVIWO_ALL_DYN_LINK
struct InitQtChangelogResources {
    // Needed for loading of resources when building statically
    // see https://wiki.qt.io/QtResources#Q_INIT_RESOURCE
    InitQtChangelogResources() { Q_INIT_RESOURCE(changelog); }
    ~InitQtChangelogResources() { Q_CLEANUP_RESOURCE(changelog); }
} initQtChangelogResources;
#endif

namespace inviwo {

namespace {

// Applied as the default style sheet of the changelog document so that entries appended later
// are styled like the initial ones. The text color comes from the widget palette / qss.
constexpr std::string_view changelogCss = R"(
    a {color: #268bd2;}
    a:visited { color: #1E6A9E; }
    h1 { font-size:  xx-large; color: #268bd2; margin-bottom:1em; }
    h2 { font-size: large; color: #268bd2; margin-top:1em; margin-bottom:0em; }
    p { margin-bottom: 0.2em; margin-top: 0.1em; }
    li { margin-bottom: 0.2em; }
    div { margin: 0; padding: 0; }
    pre {
        margin-top: 0.3em;
        margin-bottom: 0.3em;
        line-height:120%;
        background-color: #4a4a4f;
    }
    code {
        color: #c8c8c2;
        background-color: #4a4a4f;
    }
    .tk-kw  { color: #66d9ef; }
    .tk-str { color: #e6db74; }
    .tk-num { color: #f92672; }
    .tk-com { color: #a6a8aa; }
    .tk-fun { color: #a6e22e; }
)";

constexpr std::string_view placeholder = R"(
<p>For latest changes see <a href='https://github.com/inviwo/inviwo/tree/master/docs/changelog'>
https://github.com/inviwo/inviwo/tree/master/docs/changelog</a>.
</p>)";

// The changelog entries are embedded as resources at build time, see src/qt/editor/CMakeLists.txt
constexpr std::string_view changelogResourceDir = ":/changelog";

struct ChangelogEntry {
    QString path;       // file system path or resource path of the markdown file
    std::string date;   // YYYY-MM-DD prefix of the file name, empty if missing
    std::string title;  // title derived from the file name, used if the file has no heading
};

std::optional<std::filesystem::path> findChangelogDir() {
    auto dir = filesystem::findBasePath() / "docs" / "changelog";
    if (std::filesystem::is_directory(dir)) return dir;
    return std::nullopt;
}

bool isDate(std::string_view str) {
    // YYYY-MM-DD
    if (str.size() != 10 || str[4] != '-' || str[7] != '-') return false;
    return std::ranges::all_of(std::array{0, 1, 2, 3, 5, 6, 8, 9},
                               [&](int i) { return std::isdigit(str[i]) != 0; });
}

// Lists the changelog entries in dir, newest first (the files are named YYYY-MM-DD-title.md)
std::vector<ChangelogEntry> listChangelogEntries(const QString& dir) {
    std::vector<ChangelogEntry> entries;
    const auto files = QDir{dir}.entryList({"*.md"}, QDir::Files | QDir::Readable,
                                           QDir::Name | QDir::Reversed | QDir::IgnoreCase);
    for (const auto& file : files) {
        const auto name = utilqt::fromQString(QFileInfo{file}.completeBaseName());
        std::string_view rest = name;
        std::string date;
        if (rest.size() >= 10 && isDate(rest.substr(0, 10))) {
            date = rest.substr(0, 10);
            rest.remove_prefix(10);
        }
        std::string title{
            util::trim(rest.substr(std::min(rest.find_first_not_of('-'), rest.size())))};
        std::ranges::replace(title, '-', ' ');
        entries.push_back({.path = dir + "/" + file, .date = date, .title = std::move(title)});
    }
    return entries;
}

// Turns the content of an entry file into the markdown that is rendered, i.e. a
// "## YYYY-MM-DD Title" heading followed by the body. The title is taken from the first heading of
// the file, which may be a plain "# Title" or the legacy "## YYYY-MM-DD Title" form.
std::string entryToMarkdown(const ChangelogEntry& entry, std::string_view content) {
    std::string_view title = entry.title;
    std::string_view body = util::ltrim(content);
    if (body.starts_with('#')) {
        auto [heading, rest] = util::splitByFirst(body, '\n');
        heading =
            util::trim(heading.substr(std::min(heading.find_first_not_of('#'), heading.size())));
        if (!entry.date.empty() && heading.starts_with(entry.date)) {
            heading = util::trim(heading.substr(entry.date.size()));
        }
        if (!heading.empty()) title = heading;
        body = rest;
    }
    return fmt::format("## {}{}{}\n\n{}", entry.date, entry.date.empty() ? "" : " ", title, body);
}

std::string renderChangelogEntry(const ChangelogEntry& entry) {
    QFile file{entry.path};
    if (!file.open(QFile::ReadOnly | QFile::Text)) return {};
    const auto data = file.readAll();
    const std::string_view content{data.constData(), static_cast<size_t>(data.size())};
    return util::md2doc(entryToMarkdown(entry, content)).str();
}

}  // namespace

/**
 * Shows the changelog entries found in docs/changelog (or the embedded copies if the source tree
 * is not available), newest first. Entries are rendered in batches, more are appended when the
 * view is scrolled towards the end.
 */
class ChangeLog : public QTextBrowser {
public:
    explicit ChangeLog(QWidget* parent) : QTextBrowser(parent), fileWatcher_{this} {
        setObjectName("Changelog");
        setFrameShape(QFrame::NoFrame);
        setTextInteractionFlags(Qt::TextBrowserInteraction);
        setReadOnly(true);
        setUndoRedoEnabled(false);
        setAcceptRichText(false);
        setOpenExternalLinks(true);
        document()->setDefaultStyleSheet(utilqt::toQString(changelogCss));
        document()->setIndentWidth(utilqt::emToPx(this, 1.5));
        document()->setDocumentMargin(0.0);
        setContentsMargins(0, 0, 0, 0);

        if (const auto dir = findChangelogDir()) {
            dir_ = utilqt::toQString(*dir);
            // Rebuild when entries are added, removed, or edited in the source tree
            fileWatcher_.addPath(dir_);
            reloadTimer_.setSingleShot(true);
            reloadTimer_.setInterval(250);
            connect(&reloadTimer_, &QTimer::timeout, this, [this]() { reloadEntries(); });
            connect(&fileWatcher_, &QFileSystemWatcher::directoryChanged, &reloadTimer_,
                    qOverload<>(&QTimer::start));
            connect(&fileWatcher_, &QFileSystemWatcher::fileChanged, &reloadTimer_,
                    qOverload<>(&QTimer::start));
        } else {
            dir_ = utilqt::toQString(changelogResourceDir);
        }

        loadMoreTimer_.setSingleShot(true);
        // Give the lazy document layout time to settle before checking the scroll position
        loadMoreTimer_.setInterval(100);
        connect(&loadMoreTimer_, &QTimer::timeout, this, [this]() {
            if (isVisible() && nearEnd()) loadMore(batchSize);
        });
        connect(verticalScrollBar(), &QScrollBar::valueChanged, &loadMoreTimer_,
                qOverload<>(&QTimer::start));
        connect(verticalScrollBar(), &QScrollBar::rangeChanged, &loadMoreTimer_,
                qOverload<>(&QTimer::start));
    }

    void resizeEvent(QResizeEvent* event) override {
        if (!initialized_) {
            // defer loading until the widget has a size, needed for scaling images
            reloadEntries();
        }
        loadMoreTimer_.start();
        QTextBrowser::resizeEvent(event);
    }

protected:
    QVariant loadResource(int type, const QUrl& name) override {
        if (type == QTextDocument::ImageResource) {
            // image paths are relative to the changelog directory, e.g. images/foo.jpg
            const auto path = dir_ + "/" + name.path();
            if (QFile::exists(path)) {
                const auto img = QImage{path};
                const auto maxWidth = viewport()->width();
                if (maxWidth <= 0 || img.width() <= maxWidth) return img;
                return img.scaledToWidth(maxWidth, Qt::SmoothTransformation);
            }
        }
        return QTextBrowser::loadResource(type, name);
    }

private:
    static constexpr size_t batchSize = 10;

    bool nearEnd() const {
        const auto* bar = verticalScrollBar();
        return bar->maximum() - bar->value() <= bar->pageStep();
    }

    // Lists the entries anew and renders as many as were shown before, keeping the scroll position
    void reloadEntries() {
        initialized_ = true;
        const auto scrollPos = verticalScrollBar()->value();
        const auto count = std::max(loaded_, batchSize);

        if (!fileWatcher_.files().isEmpty()) fileWatcher_.removePaths(fileWatcher_.files());
        entries_ = listChangelogEntries(dir_);
        loaded_ = 0;
        if (entries_.empty()) {
            setHtml(utilqt::toQString(placeholder));
            return;
        }
        loadMore(count);
        verticalScrollBar()->setValue(scrollPos);
    }

    void loadMore(size_t count) {
        if (loaded_ >= entries_.size()) return;
        const auto end = std::min(entries_.size(), loaded_ + count);

        std::string html;
        QStringList paths;
        for (const auto& entry : std::span{entries_}.subspan(loaded_, end - loaded_)) {
            html += renderChangelogEntry(entry);
            paths.push_back(entry.path);
        }
        if (!dir_.startsWith(':') && !paths.isEmpty()) fileWatcher_.addPaths(paths);

        if (loaded_ == 0) {
            setHtml(utilqt::toQString(html));
        } else {
            // Append without touching the scroll position (unlike QTextEdit::append)
            QTextCursor cursor{document()};
            cursor.movePosition(QTextCursor::End);
            cursor.beginEditBlock();
            cursor.insertBlock();
            cursor.insertHtml(utilqt::toQString(html));
            cursor.endEditBlock();
        }
        loaded_ = end;
    }

    QString dir_;
    std::vector<ChangelogEntry> entries_;
    size_t loaded_ = 0;
    bool initialized_ = false;
    QTimer loadMoreTimer_;
    QTimer reloadTimer_;
    QFileSystemWatcher fileWatcher_;
};

using Role = WorkspaceTreeModel::Role;

namespace {

bool contains(std::string_view str, std::string_view substr) {
    auto it = std::search(
        str.begin(), str.end(),
        std::boyer_moore_horspool_searcher(
            substr.begin(), substr.end(),
            [h = std::hash<char>{}](char c) { return h(static_cast<char>(std::tolower(c))); },
            [](char l1, char r1) { return std::tolower(l1) == std::tolower(r1); }));

    return it != str.end();
}

auto annotationMatcher = [](auto getter) {
    return [getter](std::string_view str, const std::any&, const QModelIndex& i) -> bool {
        const QVariant variant = utilqt::getData(i, Role::Annotations);
        if (variant.isValid()) {
            const auto info = qvariant_cast<WorkspaceInfo>(variant);
            return contains(std::invoke(getter, *info.annotations), str);
        } else {
            return false;
        }
    };
};

auto matcher = [](Role role) {
    return [role](std::string_view str, const std::any&, const QModelIndex& i) -> bool {
        return utilqt::getData(i, role).toString().contains(utilqt::toQString(str),
                                                            Qt::CaseInsensitive);
    };
};
}  // namespace

class WorkspaceFilter : public QSortFilterProxyModel {
public:
    explicit WorkspaceFilter(QObject* parent = nullptr)
        : QSortFilterProxyModel(parent)
        , dsl_{
              {{.name = "file",
                .shortcut = "f",
                .description = "file name",
                .global = true,
                .match = matcher(Role::Name)},
               {.name = "path",
                .shortcut = "/",
                .description = "file path",
                .global = true,
                .match = matcher(Role::Path)},
               {.name = "title",
                .shortcut = "t",
                .description = "workspace title",
                .global = true,
                .match = annotationMatcher(&WorkspaceAnnotationsQt::getTitle)},
               {.name = "author",
                .shortcut = "a",
                .description = "workspace author",
                .global = true,
                .match = annotationMatcher(&WorkspaceAnnotationsQt::getAuthor)},
               {.name = "tags",
                .shortcut = "#",
                .description = "workspace tags",
                .global = true,
                .match = annotationMatcher(&WorkspaceAnnotationsQt::getTags)},
               {.name = "category",
                .shortcut = "c",
                .description = "workspace category",
                .global = true,
                .match = annotationMatcher(&WorkspaceAnnotationsQt::getCategories)},
               {.name = "processors",
                .shortcut = "p",
                .description = "search processor identifiers, display names, and class identifiers",
                .global = false,
                .match = [](std::string_view str, const std::any&, const QModelIndex& i) -> bool {
                    const QVariant variant = utilqt::getData(i, Role::Annotations);
                    if (variant.isValid()) {
                        const auto info = qvariant_cast<WorkspaceInfo>(variant);
                        for (const auto& item : info.annotations->getProcessorList()) {
                            if (contains(item.type, str) || contains(item.identifier, str) ||
                                contains(item.displayName, str)) {
                                return true;
                            }
                        }
                    }
                    return false;
                }}}} {}

    bool filterAcceptsRow(int source_row, const QModelIndex& source_parent) const override {
        const auto index = sourceModel()->index(source_row, 0, source_parent);
        return dsl_.match(index);
    }

    void setCustomFilter(const QString& filter) {
#if QT_VERSION < QT_VERSION_CHECK(6, 10, 0)
        if (dsl_.setSearchString(utilqt::fromQString(filter))) {
            invalidateFilter();
        }
#else
        const auto str = utilqt::fromQString(filter);
        if (dsl_.getSearchString() != str) {
            beginFilterChange();
            dsl_.setSearchString(str);
            endFilterChange();
        }
#endif
    }

    Document description() const {
        using P = Document::PathComponent;
        auto doc = dsl_.description();
        auto b = doc.get({P{"html"}, P{"body"}});
        auto desc = b.insert(P::first(), "div");
        desc.append("b", "Search Workspaces", {{"style", "color:white;"}});
        desc.append("p", "Example: processors:\"Volume Raycaster\" author:Martin");
        return doc;
    }

private:
    SearchDSL<QModelIndex> dsl_;
};

WelcomeWidget::WelcomeWidget(InviwoApplication* app, QWidget* parent)
    : QSplitter(parent)
    , app_(app)
    , model_(new WorkspaceTreeModel(app, this))
    , filterModel_{new WorkspaceFilter{this}} {

    setObjectName("WelcomeWidget");

    filterModel_->setSourceModel(model_);
    filterModel_->setRecursiveFilteringEnabled(true);
    filterModel_->setFilterCaseSensitivity(Qt::CaseInsensitive);

    const auto space = utilqt::refSpacePx(this);
    setOrientation(Qt::Horizontal);
    setHandleWidth(space);
    setContentsMargins(0, 0, 0, 0);

    {  // Left splitter pane ( caption | splitter ( filetree | details ) )
        auto* leftWidget = new QWidget();
        auto* leftLayout = new QVBoxLayout();
        leftWidget->setLayout(leftLayout);
        leftWidget->setContentsMargins(0, 0, 0, 0);
        leftLayout->setContentsMargins(0, 0, 0, 0);
        leftLayout->setSpacing(0);

        addWidget(leftWidget);

        {  // caption: logo + "get started"
            auto* captionLayout = new QHBoxLayout();
            auto* captionWidget = new QWidget();
            captionWidget->setLayout(captionLayout);
            auto* inviwoLogo = new QLabel(leftWidget);
            inviwoLogo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
            inviwoLogo->setPixmap(QPixmap(":/inviwo/inviwo_light.png"));
            inviwoLogo->setScaledContents(false);
            captionLayout->addWidget(inviwoLogo);

            auto* title = new QLabel("Get Started", leftWidget);
            title->setObjectName("WelcomeHeader");
            title->setAlignment(Qt::AlignLeading | Qt::AlignLeft | Qt::AlignTop);
            captionLayout->addWidget(title);
            captionWidget->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Minimum);
            captionWidget->setContentsMargins(0, 0, 0, 0);
            leftLayout->addWidget(captionWidget);
        }

        workspaceSplitter_ = new QSplitter(leftWidget);
        workspaceSplitter_->setObjectName("WelcomeWidget");
        workspaceSplitter_->setOrientation(Qt::Horizontal);
        workspaceSplitter_->setHandleWidth(space / 2);
        workspaceSplitter_->setContentsMargins(0, 0, 0, 0);
        leftLayout->addWidget(workspaceSplitter_);
        workspaceSplitter_->setSizePolicy(QSizePolicy::MinimumExpanding,
                                          QSizePolicy::MinimumExpanding);

        {  // left column: workspace filter, list of recently used workspaces, and examples
            const auto loadFile = [this](const QString& filename, bool isExample) {
                const auto action = util::getModifierAction(QApplication::keyboardModifiers());
                const auto file = utilqt::toPath(filename);
                switch (action) {
                    case ModifierAction::AppendWorkspace: emit appendWorkspace(file); break;
                    case ModifierAction::OpenWithPath:    emit loadWorkspace(file, false); break;
                    case ModifierAction::None:
                    default: emit loadWorkspace(file, isExample); break;
                }
            };
            const auto updateLoadButtons = [this](const QModelIndex& index) {
                updateDetails(index);
                disconnect(loadConnection_);
                disconnect(appendConnection_);

                if (index.isValid()) {
                    const auto filename = utilqt::getData(index, Role::FilePath).toString();
                    const auto isExample = utilqt::getData(index, Role::isExample).toBool();
                    const auto file = utilqt::toPath(filename);

                    loadConnection_ = QObject::connect(
                        loadWorkspaceBtn_, &QToolButton::clicked, this, [this, file, isExample]() {
                            if (util::getModifierAction(QApplication::keyboardModifiers()) ==
                                ModifierAction::OpenWithPath) {
                                emit loadWorkspace(file, false);
                            } else {
                                emit loadWorkspace(file, isExample);
                            }
                        });
                    appendConnection_ =
                        QObject::connect(appendWorkspaceBtn_, &QToolButton::clicked, this,
                                         [this, file]() { emit appendWorkspace(file); });
                }
            };

            workspaceTreeView_ = new WorkspaceTreeView(filterModel_, this);
            workspaceTreeView_->setMinimumWidth(utilqt::emToPx(this, 25));
            workspaceTreeView_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            workspaceTreeView_->setVisible(!getSetting("showWorkSpaceGridView", true).toBool());

            connect(workspaceTreeView_, &WorkspaceTreeView::loadFile, this, loadFile);
            connect(workspaceTreeView_, &WorkspaceTreeView::selectFile, this, updateLoadButtons);

            workspaceGridView_ = new WorkspaceGridView(filterModel_, this);
            workspaceGridView_->setMinimumWidth(utilqt::emToPx(this, 25));
            workspaceGridView_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            workspaceGridView_->setVisible(getSetting("showWorkSpaceGridView", true).toBool());

            connect(workspaceGridView_, &WorkspaceGridView::loadFile, this, loadFile);
            connect(workspaceGridView_, &WorkspaceGridView::selectFile, this, updateLoadButtons);

            // record user-driven expand/collapse so it can be restored across rebuilds and
            // restarts; suppressed while searching, see expandTreeView()
            const auto trackExpansion = [this](bool expand, bool fromGrid) {
                return [this, expand, fromGrid](const QModelIndex& viewIndex) {
                    if (searchActive_) return;
                    const auto sourceIdx = toSource(viewIndex, fromGrid);
                    if (!sourceIdx.isValid()) return;
                    if (expand) {
                        expandedPaths_.insert(nodePath(sourceIdx));
                    } else {
                        expandedPaths_.remove(nodePath(sourceIdx));
                    }
                };
            };
            connect(workspaceTreeView_, &QTreeView::expanded, this, trackExpansion(true, false));
            connect(workspaceTreeView_, &QTreeView::collapsed, this, trackExpansion(false, false));
            connect(workspaceGridView_, &QTreeView::expanded, this, trackExpansion(true, true));
            connect(workspaceGridView_, &QTreeView::collapsed, this, trackExpansion(false, true));

            connect(
                model_, &WorkspaceTreeModel::dataChanged, this,
                [this](const QModelIndex& topLeft, const QModelIndex&, const QVector<int>&) {
                    if (detailsIndex_.isValid() && topLeft.isValid()) {
                        const auto detailsFile = utilqt::fromQString(
                            utilqt::getData(detailsIndex_, Role::FilePath).toString());
                        const auto changedFile = utilqt::fromQString(
                            utilqt::getData(topLeft, Role::FilePath).toString());

                        if (detailsFile == changedFile) {
                            const QFileInfo info(
                                utilqt::getData(detailsIndex_, Role::FilePath).toString());
                            const QVariant variant =
                                utilqt::getData(detailsIndex_, Role::Annotations);
                            if (variant.isValid()) {
                                const auto workspaceInfo = qvariant_cast<WorkspaceInfo>(variant);
                                const auto doc =
                                    createDetailsDocument(info, *workspaceInfo.annotations);
                                details_->setHtml(utilqt::toQString(doc));
                            } else {
                                const auto doc = createDetailsDocument(info);
                                details_->setHtml(utilqt::toQString(doc));
                            }
                        }
                    }
                },
                Qt::QueuedConnection);

            auto* toolbarLayout = new QHBoxLayout();
            filterLineEdit_ = new QLineEdit();
            filterLineEdit_->setPlaceholderText("Search for Workspace...");
            filterLineEdit_->installEventFilter(
                new LineEditEventFilter(workspaceTreeView_, filterLineEdit_, false));
            filterLineEdit_->installEventFilter(
                new LineEditEventFilter(workspaceGridView_, filterLineEdit_, false));
            QIcon clearIcon;
            clearIcon.addFile(":/svgicons/lineedit-clear.svg",
                              utilqt::emToPx(this, QSizeF(0.3, 0.3)), QIcon::Normal);
            clearIcon.addFile(":/svgicons/lineedit-clear-active.svg",
                              utilqt::emToPx(this, QSizeF(0.3, 0.3)), QIcon::Active);
            clearIcon.addFile(":/svgicons/lineedit-clear-active.svg",
                              utilqt::emToPx(this, QSizeF(0.3, 0.3)), QIcon::Selected);
            auto* clearAction = filterLineEdit_->addAction(clearIcon, QLineEdit::TrailingPosition);
            clearAction->setVisible(false);
            connect(clearAction, &QAction::triggered, filterLineEdit_, &QLineEdit::clear);
            connect(filterLineEdit_, &QLineEdit::textChanged, this,
                    [this, clearAction](const QString& str) {
                        filterModel_->setCustomFilter(str);

                        expandTreeView();
                        selectFirstLeaf();

                        clearAction->setVisible(!str.isEmpty());
                    });
            filterLineEdit_->setToolTip(utilqt::toQString(filterModel_->description()));

            toolbarLayout->addWidget(filterLineEdit_);

            auto* horizontalSpacer = new QSpacerItem(utilqt::emToPx(this, 1.0), 0,
                                                     QSizePolicy::Minimum, QSizePolicy::Minimum);
            toolbarLayout->addItem(horizontalSpacer);

            auto expandCollapse = QIcon();
            expandCollapse.addFile(":/svgicons/treelist-expand.svg", QSize(), QIcon::Normal,
                                   QIcon::Off);
            expandCollapse.addFile(":/svgicons/treelist-collapse.svg", QSize(), QIcon::Normal,
                                   QIcon::On);

            const auto createToolButton = [&](auto text, const QIcon& icon, auto callback) {
                auto* btn = new QToolButton();
                btn->setToolTip(text);
                btn->setIcon(icon);
                btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
                btn->setIconSize(utilqt::emToPx(this, QSizeF(2.5, 2.5)));
                connect(btn, &QToolButton::clicked, this, callback);
                return btn;
            };

            auto* expandCollapseBtn =
                createToolButton("Expand/Collapse", expandCollapse, [this](bool expand) {
                    if (expand) {
                        workspaceGridView_->expandRecursively({});
                        workspaceTreeView_->expandRecursively({});
                    } else {
                        workspaceGridView_->collapseAll();
                        workspaceTreeView_->collapseAll();
                    }
                });
            expandCollapseBtn->setCheckable(true);
            auto* gridListBtn =
                createToolButton("Workspace Grid View", QIcon(":/svgicons/gridlist.svg"), [this]() {
                    setSetting("showWorkSpaceGridView", true);
                    workspaceGridView_->setVisible(true);
                    workspaceTreeView_->setVisible(false);
                });
            auto* treeViewBtn = createToolButton("Workspace Tree View",
                                                 QIcon(":svgicons/detaillist.svg"), [this]() {
                                                     setSetting("showWorkSpaceGridView", false);
                                                     workspaceGridView_->setVisible(false);
                                                     workspaceTreeView_->setVisible(true);
                                                 });
            toolbarLayout->addWidget(expandCollapseBtn);
            toolbarLayout->addWidget(gridListBtn);
            toolbarLayout->addWidget(treeViewBtn);

            auto* fileTreeLayout = new QVBoxLayout();
            fileTreeLayout->addLayout(toolbarLayout);
            fileTreeLayout->addWidget(workspaceTreeView_);
            fileTreeLayout->addWidget(workspaceGridView_);
            auto* filetreeWidget = new QWidget();
            filetreeWidget->setLayout(fileTreeLayout);
            fileTreeLayout->setContentsMargins(2 * space, 0, 0, 0);
            workspaceSplitter_->addWidget(filetreeWidget);
        }

        {  // center column:
            // stacked widget with drag&drop hint/workspace details
            // and buttons for loading workspaces
            centerStackedWidget_ = new QStackedWidget();
            centerStackedWidget_->setContentsMargins(space, 0, 0, 2 * space);

            {
                auto* dragAndDrop = new QSvgWidget(QString(":/svgicons/dragndrop.svg"));
                dragAndDrop->setToolTip("Drag & drop data here to load");
                dragAndDrop->setObjectName("dragndrop");
                dragAndDrop->renderer()->setAspectRatioMode(Qt::AspectRatioMode::KeepAspectRatio);
                dragAndDrop->setMaximumHeight(600);
                auto* dragAndDropLayout = new QVBoxLayout();
                dragAndDropLayout->addStretch();
                dragAndDropLayout->addWidget(dragAndDrop);
                dragAndDropLayout->addStretch();
                auto* w = new QWidget();
                w->setLayout(dragAndDropLayout);

                centerStackedWidget_->addWidget(w);
            }

            details_ = new QTextEdit(leftWidget);
            details_->setObjectName("NetworkDetails");
            details_->setReadOnly(true);
            details_->setFrameShape(QFrame::NoFrame);
            details_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
            details_->setContentsMargins(0, 0, 0, 0);
            details_->document()->setDocumentMargin(0.0);
            details_->setVisible(false);

            centerStackedWidget_->addWidget(details_);

            auto* buttonLayout = new QHBoxLayout();
            buttonLayout->setSpacing(6);
            const auto createButton = [&](const QString& str, const QString& iconpath,
                                          const QString& toolTip, const QString& objName,
                                          auto&& function) {
                auto* button = new QToolButton(leftWidget);
                button->setText(str);
                button->setIcon(QIcon(iconpath));
                button->setIconSize(utilqt::emToPx(this, QSize(7, 7)));
                button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
                button->setToolTip(toolTip);
                button->setObjectName(objName);
                buttonLayout->addWidget(button);

                if constexpr (!std::is_same_v<std::decay_t<decltype(function)>, std::nullopt_t>) {
                    QObject::connect(button, &QToolButton::clicked, this,
                                     std::forward<decltype(function)>(function));
                }

                return button;
            };

            loadWorkspaceBtn_ =
                createButton("Load", ":/svgicons/open.svg", "Open selected workspace",
                             "LoadWorkspaceToolButton", std::nullopt);
            loadWorkspaceBtn_->setEnabled(false);
            appendWorkspaceBtn_ = createButton("Append", ":/svgicons/open-append.svg",
                                               "Append selected workspace to current one",
                                               "AppendWorkspaceToolButton", std::nullopt);
            appendWorkspaceBtn_->setEnabled(false);

            buttonLayout->addItem(new QSpacerItem(utilqt::emToPx(this, 2.0),
                                                  utilqt::emToPx(this, 2.0), QSizePolicy::Expanding,
                                                  QSizePolicy::Minimum));

            newButton_ = createButton("New", ":/svgicons/newfile.svg", "Create an empty workspace",
                                      "NewWorkspaceToolButton", [this]() { emit newWorkspace(); });

            openButton_ =
                createButton("Open...", ":/svgicons/open.svg", "Open workspace from disk",
                             "OpenWorkspaceToolButton", [this]() { emit openWorkspace(); });

            restoreButton_ =
                createButton("Restore", ":/svgicons/revert.svg",
                             "Restore last automatically saved workspace if available",
                             "OpenWorkspaceToolButton", [this]() { emit restoreWorkspace(); });

            auto* centerWidget = new QWidget();
            auto* centerLayout = new QVBoxLayout();
            centerLayout->addWidget(centerStackedWidget_);
            centerLayout->addLayout(buttonLayout);
            centerLayout->setContentsMargins(space, 0, 0, 2 * space);
            centerLayout->setSpacing(2 * space);
            centerWidget->setLayout(centerLayout);
            centerWidget->setSizePolicy(QSizePolicy::MinimumExpanding,
                                        QSizePolicy::MinimumExpanding);

            workspaceSplitter_->addWidget(centerWidget);
        }
        workspaceSplitter_->setStretchFactor(0, 2);  // FileTree
        workspaceSplitter_->setStretchFactor(1, 3);  // Center widget
        workspaceSplitter_->setCollapsible(0, false);
        workspaceSplitter_->setCollapsible(1, false);
        workspaceSplitter_->handle(1)->setAttribute(Qt::WA_Hover);
    }
    {  // right splitter pane: changelog / options
        auto* rightColumn = new QFrame(this);
        rightColumn->setContentsMargins(0, 0, 0, 0);

        addWidget(rightColumn);
        setStretchFactor(0, 2);  // left + center widget (workspace view + details)
        setStretchFactor(1, 1);  // rightColumn (changelog)
        rightColumn->setObjectName("WelcomeRightColumn");
        auto* rightColumnLayout = new QVBoxLayout(rightColumn);
        rightColumnLayout->setContentsMargins(space, 0, 0, 3 * space);

        {
            auto* title = new QLabel("Latest Changes", rightColumn);
            title->setObjectName("ChangeLog");
            rightColumnLayout->addWidget(title);

            changelog_ = new ChangeLog(rightColumn);
            QSizePolicy sizePolicy1(changelog_->sizePolicy());
            sizePolicy1.setVerticalStretch(100);
            changelog_->setSizePolicy(sizePolicy1);
            rightColumnLayout->addWidget(changelog_);
        }

        rightColumnLayout->addItem(
            new QSpacerItem(space, space, QSizePolicy::Minimum, QSizePolicy::Fixed));

        {
            auto* autoloadWorkspace = new QCheckBox("&Auto-load last workspace", rightColumn);
            autoloadWorkspace->setChecked(getSetting("autoloadLastWorkspace", false).toBool());
            QObject::connect(autoloadWorkspace, &QCheckBox::toggled, this, [this](bool checked) {
                setSetting("autoloadLastWorkspace", checked);
            });
            rightColumnLayout->addWidget(autoloadWorkspace);

            auto* showOnStartup = new QCheckBox("&Show this page on startup", rightColumn);
            showOnStartup->setChecked(getSetting("showWelcomePage", true).toBool());
            QObject::connect(showOnStartup, &QCheckBox::toggled, this,
                             [this](bool checked) { setSetting("showWelcomePage", checked); });
            rightColumnLayout->addWidget(showOnStartup);
        }
    }
    // ensure that the splitter handle responds to hover events
    // see https://bugreports.qt.io/browse/QTBUG-13768
    handle(1)->setAttribute(Qt::WA_Hover);

    // hide changelog on screens with less width than 1400
    const auto getScreen = []() { return utilqt::getApplicationMainWindow()->screen(); };

    if (getScreen()->size().width() < 1400) {
        setSizes(QList<int>({1, 0}));
    }

    restoreState(getSetting("changelogSplitter").toByteArray());
    // update internal status of splitter handle since restoreState() does not trigger
    // splitterMoved() itself
    splitterMoved(sizes()[0], 1);
    workspaceSplitter_->restoreState(getSetting("workspaceSplitter").toByteArray());

    setTabOrder({filterLineEdit_, workspaceTreeView_, workspaceGridView_, loadWorkspaceBtn_,
                 appendWorkspaceBtn_, newButton_, openButton_, restoreButton_, details_,
                 changelog_});
    setFocusProxy(filterLineEdit_);
}

void WelcomeWidget::updateRecentWorkspaces(const QStringList& list) {
    model_->updateRecentWorkspaces(list);
}

void WelcomeWidget::enableRestoreButton(bool hasRestoreWorkspace) {
    restoreButton_->setEnabled(hasRestoreWorkspace);
}

void WelcomeWidget::setFilterString(std::string_view str) {
    filterLineEdit_->setText(utilqt::toQString(str));
}

void WelcomeWidget::selectFirstLeaf() {
    // select first leaf node
    const QTreeView* view = workspaceGridView_->isVisible()
                                ? static_cast<QTreeView*>(workspaceGridView_)
                                : static_cast<QTreeView*>(workspaceTreeView_);
    const auto gridIndex = findFirstLeaf(view->model());
    view->selectionModel()->setCurrentIndex(gridIndex, QItemSelectionModel::ClearAndSelect);

    // Seems we don't get any notification about the current item changing when we clear it.
    if (!gridIndex.isValid()) updateDetails(QModelIndex{});
}

void WelcomeWidget::expandTreeView() {
    if (filterLineEdit_->text().isEmpty()) {
        // leaving (or not in) search mode: restore whatever was expanded beforehand;
        // expandedPaths_ is left untouched while searchActive_, so it still holds that state
        const bool wasSearching = searchActive_;
        searchActive_ = false;
        applyExpandedPaths(expandedPaths_);
        if (wasSearching) {
            ensureSelectionVisible();
        }
    } else {
        // search mode: show everything, but don't persist this transient state
        searchActive_ = true;
        workspaceTreeView_->expandAll();
        workspaceGridView_->expandAll();
    }
}

QString WelcomeWidget::nodePath(const QModelIndex& sourceIndex) {
    QStringList parts;
    for (auto idx = sourceIndex; idx.isValid(); idx = idx.parent()) {
        parts.prepend(idx.data(Qt::DisplayRole).toString());
    }
    // separator can't be '/': Custom-category captions are themselves directory paths
    return parts.join(QChar(0x1f));
}

QModelIndex WelcomeWidget::toSource(const QModelIndex& viewIndex, bool fromGrid) const {
    if (!viewIndex.isValid()) return {};
    if (fromGrid) {
        return filterModel_->mapToSource(workspaceGridView_->proxy().mapToSource(viewIndex));
    }
    return filterModel_->mapToSource(viewIndex);
}

void WelcomeWidget::applyExpandedPaths(const QSet<QString>& paths) {
    const QSet<QString> target =
        paths;  // defensive copy: collapseAll() below mutates expandedPaths_
    const bool wasSearchActive = std::exchange(searchActive_, true);

    workspaceTreeView_->collapseAll();
    workspaceGridView_->collapseAll();

    std::function<void(const QModelIndex&)> visit = [&](const QModelIndex& sourceParent) {
        const int rows = model_->rowCount(sourceParent);
        for (int row = 0; row < rows; ++row) {
            const auto sourceIdx = model_->index(row, 0, sourceParent);
            if (utilqt::getData(sourceIdx, Role::Type) == WorkspaceTreeModel::Type::File) continue;

            if (target.contains(nodePath(sourceIdx))) {
                if (const auto filterIdx = filterModel_->mapFromSource(sourceIdx);
                    filterIdx.isValid()) {
                    workspaceTreeView_->expand(filterIdx);
                    if (const auto gridIdx = workspaceGridView_->proxy().mapFromSource(filterIdx);
                        gridIdx.isValid()) {
                        workspaceGridView_->expand(gridIdx);
                    }
                }
            }
            visit(sourceIdx);
        }
    };
    visit({});

    searchActive_ = wasSearchActive;
    expandedPaths_ = target;
}

void WelcomeWidget::ensureSelectionVisible() {
    QTreeView* view = workspaceGridView_->isVisible() ? static_cast<QTreeView*>(workspaceGridView_)
                                                      : static_cast<QTreeView*>(workspaceTreeView_);
    if (!view->selectionModel()) return;
    for (auto idx = view->selectionModel()->currentIndex().parent(); idx.isValid();
         idx = idx.parent()) {
        view->expand(idx);
    }
}

void WelcomeWidget::showEvent(QShowEvent* event) {
    const auto expandSection = [this](std::string_view section) {
        const auto modelIdx = model_->getCategoryIndex(section);
        if (const auto filterIdx = filterModel_->mapFromSource(modelIdx); filterIdx.isValid()) {
            workspaceTreeView_->expandRecursively(filterIdx);

            if (const auto proxyIdx = workspaceGridView_->proxy().mapFromSource(filterIdx);
                proxyIdx.isValid()) {
                workspaceGridView_->expandRecursively(proxyIdx);
            }
        }
    };

    if (!event->spontaneous()) {
        try {
            model_->updateRestoreEntries();
            model_->updateCustomEntries();
            model_->updateExampleEntries();
            model_->updateRegressionTestEntries();

            if (const auto stored = getSetting("expandedTreePaths"); stored.isValid()) {
                const auto list = stored.toStringList();
                expandedPaths_ = QSet<QString>(list.begin(), list.end());
            } else if (filterLineEdit_->text().isEmpty()) {
                expandSection(WorkspaceTreeModel::recent);
                expandSection(WorkspaceTreeModel::examples);
            }

        } catch (const Exception& e) {
            log::exception(e);
        } catch (const std::exception& e) {
            log::exception(e);
        }
        expandTreeView();
    }

    QSplitter::showEvent(event);
    filterLineEdit_->setFocus(Qt::OtherFocusReason);
}

void WelcomeWidget::hideEvent(QHideEvent* event) {
    setSetting("changelogSplitter", saveState());
    setSetting("workspaceSplitter", workspaceSplitter_->saveState());
    setSetting("expandedTreePaths", QStringList(expandedPaths_.values()));

    QSplitter::hideEvent(event);
}

void WelcomeWidget::keyPressEvent(QKeyEvent* event) {
    if ((event->key() >= Qt::Key_0) && (event->key() <= Qt::Key_9) &&
        event->modifiers().testFlag(Qt::ControlModifier)) {
        const int number = [key = event->key()]() {
            if (key == Qt::Key_0) return 9;
            return key - Qt::Key_1;
        }();
        const auto index = model_->getCategoryIndex(WorkspaceTreeModel::recent);
        if (const auto selIndex = filterModel_->mapFromSource(index); selIndex.isValid()) {
            if (const auto wsIndex = filterModel_->index(number, 0, selIndex); wsIndex.isValid()) {
                const auto filename = utilqt::getData(wsIndex, Role::FilePath).toString();
                const auto isExample = utilqt::getData(wsIndex, Role::isExample).toBool();
                emit loadWorkspace(utilqt::toPath(filename), isExample);
            }
            event->accept();
        }
    } else if ((event->key() == Qt::Key_Return) || (event->key() == Qt::Key_Enter)) {
        const auto action = util::getModifierAction(QApplication::queryKeyboardModifiers());
        if (action == ModifierAction::AppendWorkspace) {
            appendWorkspaceBtn_->animateClick();
        } else {
            loadWorkspaceBtn_->animateClick();
        }
        event->accept();
    } else if (event->key() == Qt::Key_Escape) {
        emit hideWelcomeWidget();
    }
    QWidget::keyPressEvent(event);
}

namespace {
std::string formatTitle(std::string str) {
    if (!str.empty()) str[0] = static_cast<char>(std::toupper(str[0]));
    replaceInString(str, "-", " ");
    replaceInString(str, "_", " ");
    return str;
}

std::string formatDescription(std::string_view str) {
    auto string = util::htmlEncode(str);
    replaceInString(string, "\n", "<br/>");
    return string;
}
}  // namespace

void WelcomeWidget::updateDetails(const QModelIndex& index) {
    detailsIndex_ = index;

    loadWorkspaceBtn_->setEnabled(index.isValid());
    appendWorkspaceBtn_->setEnabled(index.isValid());
    if (!index.isValid()) {
        centerStackedWidget_->setCurrentIndex(0);
        details_->clear();
        return;
    }

    const QFileInfo info(utilqt::getData(index, Role::FilePath).toString());
    const QVariant variant = utilqt::getData(index, Role::Annotations);
    if (variant.isValid()) {
        const auto workspaceInfo = qvariant_cast<WorkspaceInfo>(variant);
        const auto doc = createDetailsDocument(info, *workspaceInfo.annotations);
        details_->setHtml(utilqt::toQString(doc));
    } else {
        const auto doc = createDetailsDocument(info);
        details_->setHtml(utilqt::toQString(doc));
    }
    centerStackedWidget_->setCurrentIndex(1);
}

Document WelcomeWidget::createDetailsDocument(const QFileInfo& info) {
    const auto* const dateFormat = "yyyy-MM-dd hh:mm:ss";
    const auto createdStr = utilqt::fromQString(info.birthTime().toString(dateFormat));
    const auto modifiedStr = utilqt::fromQString(info.lastModified().toString(dateFormat));
    const auto titleStr = formatTitle(utilqt::fromQString(info.completeBaseName()));

    Document doc;
    auto body = doc.append("html").append("body");
    body.append("div", titleStr,
                {{"style", "font-size:45pt; color:#268bd2; margin-top:0em; padding-top:0em;"}});

    auto table = body.append("table", "", {{"style", "margin-bottom:1em;"}});
    const auto addRow = [&](std::string_view name, std::string_view value) {
        if (value.empty()) return;
        auto tr = table.append("tr");
        tr.append("td", name, {{"style", "text-align:right;padding-right:0.4em"}});
        tr.append("td", util::htmlEncode(value), {{"style", "color:#ebe5df; font-weight:500;"}});
    };

    addRow("File", utilqt::fromQString(info.fileName()));
    addRow("Path", utilqt::fromQString(info.path()));
    addRow("Modified", modifiedStr);
    addRow("Created", createdStr);

    return doc;
}

Document WelcomeWidget::createDetailsDocument(const QFileInfo& info,
                                              const WorkspaceAnnotationsQt& annotations) const {

    const auto* const dateFormat = "yyyy-MM-dd hh:mm:ss";
    const auto createdStr = utilqt::fromQString(info.birthTime().toString(dateFormat));
    const auto modifiedStr = utilqt::fromQString(info.lastModified().toString(dateFormat));
    const auto titleStr = (!annotations.getTitle().empty())
                              ? annotations.getTitle()
                              : formatTitle(utilqt::fromQString(info.completeBaseName()));
    const auto description = formatDescription(annotations.getDescription());

    Document doc;
    auto body = doc.append("html").append("body");
    body.append("div", titleStr,
                {{"style", "font-size:45pt; color:#268bd2; margin-top:0em; padding-top:0em;"}});

    auto table = body.append("table", "", {{"style", "margin-bottom:1em;"}});
    const auto addRow = [&](std::string_view name, std::string_view value) {
        if (value.empty()) return;
        auto tr = table.append("tr");
        tr.append("td", name, {{"style", "text-align:right;padding-right:0.4em"}});
        tr.append("td", util::htmlEncode(value), {{"style", "color:#ebe5df; font-weight:500;"}});
    };

    addRow("File", utilqt::fromQString(info.fileName()));
    addRow("Path", utilqt::fromQString(info.path()));
    addRow("Modified", modifiedStr);
    addRow("Created", createdStr);
    addRow("Author", annotations.getAuthor());
    addRow("Tags", annotations.getTags());
    addRow("Categories", annotations.getCategories());
    addRow("Description", description);

    auto content = body.append("div").append("span");
    const int maxImageSize = utilqt::emToPx(this, 32);
    const auto addImage = [&content, maxImageSize](auto item) {
        if (!item.isValid()) return;
        auto img = content.append("table", "", {{"style", "float: left;"}});
        img.append("tr").append("td").append("h3", item.name, {{"style", "font-weight:600;"}});
        img.append("tr").append("td").append(
            "img", "",
            {[&]() -> std::pair<const std::string, std::string> {
                 if (item.size.x > item.size.y) {
                     return {"width", std::to_string(std::min(maxImageSize, item.size.x))};
                 } else {
                     return {"height", std::to_string(std::min(maxImageSize, item.size.y))};
                 }
             }(),
             {"src", "data:image/jpeg;base64," + item.base64jpeg}});
    };

    for (const auto& elem : annotations.getCanvasImages()) {
        addImage(elem);
    }
    if (annotations.getNetworkImage().isValid()) {
        addImage(annotations.getNetworkImage());
    }
    const auto processorCounts = annotations.getProcessorCounts();

    auto processorList = content.append("tabel", "", {{"style", "float: left;"}});
    processorList.append("tr").append("td").append("h3", "Processors",
                                                   {{"style", "font-weight:600;"}});
    if (!processorCounts.empty()) {
        auto pTable = processorList.append("tr").append("td").append("table", "",
                                                                     {{"style", "min-width:15em"}});
        for (auto&& [name, count] : processorCounts) {
            auto tr = pTable.append("tr");
            tr.append("td", util::htmlEncode(name),
                      {{"style", "text-align:left;padding-right:1em"}});
            tr.append("td", fmt::to_string(count), {{"style", "font-weight:500;"}});
        }
    } else {
        processorList.append("tr").append("td", "Network is empty");
    }

    return doc;
}

QModelIndex WelcomeWidget::findFirstLeaf(QAbstractItemModel* model, QModelIndex parent) {
    if (!model->hasChildren(parent)) return parent;
    return findFirstLeaf(model, model->index(0, 0, parent));
}

WelcomeWidget& WelcomeWidget::setSetting(const QString& key, const QVariant& value) {
    QSettings settings;
    settings.beginGroup(objectName());
    settings.setValue(key, value);
    settings.endGroup();
    return *this;
}
QVariant WelcomeWidget::getSetting(const QString& key, const QVariant& defaultValue) const {
    QSettings settings;
    settings.beginGroup(objectName());
    auto value = settings.value(key, defaultValue);
    settings.endGroup();
    return value;
}

namespace detail {

class ChangelogSplitterHandle : public QSplitterHandle {
public:
    ChangelogSplitterHandle(Qt::Orientation orientation, QSplitter* parent);
    virtual QSize sizeHint() const override;
    virtual void mouseDoubleClickEvent(QMouseEvent*) override { collapseButton_->click(); }

private:
    QLabel* label_;
    QToolButton* collapseButton_;
    int prevWidth_;
    bool collapsed_;
};

ChangelogSplitterHandle::ChangelogSplitterHandle(Qt::Orientation orientation, QSplitter* parent)
    : QSplitterHandle{orientation, parent}
    , label_((this->orientation() == Qt::Horizontal) ? new VerticalLabel() : new QLabel())
    , prevWidth_{250}
    , collapsed_{false} {
    const auto space = utilqt::refSpacePx(this);

    label_->setObjectName("splitterHandleTitle");
    label_->setSizePolicy(QSizePolicy(QSizePolicy::Policy::Fixed, QSizePolicy::Policy::Fixed));
    label_->setMinimumHeight(20);
    label_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    if (collapsed_) {
        label_->setText("Latest Changes");
    }
    collapseButton_ = new QToolButton(this);
    collapseButton_->setObjectName("collapseButton");
    QIcon icon;
    icon.addFile(":/svgicons/arrow-right-enabled.svg", QSize(), QIcon::Mode::Active,
                 QIcon::State::Off);
    icon.addFile(":/svgicons/arrow-left-enabled.svg", QSize(), QIcon::Mode::Active,
                 QIcon::State::On);
    collapseButton_->setIcon(icon);
    collapseButton_->setCheckable(true);
    collapseButton_->setChecked(collapsed_);
    collapseButton_->setFixedSize(QSize(19, 19));
    collapseButton_->setCursor(QCursor(Qt::ArrowCursor));

    auto* l = new QVBoxLayout();
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(space);
    l->setSizeConstraint(QLayout::SetMinimumSize);
    l->addStretch(2);
    l->addWidget(label_);
    l->addWidget(collapseButton_);
    l->addStretch(2);
    setLayout(l);

    connect(parent, &QSplitter::splitterMoved, this, [this](int, int index) {
        auto* s = splitter();
        if (const int idx = s->indexOf(this); idx != index) return;

        const bool collapsed = (s->sizes()[index] == 0);
        if (collapsed_ != collapsed) {
            collapsed_ = collapsed;
            collapseButton_->setChecked(collapsed_);
            label_->setText(collapsed_ ? "Latest Changes" : "");
        }
    });

    connect(collapseButton_, &QToolButton::clicked, this, [this]() {
        auto* s = splitter();
        const int index = s->indexOf(this);

        const bool isCollapsed = (s->sizes()[index] == 0);
        if (isCollapsed == collapsed_) {
            if (!collapsed_) {
                prevWidth_ = s->sizes()[index];
            }
            ivec2 range(0);
            s->getRange(index, &range.x, &range.y);
            const int newWidth = !collapsed_ ? 0 : prevWidth_;
            moveSplitter(range.y - newWidth);
        }
    });
}

QSize ChangelogSplitterHandle::sizeHint() const {
    QSize size = QSplitterHandle::sizeHint();
    // ensure the label fits
    if (orientation() == Qt::Horizontal) {
        size.rwidth() = label_->width();
    } else {
        size.rheight() = label_->width();
    }
    return size;
}

}  // namespace detail

QSplitterHandle* WelcomeWidget::createHandle() {
    return new detail::ChangelogSplitterHandle(orientation(), this);
}
}  // namespace inviwo
