#include "ui/MainWindow.hpp"
#include "ui/StationTranslator.hpp"
#include "persistence/settings/Preferences.hpp"
#include "ui/themes/StudioStyle.hpp"
#include "application/services/StationFiles.hpp"
#include "application/services/HuffmanLab.hpp"
#include "application/services/Inspection.hpp"
#include "ui/widgets/CompressionViews.hpp"
#include "core/coding/HuffmanDecoder.hpp"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QGraphicsItem>
#include <QGraphicsView>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QScopeGuard>
#include <QScrollBar>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableView>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <QTreeView>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QtTest>

using entrelis::ui::MainWindow;

namespace {
void capturePopup(QWidget* widget, const QString& name)
{
    const auto folder = qEnvironmentVariable("ENTRELIS_SCREENSHOTS");
    if (!folder.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(widget->grab().save(folder + "/" + name + ".png"));
    }
}

void dragDivider(QSplitter* panels, int index, int distance)
{
    QVERIFY(panels && panels->isVisible());
    auto* grip = panels->handle(index);
    QVERIFY(grip && grip->isVisible());
    const auto start = grip->rect().center();
    const auto delta = panels->orientation() == Qt::Horizontal ? QPoint(distance, 0) : QPoint(0, distance);
    const auto before = grip->pos();
    QTest::mousePress(grip, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(grip, start + delta);
    QTest::mouseRelease(grip, Qt::LeftButton, Qt::NoModifier, start);
    QCoreApplication::processEvents();
    QVERIFY2(grip->pos() != before, qPrintable(panels->objectName()));
    for (int size : panels->sizes()) { QVERIFY(size > 0); }
}

void selectFile(QPushButton* button, const QString& path)
{
    QVERIFY(button);
    QVERIFY(button->isEnabled());
    QTimer::singleShot(0, button, [path] {
        auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->selectFile(path);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    button->click();
}

void confirmSource()
{
    auto* prompt = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    QVERIFY(prompt);
    QCOMPARE(prompt->objectName(), "confirmLoad");
    auto* load = prompt->findChild<QPushButton*>("loadSource");
    QVERIFY(load);
    load->click();
}

void writeFile(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(contents), contents.size());
}

void selectOccupiedFile(QPushButton* button, const QString& path, bool replace)
{
    bool prompted = false;
    bool themed = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) { return; }
        timer.stop();
        auto* confirm = box->findChild<QPushButton*>("replaceFile");
        prompted = confirm && box->text().contains(QFileInfo(path).fileName()) &&
            box->defaultButton() == box->button(QMessageBox::Cancel);
        const bool dark = button->window()->property("stationDark").toBool();
        const auto surface = box->grab().toImage().pixelColor(3, 3);
        themed = surface == QColor(dark ? "#142331" : "#ffffff");
        for (auto* label : box->findChildren<QLabel*>()) {
            if (label->text().isEmpty()) { continue; }
            const int foreground = label->palette().color(QPalette::WindowText).lightness();
            themed = themed && (dark ? foreground - surface.lightness() : surface.lightness() - foreground) > 120;
        }
        capturePopup(box, dark ? "replace-dark" : "replace-light");
        if (replace && prompted) { confirm->click(); }
        else { QTest::keyClick(box, Qt::Key_Escape); }
    });
    timer.start(20);
    selectFile(button, path);
    QVERIFY(prompted);
    QVERIFY2(themed, "Replacement prompt must paint legible text on the active theme's surface");
}

// Layout changes arrive in several queued passes. Wait until the height stops changing.
int settledHeight(QWidget* widget)
{
    int height = 0;
    do {
        height = widget->height();
        QTest::qWait(50);
    } while (height != widget->height());
    return height;
}

// Start both listeners on free ports and point each station at the other.
void connectStations(MainWindow& first, MainWindow& second)
{
    const auto lan = qEnvironmentVariable("ENTRELIS_TEST_LOCAL_IPV4");
    for (auto* window : {&first, &second}) {
        if (!lan.isEmpty()) {
            window->findChild<QLineEdit*>("listenAddress")->setText(lan);
            window->findChild<QLineEdit*>("peerAddress")->setText(lan);
        }
        window->findChild<QSpinBox*>("listenPort")->setValue(0);
        window->findChild<QPushButton*>("listenForArchive")->click();
    }
    const auto port = [](MainWindow& window) { return window.findChild<QLabel*>("boundPort")->text().toInt(); };
    QVERIFY(port(first) > 0 && port(second) > 0);
    first.findChild<QSpinBox*>("peerPort")->setValue(port(second));
    second.findChild<QSpinBox*>("peerPort")->setValue(port(first));
}

void dropArchive(MainWindow& window, const QString& path)
{
    QMimeData data;
    data.setUrls({QUrl::fromLocalFile(path)});
    auto* station = window.centralWidget();
    const auto center = station->rect().center();
    QDragEnterEvent enter(center, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(station, &enter);
    QVERIFY(enter.isAccepted());
    QDropEvent drop(center, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(station, &drop);
    QVERIFY(drop.isAccepted());
}
}

class StationTest final : public QObject
{
    Q_OBJECT

    QTemporaryDir preferences_;
private slots:
    void initTestCase()
    {
        QVERIFY(preferences_.isValid());
        QCoreApplication::setOrganizationName("EntrelisTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, preferences_.path());
        entrelis::ui::configureApplicationStyle(*qApp);
        qApp->setAttribute(Qt::AA_DontUseNativeDialogs);
    }
    void startsEmptyAndDeliversToItself()
    {
        QSettings().setValue("startup/page", 4);
        QSettings().setValue("startup/sample", true);
        QSettings().setValue("appearance/dark", false);
        MainWindow window;
        window.show();
        QVERIFY(window.property("stationDark").toBool());
        QCOMPARE(window.findChild<QStackedWidget*>()->currentIndex(), 0);
        QVERIFY(window.findChild<QPlainTextEdit*>("sourcePreview")->toPlainText().isEmpty());
        QCOMPARE(window.findChild<QTableView*>("studioCodes")->model()->rowCount(), 0);
        QVERIFY(!window.findChild<QPushButton*>("encodeArchive")->isEnabled());
        capturePopup(&window, "empty-start");
        window.findChild<QPushButton*>("nav4")->click();
        auto* selector = window.findChild<QPushButton*>("localAddress");
        auto* bound = window.findChild<QLabel*>("boundPort");
        QVERIFY(bound);
        QCOMPARE(bound->alignment(), Qt::Alignment(Qt::AlignCenter));
        capturePopup(bound, "port-idle");
        auto* listen = window.findChild<QLineEdit*>("listenAddress");
        auto* menu = selector->menu();
        QVERIFY(selector->text().contains("127.0.0.1"));
        menu->popup(window.pos());
        QTRY_VERIFY(menu->isVisible());
        for (auto* action : menu->actions()) {
            if (!action->data().isValid()) { continue; }
            QVERIFY(action->text().contains(action->data().toString()));
            QVERIFY(action->text() != action->data().toString());
        }
        capturePopup(menu, "adapters");
        menu->close();
        for (auto* action : menu->actions()) {
            if (!action->isCheckable()) { continue; }
            const auto ip = action->data().toString();
            action->trigger();
            QCOMPARE(listen->text(), ip);
            QVERIFY(selector->text().contains(ip));
            QVERIFY(selector->toolTip().contains(action->toolTip()));
            action->trigger();
            QVERIFY(action->isChecked());
        }
        listen->setText("192.0.2.42");
        QVERIFY(selector->text().contains("192.0.2.42"));
        for (auto* action : menu->actions()) { QVERIFY(!action->isChecked()); }
        listen->clear();
        QCOMPARE(selector->accessibleName(), QStringLiteral("Local addresses"));
        listen->setText("0.0.0.0");
        QVERIFY(selector->text().contains("All IPv4"));
        window.findChild<QAction*>("targetSelf")->trigger();
        QVERIFY(selector->text().contains("This PC"));
        QVERIFY(selector->text().contains("127.0.0.1"));
        const int port = bound->text().toInt();
        QVERIFY(port > 0);
        QCOMPARE(bound->alignment(), Qt::Alignment(Qt::AlignCenter));
        capturePopup(bound, "port-active");
        QCOMPARE(window.findChild<QSpinBox*>("peerPort")->value(), port);
        window.findChild<QPushButton*>("testPeer")->click();
        QTRY_VERIFY(window.findChild<QLabel*>("transferOutcome")->text().contains("reachable"));
        auto* input = window.findChild<QLineEdit*>("messageInput");
        input->setText("Local delivery");
        window.findChild<QPushButton*>("sendMessage")->click();
        QTRY_VERIFY(input->text().isEmpty());
        QCOMPARE(window.findChild<QTextEdit*>("conversation")->toPlainText().count("Local delivery"), 2);
        QVERIFY(window.findChild<QTextEdit*>("conversation")->toPlainText().contains("This window"));
        dropArchive(window, QFINDTESTDATA("../../examples/output/station-letter.huf"));
        auto* send = window.findChild<QPushButton*>("sendArchive");
        QTRY_VERIFY(send->isEnabled());
        send->click();
        QTRY_VERIFY(window.findChild<QPushButton*>("decodeReceived")->isEnabled());
        QTRY_COMPARE(window.findChild<QLabel*>("verifiedSends")->text(), QStringLiteral("2"));
        QCOMPARE(window.findChild<QLabel*>("verifiedReceipts")->text(), QStringLiteral("2"));
        capturePopup(&window, "local-delivery");
    }
    void scrollsEncodedBitStream()
    {
        MainWindow window;
        window.show();
        auto* bits = window.findChild<QPlainTextEdit*>("studioBits");
        QVERIFY(bits);
        bits->setFixedSize(530, 53);
        bits->setPlainText(QStringLiteral("11111111 00000000 ").repeated(200));
        auto* bar = bits->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 0);
        const auto wheel = [&](int delta) {
            auto* view = bits->viewport();
            const auto pos = view->rect().center();
            QWheelEvent event(pos, view->mapToGlobal(pos), {}, QPoint(0, delta),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(view, &event);
        };
        bar->setValue(0);
        wheel(-120);
        QVERIFY(bar->value() > 0);
        const int first = bar->value();
        wheel(-120);
        QVERIFY(bar->value() > first);
        wheel(120);
        wheel(120);
        QCOMPARE(bar->value(), 0);
    }
    void frequencyDistributionLayout()
    {
        MainWindow window;
        window.resize(1500, 920);
        window.show();
        dropArchive(window, QFINDTESTDATA("../../examples/output/station-letter.huf"));
        auto* table = window.findChild<QTableView*>("compressionFrequencyTable");
        QVERIFY(table);
        QTRY_VERIFY(table->model()->rowCount() > 5);
        window.findChild<QPushButton*>("nav1")->click();
        auto* animation = table->itemDelegateForColumn(4)->findChild<QVariantAnimation*>();
        QVERIFY(animation);
        QTRY_COMPARE(animation->state(), QAbstractAnimation::Running);
        QTRY_COMPARE(animation->state(), QAbstractAnimation::Stopped);
        QCOMPARE(table->model()->index(0, 4).data(Qt::UserRole).toDouble(), 1.0);
        for (int width : {1500, 1100}) {
            window.resize(width, 900);
            QCoreApplication::processEvents();
            for (int column = 1; column < 4; ++column) {
                QVERIFY(qAbs(table->columnWidth(column) - table->columnWidth(0)) <= 1);
            }
            QVERIFY(table->columnWidth(4) > table->columnWidth(0));
            capturePopup(table, QStringLiteral("frequency-%1").arg(width));
        }
    }
    void networkFitsWithLog()
    {
        MainWindow window;
        window.resize(1500, 910);
        window.show();
        window.findChild<QPushButton*>("nav4")->click();
        window.findChild<QPushButton*>("toggleLog")->setChecked(true);
        auto* columns = window.findChild<QSplitter*>("networkColumns");
        QVERIFY(columns);
        auto* scroll = window.findChild<QStackedWidget*>()->widget(4)->findChild<QScrollArea*>();
        QVERIFY(scroll);
        auto* activity = window.findChild<QSplitter*>("activityPanels");
        for (auto size : {QSize(1500, 910), QSize(1280, 720)}) {
            window.resize(size);
            activity->setSizes({1, size.width() == 1500 ? 170 : 112});
            settledHeight(columns);
            QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
            QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
            capturePopup(&window, QStringLiteral("net-%1").arg(size.width()));
        }
        auto* conversation = window.findChild<QTextEdit*>("conversation");
        auto* preview = window.findChild<QPlainTextEdit*>("receivedBits");
        const auto lines = QStringLiteral("01000001\n").repeated(100);
        conversation->setPlainText(lines);
        preview->setPlainText(lines);
        QTRY_VERIFY(conversation->verticalScrollBar()->isVisible());
        QTRY_VERIFY(preview->verticalScrollBar()->isVisible());
        QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
    }
    void renderStudio();
    void languageSelection();
    void multilingualRoundTrip();
    void labFollowsTheCodec();
    void labPlaybackAndBitEditing();
    void animatesMergesAndTracesIndividualBits();
    void inspectsCanonicalContributions();
    void renderDemo();
    void resizesStudioAndRestoresOnlyTheLayout();
    void resizesOtherWorkspacesAndLog();
    void resizesSymbolColumnsWithoutLosingSortOrAutomaticWidths();
    void selectsAndCancelsSettingsChoices();
    void stationMenuTracksPageAndShortcutChanges();
    void opensStationMenuAndFollowsWalkthrough();
    void lightPaletteReturnsAfterSwitchingThemes();
    void studioRowsAlignAcrossThemesAndSizes();
    void buildsBeforeWritingAndRoundTripsAcrossTwoStations();
    void exchangesEnglishFilesInBothDirections();
    void rejectsInvalidArchiveWithoutExposingItForDecode();
    void decompressesStandaloneArchiveFromToolbar();
    void startsOnDecompressionAndKeepsTheLastVerifiedFile();
    void cancelsDirectSaveAndRetriesWithoutOverwrite();
    void replacesArchivesAndTablesOnlyAfterConfirmation();
    void dropsBinaryArchiveAndRejectsDamagedCopy();
    void reopensEnglishArchiveAndInspectsTheStoredCodebook();
    void sampleUsesTheRealCodec();
    void collapsingLogMakesRoomForEveryView();
    void remembersPreferencesWithoutChangingTheOpenSession();
    void usesFoldersAndBuildsWithoutWriting();
    void waitsForManualTextLoad();
    void editsFullSourceBeforeEncoding();
    void filtersFilesInThemedOpenDialogs();
    void savesShortcutsAndRestoresOnlyPreferences();
    void remembersPeerOnlyWhenEnabled();
    void exchangesMessagesWithOptionalEncryption();
    void cleanup() { QSettings().clear(); }
};

void StationTest::resizesStudioAndRestoresOnlyTheLayout()
{
    // A headless platform without system fonts can require much wider fallback text.
    const QSize desktop(qApp->platformName() == "offscreen" ? 2300 : 1500, 920);
    QList<int> original;
    QList<int> resized;
    {
        MainWindow window;
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.resize(desktop);
        window.show();
        auto* columns = window.findChild<QSplitter*>("studioData");
        auto* rows = window.findChild<QSplitter*>("studioPanels");
        auto* tree = window.findChild<QGraphicsView*>("studioTree");
        auto* streams = window.findChild<QSplitter*>("studioStreams");
        const auto summaries = window.findChildren<QSplitter*>("studioSummary");
        QVERIFY(columns && rows && tree && streams);
        QCOMPARE(summaries.size(), 2);
        settledHeight(rows);
        original = columns->sizes();
        const auto treeWidth = tree->width();
        dragDivider(columns, 1, -50);
        dragDivider(columns, 2, 80);
        QVERIFY(tree->width() >= treeWidth + 100);
        resized = columns->sizes();
        const auto treeHeight = tree->height();
        dragDivider(rows, 1, -50);
        QVERIFY(tree->height() < treeHeight);
        dragDivider(summaries.front(), 1, 32);
        QCOMPARE(summaries.front()->sizes(), summaries.back()->sizes());
        QTest::mouseDClick(summaries.back()->handle(1), Qt::LeftButton);
        QCOMPARE(summaries.front()->sizes(), summaries.back()->sizes());
        const auto widths = streams->sizes();
        QTest::keyClick(streams->handle(1), Qt::Key_Right);
        QVERIFY(streams->sizes().front() > widths.front());
        QTest::keyClick(streams->handle(1), Qt::Key_Home);
        QCOMPARE(streams->sizes(), widths);
        window.findChild<QPushButton*>("toggleTheme")->click();
        window.findChild<QPushButton*>("nav3")->click();
        window.findChild<QPushButton*>("nav0")->click();
        QTRY_COMPARE(columns->sizes(), resized);
        capturePopup(&window, "resized-studio");
        window.resize(1040, 690);
        QTRY_COMPARE(window.size(), QSize(1040, 690));
        for (int size : columns->sizes()) { QVERIFY(size > 0); }
        capturePopup(&window, "resized-small");
    }
    MainWindow reopened;
    reopened.setAttribute(Qt::WA_DontShowOnScreen);
    reopened.resize(desktop);
    reopened.show();
    auto* columns = reopened.findChild<QSplitter*>("studioData");
    QTRY_COMPARE(columns->sizes(), resized);
    auto* reset = reopened.findChild<QAction*>("resetPanelSizes");
    QVERIFY(reset);
    reset->trigger();
    QTRY_COMPARE(columns->sizes(), original);
    QVERIFY(reopened.property("stationDark").toBool());
    QCOMPARE(reopened.findChild<QTableView*>("studioCodes")->model()->rowCount(), 0);
    QVERIFY(!QSettings().contains("layout/studioData"));
}

void StationTest::resizesOtherWorkspacesAndLog()
{
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(qApp->platformName() == "offscreen" ? 2300 : 1500, 920);
    window.show();
    const auto splitter = [&](const char* name) { return window.findChild<QSplitter*>(name); };
    const auto page = [&](int id) {
        window.findChild<QPushButton*>(QStringLiteral("nav%1").arg(id))->click();
        QCoreApplication::processEvents();
    };
    dragDivider(splitter("stationBody"), 1, 48);
    dragDivider(splitter("studioTransfer"), 1, 32);
    page(1);
    dragDivider(splitter("analyticsColumns"), 1, -50);
    dragDivider(splitter("analyticsNotes"), 1, 30);
    page(5);
    dragDivider(splitter("inspectorRows"), 1, -36);
    dragDivider(splitter("inspectorColumns"), 1, 60);
    page(6);
    dragDivider(splitter("overviewColumns"), 1, -55);
    page(7);
    dragDivider(splitter("settingsColumns"), 1, 70);
    dragDivider(splitter("settingsRows"), 1, 20);
    dropArchive(window, QFINDTESTDATA("../../examples/output/station-letter.huf"));
    QTRY_VERIFY(window.findChild<QPushButton*>("saveRestored")->isEnabled());
    dragDivider(splitter("decoderPanels"), 1, 34);
    page(4);
    window.findChild<QLineEdit*>("messageInput")->setText("Keep this draft");
    dragDivider(splitter("networkColumns"), 1, 96);
    dragDivider(splitter("receivedPreviews"), 1, 40);
    auto* toggle = window.findChild<QPushButton*>("toggleLog");
    toggle->click();
    auto* log = window.findChild<QPlainTextEdit*>("operationLog");
    const int before = settledHeight(log);
    dragDivider(splitter("activityPanels"), 1, -72);
    const int after = settledHeight(log);
    QVERIFY(after > before);
    toggle->click();
    toggle->click();
    QCOMPARE(settledHeight(log), after);
    capturePopup(&window, "resized-network");
    window.findChild<QAction*>("resetPanelSizes")->trigger();
    QCOMPARE(settledHeight(log), before);
    QCOMPARE(window.findChild<QLineEdit*>("messageInput")->text(), "Keep this draft");
    QVERIFY(window.findChild<QPushButton*>("saveRestored")->isEnabled());
}

void StationTest::resizesSymbolColumnsWithoutLosingSortOrAutomaticWidths()
{
    entrelis::preferences::sampleOnStartup.set(true);
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1500, 920);
    window.show();
    auto* codes = window.findChild<QTableView*>("studioCodes");
    auto* header = codes->horizontalHeader();
    settledHeight(codes);
    const auto width = header->sectionSize(2);
    const auto start = header->sectionViewportPosition(2);
    const QPoint edge(start + width - 1, header->height() / 2);
    QTest::mouseMove(header->viewport(), edge);
    QTest::mousePress(header->viewport(), Qt::LeftButton, Qt::NoModifier, edge);
    QTest::mouseMove(header->viewport(), edge + QPoint(24, 0));
    QTest::mouseRelease(header->viewport(), Qt::LeftButton, Qt::NoModifier, edge + QPoint(24, 0));
    QTRY_COMPARE(header->sectionSize(2), width + 24);
    QCOMPARE(header->sectionViewportPosition(2), start);
    QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(12, header->height() / 2));
    QCOMPARE(header->sortIndicatorSection(), 0);
    MainWindow fresh;
    fresh.setAttribute(Qt::WA_DontShowOnScreen);
    fresh.resize(window.size());
    fresh.show();
    auto* restored = fresh.findChild<QTableView*>("studioCodes")->horizontalHeader();
    QTRY_COMPARE(restored->sectionSize(2), width + 24);
    fresh.findChild<QAction*>("resetPanelSizes")->trigger();
    QTRY_COMPARE(restored->sectionSize(2), width);
}

void StationTest::selectsAndCancelsSettingsChoices()
{
    MainWindow window;
    window.findChild<QPushButton*>("themeLight")->click();
    window.resize(1040, 690);
    window.show();
    window.findChild<QPushButton*>("nav7")->click();
    for (const QString theme : {"light", "dark"}) {
        for (const auto* id : {"startupPage", "logLimit"}) {
            auto* box = window.findChild<QComboBox*>(id);
            QVERIFY(box);
            const int initial = box->currentIndex();
            box->showPopup();
            auto* list = box->view();
            QTRY_VERIFY(list->isVisible());
            const auto popup = list->window()->grab().toImage();
            for (int y : {3, popup.height() - 4}) {
                QCOMPARE(popup.pixelColor(popup.width() / 2, y), list->palette().color(QPalette::Base));
            }
            const auto last = box->model()->index(box->count() - 1, 0);
            QVERIFY(list->visualRect(last).height() >= 30);
            QVERIFY(list->viewport()->rect().contains(list->visualRect(last)));
            capturePopup(list->window(), theme + "-" + id);
            QTest::keyClick(list, Qt::Key_End);
            QTest::keyClick(list, Qt::Key_Escape);
            QVERIFY(!list->isVisible());
            QCOMPARE(box->currentIndex(), initial);
            box->showPopup();
            QTest::keyClick(list, Qt::Key_Home);
            QTest::keyClick(list, Qt::Key_Return);
            QTRY_COMPARE(box->currentIndex(), 0);
            box->showPopup();
            QVERIFY(QTest::qWaitForWindowExposed(list->window()));
            const auto point = list->visualRect(last).center();
            QTest::mouseMove(list->viewport(), point);
            QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, point);
            QTRY_COMPARE(box->currentIndex(), last.row());
            box->setCurrentIndex(initial);
        }
        window.findChild<QPushButton*>("toggleTheme")->click();
    }
}

void StationTest::stationMenuTracksPageAndShortcutChanges()
{
    MainWindow window;
    window.findChild<QPushButton*>("themeLight")->click();
    window.show();
    auto* menu = window.findChild<QPushButton*>("stationMenu")->menu();
    auto* view = menu->findChild<QMenu*>("stationPages");
    auto* shortcut = window.findChild<QKeySequenceEdit*>("buildTreeShortcut");
    QVERIFY(view && shortcut);
    shortcut->setKeySequence(QKeySequence("Ctrl+Shift+B"));
    QCOMPARE(menu->findChild<QAction*>("buildTree")->shortcut(), shortcut->keySequence());
    auto* current = view->actions().at(1);
    QVERIFY(current->isChecked());
    current->trigger();
    QVERIFY(current->isChecked());
    for (const QString theme : {"light", "dark"}) {
        window.findChild<QPushButton*>("nav0")->click();
        QTest::mouseClick(window.findChild<QPushButton*>("stationMenu"), Qt::LeftButton);
        QTRY_VERIFY(menu->isVisible());
        menu->setActiveAction(view->menuAction());
        QTest::keyClick(menu, Qt::Key_Right);
        QTRY_VERIFY(view->isVisible());
        capturePopup(view, theme + "-pages");
        auto* decoder = view->actions().at(2);
        QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, view->actionGeometry(decoder).center());
        QTRY_VERIFY(!menu->isVisible());
        QVERIFY(decoder->isChecked() && !current->isChecked());
        QCOMPARE(window.findChild<QStackedWidget*>()->currentIndex(), 8);
        window.findChild<QPushButton*>("toggleTheme")->click();
    }
}

void StationTest::opensStationMenuAndFollowsWalkthrough()
{
    entrelis::preferences::sampleOnStartup.set(true);
    MainWindow window;
    window.findChild<QPushButton*>("themeLight")->click();
    window.resize(1040, 690);
    window.show();
    auto* button = window.findChild<QPushButton*>("stationMenu");
    auto* menu = button->menu();
    auto* about = menu->findChild<QAction*>("aboutEntrelis");
    auto* tour = menu->findChild<QAction*>("walkthrough");
    auto* pages = window.findChild<QStackedWidget*>();
    QVERIFY(about && tour && pages);
    QVERIFY(menu->actions().contains(about) && menu->actions().contains(tour));
    QVERIFY(!menu->findChild<QAction*>("sendArchive")->isEnabled());
    const auto choose = [&](QAction* action, const QString& theme) {
        QTest::mouseClick(button, Qt::LeftButton);
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(menu->layoutDirection() == Qt::LeftToRight);
        QVERIFY(menu->height() < window.height());
        menu->setActiveAction(action);
        capturePopup(menu, theme + "-menu");
        QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(action).center());
        QTRY_VERIFY(!menu->isVisible());
    };
    for (const QString theme : {"light", "dark"}) {
        window.findChild<QPushButton*>("nav7")->click();
        choose(about, theme);
        QPointer<QDialog> info = window.findChild<QDialog*>("aboutDialog");
        QVERIFY(info && info->isVisible());
        QVERIFY(info->findChild<QLabel*>("aboutVersion")->text().contains('.'));
        capturePopup(info, theme + "-about");
        info->findChild<QPushButton*>("aboutWalkthrough")->click();
        QTRY_VERIFY(info.isNull());
        QPointer<QDialog> guide = window.findChild<QDialog*>("walkthroughDialog");
        QVERIFY(guide && guide->isVisible());
        auto* next = guide->findChild<QPushButton*>("guideNext");
        auto* back = guide->findChild<QPushButton*>("guideBack");
        auto* visit = guide->findChild<QPushButton*>("guideVisit");
        QVERIFY(!back->isEnabled());
        for (int i = 0; i < 5; ++i) {
            capturePopup(guide, theme + "-step-" + QString::number(i));
            QCOMPARE(pages->currentIndex(), 7);
            if (i < 4) { next->click(); }
        }
        QCOMPARE(next->text(), "Finish");
        back->click();
        QVERIFY(visit->text().contains("Decompression"));
        visit->click();
        QTRY_VERIFY(guide.isNull());
        QCOMPARE(pages->currentIndex(), 8);
        QCOMPARE(window.findChild<QTableView*>("studioCodes")->model()->rowCount(), 6);
        choose(tour, theme);
        guide = window.findChild<QDialog*>("walkthroughDialog");
        QVERIFY(guide && guide->isVisible());
        QVERIFY(!guide->findChild<QPushButton*>("guideBack")->isEnabled());
        if (theme == "light") {
            QTest::keyClick(guide, Qt::Key_Escape);
        } else {
            QVERIFY(QTest::qWaitForWindowExposed(guide));
            auto* topics = guide->findChild<QButtonGroup*>();
            QTest::keyClick(guide, Qt::Key_Right);
            QCOMPARE(topics->checkedId(), 1);
            QTest::keyClick(guide, Qt::Key_Left);
            QCOMPARE(topics->checkedId(), 0);
            topics->button(4)->click();
            QCOMPARE(topics->checkedId(), 4);
            guide->findChild<QPushButton*>("guideNext")->click();
        }
        QTRY_VERIFY(guide.isNull());
        QCOMPARE(pages->currentIndex(), 8);
        window.findChild<QPushButton*>("toggleTheme")->click();
    }
}

void StationTest::labFollowsTheCodec()
{
    using namespace entrelis;
    auto report = std::make_shared<format::CompressionReport>();
    auto& counts = report->frequencies;
    QVERIFY(application::buildLesson(report).queue(0).empty());
    counts[0] = 1;
    QCOMPARE(application::buildLesson(report).canonical->codes[0], core::CanonicalCode{0});
    counts.fill(1);
    const auto lesson = application::buildLesson(report);
    QCOMPARE(application::buildLesson(lesson.canonical).canonical.get(), lesson.canonical.get());
    QCOMPARE(lesson.leaves, 256u);
    for (std::size_t step = 0; step < 256; ++step) {
        const auto queue = lesson.queue(step);
        QCOMPARE(queue.size(), 256 - step);
        std::uint64_t sum = 0, previous = 0;
        for (const auto id : queue) {
            const auto frequency = lesson.nodes()[id].frequency;
            QVERIFY(frequency >= previous);
            previous = frequency;
            sum += frequency;
        }
        QCOMPARE(sum, 256u);
        if (queue.size() > 1) {
            const auto& parent = lesson.nodes()[256 + step];
            QCOMPARE(*parent.left, queue[0]);
            QCOMPARE(*parent.right, queue[1]);
        }
        QCOMPARE(lesson.canonical->codes[step].size(), 8u);
    }

    for (const auto& text : {QString{}, QString("AAAA"), QString("ABRACADABRA"),
             QString::fromUtf8("雪🍃\0é\n", 11), QString(512, 'X')}) {
        const auto input = application::encodePlayground(text);
        const auto& r = *input.report;
        const auto output = application::decodePlayground(r, input.bits);
        QVERIFY(output.error.isEmpty());
        QCOMPARE(output.bytes, text.toUtf8());
        QCOMPARE(output.ranges.size(), std::size_t(output.bytes.size()));
        const auto decoded = core::HuffmanDecoder::decode(r.payloadPreview, r.header().codeLengths,
            r.payloadBits, r.originalSize);
        QCOMPARE(QByteArray(reinterpret_cast<const char*>(decoded.data()), qsizetype(decoded.size())), output.bytes);
        QCOMPARE(application::buildLesson(input.report).canonical->codes, r.codes);
    }
    const auto input = application::encodePlayground("ABRACADABRA");
    QVERIFY(!application::decodePlayground(*input.report, u"1").error.isEmpty());
    QVERIFY(!application::decodePlayground(*input.report, QString(8193, '0')).error.isEmpty());
    QVERIFY_EXCEPTION_THROWN(application::encodePlayground(QString(257, QChar(0xE9))), std::length_error);
}

void StationTest::inspectsCanonicalContributions()
{
    entrelis::preferences::sampleOnStartup.set(true);
    using namespace entrelis;
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1320, 810);
    window.show();
    window.findChild<QPushButton*>("nav2")->click();
    auto* table = window.findChild<QTableView*>("compressionCodeTable");
    auto* filter = window.findChild<QLineEdit*>("codeFilter");
    auto* details = window.findChild<QLabel*>("contributionDetails");
    auto* trace = window.findChild<QPushButton*>("traceCode");
    QVERIFY(table && filter && details && trace);
    auto* model = table->model();
    QCOMPARE(model->columnCount(), 6);
    QCOMPARE(model->rowCount(), 6);
    QCOMPARE(model->index(0, 0).data().toString(), "A");
    QVERIFY(details->text().contains("250 × 1 = 250 bits"));
    quint64 total = 0;
    for (int i = 0; i < model->rowCount(); ++i) {
        const auto amount = model->index(i, 5).data().toULongLong();
        QCOMPARE(amount, model->index(i, 2).data().toULongLong() * model->index(i, 4).data().toUInt());
        total += amount;
    }
    QCOMPARE(total, 1400ull);
    capturePopup(&window, "codebook");
    table->sortByColumn(5, Qt::DescendingOrder);
    QCOMPARE(model->index(0, 5).data().toULongLong(), 300ull);
    for (const auto* query : {"A", "65", "0", "0x41"}) {
        filter->setText(query);
        QCOMPARE(model->rowCount(), 1);
        QCOMPARE(model->index(0, 1).data().toUInt(), 65u);
    }
    filter->setText("missing");
    QCOMPARE(model->rowCount(), 0);
    QVERIFY(!trace->isEnabled());
    filter->setText("0x42");
    QCOMPARE(model->rowCount(), 1);
    QVERIFY(details->text().contains("100 × 3 = 300 bits"));
    QVERIFY(details->text().contains("21.4%"));
    filter->clear();
    window.findChild<QPushButton*>("toggleTheme")->click();
    capturePopup(&window, "codebook-other-theme");
    filter->setText("line feed");
    trace->click();
    auto* tree = window.findChild<QGraphicsView*>("labTree");
    QVERIFY(tree->isVisible());
    QCOMPARE(tree->scene()->selectedItems().size(), 1);
    QCOMPARE(tree->scene()->selectedItems().first()->data(2).toInt(), 10);

    auto report = std::make_shared<format::CompressionReport>();
    report->originalSize = report->payloadBits = report->frequencies[0] = 3;
    report->codes[0] = {0};
    report->codes[255] = {1};
    QVERIFY(application::hasVerifiedCodebook(*report));
    ui::CompressionAnalysis archive(nullptr, ui::CompressionAnalysis::View::Codes);
    archive.setReport(report);
    auto* stored = archive.findChild<QTableView*>()->model();
    QCOMPARE(stored->rowCount(), 2);
    QCOMPARE(stored->index(1, 1).data().toUInt(), 255u);
    QCOMPARE(stored->index(1, 5).data().toUInt(), 0u);
    report->codes[255] = {0};
    QVERIFY(!application::hasVerifiedCodebook(*report));
    archive.setReport({});
    QCOMPARE(stored->rowCount(), 0);
}

void StationTest::labPlaybackAndBitEditing()
{
    entrelis::preferences::sampleOnStartup.set(true);
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1040, 690);
    window.show();
    const auto button = [&](const char* name) { return window.findChild<QPushButton*>(name); };
    button("nav3")->click();
    button("labConstruction")->click();
    auto* position = window.findChild<QSlider*>("mergePosition");
    QCOMPARE(position->maximum(), 6);
    button("mergeSpeed")->click();
    button("mergeSpeed")->click();
    button("mergePlay")->click();
    QTRY_VERIFY(position->value() > 0);
    button("mergePlay")->click();
    QCOMPARE(button("mergePlay")->text(), "Play");
    const auto paused = position->value();
    QTest::qWait(350);
    QCOMPARE(position->value(), paused);
    button("mergePrevious")->click();
    QCOMPARE(position->value(), paused - 1);
    button("mergeNext")->click();
    QCOMPARE(position->value(), paused);
    position->setValue(3);
    QTest::qWait(300);
    capturePopup(&window, "merge-small");
    position->setValue(6);
    QVERIFY(window.findChild<QGraphicsView*>("lessonTree")->isVisible());
    button("mergePlay")->click();
    QCOMPARE(position->value(), 0);
    button("labPlayground")->click();
    QTest::qWait(350);
    QCOMPARE(position->value(), 0);
    auto* input = window.findChild<QPlainTextEdit*>("labText");
    auto* bits = window.findChild<QPlainTextEdit*>("labBits");
    auto* output = window.findChild<QPlainTextEdit*>("labOutput");
    auto* status = window.findChild<QLabel*>("labStatus");
    const auto hasError = [&] { return status->property("error").toBool(); };
    QCOMPARE(output->toPlainText(), "ABRACADABRA");
    button("byteNext")->click();
    QCOMPARE(input->extraSelections().first().cursor.selectedText(), "B");
    QCOMPARE(output->extraSelections().first().cursor.selectedText(), "B");
    QCOMPARE(bits->extraSelections().first().cursor.selectedText(), "110");
    QCOMPARE(window.findChild<QGraphicsView*>("playgroundTree")->scene()->selectedItems().first()->data(2).toInt(), 'B');
    capturePopup(&window, "playground-small");
    auto* codes = window.findChild<QTableView*>("playgroundCodes");
    QVERIFY(codes && codes->isVisible());
    QCOMPARE(codes->currentIndex().siblingAtColumn(1).data().toInt(), 'B');
    const auto first = codes->model()->index(0, 0);
    codes->scrollTo(first);
    QTest::mouseClick(codes->viewport(), Qt::LeftButton, {}, codes->visualRect(first).center());
    QCOMPARE(output->extraSelections().first().cursor.selectedText(), "A");
    input->setPlainText("ABBA");
    QCOMPARE(bits->toPlainText(), "0110");
    bits->setPlainText("1 0\n1");
    QCOMPARE(output->toPlainText(), "BAB");
    QVERIFY(!hasError());
    QTemporaryDir folder;
    auto* saveBytes = button("savePlaygroundBinary");
    selectFile(saveBytes, folder.filePath("edited"));
    QTRY_VERIFY(saveBytes->isEnabled());
    QCOMPARE(entrelis::application::readPrefix(folder.filePath("edited.bin"), 100), QByteArray("BAB"));
    auto* saveBits = button("savePlaygroundBits");
    selectFile(saveBits, folder.filePath("visible"));
    QTRY_VERIFY(saveBits->isEnabled());
    QCOMPARE(entrelis::application::readPrefix(folder.filePath("visible.txt"), 100), "01000010 01000001 01000010");
    bits->setPlainText("01R");
    QVERIFY(hasError());
    QVERIFY(!saveBytes->isEnabled());
    QVERIFY(!saveBits->isEnabled());
    button("resetBits")->click();
    QCOMPARE(output->toPlainText(), "ABBA");
    QVERIFY(!hasError());
    input->setPlainText("XXX");
    QCOMPARE(bits->toPlainText(), "000");
    bits->setPlainText("1");
    QVERIFY(hasError());
    input->setPlainText(QString(513, 'x'));
    QVERIFY(hasError());
    QVERIFY(output->toPlainText().isEmpty());
    input->clear();
    QVERIFY(!hasError());
    input->setPlainText("🎨");
    QCOMPARE(output->toPlainText(), "🎨");
    button("byteNext")->click();
    QCOMPARE(output->extraSelections().first().cursor.selectedText(), "🎨");
    button("labExplorer")->click();
    QVERIFY(window.findChild<QGraphicsView*>("labTree")->isVisible());
    QVERIFY(window.findChild<QLabel*>("archiveChange")->text().contains("62.17%"));
}

void StationTest::animatesMergesAndTracesIndividualBits()
{
    entrelis::preferences::sampleOnStartup.set(true);
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1380, 820);
    window.show();
    const auto click = [&](const char* name) { window.findChild<QPushButton*>(name)->click(); };
    click("nav3");
    click("labConstruction");
    if (!window.property("stationDark").toBool()) { click("toggleTheme"); }
    auto* rise = window.findChild<QVariantAnimation*>("mergeRise");
    auto* merge = window.findChild<QSlider*>("mergePosition");
    auto* queue = window.findChild<QWidget*>("mergeQueue");
    auto* forest = window.findChild<QGraphicsView*>("mergeForest");
    QVERIFY(rise && merge && queue && forest);
    merge->setValue(3);
    click("mergePlay");
    click("mergePlay");
    QCOMPARE(rise->state(), QAbstractAnimation::Paused);
    rise->setCurrentTime(465);
    const auto moving = forest->viewport()->grab().toImage();
    capturePopup(&window, "merge-branches");
    click("mergeSpeed");
    QCOMPARE(rise->state(), QAbstractAnimation::Paused);
    QVERIFY(qAbs(rise->currentTime() - 233) <= 1);
    rise->setCurrentTime(585);
    QVERIFY(forest->viewport()->grab().toImage() != moving);
    capturePopup(&window, "merge-parent");
    click("mergePlay");
    QTRY_VERIFY(window.findChild<QGraphicsView*>("lessonTree")->isVisible());
    QCOMPARE(merge->value(), merge->maximum());
    QCOMPARE(rise->state(), QAbstractAnimation::Stopped);

    click("labPlayground");
    auto* motion = window.findChild<QVariantAnimation*>("byteTrace");
    auto* bits = window.findChild<QPlainTextEdit*>("labBits");
    auto* trace = window.findChild<QLabel*>("labTrace");
    auto* position = window.findChild<QSlider*>("bytePosition");
    QVERIFY(motion && bits && trace && position);
    bits->setPlainText("1 1\n0  0");
    click("bytePlay");
    click("bytePlay");
    QCOMPARE(motion->state(), QAbstractAnimation::Paused);
    motion->setCurrentTime(520);
    QCOMPARE(bits->extraSelections().size(), 2);
    QCOMPARE(bits->extraSelections().last().cursor.selectionStart(), 2);
    QVERIFY(trace->text().contains("Bit 2 of 3"));
    capturePopup(&window, "trace-right");
    click("toggleTheme");
    QCOMPARE(motion->currentTime(), 520);
    motion->setCurrentTime(820);
    QCOMPARE(bits->extraSelections().last().cursor.selectionStart(), 4);
    QVERIFY(trace->text().contains("Left"));
    capturePopup(&window, "trace-left");
    motion->setCurrentTime(1100);
    QCOMPARE(bits->extraSelections().size(), 1);
    QVERIFY(trace->text().contains("Leaf reached"));
    click("bytePlay");
    QTRY_COMPARE(position->value(), 1);
    click("labConstruction");
    QCOMPARE(motion->state(), QAbstractAnimation::Paused);
    click("labPlayground");
    position->setValue(0);
    QCOMPARE(motion->state(), QAbstractAnimation::Stopped);
    click("bytePlay");
    bits->setPlainText("1");
    QCOMPARE(motion->state(), QAbstractAnimation::Stopped);
    QVERIFY(bits->extraSelections().isEmpty());
    bits->setPlainText("0");
    click("byteSpeed");
    click("byteSpeed");
    click("bytePlay");
    QTRY_COMPARE(motion->state(), QAbstractAnimation::Stopped);
    QCOMPARE(window.findChild<QPlainTextEdit*>("labOutput")->toPlainText(), "A");
}

void StationTest::renderDemo()
{
    entrelis::preferences::sampleOnStartup.set(true);
    const auto folder = qEnvironmentVariable("ENTRELIS_DEMO");
    if (folder.isEmpty()) { return; }
    QTemporaryDir workspace(QDir::tempPath() + "/ENTRELIS-XXXXXX");
    QVERIFY(workspace.isValid());
    const QDir examples(workspace.filePath("Examples"));
    QVERIFY(examples.mkpath("."));
    const QDir restored(workspace.filePath("Restored"));
    QVERIFY(restored.mkpath("."));
    const auto letter = examples.filePath("station-letter.txt");
    const auto archive = examples.filePath("station-letter.huf");
    const auto source = QFileInfo(QFINDTESTDATA("../../examples/input/station-letter.txt")).dir();
    for (const auto& file : source.entryList({"*.txt"}, QDir::Files)) {
        QVERIFY(QFile::copy(source.filePath(file), examples.filePath(file)));
    }
    QVERIFY(QFileInfo::exists(letter));
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1440, 874);
    window.show();
    const auto button = [&](const char* name) { return window.findChild<QPushButton*>(name); };
    const auto click = [&](const char* name) { button(name)->click(); };
    const auto capture = [&](const QString& name, int delay = 90) {
        QTest::qWait(delay);
        QVERIFY(window.grab().save(folder + "/" + name + ".png"));
    };
    if (!window.property("stationDark").toBool()) { click("toggleTheme"); }
    capture("studio");
    click("nav2");
    auto* codes = window.findChild<QTableView*>("compressionCodeTable");
    codes->sortByColumn(5, Qt::DescendingOrder);
    codes->selectRow(0);
    capture("codebook");
    // Step the real animations at 25 fps, independent of disk and rendering speed.
    const auto animate = [&](const char* control, const QString& name) {
        auto* motion = window.findChild<QVariantAnimation*>(control);
        QCOMPARE(motion->state(), QAbstractAnimation::Running);
        motion->pause();
        for (int frame = 0; frame < 30; ++frame) {
            motion->setCurrentTime(frame * motion->duration() / 30);
            capture(name + "-" + QString::number(frame), 1);
        }
        motion->setCurrentTime(motion->duration());
    };
    click("nav3");
    click("labConstruction");
    capture("merge0");
    for (int i = 1; i <= 6; ++i) {
        click("mergeNext");
        if (i <= 5) { animate("mergeRise", QString("rise%1").arg(i)); }
        capture(QString("merge%1").arg(i));
    }
    click("labPlayground");
    auto* input = window.findChild<QPlainTextEdit*>("labText");
    input->clear();
    capture("empty");
    for (const auto& letter : QString("ABRACADABRA")) {
        input->insertPlainText(letter);
        capture(QString("text%1").arg(input->toPlainText().size()));
    }
    for (int i = 1; i <= 3; ++i) {
        click("byteNext");
        animate("byteTrace", QString("trace%1").arg(i));
        capture(QString("byte%1").arg(i));
    }
    auto* bits = window.findChild<QPlainTextEdit*>("labBits");
    input->setPlainText("ABBA");
    capture("abba");
    bits->setPlainText("101");
    QCOMPARE(window.findChild<QPlainTextEdit*>("labOutput")->toPlainText(), "BAB");
    capture("edited");

    window.findChild<QLineEdit*>("inputFolder")->setText(examples.path());
    const auto pick = [&](const QString& path, const QString& name) {
        QTimer::singleShot(0, &window, [&] {
            auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            QVERIFY(picker);
            auto close = qScopeGuard([picker] { picker->reject(); });
            // Keep personal folders and saved shortcuts out of the recording.
            picker->setSidebarUrls({QUrl::fromLocalFile(examples.path()), QUrl::fromLocalFile(restored.path())});
            auto* view = picker->findChild<QTreeView*>("treeView");
            QVERIFY(view);
            const auto fileIndex = [&] {
                return view->model()->match(view->model()->index(0, 0, view->rootIndex()),
                    Qt::DisplayRole, QFileInfo(path).fileName(), 1, Qt::MatchExactly).value(0);
            };
            QTRY_VERIFY(fileIndex().isValid());
            QTest::qWait(100);
            QVERIFY(picker->grab().save(folder + "/" + name + ".png"));
            auto* search = picker->findChild<QLineEdit*>("pickerSearch");
            search->setFocus();
            QTest::keyClicks(search, "station");
            QTest::qWait(100);
            QVERIFY(fileIndex().isValid());
            QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, view->visualRect(fileIndex()).center());
            QCOMPARE(picker->selectedFiles().value(0), path);
            QVERIFY(picker->grab().save(folder + "/" + name + "-filter.png"));
            close.dismiss();
            QMetaObject::invokeMethod(picker, "accept");
        });
        click(path == letter ? "openSource" : "openArchive");
    };
    click("nav0");
    click("toggleTheme");
    capture("lightStudio");
    pick(letter, "open-file");
    confirmSource();
    QTRY_VERIFY(button("buildTree")->isEnabled());
    click("buildTree");
    QTRY_VERIFY(button("encodeArchive")->isEnabled());
    capture("analyzed");
    selectFile(button("encodeArchive"), archive);
    QTRY_VERIFY(button("sendArchive")->isEnabled());
    QCOMPARE(QFileInfo(archive).size(), 830);
    capture("encoded");
    click("nav2");
    codes->sortByColumn(5, Qt::DescendingOrder);
    codes->selectRow(0);
    capture("letter-codes");
    click("nav5");
    capture("inspector");
    click("toggleTheme");
    click("nav8");
    capture("decoder");
    pick(archive, "open-archive");
    QTRY_VERIFY(button("saveRestored")->isEnabled());
    capture("restored");
    click("restoreHex");
    capture("hex");
    const auto binary = restored.filePath("station-letter.bin");
    writeFile(binary, "previous copy");
    selectOccupiedFile(button("saveDecodedBinary"), binary, true);
    QTRY_VERIFY(button("saveDecodedBinary")->isEnabled());
    QCOMPARE(entrelis::application::readPrefix(binary, 4096), entrelis::application::readPrefix(letter, 4096));
    capture("saved");
}

void StationTest::languageSelection()
{
    using namespace entrelis;
    QVERIFY(ui::StationTranslator("unknown").isEmpty());
    QCOMPARE(preferences::language(), "en");
    for (const QString locale : {"zh_CN", "bn_BD"}) {
        {
            MainWindow window;
            auto* languages = window.findChild<QComboBox*>("interfaceLanguage");
            QVERIFY(languages);
            languages->setCurrentIndex(languages->findData(locale));
        }
        QCOMPARE(preferences::language(), locale);
        ui::StationTranslator translator(preferences::language());
        QVERIFY(qApp->installTranslator(&translator));
        MainWindow window;
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.resize(1440, 874);
        window.show();
        const auto button = [&](const char* name) { return window.findChild<QPushButton*>(name); };
        const bool chinese = locale == "zh_CN";
        QCOMPARE(button("nav7")->text().trimmed(), chinese ? QStringLiteral("设置") : QStringLiteral("সেটিংস"));
        QCOMPARE(window.findChild<QComboBox*>("interfaceLanguage")->currentData().toString(), locale);
        capturePopup(&window, locale + "-studio");
        button("nav7")->click();
        capturePopup(&window, locale + "-settings");
        button("nav3")->click();
        button("labPlayground")->click();
        auto* input = window.findChild<QPlainTextEdit*>("labText");
        const QString text = QStringLiteral("বাংলা 中文 🌍 café");
        input->setPlainText(text);
        QCOMPARE(window.findChild<QPlainTextEdit*>("labOutput")->toPlainText(), text);
        QVERIFY(!input->extraSelections().isEmpty());
        QCOMPARE(input->extraSelections().first().cursor.selectedText(), QStringLiteral("বাং"));
        capturePopup(&window, locale + "-lab");
        button("nav4")->click();
        capturePopup(&window, locale + "-network");
    }
}

void StationTest::multilingualRoundTrip()
{
    using namespace entrelis::application;
    const auto text = QStringLiteral("中文 বাংলা English العربية हिन्दी 日本語 한국어 e\u0301 👩‍💻");
    const auto message = verifyReceived(archivePreview(*encodeMessage(text)));
    using View = entrelis::ui::CompressionAnalysis::View;
    entrelis::ui::CompressionAnalysis codebook(nullptr, View::Codes);
    codebook.setReport(message.report);
    auto* filter = codebook.findChild<QLineEdit*>("codeFilter");
    auto* table = codebook.findChild<QTableView*>("compressionCodeTable");
    QVERIFY(filter && table);
    for (const auto& symbol : {QStringLiteral("中"), QStringLiteral("ব"), QStringLiteral("👩")}) {
        filter->setText(symbol);
        const auto bytes = symbol.toUtf8();
        QCOMPARE(table->model()->rowCount(), bytes.size());
        for (int row = 0; row < table->model()->rowCount(); ++row) {
            QVERIFY(bytes.contains(static_cast<char>(table->model()->index(row, 1).data().toUInt())));
        }
    }
    QVERIFY(message.message);
    QCOMPARE(*message.message, text);
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto source = folder.filePath("বাংলা-中文.txt");
    const auto archive = folder.filePath("সংকুচিত-归档.huf");
    const auto restored = folder.filePath("还原-বাংলা.txt");
    const auto bytes = QByteArray(4095, 'a') + text.toUtf8();
    saveBytes(bytes, source);
    encodeFile(source, archive);
    const auto verified = verifyArchive(archive);
    QCOMPARE(QString::fromStdString(verified.report->originalName), QFileInfo(source).fileName());
    QCOMPARE(verified.preview.size(), 4096);
    QCOMPARE(utf8Preview(verified.preview, true).value(), QString(4095, 'a'));
    QVERIFY(!utf8Preview(verified.preview, false));
    QVERIFY(!utf8Preview(QByteArray::fromHex("ff0061"), true));
    QVERIFY(!utf8Preview(QByteArray::fromHex("ff6162"), true));
    saveRecovered(verified, restored);
    QCOMPARE(readPrefix(restored, bytes.size() + 1), bytes);
}

void StationTest::renderStudio()
{
    entrelis::preferences::sampleOnStartup.set(true);
    const auto folder = qEnvironmentVariable("ENTRELIS_SCREENSHOTS");
    if (folder.isEmpty()) { return; }
    MainWindow window;
    window.findChild<QPushButton*>("themeLight")->click();
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1672, 940);
    window.show();
    auto* theme = window.findChild<QPushButton*>("toggleTheme");
    QVERIFY(theme);
    const auto capture = [&](const QString& file) {
        QTest::qWait(120);
        QVERIFY(window.grab().save(folder + "/" + file + ".png"));
    };
    capture("studio");
    theme->click();
    capture("night");
    theme->click();
    window.resize(1440, 874);
    capture("desktop");
    window.resize(1280, 720);
    capture("laptop");
    window.resize(1040, 690);
    capture("small");
    for (const auto* name : {"studioFrequencies", "studioCodes"}) {
        auto* table = window.findChild<QTableView*>(name);
        const auto last = table->model()->index(table->model()->rowCount() - 1, 0);
        QVERIFY2(table->viewport()->rect().contains(table->visualRect(last)), name);
    }
    for (int i = 1; i < 8; ++i) {
        window.findChild<QPushButton*>(QStringLiteral("nav%1").arg(i))->click();
        capture(QString::number(i));
    }
    window.resize(1440, 874);
    capture("settings");
    theme->click();
    capture("settings-dark");
    theme->click();
    window.resize(1040, 690);
    window.findChild<QPushButton*>("nav0")->click();
    window.findChild<QPushButton*>("resetStation")->click();
    capture("empty");
    window.resize(1440, 874);
    window.findChild<QPushButton*>("toggleLog")->click();
    capture("log");
    window.findChild<QPushButton*>("toggleLog")->click();
    window.findChild<QPushButton*>("nav8")->click();
    capture("decompression");
    dropArchive(window, QFINDTESTDATA("../../examples/output/station-letter.huf"));
    QTRY_VERIFY(window.findChild<QPushButton*>("saveRestored")->isEnabled());
    capture("restored");
    theme->click();
    capture("restored-dark");
    window.resize(1040, 690);
    capture("restored-small");
    window.findChild<QPushButton*>("inspectArchiveCodes")->click();
    capture("archive-codes");

    theme->click();
    MainWindow peer;
    peer.setAttribute(Qt::WA_DontShowOnScreen);
    peer.show();
    connectStations(window, peer);
    window.findChild<QPushButton*>("nav4")->click();
    const auto say = [](MainWindow& from, MainWindow& to, const QString& text) {
        from.findChild<QLineEdit*>("messageInput")->setText(text);
        from.findChild<QPushButton*>("sendMessage")->click();
        QTRY_VERIFY(to.findChild<QTextEdit*>("conversation")->toPlainText().contains(text));
        QTRY_VERIFY(from.findChild<QLineEdit*>("messageInput")->text().isEmpty());
    };
    for (auto* station : {&window, &peer}) { station->findChild<QLineEdit*>("sharedPassword")->setText("north bridge at noon"); }
    dropArchive(peer, QFINDTESTDATA("../../examples/output/station-letter.huf"));
    auto* send = peer.findChild<QPushButton*>("sendArchive");
    QTRY_VERIFY(send->isEnabled());
    send->click();
    QTRY_VERIFY(window.findChild<QPushButton*>("saveReceivedBinary")->isEnabled());
    say(window, peer, "The bridge is open and the train is on time.");
    say(peer, window, "Understood. Two carts are on the way to the bridge.");
    capture("network-small");
    window.resize(1440, 874);
    capture("network-demo");
    window.resize(1672, 940);
    capture("network");
    theme->click();
    capture("network-dark");
}

void StationTest::lightPaletteReturnsAfterSwitchingThemes()
{
    entrelis::preferences::sampleOnStartup.set(true);
    MainWindow window;
    window.findChild<QPushButton*>("themeLight")->click();
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    auto* tree = window.findChild<QGraphicsView*>("studioTree");
    auto* codes = window.findChild<QTableView*>("studioCodes");
    auto* toggle = window.findChild<QPushButton*>("toggleTheme");
    QVERIFY(tree && codes && toggle);
    const auto codeColor = [codes] {
        return codes->model()->index(0, 2).data(Qt::ForegroundRole).value<QColor>();
    };
    for (int pass = 0; pass < 2; ++pass) {
        QVERIFY(!window.property("stationDark").toBool());
        QCOMPARE(codeColor(), QColor("#0C7A5C"));
        QSet<QRgb> fills;
        QSet<QRgb> bits;
        for (auto* item : tree->scene()->items()) {
            if (auto* node = qgraphicsitem_cast<QGraphicsPathItem*>(item)) {
                const auto brush = node->brush();
                if (const auto* gradient = brush.gradient()) {
                    for (const auto& stop : gradient->stops()) { fills.insert(stop.second.rgb()); }
                }
            } else if (auto* label = qgraphicsitem_cast<QGraphicsSimpleTextItem*>(item)) {
                if (label->text() == "0" || label->text() == "1") { bits.insert(label->brush().color().rgb()); }
            }
        }
        for (const auto* color : {"#C6E0EA", "#CFEBDA", "#0A4638"}) {
            QVERIFY2(fills.contains(QColor(color).rgb()), color);
        }
        QCOMPARE(bits, QSet<QRgb>{QColor("#5E7267").rgb()});
        if (pass == 0) {
            toggle->click();
            QVERIFY(window.property("stationDark").toBool());
            QCOMPARE(codeColor(), QColor("#83f4c6"));
            toggle->click();
        }
    }
}

void StationTest::studioRowsAlignAcrossThemesAndSizes()
{
    entrelis::preferences::sampleOnStartup.set(true);
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    auto* counts = window.findChild<QTableView*>("studioFrequencies");
    auto* codes = window.findChild<QTableView*>("studioCodes");
    auto* theme = window.findChild<QPushButton*>("toggleTheme");
    QVERIFY(counts && codes && theme);
    QCOMPARE(counts->model()->rowCount(), 6);
    QCOMPARE(counts->model()->index(0, 2).data().toULongLong(), 250ull);
    QCOMPARE(codes->model()->rowCount(), counts->model()->rowCount());
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto size : {QSize(1440, 874), QSize(1280, 720), QSize(1040, 690)}) {
            window.resize(size);
            QCoreApplication::processEvents();
            QCOMPARE(counts->viewport()->mapTo(&window, QPoint()).y(), codes->viewport()->mapTo(&window, QPoint()).y());
            for (int row = 0; row < counts->model()->rowCount(); ++row) {
                QCOMPARE(counts->model()->index(row, 1).data(), codes->model()->index(row, 1).data());
                QCOMPARE(counts->rowHeight(row), codes->rowHeight(row));
            }
        }
        theme->click();
    }
}

void StationTest::collapsingLogMakesRoomForEveryView()
{
    MainWindow window;
    window.show();
    auto* pages = window.findChild<QStackedWidget*>();
    auto* toggle = window.findChild<QPushButton*>("toggleLog");
    auto* log = window.findChild<QPlainTextEdit*>("operationLog");
    QVERIFY(pages && toggle && log);
    QVERIFY(!log->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QTest::mouseClick(toggle, Qt::LeftButton);
    QVERIFY(log->isVisible());
    QTest::mouseClick(toggle, Qt::LeftButton);
    QVERIFY(!log->isVisible());
    QVERIFY(!toggle->hasFocus());
    toggle->setFocus(Qt::TabFocusReason);
    QTest::keyClick(toggle, Qt::Key_Space);
    QVERIFY(toggle->hasFocus());
    QVERIFY(log->isVisible());
    for (const auto size : {QSize(1250, 760), QSize(1040, 690)}) {
        window.resize(size);
        QTRY_COMPARE(window.size(), size);
        for (int i = 0; i < pages->count(); ++i) {
            auto* nav = window.findChild<QPushButton*>(QStringLiteral("nav%1").arg(i));
            QVERIFY(nav);
            nav->click();
            QVERIFY(log->isVisible());
            const auto expandedHeight = settledHeight(pages);
            toggle->click();
            QVERIFY(!log->isVisible());
            QTRY_VERIFY(pages->height() > expandedHeight);
            QVERIFY(window.centralWidget()->rect().contains(pages->mapTo(window.centralWidget(), pages->rect().bottomRight())));
            toggle->click();
            QTRY_VERIFY(log->isVisible());
            QTRY_COMPARE(pages->height(), expandedHeight);
        }
    }
}

void StationTest::exchangesEnglishFilesInBothDirections()
{
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    MainWindow north, south;
    const auto letter = QFINDTESTDATA("../../examples/input/station-letter.txt");
    const auto chapter = QFINDTESTDATA("../../examples/input/alice-chapter-1.txt");
    const auto prepare = [&](MainWindow& station, const QString& source, const QString& archive) {
        QVERIFY(!source.isEmpty());
        station.show();
        selectFile(station.findChild<QPushButton*>("openSource"), source);
        confirmSource();
        auto* build = station.findChild<QPushButton*>("buildTree");
        QTRY_VERIFY(build->isEnabled());
        build->click();
        auto* encode = station.findChild<QPushButton*>("encodeArchive");
        QTRY_VERIFY(encode->isEnabled());
        selectFile(encode, folder.filePath(archive));
        QTRY_VERIFY(station.findChild<QPushButton*>("sendArchive")->isEnabled());
    };
    prepare(north, letter, "north.huf");
    prepare(south, chapter, "south.huf");
    connectStations(north, south);
    for (auto* station : {&north, &south}) {
        station->findChild<QPushButton*>("testPeer")->click();
        QTRY_VERIFY(station->findChild<QLabel*>("transferOutcome")->text().contains("reachable"));
        QCOMPARE(station->findChild<QLabel*>("verifiedSends")->text(), QStringLiteral("0"));
    }
    // Start both sends before processing either station's completion events.
    north.findChild<QPushButton*>("sendArchive")->click();
    south.findChild<QPushButton*>("sendArchive")->click();
    const auto checkReceipt = [&](MainWindow& station, const QString& original, const QString& name) {
        QTRY_COMPARE(station.findChild<QLabel*>("verifiedSends")->text(), QStringLiteral("1"));
        QTRY_COMPARE(station.findChild<QLabel*>("verifiedReceipts")->text(), QStringLiteral("1"));
        const auto* written = station.findChild<QProgressBar*>("archiveWritten");
        const auto* received = station.findChild<QProgressBar*>("archiveReceived");
        QCOMPARE(written->value(), QFileInfo(folder.filePath(&station == &north ? "north.huf" : "south.huf")).size());
        QCOMPARE(received->value(), QFileInfo(folder.filePath(&station == &north ? "south.huf" : "north.huf")).size());
        const auto output = folder.filePath(name);
        auto* save = station.findChild<QPushButton*>("decodeReceived");
        QTRY_VERIFY(save->isEnabled());
        selectFile(save, output);
        QTRY_VERIFY(QFile::exists(output));
        QFile expected(original), actual(output);
        QVERIFY(expected.open(QIODevice::ReadOnly));
        QVERIFY(actual.open(QIODevice::ReadOnly));
        QCOMPARE(actual.readAll(), expected.readAll());
        auto* binary = station.findChild<QPushButton*>("saveReceivedBinary");
        QTRY_VERIFY(binary->isEnabled());
        const auto bytes = output + ".bin";
        writeFile(bytes, "old");
        selectOccupiedFile(binary, bytes, true);
        QTRY_VERIFY(binary->isEnabled());
        QVERIFY(expected.seek(0));
        QCOMPARE(entrelis::application::readPrefix(bytes, expected.size() + 1), expected.readAll());
    };
    checkReceipt(north, chapter, "received-at-north.txt");
    checkReceipt(south, letter, "received-at-south.txt");
}

void StationTest::buildsBeforeWritingAndRoundTripsAcrossTwoStations()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto input = directory.filePath("input.txt");
    const auto archive = directory.filePath("encoded.huf");
    const auto recovered = directory.filePath("recovered.txt");
    const QByteArray original("aaa\0\xff", 5);
    writeFile(input, original);

    MainWindow sender;
    MainWindow receiver;
    sender.show();
    receiver.show();
    auto* pages = sender.findChild<QStackedWidget*>();
    QVERIFY(pages);
    QCOMPARE(pages->count(), 9);
    for (int i = 0; i < pages->count(); ++i) {
        auto* nav = sender.findChild<QPushButton*>(QStringLiteral("nav%1").arg(i));
        QVERIFY(nav);
        nav->click();
        QCOMPARE(pages->currentIndex(), i);
        QVERIFY(nav->isChecked());
    }
    selectFile(sender.findChild<QPushButton*>("openSource"), input);
    confirmSource();
    auto* build = sender.findChild<QPushButton*>("buildTree");
    auto* encode = sender.findChild<QPushButton*>("encodeArchive");
    QVERIFY(build && encode);
    QTRY_VERIFY(build->isEnabled());
    QVERIFY(!encode->isEnabled());
    build->click();
    QTRY_VERIFY(encode->isEnabled());
    QVERIFY(!QFile::exists(archive));
    auto* table = sender.findChild<QTableView*>("compressionCodeTable");
    auto* tree = sender.findChild<QGraphicsView*>();
    QVERIFY(table && tree);
    QCOMPARE(table->model()->rowCount(), 3);
    QCOMPARE(table->model()->index(0, 3).data().toString(), QStringLiteral("0"));
    QCOMPARE(table->model()->index(0, 5).data().toULongLong(), 3ull);
    QVERIFY(!tree->scene()->items().isEmpty());
    selectFile(encode, archive);
    QTRY_VERIFY(QFile::exists(archive));
    auto* send = sender.findChild<QPushButton*>("sendArchive");
    auto* listen = receiver.findChild<QPushButton*>("listenForArchive");
    auto* senderPort = sender.findChild<QSpinBox*>("peerPort");
    auto* receiverPort = receiver.findChild<QSpinBox*>("listenPort");
    auto* bound = receiver.findChild<QLabel*>("boundPort");
    auto* decode = receiver.findChild<QPushButton*>("decodeReceived");
    auto* outcome = sender.findChild<QLabel*>("transferOutcome");
    QVERIFY(send && listen && senderPort && receiverPort && bound && decode && outcome);
    QTRY_VERIFY(send->isEnabled());
    auto* payload = sender.findChild<QPlainTextEdit*>("compressionPayloadPreview");
    QVERIFY(payload);
    QCOMPARE(payload->toPlainText(), QStringLiteral("0001011"));
    receiverPort->setValue(0);
    listen->click();
    QVERIFY(bound->text().toUShort() != 0);
    senderPort->setValue(bound->text().toUShort());
    send->click();
    QTRY_VERIFY(decode->isEnabled());
    QTRY_VERIFY(outcome->text().contains("verified", Qt::CaseInsensitive));
    auto* sends = sender.findChild<QLabel*>("verifiedSends");
    auto* receipts = receiver.findChild<QLabel*>("verifiedReceipts");
    QVERIFY(sends && receipts);
    QCOMPARE(sends->text(), QStringLiteral("1"));
    QCOMPARE(receipts->text(), QStringLiteral("1"));
    const auto savedArchive = directory.filePath("received.huf");
    selectFile(receiver.findChild<QPushButton*>("saveReceived"), savedArchive);
    QTRY_VERIFY(decode->isEnabled());
    QFile transmitted(archive);
    QFile saved(savedArchive);
    QVERIFY(transmitted.open(QIODevice::ReadOnly));
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), transmitted.readAll());
    transmitted.close();
    receiver.findChild<QPushButton*>("inspectReceived")->click();
    QCOMPARE(receiver.findChild<QPlainTextEdit*>("studioBits")->toPlainText(), QStringLiteral("0001011"));
    selectFile(decode, recovered);
    QTRY_VERIFY(QFile::exists(recovered));
    QFile result(recovered);
    QVERIFY(result.open(QIODevice::ReadOnly));
    QCOMPARE(result.readAll(), original);

    const auto local = directory.filePath("local.txt");
    selectFile(sender.findChild<QPushButton*>("decodeArchive"), local);
    QTRY_VERIFY(QFile::exists(local));
    QFile localResult(local);
    QVERIFY(localResult.open(QIODevice::ReadOnly));
    QCOMPARE(localResult.readAll(), original);

    writeFile(archive, QByteArray(290, 'x'));
    QTRY_VERIFY(send->isEnabled());
    send->click();
    QTRY_VERIFY(outcome->text().contains("rejected", Qt::CaseInsensitive));
    QCOMPARE(sends->text(), QStringLiteral("1"));
    QCOMPARE(receipts->text(), QStringLiteral("1"));
    sender.findChild<QPushButton*>("resetStation")->click();
    QCOMPARE(sends->text(), QStringLiteral("0"));
}

void StationTest::reopensEnglishArchiveAndInspectsTheStoredCodebook()
{
    entrelis::preferences::sampleOnStartup.set(true);
    QTemporaryDir folder;
    const auto path = folder.filePath("book.huf");
    const auto recovered = folder.filePath("read.txt");
    MainWindow station;
    station.show();
    const auto sample = station.findChild<QPlainTextEdit*>("sourcePreview")->toPlainText().toUtf8();
    const auto expected = station.findChild<QPlainTextEdit*>("studioBits")->toPlainText();
    QVERIFY(!expected.isEmpty());
    auto* codes = station.findChild<QTableView*>("studioCodes");
    QCOMPARE(codes->model()->rowCount(), 6);
    auto* tree = station.findChild<QGraphicsView*>("studioTree");
    QVERIFY(tree);
    const auto row = codes->model()->index(2, 1);
    codes->scrollTo(row);
    QTRY_VERIFY(codes->viewport()->rect().contains(codes->visualRect(row).center()));
    QTest::mouseClick(codes->viewport(), Qt::LeftButton, {},
        codes->visualRect(row).center());
    QCOMPARE(tree->scene()->selectedItems().size(), 1);
    const auto selected = tree->scene()->selectedItems().front()->data(1);
    auto* filter = station.findChild<QLineEdit*>("codeFilter");
    QVERIFY(filter);
    filter->setText("0x41");
    for (int i = 0; i < 2; ++i) {
        station.findChild<QPushButton*>("toggleTheme")->click();
        QCOMPARE(filter->text(), QStringLiteral("0x41"));
        QCOMPARE(tree->scene()->selectedItems().size(), 1);
        QCOMPARE(tree->scene()->selectedItems().front()->data(1), selected);
    }
    selectFile(station.findChild<QPushButton*>("encodeArchive"), path);
    auto* decode = station.findChild<QPushButton*>("decodeArchive");
    QTRY_VERIFY(decode->isEnabled());
    station.findChild<QPushButton*>("resetStation")->click();
    QCOMPARE(codes->model()->rowCount(), 0);
    selectFile(station.findChild<QPushButton*>("openArchive"), path);
    QTRY_VERIFY(decode->isEnabled());
    QCOMPARE(codes->model()->rowCount(), 6);
    QCOMPARE(station.findChild<QPlainTextEdit*>("studioBits")->toPlainText(), expected);
    station.findChild<QPushButton*>("inspectArchiveCodes")->click();
    auto* restored = station.findChild<QTableView*>("compressionCodeTable");
    QVERIFY(restored->isVisible());
    QCOMPARE(restored->model()->rowCount(), 6);
    QVERIFY(station.findChild<QPlainTextEdit*>("studioHex")->toPlainText().contains("45 4E 54 52"));
    selectFile(decode, recovered);
    QTRY_VERIFY(decode->isEnabled());
    QFile output(recovered);
    QVERIFY(output.open(QIODevice::ReadOnly));
    QCOMPARE(output.readAll(), sample);
}

void StationTest::rejectsInvalidArchiveWithoutExposingItForDecode()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto archive = directory.filePath("invalid.huf");
    writeFile(archive, QByteArray(290, 'x'));
    MainWindow window;
    window.show();
    auto* open = window.findChild<QPushButton*>("openArchive");
    auto* decode = window.findChild<QPushButton*>("decodeArchive");
    auto* status = window.findChild<QLabel*>("stationStatus");
    QVERIFY(open && decode && status);
    selectFile(open, archive);
    QTRY_VERIFY(status->text().contains("failed", Qt::CaseInsensitive));
    QVERIFY(decode->isEnabled());
    QVERIFY(!window.findChild<QPushButton*>("saveRestored")->isEnabled());
    QVERIFY(window.findChild<QPlainTextEdit*>("restoredFilePreview")->toPlainText().isEmpty());
}

void StationTest::decompressesStandaloneArchiveFromToolbar()
{
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto archive = folder.filePath("letter.huf");
    const auto restored = folder.filePath("letter-restored.txt");
    QVERIFY(QFile::copy(QFINDTESTDATA("../../examples/output/station-letter.huf"), archive));
    MainWindow window;
    window.show();
    auto* direct = window.findChild<QPushButton*>("decodeArchive");
    QVERIFY(direct && direct->isEnabled() && direct->isVisible());
    QTimer save;
    connect(&save, &QTimer::timeout, &window, [&] {
        auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (!dialog || dialog->acceptMode() != QFileDialog::AcceptSave) { return; }
        save.stop();
        dialog->selectFile(restored);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    save.start(20);
    selectFile(direct, archive);
    QTRY_VERIFY(QFile::exists(restored));
    QTRY_VERIFY(window.findChild<QPushButton*>("saveRestored")->isEnabled());
    QCOMPARE(window.findChild<QStackedWidget*>()->currentIndex(), 8);
    QFile original(QFINDTESTDATA("../../examples/input/station-letter.txt"));
    QFile output(restored);
    QVERIFY(original.open(QIODevice::ReadOnly) && output.open(QIODevice::ReadOnly));
    const auto data = output.readAll();
    QCOMPARE(data, original.readAll());
    QCOMPARE(window.findChild<QPlainTextEdit*>("restoredFilePreview")->toPlainText().toUtf8(), data);
    QVERIFY(window.findChild<QLabel*>("restoredFileLocation")->text().contains("letter-restored.txt"));
    window.findChild<QPushButton*>("inspectDecompressed")->click();
    QCOMPARE(window.findChild<QStackedWidget*>()->currentIndex(), 3);
}

void StationTest::startsOnDecompressionAndKeepsTheLastVerifiedFile()
{
    {
        MainWindow setup;
        auto* start = setup.findChild<QComboBox*>("startupPage");
        start->setCurrentIndex(start->findData(8));
    }
    MainWindow window;
    window.show();
    QCOMPARE(window.findChild<QStackedWidget*>()->currentIndex(), 8);
    auto* choose = window.findChild<QPushButton*>("chooseArchive");
    auto* save = window.findChild<QPushButton*>("saveRestored");
    auto* preview = window.findChild<QPlainTextEdit*>("restoredFilePreview");
    QVERIFY(choose->isVisible() && !save->isEnabled());
    QVERIFY(!window.findChild<QLabel*>("stationStatus")->isVisible());
    selectFile(choose, QFINDTESTDATA("../../examples/output/station-letter.huf"));
    QTRY_VERIFY(save->isEnabled());
    const auto text = preview->toPlainText();
    QVERIFY(!text.isEmpty());
    window.findChild<QPushButton*>("restoreHex")->click();
    QVERIFY(preview->toPlainText().startsWith("00000000"));
    QTemporaryDir folder;
    const auto invalid = folder.filePath("truncated.huf");
    writeFile(invalid, "ENTR");
    selectFile(window.findChild<QPushButton*>("replaceArchive"), invalid);
    QTRY_VERIFY(save->isEnabled());
    QVERIFY(window.findChild<QLabel*>("decodeMessage")->text().contains("previous archive"));
    const auto output = folder.filePath("verified.txt");
    selectFile(save, output);
    QTRY_VERIFY(save->isEnabled());
    QFile saved(output);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), text.toUtf8());
}

void StationTest::cancelsDirectSaveAndRetriesWithoutOverwrite()
{
    QTemporaryDir folder;
    const auto archive = folder.filePath("empty.huf");
    const auto source = folder.filePath("empty.txt");
    const auto occupied = folder.filePath("occupied.txt");
    const auto destination = folder.filePath("restored.txt");
    writeFile(source, {});
    writeFile(occupied, "preserve");
    entrelis::application::encodeFile(source, archive);
    MainWindow window;
    window.show();
    window.findChild<QPushButton*>("resetStation")->click();
    auto* restore = window.findChild<QPushButton*>("saveRestored");
    auto* shortcut = window.findChild<QAction*>("decodeArchive");
    QCOMPARE(shortcut->shortcut(), QKeySequence("Ctrl+D"));
    QVERIFY(shortcut->isEnabled() && !restore->isEnabled());
    QTimer cancel;
    connect(&cancel, &QTimer::timeout, &window, [&] {
        auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (dialog && dialog->acceptMode() == QFileDialog::AcceptSave) {
            cancel.stop();
            dialog->reject();
        }
    });
    cancel.start(20);
    QTimer::singleShot(0, &window, [&] {
        auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->selectFile(archive);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    shortcut->trigger();
    QTRY_VERIFY(!cancel.isActive());
    QVERIFY(restore->isEnabled());
    QVERIFY(!QFile::exists(destination));
    selectOccupiedFile(restore, occupied, false);
    QTRY_VERIFY(restore->isEnabled());
    QVERIFY(window.findChild<QLabel*>("decodeMessage")->text().contains("verified"));
    QFile unchanged(occupied);
    QVERIFY(unchanged.open(QIODevice::ReadOnly));
    QCOMPARE(unchanged.readAll(), QByteArray("preserve"));
    unchanged.close();
    selectOccupiedFile(restore, occupied, true);
    QTRY_VERIFY(restore->isEnabled());
    QVERIFY(QFileInfo::exists(occupied));
    QCOMPARE(QFileInfo(occupied).size(), 0);
    selectFile(restore, destination);
    QTRY_VERIFY(QFile::exists(destination));
    QCOMPARE(QFileInfo(destination).size(), 0);
}

void StationTest::replacesArchivesAndTablesOnlyAfterConfirmation()
{
    entrelis::preferences::sampleOnStartup.set(true);
    using namespace entrelis::application;
    QTemporaryDir folder;
    const auto archive = folder.filePath("sample.huf");
    const auto table = folder.filePath("sample.tbl");
    writeFile(archive, "old");
    writeFile(table, "old");
    MainWindow window;
    window.show();
    auto* encode = window.findChild<QPushButton*>("encodeArchive");
    selectOccupiedFile(encode, archive, false);
    QCOMPARE(readPrefix(archive, 100), "old");
    window.findChild<QPushButton*>("toggleTheme")->click();
    selectOccupiedFile(encode, archive, true);
    QTRY_VERIFY(encode->isEnabled());
    QCOMPARE(verifyArchive(archive).preview, sampleText());
    auto* exportTable = window.findChild<QPushButton*>("exportCodeTable");
    selectOccupiedFile(exportTable, table, true);
    QTRY_VERIFY(exportTable->isEnabled());
    QVERIFY(readPrefix(table, 100).startsWith("byte\tfrequency\tlength"));
    auto* binary = window.findChild<QPushButton*>("saveDecodedBinary");
    const auto output = folder.filePath("sample-decoded.bin");
    selectFile(binary, output);
    QTRY_VERIFY(binary->isEnabled());
    QCOMPARE(readPrefix(output, 1000), sampleText());
    selectOccupiedFile(binary, archive, true);
    QTRY_VERIFY(binary->isEnabled());
    QVERIFY(window.findChild<QLabel*>("decodeMessage")->text().contains("Could not save"));
    QCOMPARE(verifyArchive(archive).preview, sampleText());
}

void StationTest::dropsBinaryArchiveAndRejectsDamagedCopy()
{
    QTemporaryDir folder;
    const auto archive = folder.filePath("data.huf");
    const auto source = folder.filePath("data.bin");
    const auto recovered = folder.filePath("restored.bin");
    QByteArray data;
    for (int i = 0; i < 256; ++i) { data.append(char(i)); }
    data = data.repeated(300);
    writeFile(source, data);
    entrelis::application::encodeFile(source, archive);
    MainWindow window;
    window.show();
    window.findChild<QPushButton*>("nav8")->click();
    auto* save = window.findChild<QPushButton*>("saveRestored");
    dropArchive(window, archive);
    QTRY_VERIFY(save->isEnabled());
    QVERIFY(window.findChild<QPushButton*>("restoreHex")->isChecked());
    QVERIFY(window.findChild<QPlainTextEdit*>("restoredFilePreview")->toPlainText().contains("00 01 02 03"));
    QVERIFY(window.findChild<QLabel*>("restoredFileLocation")->text().contains("data.bin"));
    auto* binary = window.findChild<QPushButton*>("saveDecodedBinary");
    const auto output = folder.filePath("full.bin");
    auto* visible = window.findChild<QPushButton*>("saveDecodedBits");
    auto* bitsMode = window.findChild<QPushButton*>("restoreBits");
    QVERIFY(visible && bitsMode);
    bitsMode->click();
    QVERIFY(window.findChild<QPlainTextEdit*>("restoredFilePreview")->toPlainText().startsWith("00000000 00000001"));
    const auto textPath = folder.filePath("full-bits.txt");
    selectFile(visible, textPath);
    QTRY_VERIFY(visible->isEnabled());
    QByteArray expected;
    for (qsizetype i = 0; i < data.size(); ++i) {
        if (i) { expected += (i % 8 ? ' ' : '\n'); }
        expected += QByteArray::number(i % 256, 2).rightJustified(8, '0');
    }
    QCOMPARE(entrelis::application::readPrefix(textPath, expected.size() + 1), expected);
    writeFile(output, "preserve");
    selectOccupiedFile(binary, output, false);
    QCOMPARE(entrelis::application::readPrefix(output, data.size()), "preserve");
    selectOccupiedFile(binary, output, true);
    QTRY_VERIFY(binary->isEnabled());
    QCOMPARE(entrelis::application::readPrefix(output, data.size() + 1), data);
    selectFile(save, recovered);
    QTRY_VERIFY(save->isEnabled());
    QFile check(recovered);
    QVERIFY(check.open(QIODevice::ReadOnly));
    QCOMPARE(check.readAll(), data);

    QFile encoded(archive);
    QVERIFY(encoded.open(QIODevice::ReadOnly));
    auto damaged = encoded.readAll();
    damaged[24] = char(damaged[24] ^ 1);
    const auto corrupt = folder.filePath("damaged.huf");
    writeFile(corrupt, damaged);
    window.findChild<QPushButton*>("resetStation")->click();
    selectFile(window.findChild<QPushButton*>("decodeArchive"), corrupt);
    QTRY_VERIFY(window.findChild<QLabel*>("decodeMessage")->text().contains("CRC32 mismatch"));
    QVERIFY(!save->isEnabled());
    QVERIFY(!binary->isEnabled());
    QVERIFY(window.findChild<QPlainTextEdit*>("restoredFilePreview")->toPlainText().isEmpty());
}

void StationTest::sampleUsesTheRealCodec()
{
    MainWindow window;
    window.show();
    auto* sample = window.findChild<QPushButton*>("loadSample");
    auto* source = window.findChild<QPlainTextEdit*>("sourcePreview");
    auto* build = window.findChild<QPushButton*>("buildTree");
    auto* encode = window.findChild<QPushButton*>("encodeArchive");
    QVERIFY(sample && source && build && encode);
    sample->click();
    QTRY_VERIFY(build->isEnabled());
    QVERIFY(!source->toPlainText().isEmpty());
    build->click();
    QTRY_VERIFY(encode->isEnabled());
}

void StationTest::remembersPreferencesWithoutChangingTheOpenSession()
{
    entrelis::preferences::sampleOnStartup.set(true);
    {
        MainWindow window;
        window.show();
        auto* sample = window.findChild<QCheckBox*>("startupSample");
        auto* log = window.findChild<QCheckBox*>("startupLog");
        auto* dark = window.findChild<QPushButton*>("themeDark");
        auto* change = window.findChild<QLabel*>("archiveChange");
        QVERIFY(sample && log && dark && change);
        // 600 source bytes become a 175-byte payload and a 52-byte header.
        QVERIFY(change->text().contains("62.17%"));
        sample->setChecked(false);
        log->setChecked(true);
        dark->click();
        QVERIFY(window.property("stationDark").toBool());
        QVERIFY(!window.findChild<QPlainTextEdit*>("operationLog")->isVisible());
        QCOMPARE(window.findChild<QTableView*>("studioCodes")->model()->rowCount(), 6);
    }
    MainWindow reopened;
    reopened.show();
    QVERIFY(reopened.property("stationDark").toBool());
    QVERIFY(reopened.findChild<QPlainTextEdit*>("operationLog")->isVisible());
    QCOMPARE(reopened.findChild<QTableView*>("studioCodes")->model()->rowCount(), 0);
    QVERIFY(!reopened.findChild<QPushButton*>("encodeArchive")->isEnabled());
}

void StationTest::filtersFilesInThemedOpenDialogs()
{
    // The picker must request the Qt browser itself, as it does outside the test suite.
    qApp->setAttribute(Qt::AA_DontUseNativeDialogs, false);
    const auto restore = qScopeGuard([] { qApp->setAttribute(Qt::AA_DontUseNativeDialogs); });
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    QVERIFY(QDir(folder.path()).mkdir("Examples"));
    writeFile(folder.filePath("station-letter.txt"), "English text");
    writeFile(folder.filePath("station-letter.huf"), "archive");
    writeFile(folder.filePath("telegram.bin"), "binary");
    writeFile(folder.filePath("telegram.huf"), "archive");
    MainWindow window;
    window.show();
    window.findChild<QLineEdit*>("inputFolder")->setText(folder.path());
    for (bool archive : {false, true}) {
        const bool dark = entrelis::ui::darkTheme(window);
        QTimer::singleShot(0, &window, [&] {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog] { dialog->reject(); });
            QVERIFY(dialog->testOption(QFileDialog::DontUseNativeDialog));
            QCOMPARE(dialog->fileMode(), QFileDialog::ExistingFile);
            QCOMPARE(dialog->selectedNameFilter().contains("*.huf"), archive);
            auto* search = dialog->findChild<QLineEdit*>("pickerSearch");
            auto* view = dialog->findChild<QTreeView*>("treeView");
            QVERIFY(search && view && view->isVisible());
            const auto names = [&] {
                QStringList files;
                for (int i = 0; i < view->model()->rowCount(view->rootIndex()); ++i) {
                    files << view->model()->index(i, 0, view->rootIndex()).data().toString();
                }
                return files;
            };
            QTRY_VERIFY(names().contains("telegram.huf"));
            auto* buttons = dialog->findChild<QDialogButtonBox*>();
            QVERIFY(buttons);
            auto* open = buttons->button(QDialogButtonBox::Open);
            QVERIFY(open && !open->isEnabled());
            const auto index = view->model()->index(names().indexOf("telegram.huf"), 0, view->rootIndex());
            QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, view->visualRect(index).center());
            QVERIFY(open->isEnabled());
            capturePopup(dialog, dark ? "picker-dark" : "picker-light");
            QCOMPARE(dialog->grab().toImage().pixelColor(3, 100), QColor(dark ? "#080f19" : "#F2F5F0"));
            const auto list = view->viewport()->grab().toImage();
            QCOMPARE(list.pixelColor(8, list.height() - 8), QColor(dark ? "#142331" : "#ffffff"));
            QTest::keyClick(dialog, Qt::Key_F, Qt::ControlModifier);
            QTRY_VERIFY(search->hasFocus());
            QTest::keyClicks(search, "LETTER");
            QVERIFY(!open->isEnabled());
            QVERIFY(names().contains("Examples"));
            QVERIFY(names().contains("station-letter.huf"));
            QVERIFY(!names().contains("telegram.huf"));
            QCOMPARE(QDir(folder.path()), dialog->directory());
            search->clear();
            QVERIFY(names().contains("telegram.huf"));
            QTest::keyClicks(search, "no match");
            const auto subfolder = view->model()->index(names().indexOf("Examples"), 0, view->rootIndex());
            QVERIFY(subfolder.isValid());
            view->setCurrentIndex(subfolder);
            QTest::keyClick(view, Qt::Key_Return);
            QTRY_COMPARE(dialog->directory(), QDir(folder.filePath("Examples")));
            QVERIFY(search->text().isEmpty());
        });
        window.findChild<QPushButton*>(archive ? "openArchive" : "openSource")->click();
        window.findChild<QPushButton*>("toggleTheme")->click();
    }
}

void StationTest::waitsForManualTextLoad()
{
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto path = folder.filePath("letter.TXT");
    writeFile(path, "before confirmation");
    MainWindow window;
    window.show();
    auto* preview = window.findChild<QPlainTextEdit*>("sourcePreview");
    const auto previous = preview->toPlainText();
    window.findChild<QCheckBox*>("autoBuild")->setChecked(true);
    selectFile(window.findChild<QPushButton*>("openSource"), path);
    auto* prompt = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    QVERIFY(prompt);
    QCOMPARE(prompt->objectName(), "confirmLoad");
    QCOMPARE(preview->toPlainText(), previous);
    QTest::keyClick(prompt, Qt::Key_Escape);
    QCOMPARE(preview->toPlainText(), previous);
    dropArchive(window, path);
    QCOMPARE(preview->toPlainText(), previous);
    writeFile(path, "ABBA");
    confirmSource();
    QTRY_COMPARE(preview->toPlainText(), QStringLiteral("ABBA"));
    QTRY_COMPARE(window.findChild<QTableView*>("studioCodes")->model()->rowCount(), 2);
    QVERIFY(!window.findChild<QPushButton*>("sendArchive")->isEnabled());
}

void StationTest::editsFullSourceBeforeEncoding()
{
    using namespace entrelis::application;
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto path = folder.filePath("letter.txt");
    const auto archive = folder.filePath("letter.huf");
    const auto original = QByteArray("\xef\xbb\xbf") + QByteArray(5000, 'A') + "\r\nend";
    writeFile(path, original);
    MainWindow window;
    window.show();
    const auto button = [&](const char* id) { return window.findChild<QPushButton*>(id); };
    auto* edit = button("editSource");
    QVERIFY(edit && !edit->isEnabled());
    window.findChild<QCheckBox*>("autoBuild")->setChecked(false);
    selectFile(button("openSource"), path);
    confirmSource();
    QTRY_VERIFY(edit->isEnabled());
    edit->click();
    QTRY_VERIFY(QApplication::activeModalWidget());
    auto* dialog = QApplication::activeModalWidget();
    auto* input = dialog->findChild<QPlainTextEdit*>("sourceText");
    QVERIFY(input);
    QCOMPARE(input->toPlainText(), QString(5000, 'A') + "\nend");
    auto* apply = dialog->findChild<QPushButton*>("applyEdit");
    QVERIFY(!apply->isEnabled());
    input->moveCursor(QTextCursor::End);
    const auto extra = QStringLiteral("\n中文 বাংলা");
    input->insertPlainText(extra);
    QVERIFY(apply->isEnabled());
    capturePopup(dialog, "source-editor");
    apply->click();
    QTRY_VERIFY(button("encodeArchive")->isEnabled());
    selectFile(button("encodeArchive"), archive);
    QTRY_VERIFY(button("sendArchive")->isEnabled());
    const auto expected = original + QByteArray("\r\n") + extra.mid(1).toUtf8();
    const auto verified = verifyArchive(archive);
    QCOMPARE(readPrefix(verified.recoveredPath, expected.size() + 1), expected);
    QCOMPARE(readPrefix(path, original.size() + 1), original);
    edit->click();
    QTRY_VERIFY(QApplication::activeModalWidget());
    dialog = QApplication::activeModalWidget();
    input = dialog->findChild<QPlainTextEdit*>("sourceText");
    QVERIFY(input->toPlainText().endsWith(extra));
    input->clear();
    dialog->findChild<QPushButton*>("cancelEdit")->click();
    QVERIFY(button("sendArchive")->isEnabled());
    edit->click();
    QTRY_VERIFY(QApplication::activeModalWidget());
    dialog = QApplication::activeModalWidget();
    input = dialog->findChild<QPlainTextEdit*>("sourceText");
    QVERIFY(input->toPlainText().endsWith(extra));
    input->selectAll();
    input->insertPlainText("ABBA");
    dialog->findChild<QPushButton*>("applyEdit")->click();
    QTRY_VERIFY(button("encodeArchive")->isEnabled());
    QVERIFY(!button("sendArchive")->isEnabled());
    QCOMPARE(window.findChild<QPlainTextEdit*>("sourcePreview")->toPlainText(), QStringLiteral("ABBA"));
    selectFile(button("openSource"), path);
    confirmSource();
    QTRY_VERIFY(edit->isEnabled());
    QVERIFY(!button("encodeArchive")->isEnabled());
    QVERIFY(window.findChild<QPlainTextEdit*>("sourcePreview")->toPlainText().startsWith("AAAA"));
}

void StationTest::usesFoldersAndBuildsWithoutWriting()
{
    QTemporaryDir input;
    QTemporaryDir output;
    QVERIFY(input.isValid() && output.isValid());
    const auto file = input.filePath("letter.txt");
    writeFile(file, "aabbac");
    {
        MainWindow window;
        window.findChild<QLineEdit*>("inputFolder")->setText(input.path());
        window.findChild<QLineEdit*>("outputFolder")->setText(output.path());
        window.findChild<QCheckBox*>("autoBuild")->setChecked(true);
        window.findChild<QCheckBox*>("verboseLog")->setChecked(true);
        QVERIFY(window.findChild<QCheckBox*>("inspectorVerbose")->isChecked());
        auto* start = window.findChild<QComboBox*>("startupPage");
        start->setCurrentIndex(start->findData(6));
    }
    MainWindow reopened;
    reopened.show();
    QCOMPARE(reopened.findChild<QStackedWidget*>()->currentIndex(), 6);
    const auto checkDialog = [&](const char* button, const QString& folder, const QString& filename) {
        QString openedIn;
        QString suggested;
        QTimer::singleShot(0, &reopened, [&] {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            openedIn = dialog->directory().absolutePath();
            suggested = QFileInfo(dialog->selectedFiles().value(0)).fileName();
            dialog->reject();
        });
        reopened.findChild<QPushButton*>(button)->click();
        QCOMPARE(QDir(openedIn), QDir(folder));
        if (!filename.isEmpty()) { QCOMPARE(suggested, filename); }
    };
    checkDialog("openSource", input.path(), {});
    selectFile(reopened.findChild<QPushButton*>("openSource"), file);
    confirmSource();
    auto* encode = reopened.findChild<QPushButton*>("encodeArchive");
    QTRY_VERIFY(encode->isEnabled());
    QCOMPARE(reopened.findChild<QTableView*>("studioCodes")->model()->rowCount(), 3);
    checkDialog("encodeArchive", output.path(), "letter.huf");
    checkDialog("exportCodeTable", output.path(), "codes.tbl");
    QVERIFY(QDir(output.path()).entryList(QDir::Files).isEmpty());
    selectFile(encode, output.filePath("letter.huf"));
    QTRY_VERIFY(reopened.findChild<QPushButton*>("decodeArchive")->isEnabled());
    QVERIFY(reopened.findChild<QPlainTextEdit*>("operationLog")->toPlainText().contains("CRC32"));
    checkDialog("decodeArchive", output.path(), "letter.txt");
    writeFile(output.filePath("letter.txt"), "keep");
    checkDialog("decodeArchive", output.path(), "letter.txt");
    checkDialog("saveDecodedBinary", output.path(), "letter-decoded.bin");
    reopened.findChild<QPushButton*>("outputFolderClear")->click();
    checkDialog("encodeArchive", input.path(), "letter.huf");
}

void StationTest::savesShortcutsAndRestoresOnlyPreferences()
{
    entrelis::preferences::sampleOnStartup.set(true);
    const auto custom = QKeySequence("Ctrl+Shift+B");
    {
        MainWindow window;
        auto* editor = window.findChild<QKeySequenceEdit*>("buildTreeShortcut");
        QVERIFY(editor);
        editor->setKeySequence(QKeySequence("Ctrl+E"));
        QCOMPARE(editor->keySequence(), QKeySequence("Ctrl+B"));
        editor->setKeySequence(QKeySequence("A"));
        QCOMPARE(editor->keySequence(), QKeySequence("Ctrl+B"));
        editor->setKeySequence(custom);
        QCOMPARE(window.findChild<QAction*>("buildTree")->shortcut(), custom);
        window.findChild<QLineEdit*>("stationName")->setText("Desk 7");
        auto* limit = window.findChild<QComboBox*>("logLimit");
        limit->setCurrentIndex(limit->findData(25));
    }
    MainWindow station;
    station.show();
    auto* action = station.findChild<QAction*>("buildTree");
    QCOMPARE(action->shortcut(), custom);
    QVERIFY(station.windowTitle().contains("Desk 7"));
    QCOMPARE(station.findChild<QComboBox*>("logLimit")->currentData().toInt(), 25);
    auto* listen = station.findChild<QPushButton*>("listenForArchive");
    station.findChild<QSpinBox*>("listenPort")->setValue(0);
    listen->click();
    const auto port = station.findChild<QLabel*>("boundPort")->text();
    QVERIFY(port.toInt() > 0);
    const auto reset = [&](QMessageBox::StandardButton answer) {
        QTimer::singleShot(0, &station, [answer] {
            auto* prompt = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(prompt);
            prompt->button(answer)->click();
        });
        station.findChild<QPushButton*>("restorePreferences")->click();
    };
    reset(QMessageBox::Cancel);
    QCOMPARE(action->shortcut(), custom);
    reset(QMessageBox::Yes);
    QCOMPARE(action->shortcut(), QKeySequence("Ctrl+B"));
    QCOMPARE(station.findChild<QComboBox*>("logLimit")->currentData().toInt(), 120);
    QVERIFY(!station.windowTitle().contains("Desk 7"));
    QCOMPARE(station.findChild<QLabel*>("boundPort")->text(), port);
    QCOMPARE(station.findChild<QTableView*>("studioCodes")->model()->rowCount(), 6);
    MainWindow fresh;
    QCOMPARE(fresh.findChild<QAction*>("buildTree")->shortcut(), QKeySequence("Ctrl+B"));
}

void StationTest::remembersPeerOnlyWhenEnabled()
{
    MainWindow first;
    first.findChild<QLineEdit*>("peerAddress")->setText("localhost");
    first.findChild<QSpinBox*>("peerPort")->setValue(5501);
    {
        MainWindow other;
        QCOMPARE(other.findChild<QSpinBox*>("peerPort")->value(), 5000);
    }
    first.findChild<QCheckBox*>("rememberPeer")->setChecked(true);
    MainWindow next;
    QCOMPARE(next.findChild<QLineEdit*>("peerAddress")->text(), QStringLiteral("localhost"));
    QCOMPARE(next.findChild<QSpinBox*>("peerPort")->value(), 5501);
    QCOMPARE(next.findChild<QLabel*>("boundPort")->text().toInt(), 0);
    next.findChild<QCheckBox*>("rememberPeer")->setChecked(false);
    MainWindow last;
    QCOMPARE(last.findChild<QSpinBox*>("peerPort")->value(), 5000);
    QCOMPARE(last.findChild<QLineEdit*>("peerAddress")->text(), QStringLiteral("127.0.0.1"));
}

void StationTest::exchangesMessagesWithOptionalEncryption()
{
    MainWindow north;
    MainWindow south;
    for (auto* window : {&north, &south}) {
        window->show();
        window->findChild<QPushButton*>("nav4")->click();
    }
    connectStations(north, south);
    auto* input = north.findChild<QLineEdit*>("messageInput");
    auto* send = north.findChild<QPushButton*>("sendMessage");
    auto* reply = south.findChild<QLineEdit*>("messageInput");
    auto* outcome = north.findChild<QLabel*>("transferOutcome");
    QVERIFY(input && send && reply && outcome);
    const auto conversation = [](MainWindow& window) {
        return window.findChild<QTextEdit*>("conversation")->toPlainText();
    };
    QVERIFY(!send->isEnabled());
    input->setText("   ");
    QVERIFY(!send->isEnabled());

    // Both stations send at the same time.
    const auto question = QStringLiteral("Is the bridge open? সেতু 桥开了吗？🌉");
    const auto answer = QStringLiteral("aaaaaaaa");
    input->setText(question);
    reply->setText(answer);
    QVERIFY(send->isEnabled());
    QTest::keyClick(input, Qt::Key_Return);
    south.findChild<QPushButton*>("sendMessage")->click();
    for (auto* window : {&north, &south}) {
        QTRY_VERIFY(conversation(*window).contains(question) && conversation(*window).contains(answer));
        QVERIFY(conversation(*window).contains("8 B  \u2192  8 bits (1 B)"));
        QTRY_VERIFY(window->findChild<QLineEdit*>("messageInput")->text().isEmpty());
        QCOMPARE(window->findChild<QLabel*>("verifiedSends")->text(), QStringLiteral("1"));
        QCOMPARE(window->findChild<QLabel*>("verifiedReceipts")->text(), QStringLiteral("1"));
        // Messages leave received archives and the open session alone.
        QVERIFY(!window->findChild<QPushButton*>("decodeReceived")->isEnabled());
        QCOMPARE(window->findChild<QTableView*>("studioCodes")->model()->rowCount(), 0);
    }

    auto* secret = north.findChild<QLineEdit*>("sharedPassword");
    auto* otherSecret = south.findChild<QLineEdit*>("sharedPassword");
    if (!secret->isEnabled()) { return; }
    auto* security = north.findChild<QLabel*>("securityState");
    QVERIFY(security->text().contains("Not encrypted"));
    secret->setText("a long shared password");
    otherSecret->setText("a different password");
    QCOMPARE(security->text(), QStringLiteral("AES-256 encrypted"));
    input->setText("Send the second cart.");
    send->click();
    QTRY_VERIFY(outcome->text().contains("same password"));
    QCOMPARE(input->text(), QStringLiteral("Send the second cart."));
    QVERIFY(!conversation(south).contains("second cart"));
    otherSecret->setText(secret->text());
    QTRY_VERIFY(send->isEnabled());
    send->click();
    QTRY_VERIFY(conversation(south).contains("Send the second cart."));
    QTRY_VERIFY(input->text().isEmpty());

    north.findChild<QPushButton*>("resetStation")->click();
    QVERIFY(conversation(north).isEmpty());
}

QTEST_MAIN(StationTest)
#include "StationTest.moc"
