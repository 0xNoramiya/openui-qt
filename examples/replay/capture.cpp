// SPDX-License-Identifier: MIT
#include "capture.h"

#include <QAnimationDriver>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <algorithm>
#include <cmath>

namespace {

/// The animation clock: QML animations, Behaviors and Timers advance only when the capture loop
/// moves it. It never stops, so no wall-clock time leaks in between animations.
class VirtualClock : public QAnimationDriver {
public:
    void setTime(qint64 ms) { ms_ = ms; }
    qint64 elapsed() const override { return ms_; }
    void begin() { start(); }
    void stop() override {}  // stay running: a stopped driver hands timing back to the wall clock

private:
    qint64 ms_ = 0;
};

void collect(QQuickItem* item, QList<QQuickItem*>& out) {
    out << item;
    for (QQuickItem* child : item->childItems()) collect(child, out);
}

/// The `name` prop of a component's item: props is the node's property map (a QObject).
QString propsName(const QQuickItem* item) {
    const QObject* props = item->property("props").value<QObject*>();
    return props ? props->property("name").toString() : QString();
}

/// The text control of the Input or TextArea whose field name is `name`, if it exists yet.
QQuickItem* findField(QQuickItem* root, const QString& name) {
    QList<QQuickItem*> items;
    collect(root, items);
    for (QQuickItem* item : items) {
        // TextFieldControl.qml: the field behind Input and TextArea.
        if (!item->property("multiline").isValid() || propsName(item) != name) continue;
        QList<QQuickItem*> inner;
        collect(item, inner);
        for (QQuickItem* control : inner)
            if (control->property("cursorPosition").isValid()) return control;
    }
    return nullptr;
}

/// Lets queued work run: the render the stream scheduled, polish, deferred deletes.
void settle(QObject* renderer) {
    for (int i = 0; i < 4; ++i) {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents(QEventLoop::AllEvents);
        if (renderer) QMetaObject::invokeMethod(renderer, "flush");
    }
}

/// A left click at the centre of `item`, delivered to the window as a mouse would deliver it.
QPointF click(QQuickWindow* window, QQuickItem* item) {
    const QPointF pos = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    const QPointF global = window->mapToGlobal(pos);
    QMouseEvent press(QEvent::MouseButtonPress, pos, pos, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &release);
    return pos;
}

/// One key press and release, delivered to the window's focus item.
void typeKey(QQuickWindow* window, QChar c) {
    const char16_t u = c.unicode();
    const int key = u >= 'a' && u <= 'z'   ? Qt::Key_A + (u - 'a')
                    : u >= 'A' && u <= 'Z' ? Qt::Key_A + (u - 'A')
                    : u < 128              ? int(u)  // ASCII keys are their own codes (Key_Space is 0x20)
                                           : int(Qt::Key_unknown);
    const Qt::KeyboardModifiers mods = u >= 'A' && u <= 'Z' ? Qt::ShiftModifier : Qt::NoModifier;
    QKeyEvent press(QEvent::KeyPress, key, mods, QString(c));
    QCoreApplication::sendEvent(window, &press);
    QKeyEvent release(QEvent::KeyRelease, key, mods, QString(c));
    QCoreApplication::sendEvent(window, &release);
}

constexpr double kCharsPerSecond = 12;
constexpr double kMaxMs = 10 * 60 * 1000;  // a capture longer than ten minutes is a mistake

}  // namespace

int runCapture(QQuickWindow* window, const CaptureOptions& o) {
    QDir dir(o.dir);
    if (!dir.mkpath(".")) {
        qWarning("openui-replay: cannot create %s", qPrintable(o.dir));
        return 1;
    }
    for (const QString& stale : dir.entryList({"frame-*.png"}, QDir::Files)) dir.remove(stale);
    QObject* renderer = window->findChild<QObject*>("renderer");
    const qreal dpr = window->devicePixelRatio();

    auto* clock = new VirtualClock;
    clock->install();
    clock->begin();

    QJsonArray chunkFrames;
    QJsonArray events;
    int chunksSeen = 0;
    int streamEndFrame = -1;
    int doneFrame = -1;  // when the stream and the typing were both over
    const int holdFrames = int(std::ceil(o.holdMs * o.fps / 1000.0));

    // Typing.
    const bool typing = !o.typeInto.isEmpty();
    QPointer<QQuickItem> field;
    int clickFrame = -1;
    qsizetype typed = 0;
    double typeStartMs = -1;
    int focusLostFrames = 0;
    int cursorMovedFrames = 0;  // frames where the cursor moved with no key sent in them
    int lastCursor = -1;
    QList<QPointer<QQuickItem>> itemsAtClick;

    int frame = 0;
    for (;; ++frame) {
        const double ms = frame * 1000.0 / o.fps;  // exact when it is a whole number of ms
        if (ms > kMaxMs) {
            qWarning("openui-replay: --capture ran past %d minutes; stopping", int(kMaxMs / 60000));
            return 1;
        }
        clock->setTime(std::llround(ms));
        clock->advance();
        QMetaObject::invokeMethod(window, "seek", Q_ARG(QVariant, ms));
        settle(renderer);

        for (const int chunk = window->property("chunk").toInt(); chunksSeen < chunk; ++chunksSeen)
            chunkFrames.append(frame);
        if (streamEndFrame < 0 && !window->property("playing").toBool()) streamEndFrame = frame;

        bool keySent = false;
        if (typing) {
            if (clickFrame < 0 && ms >= o.focusAtMs) {
                if (QQuickItem* f = findField(window->contentItem(), o.typeInto)) {
                    field = f;
                    const QPointF pos = click(window, f);
                    clickFrame = frame;
                    settle(renderer);
                    QList<QQuickItem*> items;
                    collect(window->contentItem(), items);
                    for (QQuickItem* item : items) itemsAtClick << item;
                    events.append(QJsonObject{{"type", "click"},
                                              {"frame", frame},
                                              {"ms", ms},
                                              {"x", pos.x() * dpr},
                                              {"y", pos.y() * dpr},
                                              {"focused", f->hasActiveFocus()}});
                } else if (streamEndFrame >= 0 &&
                           ms >= std::max(o.focusAtMs, streamEndFrame * 1000.0 / o.fps) + o.holdMs) {
                    qWarning("openui-replay: the stream has no field named %s", qPrintable(o.typeInto));
                    return 6;
                }
            }
            if (clickFrame >= 0 && field) {
                if (typeStartMs < 0) typeStartMs = std::max(o.typeAtMs, clickFrame * 1000.0 / o.fps);
                while (typed < o.type.size() && ms >= typeStartMs + typed * 1000.0 / kCharsPerSecond) {
                    typeKey(window, o.type.at(typed));
                    settle(renderer);
                    events.append(QJsonObject{{"type", "key"},
                                              {"frame", frame},
                                              {"ms", ms},
                                              {"text", QString(o.type.at(typed))},
                                              {"fieldText", field->property("text").toString()}});
                    ++typed;
                    keySent = true;
                }
                if (!field->hasActiveFocus()) ++focusLostFrames;
                const int cursor = field->property("cursorPosition").toInt();
                if (lastCursor >= 0 && cursor != lastCursor && !keySent) ++cursorMovedFrames;
                lastCursor = cursor;
            }
        }

        const QImage image = window->grabWindow();
        const QString path = dir.filePath(QStringLiteral("frame-%1.png").arg(frame, 5, 10, QLatin1Char('0')));
        if (image.isNull() || !image.save(path)) {
            qWarning("openui-replay: cannot write %s", qPrintable(path));
            return 1;
        }

        const bool typingDone = !typing || (clickFrame >= 0 && typed >= o.type.size());
        if (streamEndFrame >= 0 && typingDone) {
            if (doneFrame < 0) doneFrame = frame;
            if (frame >= doneFrame + holdFrames) break;
        }
    }

    const QVariantMap stream = window->property("streams").toList().value(window->property("current").toInt()).toMap();
    QJsonArray errors;
    if (renderer)
        for (const QVariant& e : renderer->property("errors").toList()) {
            const QVariantMap m = e.toMap();
            errors.append(QJsonObject{{"code", m.value("code").toString()},
                                      {"statementId", m.value("statementId").toString()},
                                      {"message", m.value("message").toString()}});
        }
    const QImage last(dir.filePath(QStringLiteral("frame-%1.png").arg(frame, 5, 10, QLatin1Char('0'))));
    QJsonObject out{{"fps", o.fps},
                    {"frames", frame + 1},
                    {"width", last.width()},
                    {"height", last.height()},
                    {"devicePixelRatio", dpr},
                    {"stream", stream.value("name").toString()},
                    {"speed", window->property("speed").toDouble()},
                    {"chunks", stream.value("chunks").toList().size()},
                    {"chunkFrames", chunkFrames},
                    {"streamEndFrame", streamEndFrame},
                    {"holdFrames", holdFrames},
                    {"components", renderer ? renderer->property("nodeCount").toInt() : 0},
                    {"errors", errors.size()},
                    {"errorList", errors}};
    if (typing) {
        int destroyed = 0;
        for (const QPointer<QQuickItem>& item : itemsAtClick)
            if (!item) ++destroyed;
        out["typing"] = QJsonObject{{"field", o.typeInto},
                                    {"text", o.type},
                                    {"clickFrame", clickFrame},
                                    {"fieldText", field ? field->property("text").toString() : QString()},
                                    {"fieldKept", !field.isNull()},
                                    {"focusLostFrames", focusLostFrames},
                                    {"cursorMovedFrames", cursorMovedFrames},
                                    {"itemsAtClick", int(itemsAtClick.size())},
                                    {"itemsDestroyedSinceClick", destroyed},
                                    {"events", events}};
    }
    QFile json(dir.filePath("capture.json"));
    if (!json.open(QIODevice::WriteOnly) || json.write(QJsonDocument(out).toJson()) < 0) {
        qWarning("openui-replay: cannot write %s", qPrintable(json.fileName()));
        return 1;
    }
    qInfo("openui-replay: captured %d frames at %d fps to %s", frame + 1, o.fps, qPrintable(o.dir));
    return 0;
}
