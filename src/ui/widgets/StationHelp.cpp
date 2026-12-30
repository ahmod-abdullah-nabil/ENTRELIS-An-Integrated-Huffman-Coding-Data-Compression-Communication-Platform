#include "StationHelp.hpp"

#include "ui/themes/StudioStyle.hpp"

#include <array>

#include <QAction>
#include <QButtonGroup>
#include <QCoreApplication>
#include <QDialog>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

namespace entrelis::ui {
namespace {

QString tr(const char* message)
{
    return QCoreApplication::translate("StationHelp", message);
}

QDialog* helpWindow(QWidget* station, const char* name, const QString& title)
{
    auto* dialog = new QDialog(station);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName(name);
    dialog->setProperty("role", "stationHelp");
    dialog->setWindowTitle(title);
    dialog->setPalette(station->palette());
    return dialog;
}

QLabel* text(const QString& content, const char* role)
{
    auto* label = new QLabel(content);
    label->setProperty("role", role);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QPushButton* control(const QString& title, const char* name, bool primary = false)
{
    auto* button = new QPushButton(title);
    button->setObjectName(name);
    button->setAutoDefault(false);
    if (primary) {
        button->setProperty("role", "primary");
        button->setDefault(true);
    }
    return button;
}

} // namespace

// About ENTRELIS - show version and format information with a link to the walkthrough.
void showAbout(QWidget* station, QAction* walkthrough)
{
    auto* dialog = helpWindow(station, "aboutDialog", tr("About ENTRELIS"));
    dialog->setFixedWidth(462);
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(24, 22, 24, 20);
    layout->setSpacing(16);
    auto* brand = new QHBoxLayout;
    auto* mark = new QLabel;
    mark->setPixmap(artwork(Glyph::Leaf, QColor(darkTheme(*station) ? "#75efbe" : light::emerald), 48));
    brand->addWidget(mark);
    brand->addWidget(text(tr("ENTRELIS"), "brandTitle"), 1);
    auto* version = text(tr("Version %1").arg(ENTRELIS_VERSION), "stationBadge");
    version->setObjectName("aboutVersion");
    brand->addWidget(version, 0, Qt::AlignVCenter);
    layout->addLayout(brand);
    auto* description = text(tr("Huffman Codec Station compresses files without losing data. "
                                "Explore the tree, restore an archive or exchange files with another station."), "helpBody");
    description->setWordWrap(true);
    layout->addWidget(description);
    auto* details = new QWidget;
    details->setProperty("role", "card");
    auto* rows = new QGridLayout(details);
    rows->setContentsMargins(14, 12, 14, 12);
    rows->setVerticalSpacing(8);
    const auto row = [rows](int index, const QString& title, const QString& value) {
        rows->addWidget(text(title, "muted"), index, 0);
        rows->addWidget(text(value, "strong"), index, 1, Qt::AlignRight);
    };
    row(0, tr("Archive format"), tr(".huf  ·  Canonical Huffman"));
    row(1, tr("Integrity check"), tr("CRC32"));
    row(2, tr("Restored file limit"), tr("256 MiB"));
    row(3, tr("TCP transfer limit"), tr("16 MiB per archive"));
    row(4, tr("Optional encryption"), tr("AES-256-GCM"));
    layout->addWidget(details);
    auto* footer = new QHBoxLayout;
    footer->addWidget(text(tr("Qt %1").arg(qVersion()), "small"), 1);
    auto* guide = control(tr("Walkthrough"), "aboutWalkthrough");
    auto* close = control(tr("Close"), "aboutClose", true);
    footer->addWidget(guide);
    footer->addWidget(close);
    layout->addLayout(footer);
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
    QObject::connect(guide, &QPushButton::clicked, dialog, &QDialog::accept);
    QObject::connect(guide, &QPushButton::clicked, walkthrough, &QAction::trigger);
    dialog->open();
    close->setFocus();
}

// Walkthrough - browse help topics and jump to the corresponding workspace.
void showWalkthrough(QWidget* station, QButtonGroup* navigation)
{
    struct Step {
        QString label;
        Glyph icon;
        QString title;
        QString instruction;
        QString tip;
        QAbstractButton* destination;
    };
    const std::array steps{
        Step{tr("Open a file"), Glyph::Open, tr("Start with a source file"),
            tr("Choose Open File or drop a .txt file, then select Load File to read it. "
               "To practice, choose Load Sample from the station menu."),
            tr("Already have a .huf file? Select Decompress on the left."), navigation->button(0)},
        Step{tr("Build the tree"), Glyph::Tree, tr("Read a Huffman code"),
            tr("Choose Build Tree in Compression Studio. Select a row in the code table to trace that byte from the root to its leaf."),
            tr("In Huffman Lab, use Tree construction to replay the merges. Try Playground to edit bits and trace each decoded byte. In the canonical tree, left is 0 and right is 1."), navigation->button(3)},
        Step{tr("Encode"), Glyph::Encode, tr("Save a binary archive"),
            tr("Choose Encode and save a new .huf file. The archive includes the code lengths, packed bits and a CRC32 checksum."),
            tr("Check the full archive size in Overview. The header can make a short file larger even when the payload shrinks."), navigation->button(0)},
        Step{tr("Decompress"), Glyph::Decode, tr("Restore the original file"),
            tr("In Decompression, drop a .huf file or choose an archive. Check the preview, then select Save restored file and pick a new filename."),
            tr("You can also choose Decompress from the station menu. It restores the selected archive or asks you to open one."), navigation->button(8)},
        Step{tr("Transfer"), Glyph::Duplex, tr("Send to another station"),
            tr("On the receiver, open Network Center and select Start listening. On the sender, enter the receiver’s "
               "address and port. Type a message and choose Send, or open a .huf file and choose Send File."),
            tr("Enter the same password on both stations to encrypt transfers. Without one, use a trusted network."),
            navigation->button(4)}
    };

    auto* dialog = helpWindow(station, "walkthroughDialog", tr("ENTRELIS Walkthrough"));
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->setSpacing(16);
    auto* body = new QHBoxLayout;
    body->setSpacing(20);
    layout->addLayout(body, 1);
    auto* topics = new QVBoxLayout;
    topics->setSpacing(6);
    topics->addWidget(text(tr("IN THIS GUIDE"), "eyebrow"));
    topics->addSpacing(6);
    auto* group = new QButtonGroup(dialog);
    for (int i = 0; i < int(steps.size()); ++i) {
        const auto& step = steps[i];
        auto* topic = new QPushButton(step.label);
        topic->setProperty("role", "helpTopic");
        topic->setAutoDefault(false);
        topic->setCheckable(true);
        topic->setIcon(artwork(step.icon, QColor(darkTheme(*station) ? "#6bebc4" : light::emerald)));
        group->addButton(topic, i);
        topics->addWidget(topic);
    }
    topics->addStretch();
    body->addLayout(topics);
    auto* panel = new QWidget;
    panel->setProperty("role", "card");
    auto* content = new QVBoxLayout(panel);
    content->setContentsMargins(20, 18, 20, 18);
    content->setSpacing(12);
    auto* progress = new QHBoxLayout;
    auto* count = text({}, "accent");
    auto* bar = new QProgressBar;
    bar->setRange(0, int(steps.size()));
    bar->setTextVisible(false);
    bar->setFixedSize(144, 6);
    bar->setAccessibleName(tr("Walkthrough progress"));
    progress->addWidget(count, 1);
    progress->addWidget(bar);
    content->addLayout(progress);
    auto* heading = text({}, "pageHeading");
    heading->setObjectName("guideTitle");
    content->addWidget(heading);
    auto* instruction = text({}, "helpBody");
    auto* tip = text({}, "muted");
    for (auto* paragraph : {instruction, tip}) {
        paragraph->setWordWrap(true);
        content->addWidget(paragraph);
    }
    content->addStretch();
    auto* visit = control({}, "guideVisit");
    content->addWidget(visit, 0, Qt::AlignLeft);
    body->addWidget(panel, 1);

    auto* footer = new QHBoxLayout;
    auto* close = control(tr("Close"), "guideClose");
    auto* back = control(tr("Back"), "guideBack");
    auto* next = control({}, "guideNext", true);
    footer->addWidget(close);
    footer->addStretch();
    footer->addWidget(back);
    footer->addWidget(next);
    layout->addLayout(footer);
    const auto select = [=](int index) {
        const auto& step = steps[index];
        group->button(index)->setChecked(true);
        count->setText(tr("Step %1 of %2").arg(index + 1).arg(steps.size()));
        bar->setValue(index + 1);
        heading->setText(step.title);
        instruction->setText(step.instruction);
        tip->setText(step.tip);
        visit->setText(tr("Go to %1  →").arg(step.destination->accessibleName()));
        back->setEnabled(index > 0);
        next->setText(index + 1 == int(steps.size()) ? tr("Finish") : tr("Next  →"));
    };
    QObject::connect(group, &QButtonGroup::idClicked, dialog, select);
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::reject);
    QObject::connect(back, &QPushButton::clicked, dialog, [=] { select(group->checkedId() - 1); });
    QObject::connect(next, &QPushButton::clicked, dialog, [=] {
        const int index = group->checkedId() + 1;
        if (index == int(steps.size())) { dialog->accept(); }
        else { select(index); }
    });
    QObject::connect(visit, &QPushButton::clicked, dialog, [=] {
        auto* destination = steps[group->checkedId()].destination;
        dialog->accept();
        destination->click();
    });
    new QShortcut(Qt::Key_Left, dialog, back, &QPushButton::click);
    new QShortcut(Qt::Key_Right, dialog, next, &QPushButton::click);
    select(0);
    dialog->resize(664, 396);
    dialog->open();
    next->setFocus();
}

} // namespace entrelis::ui
