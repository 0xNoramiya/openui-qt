// SPDX-License-Identifier: MIT
#include "chatclient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>

ChatClient::ChatClient(QObject* parent) : QObject(parent) {
    baseUrl_ = qEnvironmentVariable("OPENUI_BASE_URL", QStringLiteral("https://api.thesys.dev/v1"));
    model_ = qEnvironmentVariable("OPENUI_MODEL", QStringLiteral("google/gemini-3.6-flash-free"));
    apiKey_ = qEnvironmentVariable("OPENUI_API_KEY", qEnvironmentVariable("THESYS_API_KEY"));
}

void ChatClient::send(const QVariantList& messages) {
    cancel();
    QString base = baseUrl_;
    while (base.endsWith('/')) base.chop(1);
    QNetworkRequest req(QUrl(base + QStringLiteral("/chat/completions")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "text/event-stream");
    if (!apiKey_.isEmpty()) req.setRawHeader("Authorization", "Bearer " + apiKey_.toUtf8());
    QJsonArray msgs;
    for (const QVariant& m : messages) msgs.append(QJsonObject::fromVariantMap(m.toMap()));
    const QJsonObject body{{"model", model_}, {"messages", msgs}, {"stream", true}};
    buffer_.clear();
    text_.clear();
    reply_ = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    emit busyChanged();
    connect(reply_, &QNetworkReply::readyRead, this, &ChatClient::readEvents);
    connect(reply_, &QNetworkReply::finished, this, [this, r = reply_] {
        if (r != reply_) return;  // cancelled
        readEvents();
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (r->error() != QNetworkReply::NoError || status >= 400) {
            const QByteArray rest = buffer_ + r->readAll();
            emit failed(
                QStringLiteral("HTTP %1: %2 %3").arg(status).arg(r->errorString(), QString::fromUtf8(rest.left(400))));
        } else {
            emit finished(text_);
        }
        r->deleteLater();
        reply_ = nullptr;
        emit busyChanged();
    });
}

void ChatClient::readEvents() {
    if (!reply_) return;
    buffer_ += reply_->readAll();
    // Server-sent events: `data: {...}` lines; `data: [DONE]` ends the stream.
    qsizetype nl;
    while ((nl = buffer_.indexOf('\n')) >= 0) {
        QByteArray line = buffer_.left(nl).trimmed();
        buffer_.remove(0, nl + 1);
        if (!line.startsWith("data:")) continue;
        line = line.mid(5).trimmed();
        if (line == "[DONE]") continue;
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QString piece =
            o.value("choices").toArray().at(0).toObject().value("delta").toObject().value("content").toString();
        if (piece.isEmpty()) continue;
        text_ += piece;
        emit delta(piece);
    }
}

void ChatClient::cancel() {
    if (!reply_) return;
    QNetworkReply* r = reply_;
    reply_ = nullptr;
    r->abort();
    r->deleteLater();
    emit busyChanged();
}
