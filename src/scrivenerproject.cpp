#include "scrivenerproject.h"

#include <QFileInfo>
#include <QtConcurrentRun>

using namespace std::chrono_literals;

ScrivenerProject::ScrivenerProject(QObject *parent)
    : QObject(parent)
{
    // Scrivener writes several files for one save.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(1500ms);
    connect(&m_debounce, &QTimer::timeout, this, &ScrivenerProject::check);
    // Network folders do not report changes, and a new session begins without
    // any file changing. This only looks at the times of the files.
    m_poll.setInterval(60s);
    m_poll.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_poll, &QTimer::timeout, this, &ScrivenerProject::check);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_job, &QFutureWatcher<Result>::finished, this, &ScrivenerProject::finished);
}

ScrivenerProject::~ScrivenerProject()
{
    m_job.waitForFinished();
}

QString ScrivenerProject::name() const
{
    if (m_project.valid) return m_project.name;
    return QFileInfo(m_path).completeBaseName();
}

void ScrivenerProject::setPath(const QString &path)
{
    const QString folder = Scriv::projectFolder(path);
    if (folder == m_path) return;
    m_path = folder;
    m_fingerprint.clear();
    m_counts = {};
    m_status = folder.isEmpty() ? NoProject : Loading;
    if (const QStringList old = m_watcher.files() + m_watcher.directories(); !old.isEmpty()) m_watcher.removePaths(old);
    Q_EMIT pathChanged();
    show({});
    if (folder.isEmpty()) {
        m_poll.stop();
    } else {
        m_poll.start();
        check();
    }
}

void ScrivenerProject::check()
{
    if (m_path.isEmpty()) return;
    if (m_job.isRunning()) {
        m_again = true;
        return;
    }
    // A new day or session is no change of the files, but one of the numbers.
    const QDateTime now = QDateTime::currentDateTime();
    if (m_day != now.date()
        || (m_project.valid && Scriv::sessionStart(now, m_project.resetType, m_project.resetTime) != m_project.sessionStart)) {
        m_day = now.date();
        m_fingerprint.clear();
    }
    m_job.setFuture(QtConcurrent::run(&ScrivenerProject::read, m_path, m_fingerprint, m_counts));
}

ScrivenerProject::Result ScrivenerProject::read(const QString &folder, const QByteArray &before, Scriv::DocumentCounts counts)
{
    Result result;
    result.folder = folder;
    if (Scriv::scrivxFile(folder).isEmpty()) return result;
    // Taken first: a save while reading is seen next time.
    result.fingerprint = Scriv::fingerprint(folder);
    if (result.fingerprint == before && counts.upToDate()) {
        result.status = Ready;
        result.unchanged = true;
        return result;
    }
    result.project = Scriv::load(folder, QDateTime::currentDateTime(), &counts);
    result.counts = counts;
    result.status = result.project.valid ? Ready : Unreadable;
    return result;
}

void ScrivenerProject::finished()
{
    const Result result = m_job.result();
    const bool current = result.folder == m_path;
    if (current && !result.unchanged) {
        if (result.status == Unreadable && m_project.valid) {
            // Caught in the middle of a save: keep what is shown, look again soon.
            m_debounce.start();
        } else {
            m_status = result.status;
            m_fingerprint = result.status == Ready ? result.fingerprint : QByteArray();
            m_counts = result.counts;
            show(result.project);
        }
    }
    if (current) watch();
    if (!current || m_again) {
        m_again = false;
        check();
    }
    Q_EMIT checked();
}

void ScrivenerProject::watch()
{
    // Files replaced by a save drop out of the watcher, so this is done each time.
    const QStringList wanted{m_path, m_path + QStringLiteral("/Files"), Scriv::scrivxFile(m_path),
                             m_path + QStringLiteral("/Files/writing.history")};
    const QStringList watched = m_watcher.files() + m_watcher.directories();
    for (const QString &path : wanted) {
        if (!path.isEmpty() && !watched.contains(path) && QFileInfo::exists(path)) m_watcher.addPath(path);
    }
}

void ScrivenerProject::show(const Scriv::Project &project)
{
    m_project = project;
    m_history.clear();
    m_writingDays = 0;
    m_total = m_average = m_best = 0;
    m_bestDate = {};
    double positive = 0;
    const qsizetype first = qMax(qsizetype(0), project.history.size() - ShownDays);
    for (qsizetype i = 0; i < project.history.size(); ++i) {
        const Scriv::Day &day = project.history.at(i);
        const double written = double(project.written(day));
        m_total += written;
        if (written > 0) {
            ++m_writingDays;
            positive += written;
        }
        if (written > m_best) {
            m_best = written;
            m_bestDate = day.date;
        }
        if (i >= first) {
            m_history.append(QVariantMap{{QStringLiteral("date"), day.date.startOfDay()},
                                         {QStringLiteral("written"), written},
                                         {QStringLiteral("draft"), double(day.draft.of(project.session.unit))},
                                         {QStringLiteral("other"), double(day.other.of(project.session.unit))}});
        }
    }
    if (m_writingDays > 0) m_average = qRound64(positive / m_writingDays);
    Q_EMIT changed();
}
