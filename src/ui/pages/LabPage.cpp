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
#include <QTextBoundaryFinder>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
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
    enum class Mode { Merge, Decode };

    // Lab playback controls - share navigation, speed, and the animation clock across both lessons.
    explicit Playback(Mode mode) : mode_(mode)
    {
        const auto prefix = mode == Mode::Merge ? QStringLiteral("merge") : QStringLiteral("byte");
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

        motion_.setParent(this);
        motion_.setObjectName(mode == Mode::Merge ? "mergeRise" : "byteTrace");
        motion_.setStartValue(0.);
        motion_.setEndValue(1.);
        motion_.setDuration(1200);
        connect(speed, &QPushButton::clicked, this, [this, speed] {
            const int duration = motion_.duration() == 300 ? 2400 : motion_.duration() / 2;
            const auto state = motion_.state();
            const auto fraction = motion_.currentValue().toReal();
            // Changing duration in place can finish a partially played step.
            const QSignalBlocker block(motion_);
            motion_.stop();
            motion_.setDuration(duration);
            if (state != QAbstractAnimation::Stopped) {
                motion_.start();
                if (state == QAbstractAnimation::Paused) { motion_.pause(); }
                motion_.setCurrentTime(std::min(duration - 1, qRound(fraction * duration)));
            }
            speed->setText(QString::number(1200.0 / duration) + "×");
        });
        connect(play_, &QPushButton::clicked, this, [this] {
            if (motion_.state() == QAbstractAnimation::Running) { pause(); return; }
            if (motion_.state() == QAbstractAnimation::Paused) {
                motion_.resume();
            } else {
                continuous_ = true;
                if (position->value() == position->maximum()) { select(0); }
                showStep(position->value());
                start();
            }
            refresh();
        });
        connect(previous_, &QPushButton::clicked, this, [this] { position->setValue(position->value() - 1); });
        connect(next_, &QPushButton::clicked, this, [this] {
            stop();
            const int from = position->value();
            select(from + 1);
            // A merge travels from the old queue to the new one. A byte
            // always starts from the root of the currently selected code.
            if (mode_ == Mode::Merge && from + 1 < position->maximum()) {
                showStep(from);
                start();
            } else {
                showStep(from + 1);
                if (mode_ == Mode::Decode) { start(); }
            }
            refresh();
        });
        connect(position, &QSlider::sliderPressed, this, &Playback::pause);
        connect(position, &QSlider::valueChanged, this, [this](int index) {
            stop();
            showStep(index);
        });
        connect(&motion_, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            showFrame(value.toReal());
        });
        connect(&motion_, &QVariantAnimation::finished, this, [this] {
            if (continuous_ && position->value() < position->maximum()) {
                select(position->value() + 1);
                showStep(position->value());
                if (mode_ == Mode::Decode || position->value() < position->maximum()) {
                    start();
                    refresh();
                    return;
                }
            } else {
                showStep(position->value());
            }
            continuous_ = false;
            refresh();
        });
    }

    void reset(int count)
    {
        stop();
        const QSignalBlocker block(position);
        position->setRange(0, std::max(0, count - 1));
        position->setValue(0);
        setVisible(count > 0);
        refresh();
    }

    QSlider* position;
    std::function<void(int)> showStep;
    std::function<void(qreal)> showFrame;

    void focusByte(int index)
    {
        stop();
        select(index);
        showStep(index);
        start();
        refresh();
    }

    void pause()
    {
        if (motion_.state() == QAbstractAnimation::Running) { motion_.pause(); }
        refresh();
    }

    void stop()
    {
        motion_.stop();
        continuous_ = false;
        refresh();
    }

private:
    void select(int index)
    {
        const QSignalBlocker block(position);
        position->setValue(index);
    }

    void start()
    {
        motion_.start();
        showFrame(0.);
    }

    void hideEvent(QHideEvent*) override { pause(); }
    void refresh()
    {
        const auto current = position->value();
        const auto last = position->maximum();
        previous_->setEnabled(current > 0);
        next_->setEnabled(current < last);
        play_->setEnabled(last > 0 || mode_ == Mode::Decode);
        position->setEnabled(last > 0);
        const bool ended = current == last && motion_.state() == QAbstractAnimation::Stopped;
        play_->setText(motion_.state() == QAbstractAnimation::Running ? tr("Pause") : ended ? tr("Replay") : tr("Play"));
        count_->setText(tr("%1 / %2").arg(current + 1).arg(last + 1));
    }

    Mode mode_;
    QVariantAnimation motion_;
    bool continuous_{};
    QLabel* count_;
    QPushButton *previous_, *play_, *next_;
};

QString describe(const format::CompressionTreeNode& node)
{
    return node.symbol ? QStringLiteral("%1 · %2").arg(shortSymbol(*node.symbol)).arg(node.frequency)
                       : QString::number(node.frequency);
}

qreal phase(qreal progress, qreal start, qreal end)
{
    const auto t = std::clamp((progress - start) / (end - start), 0., 1.);
    return t * t * (3 - 2 * t);
}

class MergeQueue final : public QWidget
{
public:
    explicit MergeQueue(const application::MergeLesson& lesson) : lesson_(lesson)
    {
        setFixedHeight(36);
        setObjectName("mergeQueue");
    }

    void showStep(std::size_t step, std::vector<std::size_t> queue)
    {
        before_ = std::move(queue);
        after_ = lesson_.queue(step + 1);
        progress_ = 0;
        QStringList labels;
        for (const auto id : before_) { labels << describe(lesson_.nodes()[id]); }
        setAccessibleName(tr("Smallest first. %1").arg(labels.join(", ")));
        update();
    }

    void animate(qreal progress)
    {
        progress_ = progress;
        update();
    }

    std::size_t queueSize() const { return progress_ < .88 ? before_.size() : after_.size(); }

private:
    void paintEvent(QPaintEvent*) override
    {
        if (before_.empty()) { return; }
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = darkTheme(*this);
        const auto accent = QColor(dark ? "#51dcad" : light::emerald);
        const auto ink = QColor(dark ? "#edfefa" : light::pineTeal);
        const auto title = tr("Smallest first");
        const int start = fontMetrics().horizontalAdvance(title) + 18;
        p.setPen(ink);
        p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, title);
        const int slot = std::clamp((width() - start - 28) / 6, 79, 130);
        const int visible = std::max(2, (width() - start - 28) / slot);
        const auto chip = [&](std::size_t id, qreal index, qreal opacity, bool active) {
            const QRectF box(start + index * slot, 3, slot - 8, 29);
            p.setOpacity(opacity);
            p.setBrush(active ? accent : QColor(dark ? "#233e4a" : "#e7f1ed"));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(box, 7, 7);
            p.setPen(active ? QColor(dark ? "#052b27" : "#ffffff") : ink);
            p.drawText(box, Qt::AlignCenter, fontMetrics().elidedText(describe(lesson_.nodes()[id]),
                Qt::ElideMiddle, slot - 16));
        };
        const auto fade = phase(progress_, .48, .63);
        const auto slide = phase(progress_, .63, .87);
        const auto insert = phase(progress_, .87, .99);
        for (int i = 0; i < std::min(2, int(before_.size())); ++i) {
            chip(before_[i], i, 1 - fade, true);
        }
        for (int i = 0; i < visible && i < after_.size(); ++i) {
            const auto id = after_[i];
            const auto found = std::ranges::find(before_, id);
            const bool inserted = found == before_.end();
            const int old = int(found - before_.begin());
            const bool incoming = inserted || old >= visible;
            const auto x = incoming ? i : old + slide * (i - old);
            chip(id, x, incoming ? insert : 1., inserted);
        }
        p.setOpacity(1.);
        p.setPen(ink);
        if (queueSize() > visible) { p.drawText(rect(), Qt::AlignRight | Qt::AlignVCenter, tr("…")); }
    }

    const application::MergeLesson& lesson_;
    std::vector<std::size_t> before_, after_;
    qreal progress_{};
};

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
        setObjectName("mergeForest");
    }

    void arrange()
    {
        progress_ = 0;
        points_.resize(lesson_.nodes().size());
        next_ = lesson_.leaves;
        if (points_.empty()) { viewport()->update(); return; }
        qreal x = 0;
        labelWidth_ = 86;
        for (const auto& node : lesson_.nodes()) {
            labelWidth_ = std::max(labelWidth_, fontMetrics().horizontalAdvance(describe(node)) + 36);
        }
        const auto place = [&](auto&& visit, std::size_t id) -> QPointF {
            const auto& node = lesson_.nodes()[id];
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
        next_ = lesson_.leaves + step;
        progress_ = 0;
        focusMerge();
        viewport()->update();
    }

    void animate(qreal progress)
    {
        progress_ = progress;
        viewport()->update();
    }

private:
    void focusMerge()
    {
        if (points_.empty()) { return; }
        const auto id = std::min(next_, points_.size() - 1);
        const auto& node = lesson_.nodes()[id];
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
        const auto edge = QColor(dark ? "#71959f" : "#6E8A80");
        const auto ink = QColor(dark ? "#edfefa" : light::pineTeal);
        const bool pending = next_ < points_.size();
        const auto& pair = pending ? lesson_.nodes()[next_] : lesson_.nodes().back();
        const auto travel = phase(progress_, .12, .66);
        const auto joined = phase(progress_, .62, .82);
        const auto pulse = phase(progress_, .0, .16) * (1 - phase(progress_, .45, .70));
        p->setRenderHint(QPainter::Antialiasing);
        auto font = p->font();
        font.setWeight(QFont::DemiBold);
        font.setPixelSize(15);
        p->setFont(font);
        const auto glow = [p, accent](QPointF center, qreal size, qreal strength) {
            QColor tint = accent;
            tint.setAlphaF(strength * .22);
            p->setPen(Qt::NoPen);
            p->setBrush(tint);
            p->drawEllipse(center, size, size);
        };
        for (auto id = lesson_.leaves; id < next_ + pending; ++id) {
            const auto& parent = lesson_.nodes()[id];
            for (auto child : {*parent.left, *parent.right}) {
                const QLineF path(points_[child], points_[id]);
                p->setPen(id == next_ ? QPen(accent, 1.7, Qt::DashLine) : QPen(edge, 2));
                p->drawLine(path);
                if (id != next_ || travel <= 0) { continue; }
                const auto tip = path.pointAt(travel);
                p->setPen(QPen(accent, 4, Qt::SolidLine, Qt::RoundCap));
                p->drawLine(path.p1(), tip);
                glow(tip, 13, 1);
                p->setPen(QPen(Qt::white, 1.6));
                p->setBrush(accent);
                p->drawEllipse(tip, 6, 6);
            }
        }
        for (std::size_t i = 0; i < next_ + pending; ++i) {
            const auto& node = lesson_.nodes()[i];
            const bool child = pending && (i == pair.left || i == pair.right);
            const bool target = i == next_;
            const bool ghost = target && travel < 1;
            const bool selected = pending ? (child && joined < .5) || (target && !ghost) : i + 1 == next_;
            const auto fill = node.symbol ? QColor(dark ? "#204a41" : light::teaGreen)
                                          : QColor(dark ? "#20435a" : light::paleSky);
            const auto label = ghost ? QStringLiteral("+") : describe(node);
            const auto w = std::max(node.symbol ? 78 : 46, p->fontMetrics().horizontalAdvance(label) + 26);
            p->save();
            p->translate(points_[i]);
            const auto scale = child ? 1 + .07 * pulse : target ? 1 + .15 * joined * (1 - phase(progress_, .82, 1.)) : 1.;
            p->scale(scale, scale);
            const QRectF box(-w / 2., -22, w, 44);
            if (selected) {
                const auto spread = 5 + (child ? 5 * pulse : 4 * joined);
                auto halo = accent;
                halo.setAlphaF(.15);
                p->setPen(Qt::NoPen);
                p->setBrush(halo);
                p->drawRoundedRect(box.adjusted(-spread, -spread, spread, spread), 22 + spread, 22 + spread);
            }
            p->setBrush(ghost ? QColor(dark ? "#142b33" : "#FFFFFF") : selected ? accent : fill);
            p->setPen(QPen(selected || ghost ? accent : edge, selected ? 2 : 1, ghost ? Qt::DashLine : Qt::SolidLine));
            p->drawRoundedRect(box, 22, 22);
            p->setPen(selected ? QColor(dark ? "#052b27" : "#FFFFFF") : ghost ? accent : ink);
            p->drawText(box, Qt::AlignCenter, label);
            p->restore();
        }
    }

    const application::MergeLesson& lesson_;
    QRectF full_;
    std::vector<QPointF> points_;
    qreal progress_{};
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
        queue_ = new MergeQueue(lesson_);
        layout->addWidget(queue_);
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
        playback_ = new Playback(Playback::Mode::Merge);
        layout->addWidget(playback_);
        playback_->showStep = [this](int step) { display(step); };
        playback_->showFrame = [this](qreal progress) {
            forest_->animate(progress);
            if (!queue_->isHidden()) {
                const auto previous = queue_->queueSize();
                queue_->animate(progress);
                if (queue_->queueSize() != previous) { remaining_->setText(tr("%1 in queue").arg(queue_->queueSize())); }
            }
        };
    }

    void setReport(const format::CompressionSnapshot& report)
    {
        lesson_ = application::buildLesson(report);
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
        queue_->update();
    }

private:
    // Tree Construction display - replay the selected merge or show the final canonical tree.
    void display(int step)
    {
        const auto leaves = lesson_.leaves;
        queue_->setVisible(step + 1 < leaves);
        note_->setVisible(step + 1 >= leaves);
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
        auto queue = lesson_.queue(step);
        remaining_->setText(tr("%1 in queue").arg(queue.size()));
        if (queue.size() == 1) {
            title_->setText(tr("Root complete  ·  %1 bytes").arg(lesson_.nodes().back().frequency));
            note_->setText(leaves == 1 ? tr("One distinct byte needs no merge. Its code is 0.")
                : tr("Count the edges from the root to each byte to get its code length. Next, assign the actual bits."));
            return;
        }
        const auto a = lesson_.nodes()[queue[0]].frequency;
        const auto b = lesson_.nodes()[queue[1]].frequency;
        title_->setText(tr("Merge %1 of %2     %3 + %4 = %5").arg(step + 1).arg(leaves - 1).arg(a).arg(b).arg(a + b));
        queue_->showStep(step, std::move(queue));
    }

    application::MergeLesson lesson_;
    bool storedDiffers_{};
    QLabel *title_, *note_, *remaining_, *hint_;
    QStackedLayout* diagrams_;
    Forest* forest_;
    MergeQueue* queue_;
    CompressionAnalysis* tree_;
    Playback* playback_;
};

class Playground final : public QWidget
{
public:
    explicit Playground(LabPage* lab)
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
        save_ = new QPushButton(tr("Save .bin"));
        save_->setObjectName("savePlaygroundBinary");
        save_->setProperty("role", "mini");
        save_->setToolTip(tr("Save the bytes decoded from the editable bits."));
        connect(save_, &QPushButton::clicked, lab, [this, lab] {
            playback_->pause();
            emit lab->saveBinary(output_.bytes);
        });
        auto* exports = new QWidget;
        auto* buttons = new QHBoxLayout(exports);
        buttons->setContentsMargins(0, 0, 0, 0);
        saveBits_ = new QPushButton(tr("Save bits"));
        saveBits_->setObjectName("savePlaygroundBits");
        saveBits_->setProperty("role", "mini");
        saveBits_->setToolTip(tr("Write each decoded byte as eight visible digits, e.g. A = 01000001."));
        connect(saveBits_, &QPushButton::clicked, lab, [this, lab] {
            playback_->pause();
            emit lab->saveBits(output_.bytes);
        });
        buttons->addWidget(saveBits_);
        buttons->addWidget(save_);
        decoded_ = field(tr("Decoded output"), "labOutput", exports);
        decoded_->setReadOnly(true);
        status_ = caption({}, "accent");
        status_->setObjectName("labStatus");
        status_->setWordWrap(true);
        form->addWidget(status_);
        auto* diagrams = new PanelSplitter(Qt::Vertical, "playgroundDiagrams", {580, 420});
        columns->addWidget(diagrams);
        tree_ = new CompressionAnalysis(this, CompressionAnalysis::View::PlaygroundTree, true);
        tree_->setMinimumWidth(308);
        diagrams->addWidget(tree_);
        codes_ = new CompressionAnalysis(this, CompressionAnalysis::View::PlaygroundCodes, true);
        diagrams->addWidget(codes_);
        trace_ = caption({}, "strong");
        trace_->setObjectName("labTrace");
        layout->addWidget(trace_, 0, Qt::AlignHCenter);
        playback_ = new Playback(Playback::Mode::Decode);
        layout->addWidget(playback_);
        playback_->showStep = [this](int index) { traceByte(index); };
        playback_->showFrame = [this](qreal progress) { animateByte(progress); };
        connect(codes_, &CompressionAnalysis::symbolPicked, this, [this](int symbol) {
            const auto first = output_.bytes.indexOf(static_cast<char>(symbol));
            if (first >= 0) {
                playback_->focusByte(int(first));
            } else {
                playback_->stop();
                for (auto* field : {source_, bits_, decoded_}) { field->setExtraSelections({}); }
                trace_->setText(tr("%1 is absent from the decoded stream.").arg(shortSymbol(symbol)));
                tree_->traceSymbol(symbol);
            }
        });
        connect(source_, &QPlainTextEdit::textChanged, this, &Playground::encode);
        connect(bits_, &QPlainTextEdit::textChanged, this, &Playground::decode);
        connect(reset, &QPushButton::clicked, this, [this] { bits_->setPlainText(input_.bits); });
        source_->setPlainText("ABRACADABRA");
    }

    void setSaveAvailable(bool available)
    {
        available_ = available;
        save_->setEnabled(available && input_.report && input_.report->originalSize && output_.error.isEmpty());
        saveBits_->setEnabled(save_->isEnabled());
    }

    void refreshTheme()
    {
        tree_->refreshTheme();
    }

private:
    // Playground text changed - replace the lesson's codebook and starting bit string.
    void encode()
    {
        try {
            input_ = application::encodePlayground(source_->toPlainText());
        } catch (const std::length_error& error) {
            input_ = {};
            status_->setText(tr(error.what()));
            setErrorState(status_, true);
        }
        const auto& report = input_.report;
        summary_->setText(report ? tr("%1 bytes  ·  %2 bits").arg(report->originalSize).arg(report->payloadBits) : QString{});
        tree_->setReport(report);
        codes_->setReport(report);
        bits_->setEnabled(report && report->originalSize);
        bits_->setPlainText(input_.bits);
    }

    // Playground bits changed - decode using the codebook from the source text.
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
        setSaveAvailable(available_);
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

    // Playground animation - link the selected byte to its bit range and tree path.
    void traceByte(int index)
    {
        offsets_.clear();
        activeBit_ = -1;
        source_->setExtraSelections({});
        decoded_->setExtraSelections({});
        if (output_.ranges.empty()) {
            bits_->setExtraSelections({});
            trace_->clear();
            tree_->traceSymbol(-1);
            codes_->traceSymbol(-1);
            return;
        }
        const auto [begin, end] = output_.ranges[index];
        const auto byte = static_cast<core::Byte>(output_.bytes[index]);
        const auto code = codeword(input_.report->codes[byte]);
        for (int i = begin; i < end; ++i) {
            if (!bits_->document()->characterAt(i).isSpace()) { offsets_.push_back(i); }
        }
        byteCaption_ = tr("Byte %1     ·     %2 → %3").arg(index + 1).arg(code, shortSymbol(byte));
        trace_->setText(tr("%1     ·     Positions %2–%3").arg(byteCaption_).arg(begin + 1).arg(end));
        highlight(bits_, begin, end);
        const auto& bytes = output_.bytes;
        if (bytes.isValidUtf8()) {
            // Text cursors count UTF-16 units. Each byte in a multibyte
            // character highlights the same complete character.
            int first = index;
            while (first > 0 && (bytes[first] & 0xc0) == 0x80) { --first; }
            // Keep vowel signs, combining marks and joined emoji with their base character.
            const QString decoded = decoded_->toPlainText();
            QTextBoundaryFinder grapheme(QTextBoundaryFinder::Grapheme, decoded);
            const auto position = QString::fromUtf8(bytes.constData(), first).size();
            if (position >= decoded.size()) { return; }
            grapheme.setPosition(position);
            if (!grapheme.isAtBoundary()) { grapheme.toPreviousBoundary(); }
            const int from = int(grapheme.position());
            const int to = int(grapheme.toNextBoundary());
            if (to <= decoded_->toPlainText().size()) {
                highlight(decoded_, from, to);
                if (bytes == source_->toPlainText().toUtf8()) { highlight(source_, from, to); }
            }
        } else {
            highlight(decoded_, index * 3, index * 3 + 2);
        }
        tree_->traceSymbol(byte);
        codes_->traceSymbol(byte);
    }

    void animateByte(qreal progress)
    {
        if (offsets_.empty()) { return; }
        const int count = int(offsets_.size());
        const qreal edges = count * std::clamp((progress - .04) / .78, 0., 1.);
        tree_->traceProgress(edges);
        const int bit = int(edges);
        if (activeBit_ == bit) { return; }
        activeBit_ = bit;
        highlight(bits_, offsets_.front(), offsets_.back() + 1);
        if (bit == count) {
            trace_->setText(tr("%1     ·     Leaf reached").arg(byteCaption_));
            return;
        }
        const auto offset = offsets_[bit];
        auto selections = bits_->extraSelections();
        QTextEdit::ExtraSelection cursor;
        cursor.cursor = QTextCursor(bits_->document());
        cursor.cursor.setPosition(offset);
        cursor.cursor.setPosition(offset + 1, QTextCursor::KeepAnchor);
        cursor.format.setBackground(QColor("#ffcf70"));
        cursor.format.setForeground(QColor("#172e2a"));
        selections.append(cursor);
        bits_->setExtraSelections(selections);
        const bool right = bits_->document()->characterAt(offset) == '1';
        trace_->setText(tr("%1     ·     Bit %2 of %3     ·     %4").arg(byteCaption_).arg(bit + 1).arg(count)
            .arg(right ? tr("1 → Right") : tr("0 ← Left")));
    }

    QPlainTextEdit *source_, *bits_, *decoded_;
    std::vector<int> offsets_;
    int activeBit_{-1};
    QString byteCaption_;
    QPushButton* save_;
    QPushButton* saveBits_;
    bool available_{true};
    QLabel *summary_, *status_, *trace_;
    Playback* playback_;
    CompressionAnalysis* tree_;
    CompressionAnalysis* codes_;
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
    playground_ = new Playground(this);
    add(tr("Playground"), "labPlayground", playground_);
    tabs->addStretch();
    connect(choices, &QButtonGroup::idClicked, pages, &QStackedLayout::setCurrentIndex);
    explorerTab_->setChecked(true);
    setReport({});
}

void LabPage::setSaveAvailable(bool available) { playground_->setSaveAvailable(available); }

// View in tree - switch to Tree Explorer and highlight the requested byte.
void LabPage::showExplorer(int symbol)
{
    explorerTab_->click();
    if (symbol >= 0) { explorer_->traceSymbol(symbol); }
}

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
