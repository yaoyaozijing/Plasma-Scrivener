#include "scrivproject.h"
#include "rtftext.h"

#include <wordcount/WordCount.h>

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrl>

#include <functional>

namespace {
using namespace Scriv;

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return !path.isEmpty() && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool yes(const QDomElement &element, const QString &attribute, bool fallback = false)
{
    if (!element.hasAttribute(attribute)) return fallback;
    return element.attribute(attribute).compare(QLatin1String("yes"), Qt::CaseInsensitive) == 0;
}

Unit unitOf(const QDomElement &element)
{
    return element.attribute(QStringLiteral("Type")).startsWith(QLatin1Char('c'), Qt::CaseInsensitive)
        ? Unit::Characters : Unit::Words;
}

// "2026-12-25 04:50:58 +0900"
QDateTime scrivenerDate(const QString &text)
{
    const QString t = text.trimmed();
    QDateTime date = QDateTime::fromString(t.left(19), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    const QString zone = t.mid(20);
    if (date.isValid() && zone.size() == 5) {
        const int seconds = zone.mid(1, 2).toInt() * 3600 + zone.mid(3, 2).toInt() * 60;
        date.setTimeZone(QTimeZone::fromSecondsAheadOfUtc(zone.startsWith(QLatin1Char('-')) ? -seconds : seconds));
    }
    return date;
}

qint64 sum(const Project &project, const QDate &from)
{
    qint64 total = 0;
    for (const Day &day : project.history) {
        if (day.date >= from) total += project.written(day);
    }
    return total;
}

// UUID, or the number older projects have.
QString idOf(const QDomElement &item)
{
    return item.hasAttribute(QStringLiteral("UUID")) ? item.attribute(QStringLiteral("UUID")) : item.attribute(QStringLiteral("ID"));
}

QDomElement findItem(const QDomElement &parent, const std::function<bool(const QDomElement &)> &wanted)
{
    const QString tag = QStringLiteral("BinderItem");
    for (QDomElement item = parent.firstChildElement(tag); !item.isNull(); item = item.nextSiblingElement(tag)) {
        if (wanted(item)) return item;
        const QDomElement found = findItem(item.firstChildElement(QStringLiteral("Children")), wanted);
        if (!found.isNull()) return found;
    }
    return {};
}

// The documents whose text makes up the draft, as its target says.
QStringList draftFiles(const QString &folder, const QDomElement &root, const QDomElement &target)
{
    const QDomElement draft = findItem(root.firstChildElement(QStringLiteral("Binder")), [](const QDomElement &item) {
        return item.attribute(QStringLiteral("Type")) == QLatin1String("DraftFolder");
    });
    if (draft.isNull()) return {};

    // The compile group: a folder of the draft or a collection. All of the
    // draft for what cannot be known here (a selection, a saved search).
    QDomElement top = draft;
    bool topText = true;
    bool listed = false;
    QSet<QString> list;
    if (yes(target, QStringLiteral("CurrentCompileGroupOnly"))) {
        QDomDocument compile;
        compile.setContent(readFile(folder + QStringLiteral("/Settings/compile.xml")));
        const QDomElement content = compile.documentElement().firstChildElement(QStringLiteral("ProjectSettings"))
                                        .firstChildElement(QStringLiteral("Content"));
        const QDomElement group = content.firstChildElement(QStringLiteral("CompileGroup"));
        const QString type = group.attribute(QStringLiteral("Type"), QStringLiteral("BinderItem"));
        const QString id = group.text().trimmed();
        if (type == QLatin1String("BinderItem") && !id.isEmpty() && id != idOf(draft)) {
            const QDomElement part = findItem(draft.firstChildElement(QStringLiteral("Children")),
                                              [&id](const QDomElement &item) { return idOf(item) == id; });
            if (!part.isNull()) {
                top = part;
                topText = yes(content, QStringLiteral("IncludeGroupText"));
            }
        } else if (type == QLatin1String("Collection")) {
            const QDomElement collections = root.firstChildElement(QStringLiteral("Collections"));
            for (QDomElement c = collections.firstChildElement(QStringLiteral("Collection")); !c.isNull();
                 c = c.nextSiblingElement(QStringLiteral("Collection"))) {
                if (c.attribute(QStringLiteral("ID")) != id || !c.firstChildElement(QStringLiteral("SearchSettings")).isNull()) continue;
                static const QRegularExpression separators(QStringLiteral("[\\s,]+"));
                const QStringList ids = c.firstChildElement(QStringLiteral("BinderUUIDs")).text().split(separators, Qt::SkipEmptyParts);
                list = QSet<QString>(ids.cbegin(), ids.cend());
                listed = true;
            }
        }
    }

    // Scrivener 1 numbers its files.
    const bool old = root.attribute(QStringLiteral("Version")).startsWith(QLatin1Char('1'));
    const bool includedOnly = yes(target, QStringLiteral("CountIncludedOnly"));
    QStringList files;
    const std::function<void(const QDomElement &)> add = [&](const QDomElement &item) {
        const QString id = idOf(item);
        const bool included = item.firstChildElement(QStringLiteral("MetaData")).firstChildElement(QStringLiteral("IncludeInCompile"))
                                  .text().trimmed().compare(QLatin1String("yes"), Qt::CaseInsensitive) == 0;
        const bool counted = item == top ? topText : (!includedOnly || included);
        if (counted && !id.isEmpty() && (!listed || list.contains(id))) {
            const QString data = old ? QStringLiteral("/Files/Docs/%1.rtf").arg(item.attribute(QStringLiteral("ID")))
                                     : QStringLiteral("/Files/Data/%1/content.rtf").arg(id);
            files.append(folder + data);
        }
        const QDomElement children = item.firstChildElement(QStringLiteral("Children"));
        for (QDomElement child = children.firstChildElement(QStringLiteral("BinderItem")); !child.isNull();
             child = child.nextSiblingElement(QStringLiteral("BinderItem"))) {
            add(child);
        }
    };
    add(top);
    return files;
}
} // namespace

namespace Scriv {
QString projectFolder(const QString &path)
{
    QString p = path.trimmed();
    if (p.isEmpty()) return {};
    if (p.startsWith(QLatin1String("file:"))) p = QUrl(p).toLocalFile();
    if (p.startsWith(QLatin1String("~/"))) p = QDir::homePath() + p.mid(1);
    if (p.endsWith(QLatin1String(".scrivx"), Qt::CaseInsensitive)) p = QFileInfo(p).absolutePath();
    return QDir::cleanPath(p);
}

QString scrivxFile(const QString &folder)
{
    if (folder.isEmpty()) return {};
    const QFileInfoList files = QDir(folder).entryInfoList({QStringLiteral("*.scrivx")}, QDir::Files, QDir::Name);
    if (files.isEmpty()) return {};
    // Sync conflicts leave copies next to it; the project's own has its name.
    for (const QFileInfo &file : files) {
        if (file.completeBaseName() == QFileInfo(folder).completeBaseName()) return file.filePath();
    }
    return files.first().filePath();
}

QByteArray fingerprint(const QString &folder)
{
    QByteArray result;
    for (const QString &path : {scrivxFile(folder), QString(folder + QStringLiteral("/Files/writing.history")),
                                QString(folder + QStringLiteral("/Settings/compile.xml"))}) {
        const QFileInfo info(path);
        result += path.toUtf8() + '|' + QByteArray::number(info.size()) + '|'
            + QByteArray::number(info.lastModified().toMSecsSinceEpoch()) + '\n';
    }
    return result;
}

DocumentCounts::Entry DocumentCounts::look(const QString &file)
{
    const QFileInfo info(file);
    return info.exists() ? Entry{info.size(), info.lastModified().toMSecsSinceEpoch(), {}} : Entry{};
}

Count DocumentCounts::count(const QStringList &files)
{
    QHash<QString, Entry> entries;
    entries.reserve(files.size());
    Count total;
    m_read = 0;
    for (const QString &file : files) {
        // Looked at before it is read: a save meanwhile is seen next time.
        Entry entry = look(file);
        const auto known = m_entries.constFind(file);
        if (known != m_entries.cend() && known->size == entry.size && known->modified == entry.modified) {
            entry.count = known->count;
        } else if (entry.size > 0) {
            const wordcount::WordStats stats = wordcount::countTextSequential(rtfToText(readFile(file)));
            entry.count = {stats.words, stats.characters};
            ++m_read;
        }
        total.words += entry.count.words;
        total.characters += entry.count.characters;
        entries.insert(file, entry);
    }
    m_entries = entries;
    return total;
}

bool DocumentCounts::upToDate() const
{
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        const Entry now = look(it.key());
        if (now.size != it->size || now.modified != it->modified) return false;
    }
    return true;
}

QList<Day> parseHistory(const QByteArray &xml)
{
    QDomDocument document;
    if (!document.setContent(xml)) return {};
    QMap<QDate, Day> days;
    const QDomElement root = document.documentElement();
    for (QDomElement e = root.firstChildElement(QStringLiteral("Day")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("Day"))) {
        const QDate date = QDate::fromString(e.text().trimmed().left(10), Qt::ISODate);
        if (!date.isValid()) continue;
        const auto number = [&e](const char *name) { return e.attribute(QLatin1String(name)).toLongLong(); };
        days.insert(date, {date, {number("dwc"), number("dcc")}, {number("owc"), number("occ")}});
    }
    return days.values();
}

QSet<int> parseWritingDays(const QString &text)
{
    QSet<int> days;
    for (const QString &part : text.split(QLatin1Char(','))) {
        const QStringList ends = part.split(QLatin1Char('-'));
        bool ok = false;
        const int from = ends.first().trimmed().toInt(&ok);
        if (!ok || ends.size() > 2) continue;
        const int to = ends.size() == 2 ? ends.last().trimmed().toInt() : from;
        for (int d = qMax(from, 1); d <= qMin(to, 7); ++d) days.insert(d);
    }
    return days.isEmpty() ? QSet<int>{1, 2, 3, 4, 5, 6, 7} : days;
}

qint64 targetFromDeadline(qint64 target, qint64 count, qint64 today, const QDate &now, const QDate &deadline,
                          const QSet<int> &writingDays, bool onDeadline)
{
    const qint64 left = target - (count - today);
    qint64 days = 0;
    const QDate last = onDeadline ? deadline : deadline.addDays(-1);
    const qint64 span = now.daysTo(last) + 1;
    if (span > 0) {
        // Whole weeks are all alike.
        days = span / 7 * writingDays.size();
        for (qint64 i = 0; i < span % 7; ++i) {
            if (writingDays.contains(now.addDays(i).dayOfWeek() % 7 + 1)) ++days;
        }
    }
    return left <= 0 || days == 0 ? 0 : (left + days - 1) / days;
}

QDateTime sessionStart(const QDateTime &now, const QString &resetType, const QString &resetTime)
{
    if (resetType == QLatin1String("Never")) return {};
    if (resetType == QLatin1String("Time") || resetType.isEmpty()) {
        const QTime time = QTime::fromString(resetTime.trimmed(), QStringLiteral("H:mm"));
        if (time.isValid()) {
            const QDateTime reset(now.date(), time, now.timeZone());
            return reset <= now ? reset : QDateTime(now.date().addDays(-1), time, now.timeZone());
        }
    }
    return now.date().startOfDay(now.timeZone());
}

Project load(const QString &folder, const QDateTime &now, DocumentCounts *counts)
{
    Project project;
    QDomDocument scrivx;
    if (!scrivx.setContent(readFile(scrivxFile(folder)))) return project;
    const QDomElement root = scrivx.documentElement();
    if (root.tagName() != QLatin1String("ScrivenerProject")) return project;
    project.valid = true;
    project.name = QFileInfo(folder).fileName();
    if (project.name.endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive)) project.name.chop(6);

    const QDomElement targets = root.firstChildElement(QStringLiteral("ProjectTargets"));
    const QDomElement draftTarget = targets.firstChildElement(QStringLiteral("DraftTarget"));
    const QDomElement sessionTarget = targets.firstChildElement(QStringLiteral("SessionTarget"));
    project.draft.unit = unitOf(draftTarget);
    project.draft.target = qMax(0LL, draftTarget.text().trimmed().toLongLong());
    project.session.unit = unitOf(sessionTarget);
    project.session.target = qMax(0LL, sessionTarget.text().trimmed().toLongLong());
    project.sessionCountsDraftOnly = yes(sessionTarget, QStringLiteral("CountDraftOnly"), true);
    if (!yes(draftTarget, QStringLiteral("IgnoreDeadline"))) {
        project.deadline = QDate::fromString(draftTarget.attribute(QStringLiteral("Deadline")).left(10), Qt::ISODate);
    }

    const QDomElement binder = root.firstChildElement(QStringLiteral("Binder"));
    for (QDomElement item = binder.firstChildElement(QStringLiteral("BinderItem")); !item.isNull();
         item = item.nextSiblingElement(QStringLiteral("BinderItem"))) {
        if (item.attribute(QStringLiteral("Type")) == QLatin1String("DraftFolder")) {
            project.draftTitle = item.firstChildElement(QStringLiteral("Title")).text().trimmed();
        }
    }

    // The history, with the project's own note of its last day.
    project.history = parseHistory(readFile(folder + QStringLiteral("/Files/writing.history")));
    const QDomElement recent = root.firstChildElement(QStringLiteral("RecentWritingHistory"));
    const QDate recentDate = QDate::fromString(recent.attribute(QStringLiteral("Date")).left(10), Qt::ISODate);
    if (recentDate.isValid()) {
        const auto number = [&recent](const char *name) {
            return recent.firstChildElement(QLatin1String(name)).text().trimmed().toLongLong();
        };
        const Day day{recentDate,
                      {number("DraftWordCount"), number("DraftCharCount")},
                      {number("OtherWordCount"), number("OtherCharCount")}};
        const bool empty = !day.draft.words && !day.draft.characters && !day.other.words && !day.other.characters;
        if (project.history.isEmpty() || project.history.last().date < recentDate) {
            if (!empty) project.history.append(day);
        } else if (project.history.last().date == recentDate && !empty) {
            project.history.last().draft = day.draft;
            project.history.last().other = day.other;
        }
    }

    DocumentCounts none;
    project.draft.count = (counts ? *counts : none).count(draftFiles(folder, root, draftTarget)).of(project.draft.unit);

    const QString resetType = sessionTarget.attribute(QStringLiteral("ResetType"));
    const QString resetTime = sessionTarget.attribute(QStringLiteral("ResetTime"));
    const QDateTime start = sessionStart(now, resetType, resetTime);
    project.resetType = resetType;
    project.resetTime = resetTime;
    project.sessionStart = start;
    // Scrivener for Windows stores the running session with every save, dated
    // to the save. On a Mac this element is from when the project was opened,
    // so there the days of the history are added up.
    const QDomElement stored = targets.firstChildElement(QStringLiteral("PreviousSession"));
    if (root.attribute(QStringLiteral("Creator")).startsWith(QLatin1String("SCRWIN")) && !stored.isNull()) {
        const QDateTime saved = scrivenerDate(stored.attribute(QStringLiteral("Date")));
        if (!start.isValid() || (saved.isValid() && saved >= start)) {
            project.session.count = stored.attribute(project.session.unit == Unit::Words
                                                         ? QStringLiteral("Words") : QStringLiteral("Characters")).toLongLong();
        }
    } else {
        project.session.count = sum(project, start.isValid() ? start.date() : now.date());
    }
    if (!yes(sessionTarget, QStringLiteral("AllowNegatives"), true)) {
        project.session.count = qMax(0LL, project.session.count);
    }

    if (yes(sessionTarget, QStringLiteral("DeterminedFromDeadline")) && project.deadline.isValid()
        && project.session.unit == project.draft.unit) {
        qint64 today = 0;
        for (const Day &day : std::as_const(project.history)) {
            if (day.date == now.date()) today = day.draft.of(project.draft.unit);
        }
        project.session.target = targetFromDeadline(
            project.draft.target, project.draft.count, today, now.date(), project.deadline,
            parseWritingDays(sessionTarget.attribute(QStringLiteral("WritingDays"))),
            yes(sessionTarget, QStringLiteral("CanWriteOnDeadlineDate")));
    }
    return project;
}
} // namespace Scriv
