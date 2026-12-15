#include "bridge/navigation_model.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <unordered_map>

namespace wakaru::desktop {

NavigationModel::NavigationModel(QString config_path, QObject* parent)
    : QAbstractListModel(parent), config_path_(std::move(config_path)) {
    populateDefaults();
    if (!config_path_.isEmpty() && QFileInfo::exists(config_path_)) {
        (void)loadFromFile(config_path_);
    }
}

void NavigationModel::populateDefaults() {
    tabs_ = {
        {QStringLiteral("home"), QStringLiteral("nav.home"), QStringLiteral("home"), true, true},
        {QStringLiteral("library"), QStringLiteral("nav.library"), QStringLiteral("library"), true, true},
        {QStringLiteral("manga"), QStringLiteral("nav.manga"), QStringLiteral("manga"), true, true},
        {QStringLiteral("books"), QStringLiteral("nav.books"), QStringLiteral("books"), true, true},
        {QStringLiteral("recent"), QStringLiteral("nav.recent"), QStringLiteral("recent"), true, true},
        {QStringLiteral("bookmarks"), QStringLiteral("nav.bookmarks"), QStringLiteral("bookmarks"), true, true},
        {QStringLiteral("web"), QStringLiteral("nav.web"), QStringLiteral("web"), true, true},
        {QStringLiteral("statistics"), QStringLiteral("nav.statistics"), QStringLiteral("statistics"), true, true},
        {QStringLiteral("settings"), QStringLiteral("nav.settings"), QStringLiteral("settings"), true, false},
    };
}

int NavigationModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(tabs_.size());
}

QVariant NavigationModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        static_cast<std::size_t>(index.row()) >= tabs_.size()) {
        return {};
    }
    const auto& t = tabs_[static_cast<std::size_t>(index.row())];
    switch (role) {
        case TabIdRole:
            return t.id;
        case LabelKeyRole:
            return t.label_key;
        case IconNameRole:
            return t.icon_name;
        case VisibleRole:
            return t.visible;
        case CanHideRole:
            return t.can_hide;
        default:
            return {};
    }
}

QHash<int, QByteArray> NavigationModel::roleNames() const {
    return {
        {TabIdRole, "tabId"},
        {LabelKeyRole, "labelKey"},
        {IconNameRole, "iconName"},
        {VisibleRole, "tabVisible"},
        {CanHideRole, "canHide"},
    };
}

void NavigationModel::setCurrentTabId(const QString& tab_id) {
    if (current_tab_id_ == tab_id) return;
    for (const auto& t : tabs_) {
        if (t.id == tab_id) {
            current_tab_id_ = tab_id;
            emit currentTabChanged();
            return;
        }
    }
}

void NavigationModel::setTabVisible(int row, bool visible) {
    if (row < 0 || static_cast<std::size_t>(row) >= tabs_.size()) return;
    auto& tab = tabs_[static_cast<std::size_t>(row)];
    if (!tab.can_hide && !visible) return;
    if (tab.visible == visible) return;

    tab.visible = visible;
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, {VisibleRole});

    // If active tab was hidden, switch to first visible tab.
    if (!visible && current_tab_id_ == tab.id) {
        for (const auto& candidate : tabs_) {
            if (candidate.visible) {
                setCurrentTabId(candidate.id);
                break;
            }
        }
    }

    emit tabsLayoutChanged();
    if (!config_path_.isEmpty()) {
        (void)saveToFile(config_path_);
    }
}

void NavigationModel::moveTab(int from, int to) {
    const int n = static_cast<int>(tabs_.size());
    if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;

    const int dest_row = (to > from) ? (to + 1) : to;
    if (!beginMoveRows(QModelIndex(), from, from, QModelIndex(), dest_row)) {
        return;
    }
    TabItem moved = std::move(tabs_[static_cast<std::size_t>(from)]);
    tabs_.erase(tabs_.begin() + from);
    tabs_.insert(tabs_.begin() + to, std::move(moved));
    endMoveRows();

    emit tabsLayoutChanged();
    if (!config_path_.isEmpty()) {
        (void)saveToFile(config_path_);
    }
}

void NavigationModel::moveUp(int row) {
    if (row > 0) moveTab(row, row - 1);
}

void NavigationModel::moveDown(int row) {
    if (row >= 0 && row + 1 < static_cast<int>(tabs_.size())) {
        moveTab(row, row + 1);
    }
}

void NavigationModel::resetDefaults() {
    beginResetModel();
    populateDefaults();
    endResetModel();
    emit tabsLayoutChanged();
    if (!config_path_.isEmpty()) {
        (void)saveToFile(config_path_);
    }
}

bool NavigationModel::saveToFile(const QString& path) {
    const QString target = path.isEmpty() ? config_path_ : path;
    if (target.isEmpty()) return false;

    QJsonArray arr;
    for (const auto& t : tabs_) {
        QJsonObject obj;
        obj[QStringLiteral("id")] = t.id;
        obj[QStringLiteral("visible")] = t.visible;
        arr.append(obj);
    }

    QDir().mkpath(QFileInfo(target).absolutePath());
    QFile file(target);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}

bool NavigationModel::loadFromFile(const QString& path) {
    const QString target = path.isEmpty() ? config_path_ : path;
    if (target.isEmpty()) return false;
    QFile file(target);
    if (!file.open(QIODevice::ReadOnly)) return false;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isArray()) return false;

    std::unordered_map<std::string, TabItem> by_id;
    for (const auto& t : tabs_) {
        by_id[t.id.toStdString()] = t;
    }

    std::vector<TabItem> reordered;
    const QJsonArray arr = doc.array();
    for (const auto& val : arr) {
        if (!val.isObject()) continue;
        const QJsonObject obj = val.toObject();
        const QString id = obj[QStringLiteral("id")].toString();
        auto it = by_id.find(id.toStdString());
        if (it != by_id.end()) {
            TabItem item = it->second;
            if (item.can_hide && obj.contains(QStringLiteral("visible")) &&
                obj[QStringLiteral("visible")].isBool()) {
                item.visible = obj[QStringLiteral("visible")].toBool();
            }
            reordered.push_back(std::move(item));
            by_id.erase(it);
        }
    }
    // Append any newly added default tabs not yet in saved config.
    for (const auto& t : tabs_) {
        auto it = by_id.find(t.id.toStdString());
        if (it != by_id.end()) {
            reordered.push_back(it->second);
        }
    }

    beginResetModel();
    tabs_ = std::move(reordered);
    endResetModel();
    emit tabsLayoutChanged();
    return true;
}

}  // namespace wakaru::desktop
