// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <vector>
#include "ModelCatalog.h"
class QNetworkReply;

class PackInstaller final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed)
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(qreal progress READ progress NOTIFY changed)
public:
    explicit PackInstaller(QString directory, QObject *parent = nullptr);
    bool running() const { return running_; }
    QString language() const { return language_; }
    void setLanguage(const QString &language);
    bool installed() const;
    QString problem() const { return problem_; }
    qreal progress() const;
    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();
signals:
    void changed();
private:
    void next();
    void drain();
    void finish();
    void stop(QString problem = {});
    bool present(const PackRecord &pack) const;
    QString directory_, language_{"en"}, problem_;
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> reply_;
    QTimer deadline_;
    QByteArray zipped_;
    std::vector<PackRecord> pending_;
    bool running_{};
    qint64 total_{}, completed_{};
};
