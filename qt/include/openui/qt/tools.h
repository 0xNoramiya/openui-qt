// SPDX-License-Identifier: MIT
// Tool providers for Query() and Mutation(): JavaScript functions (sync or Promise), C++ QFuture
// functions, and an MCP server over Streamable HTTP.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QFuture>
#include <QHash>
#include <QJSValue>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QPointer>
#include <QQmlListProperty>
#include <QUrl>
#include <QVariantMap>
#include <functional>
#include <memory>

#include "openui/runtime_support.hpp"

class QNetworkAccessManager;

/// Base of the tool provider QML types; set one as `Renderer.toolProvider`.
class OpenUIToolProvider : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ToolProvider)
    QML_UNCREATABLE("Use FunctionTools, McpTools or a C++ provider")

public:
    explicit OpenUIToolProvider(QObject* parent = nullptr);
    ~OpenUIToolProvider() override;
    /// The core provider; calls complete on this object's thread.
    std::shared_ptr<openui::ToolProvider> provider() const { return provider_; }

signals:
    /// Every call, for logging and tests.
    void toolCalled(const QString& name, const QVariant& args);

protected:
    virtual void call(const QString& name, const QJsonObject& args, openui::ToolCallback done) = 0;

private:
    std::shared_ptr<openui::ToolProvider> provider_;
    friend class OpenUIToolProviderAdapter;
};

/// `FunctionTools { tools: ({ get_weather: (args) => ({ temp: 21 }), ... }) }`. A function may return
/// a value or a Promise; throwing or rejecting reports a tool error.
class OpenUIFunctionTools : public OpenUIToolProvider {
    Q_OBJECT
    QML_NAMED_ELEMENT(FunctionTools)
    Q_PROPERTY(QJSValue tools READ tools WRITE setTools NOTIFY toolsChanged)

public:
    using OpenUIToolProvider::OpenUIToolProvider;
    [[nodiscard]] QJSValue tools() const { return tools_; }
    void setTools(const QJSValue& tools);

signals:
    void toolsChanged();

protected:
    void call(const QString& name, const QJsonObject& args, openui::ToolCallback done) override;

private:
    QJSValue tools_;
};

/// C++ tools returning QFuture<QJsonValue>: run them anywhere (QtConcurrent, network replies, ...).
class OpenUIFutureTools : public OpenUIToolProvider {
    Q_OBJECT
    QML_NAMED_ELEMENT(FutureTools)

public:
    using OpenUIToolProvider::OpenUIToolProvider;
    using Fn = std::function<QFuture<QJsonValue>(const QJsonObject& args)>;
    void add(const QString& name, Fn fn);
    /// A synchronous tool (runs on the GUI thread).
    void addSync(const QString& name, std::function<QJsonValue(const QJsonObject& args)> fn);
    void remove(const QString& name);

protected:
    void call(const QString& name, const QJsonObject& args, openui::ToolCallback done) override;

private:
    QStringList order_;
    QHash<QString, Fn> fns_;
};

/// Several providers as one: a call goes to the first provider that has the tool (JavaScript
/// tools, C++ tools and an MCP server side by side).
class OpenUIToolSet : public OpenUIToolProvider {
    Q_OBJECT
    QML_NAMED_ELEMENT(ToolSet)
    Q_PROPERTY(QQmlListProperty<QObject> providers READ providers)
    Q_CLASSINFO("DefaultProperty", "providers")

public:
    using OpenUIToolProvider::OpenUIToolProvider;
    QQmlListProperty<QObject> providers();
    void addProvider(OpenUIToolProvider* p) { list_.append(p); }

protected:
    void call(const QString& name, const QJsonObject& args, openui::ToolCallback done) override;

private:
    QList<QPointer<QObject>> list_;
    void tryFrom(int index, const QString& name, const QJsonObject& args, std::vector<std::string> seen,
                 std::shared_ptr<openui::ToolCallback> done);
};

/// An MCP server over Streamable HTTP (JSON-RPC 2.0, MCP 2025-06-18): `initialize`, then
/// `tools/call` per query or mutation. Responses may be JSON or an SSE stream.
class OpenUIMcpTools : public OpenUIToolProvider {
    Q_OBJECT
    QML_NAMED_ELEMENT(McpTools)
    Q_PROPERTY(QUrl url READ url WRITE setUrl NOTIFY urlChanged)
    /// Extra request headers, e.g. ({ Authorization: "Bearer ..." }).
    Q_PROPERTY(QVariantMap headers MEMBER headers_ NOTIFY headersChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QStringList toolNames READ toolNames NOTIFY toolNamesChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    explicit OpenUIMcpTools(QObject* parent = nullptr);
    ~OpenUIMcpTools() override;
    [[nodiscard]] QUrl url() const { return url_; }
    void setUrl(const QUrl& url);
    [[nodiscard]] bool connected() const { return connected_; }
    [[nodiscard]] QStringList toolNames() const { return toolNames_; }
    [[nodiscard]] QString errorString() const { return error_; }
    /// Fetch `tools/list` (fills toolNames).
    Q_INVOKABLE void refreshTools();

signals:
    void urlChanged();
    void headersChanged();
    void connectedChanged();
    void toolNamesChanged();
    void errorStringChanged();

protected:
    void call(const QString& name, const QJsonObject& args, openui::ToolCallback done) override;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
    QUrl url_;
    QVariantMap headers_;
    bool connected_ = false;
    QStringList toolNames_;
    QString error_;
    void ensureSession(std::function<void(bool ok)> then);
    void rpc(const QString& method, const QJsonObject& params,
             std::function<void(QJsonObject reply, QString error)> done, bool notification = false);
    void setError(const QString& e);
};
