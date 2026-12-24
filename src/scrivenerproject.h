// The project shown by the widget: loads it in the background and follows its files.
#pragma once

#include "scrivproject.h"

#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

class ScrivenerProject : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(Status status READ status NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString draftTitle READ draftTitle NOTIFY changed)
    Q_PROPERTY(double sessionCount READ sessionCount NOTIFY changed)
    Q_PROPERTY(double sessionTarget READ sessionTarget NOTIFY changed)
    Q_PROPERTY(bool sessionInWords READ sessionInWords NOTIFY changed)
    Q_PROPERTY(double draftCount READ draftCount NOTIFY changed)
    Q_PROPERTY(double draftTarget READ draftTarget NOTIFY changed)
    Q_PROPERTY(bool draftInWords READ draftInWords NOTIFY changed)
    Q_PROPERTY(bool hasDeadline READ hasDeadline NOTIFY changed)
    Q_PROPERTY(QDateTime deadline READ deadline NOTIFY changed)
    Q_PROPERTY(int daysLeft READ daysLeft NOTIFY changed)
    // Recent days, oldest first: {date, written, draft, other} in the session's unit.
    Q_PROPERTY(QVariantList history READ history NOTIFY changed)
    Q_PROPERTY(int writingDays READ writingDays NOTIFY changed)
    Q_PROPERTY(double totalWritten READ totalWritten NOTIFY changed)
    Q_PROPERTY(double averageWritten READ averageWritten NOTIFY changed)
    Q_PROPERTY(double bestWritten READ bestWritten NOTIFY changed)
    Q_PROPERTY(QDateTime bestDate READ bestDate NOTIFY changed)

public:
    enum Status { NoProject, Loading, Ready, Missing, Unreadable };
    Q_ENUM(Status)
    static constexpr int ShownDays = 30;

    explicit ScrivenerProject(QObject *parent = nullptr);
    ~ScrivenerProject() override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    Status status() const { return m_status; }
    QString name() const;
    QString draftTitle() const { return m_project.draftTitle; }
    double sessionCount() const { return double(m_project.session.count); }
    double sessionTarget() const { return double(m_project.session.target); }
    bool sessionInWords() const { return m_project.session.unit == Scriv::Unit::Words; }
    double draftCount() const { return double(m_project.draft.count); }
    double draftTarget() const { return double(m_project.draft.target); }
    bool draftInWords() const { return m_project.draft.unit == Scriv::Unit::Words; }
    bool hasDeadline() const { return m_project.deadline.isValid(); }
    QDateTime deadline() const { return m_project.deadline.startOfDay(); }
    int daysLeft() const { return int(QDate::currentDate().daysTo(m_project.deadline)); }
    QVariantList history() const { return m_history; }
    int writingDays() const { return m_writingDays; }
    double totalWritten() const { return m_total; }
    double averageWritten() const { return m_average; }
    double bestWritten() const { return m_best; }
    QDateTime bestDate() const { return m_bestDate.startOfDay(); }

public Q_SLOTS:
    // Looks whether files changed, and only then reads the project again.
    void check();

Q_SIGNALS:
    void pathChanged();
    void changed();
    void checked();

private:
    struct Result {
        QString folder;
        Status status = Missing;
        bool unchanged = false;
        Scriv::Project project;
        QByteArray fingerprint;
        Scriv::DocumentCounts counts;
    };

    static Result read(const QString &folder, const QByteArray &before, Scriv::DocumentCounts counts);
    void finished();
    void show(const Scriv::Project &project);
    void watch();

    QString m_path;
    Status m_status = NoProject;
    Scriv::Project m_project;
    QByteArray m_fingerprint;
    Scriv::DocumentCounts m_counts;
    QDate m_day;
    QFutureWatcher<Result> m_job;
    bool m_again = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QTimer m_poll;

    QVariantList m_history;
    int m_writingDays = 0;
    double m_total = 0;
    double m_average = 0;
    double m_best = 0;
    QDate m_bestDate;
};
