#include "OpenFileDialog.hpp"

#include "ui/themes/StudioStyle.hpp"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStandardPaths>
#include <QToolButton>
#include <QTreeView>

namespace entrelis::ui {
namespace {

QString tr(const char* message)
{
    return QCoreApplication::translate("OpenFileDialog", message);
}

class StationFileIcons final : public QFileIconProvider
{
public:
    explicit StationFileIcons(const QColor& accent)
        : archive_(artwork(Glyph::Archive, accent, 18)), file_(artwork(Glyph::File, accent, 18)) {}

    QIcon icon(const QFileInfo& info) const override
    {
        if (info.isFile()) {
            const auto suffix = info.suffix().toLower();
            if (suffix == "huf") { return archive_; }
            if (suffix == "bin" || suffix == "txt") { return file_; }
        }
        return QFileIconProvider::icon(info);
    }

    QString type(const QFileInfo& info) const override
    {
        if (info.isFile()) {
            const auto suffix = info.suffix().toLower();
            if (suffix == "huf") { return tr("Huffman archive"); }
            if (suffix == "bin") { return tr("Binary file"); }
            if (suffix == "txt") { return tr("Text file"); }
        }
        return QFileIconProvider::type(info);
    }

private:
    QIcon archive_;
    QIcon file_;
};

// Keep the directory chain visible so filtering never changes the current folder.
class FileNameFilter final : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

    bool filterAcceptsRow(int row, const QModelIndex& parent) const override
    {
        const auto* files = qobject_cast<QFileSystemModel*>(sourceModel());
        return QSortFilterProxyModel::filterAcceptsRow(row, parent)
            || (files && files->isDir(files->index(row, 0, parent)));
    }
};

void addHeader(QFileDialog& dialog, bool archive, const QColor& accent)
{
    auto* header = new QWidget(&dialog);
    header->setObjectName("pickerHeader");
    auto* row = new QHBoxLayout(header);
    row->setContentsMargins(20, 15, 20, 15);
    row->setSpacing(12);
    auto* icon = new QLabel;
    icon->setObjectName("pickerIcon");
    icon->setFixedSize(44, 44);
    icon->setAlignment(Qt::AlignCenter);
    icon->setPixmap(artwork(archive ? Glyph::Archive : Glyph::Open, accent, 25));
    row->addWidget(icon);
    auto* text = new QVBoxLayout;
    text->setSpacing(2);
    auto* title = new QLabel(archive ? tr("Open archive") : tr("Open file"));
    title->setProperty("role", "pageHeading");
    text->addWidget(title);
    auto* hint = new QLabel(archive ? tr("Choose a Huffman archive to verify and decompress.")
                                    : tr("Choose a source file or open a .huf archive."));
    hint->setProperty("role", "small");
    text->addWidget(hint);
    row->addLayout(text, 1);

    auto* search = new QLineEdit;
    search->setObjectName("pickerSearch");
    search->setPlaceholderText(tr("Filter files in this folder"));
    search->setAccessibleName(search->placeholderText());
    search->setToolTip(tr("Filter filenames (Ctrl+F)"));
    search->setClearButtonEnabled(true);
    search->setFixedWidth(240);
    search->addAction(QIcon(artwork(Glyph::Search, accent, 17)), QLineEdit::LeadingPosition);
    row->addWidget(search);
    dialog.layout()->setMenuBar(header);

    auto* filter = new FileNameFilter(&dialog);
    filter->setFilterCaseSensitivity(Qt::CaseInsensitive);
    dialog.setProxyModel(filter);
    auto* name = dialog.findChild<QLineEdit*>("fileNameEdit");
    auto* view = dialog.findChild<QTreeView*>("treeView");
    QObject::connect(search, &QLineEdit::textChanged, filter, [filter, name, view](const QString& pattern) {
        // Clear the current index first so Qt cannot silently select a neighboring file.
        if (name && !name->text().contains(pattern, Qt::CaseInsensitive)) {
            if (view) { view->selectionModel()->clear(); }
            name->clear();
        }
        filter->setFilterFixedString(pattern);
    });
    QObject::connect(&dialog, &QFileDialog::directoryEntered, search, &QLineEdit::clear);
    auto* find = new QShortcut(QKeySequence::Find, &dialog);
    QObject::connect(find, &QShortcut::activated, search, [search] {
        search->setFocus();
        search->selectAll();
    });
}

void styleControls(QFileDialog& dialog, const QColor& accent)
{
    // Qt owns the browser controls and their navigation, keyboard and selection logic.
    const auto tool = [&](const char* name, Glyph glyph, bool reverse = false) {
        if (auto* button = dialog.findChild<QToolButton*>(name)) {
            const auto image = artwork(glyph, accent, 18);
            button->setIcon(QIcon(reverse ? image.transformed(QTransform::fromScale(-1, 1)) : image));
            button->setIconSize({18, 18});
            button->setFixedSize(34, 34);
        }
    };
    tool("backButton", Glyph::Arrow, true);
    tool("forwardButton", Glyph::Arrow);
    tool("toParentButton", Glyph::Up);
    tool("newFolderButton", Glyph::NewFolder);
    tool("listModeButton", Glyph::Menu);
    tool("detailModeButton", Glyph::Table);
    if (auto* box = dialog.findChild<QDialogButtonBox*>()) {
        if (auto* open = box->button(QDialogButtonBox::Open)) {
            open->setProperty("role", "primary");
        }
    }
    if (auto* view = dialog.findChild<QTreeView*>("treeView")) {
        view->setAlternatingRowColors(true);
        auto* header = view->header();
        header->setStretchLastSection(false);
        header->setSectionResizeMode(0, QHeaderView::Stretch);
        header->setMinimumSectionSize(96);
        view->setColumnWidth(1, 100);
        view->setColumnWidth(2, 150);
        view->setColumnWidth(3, 180);
    }
    if (auto* splitter = dialog.findChild<QSplitter*>()) {
        splitter->setHandleWidth(10);
        splitter->setSizes({165, 725});
    }
}

} // namespace

// Open File / Open Archive picker - share navigation and search with different file filters.
QString chooseInputFile(QWidget* station, const QString& folder, InputKind kind)
{
    const bool archive = kind == InputKind::Archive;
    const QColor accent(darkTheme(*station) ? "#6bebc4" : light::emerald);
    StationFileIcons icons(accent);
    QFileDialog dialog;
    dialog.setOption(QFileDialog::DontUseNativeDialog);
    dialog.setIconProvider(&icons);
    dialog.setObjectName("stationPicker");
    dialog.setWindowTitle(archive ? tr("ENTRELIS — Open archive") : tr("ENTRELIS — Open file"));
    dialog.setPalette(station->palette());
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setLabelText(QFileDialog::LookIn, tr("&Folder"));
    dialog.setLabelText(QFileDialog::FileName, tr("File &name"));
    dialog.setLabelText(QFileDialog::FileType, tr("File &type"));
    dialog.setNameFilter(archive ? tr("Huffman archives (*.huf);;All files (*)")
                                 : tr("All files (*);;Text (*.txt);;Binary (*.bin);;Huffman archives (*.huf)"));
    if (!folder.isEmpty()) { dialog.setDirectory(folder); }

    auto places = dialog.sidebarUrls();
    for (const auto location : {QStandardPaths::DesktopLocation, QStandardPaths::DownloadLocation,
                                QStandardPaths::DocumentsLocation}) {
        const auto path = QStandardPaths::writableLocation(location);
        const auto url = QUrl::fromLocalFile(path);
        if (!path.isEmpty() && QDir(path).exists() && !places.contains(url)) { places.append(url); }
    }
    dialog.setSidebarUrls(places);
    addHeader(dialog, archive, accent);
    styleControls(dialog, accent);
    // Inherit the station stylesheet only after Qt has created the browser and its controls.
    dialog.setParent(station, dialog.windowFlags());
    dialog.layout()->setContentsMargins(20, 16, 20, 18);
    dialog.layout()->setSpacing(10);
    dialog.resize(QSize(940, 610).boundedTo(station->screen()->availableGeometry().size() - QSize(40, 76)));
    return dialog.exec() == QDialog::Accepted ? dialog.selectedFiles().value(0) : QString{};
}

} // namespace entrelis::ui
