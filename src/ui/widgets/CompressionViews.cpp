#include "CompressionViews.hpp"
#include "StudioArtwork.hpp"

#include "application/services/Inspection.hpp"
#include "persistence/settings/Preferences.hpp"
#include "ui/themes/StudioStyle.hpp"

#include <QAbstractTableModel>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <utility>

namespace entrelis::ui {
namespace {

QString text(const char* source)
{
    return QCoreApplication::translate("CompressionStudio", source);
}

} // namespace

QString shortSymbol(unsigned symbol)
{
    if (symbol == 32) { return text("SP"); }
    if (symbol == 10) { return text("LF"); }
    if (symbol == 13) { return text("CR"); }
    if (symbol == 9) { return text("Tab"); }
    if (symbol > 32 && symbol < 127) { return QString(QChar(symbol)); }
    return QStringLiteral("x%1").arg(symbol, 2, 16, QLatin1Char('0')).toUpper();
}

static QString symbolName(unsigned symbol)
{
    const auto hex = QStringLiteral("0x%1").arg(symbol, 2, 16, QLatin1Char('0'));
    if (symbol == 32) { return text("%1 (space)").arg(hex); }
    if (symbol == 10) { return text("%1 (line feed)").arg(hex); }
    if (symbol == 13) { return text("%1 (return)").arg(hex); }
    if (symbol == 9) { return text("%1 (tab)").arg(hex); }
    if (symbol > 32 && symbol < 127) { return QStringLiteral("%1  '%2'").arg(hex, QChar(symbol)); }
    return hex;
}

QString codeword(const core::CanonicalCode& code)
{
    QString result;
    result.reserve(static_cast<qsizetype>(code.size()));
    for (const auto bit : code) { result += QLatin1Char(bit ? '1' : '0'); }
    return result;
}

namespace {

class SymbolModel final : public QAbstractTableModel
{
public:
    SymbolModel(bool canonical, bool compact, QObject* parent)
        : QAbstractTableModel(parent), canonical_(canonical), compact_(compact) {}

    void setReport(format::CompressionSnapshot report)
    {
        beginResetModel();
        report_ = std::move(report);
        symbols_.clear();
        maximum_ = 0;
        if (report_) {
            for (unsigned i = 0; i < report_->frequencies.size(); ++i) {
                const auto count = report_->frequencies[i];
                if (count != 0) { symbols_.push_back(i); }
                maximum_ = std::max(maximum_, count);
            }
            if (compact_) {
                std::stable_sort(symbols_.begin(), symbols_.end(), [this](unsigned a, unsigned b) {
                    return report_->frequencies[a] > report_->frequencies[b];
                });
            }
        }
        endResetModel();
    }

    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : static_cast<int>(symbols_.size()); }
    int columnCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : 5; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) { return {}; }
        if (compact_) {
            const std::array headings{text("Char"), text("Byte"), canonical_ ? text("Code") : text("Count"),
                canonical_ ? text("Length") : text("Share"), text("Bits")};
            return headings.at(section);
        }
        switch (section) {
        case 0: return text("Symbol");
        case 1: return text("Byte");
        case 2: return canonical_ ? text("Canonical code") : text("Count");
        case 3: return canonical_ ? text("Length") : text("Frequency");
        case 4: return canonical_ ? text("Bits contributed") : text("Distribution");
        default: return {};
        }
    }

    QVariant data(const QModelIndex& index, int role) const override
    {
        if (role == Qt::TextAlignmentRole) { return int(Qt::AlignCenter); }
        if (canonical_ && index.column() == 2 && role == Qt::FontRole) {
            QFont font("Consolas");
            font.setBold(true);
            font.setPixelSize(15);
            return font;
        }
        if (canonical_ && index.column() == 2 && role == Qt::ForegroundRole) {
            return QColor(darkTheme(*static_cast<QWidget*>(parent())) ? "#83f4c6" : light::emerald);
        }
        if (!index.isValid() || (role != Qt::DisplayRole && role != Qt::UserRole && role != Qt::ToolTipRole)) { return {}; }
        const auto symbol = symbols_[index.row()];
        const auto count = report_->frequencies[symbol];
        const auto probability = static_cast<double>(count) / static_cast<double>(report_->originalSize);
        const bool raw = role == Qt::UserRole;
        switch (index.column()) {
        case 0: return raw ? QVariant(symbol) : QVariant(compact_ && role == Qt::DisplayRole ? shortSymbol(symbol) : symbolName(symbol));
        case 1: return symbol;
        case 2: return canonical_ ? QVariant(codeword(report_->codes[symbol])) : QVariant::fromValue<qulonglong>(count);
        case 3:
            if (canonical_) { return static_cast<int>(report_->codes[symbol].size()); }
            return raw ? QVariant(probability) : QVariant(QStringLiteral("%1%").arg(100 * probability, 0, 'f', 1));
        case 4:
            if (canonical_) { return QVariant::fromValue<qulonglong>(count * report_->codes[symbol].size()); }
            return raw ? QVariant(static_cast<double>(count) / static_cast<double>(maximum_)) : QVariant{};
        default: return {};
        }
    }

private:
    bool canonical_;
    bool compact_;
    format::CompressionSnapshot report_;
    std::vector<unsigned> symbols_;
    std::uint64_t maximum_{};
};

class FrequencyBar final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        auto bar = option.rect.adjusted(8, 7, -8, -7);
        if (bar.width() <= 0 || bar.height() <= 0) { return; }
        const auto ratio = index.data(Qt::UserRole).toDouble();
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setBrush(option.palette.color(QPalette::AlternateBase));
        painter->drawRoundedRect(bar, 3, 3);
        bar.setWidth(std::max(1, qRound(bar.width() * ratio)));
        QLinearGradient fill(bar.topLeft(), bar.topRight());
        const bool dark = option.widget && darkTheme(*option.widget);
        fill.setColorAt(0, QColor(dark ? "#149477" : light::pineTeal));
        fill.setColorAt(1, QColor(dark ? "#8fc953" : light::emerald));
        painter->setBrush(fill);
        painter->drawRoundedRect(bar, 3, 3);
        painter->restore();
    }
};

// Leave untouched columns flexible. A dragged column keeps its width in logical pixels.
class SymbolHeader final : public QHeaderView
{
public:
    SymbolHeader(QTableView* table, bool compact, int columns)
        : QHeaderView(Qt::Horizontal, table), table_(table), compact_(compact),
          widths_(preferences::panelSizes(table->objectName()))
    {
        table->setHorizontalHeader(this);
        setSectionsClickable(true);
        setMinimumSectionSize(compact ? 32 : 78);
        setSectionResizeMode(QHeaderView::Interactive);
        setSectionResizeMode(columns - 1, QHeaderView::Stretch);
        if (widths_.size() != columns - 1) { widths_.fill(0, columns - 1); }
        connect(this, &QHeaderView::sectionResized, this, [this](int column, int, int width) {
            if (fitting_ || column >= widths_.size() || width <= 0) { return; }
            widths_[column] = width;
            preferences::setPanelSizes(table_->objectName(), widths_);
            // Keep the edge under the pointer by adjusting only the columns to its right.
            fitColumns(column + 1);
        });
    }

    void resetWidths()
    {
        widths_.fill(0);
        preferences::setPanelSizes(table_->objectName(), {});
        fitColumns();
    }

    void setLongCodes(bool enabled)
    {
        longCodes_ = enabled;
        fitColumns();
    }

private:
    void resizeEvent(QResizeEvent* event) override
    {
        QHeaderView::resizeEvent(event);
        fitColumns();
    }

    void fitColumns(int first = 0)
    {
        if (fitting_ || widths_.isEmpty() || !viewport()->width()) { return; }
        const QScopedValueRollback guard(fitting_, true);
        int available = viewport()->width() - sectionPosition(first);
        int flexible = 1; // The last column absorbs the remaining space.
        const auto fitContent = [this](int i) {
            return !compact_ && (i == 1 || i == 3 || (i == 2 && longCodes_));
        };
        for (int i = first; i < widths_.size(); ++i) {
            if (widths_[i]) { resizeSection(i, widths_[i]); }
            else if (fitContent(i)) { table_->resizeColumnToContents(i); }
            else { ++flexible; continue; }
            available -= sectionSize(i);
        }
        for (int i = first; i < widths_.size(); ++i) {
            if (widths_[i] || fitContent(i)) { continue; }
            const int size = std::max(minimumSectionSize(), qRound(double(available) / flexible));
            resizeSection(i, size);
            available -= size;
            --flexible;
        }
    }

    QTableView* table_;
    bool compact_;
    QList<int> widths_;
    bool longCodes_{};
    bool fitting_{};
};

class TreeView final : public QGraphicsView
{
public:
    explicit TreeView(QWidget* parent) : QGraphicsView(parent)
    {
        setScene(new QGraphicsScene(this));
        setRenderHint(QPainter::Antialiasing);
        setDragMode(ScrollHandDrag);
        setTransformationAnchor(AnchorUnderMouse);
        setMinimumSize(100, 100);
        setAccessibleName(text("Canonical Huffman tree"));
    }

    void showScale(QLabel* percent)
    {
        percent_ = percent;
        updateScale();
    }

    void updateScale()
    {
        if (percent_) { percent_->setText(text("%1%").arg(qRound(100. * transform().m11()))); }
    }

    void fit()
    {
        fitting_ = true;
        if (!populated_) { return; }
        const auto bounds = sceneRect();
        const auto scale = std::min({(viewport()->width() - 4.) / bounds.width(),
            (viewport()->height() - 4.) / bounds.height(), 1.5});
        if (scale <= 0) { return; }
        setTransform(QTransform::fromScale(scale, scale));
        centerOn(bounds.center());
        updateScale();
    }

    void zoom(double factor)
    {
        fitting_ = false;
        const auto current = transform().m11();
        if ((factor > 1.0 && current < 5.) || (factor < 1.0 && current > 0.01)) { scale(factor, factor); updateScale(); }
    }

    void trace(const QString& code)
    {
        const QColor highlight(darkTheme(*this) ? "#31b77b" : light::emerald);
        for (auto* item : scene()->items()) {
            if (auto* line = qgraphicsitem_cast<QGraphicsLineItem*>(item)) {
                const bool active = code.startsWith(line->data(1).toString());
                line->setPen(active ? QPen(highlight, 4) : QPen(edgeColor_, 2.1));
            }
        }
    }

    void selectSymbol(int symbol)
    {
        if (symbol < 0) { scene()->clearSelection(); return; }
        for (auto* item : scene()->items()) {
            if (!item->data(2).isValid() || item->data(2).toInt() != symbol) { continue; }
            scene()->clearSelection();
            item->setSelected(true);
            if (isVisible() && transform().m11() < 0.48) {
                fitting_ = false;
                resetTransform();
            }
            updateScale();
            ensureVisible(item);
            return;
        }
    }

    void refreshColors(const format::CompressionSnapshot& report)
    {
        if (!report || !populated_) { return; }
        const auto selected = scene()->selectedItems();
        const auto prefix = selected.isEmpty() ? QVariant{} : selected.first()->data(1);
        const auto wasFitted = fitting_;
        const auto scale = transform();
        const auto center = mapToScene(viewport()->rect().center());
        setReport(report);
        if (!wasFitted) {
            fitting_ = false;
            setTransform(scale);
            centerOn(center);
            updateScale();
        }
        if (prefix.isValid()) {
            for (auto* node : scene()->items()) {
                if (node->flags().testFlag(QGraphicsItem::ItemIsSelectable) && node->data(1) == prefix) {
                    node->setSelected(true);
                    break;
                }
            }
        }
    }

    void setReport(const format::CompressionSnapshot& report)
    {
        scene()->clear();
        resetTransform();
        setSceneRect(0, 0, 1, 1);
        updateScale();
        populated_ = report && report->originalSize;
        if (!populated_) { return; }
        const auto nodes = application::canonicalTree(*report);
        const double spacing = std::clamp(report->uniqueSymbols() * 5.5, 72., 180.);
        const bool dark = darkTheme(*this);
        const QColor foreground(dark ? "#f9fcf8" : light::pineTeal);
        const QColor bitInk(dark ? "#f9fcf8" : light::mossSlate);
        edgeColor_ = QColor(dark ? "#d3e4df" : "#6E8A80");
        const QColor green(dark ? "#acd678" : "#74A892");
        const QColor blue(dark ? "#8acbf1" : "#78A9BC");
        QFont font("Segoe UI");
        font.setPixelSize(20);
        font.setWeight(QFont::DemiBold);
        const auto layoutNode = [&](auto&& self, std::size_t id, const QString& prefix, int& leaf) -> QPointF {
            const auto& node = nodes[id];
            const auto left = node.left ? std::optional{self(self, *node.left, prefix + "0", leaf)} : std::nullopt;
            const auto right = node.right ? std::optional{self(self, *node.right, prefix + "1", leaf)} : std::nullopt;
            const QPointF center(left && right ? (left->x() + right->x()) / 2.0 : left ? left->x()
                : right ? right->x() : leaf++ * 92.0, prefix.size() * spacing);
            const auto edge = [&](const std::optional<QPointF>& child, int bit) {
                if (!child) { return; }
                auto* branch = scene()->addLine(QLineF(center, *child), QPen(edgeColor_, 2.1));
                branch->setData(1, prefix + QString::number(bit));
                branch->setZValue(-1);
                auto* label = scene()->addSimpleText(QString::number(bit), font);
                label->setBrush(bitInk);
                const auto middle = (center + *child) / 2.0;
                const auto normal = QLineF(center, *child).normalVector().unitVector();
                label->setPos(middle - label->boundingRect().center()
                    + (normal.p2() - normal.p1()) * (bit ? 14. : -14.));
            };
            edge(left, 0);
            edge(right, 1);
            const auto detail = node.symbol ? text("%1   •   Count %2   •   Code %3").arg(symbolName(*node.symbol))
                .arg(node.frequency).arg(codeword(report->codes[*node.symbol])) : text("Internal node   •   Count %1").arg(node.frequency);
            const auto caption = node.symbol ? QStringLiteral("%1:%2").arg(shortSymbol(*node.symbol)).arg(node.frequency)
                                             : QString::number(node.frequency);
            auto* label = scene()->addSimpleText(caption, font);
            label->setBrush(!id ? QColor(dark ? "#192726" : "#FFFFFF") : foreground);
            const auto labelBounds = label->boundingRect();
            const qreal height = node.symbol ? 37 : id ? 46 : 58;
            const qreal width = std::max(height, std::min(84., labelBounds.width() + 20.));
            const auto scale = std::min(1., (width - 12.) / labelBounds.width());
            label->setScale(scale);
            label->setPos(center - labelBounds.center() * scale);
            QPainterPath shape;
            const QRectF rect(center.x()-width/2, center.y()-height/2, width, height);
            shape.addRoundedRect(rect, height/2, height/2);
            QLinearGradient fill(rect.topLeft(), rect.bottomLeft());
            if (!id) {
                fill.setColorAt(0, QColor(dark ? "#e4fff1" : light::emerald));
                fill.setColorAt(1, QColor(dark ? "#92ecd2" : light::pineTeal));
            } else if (node.symbol) {
                fill.setColorAt(0, QColor(dark ? "#437b41" : "#E4F2EA"));
                fill.setColorAt(1, QColor(dark ? "#214d30" : light::teaGreen));
            } else {
                fill.setColorAt(0, QColor(dark ? "#357fb0" : "#E4F2F7"));
                fill.setColorAt(1, QColor(dark ? "#1b4466" : light::paleSky));
            }
            const auto stroke = !id ? QColor(dark ? "#c5fce8" : light::pineTeal) : node.symbol ? green : blue;
            auto* shadow = scene()->addPath(shape.translated(0, 3), Qt::NoPen,
                QColor(5, 26, 17, dark ? 85 : 26));
            shadow->setAcceptedMouseButtons(Qt::NoButton);
            auto* box = scene()->addPath(shape, QPen(stroke, 1.4), fill);
            label->setZValue(1);
            label->setAcceptedMouseButtons(Qt::NoButton);
            box->setFlag(QGraphicsItem::ItemIsSelectable);
            box->setData(0, detail);
            box->setData(1, prefix);
            if (node.symbol) { box->setData(2, int(*node.symbol)); }
            box->setToolTip(detail);
            label->setToolTip(detail);
            return center;
        };
        int leaf = 0;
        layoutNode(layoutNode, 0, {}, leaf);
        setSceneRect(scene()->itemsBoundingRect().adjusted(-10, -9, 10, 9));
        fit();
    }

protected:
    void drawBackground(QPainter* painter, const QRectF&) override
    {
        painter->save();
        painter->resetTransform();
        paintTreeBackdrop(*painter, viewport()->rect(), darkTheme(*this));
        if (!populated_) {
            painter->setOpacity(0.38);
            painter->drawPixmap(viewport()->rect().center() - QPoint(26, 26),
                artwork(Glyph::Tree, QColor(darkTheme(*this) ? "#c2e7a4" : light::emerald), 52));
        }
        painter->restore();
    }

    void showEvent(QShowEvent* event) override
    {
        QGraphicsView::showEvent(event);
        if (fitting_) { fit(); }
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QGraphicsView::resizeEvent(event);
        if (fitting_) { fit(); }
    }

    void wheelEvent(QWheelEvent* event) override
    {
        if (event->angleDelta().y() == 0) { QGraphicsView::wheelEvent(event); return; }
        zoom(event->angleDelta().y() > 0 ? 1.2 : 1.0 / 1.2);
        event->accept();
    }

private:
    QLabel* percent_{};
    QColor edgeColor_;
    bool populated_{};
    bool fitting_{true};
};

} // namespace

CompressionAnalysis::CompressionAnalysis(QWidget* parent, View view, bool compact) : QWidget(parent)
{
    setProperty("role", "card");
    setAttribute(Qt::WA_StyledBackground);
    const bool canonical = view == View::Codes;
    const bool treeView = view != View::Frequencies && view != View::Codes;
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(compact ? QMargins(1, 1, 1, 6) : QMargins(15, 12, 15, 12));
    layout->setSpacing(compact ? 0 : 9);
    auto* titleBar = new QWidget;
    auto* toolbar = new QHBoxLayout(titleBar);
    toolbar->setContentsMargins(0, 0, 0, 0);
    toolbar->setSpacing(6);
    if (compact) {
        titleBar->setProperty("role", "panelHeading");
        titleBar->setProperty("tree", treeView);
        titleBar->setObjectName("studioHeading");
        titleBar->setFixedHeight(39);
        toolbar->setContentsMargins(12, 4, 10, 4);
        auto* icon = new QLabel;
        icon->setProperty("inverted", treeView);
        icon->setFixedSize(19, 19);
        decorate(icon, treeView ? Glyph::Tree : canonical ? Glyph::Layers : Glyph::Bars);
        toolbar->addWidget(icon);
    }
    const auto title = treeView ? tr("Huffman Tree") :
        canonical ? (compact ? tr("Huffman Code Table") : tr("Code Table")) :
                    (compact ? tr("Character Frequency") : tr("Frequency Analysis"));
    auto* heading = new QLabel(title, this);
    heading->setProperty("role", compact ? "sectionHeading" : "pageHeading");
    toolbar->addWidget(heading);
    toolbar->addStretch();
    layout->addWidget(titleBar);
    if (!treeView) {
        auto* page = this;
        auto* search = new QLineEdit(page);
        search->setObjectName(canonical ? "codeFilter" : "frequencyFilter");
        search->setPlaceholderText(tr("Filter symbols..."));
        search->setAccessibleName(tr("Filter symbols"));
        auto* empty = new QLabel(page);
        auto* prefix = new QLabel(tr("Prefix-free"), page);
        prefix->setProperty("role", "panelNote");
        toolbar->addWidget(prefix);
        auto* verified = new QLabel(tr("✓"), page);
        verified->setAlignment(Qt::AlignCenter);
        verified->setProperty("role", "verified");
        verified->setToolTip(tr("Prefix-free codebook"));
        verified->setFixedSize(20, 20);
        toolbar->addWidget(verified);
        auto* model = new SymbolModel(canonical, compact, page);
        auto* proxy = new QSortFilterProxyModel(page);
        proxy->setSourceModel(model);
        proxy->setFilterKeyColumn(-1);
        proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
        proxy->setSortRole(Qt::UserRole);
        auto* table = new QTableView(page);
        table->setObjectName(compact ? (canonical ? "studioCodes" : "studioFrequencies") :
            (canonical ? "compressionCodeTable" : "compressionFrequencyTable"));
        table->setModel(proxy);
        auto* header = new SymbolHeader(table, compact, compact && !canonical ? 4 : 5);
        connect(table, &QTableView::clicked, this, [this](const QModelIndex& index) {
            emit symbolPicked(index.siblingAtColumn(1).data(Qt::UserRole).toInt());
        });
        table->setSortingEnabled(true);
        if (compact) {
            table->sortByColumn(-1, Qt::AscendingOrder);
        } else {
            table->sortByColumn(canonical ? 3 : 2, canonical ? Qt::AscendingOrder : Qt::DescendingOrder);
        }
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->verticalHeader()->hide();
        if (canonical) {
            table->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        } else {
            table->setItemDelegateForColumn(4, new FrequencyBar(table));
        }
        search->setMaximumWidth(190);
        toolbar->addWidget(search);
        empty->setWordWrap(true);
        empty->setProperty("role", "muted");
        table->setShowGrid(false);
        table->setAlternatingRowColors(true);
        table->verticalHeader()->setDefaultSectionSize(36);
        if (compact) {
            search->hide();
            table->setCursor(Qt::PointingHandCursor);
            if (!canonical) { table->hideColumn(4); }
            table->verticalHeader()->setMinimumSectionSize(18);
            table->verticalHeader()->setDefaultSectionSize(25);
            table->setWordWrap(false);
            table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
            empty->setContentsMargins(14, 8, 14, 8);
            empty->setAlignment(Qt::AlignCenter);
            table->setMinimumHeight(50);
        }
        layout->addWidget(empty, compact ? 1 : 0);
        layout->addWidget(table, 1);
        connect(search, &QLineEdit::textChanged, proxy, &QSortFilterProxyModel::setFilterFixedString);
        updateView_ = [=, this](const format::CompressionSnapshot& report) {
            search->clear();
            model->setReport(report);
            const bool populated = model->rowCount() != 0;
            header->setLongCodes(canonical && !compact && report &&
                std::any_of(report->codes.begin(), report->codes.end(), [](const auto& code) { return code.size() > 16; }));
            empty->setText(report ? tr("The source contains no bytes.") : canonical
                ? tr("Build Tree assigns a binary code to each distinct byte.")
                : tr("Open a file and choose Build Tree to count its bytes."));
            empty->setVisible(!populated);
            prefix->setVisible(populated && canonical && !compact);
            verified->setVisible(populated && canonical);
            search->setEnabled(populated);
            if (compact) {
                table->verticalHeader()->setSectionResizeMode(model->rowCount() >= 5 && model->rowCount() <= 10
                    ? QHeaderView::Stretch : QHeaderView::Fixed);
                table->setVisible(populated);
            }
        };
    } else {
        auto* treePage = this;
        auto* tree = new TreeView(treePage);
        tree->setObjectName(view == View::PlaygroundTree ? "playgroundTree" :
            view == View::LessonTree ? "lessonTree" : compact ? "studioTree" : "labTree");
        tree->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        auto* details = new QLabel(treePage);
        const auto addTool = [&](const QString& caption, const QString& name, auto action) {
            auto* button = new QPushButton(caption, treePage);
            button->setAccessibleName(name);
            button->setToolTip(name);
            if (compact) {
                button->setProperty("role", "mini");
                button->setFixedSize(26, 24);
            }
            connect(button, &QPushButton::clicked, tree, action);
            toolbar->addWidget(button);
            return button;
        };
        auto* zoomOut = addTool(compact ? tr("−") : tr("Zoom out"), tr("Zoom out"), [tree] { tree->zoom(1.0 / 1.2); });
        auto* percent = new QLabel;
        percent->setProperty("role", "legend");
        percent->setMinimumWidth(38);
        percent->setAlignment(Qt::AlignCenter);
        toolbar->addWidget(percent);
        tree->showScale(percent);
        auto* zoomIn = addTool(compact ? tr("+") : tr("Zoom in"), tr("Zoom in"), [tree] { tree->zoom(1.2); });
        auto* fit = addTool(compact ? QString{} : tr("Fit tree"), tr("Fit tree"), [tree] { tree->fit(); });
        if (compact) {
            fit->setObjectName(view == View::Tree ? "fitTree" : "fitLabTree");
            fit->setProperty("inverted", true);
            decorate(fit, Glyph::Fit);
        }
        trace_ = [tree](int symbol) { tree->selectSymbol(symbol); };
        refreshTree_ = [this, tree] { tree->refreshColors(report_); };
        details->setWordWrap(true);
        details->setProperty("role", compact ? "legend" : "muted");
        details->setTextFormat(Qt::PlainText);
        if (compact) {
            details->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            details->setAlignment(Qt::AlignCenter);
            details->setContentsMargins(5, 3, 5, 3);
        }
        layout->addWidget(tree, 1);
        layout->addWidget(details);
        connect(tree->scene(), &QGraphicsScene::selectionChanged, details, [tree, details] {
            const auto items = tree->scene()->selectedItems();
            tree->trace(items.isEmpty() ? QString{} : items.front()->data(1).toString());
            if (!items.isEmpty()) { details->setText(items.front()->data(0).toString()); }
            else { details->setText(text("Left = 0     •     Right = 1     •     Leaf = byte and count")); }
        });
        updateView_ = [=, this](const format::CompressionSnapshot& report) {
            tree->setReport(report);
            const bool populated = report && report->originalSize;
            for (auto* button : {zoomOut, zoomIn, fit}) { button->setEnabled(populated); }
            percent->setVisible(populated);
            if (!populated) {
                details->setText(report ? tr("Empty files have no tree.") : tr("Choose Build Tree to see the branches."));
            } else if (compact) {
                details->setText(report->uniqueSymbols() > 10 ? tr("Select a row to zoom to a symbol  •  Scroll to zoom")
                    : tr("Left = 0     •     Right = 1     •     Leaf = byte and count"));
            } else {
                details->setText(tr("Canonical codes   •   Drag to pan, scroll to zoom, and select a node to inspect it."));
            }
        };
    }
    setReport({});
}

void CompressionAnalysis::traceSymbol(int symbol)
{
    if (trace_) { trace_(symbol); }
}

void CompressionAnalysis::refreshTheme()
{
    if (refreshTree_) { refreshTree_(); }
}

void CompressionAnalysis::resetColumns()
{
    if (auto* table = findChild<QTableView*>()) {
        static_cast<SymbolHeader*>(table->horizontalHeader())->resetWidths();
    }
}

void CompressionAnalysis::setReport(format::CompressionSnapshot report)
{
    report_ = std::move(report);
    updateView_(report_);
}

} // namespace entrelis::ui
