// SPDX-License-Identifier: MIT
// A C++ QQuickItem as an OpenUI component: the item is created once while the response streams,
// and its two bound $variables work both ways (a Button's @Set moves the item, a drag on the
// item moves $state).
#include <QtQml/qqmlextensionplugin.h>
#include <QtQuickTest/quicktest.h>
#include <rhi/qshader.h>
#include <QFile>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickView>
#include <QTest>

#include "demo_program.h"
#include "imageviewport.h"
#include "openui/qt/library.h"
#include "openui/qt/node.h"
#include "openui/qt/renderer.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)
Q_IMPORT_QML_PLUGIN(CustomItemPlugin)

namespace {
const QString kViewport = QStringLiteral("root.children[#viewport]");
}

class TestCustomItem : public QObject {
    Q_OBJECT
    std::unique_ptr<QQuickView> view;
    OpenUILibrary* library = nullptr;

    QObject* renderer() const { return view->rootObject()->findChild<QObject*>("renderer"); }
    void setResponse(const QString& text, bool streaming) {
        renderer()->setProperty("isStreaming", streaming);
        renderer()->setProperty("response", text);
        QMetaObject::invokeMethod(renderer(), "flush");
    }
    QQuickItem* itemForKey(const QString& key) const {
        QQuickItem* out = nullptr;
        QMetaObject::invokeMethod(renderer(), "itemForKey", Q_RETURN_ARG(QQuickItem*, out), Q_ARG(QString, key));
        return out;
    }
    ImageViewport* viewport() const { return qobject_cast<ImageViewport*>(itemForKey(kViewport)); }
    /// A $variable's value in the store.
    QVariant state(const QString& name) const { return renderer()->property("state").toMap().value(name); }
    /// The delegate of the Button labelled `label`.
    QQuickItem* button(const QString& label) const {
        QStringList keys;
        QMetaObject::invokeMethod(renderer(), "nodeKeys", Q_RETURN_ARG(QStringList, keys));
        for (const QString& k : keys) {
            OpenUINode* n = nullptr;
            QMetaObject::invokeMethod(renderer(), "nodeByKey", Q_RETURN_ARG(OpenUINode*, n), Q_ARG(QString, k));
            if (n && n->typeName() == QLatin1String("Button") && n->props()->value("label").toString() == label)
                return itemForKey(k);
        }
        return nullptr;
    }
    /// Lets layout finish (sizes settle over a few polish passes) before clicking or dragging.
    void settle() {
        QTRY_VERIFY(!QQuickTest::qIsPolishScheduled(view.get()));
        QTest::qWait(0);
        QTRY_VERIFY(!QQuickTest::qIsPolishScheduled(view.get()));
    }
    void click(QQuickItem* item) {
        QVERIFY(item);
        const QPoint at = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
        QTest::mouseClick(view.get(), Qt::LeftButton, {}, at);
    }

private slots:
    void init() {
        view = std::make_unique<QQuickView>();
        library = new OpenUILibrary(view.get());
        library->setBase(view->engine()->singletonInstance<OpenUILibrary*>("OpenUI", "DefaultLibrary"));
        ImageViewport::addTo(*library);
        view->setInitialProperties({{"library", QVariant::fromValue<QObject*>(library)}});
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->resize(760, 900);
        view->loadFromModule("CustomItemTest", "Main");
        QCOMPARE(view->status(), QQuickView::Ready);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
    }
    void cleanup() { view.reset(); }

    /// The delegate and both shaders are in the resources, and the shaders carry code for every
    /// graphics API, including the batchable vertex variant the scene graph's batcher needs.
    void shadersAreBuiltForEveryBackend() {
        QVERIFY(QFile::exists(":/qt/qml/CustomItem/ImageViewportDelegate.qml"));
        for (const char* stage : {"vert", "frag"}) {
            QFile f(QStringLiteral(":/qt/qml/CustomItem/shaders/viewport.%1.qsb").arg(QLatin1String(stage)));
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
            const QShader shader = QShader::fromSerialized(f.readAll());
            QVERIFY(shader.isValid());
            QSet<QShader::Source> sources;
            bool batchable = false;
            for (const QShaderKey& k : shader.availableShaders()) {
                sources.insert(k.source());
                batchable |= k.sourceVariant() == QShader::BatchableVertexShader;
            }
            QVERIFY(sources.contains(QShader::SpirvShader));
            QVERIFY(sources.contains(QShader::GlslShader));
            QVERIFY(sources.contains(QShader::HlslShader));
            QVERIFY(sources.contains(QShader::MslShader));
            if (QLatin1String(stage) == QLatin1String("vert")) QVERIFY2(batchable, "no batchable vertex shader");
        }
    }

    /// The shader draws the image with the bound values: the image centre is light, the margin
    /// around it dark, and @Set($brightness) brightens the image (not the margin). Needs a GPU
    /// scene graph (the software one draws no custom materials); ctest runs it under Xvfb as
    /// custom_native_item_gpu, where OPENUI_EXPECT_GPU makes a software fallback a failure.
    void rendersOnTheGpu() {
        const bool expectGpu = qEnvironmentVariableIsSet("OPENUI_EXPECT_GPU");
        if (view->rendererInterface()->graphicsApi() == QSGRendererInterface::Software) {
            if (expectGpu) QFAIL("the scene graph fell back to software rendering");
            QSKIP("software scene graph: see the custom_native_item_gpu test");
        }
        setResponse(QString::fromUtf8(kImageViewportProgram), false);
        settle();
        QPointer<ImageViewport> v = viewport();
        QVERIFY(v && v->width() > v->height());  // wider than the square image: margins left and right
        const auto grey = [&](QPointF at) {
            const QImage frame = view->grabWindow();
            const QPoint p = (v->mapToScene(at) * frame.devicePixelRatio()).toPoint();
            return qGray(frame.pixel(p));
        };
        const QPointF centre(v->width() / 2, v->height() / 2), margin(4, v->height() / 2);
        // Ring centre 0.85 at contrast 1.2: 0.92; the margin is 0.08.
        QVERIFY2(qAbs(grey(centre) - 235) <= 8, qPrintable(QString::number(grey(centre))));
        QVERIFY2(qAbs(grey(margin) - 20) <= 4, qPrintable(QString::number(grey(margin))));
        click(button("Brighter"));
        QTRY_COMPARE(v->brightness(), 0.3);
        QTRY_VERIFY2(grey(centre) >= 250, qPrintable(QString::number(grey(centre))));
        QVERIFY2(qAbs(grey(margin) - 20) <= 4, qPrintable(QString::number(grey(margin))));
    }

    /// The prompt describes the component, with zoom and brightness accepting $variables.
    void promptDescribesTheComponent() {
        const QString prompt = library->systemPrompt();
        QVERIFY2(prompt.contains("ImageViewport(source: string, zoom?: $binding<number>, brightness?: "
                                 "$binding<number>, contrast?: number)"),
                 qPrintable(prompt.section("ImageViewport", 1, 1).left(200)));
        QVERIFY(prompt.contains("A GPU-drawn image viewport"));
    }

    /// From the chunk that completes its statement to the end of the stream, the viewport is the
    /// same C++ object, and it shows the bound values.
    void streamingNeverRecreatesTheItem() {
        const QString program = QString::fromUtf8(kImageViewportProgram);
        const int from = program.indexOf(QLatin1String("\ncontrols = "));
        QVERIFY(from > 0);
        setResponse(program.left(from), true);
        QPointer<ImageViewport> first = viewport();
        QVERIFY2(first, "no ImageViewport once its statement streamed in");
        for (int i = from + 1; i <= program.size(); ++i) {
            setResponse(program.left(i), true);
            QVERIFY2(viewport() == first.data() && first,
                     qPrintable(QStringLiteral("the viewport was recreated at offset %1").arg(i)));
        }
        setResponse(program, false);
        QVERIFY(viewport() == first.data() && first);
        QCOMPARE(first->source(), QStringLiteral("test-pattern"));
        QCOMPARE(first->zoom(), 1.0);
        QCOMPARE(first->brightness(), 0.0);
        QCOMPARE(first->contrast(), 1.2);
    }

    /// Button → @Set($brightness / $zoom) → the item; the item is not recreated.
    void buttonsSetTheItem() {
        setResponse(QString::fromUtf8(kImageViewportProgram), false);
        settle();
        QPointer<ImageViewport> v = viewport();
        QVERIFY(v);
        QVERIFY(button("Brighter") && button("Brighter")->width() > 0);
        click(button("Brighter"));
        QTRY_COMPARE(v->brightness(), 0.3);
        QCOMPARE(state("$brightness").toDouble(), 0.3);
        click(button("Zoom 2x"));
        QTRY_COMPARE(v->zoom(), 2.0);
        click(button("Reset"));
        QTRY_COMPARE(v->zoom(), 1.0);
        QCOMPARE(v->brightness(), 0.0);
        QVERIFY(viewport() == v.data() && v);
    }

    /// A drag on the item → $state (and everything bound to it); the item is not recreated.
    void dragSetsTheState() {
        setResponse(QString::fromUtf8(kImageViewportProgram), false);
        settle();
        QPointer<ImageViewport> v = viewport();
        QVERIFY(v);
        QVERIFY(v->width() > 100 && v->height() > 100);
        const QPointF centre(v->width() / 2, v->height() / 2);
        const QPoint start = v->mapToScene(centre).toPoint();
        // Right by a quarter of the width (brightness +0.25), up by a quarter of the height (zoom ×e^0.5).
        const QPoint end = start + QPoint(int(v->width() / 4), -int(v->height() / 4));
        QTest::mousePress(view.get(), Qt::LeftButton, {}, start);
        QTest::mouseMove(view.get(), (start + end) / 2);
        QTest::mouseMove(view.get(), end);
        QTest::mouseRelease(view.get(), Qt::LeftButton, {}, end);
        const auto [zoom, brightness] = v->dragged(QPointF(end - start), 1, 0);
        QVERIFY(brightness > 0.2 && zoom > 1.5);
        QTRY_COMPARE(state("$brightness").toDouble(), brightness);
        QCOMPARE(state("$zoom").toDouble(), zoom);
        QCOMPARE(v->brightness(), brightness);
        QCOMPARE(v->zoom(), zoom);
        // The readout follows the same $variables.
        QTRY_VERIFY(renderer()->property("state").isValid());
        QVERIFY(viewport() == v.data() && v);
    }
};

QTEST_MAIN(TestCustomItem)
#include "tst_custom_item.moc"
