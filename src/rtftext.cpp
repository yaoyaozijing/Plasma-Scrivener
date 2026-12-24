#include "rtftext.h"

#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>

#include <algorithm>

namespace {
const QSet<QByteArrayView> &skippedGroups()
{
    static const QSet<QByteArrayView> words{
        "colortbl", "stylesheet", "info", "pict", "fldinst", "listtable", "listoverridetable", "filetbl", "revtbl",
        "rsidtbl", "pgdsctbl", "xmlnstbl", "mmathPr", "generator", "footnote", "header", "headerl", "headerr", "headerf",
        "footer", "footerl", "footerr", "footerf", "ftnsep", "ftnsepc", "ftncn", "aftnsep", "aftnsepc", "aftncn",
        "annotation", "atnid", "atnauthor", "atndate", "atnref", "atntime", "atrfstart", "atrfend", "object", "shp",
        "shpgrp", "shpinst", "shprslt", "shptxt", "nonshppict", "do", "pn", "pntext", "listtext", "xe", "tc", "txe",
        "rxe", "bkmkstart", "bkmkend", "scrivenerpdf", "mathmlequation"};
    return words;
}

char16_t specialCharacter(QByteArrayView word)
{
    static const QHash<QByteArrayView, char16_t> words{
        {"par", u'\n'}, {"sect", u'\n'}, {"cell", u'\n'}, {"nestcell", u'\n'}, {"row", u'\n'}, {"page", u'\n'},
        {"tab", u'\t'}, {"line", u'\u2028'}, {"emdash", u'\u2014'}, {"endash", u'\u2013'}, {"bullet", u'\u2022'},
        {"lquote", u'\u2018'}, {"rquote", u'\u2019'}, {"ldblquote", u'\u201C'}, {"rdblquote", u'\u201D'},
        {"emspace", u'\u2003'}, {"enspace", u'\u2002'}, {"qmspace", u'\u2005'}, {"zwj", u'\u200D'}, {"zwnj", u'\u200C'},
        {"zwbo", u'\u200B'}, {"zwnbo", u'\uFEFF'}, {"ltrmark", u'\u200E'}, {"rtlmark", u'\u200F'}};
    return words.value(word, 0);
}

int codepageOf(int charset)
{
    switch (charset) {
    case 77: return 10000;
    case 128: return 932;
    case 129: return 949;
    case 134: return 936;
    case 136: return 950;
    case 161: return 1253;
    case 162: return 1254;
    case 163: return 1258;
    case 177: return 1255;
    case 178: return 1256;
    case 186: return 1257;
    case 204: return 1251;
    case 222: return 874;
    case 238: return 1250;
    default: return 0; // the document's
    }
}

QByteArray encodingName(int codepage)
{
    switch (codepage) {
    case 932: return "Shift_JIS";
    case 936: case 54936: return "GB18030";
    case 949: return "EUC-KR";
    case 950: return "Big5";
    case 10000: return "macintosh";
    case 65001: return "UTF-8";
    default: return "windows-" + QByteArray::number(codepage);
    }
}

struct Group {
    int uc = 1;
    int font = -1;
    bool fonts = false; // inside \fonttbl
};

class Reader
{
public:
    explicit Reader(const QByteArray &rtf) : p(rtf.constData()), end(p + rtf.size()) {}

    QString read()
    {
        while (p < end) {
            const char c = *p;
            if (c == '{') {
                ++p;
                if (skipsGroup()) {
                    skipGroup();
                } else {
                    m_groups.append(m_group);
                }
                m_fallback = 0;
            } else if (c == '}') {
                ++p;
                m_fallback = 0;
                if (m_groups.isEmpty()) break;
                m_group = m_groups.takeLast();
                if (m_groups.isEmpty()) break; // the document ends here
            } else if (c == '\\') {
                ++p;
                control();
            } else if (c == '\r' || c == '\n' || c == '\0') {
                ++p;
            } else {
                const char *start = p;
                while (p < end && *p != '{' && *p != '}' && *p != '\\' && *p != '\r' && *p != '\n' && *p != '\0') ++p;
                const qsizetype skipped = qMin<qsizetype>(m_fallback, p - start);
                m_fallback -= int(skipped);
                start += skipped;
                if (start < p) bytes(start, p - start);
            }
        }
        flush();
        return m_text;
    }

private:
    // After a '{': whether nothing of the group is text.
    bool skipsGroup() const
    {
        const char *q = p;
        while (q < end && (*q == '\r' || *q == '\n' || *q == ' ')) ++q;
        if (q + 1 >= end || *q != '\\') return false;
        if (*++q == '*') return true;
        const char *start = q;
        while (q < end && isLetter(*q)) ++q;
        return q > start && skippedGroups().contains(QByteArrayView(start, q - start));
    }

    static bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
    static bool isDigit(char c) { return c >= '0' && c <= '9'; }

    // To the end of the group just entered.
    void skipGroup()
    {
        for (int depth = 1; p < end; ++p) {
            if (*p == '{') {
                ++depth;
            } else if (*p == '}') {
                if (--depth == 0) {
                    ++p;
                    return;
                }
            } else if (*p == '\\') {
                ++p;
                if (end - p > 4 && qstrncmp(p, "bin", 3) == 0 && isDigit(p[3])) {
                    p += 3;
                    qint64 size = 0;
                    while (p < end && isDigit(*p) && size < end - p) size = size * 10 + (*p++ - '0');
                    p += qMin<qint64>(size, end - p); // the space before the data; the loop steps on
                    if (p >= end) return;
                }
            }
        }
    }

    void control()
    {
        if (p >= end) return;
        if (!isLetter(*p)) {
            const char c = *p++;
            if (c == '\'') {
                bool ok = false;
                const char byte = char(QByteArray(p, qMin<qsizetype>(2, end - p)).toInt(&ok, 16));
                p += qMin<qsizetype>(2, end - p);
                if (m_fallback > 0) {
                    --m_fallback;
                } else if (ok) {
                    bytes(&byte, 1);
                }
                return;
            }
            if (m_fallback > 0) {
                --m_fallback;
                return;
            }
            switch (c) {
            case '\\': case '{': case '}': bytes(&c, 1); break;
            case '\r': case '\n': character(u'\n'); break;
            case '~': character(u'\u00A0'); break;
            case '_': character(u'\u2011'); break;
            default: break;
            }
            return;
        }
        const char *start = p;
        while (p < end && isLetter(*p)) ++p;
        const QByteArrayView word(start, p - start);
        const bool negative = p + 1 < end && *p == '-' && isDigit(p[1]);
        if (negative) ++p;
        const bool hasNumber = p < end && isDigit(*p);
        qint64 number = 0;
        while (p < end && isDigit(*p)) {
            if (number < 1'000'000'000) number = number * 10 + (*p - '0');
            ++p;
        }
        if (negative) number = -number;
        if (p < end && *p == ' ') ++p;

        if (word == "bin") {
            p += std::clamp<qint64>(number, 0, end - p);
            return;
        }
        if (m_fallback > 0) {
            --m_fallback;
            return;
        }
        if (word == "u") {
            character(char16_t(number));
            m_fallback = m_group.uc;
        } else if (word == "uc") {
            m_group.uc = hasNumber ? int(std::clamp<qint64>(number, 0, 16)) : 1;
        } else if (word == "f") {
            m_group.font = int(number);
        } else if (word == "fonttbl") {
            m_group.fonts = true;
        } else if (word == "fcharset") {
            if (m_group.fonts) m_fonts.insert(m_group.font, codepageOf(int(number)));
        } else if (word == "ansicpg") {
            if (number > 0) m_codepage = int(number);
        } else if (word == "mac") {
            m_codepage = 10000;
        } else if (word == "deff") {
            m_group.font = int(number);
        } else if (const char16_t c = specialCharacter(word)) {
            character(c);
        }
    }

    void character(char16_t c)
    {
        if (m_group.fonts) return;
        flush();
        m_text += QChar(c);
    }

    // Collected, as a character may be made of two of them.
    void bytes(const char *data, qsizetype size)
    {
        if (m_group.fonts) return;
        const int font = m_fonts.value(m_group.font);
        const int codepage = font ? font : m_codepage;
        if (codepage != m_pendingCodepage) flush();
        m_pendingCodepage = codepage;
        m_pending.append(data, size);
    }

    void flush()
    {
        if (m_pending.isEmpty()) return;
        const bool ascii = std::none_of(m_pending.cbegin(), m_pending.cend(), [](char c) { return c & 0x80; });
        if (ascii) {
            m_text += QLatin1StringView(m_pending);
        } else {
            QStringDecoder decoder(encodingName(m_pendingCodepage).constData());
            m_text += decoder.isValid() ? QString(decoder(m_pending)) : QString::fromLatin1(m_pending);
        }
        m_pending.clear();
    }

    const char *p;
    const char *end;
    QString m_text;
    QByteArray m_pending;
    int m_pendingCodepage = 0;
    int m_codepage = 1252;
    int m_fallback = 0; // what stands for the last \u in readers that do not know it
    Group m_group;
    QList<Group> m_groups;
    QHash<int, int> m_fonts; // code pages
};
} // namespace

QString rtfToText(const QByteArray &rtf)
{
    if (!rtf.trimmed().startsWith("{\\rtf")) return {};
    QString text = Reader(rtf).read();
    // Styles, footnotes, annotations and linked images, which Scrivener marks in the text.
    if (text.contains(QLatin1String("<$Scr")) || text.contains(QLatin1String("<!$Scr"))
        || text.contains(QLatin1String("Scrv_")) || text.contains(QLatin1String("{$SCRImageLink"))) {
        static const QRegularExpression markup(QStringLiteral(
            R"(<!?\$Scr[^<>\s]{0,64}>|\{\\Scrv_fn=|\{\\Scrv_ps=[^}\n]{0,256}\}|\{\\Scrv_annot *\\color=(?:#[0-9A-Fa-f]{6}|\{?\\R=[\d.]+\\G=[\d.]+\\B=[\d.]+\}?) *\\text=|\{\$SCRImageLink(?:\[[^\]\n]{0,64}\])?=[^}\n]{0,1024}\}|\\end_Scrv_(?:ps|fn|annot)\})"));
        text.remove(markup);
    }
    return text;
}
