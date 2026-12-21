// SPDX-License-Identifier: GPL-3.0-or-later
// Native desktop engine probe; accepts bounded mono 16 kHz little-endian PCM16.
#include "tinyasr.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QtEndian>
#include <cmath>
#include <cstdio>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
QByteArray readFile(const QString &path, qint64 max)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.isSequential() || file.size() <= 0 || file.size() > max)
        throw std::runtime_error("Input is unreadable, empty, or exceeds fixture size limit");
    const auto bytes = file.read(max + 1);
    if (bytes.size() != file.size() || bytes.size() > max)
        throw std::runtime_error("Input did not read completely");
    return bytes;
}

QByteArray readAudio(const QString &path)
{
    QByteArray raw;
    constexpr qint64 maxAudioBytes = 2 * 16000 * 90;
    if (path == "-") {
#ifdef Q_OS_WIN
        if (_setmode(_fileno(stdin), _O_BINARY) == -1)
            throw std::runtime_error("Cannot set stdin binary mode");
#endif
        char chunk[64 * 1024];
        while (raw.size() <= maxAudioBytes) {
            const auto requested = size_t(qMin<qint64>(sizeof chunk, maxAudioBytes + 1 - raw.size()));
            const auto count = std::fread(chunk, 1, requested, stdin);
            raw.append(chunk, qsizetype(count));
            if (std::ferror(stdin))
                throw std::runtime_error("Cannot read audio stream");
            if (count < requested) break;
        }
        if (raw.isEmpty() || raw.size() > maxAudioBytes)
            throw std::runtime_error("Input is empty or exceeds fixture size limit");
    } else {
        raw = readFile(path, maxAudioBytes);
    }
    return raw;
}

QJsonObject recognize(const QString &packPath, const QString &vadPath, const QString &languages, const QByteArray &raw)
{
    if (tinyasr_version() != 8)
        throw std::runtime_error("Unexpected TinyASR ABI");
    const auto pack = readFile(packPath, 64 * 1024 * 1024);
    const auto vad = readFile(vadPath, 4 * 1024 * 1024);
    if (raw.size() % 2)
        throw std::runtime_error("PCM16 input has an incomplete sample");
    char error[512]{};
    std::unique_ptr<tinyasr_models, decltype(&tinyasr_free)> m(
        tinyasr_load(reinterpret_cast<const uint8_t *>(pack.constData()), pack.size(),
                     reinterpret_cast<const uint8_t *>(vad.constData()), vad.size(), error, sizeof error),
        tinyasr_free);
    if (!m)
        throw std::runtime_error(error);
    const auto language = languages.toUtf8();
    const auto allowed = language.split(',');
    for (const auto &code : allowed) {
        bool available = false;
        for (uint32_t i = 0; i < tinyasr_lang_count(m.get()); ++i)
            available |= code == tinyasr_lang(m.get(), i);
        if (!available)
            throw std::runtime_error("Language is not in the selected model");
    }
    const auto samples = static_cast<size_t>(raw.size() / 2);
    std::vector<float> pcm(samples);
    for (size_t i = 0; i < samples; ++i)
        pcm[i] = qFromLittleEndian<qint16>(raw.constData() + i * 2) / 32768.0f;
    const double duration = samples / 16000.0;

    std::unique_ptr<tinyasr_file, decltype(&tinyasr_file_free)> job(
        tinyasr_file_new(m.get(), pcm.data(), samples, language.constData(), 4), tinyasr_file_free);
    if (!job)
        throw std::runtime_error("Unable to start recognition");
    QJsonArray words;
    double lastStart = -0.05, lastEnd = -0.05;
    while (const char *result = tinyasr_file_next(job.get())) {
        QJsonParseError parse{};
        const auto batch = QJsonDocument::fromJson(QByteArray(result), &parse);
        if (parse.error != QJsonParseError::NoError || !batch.isArray())
            throw std::runtime_error("Recognizer did not return a word array");
        for (const auto &item : batch.array()) {
            const auto word = item.toObject();
            const auto start = word.value("start").toDouble(NAN);
            const auto end = word.value("end").toDouble(NAN);
            if (!std::isfinite(start) || !std::isfinite(end) || !word.value("text").isString()
                || start < lastStart || end < lastEnd || end < start || end > duration + 0.1)
                throw std::runtime_error("Invalid word or timestamps");
            lastStart = start;
            lastEnd = end;
            words.append(word);
        }
    }
    const QByteArray detected(tinyasr_file_lang(job.get()));
    if (!allowed.contains(detected))
        throw std::runtime_error("Unexpected recognizer language");
    return {{"language", QString::fromUtf8(detected)}, {"seconds", duration}, {"words", words}};
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 5 && (args.size() != 6 || args[3] != "en,fa")) {
        std::fputs("Usage: dewtype-recognize PACK.tzf VAD.onnx LANG INPUT.s16le [EN_FALLBACK.tzf]\n", stderr);
        return 2;
    }
    try {
        const auto audio = readAudio(args[4]);
        auto decoded = recognize(args[1], args[2], args[3], audio);
        // The compact bilingual pack sometimes misses English entirely. Route to the
        // dedicated English decoder after its model has been freed, never in parallel.
        if (args.size() == 6 && (decoded["language"] == QJsonValue("en") || decoded["words"].toArray().isEmpty())) {
            const auto fallback = recognize(args[5], args[2], QStringLiteral("en"), audio);
            if (!fallback["words"].toArray().isEmpty()) decoded = fallback;
        }
        const auto result = QJsonDocument(decoded).toJson(QJsonDocument::Compact);
        if (std::fwrite(result.constData(), 1, result.size(), stdout) != size_t(result.size())
            || std::fputc('\n', stdout) == EOF)
            throw std::runtime_error("Cannot write result");
        return 0;
    } catch (const std::exception &error) {
        std::fprintf(stderr, "Dewtype desktop probe: %s\n", error.what());
        return 1;
    }
}
