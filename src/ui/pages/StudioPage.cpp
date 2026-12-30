#include "StudioPage.hpp"

#include "application/services/Inspection.hpp"
#include "ui/themes/StudioStyle.hpp"
#include "ui/widgets/CompressionViews.hpp"
#include "ui/widgets/PanelSplitter.hpp"
#include "ui/widgets/StudioArtwork.hpp"

#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QVBoxLayout>

namespace entrelis::ui {
namespace {

QLabel* label(const QString& value, const char* role = "muted")
{
    auto* item = new QLabel(value);
    item->setTextFormat(Qt::PlainText);
    item->setProperty("role", role);
    return item;
}

QVBoxLayout* panel(const QString& title, Glyph glyph, QWidget* extra = nullptr)
{
    auto* box = new QWidget;
    box->setProperty("role", "card");
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    auto* header = new QWidget;
    header->setProperty("role", "panelHeading");
    header->setObjectName("studioHeading");
    header->setFixedHeight(39);
    auto* heading = new QHBoxLayout(header);
    heading->setContentsMargins(12, 4, 12, 4);
    heading->setSpacing(7);
    auto* icon = new QLabel;
    icon->setFixedSize(19, 19);
    decorate(icon, glyph);
    heading->addWidget(icon);
    heading->addWidget(label(title, "sectionHeading"));
    heading->addStretch();
    if (extra) { heading->addWidget(extra); }
    layout->addWidget(header);
    auto* body = new QVBoxLayout;
    body->setContentsMargins(12, 7, 12, 8);
    body->setSpacing(3);
    layout->addLayout(body, 1);
    return body;
}

class LinePreview : public QPlainTextEdit
{
public:
    LinePreview()
    {
        setReadOnly(true);
        document()->setDocumentMargin(0);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        verticalScrollBar()->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        // A single visible wrapped line can give Qt a zero page step, blocking wheel input.
        if (event->type() == QEvent::Wheel && watched == verticalScrollBar() &&
            verticalScrollBar()->pageStep() == 0) {
            verticalScrollBar()->setPageStep(1);
        }
        return QPlainTextEdit::eventFilter(watched, event);
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QPlainTextEdit::resizeEvent(event);
        // Keep only whole rows in view as the workspace changes height.
        const auto height = viewport()->height() + viewportMargins().top() + viewportMargins().bottom();
        const int line = std::max(1, fontMetrics().lineSpacing());
        const int spare = height < line ? 0 : height % line;
        const QMargins inset(0, spare / 2, 0, spare - spare / 2);
        if (inset != viewportMargins()) { setViewportMargins(inset); }
    }
};

QPlainTextEdit* preview(QVBoxLayout& box, const char* name, const QString& hint)
{
    auto* edit = new LinePreview;
    edit->setObjectName(name);
    edit->setPlaceholderText(hint);
    edit->setMinimumHeight(38);
    box.addWidget(edit, 1);
    return edit;
}

QString bytesText(quint64 size)
{
    if (size < 1024) { return QStringLiteral("%1 B").arg(size); }
    if (size < 1024 * 1024) { return QStringLiteral("%1 KiB").arg(size / 1024., 0, 'f', 1); }
    return QStringLiteral("%1 MiB").arg(size / 1048576., 0, 'f', 1);
}

} // namespace

// Hex preview - render binary bytes as hexadecimal without changing the file.
QString hexDump(const QByteArray& bytes, int width)
{
    QStringList lines;
    for (qsizetype offset = 0; offset < bytes.size(); offset += width) {
        const auto row = bytes.mid(offset, width);
        QString ascii;
        for (const auto c : row) { ascii += c >= 32 && c <= 126 ? QChar::fromLatin1(c) : QChar('.'); }
        lines << QStringLiteral("%1    %2    %3").arg(offset, 8, 16, QLatin1Char('0')).toUpper()
            .arg(QString::fromLatin1(row.toHex(' ').toUpper()).leftJustified(width * 3 - 1), ascii);
    }
    return lines.join('\n');
}

class ArchivePreview final : public LinePreview
{
public:
    explicit ArchivePreview(QLabel* header) : header_(header)
    {
        setObjectName("studioHex");
        setLineWrapMode(QPlainTextEdit::NoWrap);
        setMinimumHeight(31);
        setPlaceholderText(tr("Encode or open an archive to see its bytes."));
        setAccessibleName(tr("Archive bytes in hexadecimal and ASCII"));
    }

    void display(const QByteArray& bytes)
    {
        if (bytes == bytes_) { return; }
        bytes_ = bytes;
        refresh();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        LinePreview::resizeEvent(event);
        refresh();
    }

private:
    void refresh()
    {
        const auto available = (viewport()->width() - 10) / std::max(1, fontMetrics().horizontalAdvance('0'));
        const int columns = available >= 79 ? 16 : available >= 63 ? 12 : available >= 47 ? 8 : 4;
        header_->setText(tr("Offset      %1    ASCII").arg(tr("Hex bytes  ·  %1 per row").arg(columns)
            .left(columns * 3 - 1).leftJustified(columns * 3 - 1)));
        const auto dump = hexDump(bytes_, columns);
        if (toPlainText() != dump) { setPlainText(dump); }
    }

    QLabel* header_;
    QByteArray bytes_;
};

StudioPage::StudioPage(QWidget* parent) : QWidget(parent)
{
    auto* wrapper = new QVBoxLayout(this);
    wrapper->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    wrapper->addWidget(scroll);
    auto* content = new QWidget;
    content->setObjectName("studioBody");
    scroll->setWidget(content);
    auto* layout = new QVBoxLayout(content);
    layout->setObjectName("studioRows");
    layout->setContentsMargins(14, 0, 14, 12);
    layout->setSpacing(10);
    auto* sequence = new QWidget;
    sequence->setProperty("role", "card");
    auto* steps = new QHBoxLayout(sequence);
    steps->setObjectName("studioSteps");
    steps->setContentsMargins(20, 8, 20, 8);
    steps->setSpacing(8);
    const std::array names{tr("Load File"), tr("Build Tree"), tr("Encode"), tr("Transmit"), tr("Decompress")};
    for (std::size_t i = 0; i < stages_.size(); ++i) {
        if (i) {
            auto* arrow = label({});
            arrow->setFixedSize(16, 16);
            decorate(arrow, Glyph::Arrow);
            steps->addWidget(arrow);
            steps->addStretch();
        }
        auto* stage = stages_[i] = label({}, "number");
        stage->setFixedSize(32, 32);
        stage->setAlignment(Qt::AlignCenter);
        steps->addWidget(stage);
        auto* lines = new QVBoxLayout;
        lines->setSpacing(0);
        auto* name = label(names[i], "strong");
        if (i == 1) { treeStep_ = name; }
        lines->addWidget(name);
        lines->addWidget(annotations_[i] = label({}, "small"));
        steps->addLayout(lines);
        if (i != stages_.size() - 1) { steps->addStretch(); }
    }
    layout->addWidget(sequence);

    rows_ = new PanelSplitter(Qt::Vertical, "studioPanels", {570, 195, 235});
    layout->addWidget(rows_, 1);
    auto* data = new PanelSplitter(Qt::Horizontal, "studioData", {2500, 4100, 3400});
    rows_->addWidget(data);
    // Both tables share a header baseline and the same available row height.
    fileColumn_ = new PanelSplitter(Qt::Vertical, "studioSummary", {1, 1});
    reportColumn_ = new PanelSplitter(Qt::Vertical, "studioSummary", {1, 1});
    fileColumn_->alignWith(reportColumn_);
    edit_ = new QPushButton(tr("Edit Text"));
    edit_->setObjectName("editSource");
    edit_->setProperty("role", "mini");
    auto* file = panel(tr("File Info"), Glyph::File, edit_);
    fileColumn_->addWidget(file->parentWidget());
    auto* fileRow = new QHBoxLayout;
    file->addLayout(fileRow);
    fileRow->setSpacing(12);
    type_ = new FileTile;
    type_->setFixedSize(55, 64);
    type_->setAlignment(Qt::AlignCenter);
    fileRow->addWidget(type_);
    auto* description = new QVBoxLayout;
    description->setSpacing(3);
    fileRow->addLayout(description, 1);
    name_ = label({}, "fileName");
    name_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    size_ = label({}, "small");
    description->addWidget(name_);
    description->addWidget(size_);
    checksum_ = label({}, "small");
    checksum_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    description->addWidget(checksum_);
    using View = CompressionAnalysis::View;
    analyses_ = {new CompressionAnalysis(this, View::Frequencies, true),
                 new CompressionAnalysis(this, View::Tree, true),
                 new CompressionAnalysis(this, View::Codes, true)};
    for (auto* table : {analyses_[0], analyses_[2]}) {
        connect(table, &CompressionAnalysis::symbolPicked, analyses_[1], &CompressionAnalysis::traceSymbol);
        table->setToolTip(tr("Select a byte to trace its code through the tree."));
    }
    fileColumn_->addWidget(analyses_[0]);
    data->addWidget(fileColumn_);
    data->addWidget(analyses_[1]);
    data->addWidget(reportColumn_);
    auto* report = panel(tr("Compression Report"), Glyph::Bars);
    reportColumn_->addWidget(report->parentWidget());
    reportColumn_->addWidget(analyses_[2]);
    for (auto* column : {fileColumn_, reportColumn_}) { column->setStretchFactor(1, 1); }
    report->setObjectName("reportBody");
    auto* grid = new QGridLayout;
    grid->setObjectName("metricsGrid");
    grid->setHorizontalSpacing(6);
    grid->setColumnMinimumWidth(2, 14);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(3, 1);
    auto* split = new QWidget;
    split->setProperty("role", "divider");
    split->setFixedWidth(1);
    grid->addWidget(split, 0, 2, 3, 1, Qt::AlignHCenter);
    grid->setVerticalSpacing(4);
    const std::array captions{tr("Entropy"), tr("Average"), tr("Depth"), tr("Original"), tr("Payload"), tr("Saved")};
    for (int i = 0; i < 6; ++i) {
        const int col = i / 3 * 3;
        grid->addWidget(captions_[i] = label(captions[i], "metricLabel"), i % 3, col);
        metrics_[i] = label({}, i == 5 ? "saved" : "strong");
        grid->addWidget(metrics_[i], i % 3, col + 1, Qt::AlignRight);
    }
    report->addLayout(grid);
    auto* streams = new PanelSplitter(Qt::Horizontal, "studioStreams", {460, 540});
    rows_->addWidget(streams);
    bitCount_ = label({}, "small");
    auto* stream = panel(tr("Encoded Bit Stream"), Glyph::Bits, bitCount_);
    stream->setObjectName("streamBody");
    streams->addWidget(stream->parentWidget());
    bits_ = preview(*stream, "studioBits", tr("Encode to see the packed bits."));
    archiveSize_ = label({}, "small");
    auto* dump = panel(tr("Hex View  ·  .huf"), Glyph::File, archiveSize_);
    streams->addWidget(dump->parentWidget());
    dump->setContentsMargins(9, 3, 9, 5);
    dump->setSpacing(0);
    hexHeader_ = label({}, "hexHeader");
    hexHeader_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    dump->addWidget(hexHeader_);
    hex_ = new ArchivePreview(hexHeader_);
    dump->addWidget(hex_, 1);
    auto* configure = new QPushButton(tr("Network Center   →"));
    configure->setProperty("role", "mini");
    connect(configure, &QPushButton::clicked, this, [this] { emit navigate(4); });
    auto* channel = panel(tr("Full-Duplex Communication"), Glyph::Duplex, configure);
    channel->setObjectName("channelBody");
    auto* transfer = new PanelSplitter(Qt::Horizontal, "studioTransfer", {660, 340});
    rows_->addWidget(transfer);
    transfer->addWidget(channel->parentWidget());
    auto* addresses = new QHBoxLayout;
    addresses->setSpacing(12);
    channel->addLayout(addresses, 1);
    const auto machine = [&](bool remote) {
        auto* box = new QWidget;
        box->setProperty("role", "machine");
        box->setProperty("remote", remote);
        auto* machineLayout = new QHBoxLayout(box);
        machineLayout->setContentsMargins(10, 5, 10, 5);
        machineLayout->setSpacing(10);
        auto* icon = label({});
        icon->setFixedSize(42, 42);
        decorate(icon, Glyph::Laptop);
        machineLayout->addWidget(icon);
        auto* lines = new QVBoxLayout;
        lines->setSpacing(1);
        auto* name = label(remote ? tr("Remote station") : tr("Local station"), "strong");
        auto* state = label({}, remote ? "blue" : "accent");
        auto* address = label({}, "small");
        address->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        lines->addWidget(name);
        lines->addWidget(state);
        lines->addWidget(address);
        machineLayout->addLayout(lines, 1);
        addresses->addWidget(box, 27);
        if (remote) {
            incoming_ = state;
            remote_ = address;
        } else {
            listener_ = state;
            local_ = address;
        }
    };
    machine(false);
    auto* tracks = new QGridLayout;
    tracks->setHorizontalSpacing(7);
    tracks->setVerticalSpacing(3);
    for (int i = 0; i < 2; ++i) {
        auto* arrow = label(i ? tr("↓") : tr("↑"), i ? "blue" : "accent");
        arrow->setObjectName("direction");
        tracks->addWidget(arrow, i * 2, 0, 2, 1);
        tracks->addWidget(label(i ? tr("Receiving") : tr("Sending"), "strong"), i * 2, 1);
        auto* bar = progress_[i] = new QProgressBar;
        bar->setFixedHeight(10);
        bar->setTextVisible(false);
        bar->setProperty("direction", i ? "receive" : "send");
        counts_[i] = label({}, "small");
        tracks->addWidget(bar, i * 2 + 1, 1, 1, 2);
        tracks->addWidget(counts_[i], i * 2, 2, Qt::AlignRight);
        progress(i, 0, 0);
    }
    tracks->setColumnStretch(1, 1);
    addresses->addLayout(tracks, 46);
    machine(true);

    auto* stats = panel(tr("Transmission Statistics"), Glyph::Bars);
    statistics_ = stats->parentWidget();
    transfer->addWidget(statistics_);
    auto* readings = new QGridLayout;
    readings->setVerticalSpacing(2);
    const std::array fields{tr("Verified sends"), tr("Verified receipts"), tr("Last send"), tr("Throughput")};
    for (int i = 0; i < 4; ++i) {
        auto* name = label(fields[i], "small");
        readings->addWidget(name, i, 0);
        readings->addWidget(stats_[i] = label({}, "strong"), i, 1, Qt::AlignRight);
    }
    stats_[0]->setObjectName("verifiedSends");
    stats_[1]->setObjectName("verifiedReceipts");
    stats->addLayout(readings);
    clearStatistics();
}

void StudioPage::clearStatistics()
{
    sentCount_ = receivedCount_ = 0;
    stats_[0]->setText("0");
    stats_[1]->setText("0");
    stats_[2]->setText(tr("—"));
    stats_[3]->setText(tr("—"));
}

void StudioPage::verifiedSend(qint64 milliseconds, double kibPerSecond)
{
    stats_[0]->setText(QString::number(++sentCount_));
    stats_[2]->setText(tr("%1 ms").arg(milliseconds));
    stats_[3]->setText(tr("%1 KiB/s").arg(kibPerSecond, 0, 'f', 1));
}

void StudioPage::verifiedReceipt()
{
    stats_[1]->setText(QString::number(++receivedCount_));
}

void StudioPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateLayout();
}

void StudioPage::updateLayout()
{
    const bool wide = width() >= 1050;
    const bool shortWindow = height() < 620;
    // Reclaim padding before taking space away from either symbol table.
    const bool tight = shortWindow && !darkTheme(*this);
    const int stepInset = tight ? 5 : 8;
    findChild<QHBoxLayout*>("studioSteps")->setContentsMargins(20, stepInset, 20, stepInset);
    for (const auto* body : {"streamBody", "channelBody"}) {
        findChild<QVBoxLayout*>(body)->setContentsMargins(12, tight ? 4 : 7, 12, tight ? 4 : 8);
    }
    for (auto* bar : findChildren<QWidget*>("studioHeading")) { bar->setFixedHeight(shortWindow ? 31 : 39); }
    auto* rows = findChild<QVBoxLayout*>("studioRows");
    rows->setContentsMargins(14, 0, 14, tight ? 6 : 12);
    rows->setSpacing(shortWindow ? 7 : 11);
    for (auto* split : {rows_, fileColumn_, reportColumn_}) {
        split->setHandleWidth(shortWindow ? 7 : 11);
    }
    rows_->setDefaults(shortWindow ? QList<int>{590, 190, 220} : QList<int>{570, 195, 235});
    findChild<QGridLayout*>("metricsGrid")->setVerticalSpacing(shortWindow ? 1 : 6);
    findChild<QVBoxLayout*>("reportBody")->setContentsMargins(12, shortWindow ? 2 : 7, 12, shortWindow ? 2 : 8);
    type_->setFixedSize(shortWindow ? QSize(42, 44) : QSize(60, 76));
    statistics_->setVisible(wide && !shortWindow);
    checksum_->setVisible(!shortWindow);
    hexHeader_->setVisible(!shortWindow);
    const std::array full{tr("Entropy"), tr("Avg. length"), tr("Tree depth"), tr("Original"), tr("Payload"), tr("Payload saved")};
    const std::array shortForm{tr("Entropy"), tr("Average"), tr("Depth"), tr("Original"), tr("Payload"), tr("Saved")};
    for (int i = 0; i < 6; ++i) { captions_[i]->setText(wide ? full[i] : shortForm[i]); }
    const int summaryHeight = std::max(fileColumn_->widget(0)->minimumSizeHint().height(),
                                       reportColumn_->widget(0)->minimumSizeHint().height());
    for (auto* column : {fileColumn_, reportColumn_}) {
        column->widget(0)->setMinimumHeight(summaryHeight);
        column->setDefaults({summaryHeight, 1});
    }
    stages_[1]->setAccessibleName(tr("Build Huffman Tree"));
    treeStep_->setText(wide ? tr("Build Huffman Tree") : tr("Build Tree"));
}

// Compression Studio display - render the current file, workflow, tree, tables, and previews.
void StudioPage::display(const QString& file, quint64 size, const format::CompressionSnapshot& report,
    const QString& stream, const QByteArray& archive, bool sample, bool sent, bool decoded)
{
    const QString dash = QStringLiteral("—");
    const bool saved = report && !report->outputPath.empty();
    const bool imported = saved && report->outputPath == std::filesystem::path(file.toStdU16String());
    const auto fileSize = imported ? report->archiveSize() : size;
    const std::array done{!file.isEmpty(), bool(report), saved, sent, decoded};
    const std::array notes{sample ? tr("sample.txt") : file.isEmpty() ? tr("Open a file") : bytesText(fileSize),
        report ? tr("%1 symbols").arg(report->uniqueSymbols()) : tr("Frequencies"),
        saved ? tr("Binary .huf") : tr("Save as .huf"), sent ? tr("Verified") : tr("Optional TCP"),
        decoded ? tr("Recovered") : tr("Restore file")};
    bool next = !decoded;
    for (std::size_t i = 0; i < stages_.size(); ++i) {
        auto* item = stages_[i];
        item->setText(done[i] ? QStringLiteral("✓") : QString::number(i + 1));
        item->setProperty("state", done[i] ? "done" : next ? "next" : "later");
        item->style()->unpolish(item);
        item->style()->polish(item);
        next = next && done[i];
        annotations_[i]->setText(notes[i]);
    }
    const QFileInfo info(file);
    name_->setText(file.isEmpty() ? tr("No file loaded") : info.fileName());
    name_->setToolTip(file);
    type_->setText(file.isEmpty() ? dash : info.suffix().isEmpty() ? tr("BIN") : info.suffix().left(4).toUpper());
    size_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    size_->setText(file.isEmpty() ? tr("Drop a file here") :
        tr("%1   •   %2").arg(bytesText(fileSize), report ? tr("%1 symbols").arg(report->uniqueSymbols()) : tr("Raw bytes")));
    checksum_->setText(report ? tr("CRC32   %1").arg(report->crc32, 8, 16, QLatin1Char('0')).toUpper()
                              : file.isEmpty() ? tr("or choose Open File") : tr("Build tree for details"));
    if (rendered_ != report) {
        rendered_ = report;
        for (auto* view : analyses_) { view->setReport(rendered_); }
    }
    for (auto* metric : metrics_) { metric->setText(dash); }
    if (report) {
        const auto stats = application::inspect(*report);
        if (size) {
            metrics_[0]->setText(tr("%1 b").arg(stats.entropy, 0, 'f', 2));
            metrics_[1]->setText(tr("%1 b").arg(double(*stats.payload.averageCodeLength), 0, 'f', 2));
            metrics_[2]->setText(QString::number(stats.depth));
            metrics_[5]->setText(tr("%1%").arg(double(*stats.payload.percentageReduction), 0, 'f', 1));
        }
        metrics_[3]->setText(bytesText(size));
        metrics_[4]->setText(bytesText(report->payloadSize()));
    }
    size_->setToolTip(size_->text());
    metrics_[5]->setToolTip(tr("Payload savings exclude the header. See Overview for the full archive comparison."));
    bitCount_->setText(report ? tr("%1 bits  ·  %2").arg(report->payloadBits).arg(bytesText(report->payloadSize())) : dash);
    archiveSize_->setText(report ? tr("%1%2 incl. header").arg(saved ? QString{} : tr("Est. "), bytesText(report->archiveSize())) : dash);
    const auto wrapped = stream.simplified();
    if (bits_->toPlainText() != wrapped) { bits_->setPlainText(wrapped); }
    hex_->display(archive);
}

void StudioPage::refreshTheme()
{
    updateLayout();
    for (auto* view : analyses_) { view->refreshTheme(); }
}

void StudioPage::endpoint(const QString& listener, const QString& peer, bool received)
{
    listener_->setText(listener.isEmpty() ? tr("Listener off") : tr("Listening"));
    local_->setText(listener.isEmpty() ? tr("TCP  ·  Standby") : listener);
    local_->setToolTip(listener);
    remote_->setToolTip(peer);
    remote_->setText(peer);
    incoming_->setText(received ? tr("Received  ✓") : tr("Peer address"));
}

void StudioPage::progress(bool incoming, qint64 bytes, qint64 total)
{
    auto* bar = progress_[incoming];
    bar->setRange(0, int(std::max<qint64>(1, total)));
    bar->setValue(int(bytes));
    counts_[incoming]->setText(total > 0 ? tr("%1   ·   %2%").arg(bytesText(bytes)).arg(bytes * 100 / total) : tr("0 B"));
}

} // namespace entrelis::ui
