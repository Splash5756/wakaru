#include "bridge/shortcut_manager.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>

namespace wakaru::desktop {

ShortcutManager::ShortcutManager(QString config_path, QObject* parent)
    : QAbstractListModel(parent), config_path_(std::move(config_path)) {
    populateDefaults();
    if (!config_path_.isEmpty() && QFileInfo::exists(config_path_)) {
        (void)loadFromFile(config_path_);
    }
}

void ShortcutManager::populateDefaults() {
    items_ = {
        {QStringLiteral("nav.home"), QStringLiteral("nav.home"), QStringLiteral("Ctrl+1"), QStringLiteral("Ctrl+1")},
        {QStringLiteral("nav.library"), QStringLiteral("nav.library"), QStringLiteral("Ctrl+2"), QStringLiteral("Ctrl+2")},
        {QStringLiteral("nav.bookmarks"), QStringLiteral("nav.bookmarks"), QStringLiteral("Ctrl+3"), QStringLiteral("Ctrl+3")},
        {QStringLiteral("nav.statistics"), QStringLiteral("nav.statistics"), QStringLiteral("Ctrl+4"), QStringLiteral("Ctrl+4")},
        {QStringLiteral("nav.settings"), QStringLiteral("nav.settings"), QStringLiteral("Ctrl+,"), QStringLiteral("Ctrl+,")},
        {QStringLiteral("library.rescan"), QStringLiteral("library.rescan"), QStringLiteral("Ctrl+R"), QStringLiteral("Ctrl+R")},
        {QStringLiteral("app.cycle_theme"), QStringLiteral("settings.theme_section"), QStringLiteral("Ctrl+Shift+T"), QStringLiteral("Ctrl+Shift+T")},
    };
}

void ShortcutManager::setLastError(const QString& err) {
    if (last_error_ != err) {
        last_error_ = err;
        emit lastErrorChanged();
    }
}

int ShortcutManager::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(items_.size());
}

QVariant ShortcutManager::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        static_cast<std::size_t>(index.row()) >= items_.size()) {
        return {};
    }
    const auto& item = items_[static_cast<std::size_t>(index.row())];
    switch (role) {
        case ActionIdRole:
            return item.action_id;
        case LabelKeyRole:
            return item.label_key;
        case SequenceRole:
            return item.sequence;
        case DefaultSequenceRole:
            return item.default_sequence;
        default:
            return {};
    }
}

QHash<int, QByteArray> ShortcutManager::roleNames() const {
    return {
        {ActionIdRole, "actionId"},
        {LabelKeyRole, "labelKey"},
        {SequenceRole, "sequence"},
        {DefaultSequenceRole, "defaultSequence"},
    };
}

QString ShortcutManager::sequenceFor(const QString& action_id) const {
    for (const auto& item : items_) {
        if (item.action_id == action_id) {
            return item.sequence;
        }
    }
    return {};
}

bool ShortcutManager::setShortcut(const QString& action_id, const QString& sequence) {
    const QKeySequence parsed = QKeySequence::fromString(sequence.trimmed(), QKeySequence::PortableText);
    const QString normalized = parsed.toString(QKeySequence::PortableText);
    if (normalized.isEmpty()) {
        setLastError(QStringLiteral("Invalid key sequence: ") + sequence);
        return false;
    }

    int target_row = -1;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].action_id == action_id) {
            target_row = static_cast<int>(i);
        } else if (items_[i].sequence.compare(normalized, Qt::CaseInsensitive) == 0) {
            setLastError(QStringLiteral("Shortcut conflict with: ") + items_[i].action_id);
            return false;
        }
    }

    if (target_row < 0) {
        setLastError(QStringLiteral("Unknown action: ") + action_id);
        return false;
    }

    items_[static_cast<std::size_t>(target_row)].sequence = normalized;
    setLastError({});
    const QModelIndex idx = index(target_row, 0);
    emit dataChanged(idx, idx, {SequenceRole});
    ++revision_;
    emit shortcutsChanged();
    if (!config_path_.isEmpty()) {
        (void)saveToFile(config_path_);
    }
    return true;
}

void ShortcutManager::resetDefaults() {
    beginResetModel();
    populateDefaults();
    endResetModel();
    setLastError({});
    ++revision_;
    emit shortcutsChanged();
    if (!config_path_.isEmpty()) {
        (void)saveToFile(config_path_);
    }
}

bool ShortcutManager::saveToFile(const QString& path) {
    const QString target = path.isEmpty() ? config_path_ : path;
    if (target.isEmpty()) return false;

    QJsonObject obj;
    for (const auto& item : items_) {
        obj[item.action_id] = item.sequence;
    }

    QDir().mkpath(QFileInfo(target).absolutePath());
    QFile file(target);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return true;
}

bool ShortcutManager::loadFromFile(const QString& path) {
    const QString target = path.isEmpty() ? config_path_ : path;
    if (target.isEmpty()) return false;
    QFile file(target);
    if (!file.open(QIODevice::ReadOnly)) return false;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

    const QJsonObject obj = doc.object();
    beginResetModel();
    for (auto& item : items_) {
        if (obj.contains(item.action_id) && obj[item.action_id].isString()) {
            const QKeySequence ks = QKeySequence::fromString(
                obj[item.action_id].toString(), QKeySequence::PortableText);
            if (!ks.isEmpty()) {
                item.sequence = ks.toString(QKeySequence::PortableText);
            }
        }
    }
    endResetModel();
    ++revision_;
    emit shortcutsChanged();
    return true;
}

}  // namespace wakaru::desktop
