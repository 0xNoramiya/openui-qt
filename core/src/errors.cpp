// SPDX-License-Identifier: MIT
#include "openui/errors.hpp"

#include "openui/parser.hpp"

namespace openui {

Value OpenUIError::toValue() const {
    // enrichErrors' key order: source, code, message, component, path, statementId, severity, hint.
    Object o;
    o.set("source", source);
    o.set("code", code);
    o.set("message", message);
    if (component) o.set("component", *component);
    if (path) o.set("path", *path);
    if (statementId) o.set("statementId", *statementId);
    if (warning) o.set("severity", "warning");
    if (toolName) o.set("toolName", *toolName);
    if (hint) o.set("hint", *hint);
    return makeObject(std::move(o));
}

bool OpenUIError::operator==(const OpenUIError& o) const {
    return source == o.source && code == o.code && message == o.message && statementId == o.statementId &&
           component == o.component && path == o.path && toolName == o.toolName && hint == o.hint &&
           warning == o.warning;
}

namespace {

std::optional<std::string> signatureHint(const std::string& component, const Value& schema) {
    if (!schema.isObject()) return std::nullopt;
    const Value defs = schema.asObject().get("$defs");
    if (!defs.isObject()) return std::nullopt;
    const Value def = defs.asObject().get(component);
    if (!def.isObject()) return std::nullopt;
    const Value props = def.asObject().get("properties");
    if (!props.isObject()) return std::nullopt;
    const Value required = def.asObject().get("required");
    auto isRequired = [&](const std::string& k) {
        if (!required.isArray()) return false;
        for (const auto& r : required.asArray())
            if (r.isString() && r.asString() == k) return true;
        return false;
    };
    std::string params;
    bool first = true;
    for (const auto& k : props.asObject().keys()) {
        if (!first) params += ", ";
        first = false;
        params += isRequired(k) ? k + "*" : k;
    }
    return "Signature: " + component + "(" + params + ") — * marks required";
}

}  // namespace

std::vector<OpenUIError> enrichErrors(const std::vector<ValidationError>& errors, const Value& schema,
                                      const std::vector<std::string>& componentNames) {
    std::vector<OpenUIError> out;
    out.reserve(errors.size());
    for (const auto& ve : errors) {
        OpenUIError e;
        e.source = "parser";
        e.code = ve.code;
        e.message = ve.message;
        e.component = ve.component;
        if (!ve.path.empty()) e.path = ve.path;
        e.statementId = ve.statementId;
        e.warning = ve.warning;
        if (ve.code == "unknown-component" && !componentNames.empty()) {
            std::string list;
            for (std::size_t i = 0; i < componentNames.size(); ++i) list += (i ? ", " : "") + componentNames[i];
            e.hint = "Available components: " + list;
        } else if (ve.code == "missing-required" || ve.code == "null-required") {
            e.hint = signatureHint(ve.component, schema);
        } else if (ve.code == "inline-reserved") {
            e.hint = "Declare as a top-level statement: myVar = " + ve.component + "(...)";
        }
        out.push_back(std::move(e));
    }
    return out;
}

Value errorsToValue(const std::vector<OpenUIError>& errors) {
    Array arr;
    arr.reserve(errors.size());
    for (const auto& e : errors) arr.push_back(e.toValue());
    return makeArray(std::move(arr));
}

std::string formatCorrectionMessage(const std::vector<OpenUIError>& errors) {
    std::string lines;
    std::size_t count = 0;
    for (const auto& e : errors) {
        if (e.warning) continue;
        ++count;
        lines += "- ";
        if (e.statementId) lines += "`" + *e.statementId + "`: ";
        lines += e.source + "/" + e.code + ": " + e.message;
        if (e.hint) lines += " (" + *e.hint + ")";
        lines += "\n";
    }
    if (count == 0) return {};
    return "The OpenUI Lang program you wrote has " + std::to_string(count) + (count == 1 ? " error" : " errors") +
           ":\n" + lines +
           "Reply with only the statements that fix them, using the same statement names; every other statement "
           "stays as it is.";
}

}  // namespace openui
