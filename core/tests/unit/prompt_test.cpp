// SPDX-License-Identifier: MIT
// Port of lang-core src/parser/__tests__/prompt.test.ts (self-hosted cases) and
// library-spec-type.test.ts (the runtime assertions; the expectTypeOf checks are TypeScript-only).
#include "openui/prompt.hpp"
#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "parse_helpers.hpp"
#include "test.hpp"

using namespace openui;
using namespace openui_test;

namespace {
const char* const kConfigMarker = "]]>openui:config\n";

const char* const kSelfHostedSpec = R"~({
  "root": "Card",
  "components": { "Card": { "signature": "Card(children: Component[])", "description": "Root" } }
})~";
}  // namespace

// ── generateSystemPrompt — self-hosted ──

TEST("prompt: generateSystemPrompt — self-hosted: renders a local prompt from a library spec") {
    const std::string prompt = generateSystemPrompt(J(kSelfHostedSpec));
    CHECK_CONTAINS(prompt, "openui-lang");
    CHECK_CONTAINS(prompt, "Card(children: Component[])");
    CHECK(prompt.rfind(kConfigMarker, 0) != 0);
}

TEST(
    "prompt: generateSystemPrompt — self-hosted: without tools, names no Query and no library component outside the "
    "spec") {
    const std::string prompt = generateSystemPrompt(J(kSelfHostedSpec), J(R"({"bindings": true})"));
    CHECK_CONTAINS(prompt, "IMPORTANT @Each rule");
    CHECK(!contains(prompt, "Query"));
    CHECK(!contains(prompt, "Col("));
}

// ── library-spec-type.test.ts ──

namespace {
const char* const kTypeArraySpec = R"~({
  "root": "Box",
  "components": { "Box": { "signature": "Box(width?: Length)", "description": "A box." } },
  "schema": {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "type": "object",
    "properties": { "Box": { "$ref": "#/$defs/Box" } },
    "required": ["Box"],
    "additionalProperties": false,
    "$defs": {
      "Box": {
        "type": "object",
        "properties": { "width": { "$ref": "#/$defs/Length" } },
        "additionalProperties": false,
        "description": "A box."
      },
      "Length": { "type": ["number", "string"] }
    }
  }
})~";

const char* const kKeywordSpec = R"~({
  "root": "Box",
  "components": { "Box": { "signature": "Box(shape: Shape, size: Size, style?: Style, child?: Node)" } },
  "schema": {
    "properties": { "Box": { "$ref": "#/$defs/Box" } },
    "$defs": {
      "Box": {
        "type": "object",
        "properties": {
          "shape": { "$ref": "#/$defs/Shape" },
          "size": { "$ref": "#/$defs/Size" },
          "style": { "$ref": "#/$defs/Style" },
          "child": { "$ref": "#/$defs/Node" }
        },
        "required": ["shape", "size"],
        "additionalProperties": false,
        "id": "Box"
      },
      "Shape": {
        "oneOf": [
          { "type": "object", "properties": { "kind": { "type": "string", "const": "circle" } }, "required": ["kind"], "additionalProperties": false },
          { "type": "object", "properties": { "kind": { "type": "string", "const": "square" } }, "required": ["kind"], "additionalProperties": false }
        ],
        "id": "Shape"
      },
      "Size": { "enum": ["auto", 1, 2], "id": "Size" },
      "Style": {
        "allOf": [
          { "type": "object", "properties": { "color": { "type": "string" } } },
          { "type": "object", "properties": { "border": { "type": "boolean" } } }
        ],
        "id": "Style"
      },
      "Node": { "id": "Node" }
    }
  }
})~";
}  // namespace

TEST("prompt: a generated spec with a type array in $defs: is accepted by generateSystemPrompt") {
    CHECK_CONTAINS(generateSystemPrompt(J(kTypeArraySpec)), "Box(width?: Length)");
}

TEST("prompt: a generated spec with a type array in $defs: parses with its schema") {
    const Value spec = J(kTypeArraySpec);
    auto r = Parser(compileSchema(spec.asObject().get("schema")), "Box").parse(R"~(root = Box("50%"))~");
    CHECK(r->root != nullptr);
    if (r->root) CHECK_JSON(Value(makeObject(r->root->props)), R"({"width": "50%"})");
}

TEST("prompt: a generated spec with $defs that use other JSON Schema keywords: its $defs are LibraryJSONSchema $defs") {
    const Value spec = J(kKeywordSpec);
    const Value& schema = spec.asObject().get("schema");
    CHECK_EQ(schema.asObject().get("$defs").asObject().size(), std::size_t(5));
}

TEST(
    "prompt: a generated spec with $defs that use other JSON Schema keywords: is accepted by generateSystemPrompt and "
    "createParser") {
    const Value spec = J(kKeywordSpec);
    CHECK_CONTAINS(generateSystemPrompt(spec), "Box(shape: Shape");
    auto r =
        Parser(compileSchema(spec.asObject().get("schema")), "Box").parse(R"~(root = Box({kind: "circle"}, "auto"))~");
    CHECK(r->root != nullptr);
    if (r->root) {
        CHECK_JSON(Value(r->root->props.get("shape")), R"({"kind": "circle"})");
        CHECK_JSON(Value(r->root->props.get("size")), R"("auto")");
    }
}
