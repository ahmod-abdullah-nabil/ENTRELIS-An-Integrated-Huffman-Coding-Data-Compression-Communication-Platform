#include "SettingsPage.hpp"

#include "persistence/settings/Preferences.hpp"
#include "ui/themes/StudioStyle.hpp"
#include "ui/widgets/PanelSplitter.hpp"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace entrelis::ui {
namespace {

// Keep the saved choice visible while the keyboard or mouse highlights a different row.
class ChoiceDelegate final : public QStyledItemDelegate
{
public:
    explicit ChoiceDelegate(QComboBox* box) : QStyledItemDelegate(box), box_(box) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        auto row = option;
        row.state.setFlag(QStyle::State_HasFocus, false);
        QStyledItemDelegate::paint(painter, row, index);
        if (index.row() != box_->currentIndex()) { return; }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(row.rect.right() - 20, row.rect.center().y());
        painter->setPen(QPen(row.palette.color(QPalette::Text), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPolyline(QPolygonF{{-5, 0}, {-1, 4}, {6, -4}});
        painter->restore();
    }

private:
    QComboBox* box_;
};

QComboBox* choicesBox(const char* name)
{
    auto* box = new QComboBox;
    box->setObjectName(name);
    auto* list = new QListView;
    list->setUniformItemSizes(true);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    box->setView(list);
    box->setItemDelegate(new ChoiceDelegate(box));
    list->window()->setObjectName("choicePopup");
    list->window()->setAttribute(Qt::WA_TranslucentBackground);
    return box;
}

QLabel* caption(const QString& text, const char* role = "muted")
{
    auto* label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setProperty("role", role);
    return label;
}

QVBoxLayout* section(PanelSplitter& row, Glyph glyph, const QString& title)
{
    auto* box = new QWidget;
    box->setProperty("role", "card");
    auto* frame = new QVBoxLayout(box);
    frame->setContentsMargins(1, 1, 1, 1);
    frame->setSpacing(0);
    auto* banner = new QWidget;
    banner->setProperty("role", "panelHeading");
    auto* heading = new QHBoxLayout(banner);
    heading->setContentsMargins(14, 8, 14, 8);
    auto* icon = new QLabel;
    icon->setFixedSize(20, 20);
    decorate(icon, glyph);
    heading->addWidget(icon);
    heading->addSpacing(3);
    heading->addWidget(caption(title, "sectionHeading"), 1);
    frame->addWidget(banner);
    auto* body = new QVBoxLayout;
    body->setContentsMargins(16, 12, 16, 12);
    body->setSpacing(8);
    frame->addLayout(body, 1);
    box->setMinimumWidth(row.count() == 0 ? 370 : 390);
    row.addWidget(box);
    return body;
}

void field(QVBoxLayout& card, const QString& title, QWidget* control)
{
    auto* row = new QHBoxLayout;
    auto* label = caption(title, "strong");
    label->setBuddy(control);
    control->setAccessibleName(title);
    row->addWidget(label, 2);
    row->addWidget(control, 3);
    card.addLayout(row);
}

QString folderPath(const QLineEdit* edit, bool output)
{
    const auto path = QDir::fromNativeSeparators(edit->text());
    const QFileInfo info(path);
    return info.isAbsolute() && info.isDir() && (output ? info.isWritable() : info.isReadable()) ? path : QString{};
}

bool validShortcut(const QKeySequence& keys)
{
    if (keys.isEmpty()) { return true; }
    if (keys.count() != 1) { return false; }
    const auto key = keys[0];
    const auto mods = key.keyboardModifiers();
    if (key.key() == Qt::Key_unknown || keys == QKeySequence("Alt+F4")) { return false; }
    if (key.key() >= Qt::Key_F1 && key.key() <= Qt::Key_F12) { return true; }
    return mods.testFlag(Qt::ControlModifier) || mods.testFlag(Qt::AltModifier);
}

} // namespace

// Settings - wire appearance, startup, folders, auto-analysis, identity, logging, and shortcuts.
SettingsPage::SettingsPage(const QList<QPair<int, QString>>& pages, const QList<QAction*>& shortcuts, QWidget* parent)
    : QWidget(parent)
{
    setObjectName("preferences");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 0, 14, 10);
    layout->setSpacing(8);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* content = new QWidget;
    content->setObjectName("preferencesBody");
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);
    auto* grid = new QVBoxLayout(content);
    grid->setContentsMargins(0, 0, 0, 0);
    auto* rows = new PanelSplitter(Qt::Vertical, "settingsRows", {500, 500});
    grid->addWidget(rows);
    auto* top = new PanelSplitter(Qt::Horizontal, "settingsColumns", {500, 500});
    auto* bottom = new PanelSplitter(Qt::Horizontal, "settingsColumns", {500, 500});
    top->alignWith(bottom);
    rows->addWidget(top);
    rows->addWidget(bottom);

    auto* appearance = section(*top, Glyph::Sun, tr("Appearance and startup"));
    auto* choices = new QHBoxLayout;
    appearance->addLayout(choices);
    auto* group = new QButtonGroup(this);
    for (int i = 0; i < 2; ++i) {
        auto* button = new QPushButton(i ? tr("Dark") : tr("Light"));
        button->setObjectName(i ? "themeDark" : "themeLight");
        decorate(button, i ? Glyph::Moon : Glyph::Sun);
        button->setCheckable(true);
        button->setIconSize(QSize(23, 23));
        button->setMinimumHeight(46);
        group->addButton(button, i);
        choices->addWidget(button);
    }
    group->button(1)->setChecked(true);
    connect(group, &QButtonGroup::idClicked, this, [this](int id) { emit themeRequested(id != 0); });
    auto* language = choicesBox("interfaceLanguage");
    language->addItem(QStringLiteral("English"), "en");
    language->addItem(QStringLiteral("简体中文"), "zh_CN");
    language->addItem(QStringLiteral("বাংলা"), "bn_BD");
    language->setCurrentIndex(qMax(0, language->findData(preferences::language())));
    field(*appearance, tr("Language"), language);
    connect(this, &SettingsPage::defaultsRestored, language, [language] { language->setCurrentIndex(0); });
    start_ = choicesBox("startupPage");
    for (const auto& [id, title] : pages) { start_->addItem(title, id); }
    start_->setCurrentIndex(start_->findData(preferences::startPage()));
    if (start_->currentIndex() < 0) { start_->setCurrentIndex(start_->findData(0)); }
    field(*appearance, tr("Start page"), start_);
    connect(start_, &QComboBox::currentIndexChanged, this, [this] { preferences::startPage.set(startPage()); });
    connect(this, &SettingsPage::defaultsRestored, this, [this] {
        start_->setCurrentIndex(start_->findData(preferences::startPage.fallback));
        emit themeRequested(true);
    });

    const auto check = [this](QVBoxLayout& box, const char* id, const QString& title, preferences::Option<bool> option) {
        auto* item = new QCheckBox(title);
        item->setObjectName(id);
        item->setChecked(option());
        box.addWidget(item);
        connect(item, &QCheckBox::toggled, this, [option](bool on) { option.set(on); });
        connect(this, &SettingsPage::defaultsRestored, item, [item, option] { item->setChecked(option.fallback); });
        return item;
    };
    check(*appearance, "startupSample", tr("Load the sample at startup"), preferences::sampleOnStartup);
    check(*appearance, "startupLog", tr("Show the activity log at startup"), preferences::logOnStartup);
    auto* hint = caption(tr("Startup choices apply the next time you open ENTRELIS."), "small");
    connect(language, &QComboBox::currentIndexChanged, this, [language, hint] {
        preferences::language.set(language->currentData().toString());
        hint->setText(tr("Restart ENTRELIS to apply the new language."));
    });
    hint->setWordWrap(true);
    appearance->addWidget(hint);

    auto* files = section(*top, Glyph::Open, tr("Files and encoding"));
    const auto folder = [this, files](const QString& id, const QString& title, const QString& hint,
                                      preferences::Option<QString> option, bool output) {
        auto* row = new QHBoxLayout;
        auto* path = new QLineEdit(QDir::toNativeSeparators(option()));
        path->setObjectName(id);
        path->setAccessibleName(title);
        path->setReadOnly(true);
        path->setPlaceholderText(hint);
        path->setMinimumWidth(60);
        auto* choose = new QPushButton(tr("Browse"));
        choose->setObjectName(id + "Browse");
        choose->setAccessibleName(tr("Choose %1").arg(title.toLower()));
        auto* clear = new QPushButton(tr("Clear"));
        clear->setObjectName(id + "Clear");
        clear->setAccessibleName(tr("Clear %1").arg(title.toLower()));
        auto* label = caption(title, "strong");
        label->setBuddy(choose);
        files->addWidget(label);
        files->addLayout(row);
        row->addWidget(path, 1);
        row->addWidget(choose);
        row->addWidget(clear);
        const auto describe = [=] {
            clear->setEnabled(!path->text().isEmpty());
            const bool missing = !path->text().isEmpty() && folderPath(path, output).isEmpty();
            label->setText(missing ? tr("%1 (unavailable)").arg(title) : title);
            path->setToolTip(path->text().isEmpty() ? hint : path->text());
        };
        describe();
        connect(path, &QLineEdit::textChanged, this, [=] {
            option.set(QDir::fromNativeSeparators(path->text()));
            describe();
        });
        connect(clear, &QPushButton::clicked, path, &QLineEdit::clear);
        connect(this, &SettingsPage::defaultsRestored, path, &QLineEdit::clear);
        connect(choose, &QPushButton::clicked, this, [=, this] {
            const QString chosen = QFileDialog::getExistingDirectory(this, title, folderPath(path, output));
            if (chosen.isEmpty()) { return; }
            const QFileInfo info(chosen);
            if (!info.isDir() || (output ? !info.isWritable() : !info.isReadable())) {
                QMessageBox::warning(this, title, tr("Choose an accessible folder."));
                return;
            }
            path->setText(QDir::toNativeSeparators(chosen));
            describe();
        });
        return path;
    };
    input_ = folder("inputFolder", tr("Open files from"), tr("Use the file dialog default"), preferences::inputFolder, false);
    output_ = folder("outputFolder", tr("Save files to"), tr("Use the suggested location"), preferences::outputFolder, true);
    automatic_ = check(*files, "autoBuild", tr("Build the tree when a source file opens"), preferences::autoBuild);

    auto* station = section(*bottom, Glyph::Network, tr("Station and activity"));
    name_ = new QLineEdit;
    name_->setObjectName("stationName");
    name_->setMaxLength(24);
    name_->setClearButtonEnabled(true);
    name_->setPlaceholderText(tr("Local Station"));
    name_->setText(preferences::stationName());
    name_->setToolTip(tr("Shown in this window only. The name is never sent to a peer."));
    field(*station, tr("Station name"), name_);
    connect(name_, &QLineEdit::textChanged, this, [this] {
        preferences::stationName.set(stationName());
        emit stationNameChanged();
    });
    connect(this, &SettingsPage::defaultsRestored, name_, &QLineEdit::clear);
    auto* remember = check(*station, "rememberPeer", tr("Remember the peer address and port"), preferences::rememberPeer);
    connect(remember, &QCheckBox::toggled, this, &SettingsPage::rememberPeerChanged);
    auto* privacy = caption(tr("Listening always starts off. Use trusted networks only."), "small");
    privacy->setWordWrap(true);
    station->addWidget(privacy);
    limit_ = choicesBox("logLimit");
    for (int count : {25, 50, 120, 250, 500}) { limit_->addItem(tr("%1 events").arg(count), count); }
    limit_->setCurrentIndex(limit_->findData(preferences::logLimit()));
    if (limit_->currentIndex() < 0) { limit_->setCurrentIndex(limit_->findData(120)); }
    field(*station, tr("Log window"), limit_);
    connect(limit_, &QComboBox::currentIndexChanged, this, [this] {
        preferences::logLimit.set(logLimit());
        emit logLimitChanged();
    });
    connect(this, &SettingsPage::defaultsRestored, this, [this] {
        limit_->setCurrentIndex(limit_->findData(preferences::logLimit.fallback));
    });
    verbose_ = check(*station, "verboseLog", tr("Log the bit count and CRC32 after encoding"), preferences::verboseLog);
    connect(verbose_, &QCheckBox::toggled, this, &SettingsPage::verboseChanged);

    auto* keys = section(*bottom, Glyph::Bits, tr("Keyboard shortcuts"));
    auto* message = caption({}, "small");
    message->setWordWrap(true);
    message->setObjectName("shortcutHint");
    const auto instructions = tr("Choose a field, then press Ctrl or Alt with a key, or F1–F12.");
    message->setText(instructions);
    const auto bindings = preferences::shortcuts();
    QList<QKeySequence> initial;
    bool valid = true;
    for (auto* action : shortcuts) {
        const auto stored = bindings.value(action->objectName());
        const auto key = stored.isValid() ? QKeySequence::fromString(stored.toString(), QKeySequence::PortableText)
                                          : action->shortcut();
        if (!validShortcut(key) || (!key.isEmpty() && initial.contains(key))) { valid = false; }
        initial.append(key);
    }
    for (int i = 0; i < shortcuts.size(); ++i) {
        auto* action = shortcuts[i];
        const auto standard = action->shortcut();
        if (valid) { action->setShortcut(initial[i]); }
        auto* editor = new QKeySequenceEdit(action->shortcut());
        editor->setObjectName(action->objectName() + "Shortcut");
        editor->setMaximumSequenceLength(1);
        editor->setClearButtonEnabled(true);
        field(*keys, action->text(), editor);
        connect(editor, &QKeySequenceEdit::keySequenceChanged, this, [=](const QKeySequence& key) {
            QString error;
            if (!validShortcut(key)) { error = tr("Choose a different combination with Ctrl, Alt or F1–F12."); }
            for (auto* other : shortcuts) {
                if (other != action && !key.isEmpty() && key == other->shortcut()) {
                    error = tr("%1 already uses %2. Choose another shortcut.").arg(other->text(), key.toString());
                }
            }
            if (!error.isEmpty()) {
                const QSignalBlocker guard(editor);
                editor->setKeySequence(action->shortcut());
                message->setText(error);
                return;
            }
            action->setShortcut(key);
            QVariantMap current;
            for (auto* item : shortcuts) {
                current.insert(item->objectName(), item->shortcut().toString(QKeySequence::PortableText));
            }
            preferences::shortcuts.set(current);
            message->setText(instructions);
        });
        connect(this, &SettingsPage::defaultsRestored, editor, [=] {
            const QSignalBlocker guard(editor);
            action->setShortcut(standard);
            editor->setKeySequence(standard);
            message->setText(instructions);
        });
    }
    keys->addWidget(message);

    auto* footer = new QHBoxLayout;
    layout->addLayout(footer);
    auto* notice = caption(tr("Changes save automatically on this computer."), "small");
    footer->addWidget(notice, 1);
    auto* reset = new QPushButton(tr("Restore defaults"));
    reset->setObjectName("restorePreferences");
    decorate(reset, Glyph::Reset);
    footer->addWidget(reset);
    // Restore defaults - reset preferences after confirmation without clearing the session.
    connect(reset, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Restore defaults"),
                tr("Restore the original settings and shortcuts? Your open file, activity log and current connections will stay in place."),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) { return; }
        preferences::shortcuts.set({});
        emit defaultsRestored();
    });
}

int SettingsPage::startPage() const { return start_->currentData().toInt(); }
int SettingsPage::logLimit() const { return limit_->currentData().toInt(); }
QString SettingsPage::stationName() const { return name_->text().simplified(); }
bool SettingsPage::autoBuild() const { return automatic_->isChecked(); }
void SettingsPage::setVerbose(bool enabled) { verbose_->setChecked(enabled); }
QString SettingsPage::inputFolder() const { return folderPath(input_, false); }

QString SettingsPage::suggestedOutput(const QString& suggestion) const
{
    const auto directory = folderPath(output_, true);
    return directory.isEmpty() ? suggestion : QDir(directory).filePath(QFileInfo(suggestion).fileName());
}

} // namespace entrelis::ui
