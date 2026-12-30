#include "DecoderPage.hpp"

#include "StudioPage.hpp"
#include "application/services/StationFiles.hpp"
#include "ui/themes/StudioStyle.hpp"
#include "ui/widgets/PanelSplitter.hpp"
#include "ui/widgets/StudioArtwork.hpp"

#include <QButtonGroup>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace entrelis::ui {
namespace {

QLabel* note(const QString& value, const char* role = "muted")
{
    auto* label = new QLabel(value);
    label->setTextFormat(Qt::PlainText);
    label->setProperty("role", role);
    return label;
}

QPushButton* action(const QString& text, const char* id, Glyph icon, bool primary = false)
{
    auto* item = new QPushButton(text);
    item->setObjectName(id);
    item->setIconSize(QSize(20, 20));
    decorate(item, icon);
    if (primary) { item->setProperty("role", "primary"); }
    return item;
}

FileTile* archiveIcon(int size)
{
    auto* tile = new FileTile;
    tile->setText("HUF");
    tile->setFixedSize(size, size * 5 / 4);
    return tile;
}

QWidget* surface(const char* role = "card")
{
    auto* box = new QWidget;
    box->setProperty("role", role);
    box->setAttribute(Qt::WA_StyledBackground);
    return box;
}

void fitPath(QLabel* label)
{
    label->setText(label->fontMetrics().elidedText(label->toolTip(), Qt::ElideMiddle, label->contentsRect().width()));
}

} // namespace

DecoderPage::DecoderPage(QWidget* parent) : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 0, 14, 12);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    outer->addWidget(scroll);
    auto* content = new QWidget;
    content->setObjectName("decoderBody");
    scroll->setWidget(content);
    auto* stack = new QVBoxLayout(content);
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(10);

    message_ = note({}, "accent");
    message_->setObjectName("decodeMessage");
    message_->setWordWrap(true);
    message_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    stack->addWidget(message_);
    dropArea_ = surface("archiveDrop");
    stack->addWidget(dropArea_, 1);
    auto* drop = new QVBoxLayout(dropArea_);
    drop->setContentsMargins(20, 24, 20, 24);
    drop->setSpacing(14);
    drop->addStretch();
    drop->addWidget(archiveIcon(78), 0, Qt::AlignHCenter);
    drop->addWidget(note(tr("Drop a .huf file here"), "studioTitle"), 0, Qt::AlignHCenter);
    drop->addWidget(note(tr("ENTRELIS reads the code table from the archive and checks the restored bytes.")), 0, Qt::AlignHCenter);
    choose_ = action(tr("Choose archive"), "chooseArchive", Glyph::Open, true);
    choose_->setMinimumSize(185, 44);
    drop->addWidget(choose_, 0, Qt::AlignHCenter);
    drop->addStretch();
    drop->addWidget(note(tr("ENTRELIS .huf  •  Up to 256 MiB restored  •  Save the original file or a .bin copy"), "small"), 0, Qt::AlignHCenter);
    connect(choose_, &QPushButton::clicked, this, &DecoderPage::chooseArchive);

    details_ = new QWidget;
    stack->addWidget(details_, 1);
    auto* layout = new QVBoxLayout(details_);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    auto* rows = new PanelSplitter(Qt::Vertical, "decoderPanels", {1, 1});
    layout->addWidget(rows, 1);
    auto* summary = surface();
    auto* summaryLayout = new QVBoxLayout(summary);
    summaryLayout->setContentsMargins(18, 14, 18, 16);
    summaryLayout->setSpacing(14);
    auto* archive = new QHBoxLayout;
    archive->setSpacing(14);
    archive->addWidget(archiveIcon(50));
    auto* names = new QVBoxLayout;
    name_ = note({}, "pageHeading");
    name_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    location_ = note({}, "small");
    location_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    name_->installEventFilter(this);
    location_->installEventFilter(this);
    names->addWidget(name_);
    names->addWidget(location_);
    archive->addLayout(names, 1);
    replace_ = action(tr("Open another archive"), "replaceArchive", Glyph::Open);
    connect(replace_, &QPushButton::clicked, this, &DecoderPage::chooseArchive);
    archive->addWidget(replace_);
    summaryLayout->addLayout(archive);
    auto* row = new QHBoxLayout;
    row->setSpacing(12);
    const std::array fields{tr("Archive size"), tr("Payload"), tr("Restored size"), tr("CRC32")};
    for (int i = 0; i < 4; ++i) {
        auto* tile = surface("machine");
        auto* values = new QVBoxLayout(tile);
        values->setContentsMargins(12, 8, 12, 8);
        values->setSpacing(2);
        values->addWidget(note(fields[i], "small"));
        metrics_[i] = note({}, "fileName");
        metrics_[i]->setAccessibleName(fields[i]);
        values->addWidget(metrics_[i]);
        row->addWidget(tile, 1);
    }
    summaryLayout->addLayout(row);
    rows->addWidget(summary);

    auto* panel = surface();
    auto* body = new QVBoxLayout(panel);
    body->setContentsMargins(1, 1, 1, 1);
    body->setSpacing(0);
    auto* banner = surface("panelHeading");
    auto* modes = new QHBoxLayout(banner);
    modes->setContentsMargins(14, 7, 12, 7);
    modes->addWidget(note(tr("Restored preview"), "sectionHeading"));
    previewNote_ = note({}, "small");
    modes->addSpacing(8);
    modes->addWidget(previewNote_);
    modes->addStretch();
    auto* group = new QButtonGroup(this);
    textMode_ = new QPushButton(tr("Text"));
    hexMode_ = new QPushButton(tr("Hex"));
    hexMode_->setObjectName("restoreHex");
    bitsMode_ = new QPushButton(tr("Bits"));
    bitsMode_->setObjectName("restoreBits");
    for (auto* mode : {textMode_, hexMode_, bitsMode_}) {
        mode->setProperty("role", "mini");
        mode->setCheckable(true);
        group->addButton(mode);
        modes->addWidget(mode);
        connect(mode, &QPushButton::clicked, this, &DecoderPage::refreshPreview);
    }
    body->addWidget(banner);
    preview_ = new QPlainTextEdit;
    preview_->setObjectName("restoredFilePreview");
    preview_->setAccessibleName(tr("Preview of the restored file"));
    preview_->setReadOnly(true);
    preview_->setAcceptDrops(false);
    preview_->setMinimumHeight(86);
    preview_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    body->addWidget(preview_, 1);
    rows->addWidget(panel);
    rows->setStretchFactor(1, 1);

    auto* footer = new QHBoxLayout;
    result_ = note({}, "small");
    result_->setObjectName("restoredFileLocation");
    result_->setWordWrap(true);
    result_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    result_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    footer->addWidget(result_, 1);
    auto* codes = action(tr("Codebook"), "inspectArchiveCodes", Glyph::Table);
    codes->setToolTip(tr("Inspect the canonical codes stored in this archive"));
    connect(codes, &QPushButton::clicked, this, &DecoderPage::inspectCodes);
    footer->addWidget(codes);
    auto* inspect = action(tr("View tree"), "inspectDecompressed", Glyph::Tree);
    connect(inspect, &QPushButton::clicked, this, &DecoderPage::inspectTree);
    footer->addWidget(inspect);
    saveBits_ = action(tr("Save bits"), "saveDecodedBits", Glyph::Bits);
    saveBits_->setToolTip(tr("Write each decoded byte as eight visible digits, e.g. A = 01000001."));
    connect(saveBits_, &QPushButton::clicked, this, &DecoderPage::saveBits);
    footer->addWidget(saveBits_);
    binary_ = action(tr("Save .bin"), "saveDecodedBinary", Glyph::Bits);
    binary_->setToolTip(tr("Save all decoded bytes as a binary file, including bytes beyond the preview."));
    connect(binary_, &QPushButton::clicked, this, &DecoderPage::saveBinary);
    footer->addWidget(binary_);
    save_ = action(tr("Save restored file"), "saveRestored", Glyph::Decode, true);
    connect(save_, &QPushButton::clicked, this, &DecoderPage::saveFile);
    footer->addWidget(save_);
    layout->addLayout(footer);
    clear();
}

bool DecoderPage::eventFilter(QObject* object, QEvent* event)
{
    if ((object == name_ || object == location_) &&
        (event->type() == QEvent::Resize || event->type() == QEvent::FontChange)) {
        fitPath(static_cast<QLabel*>(object));
    }
    return QWidget::eventFilter(object, event);
}

void DecoderPage::setAvailable(bool idle)
{
    choose_->setEnabled(idle);
    replace_->setEnabled(idle);
    save_->setEnabled(idle && loaded_);
    binary_->setEnabled(idle && loaded_);
    saveBits_->setEnabled(idle && loaded_);
}

void DecoderPage::clear()
{
    loaded_ = false;
    bytes_.clear();
    previewText_.clear();
    preview_->clear();
    details_->hide();
    dropArea_->show();
    showMessage({});
    setAvailable(true);
}

// Decompression result - show archive metadata and the restored preview.
void DecoderPage::showArchive(const QString& path, const format::CompressionReport& report,
    const QByteArray& preview, bool verified)
{
    const QFileInfo info(path);
    loaded_ = true;
    name_->setToolTip(info.fileName());
    location_->setToolTip(QDir::toNativeSeparators(info.absolutePath()));
    fitPath(name_);
    fitPath(location_);
    metrics_[0]->setText(tr("%1 bytes").arg(report.archiveSize()));
    metrics_[1]->setText(tr("%1 bits").arg(report.payloadBits));
    metrics_[2]->setText(tr("%1 bytes").arg(report.originalSize));
    metrics_[3]->setText(QStringLiteral("%1").arg(report.crc32, 8, 16, QLatin1Char('0')).toUpper());
    bytes_ = preview;
    const auto decoded = application::utf8Preview(bytes_, report.originalSize > quint64(bytes_.size()));
    const bool text = decoded.has_value();
    previewText_ = decoded.value_or(QString{});
    textMode_->setEnabled(verified && text);
    hexMode_->setEnabled(verified);
    bitsMode_->setEnabled(verified);
    (text ? textMode_ : hexMode_)->setChecked(true);
    previewNote_->setText(verified ? tr("%1 of %2 bytes").arg(bytes_.size()).arg(report.originalSize) : QString{});
    preview_->setPlaceholderText(verified ? tr("The original file is empty.")
        : tr("Save the restored file to verify this newly encoded archive and preview the result."));
    refreshPreview();
    const auto original = QString::fromStdString(report.originalName);
    result_->setText(original.isEmpty() ? tr("Choose a filename when saving.") : tr("Original name: %1").arg(original));
    result_->setToolTip({});
    save_->setText(tr("Save restored file"));
    showMessage(verified ? tr("✓  Decompressed and verified  ·  CRC32 matches") : tr("Archive ready to decompress"));
    dropArea_->hide();
    details_->show();
}

// Text / Hex / Bits - change how the same restored preview bytes are displayed.
void DecoderPage::refreshPreview()
{
    const bool hex = hexMode_->isChecked();
    preview_->setLineWrapMode(hex ? QPlainTextEdit::NoWrap : QPlainTextEdit::WidgetWidth);
    if (bitsMode_->isChecked()) {
        preview_->setPlainText(QString::fromLatin1(application::visibleBits(bytes_)));
    } else {
        preview_->setPlainText(hex ? hexDump(bytes_) : previewText_);
    }
}

void DecoderPage::showSaved(const QString& destination)
{
    result_->setText(tr("Saved to %1").arg(QDir::toNativeSeparators(destination)));
    result_->setToolTip(result_->text());
    save_->setText(tr("Save another copy"));
}

void DecoderPage::showMessage(const QString& message, bool failure)
{
    message_->setText(message);
    setErrorState(message_, failure);
    message_->setVisible(!message.isEmpty());
}

} // namespace entrelis::ui
