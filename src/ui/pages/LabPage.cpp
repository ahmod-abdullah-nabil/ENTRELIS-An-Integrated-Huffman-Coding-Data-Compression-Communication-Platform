#include "LabPage.hpp"

#include "application/services/HuffmanLab.hpp"
#include "ui/themes/StudioStyle.hpp"
#include "ui/widgets/CompressionViews.hpp"
#include "ui/widgets/PanelSplitter.hpp"
#include "ui/widgets/StudioArtwork.hpp"

#include <QButtonGroup>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QStackedLayout>
#include <QTimer>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <stdexcept>

namespace entrelis::ui {
namespace {

QLabel* caption(const QString& text, const char* role)
{
    auto* label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setProperty("role", role);
    return label;
}

class Playback final : public QWidget
{
public:
    explicit Playback(const QString& prefix)
    {
        auto* bar = new QHBoxLayout(this);
        bar->setContentsMargins(0, 0, 0, 0);
        const auto button = [&](const QString& title, const QString& suffix) {
            auto* control = new QPushButton(title);
            control->setObjectName(prefix + suffix);
            bar->addWidget(control);
            return control;
        };
        previous_ = button(tr("Previous"), "Previous");
        play_ = button(tr("Play"), "Play");
        play_->setMinimumWidth(82);
        play_->setProperty("role", "primary");
        next_ = button(tr("Next"), "Next");
        position = new QSlider(Qt::Horizontal);
        position->setAccessibleName(tr("Playback position"));
        position->setObjectName(prefix + "Position");
        bar->addWidget(position, 1);
        count_ = caption({}, "strong");
        bar->addWidget(count_);
        auto* speed = button("1×", "Speed");
        speed->setMinimumWidth(60);
        speed->setToolTip(tr("Change playback speed"));
        speed->setAccessibleName(tr("Change playback speed"));
        timer_.setInterval(1200);
        connect(speed, &QPushButton::clicked, this, [this, speed] {
            const auto interval = timer_.interval() == 300 ? 2400 : timer_.interval() / 2;
            timer_.setInterval(interval);
            speed->setText(QString::number(1200.0 / interval) + "×");
        });
        connect(play_, &QPushButton::clicked, this, [this] {
            if (timer_.isActive()) { pause(); return; }
            if (position->value() == position->maximum()) { position->setValue(0); }
            timer_.start();
            play_->setText(tr("Pause"));
        });
        connect(previous_, &QPushButton::clicked, this, [this] { pause(); position->setValue(position->value() - 1); });
        connect(next_, &QPushButton::clicked, this, [this] { pause(); position->setValue(position->value() + 1); });
        connect(position, &QSlider::sliderPressed, this, &Playback::pause);
        connect(&timer_, &QTimer::timeout, this, [this] { position->setValue(position->value() + 1); });
        connect(position, &QSlider::valueChanged, this, &Playback::refresh);
    }

    void reset(int count)
    {
        pause();
        const QSignalBlocker block(position);
        position->setRange(0, std::max(0, count - 1));
        position->setValue(0);
        setVisible(count > 0);
        refresh();
    }

    QSlider* position;

private:
    void hideEvent(QHideEvent*) override { pause(); }
    void pause()
    {
        timer_.stop();
        play_->setText(position->value() == position->maximum() ? tr("Replay") : tr("Play"));
    }
    void refresh()
    {
        const auto current = position->value();
        const auto last = position->maximum();
        previous_->setEnabled(current > 0);
        next_->setEnabled(current < last);
        play_->setEnabled(last > 0);
        position->setEnabled(last > 0);
        if (current == last || !timer_.isActive()) { pause(); }
        count_->setText(tr("%1 / %2").arg(current + 1).arg(last + 1));
    }

    QTimer timer_;
    QLabel* count_;
    QPushButton *previous_, *play_, *next_;
};

QString describe(const format::CompressionTreeNode& node)
{
    return node.symbol ? QStringLiteral("%1 · %2").arg(shortSymbol(*node.symbol)).arg(node.frequency)
                       : QString::number(node.frequency);
}

// Lay out the final tree once. Revealing its parents in build order keeps
// every leaf in place, even when equal weights change the priority queue.
class Forest final : public QGraphicsView
{
public:
    explicit Forest(const application::MergeLesson& lesson) : lesson_(lesson)
    {
        setScene(new QGraphicsScene(this));
        setFrameShape(QFrame::NoFrame);
        setStyleSheet("background: transparent");
        setDragMode(ScrollHandDrag);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        setAccessibleName(tr("Huffman merge tree"));
        rise_.setParent(this);
        rise_.setObjectName("mergeRise");
        rise_.setDuration(260);
        rise_.setStartValue(0.);
        rise_.setEndValue(1.);
        rise_.setEasingCurve(QEasingCurve::OutCubic);
        connect(&rise_, &QVariantAnimation::valueChanged, this, [this] { viewport()->update(); });
    }

    void arrange()
    {
        rise_.stop();
        points_.resize(lesson_.nodes.size());
        next_ = lesson_.leaves;
        if (points_.empty()) { viewport()->update(); return; }
        qreal x = 0;
        labelWidth_ = 86;
        for (const auto& node : lesson_.nodes) {
            labelWidth_ = std::max(labelWidth_, fontMetrics().horizontalAdvance(describe(node)) + 36);
        }
        const auto place = [&](auto&& visit, std::size_t id) -> QPointF {
            const auto& node = lesson_.nodes[id];
            if (node.symbol) {
                x += labelWidth_ + 26;
                return points_[id] = QPointF(x, 0);
            }
            const auto a = visit(visit, *node.left);
            const auto b = visit(visit, *node.right);
            return points_[id] = QPointF((a.x() + b.x()) / 2, std::min(a.y(), b.y()) - 82);
        };
        const auto root = place(place, points_.size() - 1);
        full_ = QRectF(13, root.y() - 38, x + labelWidth_, 76 - root.y());
        setSceneRect(full_);
        fit();
    }

    void reveal(std::size_t step)
    {
        const auto next = lesson_.leaves + step;
        const bool animate = next == next_ + 1;
        next_ = next;
        rise_.stop();
        if (animate) { rise_.start(); }
        auto visible = full_;
        qreal top = 0;
        for (std::size_t i = lesson_.leaves; i < points_.size() && i <= next_; ++i) {
            top = std::min(top, points_[i].y());
        }
        visible.setTop(top - 38);
        setSceneRect(visible);
        focusMerge();
        viewport()->update();
    }

private:
    void focusMerge()
    {
        if (points_.empty()) { return; }
        const auto id = std::min(next_, points_.size() - 1);
        const auto& node = lesson_.nodes[id];
        if (node.left) {
            auto bounds = QRectF(points_[*node.left], points_[*node.right]).normalized();
            bounds.setTop(points_[id].y());
            ensureVisible(bounds.adjusted(-60, -36, 60, 36), 0, 0);
        }
    }

    void fit()
    {
        if (points_.empty()) { return; }
        const auto scale = std::clamp(std::min((viewport()->width() - 4.) / full_.width(),
            (viewport()->height() - 4.) / full_.height()), 0.78, 1.38);
        setTransform(QTransform::fromScale(scale, scale));
        focusMerge();
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QGraphicsView::resizeEvent(event);
        fit();
    }

    void drawBackground(QPainter* p, const QRectF&) override
    {
        if (points_.empty()) { return; }
        const bool dark = darkTheme(*this);
        p->save();
        p->resetTransform();
        paintTreeBackdrop(*p, viewport()->rect(), dark);
        p->restore();
        const auto accent = QColor(dark ? "#51dcad" : light::emerald);
        const auto edge = QColor(dark ? "#71959f" : "#769a99");
        const auto ink = QColor(dark ? "#edfefa" : light::pineTeal);
        const bool pending = next_ < points_.size();
        const auto& pair = pending ? lesson_.nodes[next_] : lesson_.nodes.back();
        const auto point = [&](std::size_t id) {
            auto pos = points_[id];
            if (id + 1 == next_ && rise_.state() == QAbstractAnimation::Running) {
                pos.ry() += 44 * (1 - rise_.currentValue().toReal());
            }
            return pos;
        };
        p->setRenderHint(QPainter::Antialiasing);
        auto font = p->font();
        font.setWeight(QFont::DemiBold);
        font.setPixelSize(15);
        p->setFont(font);
        for (auto id = lesson_.leaves; id < next_ + pending; ++id) {
            const auto& parent = lesson_.nodes[id];
            p->setPen(id == next_ ? QPen(accent, 2, Qt::DashLine) : QPen(edge, 2));
            for (auto child : {*parent.left, *parent.right}) { p->drawLine(point(id), point(child)); }
        }
        for (std::size_t i = 0; i < next_ + pending; ++i) {
            const auto& node = lesson_.nodes[i];
            const bool selected = pending ? i == pair.left || i == pair.right : i + 1 == next_;
            const bool ghost = i == next_;
            const auto fill = node.symbol ? QColor(dark ? "#204a41" : light::teaGreen)
                                          : QColor(dark ? "#20435a" : light::paleSky);
            const auto label = ghost ? QStringLiteral("+") : describe(node);
            const auto w = std::max(node.symbol ? 78 : 46, p->fontMetrics().horizontalAdvance(label) + 26);
            QRectF box(0, 0, w, 44);
            box.moveCenter(point(i));
            p->setBrush(ghost ? QColor(dark ? "#142b33" : "#ffffff") : selected ? accent : fill);
            p->setPen(QPen(selected || ghost ? accent : edge, selected ? 2 : 1, ghost ? Qt::DashLine : Qt::SolidLine));
            p->drawRoundedRect(box, 22, 22);
            p->setPen(selected ? QColor(dark ? "#052b27" : "#ffffff") : ghost ? accent : ink);
            p->drawText(box, Qt::AlignCenter, label);
        }
    }

    const application::MergeLesson& lesson_;
    QRectF full_;
    std::vector<QPointF> points_;
    QVariantAnimation rise_;
    std::size_t next_{};
    int labelWidth_{};
};

} // namespace

class Construction final : public QWidget
{
public:
    Construction()
    {
        setProperty("role", "card");
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(16, 12, 16, 12);
        auto* header = new QHBoxLayout;
        title_ = caption({}, "sectionHeading");
        title_->setObjectName("mergeTitle");
        header->addWidget(title_, 1);
        remaining_ = caption({}, "stationBadge");
        header->addWidget(remaining_);
        layout->addLayout(header);
        note_ = caption({}, "muted");
        note_->setWordWrap(true);
        layout->addWidget(note_);
        diagrams_ = new QStackedLayout;
        forest_ = new Forest(lesson_);
        tree_ = new CompressionAnalysis(this, CompressionAnalysis::View::LessonTree, true);
        diagrams_->addWidget(forest_);
        diagrams_->addWidget(tree_);
        layout->addLayout(diagrams_, 1);
        hint_ = caption(tr("Join the two highlighted nodes with the smallest counts. Ties go to the lowest byte value."), "muted");
        hint_->setAlignment(Qt::AlignCenter);
        hint_->setWordWrap(true);
        layout->addWidget(hint_);
        playback_ = new Playback("merge");
        layout->addWidget(playback_);
        connect(playback_->position, &QSlider::valueChanged, this, &Construction::display);
    }

    void setReport(const format::CompressionSnapshot& report)
    {
        lesson_ = application::buildLesson(report ? report->frequencies : core::FrequencyTable{});
        storedDiffers_ = report && report->codes != lesson_.canonical->codes;
        playback_->reset(lesson_.leaves ? int(lesson_.leaves) + 1 : 0);
        forest_->arrange();
        tree_->setReport({});
        display(0);
        if (!report) { note_->setText(tr("Choose Build Tree in Compression Studio or try the Playground.")); }
    }

    void refreshTheme()
    {
        tree_->refreshTheme();
        forest_->viewport()->update();
    }

private:
    void display(int step)
    {
        const auto leaves = lesson_.leaves;
        hint_->setVisible(step + 1 < leaves);
        diagrams_->setCurrentIndex(leaves && step == leaves ? 1 : 0);
        remaining_->setVisible(leaves > 0);
        if (!leaves) {
            title_->setText(tr("No bytes to merge"));
            note_->setText(tr("An empty file needs no tree. Load a nonempty file to replay its merges."));
            return;
        }
        if (step == leaves) {
            title_->setText(tr("Assign canonical codes"));
            remaining_->setText(tr("%1 codes").arg(leaves));
            note_->setText(storedDiffers_
                ? tr("These codes come from the byte counts. The imported codebook differs. Tree explorer shows the stored codes.")
                : tr("Keep the code lengths. In order of length, then byte value, increment each code and append zeros as needed."));
            tree_->setReport(lesson_.canonical);
            return;
        }
        forest_->reveal(step);
        const auto queue = lesson_.queue(step);
        remaining_->setText(tr("%1 in queue").arg(queue.size()));
        if (queue.size() == 1) {
            title_->setText(tr("Root complete  ·  %1 bytes").arg(lesson_.nodes.back().frequency));
            note_->setText(leaves == 1 ? tr("One distinct byte needs no merge. Its code is 0.")
                : tr("Count the edges from the root to each byte to get its code length. Next, assign the actual bits."));
            return;
        }
        const auto a = lesson_.nodes[queue[0]].frequency;
        const auto b = lesson_.nodes[queue[1]].frequency;
        title_->setText(tr("Merge %1 of %2     %3 + %4 = %5").arg(step + 1).arg(leaves - 1).arg(a).arg(b).arg(a + b));
        QStringList weights;
        for (auto id : queue) {
            if (weights.size() == 6) { weights << "…"; break; }
            weights << describe(lesson_.nodes[id]);
        }
        note_->setText(tr("Smallest first     %1").arg(weights.join("     |     ")));
    }

    application::MergeLesson lesson_;
    bool storedDiffers_{};
    QLabel *title_, *note_, *remaining_, *hint_;
    QStackedLayout* diagrams_;
    Forest* forest_;
    CompressionAnalysis* tree_;
    Playback* playback_;
};

class Playground final : public QWidget
{
public:
    Playground()
    {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* columns = new PanelSplitter(Qt::Horizontal, "playgroundColumns", {405, 595});
        layout->addWidget(columns, 1);
        auto* panel = new QWidget;
        panel->setMinimumWidth(316);
        panel->setProperty("role", "card");
        columns->addWidget(panel);
        auto* form = new QVBoxLayout(panel);
        form->setContentsMargins(14, 12, 14, 12);
        const auto field = [&](const QString& title, const char* name, QWidget* suffix = nullptr) {
            auto* bar = new QHBoxLayout;
            bar->addWidget(caption(title, "strong"));
            bar->addStretch();
            if (suffix) { bar->addWidget(suffix); }
            form->addLayout(bar);
            auto* edit = new QPlainTextEdit;
            edit->setObjectName(name);
            edit->setAccessibleName(title);
            edit->setTabChangesFocus(true);
            edit->setMinimumHeight(44);
            edit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
            form->addWidget(edit, 1);
            return edit;
        };
        summary_ = caption({}, "accent");
        source_ = field(tr("UTF-8 text"), "labText", summary_);
        source_->setPlaceholderText(tr("Type up to 512 UTF-8 bytes"));
        auto* reset = new QPushButton(tr("Reset bits"));
        reset->setObjectName("resetBits");
        reset->setProperty("role", "mini");
        bits_ = field(tr("Editable bits"), "labBits", reset);
        bits_->setPlaceholderText(tr("Use 0, 1 and spaces"));
        decoded_ = field(tr("Decoded output"), "labOutput");
        decoded_->setReadOnly(true);
        status_ = caption({}, "accent");
        status_->setObjectName("labStatus");
        status_->setWordWrap(true);
        form->addWidget(status_);
        tree_ = new CompressionAnalysis(this, CompressionAnalysis::View::PlaygroundTree, true);
        tree_->setMinimumWidth(308);
        columns->addWidget(tree_);
        trace_ = caption({}, "strong");
        trace_->setObjectName("labTrace");
        layout->addWidget(trace_, 0, Qt::AlignHCenter);
        playback_ = new Playback("byte");
        layout->addWidget(playback_);
        connect(playback_->position, &QSlider::valueChanged, this, &Playground::traceByte);
        connect(source_, &QPlainTextEdit::textChanged, this, &Playground::encode);
        connect(bits_, &QPlainTextEdit::textChanged, this, &Playground::decode);
        connect(reset, &QPushButton::clicked, this, [this] { bits_->setPlainText(input_.bits); });
        source_->setPlainText("ABRACADABRA");
    }

    void refreshTheme()
    {
        tree_->refreshTheme();
        traceByte(playback_->position->value());
    }

private:
    void encode()
    {
        try {
            input_ = application::encodePlayground(source_->toPlainText());
        } catch (const std::length_error& error) {
            input_ = {};
            status_->setText(QString::fromUtf8(error.what()));
            setErrorState(status_, true);
        }
        const auto& report = input_.report;
        summary_->setText(report ? tr("%1 bytes  ·  %2 bits").arg(report->originalSize).arg(report->payloadBits) : QString{});
        tree_->setReport(report);
        bits_->setEnabled(report && report->originalSize);
        bits_->setPlainText(input_.bits);
    }

    void decode()
    {
        output_ = {};
        if (input_.report) {
            output_ = application::decodePlayground(*input_.report, bits_->toPlainText());
            const bool valid = output_.bytes.isValidUtf8();
            const bool success = output_.error.isEmpty();
            setErrorState(status_, !success || !valid);
            if (!success) { status_->setText(output_.error); }
            else if (!valid) { status_->setText(tr("Invalid UTF-8. Showing hexadecimal bytes.")); }
            else if (!input_.report->originalSize) { status_->setText(tr("Type text to build a codebook.")); }
            else if (output_.bytes == source_->toPlainText().toUtf8()) { status_->setText(tr("Matches the original byte for byte.")); }
            else { status_->setText(tr("Edited stream  ·  %1 decoded bytes").arg(output_.bytes.size())); }
        }
        decoded_->setPlainText(output_.bytes.isValidUtf8() ? QString::fromUtf8(output_.bytes)
                                                           : QString::fromLatin1(output_.bytes.toHex(' ')));
        playback_->reset(int(output_.ranges.size()));
        traceByte(0);
    }

    void highlight(QPlainTextEdit* edit, int begin, int end)
    {
        QTextEdit::ExtraSelection mark;
        mark.cursor = QTextCursor(edit->document());
        mark.cursor.setPosition(begin);
        mark.cursor.setPosition(end, QTextCursor::KeepAnchor);
        mark.format.setBackground(QColor(light::emerald));
        mark.format.setForeground(Qt::white);
        edit->setExtraSelections({mark});
        if (!edit->hasFocus() && !edit->viewport()->rect().contains(edit->cursorRect(mark.cursor))) {
            mark.cursor.clearSelection();
            edit->setTextCursor(mark.cursor);
        }
    }

    void traceByte(int index)
    {
        source_->setExtraSelections({});
        decoded_->setExtraSelections({});
        if (output_.ranges.empty()) {
            bits_->setExtraSelections({});
            trace_->clear();
            tree_->traceSymbol(-1);
            return;
        }
        const auto [begin, end] = output_.ranges[index];
        const auto byte = static_cast<core::Byte>(output_.bytes[index]);
        const auto code = codeword(input_.report->codes[byte]);
        trace_->setText(tr("Byte %1     ·     %2     →     %3     ·     Positions %4–%5")
            .arg(index + 1).arg(shortSymbol(byte), code).arg(begin + 1).arg(end));
        highlight(bits_, begin, end);
        const auto& bytes = output_.bytes;
        if (bytes.isValidUtf8()) {
            // Text cursors count UTF-16 units. Each byte in a multibyte
            // character highlights the same complete character.
            int first = index;
            while (first > 0 && (bytes[first] & 0xc0) == 0x80) { --first; }
            const int from = int(QString::fromUtf8(bytes.constData(), first).size());
            const int to = from + (static_cast<unsigned char>(bytes[first]) >= 0xf0 ? 2 : 1);
            if (to <= decoded_->toPlainText().size()) {
                highlight(decoded_, from, to);
                if (bytes == source_->toPlainText().toUtf8()) { highlight(source_, from, to); }
            }
        } else {
            highlight(decoded_, index * 3, index * 3 + 2);
        }
        tree_->traceSymbol(byte);
    }

    QPlainTextEdit *source_, *bits_, *decoded_;
    QLabel *summary_, *status_, *trace_;
    Playback* playback_;
    CompressionAnalysis* tree_;
    application::PlaygroundInput input_;
    application::DecodedBits output_;
};

LabPage::LabPage()
{
    setObjectName("huffmanLab");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* tabs = new QHBoxLayout;
    layout->addLayout(tabs);
    auto* choices = new QButtonGroup(this);
    auto* pages = new QStackedLayout;
    layout->addLayout(pages, 1);
    const auto add = [&](const QString& text, const char* name, QWidget* page) {
        auto* tab = new QPushButton(text);
        tab->setCheckable(true);
        tab->setObjectName(name);
        tab->setProperty("role", "labTab");
        tabs->addWidget(tab);
        choices->addButton(tab, pages->addWidget(page));
        return tab;
    };
    explorer_ = new CompressionAnalysis(this, CompressionAnalysis::View::Tree);
    explorerTab_ = add(tr("Tree explorer"), "labExplorer", explorer_);
    construction_ = new Construction;
    add(tr("Tree construction"), "labConstruction", construction_);
    playground_ = new Playground;
    add(tr("Playground"), "labPlayground", playground_);
    tabs->addStretch();
    connect(choices, &QButtonGroup::idClicked, pages, &QStackedLayout::setCurrentIndex);
    explorerTab_->setChecked(true);
    setReport({});
}

void LabPage::showExplorer() { explorerTab_->click(); }

void LabPage::setReport(const format::CompressionSnapshot& report)
{
    explorer_->setReport(report);
    construction_->setReport(report);
}

void LabPage::refreshTheme()
{
    explorer_->refreshTheme();
    construction_->refreshTheme();
    playground_->refreshTheme();
}

} // namespace entrelis::ui
