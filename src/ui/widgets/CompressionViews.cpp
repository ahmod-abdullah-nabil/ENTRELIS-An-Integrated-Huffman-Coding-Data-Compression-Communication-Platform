#include "CompressionViews.hpp"
#include "CodeCellDelegate.hpp"
#include "StudioArtwork.hpp"

#include "application/services/Inspection.hpp"
#include "persistence/settings/Preferences.hpp"
#include "ui/themes/StudioStyle.hpp"

#include <QAbstractTableModel>
#include <QCoreApplication>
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
#include <QVariantAnimation>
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
                if (count || (canonical_ && !report_->codes[i].empty())) { symbols_.push_back(i); }
                const auto amount = canonical_ ? count * report_->codes[i].size() : count;
                maximum_ = std::max(maximum_, amount);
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
    int columnCount(const QModelIndex& parent = {}) const override
    {
        if (parent.isValid()) { return 0; }
        return canonical_ && !compact_ ? 6 : 5;
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) { return {}; }
        if (compact_) {
            const std::array headings{text("Symbol"), text("Byte"), canonical_ ? text("Code") : text("Count"),
                canonical_ ? text("Length") : text("Share"), text("Bits")};
            return headings.at(section);
        }
        switch (section) {
        case 0: return text("Symbol");
        case 1: return text("Byte");
        case 2: return text("Count");
        case 3: return canonical_ ? text("Canonical code") : text("Frequency");
        case 4: return canonical_ ? text("Length") : text("Distribution");
        case 5: return text("Bits contributed");
        default: return {};
        }
    }

    // Frequency / Codebook rows - provide counts, codes, and the count-times-length contribution.
    QVariant data(const QModelIndex& index, int role) const override
    {
        if (role == Qt::TextAlignmentRole) { return int(Qt::AlignCenter); }
        if (!index.isValid()) { return {}; }
        const int codeColumn = compact_ ? 2 : 3;
        if (canonical_ && index.column() == codeColumn && role == Qt::FontRole) {
            QFont font("Consolas");
            font.setBold(true);
            font.setPixelSize(15);
            return font;
        }
        if (canonical_ && index.column() == codeColumn && role == Qt::ForegroundRole) {
            return QColor(darkTheme(*static_cast<QWidget*>(parent())) ? "#83f4c6" : light::emerald);
        }
        const auto symbol = symbols_[index.row()];
        const auto count = report_->frequencies[symbol];
        const auto& code = report_->codes[symbol];
        if (role == CodeCellDelegate::MaximumRole) { return QVariant::fromValue<qulonglong>(maximum_); }
        if (role != Qt::DisplayRole && role != Qt::UserRole && role != Qt::ToolTipRole) { return {}; }
        const bool raw = role == Qt::UserRole;
        if (index.column() == 0) {
            if (raw) { return symbol; }
            return (compact_ || canonical_) && role == Qt::DisplayRole ? shortSymbol(symbol) : symbolName(symbol);
        }
        if (index.column() == 1) { return symbol; }
        if (canonical_ && index.column() >= codeColumn) {
            if (index.column() == codeColumn) { return codeword(code); }
            if (index.column() == codeColumn + 1) { return static_cast<int>(code.size()); }
            if (role == Qt::ToolTipRole) {
                return text("%1 × %2 = %3 bits. Bars compare with the largest contribution (%4 bits).")
                    .arg(count).arg(code.size()).arg(count * code.size()).arg(maximum_);
            }
            return QVariant::fromValue<qulonglong>(count * code.size());
        }
        if (index.column() == 2) { return QVariant::fromValue<qulonglong>(count); }
        const auto probability = static_cast<double>(count) / static_cast<double>(report_->originalSize);
        if (index.column() == 3) { return raw ? QVariant(probability) : QVariant(QStringLiteral("%1%").arg(100 * probability, 0, 'f', 1)); }
        return raw ? QVariant(static_cast<double>(count) / static_cast<double>(maximum_)) : QVariant{};
    }

private:
    bool canonical_;
    bool compact_;
    format::CompressionSnapshot report_;
    std::vector<unsigned> symbols_;
    std::uint64_t maximum_{};
};

class CodeFilter final : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

    // Codebook search - prepare the query used to filter byte and code fields.
    void search(const QString& query)
    {
        beginFilterChange();
        query_ = query.trimmed();
        // One Unicode character may occupy several rows of this byte-based codebook.
        const auto utf8 = query_.toUtf8();
        unicodeBytes_ = utf8.size() > query_.size() ? utf8 : QByteArray{};
        endFilterChange(Direction::Rows);
    }

private:
    bool filterAcceptsRow(int row, const QModelIndex& parent) const override
    {
        if (query_.isEmpty()) { return true; }
        const auto byte = sourceModel()->index(row, 1, parent).data().toUInt();
        if (!unicodeBytes_.isEmpty()) { return unicodeBytes_.contains(static_cast<char>(byte)); }
        if (query_.startsWith("0x", Qt::CaseInsensitive)) {
            return symbolName(byte).startsWith(query_, Qt::CaseInsensitive);
        }
        if (shortSymbol(byte).compare(query_, Qt::CaseInsensitive) == 0 ||
            QString::number(byte) == query_) { return true; }
        if (query_.size() > 1 && symbolName(byte).mid(4).contains(query_, Qt::CaseInsensitive)) { return true; }
        return sourceModel()->index(row, 3, parent).data().toString() == query_;
    }

    QString query_;
    QByteArray unicodeBytes_;
};

class FrequencyBar final : public QStyledItemDelegate
{
public:
    explicit FrequencyBar(QTableView* table) : QStyledItemDelegate(table), table_(table)
    {
        motion_.setDuration(600);
        motion_.setStartValue(0.0);
        motion_.setEndValue(1.0);
        connect(&motion_, &QVariantAnimation::valueChanged, this, [this] {
            table_->viewport()->update(table_->columnViewportPosition(4), 0,
                                       table_->columnWidth(4), table_->viewport()->height());
        });
        connect(table->model(), &QAbstractItemModel::modelReset, this, &FrequencyBar::reveal);
        table->installEventFilter(this);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        const int height = std::min(10, option.rect.height() - 4);
        QRectF bar(option.rect.left() + 12, option.rect.top() + (option.rect.height() - height) / 2,
                   option.rect.width() - 24, height);
        if (bar.width() <= 0 || bar.height() <= 0) { return; }
        const bool dark = darkTheme(*table_);
        double ratio = index.data(Qt::UserRole).toDouble();
        if (motion_.state() == QAbstractAnimation::Running) {
            const int delay = std::min(index.row(), 14) * 10;
            const double t = std::clamp((motion_.currentTime() - delay) / 460.0, 0.0, 1.0);
            ratio *= 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
        }
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setBrush(QColor(dark ? "#304657" : "#dbe8e4"));
        painter->drawRoundedRect(bar, 5, 5);
        if (ratio > 0) {
            bar.setWidth(std::max(1.0, bar.width() * ratio));
            QLinearGradient fill(bar.topLeft(), bar.topRight());
            fill.setColorAt(0, QColor(dark ? "#1ba5aa" : light::pineTeal));
            fill.setColorAt(1, QColor(dark ? "#61e3c5" : light::emerald));
            painter->setBrush(fill);
            painter->drawRoundedRect(bar, 5, 5);
        }
        painter->restore();
    }

private:
    void reveal()
    {
        motion_.stop();
        if (table_->isVisible() && table_->model()->rowCount()) { motion_.start(); }
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == table_) {
            if (event->type() == QEvent::Show) { reveal(); }
            if (event->type() == QEvent::Hide) { motion_.stop(); }
            return false;
        }
        return QStyledItemDelegate::eventFilter(watched, event);
    }

    QTableView* table_;
    QVariantAnimation motion_{this};
};

// Leave untouched columns flexible. A dragged column keeps its width in logical pixels.
// Table resizing - remember resized columns and redistribute the remaining space.
class SymbolHeader final : public QHeaderView
{
public:
    SymbolHeader(QTableView* table, bool compact, bool canonical)
        : QHeaderView(Qt::Horizontal, table), table_(table), compact_(compact), canonical_(canonical),
          widths_(preferences::panelSizes(table->objectName()))
    {
        const int columns = compact && !canonical ? 4 : table->model()->columnCount();
        table->setHorizontalHeader(this);
        setSectionsClickable(true);
        setMinimumSectionSize(compact ? 32 : 78);
        setSectionResizeMode(QHeaderView::Interactive);
        setSectionResizeMode(columns - 1, QHeaderView::Stretch);
        // Preserve pre-Count column sizes from earlier versions of the Codebook.
        if (canonical && !compact && widths_.size() == 4) { widths_.insert(2, 0); }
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
        const auto weight = [this](int column) {
            // Reserve extra space for bit tiles at laptop widths.
            constexpr std::array compactWeights{17, 17, 26, 20, 20};
            if (!compact_ && !canonical_) { return column == 4 ? 9 : 4; }
            return compact_ && canonical_ ? compactWeights.at(column) : 1;
        };
        int flexible = weight(int(widths_.size())); // The last column absorbs the remaining space.
        const auto fitContent = [this](int i) {
            if (compact_) { return false; }
            return canonical_ && (i != 3 || longCodes_);
        };
        for (int i = first; i < widths_.size(); ++i) {
            if (widths_[i]) { resizeSection(i, widths_[i]); }
            else if (fitContent(i)) { table_->resizeColumnToContents(i); }
            else { flexible += weight(i); continue; }
            available -= sectionSize(i);
        }
        for (int i = first; i < widths_.size(); ++i) {
            if (widths_[i] || fitContent(i)) { continue; }
            int size = std::max(minimumSectionSize(), qRound(double(available) * weight(i) / flexible));
            if (!canonical_ && !compact_) { size = std::max(112, size); }
            if (canonical_ && !compact_) { size = std::clamp(available * 2 / 5, 145, 340); }
            resizeSection(i, size);
            available -= size;
            flexible -= weight(i);
        }
    }

    QTableView* table_;
    bool compact_;
    bool canonical_;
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

    ~TreeView() override
    {
        // Clearing selected items during scene destruction can emit selectionChanged.
        disconnect(selectionChanged_);
    }

    void showSelectionDetails(QLabel* details)
    {
        selectionChanged_ = connect(scene(), &QGraphicsScene::selectionChanged, details, [this, details] {
            const auto items = scene()->selectedItems();
            trace(items.isEmpty() ? QString{} : items.front()->data(1).toString());
            if (!items.isEmpty()) { details->setText(items.front()->data(0).toString()); }
            else { details->setText(text("Left = 0     •     Right = 1     •     Leaf = byte and count")); }
        });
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

    // Fit tree - scale the whole tree into the available viewport.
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

    // Tree zoom - change the view scale without rebuilding the tree.
    void zoom(double factor)
    {
        fitting_ = false;
        const auto current = transform().m11();
        if ((factor > 1.0 && current < 5.) || (factor < 1.0 && current > 0.01)) { scale(factor, factor); updateScale(); }
    }

    // Trace code - follow the canonical bit pattern from the root to its leaf.
    void trace(const QString& code)
    {
        travel_ = -1;
        route_.assign(code.size(), nullptr);
        const QColor highlight(darkTheme(*this) ? "#31b77b" : light::emerald);
        for (auto* item : scene()->items()) {
            if (auto* line = qgraphicsitem_cast<QGraphicsLineItem*>(item)) {
                const auto prefix = line->data(1).toString();
                const bool active = !prefix.isEmpty() && code.startsWith(prefix);
                if (active) { route_[prefix.size() - 1] = line; }
                line->setPen(active ? QPen(highlight, 4) : QPen(edgeColor_, 2.1));
            }
        }
        viewport()->update();
    }

    void traceProgress(qreal edges)
    {
        if (route_.empty()) { return; }
        if (travel_ < 0) {
            for (auto* line : route_) { line->setPen(QPen(edgeColor_, 2.1)); }
        }
        travel_ = std::clamp(edges, 0., qreal(route_.size()));
        if (!fitting_ && isVisible()) {
            const int index = std::min(int(travel_), int(route_.size()) - 1);
            const auto point = route_[index]->line().pointAt(travel_ - index);
            ensureVisible(QRectF(point - QPointF(30, 30), QSizeF(60, 60)), 12, 12);
        }
        viewport()->update();
    }

    void selectSymbol(int symbol)
    {
        if (symbol < 0) { scene()->clearSelection(); return; }
        for (auto* item : scene()->items()) {
            if (!item->data(2).isValid() || item->data(2).toInt() != symbol) { continue; }
            scene()->clearSelection();
            item->setSelected(true);
            if (isVisible() && fitting_ && transform().m11() < 0.38) {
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
        const auto travel = travel_;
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
            if (travel >= 0) { traceProgress(travel); }
        }
    }

    void setReport(const format::CompressionSnapshot& report)
    {
        route_.clear();
        travel_ = -1;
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
                const qreal offset = objectName() == "playgroundTree" ? 19. : 14.;
                label->setPos(middle - label->boundingRect().center()
                    + (normal.p2() - normal.p1()) * (bit ? offset : -offset));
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
    void drawForeground(QPainter* painter, const QRectF&) override
    {
        if (travel_ < 0 || route_.empty()) { return; }
        const QColor accent(darkTheme(*this) ? "#64f1c4" : light::emerald);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const auto scale = std::clamp(1. / transform().m11(), .7, 1.9);
        for (int i = 0; i < route_.size() && i <= travel_; ++i) {
            const auto line = route_[i]->line();
            const auto fraction = std::min(1., travel_ - i);
            // Keep the trail between the outlines so it never covers a count.
            const auto start = (i == 0 ? 29. : 23.) / line.length();
            const auto end = 1 - (i + 1 == route_.size() ? 20. : 23.) / line.length();
            const auto eased = fraction * fraction * (3 - 2 * fraction);
            const auto tip = line.pointAt(start + (end - start) * eased);
            painter->setPen(QPen(accent, 3.2 * scale, Qt::SolidLine, Qt::RoundCap));
            painter->drawLine(line.pointAt(start), tip);
            if (fraction < 1.) {
                auto halo = accent;
                halo.setAlphaF(.25);
                painter->setPen(Qt::NoPen);
                painter->setBrush(halo);
                painter->drawEllipse(tip, 11 * scale, 11 * scale);
                painter->setPen(QPen(Qt::white, 1.5 * scale));
                painter->setBrush(accent);
                painter->drawEllipse(tip, 5 * scale, 5 * scale);
            }
        }
        if (travel_ == route_.size()) {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(accent, 3 * scale));
            for (auto* node : scene()->selectedItems()) {
                painter->drawPath(node->mapToScene(node->shape()));
            }
        }
        painter->restore();
    }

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
    QMetaObject::Connection selectionChanged_;
    QLabel* percent_{};
    std::vector<QGraphicsLineItem*> route_;
    qreal travel_{-1};
    QColor edgeColor_;
    bool populated_{};
    bool fitting_{true};
};

} // namespace

CompressionAnalysis::CompressionAnalysis(QWidget* parent, View view, bool compact) : QWidget(parent)
{
    setProperty("role", "card");
    setAttribute(Qt::WA_StyledBackground);
    const bool canonical = view == View::Codes || view == View::PlaygroundCodes;
    const bool treeView = view != View::Frequencies && !canonical;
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
        canonical ? tr("Huffman Code Table") :
                    (compact ? tr("Byte Frequency") : tr("Frequency Analysis"));
    auto* heading = new QLabel(title, this);
    heading->setProperty("role", compact ? "sectionHeading" : "pageHeading");
    toolbar->addWidget(heading);
    toolbar->addStretch();
    layout->addWidget(titleBar);
    if (!treeView) {
        auto* page = this;
        auto* search = new QLineEdit(page);
        search->setObjectName(compact ? "compactFilter" : canonical ? "codeFilter" : "frequencyFilter");
        search->setPlaceholderText(canonical ? tr("Symbol, byte or code…") : tr("Filter symbols…"));
        search->setAccessibleName(canonical ? tr("Filter by symbol, byte or code") : tr("Filter symbols"));
        search->setClearButtonEnabled(true);
        auto* empty = new QLabel(page);
        auto* prefix = new QLabel(tr("✓  Prefix-free"), page);
        prefix->setProperty("role", "codeBadge");
        prefix->setToolTip(tr("No code is the beginning of another code."));
        toolbar->addWidget(prefix);
        auto* verified = new QLabel(tr("✓"), page);
        verified->setAlignment(Qt::AlignCenter);
        verified->setProperty("role", "verified");
        verified->setToolTip(tr("Prefix-free codebook"));
        verified->setFixedSize(20, 20);
        toolbar->addWidget(verified);
        auto* model = new SymbolModel(canonical, compact, page);
        auto* codeFilter = canonical && !compact ? new CodeFilter(page) : nullptr;
        auto* proxy = codeFilter ? codeFilter : new QSortFilterProxyModel(page);
        proxy->setSourceModel(model);
        proxy->setFilterKeyColumn(-1);
        proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
        proxy->setSortRole(Qt::UserRole);
        auto* table = new QTableView(page);
        table->setObjectName(view == View::PlaygroundCodes ? "playgroundCodes" :
            compact ? (canonical ? "studioCodes" : "studioFrequencies") :
            (canonical ? "compressionCodeTable" : "compressionFrequencyTable"));
        table->setModel(proxy);
        if (view == View::PlaygroundCodes) {
            trace_ = [table, proxy](int symbol) {
                for (int row = 0; row < proxy->rowCount(); ++row) {
                    if (proxy->index(row, 1).data().toInt() == symbol) {
                        table->setCurrentIndex(proxy->index(row, 0));
                        return;
                    }
                }
                table->setCurrentIndex({});
            };
        }
        auto* header = new SymbolHeader(table, compact, canonical);
        connect(table, &QTableView::clicked, this, [this](const QModelIndex& index) {
            emit symbolPicked(index.siblingAtColumn(1).data(Qt::UserRole).toInt());
        });
        table->setSortingEnabled(true);
        if (compact) {
            table->sortByColumn(-1, Qt::AscendingOrder);
        } else {
            table->sortByColumn(canonical ? 4 : 2, canonical ? Qt::AscendingOrder : Qt::DescendingOrder);
        }
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->verticalHeader()->hide();
        if (canonical) {
            using Cell = CodeCellDelegate::Cell;
            table->setItemDelegateForColumn(0, new CodeCellDelegate(Cell::Symbol, compact, table));
            table->setItemDelegateForColumn(compact ? 2 : 3, new CodeCellDelegate(Cell::Code, compact, table));
            table->setItemDelegateForColumn(model->columnCount() - 1, new CodeCellDelegate(Cell::Contribution, compact, table));
            table->setSelectionMode(QAbstractItemView::SingleSelection);
            table->setCursor(Qt::PointingHandCursor);
            table->setWordWrap(false);
            table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        } else if (!compact) {
            table->setItemDelegateForColumn(4, new FrequencyBar(table));
        }
        search->setMaximumWidth(190);
        toolbar->addWidget(search);
        empty->setWordWrap(true);
        empty->setProperty("role", "muted");
        table->setShowGrid(false);
        table->setAlternatingRowColors(true);
        table->verticalHeader()->setDefaultSectionSize(canonical ? 42 : 36);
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
        if (codeFilter) {
            connect(search, &QLineEdit::textChanged, codeFilter, &CodeFilter::search);
            search->setToolTip(tr("Enter a symbol, byte number, hex value (0x41), or complete code.") + "\n" +
                tr("For multilingual text, matching rows show the individual UTF-8 bytes."));
            auto* summary = new QLabel;
            summary->setProperty("role", "muted");
            toolbar->insertWidget(toolbar->count() - 1, summary);
            auto* footer = new QHBoxLayout;
            auto* details = new QLabel;
            details->setObjectName("contributionDetails");
            details->setProperty("role", "strong");
            details->setTextFormat(Qt::PlainText);
            details->setWordWrap(true);
            footer->addWidget(details, 1);
            auto* inspect = new QPushButton(tr("View in tree"));
            inspect->setObjectName("traceCode");
            decorate(inspect, Glyph::Tree);
            footer->addWidget(inspect);
            layout->addLayout(footer);
            const auto describe = [=, this] {
                const auto current = table->currentIndex();
                inspect->setEnabled(current.isValid());
                summary->setText(proxy->rowCount() == model->rowCount() ? tr("%1 codes").arg(model->rowCount())
                    : tr("%1 of %2 codes").arg(proxy->rowCount()).arg(model->rowCount()));
                if (!current.isValid() || !report_ || !report_->payloadBits) {
                    details->setText(model->rowCount() && !proxy->rowCount() ? tr("No matching symbols") : QString{});
                    return;
                }
                const auto bits = current.siblingAtColumn(5).data().toULongLong();
                details->setText(tr("%1    ·    %2 × %3 = %4 bits    ·    %5% of %6 payload bits")
                    .arg(current.siblingAtColumn(0).data().toString(), current.siblingAtColumn(2).data().toString(),
                        current.siblingAtColumn(4).data().toString(), QString::number(bits),
                        QString::number(100. * bits / report_->payloadBits, 'f', 1), QString::number(report_->payloadBits)));
            };
            const auto selectFirst = [table, describe] {
                table->setCurrentIndex(table->model()->index(0, 0));
                describe();
            };
            connect(table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, describe);
            connect(proxy, &QAbstractItemModel::modelReset, this, selectFirst);
            connect(search, &QLineEdit::textChanged, this, selectFirst);
            connect(inspect, &QPushButton::clicked, this, [this, table] {
                emit inspectSymbol(table->currentIndex().siblingAtColumn(1).data().toInt());
            });
        } else {
            connect(search, &QLineEdit::textChanged, proxy, &QSortFilterProxyModel::setFilterFixedString);
        }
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
            const bool valid = populated && canonical && application::hasVerifiedCodebook(*report);
            prefix->setVisible(valid && !compact);
            verified->setVisible(valid && compact);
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
        progress_ = [tree](qreal edges) { tree->traceProgress(edges); };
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
        tree->showSelectionDetails(details);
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

void CompressionAnalysis::traceProgress(qreal edges)
{
    if (progress_) { progress_(edges); }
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

// Analytics, Codebook, and Tree - pass the current report to the active visualization.
void CompressionAnalysis::setReport(format::CompressionSnapshot report)
{
    report_ = std::move(report);
    updateView_(report_);
}

} // namespace entrelis::ui
