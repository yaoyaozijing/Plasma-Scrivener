// Reads the targets and the writing history of a Scrivener project.
// Everything here only ever reads; a project is never written to. The size of
// the draft is counted from its documents, all else is what Scrivener keeps.
#pragma once

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

namespace Scriv {
enum class Unit { Words, Characters };

struct Count {
    qint64 words = 0;
    qint64 characters = 0;
    qint64 of(Unit unit) const { return unit == Unit::Words ? words : characters; }
};

struct Day {
    QDate date;
    Count draft;
    Count other;
};

struct Target {
    Unit unit = Unit::Words;
    qint64 target = 0; // 0: none
    qint64 count = 0;
};

struct Project {
    bool valid = false;
    QString name;
    QString draftTitle; // of the Draft folder
    Target session;
    Target draft;
    QDate deadline; // invalid: none
    bool sessionCountsDraftOnly = true;
    QDateTime sessionStart; // invalid: never reset
    QString resetType;
    QString resetTime;
    QList<Day> history; // oldest first, one entry per day

    qint64 written(const Day &day) const
    {
        return day.draft.of(session.unit) + (sessionCountsDraftOnly ? 0 : day.other.of(session.unit));
    }
};

// The .scriv folder for a path picked by hand (it may be the .scrivx, or a file URL).
QString projectFolder(const QString &path);
QString scrivxFile(const QString &folder);

// The counts of the documents, so that only those saved since are read again.
class DocumentCounts
{
public:
    // Of these files; one that does not exist has no text. Others are forgotten.
    Count count(const QStringList &files);
    // Whether none of the files counted last was changed, made or removed.
    bool upToDate() const;
    int filesRead() const { return m_read; }

private:
    struct Entry {
        qint64 size = -1; // -1: no such file
        qint64 modified = 0;
        Count count;
    };
    static Entry look(const QString &file);

    QHash<QString, Entry> m_entries;
    int m_read = 0;
};

// Changes when one of the project's own files read is saved (not a document).
QByteArray fingerprint(const QString &folder);

// Counts anew without [counts].
Project load(const QString &folder, const QDateTime &now, DocumentCounts *counts = nullptr);

QList<Day> parseHistory(const QByteArray &xml);
// Days of the week, Sunday 1 to Saturday 7; every day when none are given.
QSet<int> parseWritingDays(const QString &text);
qint64 targetFromDeadline(qint64 target, qint64 count, qint64 today, const QDate &now, const QDate &deadline,
                          const QSet<int> &writingDays, bool onDeadline);
// When the running session began; invalid when it is never reset.
QDateTime sessionStart(const QDateTime &now, const QString &resetType, const QString &resetTime);
}
