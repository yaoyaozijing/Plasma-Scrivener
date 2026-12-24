#include "projectlist.h"
#include "scrivproject.h"
#include "winesupport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <QUrl>

namespace {
QStringList settingList(QSettings &settings, const QString &key)
{
    QVariant value = settings.value(key);
    if (!value.isValid()) {
        for (const QString &candidate : settings.allKeys()) {
            if (candidate.endsWith(QLatin1Char('/') + key)
                || candidate.endsWith(QLatin1Char('\\') + key)) {
                value = settings.value(candidate);
                break;
            }
        }
    }
    if (!value.isValid()) {
        return {};
    }
    if (value.metaType().id() == QMetaType::QStringList) {
        return value.toStringList();
    }
    if (value.metaType().id() == QMetaType::QVariantList) {
        QStringList result;
        for (const QVariant &item : value.toList()) {
            result.append(item.toString());
        }
        return result;
    }

    const QString text = value.toString().trimmed();
    if (text.isEmpty() || text.startsWith(QStringLiteral("@Invalid"))) {
        return {};
    }
    QStringList result;
    QString current;
    bool quoted = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('"')) {
            quoted = !quoted;
        } else if (c == QLatin1Char(',') && !quoted) {
            const QString item = current.trimmed();
            if (!item.isEmpty()) result.append(item);
            current.clear();
        } else {
            current.append(c);
        }
    }
    const QString last = current.trimmed();
    if (!last.isEmpty()) result.append(last);
    return result;
}

// Where the KRunner plugin (Krunner-Scrivener) was told to look.
QJsonObject searchConfig()
{
    QFile file(qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"))
               + QStringLiteral("/scrivener-runner/config.json"));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}
} // namespace

QList<ProjectEntry> readProjectList(ProjectSource source, QString settingsFile, QString winePrefix)
{
    if (source == ProjectSource::AsSearch) {
        const QJsonObject config = searchConfig();
        source = config.value(QStringLiteral("settings_source")).toString() == QLatin1String("registry")
            ? ProjectSource::Registry : ProjectSource::SettingsFile;
        settingsFile = config.value(QStringLiteral("settings_file")).toString();
        winePrefix = config.value(QStringLiteral("wine_prefix")).toString();
    }
    QStringList favorites;
    QStringList recent;
    if (source == ProjectSource::Registry) {
        const QString prefix = WineSupport::resolvePrefix(winePrefix);
        const WineSupport::ProjectLists lists = WineSupport::projectLists(prefix);
        for (const QString &path : lists.favorites) favorites.append(WineSupport::toUnixPath(prefix, path));
        for (const QString &path : lists.recent) recent.append(WineSupport::toUnixPath(prefix, path));
    } else {
        QString file = settingsFile.trimmed().isEmpty() ? ProjectListModel::defaultSettingsFile() : settingsFile.trimmed();
        if (file.startsWith(QLatin1String("~/"))) file = QDir::homePath() + file.mid(1);
        QSettings settings(file, QSettings::IniFormat);
        favorites = settingList(settings, QStringLiteral("FavoriteProjects"));
        recent = settingList(settings, QStringLiteral("Recent"));
    }

    QList<ProjectEntry> result;
    QSet<QString> seen;
    const auto add = [&](const QStringList &paths, bool favorite) {
        for (const QString &raw : paths) {
            const QString folder = Scriv::projectFolder(raw);
            if (Scriv::scrivxFile(folder).isEmpty()) continue;
            const QString key = QFileInfo(folder).canonicalFilePath();
            if (seen.contains(key)) continue;
            seen.insert(key);
            QString name = QFileInfo(folder).fileName();
            if (name.endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive)) name.chop(6);
            result.append({name, folder, favorite});
        }
    };
    add(favorites, true);
    add(recent, false);
    return result;
}

ProjectListModel::ProjectListModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(this, &ProjectListModel::sourceChanged, this, &ProjectListModel::refresh);
}

int ProjectListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_projects.size());
}

QVariant ProjectListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) return {};
    const ProjectEntry &entry = m_projects.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole: return entry.name;
    case PathRole: return entry.path;
    case FavoriteRole: return entry.favorite;
    default: return {};
    }
}

QHash<int, QByteArray> ProjectListModel::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {FavoriteRole, "favorite"}};
}

QString ProjectListModel::defaultSettingsFile()
{
    return qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"))
        + QStringLiteral("/Scrivener/Scrivener.conf");
}

QString ProjectListModel::defaultWinePrefix()
{
    return WineSupport::resolvePrefix(QString());
}

QString ProjectListModel::projectFromUrl(const QUrl &url)
{
    const QString folder = Scriv::projectFolder(url.toLocalFile());
    return Scriv::scrivxFile(folder).isEmpty() ? QString() : folder;
}

QString ProjectListModel::localPath(const QUrl &url)
{
    return url.toLocalFile();
}

void ProjectListModel::refresh()
{
    beginResetModel();
    m_projects = readProjectList(ProjectSource(qBound(0, m_source, 2)), m_settingsFile, m_winePrefix);
    endResetModel();
    Q_EMIT countChanged();
}
