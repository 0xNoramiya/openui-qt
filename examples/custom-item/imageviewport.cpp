// SPDX-License-Identifier: MIT
#include "imageviewport.h"

#include <QFile>
#include <QMouseEvent>
#include <QPainter>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGTexture>
#include <QUrl>
#include <QWheelEvent>
#include <QtMath>
#include <cstring>
#include <memory>

#include "openui/qt/library.h"

namespace {

// ─── The material: one texture and four numbers, drawn by shaders/viewport.{vert,frag} ───

class ViewportMaterial : public QSGMaterial {
public:
    ViewportMaterial() { setFlag(Blending, false); }
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType t;
        return &t;
    }
    [[nodiscard]] QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;
    [[nodiscard]] int compare(const QSGMaterial* other) const override {
        const auto* o = static_cast<const ViewportMaterial*>(other);
        if (texture.get() != o->texture.get()) return texture.get() < o->texture.get() ? -1 : 1;
        const float a[] = {zoom, brightness, contrast, fit[0], fit[1]};
        const float b[] = {o->zoom, o->brightness, o->contrast, o->fit[0], o->fit[1]};
        return std::memcmp(a, b, sizeof a);
    }

    std::unique_ptr<QSGTexture> texture;
    float zoom = 1, brightness = 0, contrast = 1;
    float fit[2] = {1, 1};
};

class ViewportShader : public QSGMaterialShader {
public:
    ViewportShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/qt/qml/CustomItem/shaders/viewport.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/qt/qml/CustomItem/shaders/viewport.frag.qsb"));
    }
    bool updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial*) override {
        // std140 layout of `buf`: mat4 at 0, then floats at 64, 68, 72, 76 and a vec2 at 80.
        QByteArray* buf = state.uniformData();
        Q_ASSERT(buf->size() >= 88);
        if (state.isMatrixDirty()) {
            const QMatrix4x4 m = state.combinedMatrix();
            std::memcpy(buf->data(), m.constData(), 64);
        }
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(buf->data() + 64, &opacity, 4);
        }
        const auto* m = static_cast<ViewportMaterial*>(newMaterial);
        const float values[] = {m->zoom, m->brightness, m->contrast, m->fit[0], m->fit[1]};
        std::memcpy(buf->data() + 68, values, sizeof values);
        return true;
    }
    void updateSampledImage(RenderState& state, int binding, QSGTexture** texture, QSGMaterial* newMaterial,
                            QSGMaterial*) override {
        if (binding != 1) return;
        auto* m = static_cast<ViewportMaterial*>(newMaterial);
        if (!m->texture) return;
        m->texture->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        *texture = m->texture.get();
    }
};

QSGMaterialShader* ViewportMaterial::createShader(QSGRendererInterface::RenderMode) const {
    return new ViewportShader;
}

/// A generated grayscale image with fine detail and a step wedge, so zoom, brightness and
/// contrast are easy to see without shipping a picture.
QImage testPattern() {
    constexpr int n = 512;
    QImage img(n, n, QImage::Format_RGBA8888);
    for (int y = 0; y < n; ++y) {
        auto* line = reinterpret_cast<uchar*>(img.scanLine(y));
        for (int x = 0; x < n; ++x) {
            const double dx = x - n / 2.0, dy = y - n / 2.0;
            const double r = std::sqrt(dx * dx + dy * dy);
            double v = 0.5 + 0.35 * std::cos(r * r / 900.0) * std::exp(-r / 260.0);  // rings, finer outwards
            if (y >= n - 48) v = std::floor(x * 11.0 / n) / 10.0;                    // 11-step wedge
            const auto g = static_cast<uchar>(std::clamp(v, 0.0, 1.0) * 255.0 + 0.5);
            uchar* px = line + x * 4;
            px[0] = px[1] = px[2] = g;
            px[3] = 255;
        }
    }
    QPainter p(&img);
    p.setPen(QPen(Qt::white, 3));
    p.drawRect(QRectF(1.5, 1.5, n - 3, n - 3));
    return img;
}

QImage load(const QString& source) {
    if (source.isEmpty() || source == QLatin1String("test-pattern")) return testPattern();
    const QUrl url(source);
    QString path = source;
    if (url.scheme() == QLatin1String("file"))
        path = url.toLocalFile();
    else if (url.scheme() == QLatin1String("qrc"))
        path = QLatin1Char(':') + url.path();
    QImage img(path);
    if (img.isNull()) {
        qWarning("ImageViewport: cannot load %s; showing the test pattern", qPrintable(source));
        return testPattern();
    }
    return img.convertToFormat(QImage::Format_RGBA8888);
}

}  // namespace

ImageViewport::ImageViewport(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setAcceptedMouseButtons(Qt::LeftButton);
    setImplicitSize(480, 320);
    image_ = testPattern();
}

void ImageViewport::setSource(const QString& source) {
    if (source == source_) return;
    source_ = source;
    image_ = load(source);
    imageChanged_ = true;
    update();
    emit sourceChanged();
}

void ImageViewport::setZoom(qreal zoom) {
    zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
    if (qFuzzyCompare(zoom, zoom_)) return;
    zoom_ = zoom;
    update();
    emit zoomChanged();
}

void ImageViewport::setBrightness(qreal brightness) {
    brightness = std::clamp(brightness, -1.0, 1.0);
    if (qFuzzyCompare(1 + brightness, 1 + brightness_)) return;
    brightness_ = brightness;
    update();
    emit brightnessChanged();
}

void ImageViewport::setContrast(qreal contrast) {
    contrast = std::clamp(contrast, 0.0, 4.0);
    if (qFuzzyCompare(contrast, contrast_)) return;
    contrast_ = contrast;
    update();
    emit contrastChanged();
}

QPair<qreal, qreal> ImageViewport::dragged(QPointF delta, qreal zoom, qreal brightness) const {
    const qreal w = std::max<qreal>(width(), 1), h = std::max<qreal>(height(), 1);
    const qreal z = std::clamp(zoom * std::exp(-2.0 * delta.y() / h), kMinZoom, kMaxZoom);
    const qreal b = std::clamp(brightness + delta.x() / w, -1.0, 1.0);
    // Two decimals: the values end up in $state, the prompt and the readout.
    return {std::round(z * 100) / 100, std::round(b * 100) / 100};
}

void ImageViewport::mousePressEvent(QMouseEvent* event) {
    pressAt_ = event->position();
    pressZoom_ = zoom_;
    pressBrightness_ = brightness_;
    event->accept();
}

void ImageViewport::mouseMoveEvent(QMouseEvent* event) {
    const auto [z, b] = dragged(event->position() - pressAt_, pressZoom_, pressBrightness_);
    emit adjustRequested(z, b);
    event->accept();
}

void ImageViewport::mouseReleaseEvent(QMouseEvent* event) {
    event->accept();
}

void ImageViewport::wheelEvent(QWheelEvent* event) {
    const qreal steps = event->angleDelta().y() / 120.0;
    const qreal z = std::clamp(zoom_ * std::pow(1.25, steps), kMinZoom, kMaxZoom);
    emit adjustRequested(std::round(z * 100) / 100, brightness_);
    event->accept();
}

QSGNode* ImageViewport::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGGeometryNode*>(old);
    if (!node) {
        node = new QSGGeometryNode;
        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
        node->setGeometry(geometry);
        node->setMaterial(new ViewportMaterial);
        node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        imageChanged_ = true;
    }
    auto* material = static_cast<ViewportMaterial*>(node->material());
    if (imageChanged_) {
        material->texture.reset(window()->createTextureFromImage(image_));
        imageChanged_ = false;
    }
    QSGGeometry::updateTexturedRectGeometry(node->geometry(), boundingRect(), QRectF(0, 0, 1, 1));
    // At zoom 1 the image fits the item with its aspect ratio kept.
    const qreal itemAspect = width() / std::max<qreal>(height(), 1);
    const qreal imageAspect = qreal(image_.width()) / std::max(image_.height(), 1);
    material->fit[0] = float(imageAspect < itemAspect ? imageAspect / itemAspect : 1);
    material->fit[1] = float(imageAspect < itemAspect ? 1 : itemAspect / imageAspect);
    material->zoom = float(zoom_);
    material->brightness = float(brightness_);
    material->contrast = float(contrast_);
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return node;
}

void ImageViewport::addTo(OpenUILibrary& library) {
    library.addComponent(
        "ImageViewport",
        "A GPU-drawn image viewport. Bind zoom and brightness to $variables so buttons and the user's drag "
        "share them; dragging left/right changes brightness, up/down zooms",
        R"({
        "type": "object",
        "properties": {
          "source": { "type": "string", "description": "image path or URL; \"test-pattern\" for a generated image" },
          "zoom": { "type": "number", "description": "1 fits the image; 0.25 to 8" },
          "brightness": { "type": "number", "description": "-1 to 1; 0 leaves the image as is" },
          "contrast": { "type": "number", "description": "0 to 4; 1 leaves the image as is" }
        },
        "required": ["source"] })",
        QUrl(QStringLiteral("qrc:/qt/qml/CustomItem/ImageViewportDelegate.qml")), {"zoom", "brightness"}, "Media");
}
