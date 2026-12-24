#pragma once

#include <QtCore/qglobal.h>

// 导出宏：构建 DLL 时定义 WORDCOUNT_BUILDING，静态链接时定义 WORDCOUNT_STATIC。
// Export macro: define WORDCOUNT_BUILDING when building the DLL, WORDCOUNT_STATIC when
// linking statically.
#if defined(WORDCOUNT_STATIC)
#  define WORDCOUNT_EXPORT
#elif defined(WORDCOUNT_BUILDING)
#  define WORDCOUNT_EXPORT Q_DECL_EXPORT
#else
#  define WORDCOUNT_EXPORT Q_DECL_IMPORT
#endif
