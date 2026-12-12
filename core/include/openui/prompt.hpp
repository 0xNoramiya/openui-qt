// SPDX-License-Identifier: MIT
// System prompt generation (lang-core parser/prompt.ts), byte-identical to the reference.
#pragma once

#include <string>
#include <vector>

#include "openui/value.hpp"

namespace openui {

/// `generatePrompt(spec)`. `spec` is a PromptSpec as JSON: root, components
/// ({name: {signature, description}}), componentGroups, functions, actions, tools, editMode,
/// inlineMode, toolCalls, bindings, builtinFunctions, preamble, examples, toolExamples,
/// additionalRules.
std::string generatePrompt(const Value& spec);

/// `generateSystemPrompt({ library, promptOptions })`: the library spec (`library.toSpec()`,
/// its `schema` ignored) merged with the options, options winning.
std::string generateSystemPrompt(const Value& librarySpec, const Value& promptOptions = Value());

}  // namespace openui

namespace openui {

/// A component's prompt signature from its props JSON Schema (`Name(a: string, b?: X[])`), for
/// components defined without Zod (in QML or C++). `bindable` props are written `$binding<T>`.
/// Matches lang-core's signatures for the shapes JSON Schema can express (see the test in
/// core/tests).
std::string signatureFromSchema(const std::string& name, const Value& propsSchema,
                                const std::vector<std::string>& bindable = {});

/// A function's or action's signature from its params schema: `Name(a: number, b?: string)`,
/// with ` → type` when a returns schema is given (lang-core schemaSignature).
std::string callSignatureFromSchema(const std::string& name, const Value& paramsSchema,
                                    const Value& returnsSchema = Value());

}  // namespace openui

namespace openui {

/// A structural problem in a library sent to OpenUI Cloud (lang-core validateChatLibrary).
struct ChatLibraryIssue {
    std::string code;  // invalid-shape | root-not-found | unresolved-ref | unknown-group-component | invalid-required
    std::string message;
    std::string path;
};
std::vector<ChatLibraryIssue> validateChatLibrary(const Value& library);

/// `generateSystemPrompt({ cloud: true, library?, promptOptions?, instructions? })`: OpenUI
/// Cloud's managed `]]>openui:config` block. Without a library (undefined), Cloud's built-in chat
/// library is pinned. Throws std::invalid_argument where lang-core throws (an invalid library, or
/// prompt options without a library).
std::string generateCloudConfig(const Value& library, const Value& promptOptions = Value(),
                                const std::string& instructions = {});

}  // namespace openui
