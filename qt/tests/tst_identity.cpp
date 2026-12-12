// SPDX-License-Identifier: MIT
// Identity stability: while a response streams in, no delegate that already exists is ever
// recreated, and an input the user is typing into keeps its focus, text and cursor.
#include <QtQml/qqmlextensionplugin.h>
#include <QQmlPropertyMap>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>
#include <functional>

#include "openui/qt/node.h"
#include "openui/qt/renderer.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

namespace {

const char* kProgram = R"(root = Stack([title, form, chart, more])
title = TextContent("Trip planner", "large-heavy")
form = Form("trip", Buttons([Button("Book")]), [name, notes])
name = FormControl("Name", Input("name", "Your name", "text", {required: true}))
notes = FormControl("Notes", TextArea("notes", "Anything else?"))
chart = BarChart(["Mon", "Tue", "Wed"], [Series("Bookings", [3, 5, 2])])
more = Card([CardHeader("Extras"), TextContent("Breakfast is included."), Tags])
Tags = TagBlock(["wifi", "pool", "gym"])
)";

QObject* renderer(QQuickView& view) {
    return view.rootObject()->findChild<QObject*>("renderer");
}

void setResponse(QQuickView& view, const QString& text, bool streaming) {
    QObject* r = renderer(view);
    r->setProperty("isStreaming", streaming);
    r->setProperty("response", text);
    QMetaObject::invokeMethod(r, "flush");
}

QQuickItem* item(QQuickView& view, const QString& key) {
    QQuickItem* out = nullptr;
    QMetaObject::invokeMethod(renderer(view), "itemForKey", Q_RETURN_ARG(QQuickItem*, out), Q_ARG(QString, key));
    return out;
}

/// The QML TextField inside the Input delegate.
QQuickItem* textField(QQuickItem* input) {
    if (!input) return nullptr;
    const auto all = input->findChildren<QQuickItem*>();
    for (QQuickItem* c : all)
        if (c->metaObject()->indexOfProperty("cursorPosition") >= 0) return c;
    return nullptr;
}

void typeText(QWindow* w, const QString& text) {
    for (const QChar c : text) QTest::keyClick(w, c.toLatin1());
}

}  // namespace

class TestIdentity : public QObject {
    Q_OBJECT

    static QHash<QString, QQuickItem*> snapshot(QQuickView& view) {
        QStringList keys;
        QMetaObject::invokeMethod(renderer(view), "nodeKeys", Q_RETURN_ARG(QStringList, keys));
        QHash<QString, QQuickItem*> out;
        for (const QString& k : keys)
            if (QQuickItem* it = item(view, k)) out.insert(k, it);
        return out;
    }
    static void expectSame(QQuickView& view, const QHash<QString, QQuickItem*>& before, const QString& when) {
        for (auto it = before.cbegin(); it != before.cend(); ++it)
            if (item(view, it.key()) != it.value())
                QFAIL(qPrintable(QStringLiteral("delegate %1 was recreated %2").arg(it.key(), when)));
    }

private slots:
    void init() {
        view.reset(new QQuickView);
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->resize(720, 900);
        view->loadFromModule("OpenUI.Snapshot", "Main");
        QCOMPARE(view->status(), QQuickView::Ready);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
    }
    void cleanup() { view.reset(); }

    /// Every chunk of a streaming response keeps the delegates that already exist.
    void streamingNeverRecreatesDelegates() {
        const QString program = QString::fromUtf8(kProgram);
        const int pos = program.indexOf("notes = ");
        setResponse(*view, program.left(pos), true);
        QTRY_VERIFY(item(*view, "root.children[#form].fields[#name].input") != nullptr);
        const auto before = snapshot(*view);
        QVERIFY(before.size() >= 5);
        for (int i = pos + 1; i <= program.size(); ++i) {
            setResponse(*view, program.left(i), true);
            expectSame(*view, before, QStringLiteral("at offset %1").arg(i));
        }
        setResponse(*view, program, false);
        expectSame(*view, before, QStringLiteral("when the stream ended"));
    }

    /// The user types into a field, then an edit-mode patch streams in: nothing is recreated, and
    /// the focused field keeps its focus, half-typed text and cursor.
    void typingSurvivesAStreamingPatch() {
        const QString program = QString::fromUtf8(kProgram);
        setResponse(*view, program, false);
        QQuickItem* field = textField(item(*view, "root.children[#form].fields[#name].input"));
        QVERIFY(field);
        field->forceActiveFocus();
        typeText(view.get(), "Ada Lov");
        QCOMPARE(field->property("text").toString(), QStringLiteral("Ada Lov"));
        QTest::keyClick(view.get(), Qt::Key_Left);
        const int cursor = field->property("cursorPosition").toInt();
        QCOMPARE(cursor, 6);
        const auto before = snapshot(*view);

        // The model edits the program: a new statement and a changed title, streamed one code point
        // at a time onto the previous program.
        renderer(*view)->setProperty("previousProgram", program);
        const QString patch = QStringLiteral(
            "root = Stack([title, form, chart, more, tip])\n"
            "title = TextContent(\"Trip planner (updated)\", \"large-heavy\")\n"
            "tip = Callout(\"info\", \"Tip\", \"Book before Friday.\")\n");
        for (int i = 1; i <= patch.size(); ++i) {
            setResponse(*view, patch.left(i), true);
            if (i == 20) {  // edits are refused while streaming, without moving focus or cursor
                typeText(view.get(), "x");
                QCOMPARE(field->property("text").toString(), QStringLiteral("Ada Lov"));
            }
            expectSame(*view, before, QStringLiteral("at patch offset %1").arg(i));
            QVERIFY2(field->hasActiveFocus(), qPrintable(QStringLiteral("focus lost at patch offset %1").arg(i)));
        }
        setResponse(*view, patch, false);
        expectSame(*view, before, QStringLiteral("when the patch ended"));
        QVERIFY(item(*view, "root.children[#tip]") != nullptr);

        QVERIFY(field->hasActiveFocus());
        QCOMPARE(field->property("text").toString(), QStringLiteral("Ada Lov"));
        QTRY_COMPARE(field->property("cursorPosition").toInt(), cursor);
        const QVariantMap state = renderer(*view)->property("state").toMap();
        QCOMPARE(state.value("trip").toMap().value("name").toMap().value("value").toString(),
                 QStringLiteral("Ada Lov"));
        // Typing continues where it left off (before the last letter).
        typeText(view.get(), "e");
        QCOMPARE(field->property("text").toString(), QStringLiteral("Ada Loev"));
    }

    /// Store changes (typing) re-render the tree without recreating anything.
    void stateChangesNeverRecreateDelegates() {
        setResponse(*view, QString::fromUtf8(kProgram), false);
        const auto before = snapshot(*view);
        QQuickItem* notes = textField(item(*view, "root.children[#form].fields[#notes].input"));
        QVERIFY(notes);
        notes->forceActiveFocus();
        typeText(view.get(), "Late check-in");
        QTest::qWait(50);
        QMetaObject::invokeMethod(renderer(*view), "flush");
        expectSame(*view, before, QStringLiteral("after typing"));
    }

    /// Lists that grow while streaming (card blocks, select options) show every row: the
    /// delegates' bindings must follow rows added to a list that already exists.
    void listsFollowStreamedRows() {
        const QString program = QStringLiteral(
            "root = Stack([kpis, pick])\n"
            "kpis = OverviewCardBlock([k1, k2, k3])\n"
            "k1 = OverviewCardItem(\"a\", Text(\"text\", \"One\"))\n"
            "k2 = OverviewCardItem(\"b\", Text(\"text\", \"Two\"))\n"
            "k3 = OverviewCardItem(\"c\", Text(\"text\", \"Three\"))\n"
            "pick = Select(\"city\", [SelectItem(\"lis\", \"Lisbon\"), SelectItem(\"osa\", \"Osaka\"), "
            "SelectItem(\"nyc\", \"New York\")])\n");
        for (int i = 1; i <= program.size(); ++i) setResponse(*view, program.left(i), true);
        setResponse(*view, program, false);
        QQuickItem* kpis = item(*view, "root.children[#kpis]");
        QVERIFY(kpis);
        // Rendered cards: RenderNodes in the visual tree with an OverviewCardItem delegate.
        int cards = 0;
        std::function<void(QQuickItem*)> walk = [&](QQuickItem* it) {
            for (QQuickItem* c : it->childItems()) {
                if (c->inherits("OpenUIRenderNode")) {  // also QML types derived from it
                    auto* n = c->property("node").value<QObject*>();
                    if (n && n->property("typeName").toString() == QStringLiteral("OverviewCardItem") &&
                        c->property("item").value<QQuickItem*>())
                        ++cards;
                }
                walk(c);
            }
        };
        walk(kpis);
        QCOMPARE(cards, 3);
        QQuickItem* select = item(*view, "root.children[#pick]");
        QVERIFY(select);
        QCOMPARE(select->property("options").toList().size(), 3);
    }

    /// Strings past Renderer.maxTextLength reach components cut and ending in "…" (Qt takes seconds
    /// to lay out very long text); the state keeps the full value. 0 turns the limit off.
    void longTextIsShortenedForDisplayOnly() {
        const QString text(30000, QLatin1Char('x'));
        const QString program = QStringLiteral("$t = \"%1\"\nroot = Stack([TextContent($t)])\n").arg(text);
        QObject* r = renderer(*view);
        auto shown = [&]() -> QString {
            QStringList keys;
            QMetaObject::invokeMethod(r, "nodeKeys", Q_RETURN_ARG(QStringList, keys));
            for (const QString& key : std::as_const(keys)) {
                OpenUINode* node = nullptr;
                QMetaObject::invokeMethod(r, "nodeByKey", Q_RETURN_ARG(OpenUINode*, node), Q_ARG(QString, key));
                if (node && node->property("typeName").toString() == QStringLiteral("TextContent")) {
                    auto* props = node->property("props").value<QQmlPropertyMap*>();
                    if (props) return props->value(QStringLiteral("text")).toString();
                }
            }
            return {};
        };
        QCOMPARE(r->property("maxTextLength").toInt(), 20000);
        setResponse(*view, program, false);
        const QString cut = shown();
        QCOMPARE(cut.size(), 20001);
        QVERIFY(cut.endsWith(QChar(0x2026)));
        QCOMPARE(r->property("state").toMap().value(QStringLiteral("$t")).toString().size(), 30000);

        r->setProperty("maxTextLength", 0);
        setResponse(*view, program + QStringLiteral("\n"), false);
        QCOMPARE(shown().size(), 30000);
    }

private:
    std::unique_ptr<QQuickView> view;
};

QTEST_MAIN(TestIdentity)
#include "tst_identity.moc"
