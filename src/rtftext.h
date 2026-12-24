// The text of an RTF document as Scrivener writes it, for counting.
#pragma once

#include <QByteArray>
#include <QString>

// Without pictures, notes, field codes and Scrivener's own markup; paragraphs
// end with '\n'. Empty when it is no RTF.
QString rtfToText(const QByteArray &rtf);
