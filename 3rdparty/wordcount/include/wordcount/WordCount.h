#pragma once
//
// WordCount SDK —— 东亚文字友好的字数统计核心。
// WordCount SDK — word-count core with correct handling of East Asian text.
//
// 统计规则（完整说明见仓库根目录的 WORD_COUNT_RULES.zh-CN.md）：
// Counting rules (full specification: WORD_COUNT_RULES.md at the repository root):
//
//   * 字数（与 Apple Pages 一致）：东亚字符（汉字、假名等）每字计 1；其他文字（含韩文、
//     全角字母数字、emoji）以空白、标点、符号和东亚字符为界分词，每词计 1。例外：
//     ' ’ - 两侧都是单词字符时、. , 两侧都是数字时不分词（don't、e-mail、3.14）。
//     标点和符号（emoji 除外）无论全角半角一律不计字数。
//     Words (matching Apple Pages): every East Asian character (Han, kana, ...) counts
//     as 1; other text (including Korean, full-width letters/digits and emoji) is split
//     at whitespace, punctuation, symbols and East Asian characters, 1 per word, except
//     that ' ’ - between word characters and . , between digits do not split (don't,
//     e-mail, 3.14). Punctuation and symbols (except emoji) never count as words.
//
//   * 字符数 / 字符数（无空格）：可见字符（含标点）按 Unicode 码点计数；
//     前者另加空白。段落标记、换行符不计。
//     Characters / characters (no spaces): visible characters (punctuation included),
//     counted per Unicode code point; the former also includes whitespace. Paragraph
//     marks and line breaks are not counted.
//
//   * 段落数：含可见字符的段落数。
//     Paragraphs: paragraphs that contain at least one visible character.
//
//   * 句子数：含至少 1 个字的句子数。句子结束于 。！？、段落结尾，或后面（跳过右引号/
//     右括号后）紧跟空白、段尾、东亚字符的 . ! ?。
//     Sentences: sentences containing at least one word. A sentence ends at 。！？, at the
//     end of a paragraph, or at . ! ? when followed (after any closing quotes/brackets)
//     by whitespace, the end of the paragraph, or an East Asian character.
//
#include "wordcount_global.h"

#include <QtCore/QMetaType>
#include <QtCore/QStringView>

namespace wordcount {

/// 统计选项：只影响性能，不影响结果。
/// Counting options. They affect performance only, never the result.
struct CountOptions {
    /// 最大并行线程数，0 = 硬件线程数，1 = 不并行
    /// Maximum number of threads; 0 = hardware concurrency, 1 = single-threaded.
    int maxThreads = 0;
    /// 文本长度（UTF-16 码元）超过该值才启用多线程
    /// Texts longer than this (in UTF-16 code units) are counted in parallel.
    qsizetype parallelThreshold = 256 * 1024;

    friend bool operator==(const CountOptions &a, const CountOptions &b)
    {
        return a.maxThreads == b.maxThreads && a.parallelThreshold == b.parallelThreshold;
    }
    friend bool operator!=(const CountOptions &a, const CountOptions &b) { return !(a == b); }
};

/// 统计结果。可相加减（例如多个文档求和、计算会话增量）。
/// Counting result. Supports + and - (e.g. summing documents, computing session deltas).
struct WordStats {
    qint64 words = 0;              ///< 字数 / Words
    qint64 characters = 0;         ///< 字符数（含空格）/ Characters (with spaces)
    qint64 charactersNoSpaces = 0; ///< 字符数（无空格）/ Characters (no spaces)
    qint64 paragraphs = 0;         ///< 段落数 / Paragraphs
    qint64 sentences = 0;          ///< 句子数 / Sentences

    /// 平均段落字数；没有段落时为 0
    /// Average words per paragraph; 0 when there are no paragraphs.
    double averageWordsPerParagraph() const
    {
        return paragraphs ? double(words) / double(paragraphs) : 0.0;
    }
    /// 平均句子字数；没有句子时为 0
    /// Average words per sentence; 0 when there are no sentences.
    double averageWordsPerSentence() const
    {
        return sentences ? double(words) / double(sentences) : 0.0;
    }

    WordStats &operator+=(const WordStats &o)
    {
        words += o.words;
        characters += o.characters;
        charactersNoSpaces += o.charactersNoSpaces;
        paragraphs += o.paragraphs;
        sentences += o.sentences;
        return *this;
    }
    WordStats &operator-=(const WordStats &o)
    {
        words -= o.words;
        characters -= o.characters;
        charactersNoSpaces -= o.charactersNoSpaces;
        paragraphs -= o.paragraphs;
        sentences -= o.sentences;
        return *this;
    }
    friend WordStats operator+(WordStats a, const WordStats &b) { return a += b; }
    friend WordStats operator-(WordStats a, const WordStats &b) { return a -= b; }
    friend bool operator==(const WordStats &a, const WordStats &b)
    {
        return a.words == b.words && a.characters == b.characters
            && a.charactersNoSpaces == b.charactersNoSpaces && a.paragraphs == b.paragraphs
            && a.sentences == b.sentences;
    }
    friend bool operator!=(const WordStats &a, const WordStats &b) { return !(a == b); }
};

/// 统计任意文本。段落分隔符：\n、\r、\r\n、U+2029、\f、U+0085；U+2028 / \v 视为段内换行。
/// 大文本自动多线程（按段落边界切分，结果与单线程完全一致）。线程安全。
/// Counts arbitrary text. Paragraph separators: \n, \r, \r\n, U+2029, \f, U+0085;
/// U+2028 and \v are line breaks within a paragraph. Large texts are counted in parallel
/// (split at paragraph boundaries; identical to the single-threaded result). Thread-safe.
WORDCOUNT_EXPORT WordStats countText(QStringView text, const CountOptions &options = {});

/// 单线程统计，适合短文本（如一个段落）。线程安全。
/// Single-threaded counting, for short texts such as one paragraph. Thread-safe.
WORDCOUNT_EXPORT WordStats countTextSequential(QStringView text);

/// 批量统计多段文本：out[i] = countTextSequential(texts[i])，总量大时多线程并行。
/// 适合统计整个项目（多个文档）。out 须至少有 count 个元素。
/// Counts many texts at once: out[i] = countTextSequential(texts[i]), in parallel when the
/// total is large. Intended for whole projects (many documents). out must hold count items.
WORDCOUNT_EXPORT void countMany(const QStringView *texts, qsizetype count, WordStats *out,
                                const CountOptions &options = {});

} // namespace wordcount

Q_DECLARE_METATYPE(wordcount::WordStats)
