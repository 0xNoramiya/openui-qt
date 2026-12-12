// SPDX-License-Identifier: MIT
#include "openui/qt/tools.h"

#include <QJSEngine>
#include <QJSValueIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQmlEngine>
#include <deque>

#include "openui/qt/bridge.h"

using namespace openui;
using openui::qt::fromJson;
using openui::qt::fromJSValue;
using openui::qt::toJson;

// ─── Base: the core adapter ───

class OpenUIToolProviderAdapter final : public ToolProvider {
public:
    explicit OpenUIToolProviderAdapter(OpenUIToolProvider* owner) : owner_(owner) {}
    void callTool(const std::string& name, const Object& args, ToolCallback done) override {
        OpenUIToolProvider* o = owner_.data();
        if (!o) {
            done(ToolResult::error("[openui] tool provider was destroyed"));
            return;
        }
        const QJsonObject a = toJson(makeObject(args)).toObject();
        emit o->toolCalled(QString::fromStdString(name), a.toVariantMap());
        try {
            o->call(QString::fromStdString(name), a, std::move(done));
        } catch (const std::exception& e) {
            done(ToolResult::error(e.what()));
        }
    }

private:
    QPointer<OpenUIToolProvider> owner_;
};

OpenUIToolProvider::OpenUIToolProvider(QObject* parent)
    : QObject(parent), provider_(std::make_shared<OpenUIToolProviderAdapter>(this)) {}

OpenUIToolProvider::~OpenUIToolProvider() = default;

// ─── FunctionTools ───

namespace {

/// Receives a Promise's settlement: `then(sink.resolve, sink.reject)`.
class PromiseSink : public QObject {
    Q_OBJECT

public:
    explicit PromiseSink(ToolCallback done) : done_(std::move(done)) {}
    Q_INVOKABLE void resolve(const QJSValue& v) { finish(ToolResult::ok(fromJSValue(v))); }
    Q_INVOKABLE void reject(const QJSValue& e) {
        QString msg = e.isError() || e.hasProperty(QStringLiteral("message"))
                          ? e.property(QStringLiteral("message")).toString()
                          : e.toString();
        finish(ToolResult::error(msg.toStdString()));
    }

private:
    void finish(ToolResult r) {
        if (done_) {
            auto done = std::move(done_);
            done_ = nullptr;
            done(std::move(r));
        }
        deleteLater();
    }
    ToolCallback done_;
};

}  // namespace

void OpenUIFunctionTools::setTools(const QJSValue& tools) {
    tools_ = tools;
    emit toolsChanged();
}

void OpenUIFunctionTools::call(const QString& name, const QJsonObject& args, ToolCallback done) {
    QJSEngine* engine = qjsEngine(this);
    QJSValue fn = tools_.isObject() ? tools_.property(name) : QJSValue();
    if (!engine || !fn.isCallable()) {
        std::vector<std::string> names;
        if (tools_.isObject()) {
            QJSValueIterator it(tools_);
            while (it.hasNext()) {
                it.next();
                if (it.value().isCallable()) names.push_back(it.name().toStdString());
            }
        }
        done(ToolResult::notFound(name.toStdString(), std::move(names)));
        return;
    }
    QJSValue result = fn.call({engine->toScriptValue(args.toVariantMap())});
    if (result.isError()) {
        done(ToolResult::error(result.property(QStringLiteral("message")).toString().toStdString()));
        return;
    }
    QJSValue then = result.isObject() ? result.property(QStringLiteral("then")) : QJSValue();
    if (then.isCallable()) {
        auto* sink = new PromiseSink(std::move(done));
        QQmlEngine::setObjectOwnership(sink, QQmlEngine::CppOwnership);
        QJSValue s = engine->newQObject(sink);
        then.callWithInstance(result, {s.property(QStringLiteral("resolve")), s.property(QStringLiteral("reject"))});
        return;
    }
    done(ToolResult::ok(fromJSValue(result)));
}

// ─── FutureTools ───

void OpenUIFutureTools::add(const QString& name, Fn fn) {
    if (!fns_.contains(name)) order_ << name;
    fns_.insert(name, std::move(fn));
}

void OpenUIFutureTools::addSync(const QString& name, std::function<QJsonValue(const QJsonObject&)> fn) {
    add(name, [fn = std::move(fn)](const QJsonObject& args) {
        QFutureInterface<QJsonValue> fi;
        fi.reportStarted();
        try {
            fi.reportResult(fn(args));
        } catch (...) {
            fi.reportException(std::current_exception());
        }
        fi.reportFinished();
        return fi.future();
    });
}

void OpenUIFutureTools::remove(const QString& name) {
    fns_.remove(name);
    order_.removeAll(name);
}

void OpenUIFutureTools::call(const QString& name, const QJsonObject& args, ToolCallback done) {
    auto it = fns_.find(name);
    if (it == fns_.end()) {
        std::vector<std::string> names;
        for (const auto& n : order_) names.push_back(n.toStdString());
        done(ToolResult::notFound(name.toStdString(), std::move(names)));
        return;
    }
    QFuture<QJsonValue> f = it.value()(args);
    auto shared = std::make_shared<ToolCallback>(std::move(done));
    f.then(this, [shared](const QJsonValue& v) { (*shared)(ToolResult::ok(fromJson(v))); })
        .onFailed(this, [shared](const std::exception& e) { (*shared)(ToolResult::error(e.what())); })
        .onFailed(this, [shared] { (*shared)(ToolResult::error("tool failed")); });
}

// ─── ToolSet ───

QQmlListProperty<QObject> OpenUIToolSet::providers() {
    return QQmlListProperty<QObject>(
        this, nullptr,
        [](QQmlListProperty<QObject>* l, QObject* o) { static_cast<OpenUIToolSet*>(l->object)->list_.append(o); },
        [](QQmlListProperty<QObject>* l) { return static_cast<OpenUIToolSet*>(l->object)->list_.size(); },
        [](QQmlListProperty<QObject>* l, qsizetype i) -> QObject* {
            return static_cast<OpenUIToolSet*>(l->object)->list_.value(i);
        },
        [](QQmlListProperty<QObject>* l) { static_cast<OpenUIToolSet*>(l->object)->list_.clear(); });
}

void OpenUIToolSet::call(const QString& name, const QJsonObject& args, ToolCallback done) {
    tryFrom(0, name, args, {}, std::make_shared<ToolCallback>(std::move(done)));
}

void OpenUIToolSet::tryFrom(int index, const QString& name, const QJsonObject& args, std::vector<std::string> seen,
                            std::shared_ptr<ToolCallback> done) {
    for (int i = index; i < list_.size(); ++i) {
        auto* p = qobject_cast<OpenUIToolProvider*>(list_[i].data());
        if (!p) continue;
        QPointer<OpenUIToolSet> self = this;
        p->provider()->callTool(name.toStdString(), fromJson(args).asObject(),
                                [self, i, name, args, seen, done](ToolResult r) mutable {
                                    if (r.kind != ToolResult::Kind::NotFound || !self) return (*done)(std::move(r));
                                    seen.insert(seen.end(), r.available.begin(), r.available.end());
                                    self->tryFrom(i + 1, name, args, std::move(seen), done);
                                });
        return;
    }
    (*done)(ToolResult::notFound(name.toStdString(), std::move(seen)));
}

// ─── McpTools ───

struct OpenUIMcpTools::Impl {
    QNetworkAccessManager* nam = nullptr;
    QString sessionId;
    QString protocolVersion = QStringLiteral("2025-06-18");
    enum class State { Idle, Initializing, Ready, Failed } state = State::Idle;
    std::deque<std::function<void(bool)>> waiting;
    int nextId = 1;
};

OpenUIMcpTools::OpenUIMcpTools(QObject* parent) : OpenUIToolProvider(parent), d_(std::make_unique<Impl>()) {
    d_->nam = new QNetworkAccessManager(this);
}

OpenUIMcpTools::~OpenUIMcpTools() = default;

void OpenUIMcpTools::setUrl(const QUrl& url) {
    if (url == url_) return;
    url_ = url;
    d_->state = Impl::State::Idle;
    d_->sessionId.clear();
    if (connected_) {
        connected_ = false;
        emit connectedChanged();
    }
    emit urlChanged();
}

void OpenUIMcpTools::setError(const QString& e) {
    if (e == error_) return;
    error_ = e;
    emit errorStringChanged();
}

namespace {

/// The JSON-RPC message with `id` in an SSE body (`data:` lines, events split by blank lines).
QJsonObject messageFromSse(const QByteArray& body, int id) {
    QByteArray data;
    auto flush = [&]() -> QJsonObject {
        if (data.isEmpty()) return {};
        const QJsonDocument doc = QJsonDocument::fromJson(data);
        data.clear();
        if (doc.isObject() && doc.object().value(QStringLiteral("id")).toInt(-1) == id) return doc.object();
        return {};
    };
    for (QByteArray line : body.split('\n')) {
        if (line.endsWith('\r')) line.chop(1);
        if (line.isEmpty()) {
            QJsonObject m = flush();
            if (!m.isEmpty()) return m;
            continue;
        }
        if (line.startsWith("data:")) {
            QByteArray v = line.mid(5);
            if (v.startsWith(' ')) v.remove(0, 1);
            if (!data.isEmpty()) data.append('\n');
            data.append(v);
        }
    }
    return flush();
}

}  // namespace

void OpenUIMcpTools::rpc(const QString& method, const QJsonObject& params,
                         std::function<void(QJsonObject, QString)> done, bool notification) {
    QNetworkRequest req(url_);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json, text/event-stream");
    if (!d_->sessionId.isEmpty()) req.setRawHeader("Mcp-Session-Id", d_->sessionId.toUtf8());
    if (d_->state == Impl::State::Ready) req.setRawHeader("MCP-Protocol-Version", d_->protocolVersion.toUtf8());
    for (auto it = headers_.begin(); it != headers_.end(); ++it)
        req.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());
    QJsonObject msg{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("method"), method}};
    if (!params.isEmpty()) msg.insert(QStringLiteral("params"), params);
    const int id = d_->nextId++;
    if (!notification) msg.insert(QStringLiteral("id"), id);
    QNetworkReply* reply = d_->nam->post(req, QJsonDocument(msg).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, done = std::move(done), notification] {
        reply->deleteLater();
        const QByteArray session = reply->rawHeader("Mcp-Session-Id");
        if (!session.isEmpty()) d_->sessionId = QString::fromUtf8(session);
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            const QString detail =
                body.isEmpty() ? reply->errorString()
                               : reply->errorString() + QStringLiteral(": ") + QString::fromUtf8(body.left(300));
            if (done) done({}, detail);
            return;
        }
        if (notification) {
            if (done) done({}, {});
            return;
        }
        const QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString();
        QJsonObject m = type.contains(QStringLiteral("text/event-stream")) ? messageFromSse(body, id)
                                                                           : QJsonDocument::fromJson(body).object();
        if (m.isEmpty()) {
            if (done) done({}, QStringLiteral("MCP: no response for request %1").arg(id));
            return;
        }
        if (m.contains(QStringLiteral("error"))) {
            const QJsonObject e = m.value(QStringLiteral("error")).toObject();
            if (done) done({}, e.value(QStringLiteral("message")).toString(QStringLiteral("MCP error")));
            return;
        }
        if (done) done(m.value(QStringLiteral("result")).toObject(), {});
    });
}

void OpenUIMcpTools::ensureSession(std::function<void(bool)> then) {
    if (d_->state == Impl::State::Ready) return then(true);
    d_->waiting.push_back(std::move(then));
    if (d_->state == Impl::State::Initializing) return;
    d_->state = Impl::State::Initializing;
    const QJsonObject params{
        {QStringLiteral("protocolVersion"), d_->protocolVersion},
        {QStringLiteral("capabilities"), QJsonObject{}},
        {QStringLiteral("clientInfo"), QJsonObject{{QStringLiteral("name"), QStringLiteral("openui-qt")},
                                                   {QStringLiteral("version"), QStringLiteral("0.1.0")}}}};
    rpc(QStringLiteral("initialize"), params, [this](const QJsonObject& result, const QString& error) {
        auto finish = [this](bool ok) {
            d_->state = ok ? Impl::State::Ready : Impl::State::Failed;
            if (ok != connected_) {
                connected_ = ok;
                emit connectedChanged();
            }
            auto waiting = std::move(d_->waiting);
            d_->waiting.clear();
            for (auto& w : waiting) w(ok);
            if (!ok) d_->state = Impl::State::Idle;  // retry on the next call
        };
        if (!error.isEmpty()) {
            setError(error);
            return finish(false);
        }
        const QString v = result.value(QStringLiteral("protocolVersion")).toString();
        if (!v.isEmpty()) d_->protocolVersion = v;
        setError({});
        d_->state = Impl::State::Ready;
        rpc(
            QStringLiteral("notifications/initialized"), {},
            [finish](const QJsonObject&, const QString&) { finish(true); }, true);
    });
}

void OpenUIMcpTools::refreshTools() {
    ensureSession([this](bool ok) {
        if (!ok) return;
        rpc(QStringLiteral("tools/list"), {}, [this](const QJsonObject& result, const QString& error) {
            if (!error.isEmpty()) return setError(error);
            QStringList names;
            for (const auto& t : result.value(QStringLiteral("tools")).toArray())
                names << t.toObject().value(QStringLiteral("name")).toString();
            toolNames_ = names;
            emit toolNamesChanged();
        });
    });
}

void OpenUIMcpTools::call(const QString& name, const QJsonObject& args, ToolCallback done) {
    auto shared = std::make_shared<ToolCallback>(std::move(done));
    ensureSession([this, name, args, shared](bool ok) {
        if (!ok) return (*shared)(ToolResult::error(("MCP session failed: " + error_).toStdString()));
        const QJsonObject params{{QStringLiteral("name"), name}, {QStringLiteral("arguments"), args}};
        rpc(QStringLiteral("tools/call"), params, [shared](const QJsonObject& result, const QString& error) {
            if (!error.isEmpty()) return (*shared)(ToolResult::error(error.toStdString()));
            (*shared)(extractMcpToolResult(fromJson(result)));
        });
    });
}

#include "tools.moc"
