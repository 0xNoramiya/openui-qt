// SPDX-License-Identifier: MIT
// A streaming client for OpenAI-compatible Chat Completions (SSE).
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QElapsedTimer>
#include <QJsonArray>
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
    /// When set, each recorded reply is saved here as a .jsonl stream that openui-replay and
    /// demo/side-by-side play with the same timing (--record DIR).
    Q_PROPERTY(QString recordDir MEMBER recordDir_ NOTIFY configChanged)

public:
    explicit ChatClient(QObject* parent = nullptr);
    [[nodiscard]] bool hasKey() const { return !apiKey_.isEmpty(); }
    [[nodiscard]] bool busy() const { return reply_ != nullptr; }
    /// Stream a completion for `messages` ([{ role, content }]). With `record` and a recordDir,
    /// the reply is saved when it completes: a metadata line, then {"t": ms since the request,
    /// "text": chunk} for every chunk as it arrived.
    Q_INVOKABLE void send(const QVariantList& messages, bool record = false);
    Q_INVOKABLE void cancel();

signals:
    void configChanged();
    void busyChanged();
    /// Text as it arrives.
    void delta(const QString& text);
    void finished(const QString& text);
    void failed(const QString& message);
    /// A reply was saved to `path`.
    void recorded(const QString& path);

private:
    void readEvents();
    void saveRecording();
    QNetworkAccessManager nam_;
    QPointer<QNetworkReply> reply_;
    QByteArray buffer_;
    QString text_;
    QString baseUrl_, model_, apiKey_, recordDir_;
    bool recording_ = false;
    QString prompt_;
    QElapsedTimer clock_;
    QJsonArray chunks_;
};
