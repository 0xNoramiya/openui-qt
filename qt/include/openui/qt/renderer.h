// SPDX-License-Identifier: MIT
// The QML renderer: `Renderer { library; response; isStreaming }` parses and evaluates OpenUI Lang
// as it streams and keeps a keyed tree of Nodes whose delegates are updated in place.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QHash>
#include <QJSValue>
#include <QPointer>
#include <QQmlComponent>
#include <QQuickItem>
#include <QVariant>
#include <memory>

#include "openui/qt/library.h"
#include "openui/qt/node.h"
#include "openui/runtime.hpp"

class OpenUIRenderNode;
class OpenUIToolProvider;
class OpenUIFunctionTools;

/// `useStateField`: a prop that is either a `$binding` or a form field. `value` follows the store.
class OpenUIStateField : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(StateField)
    QML_UNCREATABLE("Use ui.stateField(name, value)")
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QVariant value READ value NOTIFY valueChanged)
    Q_PROPERTY(bool isReactive READ isReactive CONSTANT)

public:
    OpenUIStateField(OpenUIRenderer* renderer, OpenUIRenderNode* view, QString name, QVariant bindingValue);
    [[nodiscard]] QString name() const { return name_; }
    [[nodiscard]] QVariant value() const { return value_; }
    [[nodiscard]] bool isReactive() const { return reactive_; }
    Q_INVOKABLE void setValue(const QVariant& value);

signals:
    void valueChanged();

private:
    void refresh();
    QString formName() const;
    QPointer<OpenUIRenderer> renderer_;
    QPointer<OpenUIRenderNode> view_;
    QString name_;
    QVariant binding_;
    QPointer<OpenUIValueHandle> handle_;
    QVariant value_;
    bool reactive_ = false;
};

/// One Form's validation (`useFormValidation`): field errors by name.
class OpenUIFormValidation : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(FormValidation)
    QML_UNCREATABLE("Use ui.formValidation")
    Q_PROPERTY(QString formName READ formName CONSTANT)
    Q_PROPERTY(QVariantMap errors READ errors NOTIFY errorsChanged)

public:
    OpenUIFormValidation(OpenUIRenderer* renderer, QString formName);
    [[nodiscard]] QString formName() const { return formName_; }
    [[nodiscard]] QVariantMap errors() const;
    Q_INVOKABLE QString fieldError(const QString& name) const;
    /// `rules`: the structured rules object (`{ required: true, minLength: 3 }`) or rule strings.
    Q_INVOKABLE bool validateField(const QString& name, const QVariant& value, const QVariant& rules);
    /// `getValue` is a function returning the field's value; without one the form field is read.
    Q_INVOKABLE void registerField(const QString& name, const QVariant& rules, const QJSValue& getValue = QJSValue());
    Q_INVOKABLE void unregisterField(const QString& name);
    Q_INVOKABLE bool validateForm();
    Q_INVOKABLE void clearFieldError(const QString& name);
    /// True when `rules` parse to at least one rule.
    Q_INVOKABLE bool hasRules(const QVariant& rules) const;

signals:
    void errorsChanged();

private:
    QPointer<OpenUIRenderer> renderer_;
    QString formName_;
    openui::FieldValidator validator_;
};

class OpenUIRenderer : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Renderer)
    Q_PROPERTY(OpenUILibrary* library READ library WRITE setLibrary NOTIFY libraryChanged)
    /// The model's response: OpenUI Lang, optionally framed by `]]>openui:` message markers.
    Q_PROPERTY(QString response READ response WRITE setResponse NOTIFY responseChanged)
    Q_PROPERTY(bool isStreaming READ isStreaming WRITE setIsStreaming NOTIFY isStreamingChanged)
    /// Restored state: `$` keys are bindings, other keys forms (what `stateUpdated` delivered).
    Q_PROPERTY(QVariant initialState READ initialState WRITE setInitialState NOTIFY initialStateChanged)
    /// A ToolProvider (FunctionTools, McpTools, a C++ provider) or a JS object of functions.
    Q_PROPERTY(QJSValue toolProvider READ toolProvider WRITE setToolProvider NOTIFY toolProviderChanged)
    /// Edit mode: the program the response patches (`mergeStatements(previousProgram, response)`).
    Q_PROPERTY(QString previousProgram READ previousProgram WRITE setPreviousProgram NOTIFY previousProgramChanged)
    /// Shown over the content while a query loads.
    Q_PROPERTY(QQmlComponent* queryLoader READ queryLoader WRITE setQueryLoader NOTIFY queryLoaderChanged)

    /// The program rendered: the response without markers, merged onto previousProgram in edit mode.
    Q_PROPERTY(QString program READ program NOTIFY programChanged)
    /// Streaming or a framed response not complete: components disable input.
    Q_PROPERTY(bool blocked READ blocked NOTIFY blockedChanged)
    Q_PROPERTY(bool isQueryLoading READ isQueryLoading NOTIFY isQueryLoadingChanged)
    Q_PROPERTY(QVariantList errors READ errors NOTIFY errorsChanged)
    /// The user turn that asks the model to fix `errors` (warnings skipped); empty when none.
    Q_PROPERTY(QString correctionMessage READ correctionMessage NOTIFY errorsChanged)
    Q_PROPERTY(OpenUINode* rootNode READ rootNode NOTIFY rootNodeChanged)
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)
    Q_PROPERTY(int nodeCount READ nodeCount NOTIFY nodeCountChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY contentHeightChanged)
    /// Most nodes (delegates) one response may create; 0 for no limit. A short program whose
    /// statements reference each other repeatedly can describe an exponentially large tree.
    Q_PROPERTY(int maxNodes READ maxNodes WRITE setMaxNodes NOTIFY maxNodesChanged)
    /// Longest string (UTF-16 code units) a component is given to display; longer ones are cut and
    /// end in "…". 0 for no limit. Qt takes about a second to lay out 20 000 characters, and shared
    /// references can build far longer ones. Applies to display only: actions, form state and the
    /// store keep full values.
    Q_PROPERTY(int maxTextLength READ maxTextLength WRITE setMaxTextLength NOTIFY maxTextLengthChanged)

public:
    explicit OpenUIRenderer(QQuickItem* parent = nullptr);
    ~OpenUIRenderer() override;

    [[nodiscard]] OpenUILibrary* library() const { return library_; }
    void setLibrary(OpenUILibrary* lib);
    [[nodiscard]] QString response() const { return response_; }
    void setResponse(const QString& r);
    [[nodiscard]] bool isStreaming() const { return streaming_; }
    void setIsStreaming(bool s);
    [[nodiscard]] QVariant initialState() const { return initialState_; }
    void setInitialState(const QVariant& s);
    [[nodiscard]] QJSValue toolProvider() const { return toolProviderValue_; }
    void setToolProvider(const QJSValue& p);
    [[nodiscard]] QString previousProgram() const { return previousProgram_; }
    void setPreviousProgram(const QString& p);
    [[nodiscard]] QQmlComponent* queryLoader() const { return queryLoader_; }
    void setQueryLoader(QQmlComponent* c);

    [[nodiscard]] QString program() const { return program_; }
    [[nodiscard]] bool blocked() const { return blocked_; }
    [[nodiscard]] bool isQueryLoading() const { return queryLoading_; }
    [[nodiscard]] QVariantList errors() const { return errors_; }
    [[nodiscard]] QString correctionMessage() const { return correction_; }
    [[nodiscard]] OpenUINode* rootNode() const { return rootNode_; }
    [[nodiscard]] QVariantMap state() const;
    [[nodiscard]] int nodeCount() const { return static_cast<int>(nodes_.size()); }
    [[nodiscard]] qreal contentHeight() const;
    [[nodiscard]] int maxNodes() const { return maxNodes_; }
    void setMaxNodes(int n);
    [[nodiscard]] int maxTextLength() const { return maxTextLength_; }
    void setMaxTextLength(int n);

    /// Render now when a render is pending (tests; normally renders run on the next event loop turn).
    Q_INVOKABLE void flush();
    /// Refetch failed queries.
    Q_INVOKABLE void retry();
    /// Drop the runtime and all state (a new message).
    Q_INVOKABLE void reset();
    /// The raw ParseResult of the program as JSON (for tools and tests).
    Q_INVOKABLE QVariant parseResultValue() const;
    /// A node by key (tests).
    Q_INVOKABLE OpenUINode* nodeByKey(const QString& key) const;
    Q_INVOKABLE QStringList nodeKeys() const;
    /// The delegate item rendering the node at `key` (tests).
    Q_INVOKABLE QQuickItem* itemForKey(const QString& key) const;

    // ── for RenderNode / StateField / FormValidation ──
    openui::RendererRuntime* runtime() const { return tearingDown_ ? nullptr : runtime_.get(); }
    /// True while the renderer is being destroyed: delegates must not call back into it.
    bool isTearingDown() const { return tearingDown_; }
    OpenUIFormValidation* formValidation(const QString& formName);
    void triggerAction(const QString& label, const QString& formName, const QVariant& action,
                       const QVariant& itemContext);
    QVariant getFieldValue(const QString& formName, const QString& name) const;
    void setFieldValue(const QString& formName, const QString& componentType, const QString& name,
                       const QVariant& value, bool save);
    void setDefaultValue(const QString& formName, const QString& componentType, const QString& name,
                         const QVariant& existingValue, const QVariant& defaultValue, bool save);
    void registerRenderNode(OpenUINode* node, OpenUIRenderNode* view);
    void unregisterRenderNode(OpenUINode* node, OpenUIRenderNode* view);
    OpenUIRenderNode* renderNodeFor(OpenUINode* node) const;
    void reportRenderError(const void* owner, const QString& component, const QString& message);
    void clearRenderError(const void* owner);
    QQmlComponent* delegateFor(const QString& typeName);

signals:
    void libraryChanged();
    void responseChanged();
    void isStreamingChanged();
    void initialStateChanged();
    void toolProviderChanged();
    void previousProgramChanged();
    void queryLoaderChanged();
    void programChanged();
    void blockedChanged();
    void isQueryLoadingChanged();
    void errorsChanged();
    void rootNodeChanged();
    void stateChanged();
    void nodeCountChanged();
    void contentHeightChanged();
    void maxNodesChanged();
    void maxTextLengthChanged();
    /// An ActionEvent: `{ type, params, humanFriendlyMessage, formState, formName }`.
    void action(const QVariantMap& event);
    /// The state to persist (pass it back as initialState).
    void stateUpdated(const QVariantMap& state);
    /// The raw ParseResult as JSON, once per new result (only built when connected).
    void parseResult(const QVariant& result);
    /// After every render (tests, benchmarks).
    void rendered();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    struct Reconciler;
    void scheduleRender();
    void render();
    void rebuildRuntime();
    void reconcile(const openui::RendererTree& tree);
    void updateLoader();
    void layoutContent();
    std::shared_ptr<openui::ToolProvider> currentProvider() const;

    QPointer<OpenUILibrary> library_;
    QString response_, previousProgram_, program_, correction_;
    bool streaming_ = false, blocked_ = true, queryLoading_ = false;
    int maxNodes_ = 2000;
    int maxTextLength_ = 20000;
    bool tearingDown_ = false;
    QVariant initialState_;
    openui::Value initialStateValue_;
    QJSValue toolProviderValue_;
    QPointer<OpenUIToolProvider> toolProvider_;
    OpenUIFunctionTools* ownedTools_ = nullptr;
    QPointer<QQmlComponent> queryLoader_;
    QPointer<QQuickItem> loaderItem_;
    std::shared_ptr<openui::Scheduler> scheduler_;
    std::unique_ptr<openui::RendererRuntime> runtime_;
    bool mounted_ = false, renderPending_ = false, rendering_ = false, complete_ = false;
    QVariantList errors_;
    QPointer<OpenUINode> rootNode_;
    OpenUIRenderNode* content_ = nullptr;
    QHash<QString, QPointer<OpenUINode>> nodes_;
    QHash<QString, QPointer<OpenUINodeList>> lists_;
    QHash<QString, QPointer<OpenUIValueHandle>> handles_;
    QHash<OpenUINode*, QPointer<OpenUIRenderNode>> views_;
    QHash<QString, QPointer<OpenUIFormValidation>> validations_;
    std::uint64_t storeVersion_ = 0;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

/// Gives the RenderNodes below it a form name: a Form delegate wraps its fields in one.
class OpenUIFormScope : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(FormScope)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)

public:
    using QQuickItem::QQuickItem;
    [[nodiscard]] QString name() const { return name_; }
    void setName(const QString& n);

signals:
    void nameChanged();

private:
    QString name_;
};

/// Hosts the delegate of one Node and is the delegate's API (`ui`), the QML counterpart of
/// react-lang's hooks: useStateField, useTriggerAction, useIsStreaming, useIsQueryLoading,
/// useFormName, useFormValidation, useSetDefaultValue, useGetFieldValue, useSetFieldValue.
///
/// Delegates are created with the properties `node`, `props` and `ui` when they declare them.
class OpenUIRenderNode : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(RenderNode)
    Q_PROPERTY(OpenUINode* node READ node WRITE setNode NOTIFY nodeChanged)
    /// The form fields below belong to; inherited from the enclosing RenderNode unless set.
    Q_PROPERTY(QString formName READ formName WRITE setFormName RESET resetFormName NOTIFY formNameChanged)
    Q_PROPERTY(OpenUIRenderer* renderer READ renderer NOTIFY nodeChanged)
    Q_PROPERTY(bool isStreaming READ isStreaming NOTIFY isStreamingChanged)
    Q_PROPERTY(bool isQueryLoading READ isQueryLoading NOTIFY isQueryLoadingChanged)
    Q_PROPERTY(QObject* formValidation READ formValidationObject NOTIFY formNameChanged)
    Q_PROPERTY(QQuickItem* item READ item NOTIFY itemChanged)
    /// Props a parent forces on this delegate (a card block makes its Tags small); passed to
    /// delegates that declare `property var overrides`.
    Q_PROPERTY(QVariantMap overrides READ overrides WRITE setOverrides NOTIFY overridesChanged)

public:
    explicit OpenUIRenderNode(QQuickItem* parent = nullptr);
    ~OpenUIRenderNode() override;
    [[nodiscard]] OpenUINode* node() const { return node_; }
    void setNode(OpenUINode* node);
    [[nodiscard]] QString formName() const;
    void setFormName(const QString& name);
    void resetFormName();
    [[nodiscard]] OpenUIRenderer* renderer() const;
    [[nodiscard]] bool isStreaming() const;
    [[nodiscard]] bool isQueryLoading() const;
    [[nodiscard]] OpenUIFormValidation* formValidation() const;
    [[nodiscard]] QObject* formValidationObject() const;
    [[nodiscard]] QQuickItem* item() const { return item_; }
    [[nodiscard]] QVariantMap overrides() const { return overrides_; }
    void setOverrides(const QVariantMap& o);
    /// Re-read the inherited form name here and below (a FormScope or parent changed).
    void propagateFormName();

    /// `useTriggerAction`: run `action` (a plan/config ValueHandle, a legacy `{ type, params }`
    /// object, or nothing to send `label`). `itemContext` adds "Selected item: {...}" (card blocks).
    Q_INVOKABLE void triggerAction(const QString& label, const QVariant& action = QVariant(),
                                   const QVariant& itemContext = QVariant());
    Q_INVOKABLE QObject* stateField(const QString& name, const QVariant& value = QVariant());
    Q_INVOKABLE QVariant getFieldValue(const QString& name) const;
    Q_INVOKABLE void setFieldValue(const QString& componentType, const QString& name, const QVariant& value,
                                   bool save = true);
    /// `useSetDefaultValue`: persists `defaultValue` once streaming ends unless the field has a value.
    Q_INVOKABLE void setDefaultValue(const QString& componentType, const QString& name, const QVariant& existingValue,
                                     const QVariant& defaultValue, bool save = false);
    /// The same, for an explicit form name (EditableTable uses its own name as its form).
    Q_INVOKABLE QVariant getFormFieldValue(const QString& formName, const QString& name) const;
    Q_INVOKABLE void setFormFieldValue(const QString& formName, const QString& componentType, const QString& name,
                                       const QVariant& value, bool save = true);
    Q_INVOKABLE void triggerFormAction(const QString& label, const QString& formName,
                                       const QVariant& action = QVariant());
    /// The store value of a `$variable`, unwrapped.
    Q_INVOKABLE QVariant stateValue(const QString& name) const;

signals:
    void nodeChanged();
    void formNameChanged();
    void isStreamingChanged();
    void isQueryLoadingChanged();
    void itemChanged();
    void overridesChanged();

protected:
    void itemChange(ItemChange change, const ItemChangeData& value) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    void rebuild();
    void rebuildNow();
    void destroyItem();
    void syncImplicitSize();
    OpenUIRenderNode* parentView() const;
    void attachRenderer();

    QPointer<OpenUINode> node_;
    QPointer<QQuickItem> item_;
    QString itemType_;
    QVariantMap overrides_;
    QString formName_;
    bool formNameSet_ = false;
    QPointer<OpenUIRenderer> renderer_;
    QMetaObject::Connection streamingConn_, loadingConn_;
};
