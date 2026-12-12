// SPDX-License-Identifier: MIT
#include "openui/qt/renderer.h"

#include <QElapsedTimer>
#include <QJSEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QSet>
#include <QTimer>
#include <climits>
#include <stdexcept>
#include <unordered_map>

#include "openui/edit.hpp"
#include "openui/errors.hpp"
#include "openui/js.hpp"
#include "openui/json.hpp"
#include "openui/message.hpp"
#include "openui/qt/bridge.h"
#include "openui/qt/tools.h"

using namespace openui;
using openui::qt::fromVariant;
using openui::qt::toVariant;

namespace {

QString qs(const std::string& s) {
    return QString::fromStdString(s);
}
std::optional<std::string> optForm(const QString& f) {
    return f.isEmpty() ? std::nullopt : std::optional<std::string>(f.toStdString());
}

/// A QVariant from QML that may hold a ValueHandle, a QJSValue or plain data, as a core value.
Value actionValue(const QVariant& v) {
    if (auto* obj = v.value<QObject*>()) {
        if (auto* h = qobject_cast<OpenUIValueHandle*>(obj)) return h->value();
        return Value();
    }
    if (v.metaType() == QMetaType::fromType<QJSValue>()) {
        const QJSValue j = v.value<QJSValue>();
        if (j.isQObject()) {
            if (auto* h = qobject_cast<OpenUIValueHandle*>(j.toQObject())) return h->value();
            return Value();
        }
    }
    return fromVariant(v);
}

/// card blocks' `withItemContext` (react-ui genui-lib/cardActionUtils.ts).
// JSON.stringify for the context text sent with an action: throws past json::kMaxSharedText (an
// action plan prints its expressions, which share parts), so the action is not sent, as when
// lang-core's JSON.stringify throws in the click handler (D16).
std::string contextJson(const Value& v) {
    if (!json::printsWithin(v, json::kMaxSharedText))
        throw std::length_error("the item context is more than 16 MiB as JSON");
    return json::stringify(v);
}

Value withItemContext(const Value& action, const Value& ctxIn) {
    Object ctx;
    if (ctxIn.isObject())
        for (const auto& [k, v] : ctxIn.asObject().entries())
            if (!v.isUndefined()) ctx.set(k, v);
    if (action.isNullish()) {
        Object o;
        o.set("type", "continue_conversation");
        o.set("params", makeObject(ctx));
        return makeObject(std::move(o));
    }
    if (action.isPlan()) {
        if (ctx.empty()) return action;
        const std::string suffix = "Selected item: " + contextJson(makeObject(ctx));
        ActionPlan plan;
        for (const auto& st : action.asPlan().steps) {
            if (st->type != ActionStep::Type::ContinueConversation) {
                plan.steps.push_back(st);
                continue;
            }
            ActionStep copy = *st;
            if (copy.context.isNullish())
                copy.context = suffix;
            else
                copy.context =
                    (copy.context.isString() ? copy.context.asString() : contextJson(copy.context)) + "\n" + suffix;
            plan.steps.push_back(std::make_shared<const ActionStep>(std::move(copy)));
        }
        return Value(std::make_shared<const ActionPlan>(std::move(plan)));
    }
    if (!action.isObject()) return action;
    const Object& a = action.asObject();
    Object params = a.get("params").isObject() ? a.get("params").asObject() : Object{};
    if (!a.get("url").isUndefined()) params.set("url", a.get("url"));
    if (js::truthy(a.get("context"))) params.set("context", a.get("context"));
    for (const auto& [k, v] : ctx.entries()) params.set(k, v);
    Object out;
    out.set("type", a.get("type").isNullish() ? Value("continue_conversation") : a.get("type"));
    out.set("params", makeObject(std::move(params)));
    return makeObject(std::move(out));
}

}  // namespace

// ─── StateField ───

OpenUIStateField::OpenUIStateField(OpenUIRenderer* renderer, OpenUIRenderNode* view, QString name,
                                   QVariant bindingValue)
    : renderer_(renderer), view_(view), name_(std::move(name)), binding_(std::move(bindingValue)) {
    QObject* obj = binding_.metaType() == QMetaType::fromType<QJSValue>() ? binding_.value<QJSValue>().toQObject()
                                                                          : binding_.value<QObject*>();
    if (auto* h = qobject_cast<OpenUIValueHandle*>(obj)) handle_ = h;
    reactive_ = handle_ && handle_->value().isBinding();
    refresh();
    if (renderer_) connect(renderer_, &OpenUIRenderer::stateChanged, this, &OpenUIStateField::refresh);
    if (handle_) connect(handle_, &OpenUIValueHandle::changed, this, &OpenUIStateField::refresh);
    if (view_) connect(view_, &OpenUIRenderNode::formNameChanged, this, &OpenUIStateField::refresh);
}

QString OpenUIStateField::formName() const {
    return view_ ? view_->formName() : QString();
}

void OpenUIStateField::refresh() {
    QVariant next;
    if (renderer_ && !renderer_->isTearingDown() && renderer_->runtime()) {
        if (reactive_) {
            next = toVariant(renderer_->runtime()->store().get(handle_->value().asBinding().target));
        } else {
            next = renderer_->getFieldValue(formName(), name_);
            if (!next.isValid() || next.isNull()) next = handle_ ? toVariant(handle_->value()) : binding_;
        }
    }
    if (next == value_ && next.metaType() == value_.metaType()) return;
    value_ = next;
    emit valueChanged();
}

void OpenUIStateField::setValue(const QVariant& value) {
    if (!renderer_ || !renderer_->runtime()) return;
    try {
        StateField f = renderer_->runtime()->resolveStateField(
            name_.toStdString(), handle_ ? handle_->value() : fromVariant(binding_), optForm(formName()));
        f.setValue(fromVariant(value));
    } catch (const std::exception& e) {
        qWarning("openui: stateField %s: %s", qPrintable(name_), e.what());
    }
    refresh();
}

// ─── FormValidation ───

OpenUIFormValidation::OpenUIFormValidation(OpenUIRenderer* renderer, QString formName)
    : QObject(renderer), renderer_(renderer), formName_(std::move(formName)) {
    validator_.onChange = [this] { emit errorsChanged(); };
}

namespace {
std::vector<ParsedRule> rulesOf(const QVariant& rules) {
    const Value v = fromVariant(rules);
    return v.isArray() ? parseRules(v) : parseStructuredRules(v);
}
}  // namespace

QVariantMap OpenUIFormValidation::errors() const {
    QVariantMap out;
    for (const auto& [name, error] : validator_.errors())
        if (error) out.insert(qs(name), qs(*error));
    return out;
}

QString OpenUIFormValidation::fieldError(const QString& name) const {
    auto e = validator_.fieldError(name.toStdString());
    return e ? qs(*e) : QString();
}

bool OpenUIFormValidation::validateField(const QString& name, const QVariant& value, const QVariant& rules) {
    return validator_.validateField(name.toStdString(), fromVariant(value), rulesOf(rules));
}

void OpenUIFormValidation::registerField(const QString& name, const QVariant& rules, const QJSValue& getValue) {
    QPointer<OpenUIRenderer> r = renderer_;
    const QString form = formName_;
    QJSValue getter = getValue;
    validator_.registerField(name.toStdString(), rulesOf(rules), [r, form, name, getter]() mutable -> Value {
        if (getter.isCallable()) return openui::qt::fromJSValue(getter.call());
        return r ? fromVariant(r->getFieldValue(form, name)) : Value();
    });
}

void OpenUIFormValidation::unregisterField(const QString& name) {
    validator_.unregisterField(name.toStdString());
}
bool OpenUIFormValidation::validateForm() {
    return validator_.validateForm();
}
void OpenUIFormValidation::clearFieldError(const QString& name) {
    validator_.clearFieldError(name.toStdString());
}
bool OpenUIFormValidation::hasRules(const QVariant& rules) const {
    return !rulesOf(rules).empty();
}

// ─── Renderer ───

OpenUIRenderer::OpenUIRenderer(QQuickItem* parent) : QQuickItem(parent) {
    scheduler_ = std::make_shared<openui::qt::QtScheduler>(this);
    content_ = new OpenUIRenderNode(this);
    connect(content_, &QQuickItem::implicitHeightChanged, this, [this] {
        setImplicitHeight(content_->implicitHeight());
        emit contentHeightChanged();
    });
    connect(content_, &QQuickItem::implicitWidthChanged, this, [this] { setImplicitWidth(content_->implicitWidth()); });
}

OpenUIRenderer::~OpenUIRenderer() {
    // Order matters: delegates (and their StateFields and form registrations) read the runtime
    // while they are destroyed, so they go first, while the runtime is still alive.
    *alive_ = false;
    tearingDown_ = true;
    if (loaderItem_) delete loaderItem_.data();
    if (content_) {
        content_->setNode(nullptr);
        delete content_;
        content_ = nullptr;
    }
    if (runtime_) runtime_->unmount();
    runtime_.reset();
}

void OpenUIRenderer::componentComplete() {
    QQuickItem::componentComplete();
    complete_ = true;
    rebuildRuntime();
    scheduleRender();
}

void OpenUIRenderer::geometryChange(const QRectF& g, const QRectF& old) {
    QQuickItem::geometryChange(g, old);
    layoutContent();
}

void OpenUIRenderer::layoutContent() {
    if (!content_) return;
    content_->setWidth(width());
    content_->setHeight(content_->implicitHeight());
}

qreal OpenUIRenderer::contentHeight() const {
    return content_ ? content_->implicitHeight() : 0;
}

void OpenUIRenderer::setLibrary(OpenUILibrary* lib) {
    if (lib == library_) return;
    if (library_) disconnect(library_, nullptr, this, nullptr);
    library_ = lib;
    if (library_)
        connect(library_, &OpenUILibrary::changed, this, [this] {
            rebuildRuntime();
            scheduleRender();
        });
    emit libraryChanged();
    rebuildRuntime();
    scheduleRender();
}

void OpenUIRenderer::setResponse(const QString& r) {
    if (r == response_) return;
    response_ = r;
    emit responseChanged();
    scheduleRender();
}

void OpenUIRenderer::setIsStreaming(bool s) {
    if (s == streaming_) return;
    streaming_ = s;
    emit isStreamingChanged();
    scheduleRender();
}

void OpenUIRenderer::setInitialState(const QVariant& s) {
    initialState_ = s;
    initialStateValue_ = fromVariant(s);
    emit initialStateChanged();
    scheduleRender();
}

void OpenUIRenderer::setToolProvider(const QJSValue& p) {
    toolProviderValue_ = p;
    toolProvider_.clear();
    if (p.isQObject()) {
        toolProvider_ = qobject_cast<OpenUIToolProvider*>(p.toQObject());
    } else if (p.isObject() && !p.isCallable()) {
        if (!ownedTools_) ownedTools_ = new OpenUIFunctionTools(this);
        ownedTools_->setTools(p);
        toolProvider_ = ownedTools_;
    }
    emit toolProviderChanged();
    scheduleRender();
}

std::shared_ptr<ToolProvider> OpenUIRenderer::currentProvider() const {
    return toolProvider_ ? toolProvider_->provider() : nullptr;
}

void OpenUIRenderer::setPreviousProgram(const QString& p) {
    if (p == previousProgram_) return;
    previousProgram_ = p;
    emit previousProgramChanged();
    scheduleRender();
}

void OpenUIRenderer::setMaxTextLength(int n) {
    if (n == maxTextLength_) return;
    maxTextLength_ = n;
    emit maxTextLengthChanged();
}

void OpenUIRenderer::setMaxNodes(int n) {
    if (n == maxNodes_) return;
    maxNodes_ = n;
    emit maxNodesChanged();
    scheduleRender();
}

void OpenUIRenderer::setQueryLoader(QQmlComponent* c) {
    if (c == queryLoader_) return;
    queryLoader_ = c;
    if (loaderItem_) loaderItem_->deleteLater();
    emit queryLoaderChanged();
    updateLoader();
}

QVariantMap OpenUIRenderer::state() const {
    if (!runtime_) return {};
    return toVariant(const_cast<RendererRuntime&>(*runtime_).store().snapshot()).toMap();
}

void OpenUIRenderer::rebuildRuntime() {
    if (!complete_) return;
    // Drop the old tree: a new library means new delegates.
    if (runtime_) runtime_->unmount();
    runtime_.reset();
    mounted_ = false;
    content_->setNode(nullptr);
    for (auto& n : nodes_)
        if (n) n->deleteLater();
    for (auto& l : lists_)
        if (l) l->deleteLater();
    for (auto& h : handles_)
        if (h) h->deleteLater();
    nodes_.clear();
    lists_.clear();
    handles_.clear();
    for (auto& v : validations_)
        if (v) v->deleteLater();
    validations_.clear();
    if (rootNode_) {
        rootNode_ = nullptr;
        emit rootNodeChanged();
    }
    if (!library_) return;
    RendererOptions o;
    o.library = library_->runtimeLibrary();
    o.scheduler = scheduler_;
    QPointer<OpenUIRenderer> self = this;
    o.initialState = [self]() -> Value { return self ? self->initialStateValue_ : Value(); };
    o.toolProvider = [self]() -> std::shared_ptr<ToolProvider> { return self ? self->currentProvider() : nullptr; };
    o.callbacks = [self] {
        RendererCallbacks cb;
        if (!self) return cb;
        cb.onAction = [self](const ActionEvent& e) {
            if (self) emit self->action(toVariant(e.toValue()).toMap());
        };
        cb.onStateUpdate = [self](const Value& s) {
            if (self) emit self->stateUpdated(toVariant(s).toMap());
        };
        cb.onError = [self](const std::vector<OpenUIError>& errs) {
            if (!self) return;
            self->errors_ = toVariant(errorsToValue(errs)).toList();
            self->correction_ = qs(formatCorrectionMessage(errs));
            emit self->errorsChanged();
        };
        cb.onParseResult = [self](const ParseResultPtr& r) {
            if (!self || !self->isSignalConnected(QMetaMethod::fromSignal(&OpenUIRenderer::parseResult))) return;
            emit self->parseResult(r ? toVariant(toValue(*r)) : QVariant::fromValue(nullptr));
        };
        return cb;
    };
    runtime_ = std::make_unique<RendererRuntime>(std::move(o));
    runtime_->subscribe([self] {
        if (self) self->scheduleRender();
    });
    runtime_->store().subscribe([self] {
        if (!self) return;
        // StateFields refresh on this; delivered after the store write returns.
        QMetaObject::invokeMethod(
            self,
            [self] {
                if (self) emit self->stateChanged();
            },
            Qt::QueuedConnection);
    });
}

void OpenUIRenderer::scheduleRender() {
    if (renderPending_ || !complete_) return;
    renderPending_ = true;
    QPointer<OpenUIRenderer> self = this;
    QMetaObject::invokeMethod(
        this,
        [self] {
            if (self && self->renderPending_) self->render();
        },
        Qt::QueuedConnection);
}

void OpenUIRenderer::flush() {
    // Drain the scheduler-free part: a pending render runs now.
    if (renderPending_) render();
}

void OpenUIRenderer::render() {
    renderPending_ = false;
    if (!runtime_ || rendering_) return;
    rendering_ = true;
    try {
        // Edit mode merges the streamed patch onto the previous program.
        std::string program = response_.toStdString();
        if (!previousProgram_.isEmpty()) {
            const ParsedMessage msg = parseMessage(program, streaming_);
            // While a patch streams, only its finished statements are merged: a half-written
            // `root = S…` must not replace the finished root.
            program = mergeStatements(previousProgram_.toStdString(),
                                      streaming_ ? completeStatements(msg.content) : msg.content);
        }
        const QString p = qs(program);
        if (p != program_) {
            program_ = p;
            emit programChanged();
        }
        // OPENUI_TRACE_RENDER=1 logs where each render's time goes.
        static const bool trace = qEnvironmentVariableIsSet("OPENUI_TRACE_RENDER");
        QElapsedTimer timer;
        timer.start();
        runtime_->render(&program, streaming_);
        if (!mounted_) {
            mounted_ = true;
            runtime_->mount();
        } else {
            runtime_->commit();
        }
        const RendererTree& tree = runtime_->render(&program, streaming_);
        const qint64 coreNs = timer.nsecsElapsed();
        reconcile(tree);
        if (trace)
            qInfo("openui: render %d bytes%s: core %.2f ms, reconcile %.2f ms, %lld nodes", int(program.size()),
                  streaming_ ? " (streaming)" : "", coreNs / 1e6, (timer.nsecsElapsed() - coreNs) / 1e6,
                  static_cast<long long>(nodes_.size()));
        const bool b = runtime_->isStreaming();
        if (b != blocked_) {
            blocked_ = b;
            emit blockedChanged();
        }
        if (tree.isQueryLoading != queryLoading_) {
            queryLoading_ = tree.isQueryLoading;
            emit isQueryLoadingChanged();
            updateLoader();
        }
    } catch (const std::exception& e) {
        qWarning("openui: render failed: %s", e.what());
    }
    rendering_ = false;
    emit rendered();
}

void OpenUIRenderer::updateLoader() {
    if (!queryLoader_) return;
    if (queryLoading_ && !loaderItem_) {
        QObject* o = queryLoader_->create(qmlContext(this));
        loaderItem_ = qobject_cast<QQuickItem*>(o);
        if (loaderItem_) {
            loaderItem_->setParentItem(this);
            loaderItem_->setZ(1);
        } else if (o) {
            o->deleteLater();
        }
    }
    if (loaderItem_) loaderItem_->setVisible(queryLoading_);
}

void OpenUIRenderer::retry() {
    if (runtime_) runtime_->retry();
}

void OpenUIRenderer::reset() {
    rebuildRuntime();
    scheduleRender();
}

QVariant OpenUIRenderer::parseResultValue() const {
    if (!runtime_ || !runtime_->parseResult()) return {};
    return toVariant(toValue(*runtime_->parseResult()));
}

OpenUINode* OpenUIRenderer::nodeByKey(const QString& key) const {
    return nodes_.value(key);
}

QQuickItem* OpenUIRenderer::itemForKey(const QString& key) const {
    OpenUINode* n = nodes_.value(key);
    OpenUIRenderNode* v = n ? views_.value(n) : nullptr;
    return v ? v->item() : nullptr;
}

QStringList OpenUIRenderer::nodeKeys() const {
    QStringList out = nodes_.keys();
    out.sort();
    return out;
}

// ── reconciliation ──

struct OpenUIRenderer::Reconciler {
    OpenUIRenderer* r;
    QSet<QString> seenNodes, seenLists, seenHandles;
    QSet<OpenUINode*> changedNodes;
    bool structureChanged = false;
    int budget = 0;
    bool overflow = false;

    OpenUINode* element(const QString& key, const ElementPtr& el, OpenUINode* parent) {
        // A shared element is one node per place it appears: fan-out multiplies them.
        if (budget-- <= 0) {
            overflow = true;
            return nullptr;
        }
        seenNodes.insert(key);
        const QString type = qs(el->typeName);
        OpenUINode* node = r->nodes_.value(key);
        if (node && node->typeName() != type) {
            node->deleteLater();
            node = nullptr;
        }
        if (!node) {
            node = new OpenUINode(key, type, r, r);
            QQmlEngine::setObjectOwnership(node, QQmlEngine::CppOwnership);
            r->nodes_.insert(key, node);
            structureChanged = true;
        }
        node->setParentNode(parent);
        node->setStatementId(el->statementId ? qs(*el->statementId) : QString());
        node->setPartial(el->partial);
        const bool same = node->element() == el;
        node->setElement(el);
        bool changed = false;
        QSet<QString> keep;
        for (const auto& [k, v] : el->props.entries()) {
            const QString name = qs(k);
            keep.insert(name);
            const QVariant converted = value(key + QLatin1Char('.') + name, v, node);
            if (node->setProp(name, converted, v)) changed = true;
        }
        if (!same) node->retainProps(keep);
        if (changed) {
            node->bumpRevision();
            changedNodes.insert(node);
        }
        return node;
    }

    QVariant value(const QString& key, const Value& v, OpenUINode* owner) {
        if (v.isElement()) return QVariant::fromValue<QObject*>(element(key, v.elementPtr(), owner));
        if (v.isPlan() || v.isBinding()) {
            seenHandles.insert(key);
            OpenUIValueHandle* h = r->handles_.value(key);
            if (!h) {
                h = new OpenUIValueHandle(r);
                QQmlEngine::setObjectOwnership(h, QQmlEngine::CppOwnership);
                r->handles_.insert(key, h);
            }
            h->setValue(v);
            return QVariant::fromValue<QObject*>(h);
        }
        if (v.isArray()) {
            const Array& a = v.asArray();
            const bool hasElements = std::any_of(a.begin(), a.end(), [](const Value& x) { return x.isElement(); });
            if (!hasElements) {
                QVariantList out;
                for (std::size_t i = 0; i < a.size(); ++i)
                    out.push_back(value(key + QStringLiteral("[%1]").arg(i), a[i], owner));
                return out;
            }
            seenLists.insert(key);
            OpenUINodeList* list = r->lists_.value(key);
            if (!list) {
                list = new OpenUINodeList(r);
                QQmlEngine::setObjectOwnership(list, QQmlEngine::CppOwnership);
                r->lists_.insert(key, list);
            }
            std::vector<OpenUINodeList::Item> items;
            QHash<QString, int> used;
            for (std::size_t i = 0; i < a.size(); ++i) {
                QString itemKey;
                const Value& x = a[i];
                if (x.isElement() && x.asElement().statementId) {
                    const QString sid = qs(*x.asElement().statementId);
                    const int n = used[sid]++;
                    itemKey = key + QStringLiteral("[#") + sid + (n ? QStringLiteral("~%1").arg(n) : QString()) +
                              QLatin1Char(']');
                } else {
                    itemKey = key + QStringLiteral("[%1]").arg(i);
                }
                OpenUINodeList::Item item;
                item.key = itemKey;
                if (x.isElement())
                    item.node = element(itemKey, x.elementPtr(), owner);
                else
                    item.value = value(itemKey, x, owner);
                items.push_back(std::move(item));
            }
            list->setItems(std::move(items));
            return QVariant::fromValue<QObject*>(list);
        }
        if (v.isObject()) {
            QVariantMap out;
            for (const auto& [k, x] : v.asObject().entries())
                if (!x.isUndefined()) out.insert(qs(k), value(key + QLatin1Char('.') + qs(k), x, owner));
            return out;
        }
        if (v.isString() && r->maxTextLength_ > 0) {
            QString text = qs(v.asString());
            if (text.size() > r->maxTextLength_) {
                // Not inside a surrogate pair.
                qsizetype cut = r->maxTextLength_;
                if (text.at(cut - 1).isHighSurrogate()) --cut;
                text.truncate(cut);
                text += QChar(0x2026);
            }
            return text;
        }
        return toVariant(v);
    }
};

void OpenUIRenderer::reconcile(const RendererTree& tree) {
    Reconciler rec{this, {}, {}, {}, {}, false, maxNodes_ > 0 ? maxNodes_ : INT_MAX, false};
    OpenUINode* root = tree.root ? rec.element(QStringLiteral("root"), tree.root, nullptr) : nullptr;
    // A change shows in every ancestor's deepRevision, once per reconcile.
    QSet<OpenUINode*> bumped;
    for (OpenUINode* changed : std::as_const(rec.changedNodes))
        for (OpenUINode* n = changed; n && !bumped.contains(n); n = n->parentNode()) {
            bumped.insert(n);
            n->bumpDeepRevision();
        }
    // Release what this tree no longer has. Lists first: their rows hold nodes.
    for (auto it = lists_.begin(); it != lists_.end();) {
        if (!rec.seenLists.contains(it.key())) {
            if (it.value()) it.value()->deleteLater();
            it = lists_.erase(it);
        } else {
            ++it;
        }
    }
    bool removed = false;
    for (auto it = nodes_.begin(); it != nodes_.end();) {
        if (!rec.seenNodes.contains(it.key()) || !it.value()) {
            if (it.value()) it.value()->deleteLater();
            it = nodes_.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    for (auto it = handles_.begin(); it != handles_.end();) {
        if (!rec.seenHandles.contains(it.key())) {
            if (it.value()) it.value()->deleteLater();
            it = handles_.erase(it);
        } else {
            ++it;
        }
    }
    if (root != rootNode_) {
        rootNode_ = root;
        content_->setNode(root);
        emit rootNodeChanged();
    }
    if (rec.structureChanged || removed) emit nodeCountChanged();
    if (rec.overflow)
        reportRenderError(this, QStringLiteral("Renderer"),
                          QStringLiteral("the tree has more than %1 elements; the rest is not shown").arg(maxNodes_));
    else
        clearRenderError(this);
    layoutContent();
}

// ── view API ──

OpenUIFormValidation* OpenUIRenderer::formValidation(const QString& formName) {
    if (formName.isEmpty()) return nullptr;
    auto it = validations_.find(formName);
    if (it != validations_.end() && it.value()) return it.value();
    auto* v = new OpenUIFormValidation(this, formName);
    QQmlEngine::setObjectOwnership(v, QQmlEngine::CppOwnership);
    validations_.insert(formName, v);
    return v;
}

void OpenUIRenderer::triggerAction(const QString& label, const QString& formName, const QVariant& action,
                                   const QVariant& itemContext) {
    if (!runtime_) return;
    try {
        Value a = actionValue(action);
        if (itemContext.isValid() && !itemContext.isNull()) a = withItemContext(a, fromVariant(itemContext));
        runtime_->triggerAction(label.toStdString(), optForm(formName), a);
    } catch (const std::exception& e) {
        qWarning("openui: action failed: %s", e.what());
    }
}

QVariant OpenUIRenderer::getFieldValue(const QString& formName, const QString& name) const {
    if (!runtime_ || tearingDown_) return {};
    return toVariant(runtime_->getFieldValue(optForm(formName), name.toStdString()));
}

void OpenUIRenderer::setFieldValue(const QString& formName, const QString& componentType, const QString& name,
                                   const QVariant& value, bool save) {
    if (!runtime_) return;
    try {
        runtime_->setFieldValue(optForm(formName), componentType.isEmpty() ? std::nullopt : optForm(componentType),
                                name.toStdString(), fromVariant(value), save);
    } catch (const std::exception& e) {
        qWarning("openui: setFieldValue: %s", e.what());
    }
}

void OpenUIRenderer::setDefaultValue(const QString& formName, const QString& componentType, const QString& name,
                                     const QVariant& existingValue, const QVariant& defaultValue, bool save) {
    if (!runtime_) return;
    DefaultValueRequest r;
    r.formName = optForm(formName);
    if (!componentType.isEmpty()) r.componentType = componentType.toStdString();
    r.name = name.toStdString();
    r.existingValue = fromVariant(existingValue);
    r.defaultValue = fromVariant(defaultValue);
    r.shouldTriggerSaveCallback = save;
    try {
        runtime_->applyDefault(r);
    } catch (const std::exception& e) {
        qWarning("openui: setDefaultValue: %s", e.what());
    }
}

void OpenUIRenderer::registerRenderNode(OpenUINode* node, OpenUIRenderNode* view) {
    if (node) views_.insert(node, view);
}

void OpenUIRenderer::unregisterRenderNode(OpenUINode* node, OpenUIRenderNode* view) {
    if (node && views_.value(node) == view) views_.remove(node);
}

OpenUIRenderNode* OpenUIRenderer::renderNodeFor(OpenUINode* node) const {
    return node ? views_.value(node) : nullptr;
}

void OpenUIRenderer::reportRenderError(const void* owner, const QString& component, const QString& message) {
    if (runtime_) runtime_->setRenderError(owner, RenderFailure{component.toStdString(), message.toStdString()});
}

void OpenUIRenderer::clearRenderError(const void* owner) {
    if (runtime_) runtime_->setRenderError(owner, std::nullopt);
}

QQmlComponent* OpenUIRenderer::delegateFor(const QString& typeName) {
    QQmlEngine* engine = qmlEngine(this);
    return library_ && engine ? library_->delegateFor(typeName, engine) : nullptr;
}

// ─── RenderNode ───

OpenUIRenderNode::OpenUIRenderNode(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, false);
}

OpenUIRenderNode::~OpenUIRenderNode() {
    if (renderer_) {
        renderer_->unregisterRenderNode(node_, this);
        renderer_->clearRenderError(this);
    }
}

OpenUIRenderer* OpenUIRenderNode::renderer() const {
    if (renderer_) return renderer_;
    if (node_) return node_->renderer();
    for (QQuickItem* p = parentItem(); p; p = p->parentItem())
        if (auto* r = qobject_cast<OpenUIRenderer*>(p)) return r;
    return nullptr;
}

void OpenUIRenderNode::attachRenderer() {
    OpenUIRenderer* r = renderer();
    if (r == renderer_) return;
    if (renderer_) {
        disconnect(streamingConn_);
        disconnect(loadingConn_);
    }
    renderer_ = r;
    if (renderer_) {
        streamingConn_ =
            connect(renderer_, &OpenUIRenderer::blockedChanged, this, &OpenUIRenderNode::isStreamingChanged);
        loadingConn_ =
            connect(renderer_, &OpenUIRenderer::isQueryLoadingChanged, this, &OpenUIRenderNode::isQueryLoadingChanged);
    }
    emit isStreamingChanged();
    emit isQueryLoadingChanged();
}

void OpenUIRenderNode::setNode(OpenUINode* node) {
    if (node == node_) return;
    if (renderer_) renderer_->unregisterRenderNode(node_, this);
    node_ = node;
    attachRenderer();
    if (renderer_) renderer_->registerRenderNode(node_, this);
    emit nodeChanged();
    rebuild();
}

void OpenUIRenderNode::destroyItem() {
    if (!item_) return;
    QQuickItem* old = item_;
    item_ = nullptr;
    itemType_.clear();
    old->setParentItem(nullptr);
    old->deleteLater();
    emit itemChanged();
}

namespace {
// QQmlComponent cannot begin creating while it is already creating (a Stack inside a Stack).
// Delegates created while another is being created are queued and built, still synchronously,
// once the outer one completes.
int creationDepth = 0;
QList<QPointer<OpenUIRenderNode>> pendingRebuilds;
}  // namespace

void OpenUIRenderNode::rebuild() {
    if (creationDepth > 0) {
        if (!pendingRebuilds.contains(this)) pendingRebuilds.append(this);
        return;
    }
    ++creationDepth;
    rebuildNow();
    --creationDepth;
    if (creationDepth == 0) {
        while (!pendingRebuilds.isEmpty()) {
            QPointer<OpenUIRenderNode> next = pendingRebuilds.takeFirst();
            if (!next) continue;
            ++creationDepth;
            next->rebuildNow();
            --creationDepth;
        }
    }
}

void OpenUIRenderNode::rebuildNow() {
    if (!node_) {
        destroyItem();
        setImplicitSize(0, 0);
        return;
    }
    // Same component type: the delegate stays and its bindings follow the node's props.
    if (item_ && itemType_ == node_->typeName()) return;
    destroyItem();
    OpenUIRenderer* r = renderer();
    if (!r) return;
    QQmlComponent* comp = r->delegateFor(node_->typeName());
    if (!comp) {
        setImplicitSize(0, 0);
        return;
    }
    if (comp->isError()) {
        r->reportRenderError(this, node_->typeName(), comp->errorString().trimmed());
        return;
    }
    QQmlContext* ctx = comp->creationContext() ? comp->creationContext() : qmlContext(this);
    if (!ctx) ctx = qmlEngine(r) ? qmlEngine(r)->rootContext() : nullptr;
    if (!ctx) return;
    QObject* obj = comp->beginCreate(ctx);
    auto* item = qobject_cast<QQuickItem*>(obj);
    if (!item) {
        if (obj) {
            comp->completeCreate();
            obj->deleteLater();
        }
        r->reportRenderError(
            this, node_->typeName(),
            comp->isError() ? comp->errorString().trimmed() : QStringLiteral("delegate is not an Item"));
        return;
    }
    QQmlEngine::setObjectOwnership(item, QQmlEngine::CppOwnership);
    item->setParent(this);  // owned by its RenderNode: destroyed with it, never leaked
    // Initial properties the delegate declares.
    auto setIf = [item](const char* name, const QVariant& v) {
        if (item->metaObject()->indexOfProperty(name) >= 0) item->setProperty(name, v);
    };
    setIf("node", QVariant::fromValue<QObject*>(node_.data()));
    setIf("props", QVariant::fromValue<QObject*>(node_->props()));
    setIf("ui", QVariant::fromValue<QObject*>(this));
    setIf("overrides", overrides_);
    item->setParentItem(this);
    comp->completeCreate();
    item_ = item;
    itemType_ = node_->typeName();
    connect(item, &QQuickItem::implicitWidthChanged, this, &OpenUIRenderNode::syncImplicitSize);
    connect(item, &QQuickItem::implicitHeightChanged, this, &OpenUIRenderNode::syncImplicitSize);
    connect(item, &QQuickItem::visibleChanged, this, &OpenUIRenderNode::syncImplicitSize);
    r->clearRenderError(this);
    syncImplicitSize();
    item->setSize(size());
    emit itemChanged();
}

void OpenUIRenderNode::syncImplicitSize() {
    if (!item_ || !item_->isVisible()) {
        setImplicitSize(0, 0);
        return;
    }
    setImplicitSize(item_->implicitWidth(), item_->implicitHeight());
}

void OpenUIRenderNode::geometryChange(const QRectF& g, const QRectF& old) {
    QQuickItem::geometryChange(g, old);
    if (item_) item_->setSize(g.size());
}

void OpenUIRenderNode::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemParentHasChanged) {
        // Detached (being destroyed, or the renderer tearing down): nothing to inherit or build.
        if (!value.item || (renderer_ && renderer_->isTearingDown())) return;
        attachRenderer();
        propagateFormName();
        if (node_ && !item_) rebuild();
    }
}

OpenUIRenderNode* OpenUIRenderNode::parentView() const {
    for (QQuickItem* p = parentItem(); p; p = p->parentItem())
        if (auto* v = qobject_cast<OpenUIRenderNode*>(p)) return v;
    // Popups reparent their content to the window overlay: follow the element tree instead.
    if (node_ && renderer_)
        for (OpenUINode* n = node_->parentNode(); n; n = n->parentNode())
            if (auto* v = renderer_->renderNodeFor(n); v && v != this) return v;
    return nullptr;
}

QString OpenUIRenderNode::formName() const {
    if (formNameSet_) return formName_;
    for (QQuickItem* p = parentItem(); p; p = p->parentItem()) {
        if (auto* scope = qobject_cast<OpenUIFormScope*>(p)) return scope->name();
        if (auto* v = qobject_cast<OpenUIRenderNode*>(p)) return v->formName();
    }
    const OpenUIRenderNode* p = parentView();
    return p ? p->formName() : QString();
}

void OpenUIFormScope::setName(const QString& n) {
    if (n == name_) return;
    name_ = n;
    emit nameChanged();
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* it) {
        for (QQuickItem* c : it->childItems()) {
            if (auto* v = qobject_cast<OpenUIRenderNode*>(c)) {
                v->propagateFormName();
                continue;
            }
            if (qobject_cast<OpenUIFormScope*>(c)) continue;
            walk(c);
        }
    };
    walk(this);
}

void OpenUIRenderNode::setFormName(const QString& name) {
    if (formNameSet_ && name == formName_) return;
    formName_ = name;
    formNameSet_ = true;
    emit formNameChanged();
    propagateFormName();
}

void OpenUIRenderNode::resetFormName() {
    if (!formNameSet_) return;
    formNameSet_ = false;
    formName_.clear();
    propagateFormName();
}

void OpenUIRenderNode::propagateFormName() {
    if (!formNameSet_) emit formNameChanged();
    // Descendant views that inherit re-read it; a nested FormScope or explicit name stops it.
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* it) {
        for (QQuickItem* c : it->childItems()) {
            if (qobject_cast<OpenUIFormScope*>(c)) continue;
            if (auto* v = qobject_cast<OpenUIRenderNode*>(c)) {
                if (v->formNameSet_) continue;
                emit v->formNameChanged();
            }
            walk(c);
        }
    };
    walk(this);
}

bool OpenUIRenderNode::isStreaming() const {
    OpenUIRenderer* r = renderer();
    return r ? r->blocked() : true;
}

bool OpenUIRenderNode::isQueryLoading() const {
    OpenUIRenderer* r = renderer();
    return r && r->isQueryLoading();
}

OpenUIFormValidation* OpenUIRenderNode::formValidation() const {
    OpenUIRenderer* r = renderer();
    return r && !r->isTearingDown() ? r->formValidation(formName()) : nullptr;
}

void OpenUIRenderNode::setOverrides(const QVariantMap& o) {
    if (o == overrides_) return;
    overrides_ = o;
    if (item_ && item_->metaObject()->indexOfProperty("overrides") >= 0) item_->setProperty("overrides", overrides_);
    emit overridesChanged();
}

QObject* OpenUIRenderNode::formValidationObject() const {
    return formValidation();
}

void OpenUIRenderNode::triggerAction(const QString& label, const QVariant& action, const QVariant& itemContext) {
    if (OpenUIRenderer* r = renderer()) r->triggerAction(label, formName(), action, itemContext);
}

QObject* OpenUIRenderNode::stateField(const QString& name, const QVariant& value) {
    OpenUIRenderer* r = renderer();
    if (!r) return nullptr;
    auto* f = new OpenUIStateField(r, this, name, value);
    QQmlEngine::setObjectOwnership(f, QQmlEngine::JavaScriptOwnership);
    return f;
}

QVariant OpenUIRenderNode::getFieldValue(const QString& name) const {
    OpenUIRenderer* r = renderer();
    return r ? r->getFieldValue(formName(), name) : QVariant();
}

void OpenUIRenderNode::setFieldValue(const QString& componentType, const QString& name, const QVariant& value,
                                     bool save) {
    if (OpenUIRenderer* r = renderer()) r->setFieldValue(formName(), componentType, name, value, save);
}

void OpenUIRenderNode::setDefaultValue(const QString& componentType, const QString& name, const QVariant& existingValue,
                                       const QVariant& defaultValue, bool save) {
    if (OpenUIRenderer* r = renderer())
        r->setDefaultValue(formName(), componentType, name, existingValue, defaultValue, save);
}

QVariant OpenUIRenderNode::getFormFieldValue(const QString& formName, const QString& name) const {
    OpenUIRenderer* r = renderer();
    return r ? r->getFieldValue(formName, name) : QVariant();
}

void OpenUIRenderNode::setFormFieldValue(const QString& formName, const QString& componentType, const QString& name,
                                         const QVariant& value, bool save) {
    if (OpenUIRenderer* r = renderer()) r->setFieldValue(formName, componentType, name, value, save);
}

void OpenUIRenderNode::triggerFormAction(const QString& label, const QString& formName, const QVariant& action) {
    if (OpenUIRenderer* r = renderer()) r->triggerAction(label, formName, action, QVariant());
}

QVariant OpenUIRenderNode::stateValue(const QString& name) const {
    OpenUIRenderer* r = renderer();
    if (!r || !r->runtime()) return {};
    return toVariant(unwrapFieldValue(r->runtime()->store().get(name.toStdString())));
}
