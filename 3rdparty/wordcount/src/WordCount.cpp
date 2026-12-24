#include "wordcount/WordCount.h"
#include "WordCountInternal.h"

#include <QtCore/QChar>
#include <QtCore/QSemaphore>
#include <QtCore/QThreadPool>

#include <algorithm>
#include <cstring>
#include <thread>
#include <vector>

namespace wordcount {
namespace {

// ---------------------------------------------------------------------------
// 字符分类 / Character classes
// ---------------------------------------------------------------------------
enum Cls : quint8 {
    C_Other = 0, // 西文（含全角字母数字）、韩文、数字、emoji：组成以空白分隔的单词
                 // Latin (incl. full-width letters/digits), Korean, digits, emoji:
                 // form space-delimited words
    C_Space,     // 空白：分词，计入字符数（含空格）
                 // Whitespace: splits words, counted in characters (with spaces)
    C_Asian,     // 东亚字符（非标点）：每个计 1 字
                 // East Asian character (not punctuation): 1 word each
    C_Punct,     // 西文/通用标点与符号：不计字数，切断单词
                 // General punctuation and symbols: no word, splits words
    C_PunctSep,  // 东亚/全角标点与符号：不计字数，切断单词
                 // East Asian / full-width punctuation and symbols: no word, splits words
    C_TermEast,  // 东亚句末标点 。！？：同 C_PunctSep，并结束句子
                 // East Asian sentence terminator: like C_PunctSep, ends a sentence
    C_Sep,       // 段内换行、零宽空格：分词，不计字符
                 // Line break, zero-width space: splits words, not counted
    C_Ignore,    // 零宽/格式控制字符：完全忽略
                 // Zero-width / format controls: ignored entirely
    // 以下各类走慢速路径 / The following classes take the slow path:
    C_ParaBreak, // 段落分隔 / Paragraph separator
    C_TermWest,  // 西文句末标点 . ! ?（需向后看；. 夹在数字间时连接）
                 // Western terminator (needs look-ahead; . between digits joins)
    C_Joiner,    // ' ’ - ‐ ‑：两侧都是单词字符时连接，否则切断
                 // ' ’ - ‐ ‑: join when both neighbours are word characters, else split
    C_NumJoiner, // ,：两侧都是数字时连接，否则切断 / ,: joins between digits, else splits
    C_HighSur,   // 高位代理 / High surrogate
    C_Count
};

// 部首、笔画、带圈与兼容 CJK 字符：Unicode 归为符号，但实际按汉字使用
// Radicals, strokes, enclosed and compatibility CJK: Unicode symbols used as ideographs
bool isIdeographicSymbol(char32_t c)
{
    return (c >= 0x2E80 && c <= 0x2FDF)     // 部首、康熙部首 / radicals, Kangxi radicals
        || (c >= 0x31C0 && c <= 0x31EF)     // CJK 笔画 / CJK strokes
        || (c >= 0x3200 && c <= 0x33FF)     // 带圈 CJK、CJK 兼容 / enclosed CJK, compatibility
        || (c >= 0x1F200 && c <= 0x1F2FF);  // 带圈表意文字补充 / enclosed ideographic suppl.
}

// 基本平面中 Emoji_Presentation=Yes 的字符（Unicode 15.1）
// BMP characters with Emoji_Presentation=Yes (Unicode 15.1)
bool isBmpEmojiPresentation(char32_t c)
{
    static constexpr char16_t kRanges[][2] = {
        {0x231A, 0x231B}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0}, {0x23F3, 0x23F3},
        {0x25FD, 0x25FE}, {0x2614, 0x2615}, {0x2648, 0x2653}, {0x267F, 0x267F},
        {0x2693, 0x2693}, {0x26A1, 0x26A1}, {0x26AA, 0x26AB}, {0x26BD, 0x26BE},
        {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4}, {0x26EA, 0x26EA},
        {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD},
        {0x2705, 0x2705}, {0x270A, 0x270B}, {0x2728, 0x2728}, {0x274C, 0x274C},
        {0x274E, 0x274E}, {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797},
        {0x27B0, 0x27B0}, {0x27BF, 0x27BF}, {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50},
        {0x2B55, 0x2B55},
    };
    for (const auto &r : kRanges)
        if (c >= r[0] && c <= r[1])
            return true;
    return false;
}

struct ClassTable {
    quint8 t[65536];

    void set(uint a, uint b, Cls c)
    {
        for (uint i = a; i <= b; ++i)
            t[i] = c;
    }

    ClassTable()
    {
        std::memset(t, C_Other, sizeof t);

        set(0x2E80, 0x2FFF, C_Asian); // 部首、康熙部首、表意文字描述符 / radicals, IDCs
        set(0x3001, 0x312F, C_Asian); // CJK 符号和标点、假名、注音 / CJK symbols, kana, bopomofo
        set(0x3190, 0x9FFF, C_Asian); // 汉文训读…扩展 A、基本区 / kanbun … Ext-A, URO
        set(0xF900, 0xFAFF, C_Asian); // CJK 兼容表意文字 / compatibility ideographs
        set(0xFE10, 0xFE1F, C_Asian); // 竖排标点 / vertical forms
        set(0xFE30, 0xFE6F, C_Asian); // CJK 兼容形式、小写变体 / compat & small forms
        set(0xFF01, 0xFF9F, C_Asian); // 全角 ASCII、半角片假名 / full-width ASCII, half-width kana
        set(0xFFE0, 0xFFE6, C_Asian); // 全角符号 / full-width signs

        // 全角字母数字按西文处理（与 Pages 一致）：ＡＢＣ１２３ 连成一个词
        // Full-width letters/digits behave like Latin (as in Pages): ＡＢＣ１２３ is one word
        set(0xFF10, 0xFF19, C_Other);
        set(0xFF21, 0xFF3A, C_Other);
        set(0xFF41, 0xFF5A, C_Other);

        // 标点（P*）与符号（S*）全角半角一律不计字数；东亚区段内的切断单词。
        // 例外：默认彩色显示的 emoji 计字；部首、笔画、带圈/兼容 CJK 字符按表意文字计。
        // Punctuation (P*) and symbols (S*), full- or half-width, are never words; inside
        // East Asian blocks they also split words. Exceptions: emoji with default emoji
        // presentation count as words; radicals, strokes and enclosed/compatibility CJK
        // characters count as ideographs.
        for (uint c = 0x21; c < 0x10000; ++c) {
            const char32_t ch = char32_t(c);
            if (!QChar::isPunct(ch) && (!QChar::isSymbol(ch) || isIdeographicSymbol(ch)
                                        || isBmpEmojiPresentation(ch)))
                continue;
            t[c] = t[c] == C_Asian ? C_PunctSep : C_Punct;
        }

        // 句末标点 / Sentence terminators
        for (uint c : {0x002Eu, 0x0021u, 0x003Fu, 0x203Cu, 0x2047u, 0x2048u, 0x2049u})
            t[c] = C_TermWest;
        for (uint c : {0x3002u, 0xFF01u, 0xFF1Fu, 0xFF61u, 0xFE52u, 0xFE56u, 0xFE57u})
            t[c] = C_TermEast;

        // 词内连接符（与 Pages 一致）：don't、e-mail、1-2 为 1 词；3.14、1,000 为 1 词
        // In-word joiners (as in Pages): don't, e-mail, 1-2 are one word; so are 3.14, 1,000
        for (uint c : {0x0027u, 0x2019u, 0x002Du, 0x2010u, 0x2011u})
            t[c] = C_Joiner;
        t[0x002C] = C_NumJoiner;

        set(0x0000, 0x001F, C_Ignore);
        set(0x0009, 0x0009, C_Space);
        set(0x000A, 0x000A, C_ParaBreak);
        set(0x000B, 0x000B, C_Sep); // 手动换行 / manual line break
        set(0x000C, 0x000C, C_ParaBreak); // 分页符 / page break
        set(0x000D, 0x000D, C_ParaBreak);
        set(0x0020, 0x0020, C_Space);
        set(0x007F, 0x009F, C_Ignore);
        set(0x0085, 0x0085, C_ParaBreak);
        set(0x00A0, 0x00A0, C_Space);
        set(0x00AD, 0x00AD, C_Ignore);
        set(0x1680, 0x1680, C_Space);
        set(0x2000, 0x200A, C_Space);
        set(0x200B, 0x200B, C_Sep);
        set(0x200C, 0x200F, C_Ignore);
        set(0x2028, 0x2028, C_Sep);
        set(0x2029, 0x2029, C_ParaBreak);
        set(0x202A, 0x202E, C_Ignore);
        set(0x202F, 0x202F, C_Space);
        set(0x205F, 0x205F, C_Space);
        set(0x2060, 0x206F, C_Ignore);
        set(0x3000, 0x3000, C_Space);
        set(0xD800, 0xDBFF, C_HighSur);
        set(0xFDD0, 0xFDEF, C_Ignore); // QTextDocument 帧标记 / QTextDocument frame markers
        set(0xFE00, 0xFE0F, C_Ignore);
        set(0xFEFF, 0xFEFF, C_Ignore);
        set(0xFFF9, 0xFFFC, C_Ignore);
    }
};

const quint8 *classTable()
{
    static const ClassTable instance;
    return instance.t;
}

Cls classifySupplementary(char32_t cp)
{
    const bool punct = QChar::isPunct(cp);
    if ((cp >= 0x20000 && cp <= 0x3FFFF)     // CJK 扩展 B–H / CJK Ext-B…H
        || (cp >= 0x1AFF0 && cp <= 0x1B16F)  // 假名扩展/补充 / kana extensions
        || (cp >= 0x16FE0 && cp <= 0x16FFF)  // 表意符号和标点 / ideographic symbols
        || (cp >= 0x1F200 && cp <= 0x1F2FF)) // 带圈表意文字补充 / enclosed ideographs
        return punct ? C_PunctSep : C_Asian;
    if (punct) return C_Punct;
    // 补充平面的 emoji 区（含国旗、肤色修饰）计字，其余符号同标点
    // Supplementary emoji blocks (incl. flags, skin tones) count; other symbols are
    // treated like punctuation
    if (QChar::isSymbol(cp) && !(cp >= 0x1F000 && cp <= 0x1FAFF)) return C_Punct;
    if (cp >= 0xE0000 && cp <= 0xE007F) return C_Ignore;
    if (cp >= 0xE0100 && cp <= 0xE01EF) return C_Ignore;
    return C_Other;
}

// ---------------------------------------------------------------------------
// 动作表 / Action table
//
// 每个码元预先算好一个“动作”字节，只按码元查表（与状态无关）。这样相邻字符的查表
// 互不依赖，CPU 可以流水并行；“是否在单词中”这 1 位状态只用位运算更新。
// Every code unit maps to a precomputed "action" byte, looked up by code unit only
// (independent of state), so lookups for neighbouring characters do not depend on each
// other and the CPU can pipeline them. The single "inside a word" state bit is updated
// with plain bit operations.
//
//   bit0 A_WORDCH  单词字符：不在单词中时开始新词（字数 +1）
//                  word character: starts a new word (+1) when not inside one
//   bit1 A_ASIAN   东亚字符：字数 +1，并结束当前单词
//                  East Asian character: +1 word, ends the current word
//   bit2 A_CHAR    字符数（无空格）+1 / +1 character (no spaces)
//   bit3 A_SPACE   空白 +1 / +1 whitespace
//   bit4 A_KEEP    保持单词状态（忽略字符）；否则状态清零
//                  keep the word state (ignorables); else reset it
//   bit5 A_SENT    东亚句末标点：结束句子 / East Asian terminator: ends a sentence
//   bit7 A_SLOW    段落分隔 / 西文句末标点 / 连接符 / 代理对 → 慢速路径（低位为类别）
//                  paragraph separator / Western terminator / joiner / surrogate → slow path
//                  (low bits hold the class)
// ---------------------------------------------------------------------------
enum : quint8 {
    A_WORDCH = 1, A_ASIAN = 2, A_CHAR = 4, A_SPACE = 8, A_KEEP = 16, A_SENT = 32, A_SLOW = 128
};

constexpr quint8 actionFor(int cls)
{
    switch (cls) {
    case C_Other:    return A_WORDCH | A_CHAR;
    case C_Space:    return A_SPACE;
    case C_Asian:    return A_ASIAN | A_CHAR;
    case C_Punct:    return A_CHAR;
    case C_PunctSep: return A_CHAR;
    case C_TermEast: return A_CHAR | A_SENT;
    case C_Sep:      return 0;
    case C_Ignore:   return A_KEEP;
    default:         return quint8(A_SLOW | cls); // 慢速路径各类 / slow-path classes
    }
}

struct ActionTable {
    quint8 t[65536];
    ActionTable()
    {
        const quint8 *cls = classTable();
        for (int c = 0; c < 65536; ++c)
            t[c] = actionFor(cls[c]);
    }
};

const quint8 *actionTable()
{
    static const ActionTable instance;
    return instance.t;
}

inline bool isLowSurrogate(char16_t c) { return c >= 0xDC00 && c <= 0xDFFF; }

inline char32_t codePointAt(const char16_t *p, qsizetype j, qsizetype n)
{
    if (p[j] >= 0xD800 && p[j] <= 0xDBFF && j + 1 < n && isLowSurrogate(p[j + 1]))
        return 0x10000 + ((char32_t(p[j]) - 0xD800) << 10) + (char32_t(p[j + 1]) - 0xDC00);
    return p[j];
}

// p[j] 处（或以 p[j] 结尾的代理对）是否为单词字符
// Whether the character at p[j] (or the surrogate pair ending there) is a word character
bool isWordCharAt(const char16_t *p, qsizetype j, qsizetype n, bool endsAtJ)
{
    if (j < 0 || j >= n)
        return false;
    char32_t cp = p[j];
    if (endsAtJ && isLowSurrogate(p[j]) && j > 0 && p[j - 1] >= 0xD800 && p[j - 1] <= 0xDBFF)
        cp = codePointAt(p, j - 1, n);
    else if (!endsAtJ)
        cp = codePointAt(p, j, n);
    return (cp > 0xFFFF ? classifySupplementary(cp) : Cls(classTable()[cp])) == C_Other;
}

inline bool isDigitAt(const char16_t *p, qsizetype j, qsizetype n)
{
    return j >= 0 && j < n && QChar::isDigit(char32_t(p[j]));
}

// 句末标点后可以跟随的收尾字符：右引号、右括号、其他句末标点
// Characters that may trail a terminator: closing quotes/brackets, more terminators
inline bool isSentenceTrailer(char16_t c)
{
    switch (c) {
    case u'"': case u'\'': case u')': case u']': case u'}':
    case u'.': case u'!': case u'?':
    case 0x2019: case 0x201D: case 0x00BB: case 0x203A: // ’ ” » ›
    case 0x300D: case 0x300F: case 0x3011: case 0x300B: case 0x3009: // 」』】》〉
    case 0xFF09: case 0xFF3D: case 0x3015: case 0x3017:              // ）］〕〗
    case 0x203C: case 0x2047: case 0x2048: case 0x2049:
        return true;
    default:
        return false;
    }
}

// 西文句末标点 p[i] 是否真的结束句子：跳过收尾字符后，遇到文本结尾、空白、换行、
// 东亚字符或东亚标点才算（排除 3.14、e.g、www.example.com 之类）。
// Whether the Western terminator p[i] really ends a sentence: after skipping trailers, it
// must be followed by the end of text, whitespace, a line break, or an East Asian
// character/punctuation (so 3.14, e.g, www.example.com do not end sentences).
bool westTerminatorEndsSentence(const char16_t *p, qsizetype i, qsizetype n)
{
    qsizetype j = i + 1;
    while (j < n && isSentenceTrailer(p[j]))
        ++j;
    if (j >= n)
        return true;
    quint8 cls = classTable()[p[j]];
    if (cls == C_HighSur)
        cls = (j + 1 < n && isLowSurrogate(p[j + 1]))
                ? classifySupplementary(0x10000 + ((char32_t(p[j]) - 0xD800) << 10)
                                        + (char32_t(p[j + 1]) - 0xDC00))
                : C_Other;
    switch (cls) {
    case C_Space: case C_Sep: case C_ParaBreak:
    case C_Asian: case C_PunctSep: case C_TermEast:
        return true;
    default:
        return false;
    }
}

// 核心计数循环。Blocks = true 时按 U+2029 分块，每块的结果追加到 blocks；
// emitTail 表示文本末尾（最后一个分隔符之后）还有一块需要输出。
// Core counting loop. With Blocks = true the text is split at U+2029 and each block's
// result is appended to blocks; emitTail means the text after the last separator is a
// block to emit as well.
template <bool Blocks>
WordStats countRangeT(const char16_t *p, qsizetype n, std::vector<WordStats> *blocks,
                      bool emitTail)
{
    const quint8 *A = actionTable();

    qint64 words = 0, chars = 0, spaces = 0, paras = 0, sents = 0;
    qint64 wordsAtSentenceStart = 0, charsAtParagraphStart = 0;
    quint32 inWord = 0; // 是否在单词中 / inside a word (0/1)

    auto endSentence = [&] {
        sents += words != wordsAtSentenceStart;
        wordsAtSentenceStart = words;
    };
    WordStats emitted; // 已输出的块的累计值 / running total of emitted blocks
    auto emitBlock = [&] {
        WordStats cur;
        cur.words = words;
        cur.charactersNoSpaces = chars;
        cur.characters = chars + spaces;
        cur.paragraphs = paras;
        cur.sentences = sents;
        blocks->push_back(cur - emitted);
        emitted = cur;
    };
    auto apply = [&](quint32 a) {
        const quint32 wordCh = a & A_WORDCH;
        words += ((a >> 1) & 1) | (wordCh & ~inWord);
        chars += (a >> 2) & 1;
        spaces += (a >> 3) & 1;
        inWord = wordCh | ((a >> 4) & inWord);
        // 用分支而非条件传送：实测（MSVC，中文为主文本）分支版更快
        // A branch, not a cmov: measured faster (MSVC, mostly-Chinese text)
        if (a & A_SENT)
            endSentence();
    };

    for (qsizetype i = 0; i < n; ++i) {
        const char16_t c = p[i];
        const quint32 a = A[c];
        if (Q_LIKELY(!(a & A_SLOW))) {
            apply(a);
            continue;
        }

        switch (a & 0x7F) {
        case C_ParaBreak:
            inWord = 0;
            if (c == u'\n' && i > 0 && p[i - 1] == u'\r')
                break; // \r\n 只算一个段落标记 / \r\n is a single paragraph mark
            paras += chars != charsAtParagraphStart;
            charsAtParagraphStart = chars;
            endSentence();
            if constexpr (Blocks) {
                if (c == 0x2029)
                    emitBlock();
            }
            break;
        case C_TermWest:
            ++chars;
            // 夹在数字间的 . 连接数字（3.14），否则切断单词
            // . between digits joins them (3.14); otherwise it splits words
            if (!(c == u'.' && isDigitAt(p, i - 1, n) && isDigitAt(p, i + 1, n)))
                inWord = 0;
            if (westTerminatorEndsSentence(p, i, n))
                endSentence();
            break;
        case C_Joiner:
            ++chars;
            if (!(isWordCharAt(p, i - 1, n, true) && isWordCharAt(p, i + 1, n, false)))
                inWord = 0;
            break;
        case C_NumJoiner:
            ++chars;
            if (!(isDigitAt(p, i - 1, n) && isDigitAt(p, i + 1, n)))
                inWord = 0;
            break;
        default: // C_HighSur
            if (i + 1 < n && isLowSurrogate(p[i + 1])) {
                const char32_t cp = 0x10000 + ((char32_t(c) - 0xD800) << 10)
                                  + (char32_t(p[i + 1]) - 0xDC00);
                ++i;
                apply(actionFor(classifySupplementary(cp)));
            } else {
                apply(actionFor(C_Other)); // 孤立代理 / lone surrogate
            }
            break;
        }
    }
    paras += chars != charsAtParagraphStart;
    endSentence();
    if constexpr (Blocks) {
        if (emitTail)
            emitBlock();
    }

    WordStats s;
    s.words = words;
    s.charactersNoSpaces = chars;
    s.characters = chars + spaces;
    s.paragraphs = paras;
    s.sentences = sents;
    return s;
}

inline WordStats countRange(const char16_t *p, qsizetype n)
{
    return countRangeT<false>(p, n, nullptr, false);
}

// ---------------------------------------------------------------------------
// 并行 / Parallelism
// ---------------------------------------------------------------------------
int threadCount(const CountOptions &o)
{
    if (o.maxThreads > 0)
        return o.maxThreads;
    const unsigned hw = std::thread::hardware_concurrency();
    return hw ? int(hw) : 4;
}

// 专用常驻线程池：避免每次统计都创建线程，也不与应用自己的全局线程池互相阻塞。
// 故意不析构（进程退出时由系统回收），避免在静态析构阶段等待线程。
// Dedicated, persistent thread pool: no thread creation per call, and no contention with
// the application's global pool. Intentionally never destroyed (the OS reclaims it at
// exit) so static destruction never waits on threads.
QThreadPool *pool()
{
    static QThreadPool *p = [] {
        auto *tp = new QThreadPool;
        const unsigned hw = std::thread::hardware_concurrency();
        tp->setMaxThreadCount(hw ? int(hw) : 4);
        tp->setExpiryTimeout(-1); // 线程常驻，随时可用 / keep threads alive
        return tp;
    }();
    return p;
}

// 执行 job(k)，k ∈ [0, jobs)；当前线程执行 job(0)，其余交给线程池
// Runs job(k) for k in [0, jobs); the calling thread runs job(0), the pool the rest.
template <typename Job>
void runParallel(int jobs, const Job &job)
{
    if (jobs <= 0)
        return;
    QSemaphore done;
    for (int k = 1; k < jobs; ++k) {
        pool()->start([&job, &done, k] {
            job(k);
            done.release();
        });
    }
    job(0);
    done.acquire(jobs - 1);
}

// 在 [from, n) 中找第一个段落分隔符之后的位置（\r\n 视为整体），找不到返回 n
// Position just after the first paragraph separator in [from, n) (\r\n as one), or n.
qsizetype nextParagraphBoundary(const char16_t *p, qsizetype from, qsizetype n)
{
    const quint8 *T = classTable();
    for (qsizetype i = from; i < n; ++i) {
        if (T[p[i]] == C_ParaBreak) {
            if (p[i] == u'\r' && i + 1 < n && p[i + 1] == u'\n')
                return i + 2;
            return i + 1;
        }
    }
    return n;
}

} // namespace

WordStats countTextSequential(QStringView text)
{
    return countRange(text.utf16(), text.size());
}

WordStats countText(QStringView text, const CountOptions &options)
{
    const qsizetype n = text.size();
    const int threads = threadCount(options);
    if (n < options.parallelThreshold || threads <= 1)
        return countTextSequential(text);

    // 按段落边界切块：各块统计状态互不依赖，求和结果与单线程完全一致
    // Split at paragraph boundaries: chunks share no state, so the sum equals the
    // single-threaded result exactly.
    const char16_t *p = text.utf16();
    std::vector<qsizetype> bounds{0};
    for (int k = 1; k < threads; ++k) {
        const qsizetype target = std::max(n * k / threads, bounds.back());
        const qsizetype b = nextParagraphBoundary(p, target, n);
        if (b >= n)
            break;
        if (b > bounds.back())
            bounds.push_back(b);
    }
    bounds.push_back(n);

    const int jobs = int(bounds.size()) - 1;
    std::vector<WordStats> partial(static_cast<size_t>(jobs));
    runParallel(jobs, [&](int k) {
        partial[size_t(k)] = countRange(p + bounds[size_t(k)],
                                        bounds[size_t(k) + 1] - bounds[size_t(k)]);
    });

    WordStats total;
    for (const auto &s : partial)
        total += s;
    return total;
}

void countMany(const QStringView *texts, qsizetype count, WordStats *out,
               const CountOptions &options)
{
    if (count <= 0)
        return;
    qsizetype totalChars = 0;
    for (qsizetype i = 0; i < count; ++i)
        totalChars += texts[i].size();

    const int threads = threadCount(options);
    if (totalChars < options.parallelThreshold || threads <= 1 || count == 1) {
        for (qsizetype i = 0; i < count; ++i)
            out[i] = countRange(texts[i].utf16(), texts[i].size());
        return;
    }

    // 按字符量均分到各线程 / Balance threads by character count
    std::vector<qsizetype> bounds{0};
    const qsizetype perJob = totalChars / threads + 1;
    qsizetype acc = 0;
    for (qsizetype i = 0; i < count; ++i) {
        acc += texts[i].size();
        if (acc >= perJob && i + 1 < count) {
            bounds.push_back(i + 1);
            acc = 0;
        }
    }
    bounds.push_back(count);

    const int jobs = int(bounds.size()) - 1;
    runParallel(jobs, [&](int k) {
        for (qsizetype i = bounds[size_t(k)]; i < bounds[size_t(k) + 1]; ++i)
            out[i] = countRange(texts[i].utf16(), texts[i].size());
    });
}

void detail::countRawTextBlocks(QStringView raw, std::vector<WordStats> &out,
                                const CountOptions &options)
{
    out.clear();
    const char16_t *p = raw.utf16();
    const qsizetype n = raw.size();
    const int threads = threadCount(options);
    if (n < options.parallelThreshold || threads <= 1) {
        countRangeT<true>(p, n, &out, true);
        return;
    }

    // 在 U+2029 之后切块，每块独立统计、各自输出块结果，最后按顺序拼接
    // Split after U+2029; each chunk emits its own block results, concatenated in order.
    std::vector<qsizetype> bounds{0};
    for (int k = 1; k < threads; ++k) {
        qsizetype b = std::max(n * k / threads, bounds.back());
        while (b < n && p[b] != 0x2029)
            ++b;
        if (b >= n)
            break;
        if (b + 1 > bounds.back())
            bounds.push_back(b + 1);
    }
    bounds.push_back(n);

    const int jobs = int(bounds.size()) - 1;
    std::vector<std::vector<WordStats>> parts(static_cast<size_t>(jobs));
    runParallel(jobs, [&](int k) {
        const qsizetype from = bounds[size_t(k)], to = bounds[size_t(k) + 1];
        parts[size_t(k)].reserve(size_t((to - from) / 64 + 16));
        countRangeT<true>(p + from, to - from, &parts[size_t(k)], k == jobs - 1);
    });

    size_t total = 0;
    for (const auto &v : parts)
        total += v.size();
    out.reserve(total);
    for (const auto &v : parts)
        out.insert(out.end(), v.begin(), v.end());
}

} // namespace wordcount
