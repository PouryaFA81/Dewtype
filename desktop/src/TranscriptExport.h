// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FileTranscription.h"
#include <QByteArray>
#include <QDateTime>
#include <QString>

namespace TranscriptExport {
enum class Format { Text, Markdown, Word };
QByteArray render(Format format, const QString &title, const QString &sourceLabel,
                  const QDateTime &created, const QVector<TranscriptParagraphs::Paragraph> &paragraphs,
                  bool timestamps);
}
