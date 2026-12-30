#include "MainWindow.hpp"

#include "application/services/Inspection.hpp"
#include "application/services/StationFiles.hpp"
#include "networking/security/SessionCipher.hpp"
#include "networking/transfer/ArchiveLink.hpp"
#include "pages/DecoderPage.hpp"
#include "pages/LabPage.hpp"
#include "pages/SettingsPage.hpp"
#include "pages/StudioPage.hpp"
#include "persistence/settings/Preferences.hpp"
#include "themes/StudioStyle.hpp"
#include "widgets/CompressionViews.hpp"
#include "widgets/OpenFileDialog.hpp"
#include "widgets/PanelSplitter.hpp"
#include "widgets/StationHelp.hpp"
#include "widgets/StudioArtwork.hpp"

#include <array>
#include <functional>
#include <optional>
#include <utility>
#include <variant>

#include <QActionGroup>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QResizeEvent>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QDialog>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace entrelis::ui {
namespace {

using application::VerifiedArchive;
using networking::ArchiveLink;
using networking::SessionCipher;
constexpr int decoderIndex = 8;

struct SaveTarget
{
    QString path;
    format::Replacement replacement;
};

QLabel* label(const QString& text, const char* role = "muted")
{
    auto* result = new QLabel(text);
    result->setProperty("role", role);
    result->setTextFormat(Qt::PlainText);
    return result;
}

QVBoxLayout* card(const QString& title)
{
    auto* panel = new QWidget;
    panel->setProperty("role", "card");
    panel->setAttribute(Qt::WA_StyledBackground);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);
    if (!title.isEmpty()) { layout->addWidget(label(title, "sectionHeading")); }
    return layout;
}

QVBoxLayout* card(PanelSplitter& parent, const QString& title)
{
    auto* layout = card(title);
    parent.addWidget(layout->parentWidget());
    return layout;
}

QPushButton* button(QBoxLayout& layout, const QString& text, const char* name)
{
    auto* result = new QPushButton(text);
    result->setObjectName(name);
    layout.addWidget(result);
    return result;
}

QPlainTextEdit* preview(const char* name, const QString& hint)
{
    auto* edit = new QPlainTextEdit;
    edit->setObjectName(name);
    edit->setReadOnly(true);
    edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    edit->setPlaceholderText(hint);
    edit->setMinimumHeight(55);
    return edit;
}

QPlainTextEdit* preview(QBoxLayout& layout, const char* name, const QString& hint)
{
    auto* edit = preview(name, hint);
    layout.addWidget(edit, 1);
    return edit;
}

// Bit Inspector - show the packed payload as digits, excluding padding.
QString bits(const QByteArray& data, quint64 bitCount)
{
    QString result;
    for (qsizetype i = 0; i < data.size() && quint64(i) * 8 < bitCount; ++i) {
        const auto width = std::min<quint64>(8, bitCount - quint64(i) * 8);
        if (i != 0) { result += i % 8 == 0 ? '\n' : ' '; }
        result += QStringLiteral("%1").arg(static_cast<unsigned char>(data[i]), 8, 2, QLatin1Char('0')).left(width);
    }
    return result;
}

QString textPreview(const QByteArray& bytes, bool clipped = false)
{
    if (auto text = application::utf8Preview(bytes, clipped)) { return *text; }
    return QString::fromLatin1(bytes.toHex(' '));
}

// The outer scroll area should grow only for the controls' minimum height.
// The conversation and received previews already scroll independently.
class NetworkPanelsItem final : public QWidgetItem
{
public:
    using QWidgetItem::QWidgetItem;
    QSize sizeHint() const override
    {
        return {QWidgetItem::sizeHint().width(), minimumSize().height()};
    }
};

class SignalPreview final : public QWidget
{
public:
    SignalPreview() { setMinimumHeight(32); }
    QSize sizeHint() const override { return {100, 72}; }
    void setPayload(const QByteArray& payload, quint64 bitCount)
    {
        data_ = payload.left(8);
        count_ = std::min<quint64>(bitCount, quint64(data_.size()) * 8);
        update();
    }

protected:
    // NRZ trace - draw the payload bits as a waveform, separate from TCP.
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const qreal high = height() * 0.18;
        const qreal low = height() - high;
        painter.setPen(QPen(QColor(darkTheme(*this) ? "#324b5a" : "#CCDFD3"), 1, Qt::DashLine));
        for (const auto y : {high, low}) { painter.drawLine(QPointF(0, y), QPointF(width(), y)); }
        if (!count_) { return; }
        const qreal spacing = width() / qreal(count_);
        QPainterPath trace;
        for (quint64 i = 0; i < count_; ++i) {
            const auto byte = static_cast<unsigned char>(data_[qsizetype(i / 8)]);
            const auto y = byte & (0x80u >> (i % 8)) ? high : low;
            if (i) { trace.lineTo(i * spacing, y); }
            else { trace.moveTo(0, y); }
            trace.lineTo((i + 1) * spacing, y);
        }
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(darkTheme(*this) ? "#77ab52" : light::emerald), 2));
        painter.drawPath(trace);
    }

private:
    QByteArray data_;
    quint64 count_{};
};

// Run file work off the UI thread and handle its result in the owning widget's thread.
template<class Work, class Resolve>
void runJob(QObject* owner, Work work, Resolve resolve)
{
    using Output = std::invoke_result_t<Work>;
    using Result = std::variant<Output, QString>;
    auto* watcher = new QFutureWatcher<Result>(owner);
    QObject::connect(watcher, &QFutureWatcher<Result>::finished, owner, [watcher, resolve = std::move(resolve)] {
        const auto result = watcher->result();
        watcher->deleteLater();
        resolve(result);
    });
    watcher->setFuture(QtConcurrent::run([work = std::move(work)]() -> Result {
        try { return Result(std::in_place_index<0>, work()); }
        catch (const std::exception& error) {
            return Result(std::in_place_index<1>, QCoreApplication::translate("StationError", error.what()));
        }
    }));
}

class Station final : public QWidget
{
    Q_DECLARE_TR_FUNCTIONS(Station)

public:
    explicit Station(MainWindow& window);

private:
    void buildWorkspace(QWidget* page);
    void buildOverview(QWidget* page);
    void updateIdentity();
    void resizeEvent(QResizeEvent* event) override;
    void buildTransfer(QWidget* page);
    void applyTheme();
    void resetLayout();
    void updateEndpoints();
    void openPath(const QString& path, bool archive);
    void loadSource(const QString& path);
    void editSource();
    void showEditor(const QByteArray& data);
    QString activeSource() const { return edited_ ? edited_->path : sourcePath_; }
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void update();
    void updateStatusVisibility();
    void log(const QString& message, bool network = false);
    void showLog();
    void status(const QString& text);
    void openSource();
    void verifyPath(const QString& path, bool saveAfter = false);
    void inspectArchive(const VerifiedArchive& result);
    void saveIncoming();
    void openArchive(bool saveAfter = false);
    void analyze();
    void encode();
    SaveTarget chooseOutput(const QString& title, const QString& suggested, const QString& filter,
        const QString& suffix = {});
    void decode(bool received, bool binaryCopy = false);
    void send();
    void sendMessage();
    void transmit(const QString& host, quint16 port, const QByteArray& archive);
    void addMessage(const QString& sender, const QString& text, const format::CompressionReport& report);
    void updateMessageControls();
    void updateSecurity();
    void receive(quint64 ticket, const QByteArray& archive);
    void exportTable();
    void reset();
    void loadSample();
    template<class Work, class Done>
    void job(const QString& activity, Work work, Done done, std::function<void(const QString&)> failed = {})
    {
        busy_ = true;
        status(activity);
        update();
        runJob(this, std::move(work), [this, done = std::move(done), failed = std::move(failed)](const auto& result) {
            busy_ = false;
            if (result.index() == 1) {
                const auto& error = std::get<1>(result);
                status(tr("Failed: %1").arg(error));
                if (failed) { failed(error); }
            }
            else { done(std::get<0>(result)); }
            update();
        });
    }

    ArchiveLink* link_ = new ArchiveLink(this);
    std::shared_ptr<QTemporaryDir> sampleStorage_;
    std::optional<application::SampleSource> edited_;
    QString sourcePath_;
    QString archivePath_;
    format::CompressionSnapshot report_;
    std::optional<VerifiedArchive> opened_;
    std::optional<VerifiedArchive> received_;
    struct OutgoingMessage
    {
        QString text;
        format::CompressionSnapshot report;
    };
    std::optional<OutgoingMessage> outgoingMessage_;
    bool busy_{};
    bool sending_{};
    bool receiving_{};
    bool decoded_{};
    bool sent_{};
    int filter_{};
    QList<std::pair<bool, QString>> entries_;

    QStackedWidget* pages_{};
    QButtonGroup* nav_{};
    std::array<QPushButton*, 7> tools_{};
    std::array<QAction*, 7> actions_{};
    QAction* sampleAction_{};
    bool compact_{};
    bool demo_{preferences::sampleOnStartup()};
    QLabel* tagline_{};
    QLabel* subtitle_{};
    QLabel* overview_{};
    QLabel* change_{};
    std::array<QProgressBar*, 3> sizes_{};
    std::array<QLabel*, 3> amounts_{};
    PanelSplitter* body_{};
    bool dark_{true};
    StudioPage* studio_{};
    DecoderPage* decoder_{};
    SettingsPage* settings_{};
    QPushButton* theme_{};
    QPlainTextEdit* hex_{};
    std::array<CompressionAnalysis*, 2> analyses_{};
    LabPage* lab_{};
    format::CompressionSnapshot rendered_;
    QLabel* stationBadge_{};
    QLabel* sourceLabel_{};
    QLabel* archiveLabel_{};
    QLabel* payloadLabel_{};
    QLabel* reportLabel_{};
    QLabel* status_{};
    QLabel* footer_{};
    QPlainTextEdit* sourcePreview_{};
    QPlainTextEdit* payload_{};
    QPlainTextEdit* log_{};
    QCheckBox* verbose_{};
    QPushButton* export_{};
    QLineEdit* peer_{};
    QLineEdit* bind_{};
    QSpinBox* peerPort_{};
    QSpinBox* listenPort_{};
    QPushButton* listen_{};
    QPushButton* testPeer_{};
    QPushButton* localAddress_{};
    QPushButton* destination_{};
    QCheckBox* legacyPeer_{};
    QPushButton* decodeReceived_{};
    QPushButton* binaryReceived_{};
    QPushButton* saveIncoming_{};
    QPushButton* inspectIncoming_{};
    QElapsedTimer transferTime_;
    QLabel* transferStats_{};
    quint64 sentBytes_{};
    QLabel* port_{};
    QLabel* transferOutcome_{};
    QLabel* transferArchive_{};
    QLineEdit* password_{};
    QLabel* security_{};
    QTextEdit* conversation_{};
    QLineEdit* messageInput_{};
    QPushButton* sendMessage_{};
    SignalPreview* signal_{};
    QLabel* receivedMeta_{};
    QPlainTextEdit* receivedBits_{};
    QPlainTextEdit* recovered_{};
    QProgressBar* tx_{};
    QProgressBar* rx_{};
};

// Desktop station - assemble the pages, menus, toolbar, and their signal connections.
Station::Station(MainWindow& window) : QWidget(&window)
{
    setObjectName("codecStation");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    setAcceptDrops(true);
    auto* header = new StationBanner;
    header->setObjectName("stationHeader");
    auto* masthead = new QHBoxLayout(header);
    masthead->setContentsMargins(20, 7, 16, 7);
    auto* mark = label({});
    mark->setFixedSize(42, 42);
    decorate(mark, Glyph::Leaf);
    masthead->addWidget(mark);
    masthead->addWidget(label(tr("ENTRELIS"), "brandTitle"));
    masthead->addSpacing(12);
    auto* divider = new QWidget;
    divider->setProperty("role", "divider");
    divider->setFixedSize(1, 24);
    masthead->addWidget(divider);
    masthead->addSpacing(12);
    tagline_ = label(tr("Huffman Codec Station"), "tagline");
    tagline_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    masthead->addWidget(tagline_, 1);
    auto* menu = new QMenu(this);
    menu->setObjectName("stationCommands");
    auto* view = new QMenu(tr("Switch page"), menu);
    view->setObjectName("stationPages");
    for (auto* popup : {menu, view}) {
        popup->setAttribute(Qt::WA_TranslucentBackground);
        popup->setMinimumWidth(popup == menu ? 268 : 220);
    }

    masthead->addSpacing(12);
    auto* indicator = label({}, "statusDot");
    indicator->setFixedSize(10, 10);
    masthead->addWidget(indicator);
    stationBadge_ = label({}, "strong");
    stationBadge_->setObjectName("stationIdentity");
    masthead->addWidget(stationBadge_);
    masthead->addSpacing(6);
    theme_ = button(*masthead, {}, "toggleTheme");
    connect(theme_, &QPushButton::clicked, this, [this] {
        dark_ = !dark_;
        applyTheme();
    });
    auto* menuButton = button(*masthead, {}, "stationMenu");
    menuButton->setAccessibleName(tr("Station menu"));
    menuButton->setToolTip(tr("Station menu • Files, tools, settings and help"));
    decorate(menuButton, Glyph::Menu);
    menuButton->setIconSize(QSize(19, 19));
    // Align the popup's right edge with the button, keeping the menu text left to right.
    menuButton->setLayoutDirection(Qt::RightToLeft);
    menuButton->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, menu, [menu] { menu->setLayoutDirection(Qt::LeftToRight); });
    root->addWidget(header);

    body_ = new PanelSplitter(Qt::Horizontal, "stationBody", {220, 1});
    body_->setHandleWidth(8);
    root->addWidget(body_, 1);
    auto* rail = new StationRail;
    rail->setObjectName("stationRail");
    rail->setMaximumWidth(320);
    auto* railLayout = new QVBoxLayout(rail);
    railLayout->setContentsMargins(10, 21, 10, 20);
    railLayout->setSpacing(6);
    body_->addWidget(rail);

    auto* workArea = new QWidget;
    auto* workspace = new QVBoxLayout(workArea);
    workspace->setContentsMargins(0, 0, 0, 0);
    workspace->setSpacing(0);
    body_->addWidget(workArea);
    body_->setStretchFactor(1, 1);
    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(16, 11, 14, 12);
    controls->setSpacing(8);
    auto* badge = label({}, "mark");
    badge->setFixedSize(46, 46);
    badge->setAlignment(Qt::AlignCenter);
    controls->addWidget(badge);
    auto* headings = new QVBoxLayout;
    headings->setSpacing(0);
    auto* title = label({}, "studioTitle");
    auto* caption = subtitle_ = label({}, "small");
    caption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    headings->addWidget(title);
    headings->addWidget(caption);
    controls->addLayout(headings, 1);
    workspace->addLayout(controls);
    pages_ = new QStackedWidget;
    auto* activity = new PanelSplitter(Qt::Vertical, "activityPanels", {1, 112});
    activity->setHandleWidth(8);
    activity->addWidget(pages_);
    workspace->addWidget(activity, 1);
    nav_ = new QButtonGroup(this);
    const std::array titles{tr("Compression Studio"), tr("Analytics"), tr("Codebook"),
        tr("Huffman Lab"), tr("Network Center"), tr("Bit Inspector"), tr("Overview"), tr("Settings"), tr("Decompression")};
    const std::array subtitles{tr("Lossless encoding and two-way transfer"), tr("Byte frequencies and compression"),
        tr("Canonical codes and bit counts"), tr("Build a tree and trace individual bytes"),
        tr("Two-way messages and archives over TCP"), tr("Source, packed bits and archive bytes"),
        tr("Session summary and file actions"), tr("Personalize this station"), tr("Restore the original bytes from a Huffman archive")};
    const std::array glyphs{Glyph::Layers, Glyph::Bars, Glyph::Table, Glyph::Tree, Glyph::Network, Glyph::Bits,
        Glyph::Home, Glyph::Settings, Glyph::Decode};

    for (int i = 0; i < int(titles.size()); ++i) { pages_->addWidget(new QWidget); }
    QList<QPair<int, QString>> startupPages;
    auto* pageChoices = new QActionGroup(view);
    for (int i : {6, 0, decoderIndex, 3, 2, 5, 4, 1, 7}) {
        if (i != 7) { startupPages.append({i, titles[i]}); }
        auto* item = button(*railLayout, "  " + titles[i], "navigation");
        decorate(item, glyphs[i]);
        item->setIconSize(QSize(22, 22));
        item->setObjectName(QStringLiteral("nav%1").arg(i));
        item->setAccessibleName(titles[i]);
        item->setProperty("role", "stationNav");
        item->setCheckable(true);
        nav_->addButton(item, i);
        if (i != 7) {
            auto* page = view->addAction(titles[i], item, &QPushButton::click);
            pageChoices->addAction(page);
            page->setCheckable(true);
            connect(item, &QPushButton::toggled, page, &QAction::setChecked);
        }
    }
    const auto showTitle = [=, this](int i) {
        nav_->button(i)->setChecked(true);
        title->setText(titles[i]);
        caption->setText(!i && width() >= 1370 ? tr("Huffman encoding, compression, full-duplex transmission and decoding") : subtitles[i]);
        badge->setPixmap(artwork(glyphs[i], Qt::white, 26));
    };
    // Sidebar navigation - switch to the selected workspace.
    connect(nav_, &QButtonGroup::idClicked, pages_, &QStackedWidget::setCurrentIndex);
    connect(pages_, &QStackedWidget::currentChanged, this, showTitle);
    showTitle(0);
    auto* toggleLog = button(*railLayout, tr("  Activity Log"), "toggleLog");
    toggleLog->setProperty("role", "stationNav");
    toggleLog->setCheckable(true);
    toggleLog->setFocusPolicy(Qt::TabFocus);
    toggleLog->setIconSize(QSize(22, 22));
    railLayout->insertWidget(8, toggleLog);
    decorate(toggleLog, Glyph::Log);
    view->addSeparator();
    auto* logAction = view->addAction(tr("Activity Log"), toggleLog, &QPushButton::click);
    logAction->setCheckable(true);
    connect(toggleLog, &QPushButton::toggled, logAction, &QAction::setChecked);

    const std::array names{"openSource", "openArchive", "buildTree", "encodeArchive", "decodeArchive", "sendArchive", "resetStation"};
    const std::array captions{tr("Open File"), tr("Open Archive"), tr("Build Tree"), tr("Encode"), tr("Decompress"), tr("Send File"), tr("Reset")};
    const std::array icons{Glyph::Open, Glyph::Archive, Glyph::Tree, Glyph::Encode, Glyph::Decode, Glyph::Send, Glyph::Reset};
    for (std::size_t i = 0; i < names.size(); ++i) {
        const bool quick = i == 1 || i == 6;
        auto* tool = tools_[i] = button(quick ? static_cast<QBoxLayout&>(*railLayout) : *controls,
            (quick ? "  " : "") + captions[i], names[i]);
        tool->setProperty("role", quick ? "quick" : "tool");
        tool->setIconSize(QSize(20, 20));
        decorate(tool, icons[i]);
        actions_[i] = new QAction(captions[i], menu);
        connect(actions_[i], &QAction::triggered, tool, &QPushButton::click);
        actions_[i]->setObjectName(names[i]);
        decorate(actions_[i], icons[i]);
        window.addAction(actions_[i]);
    }
    actions_[0]->setShortcut(QKeySequence::Open);
    actions_[1]->setShortcut(QKeySequence("Ctrl+Shift+O"));
    actions_[2]->setShortcut(QKeySequence("Ctrl+B"));
    actions_[3]->setShortcut(QKeySequence("Ctrl+E"));
    actions_[4]->setShortcut(QKeySequence("Ctrl+D"));
    auto* sample = button(*railLayout, tr("  Load Sample"), "loadSample");
    sample->setProperty("role", "quick");
    decorate(sample, Glyph::Sample);
    connect(sample, &QPushButton::clicked, this, &Station::loadSample);
    railLayout->addStretch();
    railLayout->addWidget(label(tr("ENTRELIS  v%1").arg(ENTRELIS_VERSION), "railText"), 0, Qt::AlignHCenter);
    auto* ready = label(tr("●   System Ready"), "railText");
    ready->setObjectName("railStatus");
    railLayout->addWidget(ready, 0, Qt::AlignHCenter);
    menu->addActions({actions_[0], actions_[1]});
    sampleAction_ = menu->addAction(tr("Load Sample"), sample, &QPushButton::click);
    decorate(sampleAction_, Glyph::Sample);
    menu->addSeparator();
    menu->addActions({actions_[2], actions_[3], actions_[4], actions_[5]});
    menu->addSeparator();
    decorate(menu->addMenu(view), Glyph::Layers);
    decorate(menu->addAction(titles[7], nav_->button(7), &QAbstractButton::click), Glyph::Settings);
    auto* restoreLayoutAction = menu->addAction(tr("Reset panel sizes"), this, &Station::resetLayout);
    restoreLayoutAction->setObjectName("resetPanelSizes");
    decorate(restoreLayoutAction, Glyph::Fit);
    auto* tour = menu->addAction(tr("Walkthrough"), this, [this] { showWalkthrough(this, nav_); });
    tour->setObjectName("walkthrough");
    decorate(tour, Glyph::Guide);
    auto* about = menu->addAction(tr("About ENTRELIS"), this, [this, tour] { showAbout(this, tour); });
    about->setObjectName("aboutEntrelis");
    decorate(about, Glyph::Info);
    menu->addSeparator();
    menu->addAction(actions_[6]);
    decorate(menu->addAction(tr("Exit"), &window, &QWidget::close), Glyph::Exit);

    auto* studioLayout = new QVBoxLayout(pages_->widget(0));
    studioLayout->setContentsMargins(0, 0, 0, 0);
    studioLayout->addWidget(studio_ = new StudioPage(nullptr));
    connect(studio_->editButton(), &QPushButton::clicked, this, &Station::editSource);
    connect(studio_, &StudioPage::navigate, pages_, &QStackedWidget::setCurrentIndex);
    auto* restoreLayout = new QVBoxLayout(pages_->widget(decoderIndex));
    restoreLayout->setContentsMargins(0, 0, 0, 0);
    decoder_ = new DecoderPage(pages_->widget(decoderIndex));
    restoreLayout->addWidget(decoder_);
    connect(decoder_, &DecoderPage::chooseArchive, this, [this] { openArchive(); });
    connect(decoder_, &DecoderPage::saveFile, this, [this] { decode(false); });
    connect(decoder_, &DecoderPage::saveBinary, this, [this] { decode(false, true); });
    // Decompression Save bits - export the full restored file as readable bit text.
    connect(decoder_, &DecoderPage::saveBits, this, [this] {
        const auto name = QFileInfo(archivePath_).completeBaseName();
        const auto target = chooseOutput(tr("Save decoded bits"), name + "-bits.txt", tr("Bit text (*.txt)"), "txt");
        if (target.path.isEmpty()) { return; }
        job(tr("Saving decoded bytes…"), [snapshot = opened_, path = archivePath_, target] {
            const auto result = snapshot ? *snapshot : application::verifyArchive(path);
            application::exportDecodedBits(result, target.path, target.replacement);
            return result;
        }, [this, target](const VerifiedArchive& result) {
            if (!opened_) {
                decoder_->showArchive(archivePath_, *result.report, result.preview, true);
            }
            status(tr("Saved decoded bits to %1").arg(QDir::toNativeSeparators(target.path)));
        });
    });
    auto* labLayout = new QVBoxLayout(pages_->widget(3));
    labLayout->setContentsMargins(18, 14, 18, 14);
    lab_ = new LabPage;
    labLayout->addWidget(lab_);
    // Playground Save bits / Save .bin - export the edited decode without touching the open file.
    connect(lab_, &LabPage::saveBits, this, [this](QByteArray bytes) {
        const auto target = chooseOutput(tr("Save decoded bits"), "playground-bits.txt", tr("Bit text (*.txt)"), "txt");
        if (target.path.isEmpty()) { return; }
        job(tr("Saving decoded bytes…"), [bytes, target] {
            application::saveBytes(application::visibleBits(bytes), target.path, target.replacement);
            return target.path;
        }, [this](const QString& path) {
            status(tr("Saved decoded bits to %1").arg(QDir::toNativeSeparators(path)));
        });
    });
    connect(lab_, &LabPage::saveBinary, this, [this](QByteArray bytes) {
        const auto target = chooseOutput(tr("Save decoded bytes"), "playground-decoded.bin", tr("Binary files (*.bin)"), "bin");
        if (target.path.isEmpty()) { return; }
        job(tr("Saving decoded bytes…"), [bytes, target] {
            application::saveBytes(bytes, target.path, target.replacement);
            return bytes.size();
        }, [this, target](qsizetype size) {
            status(tr("Saved %1 decoded bytes to %2").arg(size).arg(QDir::toNativeSeparators(target.path)));
        });
    });
    // Decompression Codebook / Tree - show the codes reconstructed from the archive.
    connect(decoder_, &DecoderPage::inspectTree, this, [this] {
        lab_->showExplorer();
        pages_->setCurrentIndex(3);
    });
    connect(decoder_, &DecoderPage::inspectCodes, this, [this] { pages_->setCurrentIndex(2); });
    buildWorkspace(pages_->widget(5));
    buildOverview(pages_->widget(6));
    QList<QAction*> shortcuts;
    for (auto* action : actions_) {
        if (!action->shortcut().isEmpty()) { shortcuts.append(action); }
    }
    auto* settingsLayout = new QVBoxLayout(pages_->widget(7));
    settingsLayout->setContentsMargins(0, 0, 0, 0);
    settings_ = new SettingsPage(startupPages, shortcuts, pages_->widget(7));
    settingsLayout->addWidget(settings_);
    connect(settings_, &SettingsPage::themeRequested, this, [this](bool dark) {
        if (dark != dark_) { theme_->click(); }
    });
    connect(settings_, &SettingsPage::defaultsRestored, this, &Station::resetLayout);
    verbose_->setChecked(preferences::verboseLog());
    connect(settings_, &SettingsPage::verboseChanged, verbose_, &QCheckBox::setChecked);
    connect(verbose_, &QCheckBox::toggled, settings_, &SettingsPage::setVerbose);
    connect(settings_, &SettingsPage::logLimitChanged, this, &Station::showLog);
    connect(settings_, &SettingsPage::stationNameChanged, this, &Station::updateIdentity);
    for (int i = 0; i < int(analyses_.size()); ++i) {
        auto* layout = new QVBoxLayout(pages_->widget(i + 1));
        layout->setContentsMargins(18, 14, 18, 14);
        layout->setSpacing(12);
        using View = CompressionAnalysis::View;
        constexpr std::array views{View::Frequencies, View::Codes};
        analyses_[i] = new CompressionAnalysis(pages_->widget(i + 1), views[i]);
        if (i == 0) {
            auto* columns = new PanelSplitter(Qt::Horizontal, "analyticsColumns", {750, 250});
            layout->addWidget(columns);
            columns->addWidget(analyses_[i]);
            auto* side = new PanelSplitter(Qt::Vertical, "analyticsNotes", {660, 340});
            side->setMinimumWidth(218);
            columns->addWidget(side);
            auto* summary = card(*side, tr("Compression report"));
            reportLabel_ = label({}, "reportText");
            reportLabel_->setWordWrap(true);
            reportLabel_->setAlignment(Qt::AlignTop);
            summary->addWidget(reportLabel_, 1);
            auto* explanation = card(*side, tr("Reading the results"));
            auto* note = label(tr("Frequent bytes get shorter prefix codes. The archive also stores code lengths and CRC32, so the receiver can reconstruct the codes and check the decoded bytes."));
            note->setWordWrap(true);
            explanation->addWidget(note);
        } else {
            layout->addWidget(analyses_[i]);
            connect(analyses_[i], &CompressionAnalysis::inspectSymbol, this, [this](int symbol) {
                pages_->setCurrentIndex(3);
                lab_->showExplorer(symbol);
            });
        }
    }
    buildTransfer(pages_->widget(4));
    const auto savePeer = [this] { preferences::rememberEndpoint(peer_->text(), peerPort_->value()); };
    connect(settings_, &SettingsPage::rememberPeerChanged, this, [savePeer](bool enabled) {
        if (enabled) { savePeer(); }
        else { preferences::forgetEndpoint(); }
    });
    connect(peer_, &QLineEdit::textChanged, this, savePeer);
    connect(peerPort_, &QSpinBox::valueChanged, this, savePeer);

    auto* logPanel = new QWidget;
    logPanel->setObjectName("stationLogPanel");
    auto* logLayout = new QVBoxLayout(logPanel);
    logLayout->setContentsMargins(10, 2, 10, 2);
    logLayout->setSpacing(0);
    auto* logTools = new QHBoxLayout;
    logTools->setSpacing(6);
    logTools->setContentsMargins(10, 2, 10, 2);
    auto* heading = label(tr("PROCESSING LOG"));
    heading->setObjectName("logHeading");
    logTools->addWidget(heading);
    auto* filters = new QButtonGroup(this);
    const std::array filtersText{tr("All"), tr("Codec"), tr("Network")};
    for (int i = 0; i < int(filtersText.size()); ++i) {
        auto* item = button(*logTools, filtersText[i], "logFilter");
        item->setCheckable(true);
        filters->addButton(item, i);
    }
    filters->button(0)->setChecked(true);
    connect(filters, &QButtonGroup::idClicked, this, [this](int i) { filter_ = i; showLog(); });
    logTools->addStretch();
    connect(button(*logTools, tr("Clear"), "logClear"), &QPushButton::clicked, this, [this] { entries_.clear(); showLog(); });
    connect(button(*logTools, tr("Hide log"), "hideLog"), &QPushButton::clicked, toggleLog, &QPushButton::click);
    logLayout->addLayout(logTools);
    log_ = preview(*logLayout, "operationLog", tr("Codec and transfer events appear here."));
    activity->addWidget(logPanel);
    activity->setStretchFactor(0, 1);
    connect(toggleLog, &QPushButton::toggled, logPanel, &QWidget::setVisible);
    logPanel->hide();
    toggleLog->setChecked(preferences::logOnStartup());

    auto* statusBar = new QHBoxLayout;
    statusBar->setContentsMargins(12, 5, 12, 5);
    status_ = label(tr("Ready"), "stationStatus");
    status_->setObjectName("stationStatus");
    status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    footer_ = label({}, "small");
    for (auto* item : {status_, footer_}) {
        auto policy = item->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        item->setSizePolicy(policy);
        statusBar->addWidget(item, item == status_ ? 1 : 0);
    }
    workspace->addLayout(statusBar);
    connect(pages_, &QStackedWidget::currentChanged, this, [this](int index) {
        for (int i : {2, 3, 4}) { tools_[i]->setVisible(index != decoderIndex); }
        updateStatusVisibility();
    });
    // Toolbar and shortcut wiring - start here to trace each main action to its handler.
    connect(tools_[0], &QPushButton::clicked, this, &Station::openSource);
    connect(tools_[1], &QPushButton::clicked, this, [this] { openArchive(); });
    connect(tools_[2], &QPushButton::clicked, this, &Station::analyze);
    connect(tools_[3], &QPushButton::clicked, this, &Station::encode);
    connect(tools_[4], &QPushButton::clicked, this, [this] { decode(false); });
    connect(tools_[5], &QPushButton::clicked, this, &Station::send);
    connect(tools_[6], &QPushButton::clicked, this, &Station::reset);
    connect(peer_, &QLineEdit::textChanged, this, &Station::updateEndpoints);
    connect(peerPort_, &QSpinBox::valueChanged, this, &Station::updateEndpoints);
    if (demo_) {
        report_ = application::sampleReport();
        sourcePreview_->setPlainText(textPreview(application::sampleText()));
        status(tr("Sample preview   •   Open or drop a file to begin."));
    }
    update();
    applyTheme();
    const auto args = QCoreApplication::arguments().mid(1);
    const bool restore = args.value(0) == "--decompress";
    const auto path = args.value(restore ? 1 : 0);
    const bool hasArchive = !path.isEmpty() && (restore || path.endsWith(".huf", Qt::CaseInsensitive));
    pages_->setCurrentIndex(restore || hasArchive ? decoderIndex : args.contains("--settings") ? 7 : settings_->startPage());
    if (hasArchive) {
        QTimer::singleShot(0, this, [this, path] { verifyPath(QFileInfo(path).absoluteFilePath()); });
    }
}

// Light / Dark theme - refresh the current window without restarting the session.
void Station::applyTheme()
{
    theme_->setText(dark_ ? tr("Light") : tr("Dark"));
    decorate(theme_, dark_ ? Glyph::Sun : Glyph::Moon);
    body_->widget(0)->setMinimumWidth(compact_ ? 180 : 202);
    body_->widget(1)->setMinimumWidth(compact_ ? 816 : 990);
    body_->setDefaults({compact_ ? 196 : 220, 1});
    findChild<QPushButton*>(dark_ ? "themeDark" : "themeLight")->setChecked(true);
    const auto changed = darkTheme(*this) != dark_;
    styleStation(*this, dark_, compact_);
    if (changed) {
        studio_->refreshTheme();
        for (auto* view : analyses_) { view->refreshTheme(); }
        lab_->refreshTheme();
    }
}

// Reset panel sizes - reset layout and table widths, not the workspace.
void Station::resetLayout()
{
    for (auto* splitter : findChildren<PanelSplitter*>()) { splitter->resetSizes(); }
    for (auto* analysis : findChildren<CompressionAnalysis*>()) { analysis->resetColumns(); }
}

void Station::updateEndpoints()
{
    const auto address = link_->port() ? tr("%1:%2").arg(bind_->text()).arg(link_->port()) : QString{};
    const auto peer = tr("%1:%2").arg(peer_->text()).arg(peerPort_->value());
    studio_->endpoint(address, fontMetrics().elidedText(peer, Qt::ElideMiddle, 165), received_.has_value());
}

void Station::dragEnterEvent(QDragEnterEvent* event)
{
    const auto urls = event->mimeData()->urls();
    if (!busy_ && !sending_ && urls.size() == 1 && urls.front().isLocalFile()) { event->acceptProposedAction(); }
}

// Drag and drop - route the dropped path through the source/archive workflow.
void Station::dropEvent(QDropEvent* event)
{
    const auto urls = event->mimeData()->urls();
    if (busy_ || sending_ || urls.size() != 1 || !urls.front().isLocalFile()) { return; }
    const auto path = urls.front().toLocalFile();
    if (!QFileInfo(path).isFile()) { status(tr("Drop one regular file.")); return; }
    event->acceptProposedAction();
    const bool text = path.endsWith(".txt", Qt::CaseInsensitive);
    openPath(path, path.endsWith(".huf", Qt::CaseInsensitive) || (!text && pages_->currentIndex() == decoderIndex));
}

// Overview - create the original, payload, and complete archive size comparison.
void Station::buildOverview(QWidget* page)
{
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(16, 0, 16, 12);
    row->setSpacing(14);
    auto* columns = new PanelSplitter(Qt::Horizontal, "overviewColumns", {500, 500});
    row->addWidget(columns);
    auto* left = card(*columns, tr("Current session"));
    auto* right = card(*columns, tr("Station tools"));
    for (int i = 0; i < columns->count(); ++i) { columns->widget(i)->setMinimumWidth(330); }
    overview_ = label({}, "reportText");
    overview_->setWordWrap(true);
    overview_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    left->addSpacing(10);
    left->addWidget(overview_);
    left->addSpacing(10);
    auto* comparison = new QGridLayout;
    comparison->setHorizontalSpacing(12);
    comparison->setVerticalSpacing(14);
    const std::array labels{tr("Original"), tr("Payload"), tr("Full archive")};
    const std::array names{"sourceBar", "payloadBar", "archiveBar"};
    for (int i = 0; i < 3; ++i) {
        auto* bar = sizes_[i] = new QProgressBar;
        bar->setObjectName(names[i]);
        bar->setAccessibleName(labels[i]);
        bar->setRange(0, 1000);
        bar->setTextVisible(false);
        bar->setFixedHeight(12);
        comparison->addWidget(label(labels[i], "strong"), i, 0);
        comparison->addWidget(bar, i, 1);
        comparison->addWidget(amounts_[i] = label({}), i, 2, Qt::AlignRight);
    }
    comparison->setColumnStretch(1, 1);
    left->addLayout(comparison);
    left->addSpacing(8);
    change_ = label({}, "accent");
    change_->setObjectName("archiveChange");
    change_->setWordWrap(true);
    left->addWidget(change_);
    left->addStretch();
    for (const auto& name : {"openArchive", "loadSample", "resetStation"}) {
        left->addWidget(findChild<QPushButton*>(name));
    }
    const auto shortcut = [&](int index, const QString& description) {
        auto* item = button(*right, nav_->button(index)->text().trimmed(), "overviewShortcut");
        decorate(item, Glyph(nav_->button(index)->property("glyph").toInt()));
        connect(item, &QPushButton::clicked, nav_->button(index), &QAbstractButton::click);
        auto* note = label(description);
        note->setWordWrap(true);
        right->addWidget(note);
        right->addSpacing(8);
    };
    right->addSpacing(10);
    shortcut(0, tr("Drop a file, build its tree, then encode a new archive. Select any symbol to trace its code."));
    shortcut(decoderIndex, tr("Open a .huf archive, check its contents and save the restored file."));
    shortcut(5, tr("Compare the source with its packed bits and export a copy of the code table."));
    shortcut(4, tr("Exchange messages and archives with another station. Add a shared password to encrypt them."));
    right->addStretch();
}

void Station::updateIdentity()
{
    const auto name = settings_->stationName();
    const auto label = name.isEmpty() ? tr("Local Station") : name;
    const auto title = tr("ENTRELIS - Huffman Codec Station");
    window()->setWindowTitle(name.isEmpty() ? title : name + "  ·  " + title);
    const auto address = link_->port() ? tr("  ·  Listening on %1").arg(link_->port()) : QString{};
    stationBadge_->setText(stationBadge_->fontMetrics().elidedText(label, Qt::ElideRight, 168) + address);
    stationBadge_->setToolTip(label + address);
}

void Station::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (!studio_) { return; }
    const bool compact = width() < 1280 || height() < 795;
    if (compact != compact_) {
        compact_ = compact;
        applyTheme();
    }
    const bool wide = width() >= 1370;
    tagline_->setText(wide ? tr("An Integrated Huffman Coding Data Compression & Communication Platform")
                           : tr("Huffman Codec Station"));
    if (pages_->currentIndex() == 0) {
        subtitle_->setText(wide ? tr("Huffman encoding, compression, full-duplex transmission and decoding")
                                : tr("Lossless encoding and two-way transfer"));
    }
}

// Bit Inspector - build the source, encoded bitstream, hex, and export panels.
void Station::buildWorkspace(QWidget* page)
{
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 14, 18, 14);
    layout->setSpacing(12);
    auto* rows = new PanelSplitter(Qt::Vertical, "inspectorRows", {600, 400});
    layout->addWidget(rows);
    auto* main = new PanelSplitter(Qt::Horizontal, "inspectorColumns", {500, 500});
    rows->addWidget(main);
    auto* source = card(*main, tr("Source preview"));
    sourceLabel_ = label({});
    sourceLabel_->setWordWrap(true);
    source->addWidget(sourceLabel_);
    sourcePreview_ = preview(*source, "sourcePreview", tr("Open a local file to preview its first 4 KiB."));
    auto* options = new QHBoxLayout;
    source->addLayout(options);
    export_ = button(*options, tr("Export code table (.tbl)"), "exportCodeTable");
    connect(export_, &QPushButton::clicked, this, &Station::exportTable);
    verbose_ = new QCheckBox(tr("Verbose log"));
    verbose_->setObjectName("inspectorVerbose");
    options->addWidget(verbose_);
    options->addStretch();
    auto* binary = card(*main, tr("Encoded payload"));
    binary->parentWidget()->setMinimumWidth(284);
    payload_ = preview(*binary, "compressionPayloadPreview", tr("Encode or open an archive to inspect its payload."));
    payloadLabel_ = label({});
    payloadLabel_->setWordWrap(true);
    binary->addWidget(payloadLabel_);
    binary->addWidget(label(tr("ARCHIVE LOCATION"), "eyebrow"));
    archiveLabel_ = label({});
    archiveLabel_->setWordWrap(true);
    binary->addWidget(archiveLabel_);
    auto* archive = card(*rows, tr("Archive preview   ·   Offset, hexadecimal bytes and ASCII"));
    hex_ = preview(*archive, "archiveHex", tr("Encode or open a .huf archive."));
    hex_->setLineWrapMode(QPlainTextEdit::NoWrap);
}

// Network Center - wire the address, destination, listener, password, and transfer controls.
void Station::buildTransfer(QWidget* page)
{
    auto* wrapper = new QVBoxLayout(page);
    wrapper->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    wrapper->addWidget(scroll);
    auto* content = new QWidget;
    content->setObjectName("studioBody");
    content->setMinimumWidth(780);
    scroll->setWidget(content);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 2, 18, 6);
    layout->setSpacing(8);
    auto* connection = card({});
    connection->setContentsMargins(14, 7, 14, 7);
    connection->setSpacing(4);
    layout->addWidget(connection->parentWidget());
    auto* heading = new QHBoxLayout;
    heading->addWidget(label(tr("Connection"), "sectionHeading"));
    heading->addStretch();
    security_ = label({}, "small");
    security_->setObjectName("securityState");
    heading->addWidget(security_);
    connection->addLayout(heading);
    auto* fields = new QGridLayout;
    fields->setHorizontalSpacing(8);
    fields->setVerticalSpacing(3);
    fields->setColumnMinimumWidth(4, 6); // Separates this station from its peer.
    connection->addLayout(fields);
    const auto field = [fields](int column, const QString& title, QWidget* input, int stretch = 0) {
        fields->addWidget(label(title, "eyebrow"), 0, column);
        fields->addWidget(input, 1, column);
        fields->setColumnStretch(column, stretch);
    };
    const auto port = [](const char* name, const QString& description, int first, int value) {
        auto* box = new QSpinBox;
        box->setObjectName(name);
        box->setAccessibleName(description);
        box->setButtonSymbols(QAbstractSpinBox::NoButtons);
        box->setMinimumWidth(72);
        box->setRange(first, 65535);
        box->setValue(value);
        return box;
    };
    bind_ = new QLineEdit(QStringLiteral("127.0.0.1"));
    bind_->setObjectName("listenAddress");
    bind_->setToolTip(tr("127.0.0.1 is local only. Select a LAN address or use 0.0.0.0 for all IPv4 adapters."));
    bind_->setAccessibleName(tr("Listen address"));
    field(0, tr("LISTEN ADDRESS"), bind_, 2);
    listenPort_ = port("listenPort", tr("Listen port (zero chooses an available port)"), 0, 5000);
    field(1, tr("PORT"), listenPort_);
    listen_ = new QPushButton(tr("Start listening"));
    listen_->setObjectName("listenForArchive");
    field(2, {}, listen_);
    port_ = label({}, "stationBadge");
    port_->setObjectName("boundPort");
    port_->setAlignment(Qt::AlignCenter);
    field(3, tr("BOUND PORT"), port_);
    const bool remember = preferences::rememberPeer();
    peer_ = new QLineEdit(remember ? preferences::peerAddress() : preferences::peerAddress.fallback);
    peer_->setObjectName("peerAddress");
    peer_->setMaxLength(64);
    bind_->setMaxLength(64);
    peer_->setAccessibleName(tr("Peer address"));
    field(5, tr("PEER ADDRESS"), peer_, 2);
    peerPort_ = port("peerPort", tr("Peer port"), 1, remember ? preferences::peerPort() : preferences::peerPort.fallback);
    field(6, tr("PEER PORT"), peerPort_);
    password_ = new QLineEdit;
    password_->setObjectName("sharedPassword");
    password_->setAccessibleName(tr("Shared password"));
    password_->setEchoMode(QLineEdit::Password);
    password_->setPlaceholderText(tr("Optional"));
    password_->setEnabled(SessionCipher::available());
    password_->setToolTip(SessionCipher::available()
        ? tr("Enter the same password on both stations to encrypt transfers. It is never saved.")
        : tr("Encrypted transfers are only available on Windows."));
    field(7, tr("SHARED PASSWORD"), password_, 2);

    auto* tools = new QHBoxLayout;
    connection->addLayout(tools);
    localAddress_ = new QPushButton;
    localAddress_->setObjectName("localAddress");
    auto* addresses = new QMenu(localAddress_);
    localAddress_->setMenu(addresses);
    const auto syncAddress = [this, addresses] {
        const auto ip = bind_->text().trimmed();
        QString name;
        for (auto* action : addresses->actions()) {
            if (!action->isCheckable()) { continue; }
            const bool selected = action->data().toString() == ip;
            action->setChecked(selected);
            if (selected) { name = action->toolTip(); }
        }
        const auto label = name.isEmpty() ? tr("Local addresses") : name;
        const auto detail = ip.isEmpty() ? label : label + QStringLiteral(" · ") + ip;
        auto caption = localAddress_->fontMetrics().elidedText(label, Qt::ElideMiddle, 175);
        if (QHostAddress(ip).protocol() == QAbstractSocket::IPv4Protocol && ip.size() <= 15) {
            caption += QStringLiteral(" · ") + ip;
        }
        localAddress_->setText(caption.replace("&", "&&"));
        localAddress_->setToolTip(detail);
        localAddress_->setAccessibleName(detail);
    };
    const auto refreshAddresses = [this, addresses, syncAddress] {
        addresses->clear();
        const auto add = [this, addresses](QString title, const QString& ip, const QString& name) {
            auto* action = addresses->addAction(title.replace("&", "&&"), this, [this, ip] { bind_->setText(ip); });
            action->setData(ip);
            action->setToolTip(name);
            action->setCheckable(true);
            action->setEnabled(!link_->port());
        };
        if (link_->port()) { addresses->addAction(tr("Stop listening to change the address"))->setEnabled(false); }
        for (const auto& item : ArchiveLink::localAddresses()) {
            add(item.adapter + QStringLiteral("   ·   ") + item.ip, item.ip, item.adapter);
        }
        addresses->addSeparator();
        add(tr("All IPv4 adapters (0.0.0.0)"), "0.0.0.0", tr("All IPv4"));
        add(tr("This computer only (127.0.0.1)"), "127.0.0.1", tr("This PC"));
        syncAddress();
    };
    refreshAddresses();
    connect(bind_, &QLineEdit::textChanged, this, syncAddress);
    connect(addresses, &QMenu::triggered, this, syncAddress);
    connect(addresses, &QMenu::aboutToShow, this, refreshAddresses);
    connect(pages_, &QStackedWidget::currentChanged, this, [refreshAddresses](int index) {
        if (index == 4) { refreshAddresses(); }
    });
    tools->addWidget(localAddress_);
    destination_ = new QPushButton(tr("Destination"));
    destination_->setObjectName("destination");
    auto* destinations = new QMenu(destination_);
    destination_->setMenu(destinations);
    tools->addWidget(destination_);
    auto* hint = label({}, "small");
    hint->setObjectName("networkHint");
    hint->setWordWrap(true);
    tools->addWidget(hint, 1);
    const auto explain = [this, hint] {
        const auto ip = QHostAddress(bind_->text().trimmed());
        const auto host = peer_->text().trimmed();
        const bool loopback = QHostAddress(host).isLoopback() || host.compare("localhost", Qt::CaseInsensitive) == 0;
        if (link_->port() && link_->port() == peerPort_->value() &&
            (host == bind_->text().trimmed() || (loopback && (ip.isLoopback() || ip == QHostAddress::AnyIPv4)))) {
            hint->setText(tr("This window will send and receive the same transfer."));
        } else if (loopback) {
            hint->setText(tr("Same PC: enter the other window’s bound port or choose This window."));
        } else if (ip.isLoopback()) {
            hint->setText(tr("To receive from another PC, listen on your LAN or VPN address."));
        } else {
            hint->setText(tr("Use the other PC’s reachable IP and bound port. Test both directions."));
        }
    };
    destinations->addAction(tr("This window"), this, [this] {
        if (!link_->port()) {
            bind_->setText("127.0.0.1");
            listenPort_->setValue(0);
            listen_->click();
        }
        if (!link_->port()) { return; }
        const QHostAddress ip(bind_->text().trimmed());
        peer_->setText(ip == QHostAddress::AnyIPv4 ? QStringLiteral("127.0.0.1") :
            ip == QHostAddress::AnyIPv6 ? QStringLiteral("::1") : ip.toString());
        peerPort_->setValue(link_->port());
    })->setObjectName("targetSelf");
    destinations->addAction(tr("Another window on this PC"), this, [this] {
        if (!link_->port()) { bind_->setText("127.0.0.1"); }
        peer_->setText("127.0.0.1");
        peerPort_->setFocus();
        peerPort_->selectAll();
    });
    destinations->addSeparator();
    const auto remote = [this, hint](const QString& guidance) {
        peer_->clear();
        peer_->setFocus();
        hint->setText(guidance);
    };
    destinations->addAction(tr("Another PC on the LAN"), this, [this, remote] {
        if (!link_->port()) {
            const auto ips = ArchiveLink::localAddresses();
            if (!ips.isEmpty()) { bind_->setText(ips.front().ip); }
        }
        remote(tr("Check your LAN adapter and enter the other PC’s LAN IP."));
    });
    destinations->addAction(tr("Other network or VPN"), this, [this, remote] {
        remote(tr("Use a routed or VPN IP. Both networks must allow TCP on the chosen port."));
    });
    explain();
    connect(bind_, &QLineEdit::textChanged, this, explain);
    connect(peer_, &QLineEdit::textChanged, this, explain);
    connect(peerPort_, &QSpinBox::valueChanged, this, explain);
    legacyPeer_ = new QCheckBox(tr("Older peer"));
    legacyPeer_->setObjectName("legacyPeer");
    legacyPeer_->setToolTip(tr("Only for older ENTRELIS receivers. Skips the preflight handshake when sending."));
    tools->addWidget(legacyPeer_);
    testPeer_ = new QPushButton(tr("Test peer"));
    testPeer_->setObjectName("testPeer");
    tools->addWidget(testPeer_);
    // Test peer - check the remote ENTRELIS protocol without sending a file.
    connect(testPeer_, &QPushButton::clicked, this, [this] {
        sending_ = true;
        transferOutcome_->setText(tr("Checking the peer's ENTRELIS protocol..."));
        update();
        link_->testPeer(peer_->text(), static_cast<quint16>(peerPort_->value()));
    });
    connect(link_, &ArchiveLink::tested, this, [this](bool ok, const QString& result) {
        sending_ = false;
        transferOutcome_->setText(result);
        setErrorState(status_, !ok);
        status_->setText(result);
        log(result, true);
        update();
    });
    // Shared password - configure new transfers without saving the password in preferences.
    connect(password_, &QLineEdit::textChanged, this, [this](const QString& password) {
        link_->setPassword(password);
        updateSecurity();
    });
    updateSecurity();

    auto* columns = new PanelSplitter(Qt::Horizontal, "networkColumns", {500, 400, 400});
    columns->setParent(content);
    layout->addItem(new NetworkPanelsItem(columns));
    layout->setStretch(1, 1);
    auto* messages = card(*columns, tr("01   Messages"));
    messages->parentWidget()->setMinimumWidth(220);
    conversation_ = new QTextEdit;
    conversation_->setObjectName("conversation");
    conversation_->setReadOnly(true);
    conversation_->setPlaceholderText(tr("Messages appear here."));
    conversation_->setToolTip(tr("Type a message below. It is Huffman coded, sent as one binary archive "
                                 "and decoded by the other station."));
    messages->addWidget(conversation_, 1);
    conversation_->setAccessibleName(tr("Conversation"));
    conversation_->document()->setMaximumBlockCount(2000);
    auto* composer = new QHBoxLayout;
    messages->addLayout(composer);
    messageInput_ = new QLineEdit;
    messageInput_->setObjectName("messageInput");
    messageInput_->setAccessibleName(tr("Message"));
    messageInput_->setPlaceholderText(tr("Message"));
    messageInput_->setMaxLength(4000);
    composer->addWidget(messageInput_, 1);
    sendMessage_ = button(*composer, tr("Send"), "sendMessage");
    sendMessage_->setProperty("role", "primary");
    connect(messageInput_, &QLineEdit::textChanged, this, &Station::updateMessageControls);
    connect(messageInput_, &QLineEdit::returnPressed, this, &Station::sendMessage);
    connect(sendMessage_, &QPushButton::clicked, this, &Station::sendMessage);

    auto* channel = card(*columns, tr("02   Send an archive"));
    channel->setSpacing(4);
    transferArchive_ = label({}, "stationBadge");
    transferArchive_->setWordWrap(true);
    channel->addWidget(transferArchive_);
    auto* sendFile = button(*channel, tr("Send encoded archive"), "sendFromTransfer");
    sendFile->setProperty("role", "primary");
    connect(sendFile, &QPushButton::clicked, this, &Station::send);
    channel->addWidget(label(tr("PAYLOAD PREVIEW / NRZ")));
    signal_ = new SignalPreview;
    signal_->setAccessibleName(tr("Non-return-to-zero visualization of the first 64 payload bits, not the TCP wire signal"));
    channel->addWidget(signal_);
    const auto progress = [](QVBoxLayout& box, const QString& name) {
        box.addWidget(label(name));
        auto* bar = new QProgressBar;
        bar->setAccessibleName(name);
        bar->setFixedHeight(21);
        bar->setRange(0, 1);
        bar->setValue(0);
        bar->setFormat(QStringLiteral("0 B"));
        box.addWidget(bar);
        return bar;
    };
    tx_ = progress(*channel, tr("ARCHIVE BYTES WRITTEN"));
    rx_ = progress(*channel, tr("ARCHIVE BYTES RECEIVED"));
    tx_->setObjectName("archiveWritten");
    rx_->setObjectName("archiveReceived");
    rx_->setProperty("incoming", true);
    transferOutcome_ = label(tr("Waiting for a transfer."));
    transferOutcome_->setObjectName("transferOutcome");
    transferOutcome_->setTextFormat(Qt::PlainText);
    transferOutcome_->setWordWrap(true);
    channel->addWidget(transferOutcome_);
    transferStats_ = label({});
    transferStats_->hide();
    transferStats_->setWordWrap(true);
    channel->addWidget(transferStats_);
    channel->addStretch();

    auto* receiver = card(*columns, tr("03   Received archive"));
    receiver->setSpacing(6);
    receivedMeta_ = label(tr("No verified archive received."));
    receivedMeta_->setWordWrap(true);
    receiver->addWidget(receivedMeta_);
    receivedBits_ = preview("receivedBits", tr("Verified payload bits"));
    recovered_ = preview("recoveredPreview", tr("Recovered bytes (first 4 KiB)"));
    auto* previews = new PanelSplitter(Qt::Vertical, "receivedPreviews", {500, 500});
    previews->addWidget(receivedBits_);
    previews->addWidget(recovered_);
    receiver->addWidget(previews, 1);
    receivedBits_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    recovered_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    auto* receivedActions = new QHBoxLayout;
    receiver->addLayout(receivedActions);
    inspectIncoming_ = button(*receivedActions, tr("Inspect"), "inspectReceived");
    saveIncoming_ = button(*receivedActions, tr("Save .huf"), "saveReceived");
    connect(inspectIncoming_, &QPushButton::clicked, this, [this] { inspectArchive(*received_); });
    connect(saveIncoming_, &QPushButton::clicked, this, &Station::saveIncoming);
    auto* decodedActions = new QHBoxLayout;
    receiver->addLayout(decodedActions);
    decodeReceived_ = button(*decodedActions, tr("Save decoded"), "decodeReceived");
    binaryReceived_ = button(*decodedActions, tr("Save .bin"), "saveReceivedBinary");
    binaryReceived_->setToolTip(tr("Save the complete decoded payload as a binary file."));
    connect(decodeReceived_, &QPushButton::clicked, this, [this] { decode(true); });
    connect(binaryReceived_, &QPushButton::clicked, this, [this] { decode(true, true); });
    // Start / Stop listening - control whether peers can connect to this station.
    connect(listen_, &QPushButton::clicked, this, [this] {
        if (link_->port()) {
            link_->stop();
            transferOutcome_->setText(tr("Listener stopped."));
            log(transferOutcome_->text(), true);
        } else {
            const QHostAddress address(bind_->text().trimmed());
            if (address.isNull() || (address.protocol() == QAbstractSocket::IPv4Protocol &&
                address.toString() != bind_->text().trimmed())) {
                transferOutcome_->setText(tr("Enter a valid local IP address to listen."));
                log(transferOutcome_->text(), true);
                return;
            }
            if (link_->listen(address, static_cast<quint16>(listenPort_->value()))) {
                transferOutcome_->setText(tr("Listening on %1, port %2.").arg(address.toString()).arg(link_->port()));
                log(transferOutcome_->text(), true);
            }
        }
        update();
    });
    connect(listen_, &QPushButton::clicked, this, explain);
    connect(link_, &ArchiveLink::message, this, [this](const QString& message) {
        transferOutcome_->setText(message);
        log(message, true);
    });
    // Transfer progress and statistics - show socket byte counts and verified transfer speed.
    connect(link_, &ArchiveLink::progress, this, [this](bool incoming, qint64 count, qint64 total) {
        studio_->progress(incoming, count, total);
        auto* bar = incoming ? rx_ : tx_;
        bar->setFormat(QStringLiteral("%v / %m B"));
        bar->setMaximum(static_cast<int>(total));
        bar->setValue(static_cast<int>(count));
    });
    connect(link_, &ArchiveLink::archiveArrived, this, &Station::receive);
    connect(link_, &ArchiveLink::sent, this, [this](bool verified, const QString& detail) {
        sending_ = false;
        const auto delivered = std::exchange(outgoingMessage_, std::nullopt);
        if (!delivered) { sent_ = verified; }
        else if (verified) {
            addMessage(tr("You"), delivered->text, *delivered->report);
            if (messageInput_->text() == delivered->text) { messageInput_->clear(); }
        }
        if (verified && transferTime_.isValid()) {
            const auto elapsed = std::max<qint64>(1, transferTime_.elapsed());
            const auto speed = double(sentBytes_) * 1000.0 / 1024.0 / double(elapsed);
            studio_->verifiedSend(elapsed, speed);
            transferStats_->setText(tr("Verified in %1 ms  ·  %2 KiB/s").arg(elapsed).arg(speed, 0, 'f', 1));
            transferStats_->show();
        }
        const auto message = !verified ? tr("Transfer failed: %1").arg(detail)
            : delivered ? tr("Message verified by the receiving station.") : detail;
        transferOutcome_->setText(message);
        if (!busy_) {
            setErrorState(status_, !verified);
            status_->setText(message);
        }
        log(message, true);
        update();
    });
}

void Station::updateStatusVisibility()
{
    const bool waiting = pages_->currentIndex() == decoderIndex && archivePath_.isEmpty();
    footer_->setVisible(!waiting);
    status_->setVisible(!waiting || busy_ || sending_ || receiving_ || status_->text().startsWith(tr("Failed:")));
}

// Workspace refresh - distribute the current report and enable the next available actions.
void Station::update()
{
    const bool idle = !busy_ && !sending_;
    updateStatusVisibility();
    const std::array enabled{idle, idle, idle && (demo_ || !sourcePath_.isEmpty()), idle && bool(report_) && !opened_,
        idle, idle && !archivePath_.isEmpty(), idle && !receiving_};
    decoder_->setAvailable(idle);
    lab_->setSaveAvailable(idle);
    tools_[4]->setToolTip(archivePath_.isEmpty() ? tr("Choose a .huf archive and restore its contents")
        : tr("Restore %1 to disk").arg(QFileInfo(archivePath_).fileName()));
    const std::size_t next = !idle ? tools_.size() : !archivePath_.isEmpty() ? 4 : report_ ? 3 : !sourcePath_.isEmpty() ? 2 : 0;
    for (std::size_t i = 0; i < tools_.size(); ++i) {
        tools_[i]->setEnabled(enabled[i]);
        actions_[i]->setEnabled(enabled[i]);
        const bool primary = i == next;
        if (tools_[i]->property("workflowPrimary").toBool() != primary) {
            tools_[i]->setProperty("workflowPrimary", primary);
            const auto glyph = Glyph(tools_[i]->property("glyph").toInt());
            tools_[i]->setIcon(QIcon(artwork(glyph, primary ? Qt::white : QColor(dark_ ? "#abdb80" : light::emerald))));
            tools_[i]->style()->unpolish(tools_[i]);
            tools_[i]->style()->polish(tools_[i]);
            tools_[i]->update();
        }
    }
    findChild<QPushButton*>("sendFromTransfer")->setEnabled(enabled[5]);
    updateMessageControls();
    findChild<QPushButton*>("loadSample")->setEnabled(idle);
    sampleAction_->setEnabled(idle);
    export_->setEnabled(idle && bool(report_));
    studio_->editButton()->setVisible(!sourcePath_.isEmpty());
    studio_->editButton()->setEnabled(idle && !sourcePath_.isEmpty());
    studio_->editButton()->setText(edited_ ? tr("Edit Text") + QStringLiteral(" *") : tr("Edit Text"));
    const auto current = demo_ ? QStringLiteral("sample.txt") : sourcePath_.isEmpty() ? archivePath_ : sourcePath_;
    transferArchive_->setText(archivePath_.isEmpty() ? tr("No archive selected") : QFileInfo(archivePath_).fileName());
    sourceLabel_->setText(demo_ ? tr("Sample text  ·  in memory") : opened_ ? tr("Verified original bytes") :
        sourcePath_.isEmpty() ? tr("No source loaded") : QDir::toNativeSeparators(sourcePath_));
    archiveLabel_->setText(archivePath_.isEmpty() ? tr("Choose a .huf destination when encoding.") : QDir::toNativeSeparators(archivePath_));
    const auto sourceSize = report_ ? report_->originalSize : quint64(QFileInfo(activeSource()).size());
    const std::array<quint64, 3> lengths{sourceSize, report_ ? report_->payloadSize() : 0, report_ ? report_->archiveSize() : 0};
    const auto largest = std::max(lengths[0], lengths[2]);
    for (int i = 0; i < 3; ++i) {
        amounts_[i]->setText((i == 0 && !current.isEmpty()) || report_ ? tr("%1 B").arg(lengths[i]) : tr("—"));
        sizes_[i]->setValue(largest ? qRound(1000. * double(lengths[i]) / double(largest)) : 0);
    }
    const auto bitCount = report_ ? report_->payloadBits : 0;
    const auto dash = QStringLiteral("—");
    footer_->setText(report_ ? tr("%1 bytes    •    %2 symbols    •    %3 bits").arg(sourceSize)
        .arg(report_->uniqueSymbols()).arg(bitCount) : tr("Huffman  ·  lossless"));
    if (report_ != rendered_) {
        for (auto* analysis : analyses_) { analysis->setReport(report_); }
        lab_->setReport(report_);
        rendered_ = report_;
    }
    if (report_) {
        const auto stats = application::inspect(*report_);
        const auto change = !stats.archiveReduction ? tr("Empty input") : *stats.archiveReduction >= 0 ?
            tr("Archive saves %1%").arg(*stats.archiveReduction, 0, 'f', 2) :
            tr("Archive grows by %1%").arg(-*stats.archiveReduction, 0, 'f', 2);
        change_->setText(sourceSize ? tr("%1 with the %2 B header included.").arg(change).arg(report_->headerSize())
                                    : tr("An empty file needs only the %1 B header.").arg(report_->headerSize()));
        reportLabel_->setText(tr("Entropy   %1 bits/byte\nAverage   %2 bits/byte\nMaximum   %3 bits\n\nOriginal   %4 B\nPayload   %5 B\nHeader   %6 B\nArchive   %7 B\n\n%8\nCRC32   %9\n\n%10")
            .arg(stats.entropy, 0, 'f', 2).arg(double(stats.payload.averageCodeLength.value_or(0)), 0, 'f', 2).arg(stats.depth)
            .arg(sourceSize).arg(report_->payloadSize()).arg(report_->headerSize()).arg(report_->archiveSize()).arg(change)
            .arg(report_->crc32, 8, 16, QLatin1Char('0'))
            .arg(opened_ ? tr("Archive verified.") : report_->outputPath.empty() ? tr("Projected archive size.") : tr("Archive written.")));
    } else {
        change_->setText(tr("Build a tree to compare file sizes."));
        reportLabel_->setText(tr("Build a tree to see compression metrics."));
    }
    const bool encoded = report_ && (!report_->outputPath.empty() || demo_);
    const auto archive = encoded ? application::archivePreview(*report_) : QByteArray{};
    const auto data = encoded ? archive.mid(report_->headerSize()) : QByteArray{};
    const auto stream = bits(data, bitCount);
    if (payload_->toPlainText() != stream) { payload_->setPlainText(stream); }
    const auto dump = hexDump(archive);
    if (hex_->toPlainText() != dump) { hex_->setPlainText(dump); }
    studio_->display(current, sourceSize, report_, stream, archive, demo_ || sampleStorage_, sent_, decoded_);
    signal_->setPayload(received_ && data.isEmpty() ? received_->payloadPreview : data,
        received_ && data.isEmpty() ? received_->payloadBits : bitCount);
    payloadLabel_->setText(encoded ? tr("Showing %1 of %2 bits  |  %3 payload bytes  |  %4 padding bits")
        .arg(std::min(bitCount, quint64(data.size()) * 8)).arg(bitCount).arg(report_->payloadSize()).arg((8 - bitCount % 8) % 8) : tr("No encoded payload yet."));
    overview_->setText(tr("Source    %1\n\nArchive    %2\n\n%3").arg(sourceLabel_->text(), archiveLabel_->text(), footer_->text()));
    findChild<QLabel*>("railStatus")->setText(busy_ ? tr("●   Processing") : sending_ || receiving_ ? tr("●   Transferring") : tr("●   System Ready"));
    const auto listening = bool(link_->port());
    updateIdentity();
    updateEndpoints();
    listen_->setText(listening ? tr("Stop listening") : tr("Start listening"));
    port_->setText(listening ? QString::number(link_->port()) : dash);
    testPeer_->setEnabled(idle);
    destination_->setEnabled(idle && !receiving_);
    peer_->setEnabled(idle);
    peerPort_->setEnabled(idle);
    legacyPeer_->setEnabled(idle);
    password_->setEnabled(idle && !receiving_ && SessionCipher::available());
    listen_->setEnabled(!receiving_);
    bind_->setEnabled(!listening);
    listenPort_->setEnabled(!listening);
    for (auto* action : {decodeReceived_, binaryReceived_, inspectIncoming_, saveIncoming_}) {
        action->setEnabled(idle && received_.has_value() && !receiving_);
    }
}

// Activity Log - record codec and network events in memory.
void Station::log(const QString& message, bool network)
{
    if (entries_.size() >= 500) { entries_.removeFirst(); }
    entries_.append(std::make_pair(network, QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss  ")) +
        (network ? QStringLiteral("NET  ") : QStringLiteral("CODEC  ")) + message));
    showLog();
}

// Activity Log filters - display recent events that match the selected category.
void Station::showLog()
{
    QStringList lines;
    for (const auto& [network, text] : entries_) {
        if (!filter_ || (filter_ == 2) == network) { lines.append(text); }
    }
    log_->setPlainText(lines.last(std::min<qsizetype>(settings_->logLimit(), lines.size())).join('\n'));
    log_->moveCursor(QTextCursor::End);
}

void Station::status(const QString& text)
{
    setErrorState(status_, text.startsWith(tr("Failed:")));
    status_->setToolTip(text);
    status_->setText(text);
    log(text);
}

// Open File - choose an input path before deciding whether it is a source or archive.
void Station::openSource()
{
    const auto path = chooseInputFile(this, settings_->inputFolder(), InputKind::Source);
    if (!path.isEmpty()) { openPath(path, path.endsWith(".huf", Qt::CaseInsensitive)); }
}

// Source / archive routing - verify archives and ask for confirmation before loading sources.
void Station::openPath(const QString& path, bool archive)
{
    if (archive) { verifyPath(path); return; }
    // File selection and drag-and-drop only nominate a path. Read on explicit confirmation.
    auto* prompt = new QMessageBox(QMessageBox::NoIcon, tr("Load File"), {}, QMessageBox::NoButton, this);
    prompt->setOption(QMessageBox::Option::DontUseNativeDialog);
    prompt->setAttribute(Qt::WA_DeleteOnClose);
    prompt->setObjectName("confirmLoad");
    prompt->setPalette(palette());
    prompt->setIconPixmap(artwork(Glyph::Open, QColor(darkTheme(*this) ? "#6bebc4" : "#12664F"), 34));
    prompt->setTextFormat(Qt::PlainText);
    prompt->setText(tr("Load “%1”?").arg(QFileInfo(path).fileName()));
    prompt->setInformativeText(tr("Select Load File to read this file locally. Nothing is sent.\n\n%1")
        .arg(QDir::fromNativeSeparators(path)));
    auto* load = new QPushButton(tr("Load File"));
    load->setObjectName("loadSource");
    load->setProperty("role", "primary");
    prompt->addButton(load, QMessageBox::AcceptRole);
    auto* cancel = prompt->addButton(tr("Cancel"), QMessageBox::RejectRole);
    prompt->setDefaultButton(cancel);
    prompt->setEscapeButton(cancel);
    connect(load, &QPushButton::clicked, this, [this, path] { loadSource(path); });
    prompt->open();
}

// Load File - read a preview now; the compressor reads the full source later.
void Station::loadSource(const QString& path)
{
    job(tr("Reading source..."), [path] { return application::readPrefix(path, 4097); }, [this, path](const QByteArray& data) {
        demo_ = false;
        if (!sampleStorage_ || sourcePath_ != path) { sampleStorage_.reset(); }
        sourcePath_ = path;
        edited_.reset();
        archivePath_.clear();
        opened_.reset();
        report_.reset();
        decoder_->clear();
        sent_ = decoded_ = false;
        sourcePreview_->setPlainText(textPreview(data.left(4096), data.size() > 4096));
        pages_->setCurrentIndex(0);
        status(tr("Loaded %1").arg(QFileInfo(path).fileName()));
        if (settings_->autoBuild()) { analyze(); }
    });
}

// Edit Text - read the source for editing separately from the limited preview.
void Station::editSource()
{
    job(tr("Reading source..."), [path = activeSource()] {
        return application::readPrefix(path, application::editorLimit + 1);
    }, [this](const QByteArray& data) { showEditor(data); });
}

// Apply and Build Tree - analyze a temporary edited copy, not the original file.
void Station::showEditor(const QByteArray& data)
{
    const auto text = application::utf8Preview(data, false);
    if (data.size() > application::editorLimit || !text) {
        status(tr("Editing requires UTF-8 text up to 1 MiB. You can still encode the original file."));
        return;
    }
    status(tr("Edit Text"));
    auto* dialog = new QDialog(this);
    dialog->setPalette(palette());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("sourceEditor");
    dialog->setWindowTitle(tr("Edit Text") + QStringLiteral(" — ") + QFileInfo(sourcePath_).fileName());
    dialog->resize(720, 480);
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);
    auto* hint = label(tr("Edits apply to this session only. The original file stays unchanged."));
    const auto pairs = data.count("\r\n");
    if ((pairs && (data.count('\r') != pairs || data.count('\n') != pairs))
        || (!pairs && data.contains('\r') && data.contains('\n'))) {
        hint->setText(hint->text() + " " + tr("Mixed line endings will be normalized."));
    }
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* editor = new QPlainTextEdit;
    editor->setObjectName("sourceText");
    editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    editor->setPlainText(*text);
    layout->addWidget(editor, 1);
    auto* row = new QHBoxLayout;
    layout->addLayout(row);
    auto* count = label({});
    row->addWidget(count);
    row->addStretch();
    auto* cancel = button(*row, tr("Cancel"), "cancelEdit");
    auto* apply = button(*row, tr("Apply and Build Tree"), "applyEdit");
    apply->setProperty("role", "primary");
    cancel->setAutoDefault(false);
    apply->setAutoDefault(false);
    const auto bytes = [editor, bom = data.startsWith("\xef\xbb\xbf"),
        crlf = data.contains("\r\n"), cr = data.contains('\r') && !data.contains('\n')] {
        auto result = editor->document()->toRawText().replace(QChar::ParagraphSeparator, '\n').toUtf8();
        if (crlf) { result.replace("\n", "\r\n"); }
        else if (cr) { result.replace('\n', '\r'); }
        if (bom) { result.prepend("\xef\xbb\xbf"); }
        return result;
    };
    const auto refresh = [this, bytes, editor, count, apply] {
        const auto contents = bytes();
        const bool valid = contents.size() <= application::editorLimit && !contents.contains('\0');
        count->setText(valid ? tr("%1 B").arg(contents.size()) : tr("UTF-8 text only, up to 1 MiB"));
        apply->setEnabled(valid && editor->document()->isModified());
    };
    connect(editor, &QPlainTextEdit::textChanged, dialog, refresh);
    connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
    connect(apply, &QPushButton::clicked, dialog, [this, dialog, bytes, hint] {
        try {
            edited_ = application::createEditedSource(sourcePath_, bytes());
        } catch (const std::exception& error) {
            hint->setText(tr("Failed: %1").arg(QString::fromUtf8(error.what())));
            return;
        }
        dialog->accept();
        const auto& prefix = edited_->preview;
        sourcePreview_->setPlainText(textPreview(prefix.left(4096), prefix.size() > 4096));
        report_.reset();
        archivePath_.clear();
        decoder_->clear();
        sent_ = decoded_ = false;
        analyze();
    });
    refresh();
    dialog->open();
    editor->setFocus();
}

// Open Archive - choose an archive and preview it, with a save prompt only for direct decompression.
void Station::openArchive(bool saveAfter)
{
    const auto path = chooseInputFile(this, settings_->inputFolder(), InputKind::Archive);
    if (path.isEmpty()) { return; }
    verifyPath(path, saveAfter);
}

// Archive verification - decode in the background before displaying the verified result.
// application::verifyArchive restores to temporary storage; inspectArchive displays the verified preview.
void Station::verifyPath(const QString& path, bool saveAfter)
{
    pages_->setCurrentIndex(decoderIndex);
    const auto name = QFileInfo(path).fileName();
    const auto activity = tr("Decompressing and checking %1…").arg(name);
    decoder_->showMessage(activity);
    job(activity, [path] { return application::verifyArchive(path); },
        [this, saveAfter](const VerifiedArchive& result) {
            inspectArchive(result);
            if (saveAfter) { decode(false); }
        }, [this, name](const QString& error) {
            const auto prior = archivePath_.isEmpty() ? QString{} : tr(" The previous archive is still selected.");
            decoder_->showMessage(tr("Could not open %1. %2").arg(name, error) + prior, true);
        });
}

// Inspect archive - show an already verified local or received result in Decompression.
void Station::inspectArchive(const VerifiedArchive& result)
{
    demo_ = false;
    sampleStorage_.reset();
    edited_.reset();
    sourcePath_.clear();
    sourcePreview_->setPlainText(textPreview(result.preview, result.originalSize > quint64(result.preview.size())));
    archivePath_ = result.archivePath;
    report_ = result.report;
    opened_ = result;
    sent_ = decoded_ = false;
    decoder_->showArchive(archivePath_, *report_, result.preview, true);
    pages_->setCurrentIndex(decoderIndex);
    status(tr("Archive verified: %1").arg(QFileInfo(archivePath_).fileName()));
    update();
}

// Replace existing file - require explicit approval for the chosen destination.
SaveTarget Station::chooseOutput(const QString& title, const QString& suggested, const QString& filter,
    const QString& suffix)
{
    QFileDialog dialog(this, title, settings_->suggestedOutput(suggested), filter);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(suffix);
    // Confirm the final path once, after resolving its extension.
    dialog.setOption(QFileDialog::DontConfirmOverwrite);
    if (dialog.exec() != QDialog::Accepted) { return {}; }
    const auto path = dialog.selectedFiles().value(0);
    if (!QFileInfo::exists(path)) { return {path, {}}; }

    try {
        const auto existing = format::ExistingFile::inspect(application::filePath(path));
        QMessageBox prompt(QMessageBox::Warning, tr("Replace existing file?"), {}, QMessageBox::NoButton, this);
        prompt.setOption(QMessageBox::Option::DontUseNativeDialog);
        prompt.setObjectName("confirmReplace");
        prompt.setPalette(palette());
        prompt.setIconPixmap(artwork(Glyph::Warning, QColor(darkTheme(*this) ? "#ffcf70" : "#985511"), 34));
        prompt.setTextFormat(Qt::PlainText);
        prompt.setText(tr("Replace “%1”?").arg(QFileInfo(path).fileName()));
        // Qt can wrap a long path at forward slashes without isolating the drive letter.
        prompt.setInformativeText(tr("Replacing this file will erase its current contents.\n\n%1")
            .arg(QDir::fromNativeSeparators(path)));
        auto* replace = new QPushButton(tr("Replace"));
        replace->setObjectName("replaceFile");
        prompt.addButton(replace, QMessageBox::DestructiveRole);
        prompt.addButton(QMessageBox::Cancel);
        prompt.setDefaultButton(QMessageBox::Cancel);
        prompt.setEscapeButton(QMessageBox::Cancel);
        prompt.exec();
        if (prompt.clickedButton() == replace) { return {path, existing}; }
    } catch (const std::exception& error) {
        QMessageBox::warning(this, tr("Cannot replace file"), tr(error.what()));
    }
    return {};
}

// Save received archive - copy the verified .huf, not its decoded contents.
void Station::saveIncoming()
{
    const auto snapshot = *received_;
    const auto target = chooseOutput(tr("Save verified archive"), "received.huf", tr("Huffman archives (*.huf)"), "huf");
    if (target.path.isEmpty()) { return; }
    job(tr("Saving received archive..."), [snapshot, target] {
        application::saveReceivedArchive(snapshot, target.path, target.replacement);
        return QFileInfo(target.path).fileName();
    }, [this](const QString& name) { status(tr("Saved %1").arg(name)); });
}

// Build Tree - generate the codebook and size projections without writing an archive.
// application::analyzeFile handles sources on disk; application::sampleReport handles the built-in preview.
void Station::analyze()
{
    job(tr("Building Huffman tree..."), [path = activeSource(), storage = edited_ ? edited_->storage : sampleStorage_] {
        return path.isEmpty() ? application::sampleReport() : application::analyzeFile(path);
    }, [this](const format::CompressionSnapshot& result) {
        report_ = result;
        archivePath_.clear();
        decoder_->clear();
        sent_ = decoded_ = false;
        status(tr("Tree ready: %1 symbols, %2 payload bits.").arg(result->uniqueSymbols()).arg(result->payloadBits));
    });
}

// Encode - choose a .huf destination and run the streaming file compressor.
// application::encodeFile hands the source, destination, and replacement approval to the file pipeline.
void Station::encode()
{
    const auto basename = demo_ ? QStringLiteral("sample.huf") : QFileInfo(sourcePath_).completeBaseName() + ".huf";
    const auto suggested = (demo_ || sampleStorage_) ? QDir::home().filePath(basename) : QDir(QFileInfo(sourcePath_).absolutePath()).filePath(basename);
    const auto target = chooseOutput(tr("Save Huffman archive"), suggested, tr("Huffman archives (*.huf)"), "huf");
    if (target.path.isEmpty()) { return; }
    job(tr("Encoding archive..."), [path = activeSource(), storage = edited_ ? edited_->storage : sampleStorage_, target] {
        return application::encodeFile(path, target.path, target.replacement);
    }, [this, destination = target.path](const format::CompressionSnapshot& result) {
        report_ = result;
        archivePath_ = destination;
        decoder_->showArchive(destination, *report_, {}, false);
        sent_ = decoded_ = false;
        status(tr("Encoded %1: %2 archive bytes.").arg(QFileInfo(destination).fileName()).arg(result->archiveSize()));
        if (verbose_->isChecked()) {
            log(tr("Payload %1 bits; original CRC32 %2.").arg(result->payloadBits).arg(result->crc32, 8, 16, QLatin1Char('0')));
        }
    });
}

// Decompress / Save .bin - save the complete verified original bytes in either mode.
// Reuse a verified result when available; otherwise call application::verifyArchive before application::saveRecovered.
void Station::decode(bool received, bool binaryCopy)
{
    if (!received && archivePath_.isEmpty()) {
        openArchive(true);
        return;
    }
    const auto snapshot = received ? received_ : opened_;
    const auto& report = snapshot ? snapshot->report : report_;
    const QFileInfo original(report ? QString::fromStdString(report->originalName) : QString{});
    const auto name = !original.fileName().isEmpty() ? original.completeBaseName()
        : received ? QStringLiteral("received") : QFileInfo(archivePath_).completeBaseName();
    auto suffix = !original.suffix().isEmpty() || received ? original.suffix() : QFileInfo(sourcePath_).suffix();
    if (suffix.isEmpty()) {
        const bool binary = snapshot && !application::utf8Preview(snapshot->preview,
            snapshot->originalSize > quint64(snapshot->preview.size()));
        suffix = binary ? "bin" : "txt";
    }
    const auto suggested = original.fileName().isEmpty() ? name + "-decoded." + suffix : original.fileName();
    const auto target = binaryCopy
        ? chooseOutput(tr("Save decoded bytes"), name + "-decoded.bin", tr("Binary files (*.bin)"), "bin")
        : chooseOutput(tr("Save restored file"), suggested, tr("All files (*)"));
    if (target.path.isEmpty()) { return; }
    if (!received) {
        pages_->setCurrentIndex(decoderIndex);
        decoder_->showMessage(tr("Saving restored file…"));
    }
    job(tr("Saving restored file…"), [snapshot, path = archivePath_, target] {
        const auto result = snapshot ? *snapshot : application::verifyArchive(path);
        application::saveRecovered(result, target.path, target.replacement);
        return result;
    }, [this, destination = target.path, received](const VerifiedArchive& result) {
        if (!received) {
            decoded_ = true;
            decoder_->showArchive(archivePath_, *result.report, result.preview, true);
            decoder_->showSaved(destination);
        }
        status(tr("Restored %1 bytes to %2 (CRC32 verified).").arg(result.originalSize).arg(QFileInfo(destination).fileName()));
    }, [this, received](const QString& error) {
        if (!received) { decoder_->showMessage(tr("Could not save the restored file. %1").arg(error), true); }
    });
}

// Send archive - load an existing .huf for transfer without recompressing it.
// application::readArchiveForTransfer checks the size limit before transmit passes the bytes to TCP.
void Station::send()
{
    const auto host = peer_->text();
    const auto port = static_cast<quint16>(peerPort_->value());
    pages_->setCurrentIndex(4);
    job(tr("Reading archive for transfer..."), [path = archivePath_, keepAlive = opened_] {
        return application::readArchiveForTransfer(path, ArchiveLink::maxArchiveBytes);
    }, [this, host, port](const QByteArray& data) {
        sent_ = false;
        transmit(host, port, data);
    });
}

// Send message - Huffman-encode typed text in memory before sending it.
// application::archivePreview serializes the report from application::encodeMessage into a complete message archive.
void Station::sendMessage()
{
    const auto text = messageInput_->text();
    if (busy_ || sending_ || text.trimmed().isEmpty()) { return; }
    const auto report = application::encodeMessage(text);
    outgoingMessage_ = OutgoingMessage{text, report};
    transmit(peer_->text(), static_cast<quint16>(peerPort_->value()), application::archivePreview(*report));
    update();
}

// TCP send handoff - use the same transport for message archives and file archives.
// ArchiveLink::send takes over framing and delivery once the archive bytes are ready.
void Station::transmit(const QString& host, quint16 port, const QByteArray& archive)
{
    transferStats_->clear();
    transferStats_->hide();
    sentBytes_ = archive.size();
    transferTime_.start();
    sending_ = true;
    studio_->progress(false, 0, archive.size());
    tx_->setFormat(QStringLiteral("%v / %m B"));
    tx_->setRange(0, int(archive.size()));
    tx_->setValue(0);
    const auto activity = tr("Sending %1 B to %2:%3...").arg(archive.size()).arg(host).arg(port);
    transferOutcome_->setText(activity);
    setErrorState(status_, false);
    status_->setText(activity);
    log(activity, true);
    link_->send(host, port, archive, legacyPeer_->isChecked());
}

// Conversation - display the delivered text along with its compression details.
void Station::addMessage(const QString& sender, const QString& text, const format::CompressionReport& report)
{
    auto* document = conversation_->document();
    QTextCursor cursor(document);
    cursor.movePosition(QTextCursor::End);
    // Block margins keep wrapped lines and embedded line breaks indented, so text from another
    // station cannot imitate a new entry.
    const auto add = [&](const QString& line, const QTextCharFormat& style, int indent, int below = 0) {
        QTextBlockFormat block;
        block.setLeftMargin(indent);
        block.setBottomMargin(below);
        if (document->isEmpty()) { cursor.setBlockFormat(block); }
        else { cursor.insertBlock(block); }
        cursor.insertText(line, style);
    };
    QTextCharFormat plain;
    QTextCharFormat strong;
    strong.setFontWeight(QFont::DemiBold);
    QTextCharFormat code;
    code.setFontFamilies({QStringLiteral("Consolas"), QFontDatabase::systemFont(QFontDatabase::FixedFont).family()});
    constexpr int indent = 18;
    constexpr qsizetype shown = 6;
    const QByteArray payload(reinterpret_cast<const char*>(report.payloadPreview.data()), qsizetype(report.payloadPreview.size()));
    add(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss  ")) + sender, strong, 0);
    add(text, plain, indent);
    add(tr("%1 B  →  %2 bits (%3 B)").arg(report.originalSize).arg(report.payloadBits).arg(report.payloadSize()), code, indent);
    add(bits(payload.first(std::min(shown, payload.size())), report.payloadBits) +
        (report.payloadSize() > quint64(shown) ? QStringLiteral(" …") : QString{}), code, indent, 12);
    conversation_->setTextCursor(cursor);
    conversation_->ensureCursorVisible();
}

void Station::updateMessageControls()
{
    sendMessage_->setEnabled(!busy_ && !sending_ && !messageInput_->text().trimmed().isEmpty());
}

void Station::updateSecurity()
{
    const auto length = password_->text().size();
    security_->setText(length == 0 ? tr("Not encrypted  ·  Trusted networks only")
        : length < 12 ? tr("AES-256 encrypted  ·  A longer password is safer") : tr("AES-256 encrypted"));
}

// Receive and verify - acknowledge the transfer only after checking the incoming archive.
// ArchiveLink::archiveArrived hands off to application::verifyReceived before ArchiveLink::acknowledge reports the result.
void Station::receive(quint64 ticket, const QByteArray& archive)
{
    if (receiving_) { link_->acknowledge(ticket, false); return; }
    receiving_ = true;
    transferOutcome_->setText(tr("Verifying received archive..."));
    update();
    runJob(this, [archive] { return application::verifyReceived(archive); }, [this, ticket](const auto& output) {
        receiving_ = false;
        if (!link_->awaitingVerification(ticket)) { update(); return; }
        if (output.index() == 0 && std::get<0>(output).message) {
            const auto& result = std::get<0>(output);
            studio_->verifiedReceipt();
            addMessage(link_->isSelfDelivery() ? tr("This window") : tr("Other station"), *result.message, *result.report);
            transferOutcome_->setText(tr("Incoming message verified."));
        } else if (output.index() == 0) {
            received_ = std::get<0>(output);
            studio_->verifiedReceipt();
            receivedMeta_->setText(tr("Verified %1 original bytes  |  CRC32 %2")
                .arg(received_->originalSize).arg(received_->crc, 8, 16, QLatin1Char('0')));
            receivedBits_->setPlainText(bits(received_->payloadPreview, received_->payloadBits));
            recovered_->setPlainText(textPreview(received_->preview,
                received_->originalSize > quint64(received_->preview.size())));
            transferOutcome_->setText(tr("Incoming archive verified."));
        } else {
            transferOutcome_->setText(tr("Incoming archive rejected: %1").arg(std::get<1>(output)));
        }
        log(transferOutcome_->text(), true);
        link_->acknowledge(ticket, output.index() == 0);
        update();
    });
}

// Export code table - save a separate inspection file, not a required part of the archive.
void Station::exportTable()
{
    const auto target = chooseOutput(tr("Export code table"), "codes.tbl", tr("Code tables (*.tbl)"), "tbl");
    if (target.path.isEmpty()) { return; }
    job(tr("Exporting code table..."), [report = report_, target] {
        application::exportCodes(*report, target.path, target.replacement);
        return QFileInfo(target.path).fileName();
    }, [this](const QString& name) { status(tr("Exported %1").arg(name)); });
}

// Reset session - clear working state and stop the listener without deleting saved files.
void Station::reset()
{
    link_->stop();
    demo_ = false;
    studio_->progress(false, 0, 0);
    studio_->progress(true, 0, 0);
    studio_->clearStatistics();
    decoder_->clear();
    sourcePath_.clear();
    sampleStorage_.reset();
    edited_.reset();
    archivePath_.clear();
    report_.reset();
    opened_.reset();
    received_.reset();
    decoded_ = sent_ = false;
    sourcePreview_->clear();
    recovered_->clear();
    receivedBits_->clear();
    conversation_->clear();
    messageInput_->clear();
    receivedMeta_->setText(tr("No verified archive received."));
    transferOutcome_->setText(tr("Waiting for a transfer."));
    transferStats_->clear();
    transferStats_->hide();
    for (auto* bar : {tx_, rx_}) {
        bar->setRange(0, 1);
        bar->setValue(0);
        bar->setFormat(QStringLiteral("0 B"));
    }
    pages_->setCurrentIndex(0);
    status(tr("Session reset."));
    update();
}

// Load Sample - use a temporary built-in source for the normal file workflow.
void Station::loadSample()
{
    job(tr("Loading sample..."), [] { return application::createSample(); }, [this](const auto& sample) {
        demo_ = false;
        sampleStorage_ = sample.storage;
        edited_.reset();
        sourcePath_ = sample.path;
        archivePath_.clear();
        decoder_->clear();
        opened_.reset();
        report_.reset();
        sent_ = decoded_ = false;
        sourcePreview_->setPlainText(textPreview(sample.preview));
        pages_->setCurrentIndex(0);
        if (settings_->autoBuild()) { analyze(); }
        else { status(tr("Sample loaded. Choose Build Tree to begin.")); }
    });
}

} // namespace

MainWindow::MainWindow()
{
    setWindowTitle(tr("ENTRELIS - Huffman Codec Station"));
    setMinimumSize(1040, 690);
    resize(QSize(1500, 910).boundedTo(screen()->availableGeometry().size() - QSize(36, 64)));
    setWindowIcon(QIcon(artwork(Glyph::Leaf, {}, 64)));
    setCentralWidget(new Station(*this));
}

} // namespace entrelis::ui
