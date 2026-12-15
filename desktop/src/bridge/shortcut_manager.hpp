#pragma once

#include <QAbstractListModel>
#include <QString>
#include <vector>

namespace wakaru::desktop {

class ShortcutManager final : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(int revision READ revision NOTIFY shortcutsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    enum Roles {
        ActionIdRole = Qt::UserRole + 1,
        LabelKeyRole,
        SequenceRole,
        DefaultSequenceRole,
    };

    explicit ShortcutManager(QString config_path = {}, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int revision() const noexcept { return revision_; }
    [[nodiscard]] QString lastError() const { return last_error_; }

    Q_INVOKABLE QString sequenceFor(const QString& action_id) const;
    Q_INVOKABLE bool setShortcut(const QString& action_id, const QString& sequence);
    Q_INVOKABLE void resetDefaults();
    Q_INVOKABLE bool saveToFile(const QString& path = {});
    Q_INVOKABLE bool loadFromFile(const QString& path = {});

signals:
    void shortcutsChanged();
    void lastErrorChanged();

private:
    struct ShortcutItem {
        QString action_id;
        QString label_key;
        QString sequence;
        QString default_sequence;
    };

    void populateDefaults();
    void setLastError(const QString& err);

    QString config_path_;
    QString last_error_;
    int revision_ = 0;
    std::vector<ShortcutItem> items_;
};

}  // namespace wakaru::desktop
