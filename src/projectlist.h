// Favorite and recent projects, from Scrivener.conf or a Wine registry.
#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>

struct ProjectEntry {
    QString name;
    QString path;
    bool favorite = false;
};

// AsSearch: as set for the KRunner plugin, Scrivener.conf without it.
enum class ProjectSource { AsSearch, SettingsFile, Registry };

QList<ProjectEntry> readProjectList(ProjectSource source, QString settingsFile, QString winePrefix);

class ProjectListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int source MEMBER m_source NOTIFY sourceChanged)
    Q_PROPERTY(QString settingsFile MEMBER m_settingsFile NOTIFY sourceChanged)
    Q_PROPERTY(QString winePrefix MEMBER m_winePrefix NOTIFY sourceChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(QString defaultSettingsFile READ defaultSettingsFile CONSTANT)
    Q_PROPERTY(QString defaultWinePrefix READ defaultWinePrefix CONSTANT)

public:
    enum Role { NameRole = Qt::UserRole + 1, PathRole, FavoriteRole };

    explicit ProjectListModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    static QString defaultSettingsFile();
    static QString defaultWinePrefix();

    // The .scriv folder of something picked in a file dialog; empty if it is none.
    Q_INVOKABLE static QString projectFromUrl(const QUrl &url);
    Q_INVOKABLE static QString localPath(const QUrl &url);

public Q_SLOTS:
    void refresh();

Q_SIGNALS:
    void sourceChanged();
    void countChanged();

private:
    int m_source = 0;
    QString m_settingsFile;
    QString m_winePrefix;
    QList<ProjectEntry> m_projects;
};
