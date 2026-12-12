// SPDX-License-Identifier: MIT
#include "openui/qt/library.h"

#include <QFile>
#include <QJSEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlFile>
#include <QUrl>
#include <map>

#include "openui/json.hpp"
#include "openui/prompt.hpp"
#include "openui/qt/bridge.h"

using namespace openui;
using openui::qt::fromJson;
using openui::qt::fromVariant;
using openui::qt::toJSValue;

namespace {

/// JSON text → Value, keeping key order (empty or invalid text → undefined).
Value orderedJson(const QString& text) {
    if (text.trimmed().isEmpty()) return Value();
    std::string err;
    auto v = json::parse(text.toStdString(), &err);
    if (!v) qWarning("openui: invalid schema JSON: %s", err.c_str());
    return v ? *v : Value();
}

struct NativeComponent {
    QString name, description, group;
    Value props;
    QUrl delegate;
    QStringList bindable;
};
struct NativeFn {
    QString name, description;
    Value params, returns;
    OpenUILibrary::NativeFunction fn;
};
struct NativeAction {
    QString name, description;
    Value params;
};

const Object& objectOf(const Value& v) {
    static const Object empty;
    return v.isObject() ? v.asObject() : empty;
}

std::string str(const QString& s) {
    return s.toStdString();
}

}  // namespace

struct OpenUILibrary::Impl {
    QList<QObject*> definitions;
    std::vector<NativeComponent> nativeComponents;
    std::vector<NativeFn> nativeFunctions;
    std::vector<NativeAction> nativeActions;
    std::optional<QString> root;
    QVariant promptOptions;
    bool promptOptionsSet = false;
    bool complete = true;
    // Loaded dump
    Value dump;
    // Built
    mutable std::shared_ptr<RuntimeLibrary> runtime;
    mutable Value spec;
    mutable bool built = false;
    std::map<std::pair<QQmlEngine*, QString>, QPointer<QQmlComponent>> delegateCache;
};

OpenUILibrary::OpenUILibrary(QObject* parent) : QObject(parent), d_(std::make_unique<Impl>()) {}
OpenUILibrary::~OpenUILibrary() = default;

void OpenUILibrary::componentComplete() {
    d_->complete = true;
    invalidate();
}

void OpenUILibrary::invalidate() {
    d_->built = false;
    d_->runtime.reset();
    for (auto& [k, c] : d_->delegateCache)
        if (c) c->deleteLater();
    d_->delegateCache.clear();
    emit changed();
}

void OpenUILibrary::setSource(const QUrl& url) {
    if (url == source_) return;
    source_ = url;
    d_->dump = Value();
    error_.clear();
    const QString path = QQmlFile::urlToLocalFileOrQrc(url);
    QFile f(path);
    if (!url.isEmpty()) {
        if (!f.open(QIODevice::ReadOnly)) {
            error_ = QStringLiteral("Cannot open library %1").arg(url.toString());
        } else {
            std::string err;
            auto parsed = json::parse(f.readAll().toStdString(), &err);
            if (!parsed)
                error_ = QStringLiteral("Library %1: %2").arg(url.toString(), QString::fromStdString(err));
            else
                d_->dump = *parsed;
        }
        if (!error_.isEmpty()) qWarning("openui: %s", qPrintable(error_));
    }
    invalidate();
}

void OpenUILibrary::setDelegates(const QUrl& url) {
    if (url == delegates_) return;
    delegates_ = url;
    invalidate();
}

void OpenUILibrary::setBase(OpenUILibrary* base) {
    if (base == base_) return;
    if (base_) disconnect(base_, nullptr, this, nullptr);
    base_ = base;
    if (base_) connect(base_, &OpenUILibrary::changed, this, &OpenUILibrary::invalidate);
    invalidate();
}

QString OpenUILibrary::root() const {
    if (d_->root) return *d_->root;
    const Value& r = objectOf(d_->dump).get("root");
    if (r.isString()) return QString::fromStdString(r.asString());
    return base_ ? base_->root() : QString();
}

void OpenUILibrary::setRoot(const QString& root) {
    if (d_->root && *d_->root == root) return;
    d_->root = root;
    invalidate();
}

QVariant OpenUILibrary::promptOptions() const {
    return d_->promptOptionsSet ? d_->promptOptions : openui::qt::toVariant(promptOptionsValue());
}

void OpenUILibrary::setPromptOptions(const QVariant& options) {
    d_->promptOptions = options;
    d_->promptOptionsSet = true;
    invalidate();
}

Value OpenUILibrary::promptOptionsValue() const {
    if (d_->promptOptionsSet) return fromVariant(d_->promptOptions);
    const Value& own = objectOf(d_->dump).get("promptOptions");
    if (!own.isUndefined()) return own;
    return base_ ? base_->promptOptionsValue() : Value();
}

// ── definitions list ──

QQmlListProperty<QObject> OpenUILibrary::definitions() {
    return {this, nullptr, &appendDefinition, &definitionCount, &definitionAt, &clearDefinitions};
}

void OpenUILibrary::appendDefinition(QQmlListProperty<QObject>* list, QObject* o) {
    auto* self = static_cast<OpenUILibrary*>(list->object);
    if (!o) return;
    self->d_->definitions.append(o);
    if (auto* c = qobject_cast<OpenUIComponentDefinition*>(o))
        connect(c, &OpenUIComponentDefinition::changed, self, &OpenUILibrary::invalidate);
    if (auto* f = qobject_cast<OpenUIFunctionDefinition*>(o))
        connect(f, &OpenUIFunctionDefinition::changed, self, &OpenUILibrary::invalidate);
    if (auto* a = qobject_cast<OpenUIActionDefinition*>(o))
        connect(a, &OpenUIActionDefinition::changed, self, &OpenUILibrary::invalidate);
    self->invalidate();
}

qsizetype OpenUILibrary::definitionCount(QQmlListProperty<QObject>* list) {
    return static_cast<OpenUILibrary*>(list->object)->d_->definitions.size();
}

QObject* OpenUILibrary::definitionAt(QQmlListProperty<QObject>* list, qsizetype i) {
    return static_cast<OpenUILibrary*>(list->object)->d_->definitions.value(i);
}

void OpenUILibrary::clearDefinitions(QQmlListProperty<QObject>* list) {
    auto* self = static_cast<OpenUILibrary*>(list->object);
    self->d_->definitions.clear();
    self->invalidate();
}

// ── C++ API ──

void OpenUILibrary::addComponent(const QString& name, const QString& description, const QString& propsSchemaJson,
                                 const QUrl& delegate, const QStringList& bindable, const QString& group) {
    d_->nativeComponents.push_back({name, description, group, orderedJson(propsSchemaJson), delegate, bindable});
    invalidate();
}

void OpenUILibrary::addFunction(const QString& name, const QString& description, const QString& paramsSchemaJson,
                                const QString& returnsSchemaJson, NativeFunction fn) {
    d_->nativeFunctions.push_back(
        {name, description, orderedJson(paramsSchemaJson), orderedJson(returnsSchemaJson), std::move(fn)});
    invalidate();
}

void OpenUILibrary::addAction(const QString& name, const QString& description, const QString& paramsSchemaJson) {
    d_->nativeActions.push_back({name, description, orderedJson(paramsSchemaJson)});
    invalidate();
}

// ── building ──

namespace {

/// Adds a component to the schema and the spec.
void putComponent(Object& schema, Object& spec, const std::string& name, const std::string& description, Value props,
                  const std::vector<std::string>& bindable, const std::string& signature, const std::string& group) {
    Object def = objectOf(props);
    if (!def.has("type")) def.set("type", "object");
    if (!description.empty()) def.set("description", description);
    Object defs = objectOf(schema.get("$defs"));
    defs.set(name, makeObject(def));
    schema.set("$defs", makeObject(std::move(defs)));
    Object properties = objectOf(schema.get("properties"));
    Object ref;
    ref.set("$ref", "#/$defs/" + name);
    properties.set(name, makeObject(std::move(ref)));
    schema.set("properties", makeObject(std::move(properties)));

    Object components = objectOf(spec.get("components"));
    Object c;
    c.set("signature", signature.empty() ? signatureFromSchema(name, makeObject(def), bindable) : signature);
    c.set("description", description);
    components.set(name, makeObject(std::move(c)));
    spec.set("components", makeObject(std::move(components)));

    // List it once, under its group.
    const std::string g = group.empty() ? "Custom" : group;
    Array groups = spec.get("componentGroups").isArray() ? spec.get("componentGroups").asArray() : Array{};
    for (auto& gv : groups) {
        if (!gv.isObject()) continue;
        Object go = gv.asObject();
        Array names = go.get("components").isArray() ? go.get("components").asArray() : Array{};
        names.erase(std::remove_if(names.begin(), names.end(),
                                   [&](const Value& n) { return n.isString() && n.asString() == name; }),
                    names.end());
        go.set("components", makeArray(std::move(names)));
        gv = makeObject(std::move(go));
    }
    bool placed = false;
    for (auto& gv : groups) {
        if (!gv.isObject() || !gv.asObject().get("name").isString() || gv.asObject().get("name").asString() != g)
            continue;
        Object go = gv.asObject();
        Array names = go.get("components").asArray();
        names.emplace_back(name);
        go.set("components", makeArray(std::move(names)));
        gv = makeObject(std::move(go));
        placed = true;
    }
    if (!placed && spec.get("componentGroups").isArray()) {
        Object go;
        go.set("name", g);
        go.set("components", makeArray({Value(name)}));
        groups.push_back(makeObject(std::move(go)));
    }
    if (spec.get("componentGroups").isArray()) spec.set("componentGroups", makeArray(std::move(groups)));
}

void putCall(Object& schema, Object& spec, const char* kind, const std::string& name, const std::string& description,
             const Value& params, const Value& returns) {
    Object entries = objectOf(schema.get(kind));
    Object e;
    e.set("description", description);
    Object p = objectOf(params);
    if (!p.has("type")) p.set("type", "object");
    e.set("params", makeObject(p));
    if (!returns.isNullish()) e.set("returns", returns);
    entries.set(name, makeObject(std::move(e)));
    schema.set(kind, makeObject(std::move(entries)));
    Object specEntries = objectOf(spec.get(kind));
    Object s;
    s.set("signature", callSignatureFromSchema(name, makeObject(p), returns));
    s.set("description", description);
    specEntries.set(name, makeObject(std::move(s)));
    spec.set(kind, makeObject(std::move(specEntries)));
}

}  // namespace

std::shared_ptr<const RuntimeLibrary> OpenUILibrary::runtimeLibrary() const {
    if (d_->built && d_->runtime) return d_->runtime;
    // Start from the base, then this library's dump, then its definitions.
    Object schema, spec;
    FunctionMap functions;
    std::map<std::string, std::set<std::string>> bindable;
    if (base_) {
        auto b = base_->runtimeLibrary();
        schema = objectOf(b->schema);
        spec = objectOf(base_->spec());
        functions = b->functions;
        bindable = b->bindable;
    }
    if (d_->dump.isObject()) {
        const Object& dump = d_->dump.asObject();
        if (dump.get("schema").isObject())
            for (const auto& [k, v] : dump.get("schema").asObject().entries()) {
                if ((k == "$defs" || k == "properties") && schema.get(k).isObject() && v.isObject()) {
                    Object merged = schema.get(k).asObject();
                    for (const auto& [n, def] : v.asObject().entries()) merged.set(n, def);
                    schema.set(k, makeObject(std::move(merged)));
                } else {
                    schema.set(k, v);
                }
            }
        if (dump.get("spec").isObject())
            for (const auto& [k, v] : dump.get("spec").asObject().entries()) {
                if (k == "schema") continue;
                spec.set(k, v);
            }
        auto fromDump = RuntimeLibrary::fromJson(d_->dump);
        for (const auto& [c, props] : fromDump->bindable) bindable[c] = props;
    }
    if (!schema.has("$defs")) schema.set("$defs", makeObject({}));
    if (!schema.has("properties")) schema.set("properties", makeObject({}));
    if (!spec.has("components")) spec.set("components", makeObject({}));
    if (!spec.has("componentGroups") && (!d_->definitions.isEmpty() || !d_->nativeComponents.empty()) &&
        !objectOf(spec.get("components")).empty())
        spec.set("componentGroups", makeArray({}));

    for (const auto& c : d_->nativeComponents) {
        std::vector<std::string> b;
        for (const auto& p : c.bindable) b.push_back(str(p));
        putComponent(schema, spec, str(c.name), str(c.description), c.props, b, {}, str(c.group));
        bindable[str(c.name)] = std::set<std::string>(b.begin(), b.end());
    }
    for (QObject* o : d_->definitions) {
        if (auto* c = qobject_cast<OpenUIComponentDefinition*>(o)) {
            if (c->name.isEmpty()) continue;
            std::vector<std::string> b;
            for (const auto& p : c->bindable) b.push_back(str(p));
            putComponent(schema, spec, str(c->name), str(c->description), fromVariant(c->props), b, str(c->signature),
                         str(c->group));
            bindable[str(c->name)] = std::set<std::string>(b.begin(), b.end());
        }
    }
    for (const auto& f : d_->nativeFunctions) {
        putCall(schema, spec, "functions", str(f.name), str(f.description), f.params, f.returns);
        RuntimeFunction rf;
        rf.schema = objectOf(schema.get("functions")).get(str(f.name));
        auto fn = f.fn;
        rf.fn = [fn](const Object& args) -> Value {
            const QJsonValue a = openui::qt::toJson(makeObject(args));
            return fromJson(fn(a.toObject()));
        };
        functions[str(f.name)] = rf;
    }
    for (QObject* o : d_->definitions) {
        if (auto* f = qobject_cast<OpenUIFunctionDefinition*>(o)) {
            if (f->name.isEmpty()) continue;
            putCall(schema, spec, "functions", str(f->name), str(f->description), fromVariant(f->params),
                    fromVariant(f->returns));
            RuntimeFunction rf;
            rf.schema = objectOf(schema.get("functions")).get(str(f->name));
            QJSValue js = f->fn();
            QPointer<OpenUIFunctionDefinition> owner = f;
            rf.fn = [js, owner](const Object& args) -> Value {
                QJSEngine* engine = owner ? qjsEngine(owner.data()) : nullptr;
                if (!engine || !js.isCallable()) return Value();
                QJSValue result = js.call({toJSValue(engine, makeObject(args))});
                if (result.isError())
                    throw std::runtime_error(result.property(QStringLiteral("message")).toString().toStdString());
                return openui::qt::fromJSValue(result);
            };
            functions[str(f->name)] = rf;
        }
    }
    for (const auto& a : d_->nativeActions)
        putCall(schema, spec, "actions", str(a.name), str(a.description), a.params, Value());
    for (QObject* o : d_->definitions)
        if (auto* a = qobject_cast<OpenUIActionDefinition*>(o))
            if (!a->name.isEmpty())
                putCall(schema, spec, "actions", str(a->name), str(a->description), fromVariant(a->params), Value());

    const std::string rootName = str(root());
    spec.set("root", rootName);
    auto lib = std::make_shared<RuntimeLibrary>();
    lib->schema = makeObject(schema);
    lib->root = rootName;
    lib->compiled = compileSchema(lib->schema);
    lib->bindable = std::move(bindable);
    lib->functions = std::move(functions);
    lib->componentNames = objectOf(spec.get("components")).keys();
    Object fullSpec = spec;
    fullSpec.set("schema", lib->schema);
    lib->spec = makeObject(std::move(fullSpec));
    lib->promptOptions = promptOptionsValue();
    d_->spec = makeObject(std::move(spec));
    d_->runtime = lib;
    d_->built = true;
    return lib;
}

Value OpenUILibrary::spec() const {
    runtimeLibrary();
    return d_->spec;
}

QStringList OpenUILibrary::componentNames() const {
    QStringList out;
    for (const auto& n : runtimeLibrary()->componentNames) out << QString::fromStdString(n);
    return out;
}

bool OpenUILibrary::hasComponent(const QString& name) const {
    const auto lib = runtimeLibrary();
    return std::find(lib->componentNames.begin(), lib->componentNames.end(), str(name)) != lib->componentNames.end();
}

QString OpenUILibrary::prompt(const QVariant& options) const {
    try {
        Object s = objectOf(spec());
        const Value o = fromVariant(options);
        if (o.isObject())
            for (const auto& [k, v] : o.asObject().entries()) s.set(k, v);
        return QString::fromStdString(generatePrompt(makeObject(std::move(s))));
    } catch (const std::exception& e) {
        qWarning("openui: prompt: %s", e.what());
        return {};
    }
}

QString OpenUILibrary::systemPrompt(const QVariant& options) const {
    try {
        Object merged = objectOf(promptOptionsValue());
        const Value o = fromVariant(options);
        if (o.isObject())
            for (const auto& [k, v] : o.asObject().entries()) merged.set(k, v);
        return QString::fromStdString(generateSystemPrompt(spec(), makeObject(std::move(merged))));
    } catch (const std::exception& e) {
        qWarning("openui: systemPrompt: %s", e.what());
        return {};
    }
}

QVariant OpenUILibrary::toSpec() const {
    return openui::qt::toVariant(runtimeLibrary()->spec);
}
QVariant OpenUILibrary::toJSONSchema() const {
    return openui::qt::toVariant(runtimeLibrary()->schema);
}

QQmlComponent* OpenUILibrary::delegateFor(const QString& typeName, QQmlEngine* engine) {
    if (!engine) return nullptr;
    const auto key = std::make_pair(engine, typeName);
    auto it = d_->delegateCache.find(key);
    if (it != d_->delegateCache.end() && it->second) return it->second.data();
    QQmlComponent* found = nullptr;
    // Definitions (last wins), then native components, then the delegates folder, then the base.
    for (auto i = d_->definitions.size() - 1; i >= 0 && !found; --i) {
        auto* c = qobject_cast<OpenUIComponentDefinition*>(d_->definitions[i]);
        if (!c || c->name != typeName) continue;
        if (c->delegate)
            found = c->delegate;
        else if (!c->source.isEmpty())
            found = new QQmlComponent(engine, c->source, QQmlComponent::PreferSynchronous, this);
    }
    for (auto i = d_->nativeComponents.size(); i > 0 && !found; --i) {
        const auto& c = d_->nativeComponents[i - 1];
        if (c.name == typeName && !c.delegate.isEmpty())
            found = new QQmlComponent(engine, c.delegate, QQmlComponent::PreferSynchronous, this);
    }
    if (!found && !delegates_.isEmpty() && d_->dump.isObject()) {
        const Value& comps = objectOf(objectOf(d_->dump).get("spec")).get("components");
        if (comps.isObject() && comps.asObject().has(str(typeName))) {
            QUrl url = delegates_;
            QString path = url.path();
            if (!path.endsWith(QLatin1Char('/'))) path += QLatin1Char('/');
            url.setPath(path + typeName + QStringLiteral(".qml"));
            found = new QQmlComponent(engine, url, QQmlComponent::PreferSynchronous, this);
        }
    }
    if (!found && base_) found = base_->delegateFor(typeName, engine);
    if (found && found->isError())
        qWarning("openui: delegate %s: %s", qPrintable(typeName), qPrintable(found->errorString()));
    d_->delegateCache[key] = found;
    return found;
}
