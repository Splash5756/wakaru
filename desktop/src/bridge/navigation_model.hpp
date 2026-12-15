#pragma once

#include <QAbstractListModel>
#include <QString>
#include <vector>

namespace wakaru::desktop {

class NavigationModel final : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(QString currentTabId READ currentTabId WRITE setCurrentTabId NOTIFY currentTabChanged)

public:
    enum Roles {
        TabIdRole = Qt::UserRole + 1,
        LabelKeyRole,
        IconNameRole,
        VisibleRole,
        CanHideRole,
    };

    explicit NavigationModel(QString config_path = {}, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] QString currentTabId() const { return current_tab_id_; }
    Q_INVOKABLE void setCurrentTabId(const QString& tab_id);

    Q_INVOKABLE void setTabVisible(int row, bool visible);
    Q_INVOKABLE void moveTab(int from, int to);
    Q_INVOKABLE void moveUp(int row);
    Q_INVOKABLE void moveDown(int row);
    Q_INVOKABLE void resetDefaults();

    Q_INVOKABLE bool saveToFile(const QString& path = {});
    Q_INVOKABLE bool loadFromFile(const QString& path = {});

signals:
    void currentTabChanged();
    void tabsLayoutChanged();

private:
    struct TabItem {
        QString id;
        QString label_key;
        QString icon_name;
        bool visible = true;
        bool can_hide = true;
    };

    void populateDefaults();

    QString config_path_;
    QString current_tab_id_ = QStringLiteral("home");
    std::vector<TabItem> tabs_;
};

}  // namespace wakaru::desktop
