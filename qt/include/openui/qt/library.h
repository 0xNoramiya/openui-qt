// SPDX-License-Identifier: MIT
// A component library, defined in QML or C++: the JSON Schema the parser validates against, the
// prompt spec, function implementations and the QML delegate of each component.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QJSValue>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QUrl>
#include <QVariant>
#include <functional>
#include <memory>

#include "openui/runtime.hpp"

/// One component: `ComponentDefinition { name: "Weather"; props: ({ type: "object", ... }) ... }`.
class OpenUIComponentDefinition : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ComponentDefinition)
    Q_PROPERTY(QString name MEMBER name NOTIFY changed)
    Q_PROPERTY(QString description MEMBER description NOTIFY changed)
    /// The props JSON Schema (`{ type: "object", properties, required }`). Property order is the
    /// positional argument order.
    Q_PROPERTY(QVariant props MEMBER props NOTIFY changed)
    /// Props that take a `$binding` (two-way state), e.g. ["value"].
    Q_PROPERTY(QStringList bindable MEMBER bindable NOTIFY changed)
    /// The prompt group it is listed under; "Custom" when empty.
    Q_PROPERTY(QString group MEMBER group NOTIFY changed)
    /// The prompt signature; derived from `props` when empty.
    Q_PROPERTY(QString signature MEMBER signature NOTIFY changed)
    Q_PROPERTY(QQmlComponent* delegate MEMBER delegate NOTIFY changed)
    Q_PROPERTY(QUrl source MEMBER source NOTIFY changed)

public:
    using QObject::QObject;
    QString name, description, group, signature;
    QVariant props;
    QStringList bindable;
    QPointer<QQmlComponent> delegate;
    QUrl source;

signals:
    void changed();
};

/// A library function callable as `@name(...)`: `fn` receives the arguments keyed by param name.
class OpenUIFunctionDefinition : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(FunctionDefinition)
    Q_PROPERTY(QString name MEMBER name NOTIFY changed)
    Q_PROPERTY(QString description MEMBER description NOTIFY changed)
    Q_PROPERTY(QVariant params MEMBER params NOTIFY changed)
    Q_PROPERTY(QVariant returns MEMBER returns NOTIFY changed)
    Q_PROPERTY(QJSValue fn READ fn WRITE setFn NOTIFY changed)

public:
    using QObject::QObject;
    QString name, description;
    QVariant params, returns;
    [[nodiscard]] QJSValue fn() const { return fn_; }
    void setFn(const QJSValue& f) {
        fn_ = f;
        emit changed();
    }

private:
    QJSValue fn_;

public:
signals:
    void changed();
};

/// A custom action step `@name(...)`, delivered to `Renderer.onAction` as `{ type: name, params }`.
class OpenUIActionDefinition : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ActionDefinition)
    Q_PROPERTY(QString name MEMBER name NOTIFY changed)
    Q_PROPERTY(QString description MEMBER description NOTIFY changed)
    Q_PROPERTY(QVariant params MEMBER params NOTIFY changed)

public:
    using QObject::QObject;
    QString name, description;
    QVariant params;

signals:
    void changed();
};

class OpenUILibrary : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(Library)
    /// A library dump (`{ root, spec, schema, promptOptions }`), e.g. library/openui.json.
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY changed)
    /// Folder of `<Component>.qml` delegates for the components of `source`/`base`.
    Q_PROPERTY(QUrl delegates READ delegates WRITE setDelegates NOTIFY changed)
    /// Extend another library: its components, functions, delegates and prompt options.
    Q_PROPERTY(OpenUILibrary* base READ base WRITE setBase NOTIFY changed)
    Q_PROPERTY(QString root READ root WRITE setRoot NOTIFY changed)
    /// Default prompt options (examples, additionalRules, toolCalls, bindings, ...).
    Q_PROPERTY(QVariant promptOptions READ promptOptions WRITE setPromptOptions NOTIFY changed)
    Q_PROPERTY(QQmlListProperty<QObject> definitions READ definitions)
    Q_PROPERTY(QStringList componentNames READ componentNames NOTIFY changed)
    Q_PROPERTY(QString errorString READ errorString NOTIFY changed)
    Q_CLASSINFO("DefaultProperty", "definitions")

public:
    explicit OpenUILibrary(QObject* parent = nullptr);
    ~OpenUILibrary() override;

    [[nodiscard]] QUrl source() const { return source_; }
    void setSource(const QUrl& url);
    [[nodiscard]] QUrl delegates() const { return delegates_; }
    void setDelegates(const QUrl& url);
    [[nodiscard]] OpenUILibrary* base() const { return base_; }
    void setBase(OpenUILibrary* base);
    [[nodiscard]] QString root() const;
    void setRoot(const QString& root);
    [[nodiscard]] QVariant promptOptions() const;
    void setPromptOptions(const QVariant& options);
    QQmlListProperty<QObject> definitions();
    [[nodiscard]] QStringList componentNames() const;
    [[nodiscard]] QString errorString() const { return error_; }

    /// `library.prompt(options)`: the prompt with exactly these options.
    Q_INVOKABLE QString prompt(const QVariant& options = QVariant()) const;
    /// `generateSystemPrompt`: the library's promptOptions, overridden by `options`.
    Q_INVOKABLE QString systemPrompt(const QVariant& options = QVariant()) const;
    /// `library.toSpec()` and `library.toJSONSchema()`.
    Q_INVOKABLE QVariant toSpec() const;
    Q_INVOKABLE QVariant toJSONSchema() const;
    Q_INVOKABLE bool hasComponent(const QString& name) const;

    // ── C++ definition API ──
    /// A component whose delegate is the QML file at `delegate`. Schemas are JSON text: property
    /// order is the positional argument order, which QJsonObject would sort away.
    void addComponent(const QString& name, const QString& description, const QString& propsSchemaJson,
                      const QUrl& delegate, const QStringList& bindable = {}, const QString& group = {});
    using NativeFunction = std::function<QJsonValue(const QJsonObject& args)>;
    void addFunction(const QString& name, const QString& description, const QString& paramsSchemaJson,
                     const QString& returnsSchemaJson, NativeFunction fn);
    void addAction(const QString& name, const QString& description, const QString& paramsSchemaJson);

    /// The runtime view (schema, root, bindable props, functions), rebuilt after changes.
    std::shared_ptr<const openui::RuntimeLibrary> runtimeLibrary() const;
    /// The spec and promptOptions as core values.
    openui::Value spec() const;
    openui::Value promptOptionsValue() const;
    /// The delegate for a component, created in `engine`'s context. Null when there is none.
    QQmlComponent* delegateFor(const QString& typeName, QQmlEngine* engine);

    void classBegin() override {}
    void componentComplete() override;

signals:
    void changed();

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
    QUrl source_, delegates_;
    QPointer<OpenUILibrary> base_;
    QString error_;
    void invalidate();
    static void appendDefinition(QQmlListProperty<QObject>* list, QObject* o);
    static qsizetype definitionCount(QQmlListProperty<QObject>* list);
    static QObject* definitionAt(QQmlListProperty<QObject>* list, qsizetype i);
    static void clearDefinitions(QQmlListProperty<QObject>* list);
};
