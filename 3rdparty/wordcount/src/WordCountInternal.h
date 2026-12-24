#pragma once
// SDK 内部接口，不导出。
// Internal SDK interface; not exported.

#include "wordcount/WordCount.h"

#include <vector>

namespace wordcount::detail {

/// 统计 QTextDocument::toRawText() 格式的文本：按 U+2029 分块，每块输出一个结果。
/// 分块与统计在同一趟扫描中完成，并按块边界多线程并行。
/// Counts text in QTextDocument::toRawText() form: split at U+2029, one result per block.
/// Splitting and counting happen in one pass, parallelised at block boundaries.
void countRawTextBlocks(QStringView raw, std::vector<WordStats> &out,
                        const CountOptions &options);

} // namespace wordcount::detail
