// SPDX-License-Identifier: MIT
// Conversions between openui::Value and Qt's QVariant / QJSValue / QJsonValue, and the Qt event
// loop as the runtime's scheduler.
#pragma once

#include <QJSValue>
#include <QJsonValue>
#include <QObject>
#include <QVariant>
#include <memory>

#include "openui/runtime_support.hpp"
#include "openui/value.hpp"

class QJSEngine;

namespace openui::qt {

/// Plain data to QVariant: objects become QVariantMap, arrays QVariantList, null a null QVariant
/// (QML sees `null`), undefined an invalid QVariant (QML sees `undefined`). Elements, plans and
/// bindings become their JSON shape.
QVariant toVariant(const Value& value);
/// To a JavaScript value; keeps object key order (QVariantMap sorts keys).
QJSValue toJSValue(QJSEngine* engine, const Value& value);
QJsonValue toJson(const Value& value);

/// From QML/C++ data: QVariantMap/List, QJSValue (arrays, objects with key order, dates as ISO
/// strings), QJsonValue, QString, numbers, bools, null. Functions become undefined.
Value fromVariant(const QVariant& value);
Value fromJSValue(const QJSValue& value);
Value fromJson(const QJsonValue& value);

/// The Qt event loop as a Scheduler. `post` is thread-safe; tasks and timers run on the thread
/// the scheduler lives on.
class QtScheduler final : public Scheduler {
public:
    explicit QtScheduler(QObject* context);
    ~QtScheduler() override;
    void post(std::function<void()> task) override;
    TimerId startTimer(double intervalMs, std::function<void()> task) override;
    void stopTimer(TimerId id) override;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

}  // namespace openui::qt
