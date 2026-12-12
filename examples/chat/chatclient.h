// SPDX-License-Identifier: MIT
// A streaming client for OpenAI-compatible Chat Completions (SSE).
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QVariantList>

class ChatClient : public QObject {
    Q_OBJECT
    QML_ELEMENT
    /// OPENUI_BASE_URL, default https://api.thesys.dev/v1 (OpenUI Cloud).
    Q_PROPERTY(QString baseUrl MEMBER baseUrl_ NOTIFY configChanged)
    /// OPENUI_MODEL, default google/gemini-3.6-flash-free.
    Q_PROPERTY(QString model MEMBER model_ NOTIFY configChanged)
    /// True when OPENUI_API_KEY (or THESYS_API_KEY) is set.
    Q_PROPERTY(bool hasKey READ hasKey NOTIFY configChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit ChatClient(QObject* parent = nullptr);
    [[nodiscard]] bool hasKey() const { return !apiKey_.isEmpty(); }
    [[nodiscard]] bool busy() const { return reply_ != nullptr; }
    /// Stream a completion for `messages` ([{ role, content }]).
    Q_INVOKABLE void send(const QVariantList& messages);
    Q_INVOKABLE void cancel();

signals:
    void configChanged();
    void busyChanged();
    /// Text as it arrives.
    void delta(const QString& text);
    void finished(const QString& text);
    void failed(const QString& message);

private:
    void readEvents();
    QNetworkAccessManager nam_;
    QPointer<QNetworkReply> reply_;
    QByteArray buffer_;
    QString text_;
    QString baseUrl_, model_, apiKey_;
};
