// SPDX-License-Identifier: GPL-3.0-or-later
#include "TranscriptExport.h"
#include <QDataStream>
#include <QIODevice>
#include <QRegularExpression>
#include <QXmlStreamWriter>
#include <zlib.h>

namespace {
bool rtl(const QString &s)
{
    for (uint c : s.toUcs4()) {
        switch (QChar::direction(c)) {
        case QChar::DirR: case QChar::DirAL: return true;
        case QChar::DirL: return false;
        default: break;
        }
    }
    return false;
}

QString mark(const QString &s)
{
    return rtl(s) ? QChar(0x200f) + s : s;
}

QString xmlText(const QString &s)
{
    QString out;
    for (uint c : s.toUcs4()) {
        if (c == 9 || c == 10 || c == 13) out += ' ';
        else if ((c >= 0x20 && c <= 0xd7ff) || (c >= 0xe000 && c <= 0xfffd) || (c >= 0x10000 && c <= 0x10ffff)) {
            const char32_t u = c;
            out += QString::fromUcs4(&u, 1);
        }
    }
    return out;
}

QString markdownInline(QString s)
{
    static const QRegularExpression special(R"(([\\`*_\[\]<>#!|~]))");
    return s.replace(special, QStringLiteral("\\\\1"));
}

QByteArray zipStored(const QList<std::pair<QByteArray, QByteArray>> &parts)
{
    QByteArray file, central;
    QDataStream f(&file, QIODevice::WriteOnly);
    QDataStream c(&central, QIODevice::WriteOnly);
    f.setByteOrder(QDataStream::LittleEndian);
    c.setByteOrder(QDataStream::LittleEndian);
    for (const auto &[name, bytes] : parts) {
        const auto offset = quint32(file.size());
        const auto crc = quint32(crc32(0L, reinterpret_cast<const Bytef *>(bytes.constData()), uInt(bytes.size())));
        const quint16 flags = 0x800; // UTF-8 names
        const quint16 dosDate = ((2026 - 1980) << 9) | (1 << 5) | 1;
        f << quint32(0x04034b50) << quint16(20) << flags << quint16(0) << quint16(0) << dosDate
          << crc << quint32(bytes.size()) << quint32(bytes.size()) << quint16(name.size()) << quint16(0);
        f.writeRawData(name.constData(), name.size());
        f.writeRawData(bytes.constData(), bytes.size());
        c << quint32(0x02014b50) << quint16(20) << quint16(20) << flags << quint16(0) << quint16(0) << dosDate
          << crc << quint32(bytes.size()) << quint32(bytes.size()) << quint16(name.size()) << quint16(0)
          << quint16(0) << quint16(0) << quint16(0) << quint32(0) << offset;
        c.writeRawData(name.constData(), name.size());
    }
    const auto centralOffset = quint32(file.size());
    f.writeRawData(central.constData(), central.size());
    f << quint32(0x06054b50) << quint16(0) << quint16(0) << quint16(parts.size()) << quint16(parts.size())
      << quint32(central.size()) << centralOffset << quint16(0);
    return file;
}

QByteArray docx(const QString &title, const QString &details, const QVector<TranscriptParagraphs::Paragraph> &items,
                bool timestamps)
{
    QByteArray document;
    QXmlStreamWriter w(&document);
    w.writeStartDocument("1.0");
    w.writeStartElement("w:document");
    w.writeNamespace("http://schemas.openxmlformats.org/wordprocessingml/2006/main", "w");
    w.writeStartElement("w:body");
    auto para = [&w](const QString &s, bool bold, bool bidi) {
        w.writeStartElement("w:p");
        if (bidi) {
            w.writeStartElement("w:pPr");
            w.writeEmptyElement("w:bidi");
            w.writeEmptyElement("w:jc");
            w.writeAttribute("w:val", "right");
            w.writeEndElement();
        }
        w.writeStartElement("w:r");
        if (bold || bidi) {
            w.writeStartElement("w:rPr");
            if (bold) w.writeEmptyElement("w:b");
            if (bidi) w.writeEmptyElement("w:rtl");
            w.writeEndElement();
        }
        w.writeStartElement("w:t");
        w.writeAttribute("xml:space", "preserve");
        w.writeCharacters(xmlText(s));
        w.writeEndElement(); w.writeEndElement(); w.writeEndElement();
    };
    para(title, true, rtl(title));
    para(details, false, rtl(details));
    for (const auto &item : items) {
        if (timestamps) para(TranscriptParagraphs::stamp(item.startMs), true, rtl(item.text));
        for (const auto &line : item.text.split('\n')) para(line, false, rtl(line));
    }
    w.writeEndElement();
    w.writeEndElement();
    w.writeEndDocument();
    const QByteArray types = R"(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="xml" ContentType="application/xml"/>
<Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>
</Types>)";
    const QByteArray rels = R"(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/>
</Relationships>)";
    return zipStored({{"[Content_Types].xml", types}, {"_rels/.rels", rels}, {"word/document.xml", document}});
}
}

QByteArray TranscriptExport::render(Format format, const QString &title, const QString &sourceLabel,
                                    const QDateTime &created, const QVector<TranscriptParagraphs::Paragraph> &paragraphs,
                                    bool timestamps)
{
    const QString date = created.toString("yyyy-MM-dd HH:mm");
    if (format == Format::Word)
        return docx(title, date + " · " + sourceLabel, paragraphs, timestamps);

    QString out;
    if (format == Format::Text) {
        out = mark(title) + "\nDate: " + date + "\nSource: " + sourceLabel + "\n\n";
        for (const auto &p : paragraphs) {
            if (timestamps) out += "[" + TranscriptParagraphs::stamp(p.startMs) + "] ";
            out += mark(p.text) + "\n\n";
        }
    } else {
        out = "# " + mark(markdownInline(title)) + "\n\n- **Date:** " + date
            + "\n- **Source:** " + markdownInline(sourceLabel) + "\n\n";
        for (const auto &p : paragraphs) {
            if (timestamps) out += "### " + TranscriptParagraphs::stamp(p.startMs) + "\n\n";
            QStringList escaped;
            for (const auto &line : p.text.split('\n')) {
                QString field = markdownInline(line);
                // A raw list marker or thematic break would change transcript meaning/layout.
                static const QRegularExpression lineSyntax(R"(^(\s*)([-+]|[0-9]+[.)])(\s.*)?$)");
                const auto match = lineSyntax.match(field);
                if (match.hasMatch())
                    field = field.insert(match.capturedStart(2) + match.capturedLength(2) - 1, '\\');
                escaped << mark(field);
            }
            out += escaped.join("  \n") + "\n\n";
        }
    }
    return out.toUtf8();
}
