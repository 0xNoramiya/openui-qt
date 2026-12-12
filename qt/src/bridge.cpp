// SPDX-License-Identifier: MIT
#include "openui/qt/bridge.h"

#include <QDateTime>
#include <QJSEngine>
#include <QJSValueIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <cmath>
#include <map>
#include <sstream>

#include "openui/json.hpp"

namespace openui::qt {

namespace {

QString qs(const std::string& s) {
    return QString::fromStdString(s);
}

/// Heap kinds other than arrays and objects (elements, plans, bindings, AST) as their JSON shape;
/// null past json::kMaxSharedText (a materialized expression shares subtrees, so its JSON can be
/// exponentially longer than itself: D16).
Value jsonShape(const Value& v) {
    std::ostringstream text;
    json::StringifyOptions bounded;
    bounded.maxBytes = json::kMaxSharedText;
    if (!json::write(text, v, bounded)) return nullptr;
    auto parsed = json::parse(text.view());
    return parsed ? *parsed : Value(nullptr);
}

}  // namespace

QVariant toVariant(const Value& v) {
    if (v.isUndefined()) return {};
    if (v.isNull()) return QVariant::fromValue(nullptr);
    if (v.isBool()) return v.asBool();
    if (v.isNumber()) return v.asNumber();
    if (v.isString()) return qs(v.asString());
    if (v.isArray()) {
        QVariantList out;
        out.reserve(static_cast<qsizetype>(v.asArray().size()));
        for (const auto& x : v.asArray()) out.push_back(toVariant(x));
        return out;
    }
    if (v.isObject()) {
        QVariantMap out;
        for (const auto& [k, x] : v.asObject().entries())
            if (!x.isUndefined()) out.insert(qs(k), toVariant(x));
        return out;
    }
    return toVariant(jsonShape(v));
}

QJSValue toJSValue(QJSEngine* engine, const Value& v) {
    if (v.isUndefined()) return QJSValue(QJSValue::UndefinedValue);
    if (v.isNull()) return QJSValue(QJSValue::NullValue);
    if (v.isBool()) return QJSValue(v.asBool());
    if (v.isNumber()) return QJSValue(v.asNumber());
    if (v.isString()) return QJSValue(qs(v.asString()));
    if (!engine) return QJSValue(QJSValue::UndefinedValue);
    if (v.isArray()) {
        const auto& a = v.asArray();
        QJSValue out = engine->newArray(static_cast<uint>(a.size()));
        for (std::size_t i = 0; i < a.size(); ++i) out.setProperty(static_cast<quint32>(i), toJSValue(engine, a[i]));
        return out;
    }
    if (v.isObject()) {
        QJSValue out = engine->newObject();
        for (const auto& [k, x] : v.asObject().entries())
            if (!x.isUndefined()) out.setProperty(qs(k), toJSValue(engine, x));
        return out;
    }
    return toJSValue(engine, jsonShape(v));
}

QJsonValue toJson(const Value& v) {
    if (v.isUndefined()) return QJsonValue(QJsonValue::Undefined);
    if (v.isNull()) return QJsonValue(QJsonValue::Null);
    if (v.isBool()) return v.asBool();
    if (v.isNumber()) {
        const double n = v.asNumber();
        return std::isfinite(n) ? QJsonValue(n) : QJsonValue(QJsonValue::Null);
    }
    if (v.isString()) return qs(v.asString());
    if (v.isArray()) {
        QJsonArray out;
        for (const auto& x : v.asArray()) out.push_back(x.isUndefined() ? QJsonValue(QJsonValue::Null) : toJson(x));
        return out;
    }
    if (v.isObject()) {
        QJsonObject out;
        for (const auto& [k, x] : v.asObject().entries())
            if (!x.isUndefined()) out.insert(qs(k), toJson(x));
        return out;
    }
    return toJson(jsonShape(v));
}

Value fromJson(const QJsonValue& j) {
    switch (j.type()) {
        case QJsonValue::Null:
            return nullptr;
        case QJsonValue::Bool:
            return j.toBool();
        case QJsonValue::Double:
            return j.toDouble();
        case QJsonValue::String:
            return j.toString().toStdString();
        case QJsonValue::Array: {
            Array out;
            for (const auto& x : j.toArray()) out.push_back(fromJson(x));
            return makeArray(std::move(out));
        }
        case QJsonValue::Object: {
            Object out;
            const QJsonObject o = j.toObject();
            for (auto it = o.begin(); it != o.end(); ++it) out.set(it.key().toStdString(), fromJson(it.value()));
            return makeObject(std::move(out));
        }
        case QJsonValue::Undefined:
            break;
    }
    return Value();
}

Value fromJSValue(const QJSValue& j) {
    if (j.isUndefined() || j.isCallable()) return Value();
    if (j.isNull()) return nullptr;
    if (j.isBool()) return j.toBool();
    if (j.isNumber()) return j.toNumber();
    if (j.isString()) return j.toString().toStdString();
    if (j.isDate()) return j.toDateTime().toString(Qt::ISODateWithMs).toStdString();
    if (j.isArray()) {
        Array out;
        const quint32 n = j.property(QStringLiteral("length")).toUInt();
        out.reserve(n);
        for (quint32 i = 0; i < n; ++i) out.push_back(fromJSValue(j.property(i)));
        return makeArray(std::move(out));
    }
    if (j.isQObject()) return fromVariant(j.toVariant());
    if (j.isObject()) {
        Object out;
        QJSValueIterator it(j);
        while (it.hasNext()) {
            it.next();
            const QJSValue x = it.value();
            if (x.isCallable()) continue;
            out.set(it.name().toStdString(), fromJSValue(x));
        }
        return makeObject(std::move(out));
    }
    return Value();
}

Value fromVariant(const QVariant& v) {
    if (!v.isValid()) return Value();
    switch (v.typeId()) {
        case QMetaType::Nullptr:
            return nullptr;
        case QMetaType::Bool:
            return v.toBool();
        case QMetaType::Int:
        case QMetaType::UInt:
        case QMetaType::LongLong:
        case QMetaType::ULongLong:
        case QMetaType::Double:
        case QMetaType::Float:
        case QMetaType::Short:
        case QMetaType::UShort:
            return v.toDouble();
        case QMetaType::QString:
            return v.toString().toStdString();
        case QMetaType::QByteArray:
            return v.toByteArray().toStdString();
        case QMetaType::QUrl:
            return v.toUrl().toString().toStdString();
        case QMetaType::QDateTime:
            return v.toDateTime().toString(Qt::ISODateWithMs).toStdString();
        case QMetaType::QDate:
            return v.toDate().toString(Qt::ISODate).toStdString();
        case QMetaType::QVariantList:
        case QMetaType::QStringList: {
            Array out;
            for (const auto& x : v.toList()) out.push_back(fromVariant(x));
            return makeArray(std::move(out));
        }
        case QMetaType::QVariantMap: {
            Object out;
            const QVariantMap m = v.toMap();
            for (auto it = m.begin(); it != m.end(); ++it) out.set(it.key().toStdString(), fromVariant(it.value()));
            return makeObject(std::move(out));
        }
        case QMetaType::QVariantHash: {
            Object out;
            const QVariantHash m = v.toHash();
            for (auto it = m.begin(); it != m.end(); ++it) out.set(it.key().toStdString(), fromVariant(it.value()));
            return makeObject(std::move(out));
        }
        case QMetaType::QJsonValue:
            return fromJson(v.toJsonValue());
        case QMetaType::QJsonObject:
            return fromJson(v.toJsonObject());
        case QMetaType::QJsonArray:
            return fromJson(v.toJsonArray());
        case QMetaType::QJsonDocument: {
            const QJsonDocument d = v.toJsonDocument();
            return d.isArray() ? fromJson(d.array()) : fromJson(d.object());
        }
        default:
            break;
    }
    if (v.metaType() == QMetaType::fromType<QJSValue>()) return fromJSValue(v.value<QJSValue>());
    if (v.canConvert<QVariantList>() && v.metaType().id() != QMetaType::QString) {
        // Sequences registered with QML (QList<int>, QList<qreal>, ...)
        if (QMetaType::canConvert(v.metaType(), QMetaType::fromType<QVariantList>())) {
            Array out;
            for (const auto& x : v.value<QVariantList>()) out.push_back(fromVariant(x));
            return makeArray(std::move(out));
        }
    }
    if (v.canConvert<QString>()) return v.toString().toStdString();
    return Value();
}

// ─── Scheduler ───

struct QtScheduler::Impl {
    QPointer<QObject> context;
    std::map<TimerId, QTimer*> timers;
    TimerId next = 1;
};

QtScheduler::QtScheduler(QObject* context) : d_(std::make_unique<Impl>()) {
    d_->context = context;
}

QtScheduler::~QtScheduler() {
    for (auto& [id, t] : d_->timers) {
        t->stop();
        t->deleteLater();
    }
}

namespace {
// Tasks run from Qt's event loop, which an exception must not cross (Qt aborts). Callers report
// their own errors; anything that still escapes is logged here instead of ending the app.
void runGuarded(const std::function<void()>& task) {
    try {
        task();
    } catch (const std::exception& e) {
        qWarning("openui: a scheduled task failed: %s", e.what());
    } catch (...) {
        qWarning("openui: a scheduled task failed");
    }
}
}  // namespace

void QtScheduler::post(std::function<void()> task) {
    QObject* ctx = d_->context.data();
    if (!ctx) return;
    QMetaObject::invokeMethod(ctx, [task = std::move(task)] { runGuarded(task); }, Qt::QueuedConnection);
}

Scheduler::TimerId QtScheduler::startTimer(double intervalMs, std::function<void()> task) {
    const TimerId id = d_->next++;
    auto* t = new QTimer(d_->context.data());
    t->setInterval(static_cast<int>(std::max(1.0, std::min(intervalMs, 2147483647.0))));
    QObject::connect(t, &QTimer::timeout, t, [task = std::move(task)] { runGuarded(task); });
    t->start();
    d_->timers[id] = t;
    return id;
}

void QtScheduler::stopTimer(TimerId id) {
    auto it = d_->timers.find(id);
    if (it == d_->timers.end()) return;
    it->second->stop();
    it->second->deleteLater();
    d_->timers.erase(it);
}

}  // namespace openui::qt
