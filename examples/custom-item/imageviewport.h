// SPDX-License-Identifier: MIT
// ImageViewport: a C++ QQuickItem drawn with the scene graph, used as an OpenUI component.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QImage>
#include <QPointF>
#include <QQuickItem>

class OpenUILibrary;

/// An image on the GPU: the image is a texture, and a scene-graph material shader applies zoom,
/// brightness and contrast. A drag does not change the item's own properties: it emits
/// adjustRequested() with the values it asks for, so whoever owns the state (OpenUI `$variables`
/// in this example) stays its single source of truth and the item only shows it.
class ImageViewport : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    /// "test-pattern" (or empty) for a generated image, or a local file, `file:` or `qrc:` URL.
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)                          // 1 = fit
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)  // 0 = as is
    Q_PROPERTY(qreal contrast READ contrast WRITE setContrast NOTIFY contrastChanged)          // 1 = as is

public:
    static constexpr qreal kMinZoom = 0.25, kMaxZoom = 8;

    explicit ImageViewport(QQuickItem* parent = nullptr);

    [[nodiscard]] QString source() const { return source_; }
    [[nodiscard]] qreal zoom() const { return zoom_; }
    [[nodiscard]] qreal brightness() const { return brightness_; }
    [[nodiscard]] qreal contrast() const { return contrast_; }
    void setSource(const QString& source);
    void setZoom(qreal zoom);
    void setBrightness(qreal brightness);
    void setContrast(qreal contrast);

    /// The values a drag of `delta` (in item pixels) from (`zoom`, `brightness`) asks for:
    /// left and right change brightness, up and down zoom.
    [[nodiscard]] QPair<qreal, qreal> dragged(QPointF delta, qreal zoom, qreal brightness) const;

    /// Adds ImageViewport(source, zoom?, brightness?, contrast?) to `library`, with its schema,
    /// prompt description and QML delegate. zoom and brightness accept `$variables`.
    static void addTo(OpenUILibrary& library);

signals:
    void sourceChanged();
    void zoomChanged();
    void brightnessChanged();
    void contrastChanged();
    /// The user dragged across the image and asks for these values.
    void adjustRequested(qreal zoom, qreal brightness);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData* data) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    QString source_ = QStringLiteral("test-pattern");
    QImage image_;
    bool imageChanged_ = true;
    qreal zoom_ = 1, brightness_ = 0, contrast_ = 1;
    QPointF pressAt_;
    qreal pressZoom_ = 1, pressBrightness_ = 0;
};
