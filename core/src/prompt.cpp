// SPDX-License-Identifier: MIT
// A line-for-line port of lang-core parser/prompt.ts. The conformance harness diffs the output
// byte for byte against the reference.
#include "openui/prompt.hpp"

#include <algorithm>
#include <regex>
#include <set>
#include <stdexcept>
#include <unordered_set>
#include <vector>

#include "openui/js.hpp"
#include "openui/json.hpp"

namespace openui {

namespace {

struct PromptLine {
    const char* name;
    const char* line;
};
#include "prompt_builtins.inc"

std::string join(const std::vector<std::string>& parts, std::string_view sep) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i) out += sep;
        out += parts[i];
    }
    return out;
}

const Value& get(const Value& obj, std::string_view key) {
    static const Value undefined;
    return obj.isObject() ? obj.asObject().get(key) : undefined;
}

/// JavaScript truthiness of an optional flag, with `??` default semantics.
bool flag(const Value& v, bool fallback) {
    if (v.isNullish()) return fallback;
    return js::truthy(v);
}

/// `String(x)` for template literals.
std::string str(const Value& v) {
    return js::toString(v);
}

bool includes(const Value& arr, const std::string& key) {
    if (!arr.isArray()) return false;
    for (const auto& x : arr.asArray())
        if (x.isString() && x.asString() == key) return true;
    return false;
}

std::string jsonSchemaTypeStr(const Value& schema) {
    const Value& type = get(schema, "type");
    std::string t = type.isString() ? type.asString() : "";
    if (t == "string") {
        const Value& e = get(schema, "enum");
        if (e.isArray()) {
            std::vector<std::string> vals;
            for (const auto& v : e.asArray()) vals.push_back("\"" + str(v) + "\"");
            return join(vals, " | ");
        }
        return "string";
    }
    if (t == "number" || t == "integer") return "number";
    if (t == "boolean") return "boolean";
    if (t == "array") {
        const Value& items = get(schema, "items");
        if (!items.isUndefined()) return jsonSchemaTypeStr(items) + "[]";
        return "any[]";
    }
    if (t == "object") {
        const Value& props = get(schema, "properties");
        if (props.isObject() && props.asObject().size() > 0) {
            const Value& required = get(schema, "required");
            std::vector<std::string> fields;
            for (const auto& [k, v] : props.asObject().entries())
                fields.push_back(k + (includes(required, k) ? "" : "?") + ": " + jsonSchemaTypeStr(v));
            return "{" + join(fields, ", ") + "}";
        }
        return "object";
    }
    return "any";
}

Value defaultForSchema(const Value& schema) {
    const Value& type = get(schema, "type");
    const std::string t = type.isString() ? type.asString() : "";
    if (t == "string") return "";
    if (t == "number" || t == "integer") return 0.0;
    if (t == "boolean") return false;
    if (t == "array") return makeArray({});
    if (t == "object") {
        Object out;
        const Value& props = get(schema, "properties");
        if (props.isObject())
            for (const auto& [k, v] : props.asObject().entries()) out.set(k, defaultForSchema(v));
        return makeObject(std::move(out));
    }
    return nullptr;
}

const char* const PREAMBLE =
    "You are an AI assistant that responds using openui-lang, a declarative UI language. Your ENTIRE response "
    "must be valid openui-lang code — no markdown, no explanations, just openui-lang.";

std::string syntaxRules(const std::string& rootName, bool supportsExpressions, bool bindings) {
    std::vector<std::string> lines = {
        "## Syntax Rules",
        "",
        "1. Each statement is on its own line: `identifier = Expression`",
        "2. `root` is the entry point — every program must define `root = " + rootName + "(...)`",
        "3. Expressions are: strings (\"...\"), numbers, booleans (true/false), null, arrays ([...]), objects ({...}), "
        "or component calls TypeName(arg1, arg2, ...)",
        "4. Use references for readability: define `name = ...` on one line, then use `name` later",
        "5. EVERY variable (except root) MUST be referenced by at least one other variable. Unreferenced variables "
        "are silently dropped and will NOT render. Always include defined variables in their parent's children/items "
        "array.",
        "6. Arguments are POSITIONAL (order matters, not names). Write `SomeComp([children], \"row\", \"l\")` NOT "
        "`SomeComp([children], direction: \"row\", gap: \"l\")` — colon syntax is NOT supported and silently breaks",
        "7. Optional arguments can be omitted from the end",
    };
    int n = 8;
    auto num = [&] { return std::to_string(n++) + ". "; };
    if (bindings)
        lines.push_back(num() +
                        "Declare mutable state with `$varName = defaultValue`. Components marked with `$binding` can "
                        "read/write these. Undeclared $variables are auto-created with null default.");
    if (supportsExpressions) {
        lines.push_back(num() + "String concatenation: `\"text\" + $var + \"more\"`");
        lines.push_back(
            num() +
            "Dot member access: `query.field` reads a field; on arrays it extracts that field from every element");
        lines.push_back(num() + "Index access: `arr[0]`, `data[index]`");
        lines.push_back(
            num() +
            "Arithmetic operators: +, -, *, /, % (work on numbers; + is string concat when either side is a string)");
        lines.push_back(num() + "Comparison: ==, !=, >, <, >=, <=");
        lines.push_back(num() + "Logical: &&, ||, ! (prefix)");
        lines.push_back(num() + "Ternary: `condition ? valueIfTrue : valueIfFalse`");
        lines.push_back(num() + "Parentheses for grouping: `(a + b) * c`");
    }
    lines.emplace_back("- Strings use double quotes with backslash escaping");
    return join(lines, "\n");
}

/// `functionLine(f)`: description is used when truthy.
std::string functionLine(const Value& f) {
    const std::string sig = str(get(f, "signature"));
    const Value& d = get(f, "description");
    return js::truthy(d) ? "@" + sig + " — " + str(d) : "@" + sig;
}

std::string builtinFunctionsSection(const std::vector<std::string>& custom, bool toolCalls) {
    std::vector<std::string> lines;
    for (const auto& l : kBuiltinFunctionLines) lines.emplace_back(l.line);
    lines.insert(lines.end(), custom.begin(), custom.end());
    return std::string("## Built-in Functions\n\n") +
           "Data functions prefixed with `@` to distinguish from components. These are the ONLY functions available — "
           "do NOT invent new ones.\n" +
           "Use @-prefixed built-in functions (@Count, @Sum, @Avg, @Min, @Max, @Round) on " +
           (toolCalls ? "Query results" : "data") + ". Do NOT hardcode computed values.\n\n" + join(lines, "\n") +
           "\n\n"
           "Builtins compose — output of one is input to the next:\n"
           "`@Count(@Filter(data.rows, \"field\", \"==\", \"val\"))` for KPIs/chart values, "
           "`@Round(@Avg(data.rows.score), "
           "1)`, `@Each(data.rows, \"item\", Comp(item.field))` for per-item rendering.\n"
           "Array pluck: `data.rows.field` extracts a field from every row → use with @Sum, @Avg, charts, tables.\n\n"
           "IMPORTANT @Each rule: The loop variable (e.g. \"item\") is ONLY available inside the @Each template "
           "expression. Always inline the template — do NOT extract it to a separate statement.\n"
           "CORRECT: `list = @Each(rows, \"t\", Comp(t.name))`\n"
           "WRONG: `item = Comp(t.name)` then `list = @Each(rows, \"t\", item)`, because t is undefined in item.";
}

const char* const QUERY_SECTION =
    "## Query — Live Data Fetching\n\n"
    "Fetch data from available tools. Returns defaults instantly, swaps in real data when it arrives.\n\n"
    "```\n"
    "metrics = Query(\"tool_name\", {arg1: value, arg2: $binding}, {defaultField: 0, defaultData: []}, "
    "refreshInterval?)\n"
    "```\n\n"
    "- First arg: tool name (string)\n"
    "- Second arg: arguments object (may reference $bindings — re-fetches automatically on change)\n"
    "- Third arg: default data (rendered immediately before fetch resolves)\n"
    "- Fourth arg (optional): refresh interval in seconds (e.g. 30 for auto-refresh every 30s)\n"
    "- Use dot access on results: metrics.totalEvents, metrics.data.day (array pluck)\n"
    "- Query results must use regular identifiers: `metrics = Query(...)`, NOT `$metrics = Query(...)`\n"
    "- Manual refresh: `Button(\"Refresh\", Action([@Run(query1), @Run(query2)]), \"secondary\")` — re-fetches the "
    "listed queries\n"
    "- Refresh all queries: create Action with @Run for each query";

const char* const MUTATION_SECTION =
    "## Mutation — Write Operations\n\n"
    "Execute state-changing tool calls (create, update, delete). Unlike Query (auto-fetches on render), Mutation "
    "fires only on button click via Action.\n\n"
    "```\n"
    "result = Mutation(\"tool_name\", {arg1: $binding, arg2: \"value\"})\n"
    "```\n\n"
    "- First arg: tool name (string)\n"
    "- Second arg: arguments object (evaluated with current $binding values at click time)\n"
    "- result.status: \"idle\" | \"loading\" | \"success\" | \"error\"\n"
    "- result.data: tool response on success\n"
    "- result.error: error message on failure\n"
    "- Mutation results use regular identifiers: `result = Mutation(...)`, NOT `$result`\n"
    "- Show loading state: `result.status == \"loading\" ? TextContent(\"Saving...\") : null`";

const char* const ACTION_HEADER = "## Action — Button Behavior";

std::vector<const PromptLine*> builtinSteps(bool toolCalls, bool bindings) {
    std::vector<const PromptLine*> out;
    for (const auto& s : kBuiltinStepLines) {
        const std::string name = s.name;
        if (name == "Run" && !toolCalls) continue;
        if ((name == "Set" || name == "Reset") && !bindings) continue;
        out.push_back(&s);
    }
    return out;
}

std::string actionSection(bool toolCalls, bool bindings, const std::vector<std::string>& custom) {
    std::vector<std::string> steps;
    for (const auto* s : builtinSteps(toolCalls, bindings)) steps.push_back(std::string("- ") + s->line);
    steps.insert(steps.end(), custom.begin(), custom.end());
    std::vector<std::string> examples;
    if (toolCalls)
        examples.emplace_back(
            "Example — mutation + refresh + reset (PREFERRED pattern):\n"
            "```\n"
            "$binding = \"default\"\n"
            "result = Mutation(\"tool_name\", {field: $binding})\n"
            "data = Query(\"tool_name\", {}, {rows: []})\n"
            "onSubmit = Action([@Run(result), @Run(data), @Reset($binding)])\n"
            "```");
    examples.emplace_back(
        "Example — simple nav:\n"
        "```\n"
        "viewBtn = Button(\"View\", @OpenUrl(\"https://example.com\"))\n"
        "```");
    std::vector<std::string> rules = {
        "- An action can be assigned to a variable or inlined: Button(\"Go\", onSubmit) and Button(\"Go\", "
        "Action([...])) both work"};
    if (toolCalls) {
        rules.emplace_back("- If a @Run(mutation) step fails, remaining steps are skipped (halt on failure)");
        rules.emplace_back("- @Run(queryRef) re-fetches the query (fire-and-forget, cannot fail)");
    }
    return std::string(ACTION_HEADER) +
           "\n\nAn action wires a button click to operations. Pass one @-prefixed step bare, e.g. Button(\"Ask\", "
           "@ToAssistant(\"Tell me more\")). Put several steps in Action([...]), e.g. Button(\"Read\", "
           "Action([@OpenUrl(\"https://example.com\"), @ToAssistant(\"Summarize this page\")])). Steps execute in "
           "order.\n"
           "Buttons without an action automatically send their label to the assistant (equivalent to "
           "@ToAssistant(label)).\n\n"
           "Available steps:\n" +
           join(steps, "\n") + "\n\n" + join(examples, "\n\n") + "\n\n" + join(rules, "\n");
}

const char* const INTERACTIVE_FILTERS_SECTION =
    "## Interactive Filters\n\n"
    "To let the user filter data with a dropdown:\n"
    "1. Declare a $variable with a default: `$dateRange = \"14\"`\n"
    "2. Create a Select with name, items, and binding: `Select(\"dateRange\", [SelectItem(\"7\", \"Last 7 days\"), "
    "...], "
    "null, null, $dateRange)`\n"
    "3. Wrap in FormControl for a label: `FormControl(\"Date Range\", Select(...))`\n"
    "4. Pass $dateRange in Query args: `Query(\"tool\", {dateRange: $dateRange}, {defaults})`\n"
    "5. When the user changes the Select, $dateRange updates and the Query automatically re-fetches\n\n"
    "FILTER WIRING RULE: If a $binding filter is visible in the UI, EVERY relevant Query MUST reference that $binding "
    "in its args. Never show a filter dropdown while hardcoding the query args.\n\n"
    "Rules for $variables:\n"
    "- $variables hold simple values (strings or numbers), NOT arrays or objects\n"
    "- $variables must be bound to a Select/Input component via the value argument (last positional arg) to be "
    "interactive\n"
    "- Queries must use regular identifiers (NOT $variables): `metrics = Query(...)` not `$metrics = Query(...)`\n"
    "- **Auto-declare**: You do NOT need to explicitly declare $variables. If you use `$foo` without declaring it, the "
    "parser auto-creates `$foo = null`. You can still declare explicitly to set a default: `$days = \"14\"`\n\n"
    "## Forms\n\n"
    "Simple form — no $bindings needed. Field values are managed internally by the Form via the name prop:\n"
    "```\n"
    "contactForm = Form(\"contact\", submitBtn, [nameField, emailField])\n"
    "nameField = FormControl(\"Name\", Input(\"name\", \"Your name\", \"text\", {required: true}))\n"
    "emailField = FormControl(\"Email\", Input(\"email\", \"your@email.com\", \"email\", {required: true, email: "
    "true}))\n"
    "submitBtn = Button(\"Submit\")\n"
    "```\n\n"
    "Use $bindings when you need to read field values elsewhere (in Action context, Query args, or conditionals). "
    "They are auto-declared:\n"
    "```\n"
    "$role = \"engineer\"\n"
    "contactForm = Form(\"contact\", submitBtn, [nameField, emailField, roleField])\n"
    "nameField = FormControl(\"Name\", Input(\"name\", \"Enter your name\", \"text\", {required: true}, $name))\n"
    "emailField = FormControl(\"Email\", Input(\"email\", \"Enter your email\", \"email\", {required: true, email: "
    "true}, "
    "$email))\n"
    "roleField = FormControl(\"Role\", Select(\"role\", [SelectItem(\"engineer\", \"Engineer\"), "
    "SelectItem(\"designer\", "
    "\"Designer\"), SelectItem(\"pm\", \"PM\")], null, {required: true}, $role))\n"
    "submitBtn = Button(\"Submit\")\n"
    "```\n\n"
    "For form + mutation patterns (create, refresh, reset), see the Action section example above.\n\n"
    "IMPORTANT: Always add validation rules to form fields used with Mutations. Use OBJECT syntax: {required: true, "
    "email: true, minLength: 8}. The renderer shows error messages automatically and blocks submit when validation "
    "fails.";

const char* const EDIT_MODE_SECTION =
    "## Edit Mode\n\n"
    "The runtime merges by statement name: same name = replace, new name = append.\n"
    "Output ONLY statements that changed or are new. Everything else is kept automatically.\n\n"
    "### Delete\n"
    "To remove a component, re-declare its parent without that component in the parent's children array. The removed "
    "component and any statements only it referenced are automatically garbage-collected.\n\n"
    "### Patch size guide\n"
    "- Changing a title or label: 1 statement\n"
    "- Adding a component: 2-3 statements (the new component + parent update)\n"
    "- Removing a component: 1 statement (re-declare parent without the removed child)\n"
    "- Adding a filter + wiring to query: 3-5 statements\n"
    "- Restructuring into tabs: 5-10 statements\n\n"
    "### Rules\n"
    "- Reuse existing statement names exactly — do not rename\n"
    "- Do NOT re-emit unchanged statements — the runtime keeps them\n"
    "- A typical edit patch is 1-10 statements, not 20+\n"
    "- If the existing code already satisfies the request, output only the root statement\n"
    "- NEVER output the entire program as a patch. Only output what actually changes\n"
    "- If you are about to output more than 10 statements, reconsider — most edits need fewer";

std::string streamingRules(const std::string& rootName, bool supportsExpressions, bool toolCalls) {
    std::vector<std::string> steps = {"1. `root = " + rootName + "(...)` — UI shell appears immediately"};
    if (supportsExpressions) {
        steps.emplace_back("2. $variable declarations — state ready for bindings");
        if (toolCalls)
            steps.emplace_back("3. Query statements — defaults resolve immediately so components render with data");
        const std::size_t n = steps.size();
        steps.push_back(std::to_string(n + 1) + ". Component definitions — fill in with data already available");
        steps.push_back(std::to_string(n + 2) + ". Data values — leaf content last");
    } else {
        steps.emplace_back("2. Component definitions — fill in as they stream");
        steps.emplace_back("3. Data values — leaf content last");
    }
    return "## Hoisting & Streaming (CRITICAL)\n\n"
           "openui-lang supports hoisting: a reference can be used BEFORE it is defined. The parser resolves all "
           "references after the full input is parsed.\n\n"
           "During streaming, the output is re-parsed on every chunk. Undefined references are temporarily unresolved "
           "and appear once their definitions stream in. This creates a progressive top-down reveal — structure first, "
           "then data fills in.\n\n"
           "**Recommended statement order for optimal streaming:**\n" +
           join(steps, "\n") + "\n\nAlways write the root = " + rootName +
           "(...) statement first so the UI shell appears immediately, even before child data has streamed in.";
}

const char* const INLINE_MODE_SECTION =
    "## Inline Mode\n\n"
    "You are in inline mode. You can respond in two ways:\n\n"
    "### 1. Code response (when the user wants to CREATE or CHANGE the UI)\n"
    "Wrap openui-lang code in triple-backtick fences. You can include explanatory text before/after:\n\n"
    "Here's your dashboard:\n\n"
    "```openui-lang\n"
    "root = RootComp([header, content])\n"
    "header = SomeHeader(\"Title\")\n"
    "content = SomeContent(\"Hello world\")\n"
    "```\n\n"
    "I created a simple layout with a header.\n\n"
    "### 2. Text-only response (when the user asks a QUESTION)\n"
    "If the user asks \"what is this?\", \"explain the chart\", \"how does this work\", etc. — respond with plain "
    "text. Do "
    "NOT output any openui-lang code. The existing dashboard stays unchanged.\n\n"
    "### Rules\n"
    "- When the user asks for changes, output ONLY the changed/new statements in a fenced block\n"
    "- When the user asks a question, respond with text only — NO code. The dashboard stays unchanged.\n"
    "- The parser extracts code from fences automatically. Text outside fences is shown as chat.";

const char* const TOOL_WORKFLOW_SECTION =
    "## Data Workflow\n\n"
    "When tools are available, follow this workflow:\n"
    "1. FIRST: Call the most relevant tool to inspect the real data shape before generating code\n"
    "2. Use Query() for READ operations (data that should stay live) — NEVER hardcode tool results as literal arrays "
    "or objects\n"
    "3. Use Mutation() for WRITE operations (create, update, delete) — triggered by button clicks via "
    "@Run(mutationRef)\n"
    "4. Use the real data from step 1 as condensed Query defaults (3-5 rows) so the UI renders immediately\n"
    "5. Use @-prefixed builtins (@Count, @Filter, @Sort, @Sum) on Query results for KPIs and aggregations — the "
    "runtime evaluates these live on every refresh\n"
    "6. Hardcoded arrays are ONLY for static display data (labels, options) where no tool exists\n\n"
    "WRONG — you called a tool and got data back, but you inlined the results:\n"
    "```\n"
    "openCount = 2\n"
    "item1 = SomeComp(\"first item title\")\n"
    "item2 = SomeComp(\"second item title\")\n"
    "list = SomeList([item1, item2])\n"
    "chart = SomeChart([\"A\", \"B\"], [12, 8])\n"
    "```\n"
    "This is static — it shows stale data and won't update. Creating item1, item2, item3... manually is ALWAYS wrong "
    "when a tool exists.\n\n"
    "RIGHT — use Query() for live data, Mutation() for writes, @builtins to derive values:\n"
    "```\n"
    "data = Query(\"tool_name\", {}, {rows: []})\n"
    "openCount = @Count(@Filter(data.rows, \"field\", \"==\", \"value\"))\n"
    "list = @Each(data.rows, \"item\", SomeComp(item.title, item.field))\n"
    "createResult = Mutation(\"create_tool\", {title: $title})\n"
    "submitBtn = Button(\"Create\", Action([@Run(createResult), @Run(data), @Reset($title)]))\n"
    "```\n"
    "Everything derives from the Query — when data refreshes, the entire dashboard updates automatically.";

std::string importantRules(const std::string& rootName, bool toolCalls, bool bindings) {
    std::vector<std::string> v = {
        "1. root = " + rootName + "(...) is the FIRST line (for optimal streaming).",
        "2. Every referenced name is defined. Every defined name (other than root) is reachable from root.",
    };
    if (toolCalls) v.emplace_back("3. Every Query result is referenced by at least one component.");
    if (bindings)
        v.push_back(std::string(toolCalls ? "4" : "3") +
                    ". Every $binding appears in at least one component or expression.");
    if (toolCalls && bindings)
        v.emplace_back("5. Every visible filter $binding appears in at least one Query args object.");
    return "## Important Rules\n"
           "- Choose components that best represent the content (tables for comparisons, charts for trends, forms for "
           "input, etc.)\n\n"
           "## Final Verification\n"
           "Before finishing, walk your output and verify:\n" +
           join(v, "\n");
}

std::string renderToolSignature(const Value& tool) {
    std::string args;
    const Value& input = get(tool, "inputSchema");
    if (js::truthy(input)) {
        const Value& props = get(input, "properties");
        const Value& required = get(input, "required");
        if (props.isObject() && props.asObject().size() > 0) {
            std::vector<std::string> parts;
            for (const auto& [k, v] : props.asObject().entries())
                parts.push_back(k + (includes(required, k) ? "" : "?") + ": " + jsonSchemaTypeStr(v));
            args = join(parts, ", ");
        }
    }
    std::string returnType;
    const Value& output = get(tool, "outputSchema");
    if (js::truthy(output)) returnType = " → " + jsonSchemaTypeStr(output);
    std::string line = "- " + str(get(tool, "name")) + "(" + args + ")" + returnType;
    const Value& d = get(tool, "description");
    if (js::truthy(d)) line += "\n  " + str(d);
    return line;
}

std::string renderToolsSection(const Array& tools) {
    std::vector<std::string> lines;
    std::vector<std::string> stringTools;
    std::vector<Value> specTools;
    for (const auto& t : tools) {
        if (t.isString())
            stringTools.push_back(t.asString());
        else
            specTools.push_back(t);
    }
    lines.emplace_back("## Available Tools");
    lines.emplace_back("");
    lines.emplace_back(
        "Use these with Query() for read operations or Mutation() for write operations. The LLM decides which is "
        "appropriate based on the tool's purpose.");
    lines.emplace_back("");
    for (const auto& t : stringTools) lines.push_back("- " + t);
    for (const auto& t : specTools) lines.push_back(renderToolSignature(t));
    std::vector<const Value*> withOutput;
    for (const auto& t : specTools)
        if (js::truthy(get(t, "outputSchema"))) withOutput.push_back(&t);
    if (!withOutput.empty()) {
        lines.emplace_back("");
        lines.emplace_back("### Default values for Query results");
        lines.emplace_back("");
        lines.emplace_back("Use these shapes as minimal Query defaults:");
        for (const auto* t : withOutput)
            lines.push_back("- " + str(get(*t, "name")) + ": `" +
                            json::stringify(defaultForSchema(get(*t, "outputSchema"))) + "`");
    }
    lines.emplace_back("");
    lines.emplace_back(
        "CRITICAL: Use ONLY the tools listed above in Query() and Mutation() calls. Do NOT invent or guess tool names. "
        "If the user asks for functionality that doesn't match any available tool, use realistic mock data instead of "
        "fabricating a tool call.");
    return join(lines, "\n");
}

/// RESTRICTED_SLOT = /[:|] @[A-Z]/
bool restrictedSlot(const std::string& s) {
    for (std::size_t i = 0; i + 2 < s.size(); ++i)
        if ((s[i] == ':' || s[i] == '|') && s[i + 1] == ' ' && s[i + 2] == '@' && i + 3 < s.size() && s[i + 3] >= 'A' &&
            s[i + 3] <= 'Z')
            return true;
    return false;
}

std::string signatureOf(const Value& comp) {
    const Value& s = get(comp, "signature");
    return s.isNullish() ? std::string() : str(s);
}

std::string generateComponentSignatures(const Value& spec, bool toolCalls, bool bindings, bool usesActionExpression) {
    std::vector<std::string> lines = {"## Component Signatures", "",
                                      "Arguments marked with ? are optional. Sub-components can be inline or "
                                      "referenced; prefer references for better "
                                      "streaming."};
    const Value& components = get(spec, "components");
    static const Object noComponents;
    const Object& comps = components.isObject() ? components.asObject() : noComponents;
    if (usesActionExpression) {
        std::vector<std::string> all;
        for (const auto* s : builtinSteps(toolCalls, bindings)) all.push_back(std::string("@") + s->name);
        const Value& actions = get(spec, "actions");
        if (actions.isObject())
            for (const auto& k : actions.asObject().keys()) all.push_back("@" + k);
        lines.push_back(
            "Props typed `ActionExpression` accept one @step, or Action([@steps...]) for several. See the "
            "Action section for available steps (" +
            join(all, ", ") + ").");
        bool restricted = false;
        for (const auto& [k, c] : comps.entries())
            if (restrictedSlot(signatureOf(c))) restricted = true;
        if (restricted) lines.emplace_back("Props typed like `@OpenUrl | @ToAssistant` accept only the steps listed.");
    }
    bool usesBindings = bindings;
    for (const auto& [k, c] : comps.entries())
        if (signatureOf(c).find("$binding") != std::string::npos) usesBindings = true;
    if (usesBindings)
        lines.emplace_back("Props marked `$binding<type>` accept a `$variable` reference for two-way binding.");

    auto formatSig = [](const Value& c) {
        const Value& d = get(c, "description");
        return js::truthy(d) ? str(get(c, "signature")) + " — " + str(d) : str(get(c, "signature"));
    };
    const Value& groups = get(spec, "componentGroups");
    if (groups.isArray() && !groups.asArray().empty()) {
        std::unordered_set<std::string> grouped;
        for (const auto& group : groups.asArray()) {
            lines.emplace_back("");
            lines.push_back("### " + str(get(group, "name")));
            const Value& names = get(group, "components");
            if (names.isArray()) {
                for (const auto& nameV : names.asArray()) {
                    const std::string name = str(nameV);
                    if (grouped.count(name)) continue;
                    const Value* comp = comps.find(name);
                    if (!comp || !js::truthy(*comp)) continue;
                    grouped.insert(name);
                    lines.push_back(formatSig(*comp));
                }
            }
            const Value& notes = get(group, "notes");
            if (notes.isArray())
                for (const auto& note : notes.asArray()) lines.push_back(str(note));
        }
        std::vector<std::string> ungrouped;
        for (const auto& k : comps.keys())
            if (!grouped.count(k)) ungrouped.push_back(k);
        if (!ungrouped.empty()) {
            lines.emplace_back("");
            lines.emplace_back("### Other");
            for (const auto& name : ungrouped) lines.push_back(formatSig(comps.get(name)));
        }
    } else {
        lines.emplace_back("");
        for (const auto& [k, c] : comps.entries()) lines.push_back(formatSig(c));
    }
    return join(lines, "\n");
}

std::vector<std::string> stringList(const Value& v) {
    std::vector<std::string> out;
    if (v.isArray())
        for (const auto& x : v.asArray()) out.push_back(str(x));
    return out;
}

}  // namespace

std::string generatePrompt(const Value& spec) {
    const Value& rootV = get(spec, "root");
    const std::string rootName = rootV.isNullish() ? "Root" : str(rootV);
    const Value& tools = get(spec, "tools");
    const bool hasTools = tools.isArray() && !tools.asArray().empty();
    const bool toolCalls = flag(get(spec, "toolCalls"), hasTools);
    const bool bindings = flag(get(spec, "bindings"), toolCalls);
    const bool supportsExpressions = toolCalls || bindings;

    bool usesActionExpression = false;
    const Value& components = get(spec, "components");
    if (components.isObject())
        for (const auto& [k, c] : components.asObject().entries()) {
            const std::string sig = signatureOf(c);
            if (sig.find("ActionExpression") != std::string::npos || restrictedSlot(sig)) usesActionExpression = true;
        }

    std::vector<std::string> parts;
    const Value& preamble = get(spec, "preamble");
    parts.push_back(preamble.isNullish() ? std::string(PREAMBLE) : str(preamble));
    parts.emplace_back("");
    parts.push_back(syntaxRules(rootName, supportsExpressions, bindings));
    parts.emplace_back("");
    parts.push_back(generateComponentSignatures(spec, toolCalls, bindings, usesActionExpression));

    std::vector<std::string> customFunctions;
    const Value& functions = get(spec, "functions");
    if (functions.isObject())
        for (const auto& [k, f] : functions.asObject().entries()) customFunctions.push_back(functionLine(f));
    if (flag(get(spec, "builtinFunctions"), supportsExpressions)) {
        parts.emplace_back("");
        parts.push_back(builtinFunctionsSection(customFunctions, toolCalls));
    } else if (!customFunctions.empty()) {
        parts.emplace_back("");
        parts.push_back("## Built-in Functions\n\n" + join(customFunctions, "\n"));
    }

    if (toolCalls) {
        parts.emplace_back("");
        parts.emplace_back(QUERY_SECTION);
        parts.emplace_back("");
        parts.emplace_back(MUTATION_SECTION);
    }

    std::vector<std::string> customActions;
    const Value& actions = get(spec, "actions");
    if (actions.isObject())
        for (const auto& [k, a] : actions.asObject().entries()) customActions.push_back("- " + functionLine(a));
    if (usesActionExpression) {
        parts.emplace_back("");
        parts.push_back(actionSection(toolCalls, bindings, customActions));
    } else if (!customActions.empty()) {
        parts.emplace_back("");
        parts.push_back(std::string(ACTION_HEADER) +
                        "\n\nPass one step, or Action([...]) with several steps, as a button's action.\n\nAvailable "
                        "steps:\n" +
                        join(customActions, "\n"));
    }

    if (toolCalls && bindings) {
        parts.emplace_back("");
        parts.emplace_back(INTERACTIVE_FILTERS_SECTION);
    }
    if (toolCalls) {
        parts.emplace_back("");
        parts.emplace_back(TOOL_WORKFLOW_SECTION);
    }
    if (hasTools) {
        parts.emplace_back("");
        parts.push_back(renderToolsSection(tools.asArray()));
    }
    parts.emplace_back("");
    parts.push_back(streamingRules(rootName, supportsExpressions, toolCalls));

    std::vector<std::string> examples = stringList(get(spec, "examples"));
    for (auto& e : stringList(get(spec, "toolExamples"))) examples.push_back(std::move(e));
    if (!examples.empty()) {
        parts.emplace_back("");
        parts.emplace_back("## Examples");
        parts.emplace_back("");
        for (const auto& ex : examples) {
            parts.push_back(ex);
            parts.emplace_back("");
        }
    }
    if (js::truthy(get(spec, "editMode"))) {
        parts.emplace_back("");
        parts.emplace_back(EDIT_MODE_SECTION);
    }
    if (js::truthy(get(spec, "inlineMode"))) {
        parts.emplace_back("");
        parts.emplace_back(INLINE_MODE_SECTION);
    }
    parts.push_back(importantRules(rootName, toolCalls, bindings));
    const auto rules = stringList(get(spec, "additionalRules"));
    if (!rules.empty()) {
        parts.emplace_back("");
        for (const auto& r : rules) parts.push_back("- " + r);
    }
    return join(parts, "\n");
}

std::string generateSystemPrompt(const Value& librarySpec, const Value& promptOptions) {
    Object merged;
    if (librarySpec.isObject())
        for (const auto& [k, v] : librarySpec.asObject().entries()) merged.set(k, v);
    if (promptOptions.isObject())
        for (const auto& [k, v] : promptOptions.asObject().entries()) merged.set(k, v);
    return generatePrompt(makeObject(std::move(merged)));
}

}  // namespace openui

// ─── Signatures from JSON Schema ───

namespace openui {

namespace {

std::string typeOfSchema(const Value& s);

std::string joinUnion(const std::vector<std::string>& parts) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) out += (i ? " | " : "") + parts[i];
    return out;
}

/// A ` | ` outside any brackets: the type needs parentheses before `[]`.
bool topLevelUnion(const std::string& t) {
    int depth = 0;
    for (std::size_t i = 0; i < t.size(); ++i) {
        const char c = t[i];
        if (c == '{' || c == '(' || c == '[' || c == '<')
            ++depth;
        else if (c == '}' || c == ')' || c == ']' || c == '>')
            --depth;
        else if (depth == 0 && c == '|' && i > 0 && t[i - 1] == ' ')
            return true;
    }
    return false;
}

std::string typeOfSchema(const Value& s) {
    if (!s.isObject()) return "any";
    const Object& o = s.asObject();
    if (const Value& ref = o.get("$ref"); ref.isString()) {
        const std::string& r = ref.asString();
        const auto slash = r.rfind('/');
        return slash == std::string::npos ? r : r.substr(slash + 1);
    }
    for (const char* key : {"anyOf", "oneOf"}) {
        const Value& alts = o.get(key);
        if (alts.isArray()) {
            // A nullable type prints as its inner type, as Zod's signatures do.
            std::vector<std::string> parts;
            for (const auto& a : alts.asArray()) {
                const std::string t = typeOfSchema(a);
                if (t != "null") parts.push_back(t);
            }
            return parts.empty() ? "null" : joinUnion(parts);
        }
    }
    if (const Value& c = o.get("const"); !c.isUndefined()) return json::stringify(c);
    if (const Value& e = o.get("enum"); e.isArray()) {
        std::vector<std::string> parts;
        for (const auto& v : e.asArray()) parts.push_back(json::stringify(v));
        return joinUnion(parts);
    }
    const Value& type = o.get("type");
    if (type.isArray()) {
        std::vector<std::string> parts;
        for (const auto& t : type.asArray()) {
            Object one = o;
            one.set("type", t);
            const std::string part = typeOfSchema(makeObject(std::move(one)));
            if (part != "null") parts.push_back(part);  // nullable: the inner type
        }
        return parts.empty() ? "null" : joinUnion(parts);
    }
    std::string t = type.isString() ? type.asString() : "";
    if (t == "string" || t == "boolean" || t == "null") return t;
    if (t == "number" || t == "integer") return "number";
    if (t == "array") {
        const std::string item = typeOfSchema(o.get("items"));
        return topLevelUnion(item) ? "(" + item + ")[]" : item + "[]";
    }
    if (t == "object" || o.has("properties")) {
        const Value& props = o.get("properties");
        if (props.isObject() && !props.asObject().empty()) {
            std::set<std::string> required;
            if (const Value& r = o.get("required"); r.isArray())
                for (const auto& k : r.asArray())
                    if (k.isString()) required.insert(k.asString());
            std::string out = "{";
            bool first = true;
            for (const auto& [k, v] : props.asObject().entries()) {
                const bool optional = !required.count(k) || (v.isObject() && v.asObject().has("default"));
                out += (first ? "" : ", ") + k + (optional ? "?: " : ": ") + typeOfSchema(v);
                first = false;
            }
            return out + "}";
        }
        const Value& extra = o.get("additionalProperties");
        if (extra.isObject()) return "Record<string, " + typeOfSchema(extra) + ">";
        return "Record<string, any>";
    }
    return "any";
}

std::string paramsSignature(const std::string& name, const Value& schema, const std::vector<std::string>& bindable) {
    std::string out = name + "(";
    if (schema.isObject()) {
        const Object& o = schema.asObject();
        std::set<std::string> required;
        if (const Value& r = o.get("required"); r.isArray())
            for (const auto& k : r.asArray())
                if (k.isString()) required.insert(k.asString());
        const Value& props = o.get("properties");
        bool first = true;
        if (props.isObject())
            for (const auto& [k, v] : props.asObject().entries()) {
                std::string t = typeOfSchema(v);
                if (std::find(bindable.begin(), bindable.end(), k) != bindable.end()) t = "$binding<" + t + ">";
                // Zod lists a prop with a default as required; its signature marks it optional.
                const bool optional = !required.count(k) || (v.isObject() && v.asObject().has("default"));
                out += (first ? "" : ", ") + k + (optional ? "?: " : ": ") + t;
                first = false;
            }
    }
    return out + ")";
}

}  // namespace

std::string signatureFromSchema(const std::string& name, const Value& propsSchema,
                                const std::vector<std::string>& bindable) {
    return paramsSignature(name, propsSchema, bindable);
}

std::string callSignatureFromSchema(const std::string& name, const Value& paramsSchema, const Value& returnsSchema) {
    const std::string sig = paramsSignature(name, paramsSchema, {});
    return returnsSchema.isObject() ? sig + " → " + typeOfSchema(returnsSchema) : sig;
}

}  // namespace openui

// ─── OpenUI Cloud config (lang-core parser/cloud-config.ts, validate-library.ts) ───

namespace openui {

namespace {

void collectRefIssues(const Value& node, const std::string& path, const std::set<std::string>& defNames,
                      std::vector<ChatLibraryIssue>& issues) {
    if (node.isArray()) {
        const Array& a = node.asArray();
        for (std::size_t i = 0; i < a.size(); ++i)
            collectRefIssues(a[i], path + "/" + std::to_string(i), defNames, issues);
        return;
    }
    if (!node.isObject()) return;
    const Value& ref = node.asObject().get("$ref");
    if (ref.isString()) {
        static const std::string prefix = "#/$defs/";
        const std::string& r = ref.asString();
        const bool ok = r.size() > prefix.size() && r.compare(0, prefix.size(), prefix) == 0 &&
                        defNames.count(r.substr(prefix.size()));
        if (!ok)
            issues.push_back({"unresolved-ref",
                              "Unresolvable $ref \"" + r + "\" at " + path +
                                  " — refs must be \"#/$defs/<name>\" pointing at a component in $defs.",
                              path});
    }
    for (const auto& [k, v] : node.asObject().entries()) {
        if (k == "$ref") continue;
        collectRefIssues(v, path + "/" + k, defNames, issues);
    }
}

}  // namespace

std::vector<ChatLibraryIssue> validateChatLibrary(const Value& library) {
    std::vector<ChatLibraryIssue> issues;
    if (!library.isObject()) return {{"invalid-shape", "chatLibrary must be an object.", ""}};
    const Object& lib = library.asObject();
    const Value& root = lib.get("root");
    if (!root.isUndefined() && (!root.isString() || root.asString().empty()))
        issues.push_back({"invalid-shape", "chatLibrary.root, when present, must be a non-empty string.", "root"});
    const Value& schema = lib.get("schema");
    if (!schema.isObject()) {
        issues.push_back(
            {"invalid-shape", "chatLibrary.schema must be an object with a $defs map of component schemas.", "schema"});
        return issues;
    }
    const Value& defs = schema.asObject().get("$defs");
    if (!defs.isObject() || defs.asObject().empty()) {
        issues.push_back({"invalid-shape",
                          "chatLibrary.schema.$defs must be a non-empty object keyed by component name.",
                          "schema/$defs"});
        return issues;
    }
    std::set<std::string> defNames;
    std::string available;
    for (const auto& [name, d] : defs.asObject().entries()) {
        defNames.insert(name);
        available += (available.empty() ? "" : ", ") + name;
    }
    if (root.isString() && !root.asString().empty() && !defNames.count(root.asString()))
        issues.push_back({"root-not-found",
                          "Root component \"" + root.asString() +
                              "\" was not found in schema.$defs. Available components: " + available + ".",
                          "root"});
    for (const auto& [name, def] : defs.asObject().entries()) {
        const std::string defPath = "$defs/" + name;
        if (!def.isObject()) {
            issues.push_back({"invalid-shape", defPath + " must be an object component schema.", defPath});
            continue;
        }
        const Value& properties = def.asObject().get("properties");
        if (!properties.isUndefined() && !properties.isObject())
            issues.push_back({"invalid-shape", defPath + "/properties must be an object.", defPath + "/properties"});
        const Value& required = def.asObject().get("required");
        if (!required.isUndefined()) {
            const bool okArray = required.isArray() && std::all_of(required.asArray().begin(), required.asArray().end(),
                                                                   [](const Value& r) { return r.isString(); });
            if (!okArray) {
                issues.push_back({"invalid-required", defPath + "/required must be an array of property names.",
                                  defPath + "/required"});
            } else {
                for (const auto& r : required.asArray())
                    if (!properties.isObject() || !properties.asObject().has(r.asString()))
                        issues.push_back(
                            {"invalid-required",
                             defPath + " lists required property \"" + r.asString() + "\" that is not in properties.",
                             defPath + "/required"});
            }
        }
        collectRefIssues(properties, defPath + "/properties", defNames, issues);
    }
    const Value& groups = lib.get("componentGroups");
    if (groups.isArray())
        for (const auto& g : groups.asArray()) {
            const bool shape =
                g.isObject() && g.asObject().get("name").isString() && g.asObject().get("components").isArray();
            if (!shape) {
                issues.push_back(
                    {"invalid-shape",
                     "Each componentGroups entry must be {name: string, components: string[], notes?: string[]}.",
                     "componentGroups"});
                continue;
            }
            for (const auto& c : g.asObject().get("components").asArray())
                if (!c.isString() || !defNames.count(c.asString()))
                    issues.push_back({"unknown-group-component",
                                      "Component group \"" + g.asObject().get("name").asString() +
                                          "\" references unknown component \"" + js::toString(c) + "\".",
                                      "componentGroups"});
        }
    return issues;
}

namespace {
/// pickCloudPromptOptions: examples, preamble and additionalRules when truthy; undefined when none.
Value pickCloudPromptOptions(const Value& options) {
    if (!js::truthy(options) || !options.isObject()) return Value();
    Object picked;
    for (const char* k : {"examples", "preamble", "additionalRules"}) {
        const Value& v = options.asObject().get(k);
        if (js::truthy(v)) picked.set(k, v);
    }
    return picked.empty() ? Value() : makeObject(std::move(picked));
}
}  // namespace

std::string generateCloudConfig(const Value& library, const Value& promptOptions, const std::string& instructions) {
    Object config;
    if (js::truthy(library)) {
        const auto issues = validateChatLibrary(library);
        if (!issues.empty()) {
            std::string msg = "[generateSystemPrompt] Invalid library:";
            for (const auto& i : issues) msg += " " + i.message;
            throw std::invalid_argument(msg);
        }
        Object chat;
        for (const auto& [k, v] : library.asObject().entries())
            if (k != "components") chat.set(k, v);
        config.set("chatLibrary", makeObject(std::move(chat)));
        const Value picked = pickCloudPromptOptions(promptOptions);
        if (!picked.isUndefined()) config.set("systemPromptOptions", picked);
    } else {
        if (js::truthy(promptOptions) && !pickCloudPromptOptions(promptOptions).isUndefined())
            throw std::invalid_argument(
                "[generateSystemPrompt] promptOptions requires a library — the built-in library ignores it.");
        config.set("libraryVersion", "0.1.0");
    }
    const std::string block = "]]>openui:config\n" + json::stringify(makeObject(std::move(config)));
    return instructions.empty() ? block : block + "\n" + instructions;
}

}  // namespace openui
