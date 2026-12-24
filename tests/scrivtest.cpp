#include "projectlist.h"
#include "rtftext.h"
#include "scrivenerproject.h"
#include "scrivproject.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Scriv;

// All projects here are made up.
class ScrivTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_project;

    void write(const QString &relative, const QByteArray &data)
    {
        const QString path = m_project + QLatin1Char('/') + relative;
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
    }

    void scrivx(const QByteArray &targets, const QByteArray &recent = {}, const QByteArray &creator = "SCRMAC-3.5.2")
    {
        write(QStringLiteral("P.scrivx"),
              "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<ScrivenerProject Version=\"2.0\" Creator=\"" + creator + "\"><Binder>"
              "<BinderItem UUID=\"D\" Type=\"DraftFolder\"><Title>Manuscript</Title><MetaData/><Children>"
              "</Children></BinderItem>"
              "<BinderItem UUID=\"R\" Type=\"ResearchFolder\"><Title>Research</Title></BinderItem></Binder>"
              + targets + recent + "</ScrivenerProject>");
    }

    static QDateTime at(const char *text) { return QDateTime::fromString(QLatin1String(text), QStringLiteral("yyyy-MM-dd HH:mm")); }
    Project read(const char *now = "2026-03-10 15:00")
    {
        return load(m_project, at(now));
    }

    void document(const QString &uuid, const QByteArray &text)
    {
        write(QStringLiteral("Files/Data/") + uuid + QStringLiteral("/content.rtf"), "{\\rtf1\\ansi\\ansicpg1252 " + text + "}");
    }

private Q_SLOTS:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        m_project = m_dir->filePath(QStringLiteral("P.scriv"));
    }

    void targets()
    {
        scrivx("<ProjectTargets><DraftTarget Type=\"Words\" Deadline=\"2026-04-01 12:00:00 +0900\" IgnoreDeadline=\"Yes\">1000</DraftTarget></ProjectTargets>");
        const Project p = read();
        QVERIFY(p.valid);
        QCOMPARE(p.name, QStringLiteral("P"));
        QCOMPARE(p.draftTitle, QStringLiteral("Manuscript"));
        QCOMPARE(p.draft.target, 1000);
        QCOMPARE(p.draft.count, 0);
        QVERIFY(!p.deadline.isValid());
        scrivx("<ProjectTargets><DraftTarget Type=\"Characters\" Deadline=\"2026-04-01 12:00:00 +0900\" IgnoreDeadline=\"No\">0</DraftTarget></ProjectTargets>");
        QCOMPARE(read().deadline, QDate(2026, 4, 1));
    }

    void rtf_data()
    {
        QTest::addColumn<QByteArray>("rtf");
        QTest::addColumn<QString>("text");
        const auto row = [](const char *name, const char *rtf, const QString &text) { QTest::newRow(name) << QByteArray(rtf) << text; };
        row("not rtf", "hello", {});
        row("plain", "{\\rtf1\\ansi One\\par two\r\n three\\\nfour\\tab x}", QStringLiteral("One\ntwo three\nfour\tx"));
        row("escaped", "{\\rtf1 a\\{b\\}\\\\c\\~d}", QStringLiteral("a{b}\\c\u00A0d"));
        row("header", "{\\rtf1{\\fonttbl{\\f0\\fcharset0 Arial;}}{\\colortbl;\\red1;}{\\*\\generator X;}{\\info{\\title T}}\\f0 body}", QStringLiteral("body"));
        row("unicode", "{\\rtf1\\uc1 \\u20013?\\u25991 ?x\\uc0\\u20013 y\\uc2\\u-10179\\'a1\\'a2\\u-8704 ??z}", QStringLiteral("中文x中y😀z"));
        row("code page", "{\\rtf1\\ansicpg1252{\\fonttbl{\\f0\\fcharset0 A;}{\\f1\\fcharset134 B;}}\\f0 caf\\'e9 {\\f1 \\'d6\\'d0\\'ce\\'c4} \\'e9}", QStringLiteral("café 中文 é"));
        row("field", "{\\rtf1 a{\\field{\\*\\fldinst HYPERLINK \"http://x\"}{\\fldrslt link}}b}", QStringLiteral("alinkb"));
        row("picture", "{\\rtf1 a{\\*\\shppict{\\pict\\pngblip 8950}}{\\pict\\bin3 }}}}b}", QStringLiteral("ab"));
        row("list", "{\\rtf1 {\\listtext\\bullet\\tab}item\\par}", QStringLiteral("item\n"));
        row("markup", "{\\rtf1 <$Scr_Ps::0>Text<!$Scr_Ps::0>\\{\\\\Scrv_fn=note\\\\end_Scrv_fn\\}\\{$SCRImageLink[w:3;h:4]=x.png\\} a < b}", QStringLiteral("Textnote a < b"));
        row("cut off", "{\\rtf1 abc{\\pict 00", QStringLiteral("abc"));
        row("cut off in escape", "{\\rtf1 abc\\'", QStringLiteral("abc"));
    }

    void rtf()
    {
        QFETCH(QByteArray, rtf);
        QTEST(rtfToText(rtf), "text");
    }

    // Which documents count, and that only changed ones are read again.
    void draftCount()
    {
        const auto project = [this](const QByteArray &attributes, const QByteArray &version = "2.0") {
            write(QStringLiteral("P.scrivx"), "<ScrivenerProject Version=\"" + version + "\"><Binder>"
                "<BinderItem UUID=\"D\" ID=\"0\" Type=\"DraftFolder\"><MetaData><IncludeInCompile>Yes</IncludeInCompile></MetaData><Children>"
                "<BinderItem UUID=\"A\" ID=\"3\"><MetaData><IncludeInCompile>Yes</IncludeInCompile></MetaData><Children>"
                "<BinderItem UUID=\"A1\" ID=\"4\"><MetaData><IncludeInCompile>Yes</IncludeInCompile></MetaData></BinderItem></Children></BinderItem>"
                "<BinderItem UUID=\"B\" ID=\"5\"><MetaData><IncludeInCompile>No</IncludeInCompile></MetaData></BinderItem></Children></BinderItem>"
                "<BinderItem UUID=\"R\" ID=\"6\"><MetaData><IncludeInCompile>Yes</IncludeInCompile></MetaData></BinderItem></Binder>"
                "<Collections><Collection Type=\"Arbitrary\" ID=\"C\"><BinderUUIDs>A1, B</BinderUUIDs></Collection></Collections>"
                "<ProjectTargets><DraftTarget " + attributes + ">9</DraftTarget></ProjectTargets></ScrivenerProject>");
        };
        document(QStringLiteral("A"), "one two");
        document(QStringLiteral("A1"), "\\uc0\\u20013\\u25991 three.\\par four");
        document(QStringLiteral("B"), "five six seven eight nine");
        document(QStringLiteral("R"), "research");
        project("Type=\"Words\" CountIncludedOnly=\"No\"");
        QCOMPARE(read().draft.count, 11);
        project("Type=\"Words\" CountIncludedOnly=\"Yes\"");
        QCOMPARE(read().draft.count, 6);
        project("Type=\"Characters\" CountIncludedOnly=\"Yes\"");
        QCOMPARE(read().draft.count, 19);

        const auto group = [this](const QByteArray &attributes, const QByteArray &element) {
            write(QStringLiteral("Settings/compile.xml"), "<CompileSettings><ProjectSettings><Content" + attributes + ">" + element + "</Content></ProjectSettings></CompileSettings>");
        };
        project("Type=\"Words\" CountIncludedOnly=\"No\" CurrentCompileGroupOnly=\"Yes\"");
        QCOMPARE(read().draft.count, 11);
        group({}, "<CompileGroup Type=\"BinderItem\">A</CompileGroup>");
        QCOMPARE(read().draft.count, 4);
        group(" IncludeGroupText=\"Yes\"", "<CompileGroup Type=\"BinderItem\">A</CompileGroup>");
        QCOMPARE(read().draft.count, 6);
        group({}, "<CompileGroup Type=\"Collection\">C</CompileGroup>");
        QCOMPARE(read().draft.count, 9);
        group({}, "<CompileGroup Type=\"BinderItem\">D</CompileGroup>");
        QCOMPARE(read().draft.count, 11);
        group({}, "<CompileGroup Type=\"Selection\"/>");
        QCOMPARE(read().draft.count, 11);

        DocumentCounts counts;
        const auto again = [&] { return load(m_project, at("2026-03-10 15:00"), &counts).draft.count; };
        QCOMPARE(again(), 11);
        QCOMPARE(counts.filesRead(), 3);
        QCOMPARE(again(), 11);
        QCOMPARE(counts.filesRead(), 0);
        QVERIFY(counts.upToDate());
        document(QStringLiteral("B"), "five");
        QVERIFY(!counts.upToDate());
        QCOMPARE(again(), 7);
        QCOMPARE(counts.filesRead(), 1);
        document(QStringLiteral("D"), "new");
        QVERIFY(!counts.upToDate());
        QCOMPARE(again(), 8);
        QVERIFY(QFile::remove(m_project + QStringLiteral("/Files/Data/B/content.rtf")));
        QCOMPARE(again(), 7);

        project("Type=\"Words\" CountIncludedOnly=\"Yes\"", "1.5");
        QCOMPARE(read().draft.count, 0);
        write(QStringLiteral("Files/Docs/4.rtf"), "{\\rtf1 old text}");
        QCOMPARE(read().draft.count, 2);
    }

    void history()
    {
        QVERIFY(parseHistory({}).isEmpty());
        QVERIFY(parseHistory("<WritingHistory><Day").isEmpty());
        const QList<Day> days = parseHistory("<WritingHistory>"
            "<Day dwc=\"1\" dcc=\"5\" owc=\"-19\" occ=\"-41\" s=\"5000\" st=\"c\">2026-03-09</Day>"
            "<Day dwc=\"9\" dcc=\"57\" dtwc=\"9\">2022-03-11</Day><Day dwc=\"1\">nonsense</Day></WritingHistory>");
        QCOMPARE(days.size(), 2);
        QCOMPARE(days.first().date, QDate(2022, 3, 11));
        QCOMPARE(days.last().draft.characters, 5);
        QCOMPARE(days.last().other.words, -19);
    }

    void sessionFromHistory()
    {
        write(QStringLiteral("Files/writing.history"), "<WritingHistory><Day dwc=\"7\" dcc=\"70\" owc=\"1\" occ=\"2\">2026-03-09</Day>"
                                                       "<Day dwc=\"-5\" dcc=\"-50\" owc=\"3\" occ=\"4\">2026-03-10</Day></WritingHistory>");
        const auto session = [this](const QByteArray &attributes) {
            scrivx("<ProjectTargets><SessionTarget " + attributes + ">100</SessionTarget><PreviousSession Words=\"99\" Characters=\"99\" Date=\"2026-03-10 14:00:00\"/></ProjectTargets>");
        };
        session("Type=\"Words\" CountDraftOnly=\"Yes\" AllowNegatives=\"Yes\" ResetType=\"Time\" ResetTime=\"00:00\"");
        QCOMPARE(read().session.count, -5);
        QCOMPARE(read().session.target, 100);
        QCOMPARE(read("2026-03-11 08:00").session.count, 0);
        session("Type=\"Words\" CountDraftOnly=\"No\" AllowNegatives=\"Yes\"");
        QCOMPARE(read().session.count, -2);
        session("Type=\"Words\" CountDraftOnly=\"Yes\" AllowNegatives=\"No\"");
        QCOMPARE(read().session.count, 0);
        session("Type=\"Characters\" CountDraftOnly=\"Yes\" ResetType=\"Time\" ResetTime=\"04:00\"");
        QCOMPARE(read("2026-03-10 03:00").session.count, 20); // the evening before belongs to it
        QCOMPARE(read("2026-03-10 05:00").session.count, -50);
    }

    // Scrivener for Windows keeps the session itself.
    void sessionStored()
    {
        write(QStringLiteral("Files/writing.history"), "<WritingHistory><Day dwc=\"-49\" dcc=\"-300\">2026-03-10</Day></WritingHistory>");
        const auto project = [this](const QByteArray &reset) {
            scrivx("<ProjectTargets><SessionTarget Type=\"Words\" AllowNegatives=\"No\" " + reset + ">10</SessionTarget>"
                   "<PreviousSession Words=\"3\" Characters=\"15\" Date=\"2026-03-10 14:00:00\"/></ProjectTargets>", {}, "SCRWIN-3.1.6.1");
        };
        project("ResetType=\"Time\" ResetTime=\"00:00\"");
        QCOMPARE(read().session.count, 3);
        QCOMPARE(read("2026-03-11 00:01").session.count, 0);
        project("ResetType=\"Time\" ResetTime=\"14:30\"");
        QCOMPARE(read().session.count, 0);
        project("ResetType=\"Never\"");
        QCOMPARE(read("2026-05-01 00:01").session.count, 3);
    }

    void recentHistory()
    {
        write(QStringLiteral("Files/writing.history"), "<WritingHistory><Day dwc=\"1\">2026-03-09</Day></WritingHistory>");
        const QByteArray counts = "<DraftWordCount>8</DraftWordCount><DraftCharCount>40</DraftCharCount><OtherWordCount>0</OtherWordCount><OtherCharCount>0</OtherCharCount>";
        scrivx({}, "<RecentWritingHistory Date=\"2026-03-10 00:00:00 +0900\">" + counts + "</RecentWritingHistory>");
        QCOMPARE(read().history.size(), 2);
        QCOMPARE(read().session.count, 8);
        scrivx({}, "<RecentWritingHistory Date=\"2026-03-09 00:00:00 +0900\">" + counts + "</RecentWritingHistory>");
        QCOMPARE(read().history.size(), 1);
        QCOMPARE(read().history.last().draft.words, 8);
    }

    void deadlineTarget()
    {
        QCOMPARE(parseWritingDays(QStringLiteral("3, 5-6")), (QSet<int>{3, 5, 6}));
        QCOMPARE(parseWritingDays({}).size(), 7);
        QCOMPARE(parseWritingDays(QStringLiteral("x, 9")).size(), 7);
        // Wednesday; Thursday 24, Friday 25 and Tuesday 29 are written on.
        const auto daily = [](qint64 count, qint64 today, bool on, qint64 target) {
            return targetFromDeadline(target, count, today, QDate(2026, 12, 23), QDate(2026, 12, 29), {3, 5, 6}, on);
        };
        QCOMPARE(daily(1000, 0, true, 4000), 1000);
        QCOMPARE(daily(1000, 0, false, 4000), 1500);
        QCOMPARE(daily(1300, 300, true, 4000), 1000);
        QCOMPARE(daily(1000, 0, true, 1000), 0);
        QCOMPARE(daily(1000, 0, true, 4001), 1001);
        QCOMPARE(targetFromDeadline(100, 0, 0, QDate(2026, 12, 23), QDate(2026, 12, 1), {1}, true), 0);

        document(QStringLiteral("D"), "one two three four");
        scrivx("<ProjectTargets><DraftTarget Type=\"Words\" CountIncludedOnly=\"Yes\" Deadline=\"2026-03-12 00:00:00 +0900\" IgnoreDeadline=\"No\">10</DraftTarget>"
               "<SessionTarget Type=\"Words\" DeterminedFromDeadline=\"Yes\" CanWriteOnDeadlineDate=\"Yes\">0</SessionTarget></ProjectTargets>");
        QCOMPARE(read().session.target, 2); // 6 left, 3 days
    }

    void broken()
    {
        QVERIFY(!read().valid);
        write(QStringLiteral("P.scrivx"), "<ScrivenerProject><Binder>");
        QVERIFY(!read().valid);
        write(QStringLiteral("P.scrivx"), "<ScrivenerProject/>");
        QVERIFY(read().valid);
        QCOMPARE(read().draft.count, 0);
        QCOMPARE(projectFolder(m_project + QStringLiteral("/P.scrivx")), m_project);
        QCOMPARE(projectFolder(QStringLiteral("file://") + m_project), m_project);
    }

    void projectList()
    {
        scrivx({});
        QFile conf(m_dir->filePath(QStringLiteral("s.conf")));
        QVERIFY(conf.open(QIODevice::WriteOnly));
        conf.write("[General]\nFavoriteProjects=" + m_project.toUtf8() + "\nRecent=/nonexistent/x.scriv, " + m_project.toUtf8() + "/P.scrivx\n");
        conf.close();
        const QList<ProjectEntry> list = readProjectList(ProjectSource::SettingsFile, conf.fileName(), {});
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.first().path, m_project);
        QVERIFY(list.first().favorite);

        // As the KRunner plugin has it.
        const QByteArray before = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", m_dir->path().toUtf8());
        QVERIFY(readProjectList(ProjectSource::AsSearch, {}, {}).isEmpty());
        QVERIFY(QDir(m_dir->path()).mkpath(QStringLiteral("scrivener-runner")));
        QFile json(m_dir->filePath(QStringLiteral("scrivener-runner/config.json")));
        QVERIFY(json.open(QIODevice::WriteOnly));
        json.write("{\"settings_source\": \"file\", \"settings_file\": \"" + conf.fileName().toUtf8() + "\"}");
        json.close();
        QCOMPARE(readProjectList(ProjectSource::AsSearch, {}, {}).size(), 1);
        before.isNull() ? qunsetenv("XDG_CONFIG_HOME") : qputenv("XDG_CONFIG_HOME", before);
    }

    // Shown, followed when saved, and not read again when nothing changed.
    void follows()
    {
        scrivx("<ProjectTargets><DraftTarget Type=\"Words\" CountIncludedOnly=\"Yes\">10</DraftTarget></ProjectTargets>");
        ScrivenerProject project;
        QSignalSpy checked(&project, &ScrivenerProject::checked);
        QSignalSpy changed(&project, &ScrivenerProject::changed);
        QCOMPARE(project.status(), ScrivenerProject::NoProject);
        project.setPath(m_project + QStringLiteral("/P.scrivx"));
        QCOMPARE(project.status(), ScrivenerProject::Loading);
        QVERIFY(checked.wait());
        QCOMPARE(project.status(), ScrivenerProject::Ready);
        QCOMPARE(project.draftTarget(), 10);
        QCOMPARE(project.draftCount(), 0);

        changed.clear();
        project.check();
        QVERIFY(checked.wait());
        QCOMPARE(changed.count(), 0);

        write(QStringLiteral("Files/writing.history"), "<WritingHistory><Day dwc=\"1\">2026-03-01</Day></WritingHistory>");
        QVERIFY(changed.wait(5000)); // seen by the watcher
        QCOMPARE(project.history().size(), 1);

        // A document alone is noticed when looked for.
        document(QStringLiteral("D"), "one two");
        project.check();
        QVERIFY(changed.wait(5000));
        QCOMPARE(project.draftCount(), 2);

        scrivx("<ProjectTargets><DraftTarget Type=\"Words\" CountIncludedOnly=\"Yes\">20</DraftTarget></ProjectTargets>");
        QVERIFY(changed.wait(5000)); // seen by the watcher
        QCOMPARE(project.draftTarget(), 20);

        QVERIFY(QDir(m_project).removeRecursively());
        QTRY_COMPARE_WITH_TIMEOUT(project.status(), ScrivenerProject::Missing, 5000);
    }
};

QTEST_GUILESS_MAIN(ScrivTest)
#include "scrivtest.moc"
