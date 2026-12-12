# Spec notes: what a conforming renderer must reproduce

Reference: `thesysdev/openui` at commit `d347e541` (2026-12-11), `@openuidev/lang-core` 1.3.0,
`@openuidev/react-lang` 1.3.0, `@openuidev/react-ui` 0.20.3, `@openuidev/cli` 0.6.4. The npm
packages of those versions are the conformance oracle.

Paths below are relative to `packages/lang-core/src/` unless they start with `spec/` or
`packages/`. Where the build prompt, the prose spec and the source disagree, **the source wins**;
each disagreement is listed in section 12.

openui-qt ports lang-core module for module. The C++ file that implements each behaviour is named
in brackets, so this document doubles as a traceability matrix.

## 1. Source text

| # | Behaviour | Reference |
| --- | --- | --- |
| 1.1 | Input is trimmed, then fences are extracted, then comments stripped, then trimmed again. | `parser/parser.ts:513` (`preprocess`) [`preprocess.cpp`] |
| 1.2 | Fence extraction only runs when the text contains three backticks. A fence line matches `^[ \t]*```[ \t]*([\w.+-]*)[ \t]*(.*?)[ \t]*\r?$`. Code may follow the tag on the opener. An `openui-js` block is skipped. A ``` pair on one line is inline code. An unterminated block runs to the end. | `parser/parser.ts:437` |
| 1.3 | If any block starts a statement (after leading comment lines) the program is every block joined by `\n`; otherwise an unfenced statement outside the blocks wins; otherwise the blocks. A fence inside a double-quoted string on a code line is part of the string. | `parser/parser.ts:470-474` |
| 1.4 | Comments: `//` and `#` outside strings run to end of line; the kept text is `trimEnd`ed. String state carries across lines (multi-line strings). | `parser/parser.ts:478` |
| 1.5 | The lexer also skips `#` and `//` comments itself, which matters for `mergeStatements` (it does not preprocess). | `parser/lexer.ts:174` |
| 1.6 | `STATEMENT_START = /^\s*\$?[A-Za-z_]\w*\s*=(?!=)/`. | `parser/parser.ts:407` |

## 2. Lexer

| # | Behaviour | Reference |
| --- | --- | --- |
| 2.1 | Spaces, tabs and `\r` are skipped; `\n` is a token. | `parser/lexer.ts:19` |
| 2.2 | A single `&` or `|` lexes as `&&` / `||`. | `parser/lexer.ts:120-145` |
| 2.3 | Double-quoted strings are read up to the closing quote honouring `\x` pairs, then decoded with `JSON.parse` (closing quote added when unterminated). If `JSON.parse` throws (bad escape, raw control character, half a `\u` escape) the raw text minus the surrounding quotes is used. | `parser/lexer.ts:203-224` |
| 2.4 | Single-quoted strings decode only `\'`, `\\`, `\n`, `\t`; any other escaped character is kept without its backslash. | `parser/lexer.ts:228-256` |
| 2.5 | `-` starts a number only if a digit follows and the previous token is not a value (`Num Str Ident Type ) ] true false null $var @name`). `}` is *not* a value. | `parser/lexer.ts:260` |
| 2.6 | Number: `-?\d+(\.\d+)?([eE][+-]?\d*)?` and converted with JS `+text`, so a dangling exponent (`1e`) is `NaN`. | `parser/lexer.ts:282-298` |
| 2.7 | `$` + identifier is a state variable (the `$` is part of the name). `@` + identifier is a builtin-call token carrying the name without `@`. Uppercase first letter gives a `Type` token, otherwise `Ident`. `true false null` are keywords. | `parser/lexer.ts:301-379` |
| 2.8 | Any other character is skipped (`a;b` lexes as `a b`). Lexing never fails. | `parser/lexer.ts:381` |

## 3. Statements and expressions

| # | Behaviour | Reference |
| --- | --- | --- |
| 3.1 | A statement is `Ident|Type|StateVar = expr`. A line without that shape is skipped silently. | `parser/statements.ts:75` |
| 3.2 | A newline ends a statement at bracket depth 0 and ternary depth 0, unless the next non-newline token is `?` (or `:` while a ternary is open). Ternary depth increments at a depth-0 `?` and decrements at a depth-0 `:`. Unbalanced closers do not go below 0. | `parser/statements.ts:96-130` |
| 3.3 | `autoClose`: an unterminated string is closed with its own quote (preceded by `\` if the text ended mid-escape), then open brackets are closed in reverse. A mismatched closer leaves the stack alone. `wasIncomplete` is true when anything was closed. | `parser/statements.ts:21` |
| 3.4 | Pratt parser: ternary < `||` < `&&` < `== !=` < `> < >= <=` < `+ -` < `* / %` < unary < postfix. Binary operators are left-associative; the ternary's branches are parsed at precedence 0. | `parser/expressions.ts:10-75` |
| 3.5 | `Type(` is a component call unless the name is a builtin (`Count`, `Set`, ...), except `Action` which works with or without `@`. So `Count(x)` is the reference `Count` followed by stray tokens. Inside an argument list those stray tokens become further arguments (`Foo(Count(x))` has args `[Ref Count, Ref x]`). | `parser/expressions.ts:133` |
| 3.6 | `@name(` is a call; when `name` is not a builtin/step/`Action` the call is flagged `fn` (custom function or custom action, resolved later). `@name` without `(` is a reference. | `parser/expressions.ts:140-147` |
| 3.7 | Inside an expression, `$x = expr` parses to an `Assign` node (binding assignment). | `parser/expressions.ts:116-125` |
| 3.8 | Object keys and member fields accept `Ident Type Str Num` tokens (stringified), `$name` (with the `$` dropped), anything else becomes the key `?` and consumes one token. Commas are optional everywhere. | `parser/expressions.ts:279-333` |
| 3.9 | An unknown token in prefix position is consumed and yields `Null`. | `parser/expressions.ts:173` |
| 3.10 | Statement classification order: `Query(...)` whole RHS, `Mutation(...)` whole RHS, `$` LHS (state), else value. `$x = Query(...)` is a query. | `parser/parser.ts:131` |
| 3.11 | Duplicate names: the later statement wins (JS `Map.set` keeps the *first* insertion position). | `parser/parser.ts:534-540` |

## 4. Program model, entry, references

| # | Behaviour | Reference |
| --- | --- | --- |
| 4.1 | Entry: the statement named `root`; otherwise the first *value* statement whose expression is a direct call to the library's root component (fallback). | `parser/parser.ts:261` |
| 4.2 | `no-root` codes: no entry → `missing` (fatal); entry that is neither an element, a component-bearing runtime expression, nor a ref chain to a component call → `not-component` (fatal); fallback entry → `fallback`, with `severity: "warning"` only when it rendered, else `missing`. | `parser/parser.ts:366-379`, `parser/validation.ts:187` |
| 4.3 | `root = $t ? A : B` makes `rootExpression`; it is evaluated at runtime and a non-element result reports a runtime `no-root` with `statementId: "root"`. | `parser/parser.ts:352-358`, `runtime/evaluate-tree.ts:79` |
| 4.4 | Component calls get a `componentId`: the statement name for the top call, `name.n` for the nth nested call (pre-order). | `parser/parser.ts:318-327` |
| 4.5 | Refs are inlined during materialization, memoized per pass by `mode:name` unless the subtree met an unresolved ref. A ref inside its own expansion is a cycle and is unresolved. | `parser/materialize.ts:61` |
| 4.6 | Refs to `Query`/`Mutation` statements become `RuntimeRef` nodes resolved at evaluation time. | `parser/materialize.ts:69-73` |
| 4.7 | `meta.unresolved` lists every unresolved reference *occurrence* (duplicates possible); comparisons treat it as a set. | `parser/materialize.ts:62-64` |
| 4.8 | `meta.orphaned` = value statements that the entry's materialization never touched, excluding the entry, state, query and mutation statements; empty when there is no entry. Queries' and mutations' args are materialized too, so refs from them count as reached. | `parser/parser.ts:332-338, 382` |
| 4.9 | In `materializeValue`, array elements that are `Ph`, or that are `Comp`/`Ref` materializing to `null`, are dropped. Explicit `null` literals stay. | `parser/materialize.ts:327-333` |
| 4.10 | `Query`/`Mutation` in a value position → `inline-reserved`, value null. In a computed expression they stay an AST node that evaluates to null (no error). | `parser/materialize.ts:351` |
| 4.11 | Unknown component: in a value position dropped with `unknown-component`; in a computed expression kept for the error and renders nothing. | `parser/materialize.ts:235, 425` |
| 4.12 | `@unknown(...)` → `unknown-function`, value null, statement kept. | `parser/materialize.ts:216, 347` |
| 4.13 | `isReservedCall(name)` is `name in {Query, Mutation}`, so JS prototype names (`@constructor(...)`, `@toString(...)`) count as reserved calls and report `inline-reserved` instead of `unknown-function`. Reproduced. | `parser/builtins.ts:375` |

## 5. Validation against the JSON Schema

| # | Behaviour | Reference |
| --- | --- | --- |
| 5.1 | `compileSchema`: components are the keys of top-level `properties`; prop order is the key order of `$defs[C].properties`; non-component `$defs` (actions, named types) are inlined into prop schemas; `__schemaN` defs are skipped. | `parser/parser.ts:758-815` |
| 5.2 | Positional args map to props by index; excess args report `excess-args` (no severity) and are dropped. | `parser/materialize.ts:390` |
| 5.3 | Required prop absent or null: filled from schema `default` if any, else `missing-required`/`null-required` and the component is dropped (null). | `parser/materialize.ts:399` |
| 5.4 | `validateSchemaValue`: null passes; AST passes; an element is only checked for position (a plain-data slot rejects it with `type-mismatch`); a slot whose every option is a `$ref` to a component rejects data; objects check required keys (skipped while partial) and recurse; arrays require arrays and prune invalid items; scalars check `type`; enums/`const` check membership, deferred while partial. | `parser/validation.ts:250-414` |
| 5.5 | Edge rule: invalid value → schema default if any, else required → parent invalid, optional → removed; array items always pruned. | `parser/validation.ts:225` (`resolveInvalidValue`) |
| 5.6 | Custom function/action literal args are checked at parse time with the same codes; an invalid custom action becomes `Action([])`, an invalid function call becomes `Null`. Any error on an action's args voids it, even with a default. | `parser/materialize.ts:115-175` |
| 5.7 | Error messages are fixed templates. | `parser/validation.ts:144` |

## 6. Evaluation

| # | Behaviour | Reference |
| --- | --- | --- |
| 6.1 | `toNumber`: number as is; string via JS `Number()` with NaN → 0 (so `"Infinity"` is Infinity, `" 12 "` is 12, `"0x1A"` is 26, `""` is 0); `true` 1; else 0. | `parser/builtins.ts:25` |
| 6.2 | `+` concatenates when either side is a string (null/undefined → `""`, other values via JS `String()`); else numeric. `/` and `%` by 0 give 0. `==`/`!=` are JS loose equality. `&&`/`||` return the deciding operand. | `runtime/evaluator.ts:186-227` |
| 6.3 | Member: null → null; array: `.length` is the count, otherwise pluck with `?? null`; anything else `obj[field]` (strings expose `length` and indices). Index: null object or index → null; arrays index by `toNumber`; others by `String(idx)`. | `runtime/evaluator.ts:252-275` |
| 6.4 | Built-ins (`Count First Last Sum Avg Min Max Sort Filter Round Abs Floor Ceil Each`) are the only ones; their args are named but not validated. `@Sort` compares numerically when both sides are numbers or numeric non-empty strings, else `localeCompare`; non-arrays are returned unchanged. `@Filter` unknown op matches nothing. `@Round` uses `Math.round(n*10^d)/10^d` (half up). | `parser/builtins.ts:51-213` |
| 6.5 | `@Each(arr, var, tpl)` substitutes the loop variable into the template AST before evaluation (so deferred actions capture the element), shadows statements, and evaluates each element's element props. | `runtime/evaluator.ts:481, 560` |
| 6.6 | Custom function: explicit null for an optional param is dropped so its default applies; a required arg null with no default → null silently; schema violations → `runtime-error` and null; a throw → `runtime-error`; return value checked against `returns`. | `runtime/evaluator.ts:345-410` |
| 6.7 | Prop evaluation: a `$var` in a bindable prop becomes a binding marker `{__reactive:"assign", target}`; elsewhere its value. An exception in a prop reports `runtime-error` and keeps the raw value. | `runtime/evaluate-prop.ts`, `runtime/evaluate-tree.ts:50` |
| 6.8 | Every action call evaluates to an ActionPlan of one step; `Action([...])` flattens plans and stray step objects, dropping anything else. Custom steps not produced by a real call are dropped (data cannot pose as an action). | `runtime/evaluator.ts:418-446` |
| 6.9 | `@Run(x)` needs a `RuntimeRef`; `@Set` needs a `StateRef` target and keeps the value AST; `@Reset` keeps only `StateRef` args; invalid → empty step list. | `runtime/evaluator.ts:449` |

## 7. State

| # | Behaviour | Reference |
| --- | --- | --- |
| 7.1 | State defaults are materialized and, if they are expressions using only built-in functions, evaluated once with earlier defaults; library functions/actions make them null. | `parser/parser.ts:103` |
| 7.2 | Any `$name` referenced anywhere but not declared is auto-declared null, except a `$name` that ends a still-streaming buffer (it may grow). | `parser/parser.ts:229-247, 702` |
| 7.3 | Store `initialize(defaults, persisted)`: persisted values win and clear the pristine mark; a default replaces only a missing or still-pristine value; keys are never deleted. | `runtime/store.ts:81` |
| 7.4 | `initialState`: `$` keys are persisted bindings, other keys are form state written as is. Declared defaults never fire `onStateUpdate`. | `runtime/renderer/state.ts:143` |
| 7.5 | Field writes store `{ value, componentType }` under the form object (`store[formName][name]`) or at page level (`store[name]`). | `runtime/renderer/state.ts:48` |
| 7.6 | `getFormPayload(formName)`: `{ [formName]: store[formName] }` when that form has data, otherwise the whole store snapshot. | `runtime/renderer/state.ts:65` |
| 7.7 | Validation rules: `required email url numeric min max minLength maxLength pattern`; all but `required` skip empty values; first failure wins; unknown rule types are skipped. | `utils/validation.ts:51, 155` |
| 7.8 | `applyDefault` persists a component default only after streaming and only when no value exists. | `runtime/renderer/state.ts:89` |

## 8. Queries and mutations

| # | Behaviour | Reference |
| --- | --- | --- |
| 8.1 | **When queries execute.** Never while streaming (or while a framed bundle is incomplete). At stream end and on every commit whose store snapshot changed, all query statements are re-evaluated into nodes; a node fetches when its cache entry has no data, has not failed, and is not in flight. | `runtime/renderer/runtime.ts:197, 336` |
| 8.2 | **Refetch on `$variable` change.** `deps` are the `$vars` read by the *materialized* args (refs inlined), so a `$var` reached through a referenced statement counts. The cache key is `tool::stableStringify(args)::stableStringify(deps)`; a changed key fetches. State read only by the tool-name expression changes the key through the tool name. | `parser/parser.ts:192-197`, `runtime/queryManager.ts:138` |
| 8.3 | **Caching.** Cache entries are shared by every query with the same key; the previous key's data stays visible while the new key loads; a stale response (key changed meanwhile) is discarded; an entry no query references is deleted. A failed entry is not refetched until `invalidate` or the refresh timer. | `runtime/queryManager.ts:234-320` |
| 8.4 | **Waiting.** A query that reads another query's result waits until that one has data; readers re-evaluate after each fetch, bounded by the statement count; mutual reads are a `query-cycle` parse error and never run. | `runtime/queryManager.ts:358, 424`, `parser/parser.ts:79` |
| 8.5 | Refresh interval (4th arg, seconds) sets a timer that refetches when not in flight and not waiting. | `runtime/queryManager.ts:432-446` |
| 8.6 | `getResult` is the data, else the previous key's data, else the evaluated defaults. Unknown query → null. | `runtime/queryManager.ts:473` |
| 8.7 | Mutations register as `{status:"idle"}`; a tool-name change resets to `{status:"idle", data:null, error:null}`. | `runtime/queryManager.ts:520-541` |
| 8.8 | **Mutation failure semantics.** `fireMutation` resolves `false`, which stops the remaining actions, when: no tool provider, unknown mutation, already `loading` (double submit), the tool throws (status `error`, `error` = message, plus a `tool-not-found`/`mcp-error`/`tool-error` error object), or the manager was disposed mid-flight. | `runtime/queryManager.ts:544-610`, `runtime/renderer/actions.ts:96` |
| 8.9 | Tool resolution: function map is case-sensitive, a missing name throws `ToolNotFoundError(name, Object.keys(map))`; an MCP client result with `isError` throws `McpToolError`, else `structuredContent`, else joined text parsed as JSON or kept as a string, else null. | `runtime/renderer/tools.ts:36`, `runtime/mcp.ts:56` |
| 8.10 | Query error objects: `{source:"query", statementId, component:"Query", toolName, code, message, hint?}`; mutation: `source:"mutation"`, `component:"Mutation"`. | `runtime/queryManager.ts:280-300, 565-600` |

## 9. Actions

| # | Behaviour | Reference |
| --- | --- | --- |
| 9.1 | Steps run in order. `@Run` mutation: args evaluated at run time, awaited, plan halts on `false`. `@Run` query: `invalidate`, never halts. | `runtime/renderer/actions.ts:85-101` |
| 9.2 | `@Set` evaluates the value AST when the step runs; `@Reset` writes the declared default (or null) with the pristine flag. | `runtime/renderer/actions.ts:128-145` |
| 9.3 | **ActionEvent schema**: `{ type, params, humanFriendlyMessage, formState, formName }`. `continue_conversation`: `params = { context }` only when context is not undefined; `open_url`: `params = { url }`, empty message; custom: `type = name`, `params` keyed by param names, empty message. `formState` is read per step. | `runtime/renderer/actions.ts:102-127` |
| 9.4 | No action prop → `continue_conversation` with the label. Legacy `{type, params}` objects are delivered as is (with `url`/`context` hoisted into params) unless `type` names a custom action. | `runtime/renderer/actions.ts:61-79, 150` |
| 9.5 | While a framed bundle is incomplete, actions do nothing. | `runtime/renderer/actions.ts:57` |

## 10. Errors

| # | Behaviour | Reference |
| --- | --- | --- |
| 10.1 | **Error object**: `{ source: parser|runtime|query|mutation, code, message, statementId?, component?, path?, toolName?, hint?, severity?: "warning" }`. Parser errors are enriched with hints: available components, the signature (`Signature: C(a*, b)` and a note that `*` marks required), or `Declare as a top-level statement: myVar = Query(...)`. Empty `path` is omitted. | `parser/types.ts`, `parser/enrich-errors.ts:25` |
| 10.2 | Order: parse error, `parse-failed` (text present but zero statements), parser errors, runtime errors, render errors, query/mutation errors. | `runtime/renderer/errors.ts:93-125` |
| 10.3 | While streaming the list is cleared (an empty list is emitted once if the last one was not empty). After the stream, a list is emitted only when its JSON differs from the last one. | `runtime/renderer/errors.ts:83-133` |
| 10.4 | `parse-exception` wraps a parser crash; `render-error` wraps a component crash and is ignored while streaming. | `runtime/renderer/runtime.ts:43-56`, `runtime/renderer/errors.ts:47` |

## 11. Message protocol and editing

| # | Behaviour | Reference |
| --- | --- | --- |
| 11.1 | `parseMessage`: no `]]>` → all content, a streaming last line that is a prefix of `]]>openui:` is held back. A mid-line `]]>openui:content` starts a new line (retry). Sections split on `^]]>openui:[a-z]+(\?.*)?$`; last `content` wins; text before the first marker is content only if there is none; `context` after the winner is JSON-parsed or kept raw; `end` after the winner sets `end`. | `message.ts:67` |
| 11.2 | The renderer runs `parseResponseBundle` → `parseMessage` before parsing, so marker lines never reach the parser. | `runtime/renderer/response.ts` |
| 11.3 | `mergeStatements(existing, patch)`: both texts are split with the parser's own lexer/splitter (no comment preprocessing; the lexer skips comments); only the patch has fences stripped. Empty existing → patch statements joined; empty patch → existing unchanged. Patch statements replace by name (position kept) or append; `name = null` deletes (state too). Then statements unreachable from `root` (following `Ref`/`RuntimeRef` names) are removed unless the name starts with `$`; no `root` → no GC. | `parser/merge.ts:91` |

## 12. Disagreements (source wins)

| # | Build prompt / prose says | Source does | openui-qt follows |
| --- | --- | --- | --- |
| D1 | "excess args dropped with a warning" | `excess-args` is an error with no `severity`; only the `no-root` fallback is a warning (`parser/validation.ts:187`). | Source. The correction message includes `excess-args`. |
| D2 | "unresolved children removed from arrays (never null holes)" | Unresolved refs and dropped components are removed, but an explicit `null` literal element is kept (`parser/materialize.ts:331`). | Source. |
| D3 | "`$variables` always kept" in merges | GC never removes `$` statements, but a patch line `$x = null` deletes the declaration (`parser/merge.ts:112`). The store key survives. | Source. |
| D4 | overview.md §2.10: "A `$variable` reached only through another statement does not [refetch]." | Deps are collected after refs are inlined, so it does (`parser/parser.ts:192`); language.md §6.1 agrees with the source. | Source. |
| D5 | "Output must match `generatePrompt`" | `generatePrompt(spec)` is deprecated; the entry point is `generateSystemPrompt({ library, promptOptions })` (spec/prompt.md §4.1). | Both are implemented and diffed. |
| D6 | "Errors are held until the stream ends" | Parser errors are computed on every chunk but the reporter clears and suppresses them while streaming; runtime evaluation still happens. | Source: same reporter state machine. |
| D7 | "stored-message markers ... handled by the parser" | Markers are handled by `parseMessage` in the renderer runtime, not by `createParser().parse`. | Core has a separate `parseMessage`; the CLI and Renderer apply it first, exactly as `createRendererRuntime` does. |
| D8 | "Mutation failure stops the remaining actions" | Also stops on: no tool provider, unregistered mutation, a mutation already loading (`runtime/queryManager.ts:548-554`). | Source. |
| D9 | Prompt: per-chunk cost scales with new text | The reference streaming parser re-runs `preprocess` and full materialization of the reachable tree every chunk (`parser/parser.ts:584, 708`). | openui-qt keeps the reference result bit for bit but caches more (see `docs/STREAMING.md`). |
| D10 | language.md §1.4 rule 3: a ternary is open "until the first complete operand after its matching `:`" | The splitter decrements ternary depth at the `:` itself, so `a ? b :\n c` splits after `:` (`parser/statements.ts:108`). | Source (the fixtures only cover the `?`-leading continuation). |
| D11 | The build prompt: "the final streamed result must equal a one-shot parse of the full text" | lang-core's stream parser reports `meta.statementCount` as the number of statement *definitions* it completed (`completedCount++` per statement, `parser/parser.ts:575`), the batch parser as the number of distinct names (`stmtMap.size`, `parser/parser.ts:540`). A program that redefines a name streams to a count one higher per redefinition; every other field is identical. Second case: when the text *ends* inside an unclosed statement that redefines a completed name (truncated output), the stream keeps the completed definition (`parser/parser.ts` pending-statement rule) while the batch parser lets the truncated one win. Third case: the stream continues a statement onto a line that starts with `?` (or `:` inside a ternary) after skipping only spaces, tabs and newlines (`scanNewCompleted`, `parser/parser.ts`), while the lexer drops every character it has no token for (`parser/lexer.ts`). A line such as `  \x01? a` therefore continues the statement in the batch parse and ends it when streamed. | Source: openui-qt matches each parser exactly; the stream-vs-batch invariant (harness and fuzzers) applies to text that ends complete, ignores `statementCount`, and is not checked where the two parsers split statements differently (`fuzz/fuzz_stream.cpp`). Found by the conformance harness; the third case by `fuzz_stream` in CI. Reported upstream: [#1940](https://github.com/thesysdev/openui/issues/1940) (the count, by another entrant), [#1944](https://github.com/thesysdev/openui/issues/1944) (the truncated redefinition), [#1945](https://github.com/thesysdev/openui/issues/1945) (the line start). |
| D12 | Source at d347e541: `runtime/renderer/response.ts` returns `{ program, scripts, complete, isBundle, error }` | The published `@openuidev/react-lang` 1.3.0 (`src/responseBundle.ts`) also returns `metadata: { name? }`, read from the content marker's `name` attribute when the response is framed. | The shipped package: `ResponseBundle::metadata`. The harness's `message` area runs react-lang's own bundled function as the oracle. |
| D13 | react-ui DatePicker stores JS `Date` objects (single) or `{from, to}` of Dates | A `Date` does not survive the JSON round trip of persisted state (`stateUpdated` → `initialState`), and react-ui does not parse it back. | openui-qt stores ISO dates (`"2026-03-14"`, or `{from, to}` of them). |
| D14 | lang-core evaluates every occurrence of an element with dynamic props, with no limit | Statements that reference each other repeatedly (`a1 = Stack([a0, a0])`, …) describe a tree exponentially larger than their text: 30 lines are 2³⁰ elements, which exhausts memory (a browser tab or a desktop app). Found by fuzzing. | `EvaluationContext::maxElements` (default 20 000 per render): past it, elements come back empty and one `tree-too-large` runtime error is reported. Conformance is unaffected (no corpus program comes near it). D17 extends this to all evaluation work. |
| D15 | none (renderer) | The same fan-out multiplies delegates even when elements are shared, and Qt takes about a second to lay out 20 000 characters of text. | `Renderer.maxNodes` (default 2 000) caps the delegates one response creates and reports a render error past it. `Renderer.maxTextLength` (default 20 000 UTF-16 units) cuts longer strings given to components for display, ending them in "…"; actions, form state and the store keep full values. `openui-parse` streams its JSON output, so a huge result never sits in memory. |
| D16 | lang-core walks, prints and compares an expression node once per path | A materialized expression shares nodes: each catalog call's `mappedProps` holds the very nodes in its `args`, and an inlined reference appears wherever it is used. `walkAST` therefore takes 2^depth steps, and `JSON.stringify` throws `Invalid string length`; fuzzing found a 157-byte program that took lang-core 1.8 s to parse. | Same results, linear cost: `walkAst` visits each node once (every caller collects into a set or an any/all flag, so first-visit order and results are unchanged); the JSON writer builds each node's shape once and streams the expansion; `deepEquals` compares AST nodes, plans and bindings as graphs (`json::samePrintedForm`). Text that is genuinely too long stops cleanly: `json::write` has `maxBytes`, `openui-parse` exits 4 past `--max-output` (default 512 MiB), and its JSONL mode answers `result-too-large`, which the harness scores as agreeing with lang-core's `RangeError`. Every other place that prints a value that can hold a plan (a plan prints its expressions) is bounded at `json::kMaxSharedText`, 16 MiB, checked with `json::printsWithin` (which keeps no text): a query whose arguments, defaults or dependencies print past it fails alone (D18); an action whose item context does is not sent, as when lang-core's `JSON.stringify` throws in the click handler; `jsonToOpenUI` throws `std::length_error`; QML receives null for such a value. |
| D17 | lang-core has no limit on materialization or evaluation work | Statements that reference each other repeatedly describe a value exponentially larger than their text. lang-core memoizes a statement's materialized value, but not while any reference below it is unresolved, which is every chunk of a stream; nested `@Each` and shared expressions are evaluated once per path; a string can double per step. Each of these exhausted memory in testing. | Budgets measured in `valueWeight` (1 per node, 1 per 16 string bytes, a shared part counted each time it appears; every array, object and element records it when made). Materialization stops past 250 000 with one `program-too-large` issue, the rest materializing as null; the largest example program needs about 5 000. Evaluation stops past 500 000 steps or a value of weight 2 000 000 (`EvaluationLimits`, settable per runtime in `RendererOptions::limits`) with one `evaluation-too-large` runtime error; a 1 000-row table with a few expressions per row takes 43 000 steps, and at about a microsecond a step the limit bounds a render to a few tenths of a second (2 000 000 allowed over a second, which fuzzing flagged with 14 nested `@Each`); string concatenation is checked before it copies. Every `evaluate()` entry point has a budget, not only `evaluateRoot`. Below the limits, output is identical to lang-core's; CONFORMANCE.md shows no corpus program near them. The budget counts what lang-core would materialize, but the work done is far less: a statement with unresolved references is memoized too, with what materializing it again would report (its unresolved names and issues, in order) and with its context (the statements it reached, and which of those it found already being materialized, a cycle), and reused only where materializing it again would come out the same (`materialize.hpp`). A streamed 40-level fan-out with transient cycles (fuzzing found it) takes 1.2 ms a chunk on average and 6 ms at worst, where it took 35 ms on average and 80 ms at worst (release build). Tests and fuzzers check it against lang-core's memo alone on every streamed prefix. |
| D18 | lang-core throws out of the commit when a query's or mutation's tool, arguments, defaults or refresh interval fail to evaluate | The exception reaches whatever drives the runtime: React's error boundary in a browser, and here the caller's event loop, which ends the process. Found by fuzzing (`Query(@constructor(), …)`). | The query does not run and reports a `runtime-error` (`source: "query"`) as its error, `Query <id> could not be evaluated: <reason>`; the rest of the response renders, and the next edit that fixes it runs it. A mutation whose tool name fails to evaluate gets no name, so firing it reports `tool-not-found`. |
| D19 | lang-core has no limit on nesting | Each level of nesting is a level of recursion when parsing, materializing and evaluating. lang-core stops when the JavaScript call stack runs out: a `RangeError` the innermost prop catches while evaluating, or that ends the parse. In C++ the same exhaustion ends the process. A state whose default holds an element that reads that state nests without end when evaluated (fuzzing found it: `$q = root`, with `$q` inside `root`, created mid-stream). | The expression parser stops 2 000 levels deep and reads the rest of the statement as null. Evaluation stops 256 nested evaluations deep (`EvaluationLimits::maxDepth`, settable in `RendererOptions::limits`): the innermost prop fails with a `runtime-error`, `evaluation nests deeper than 256 levels (…)`, the rest renders, and a query whose arguments fail this way fails alone (D18). An element tree about 250 levels deep evaluates in full. Measured in release builds (GCC, Linux): a self-reading state is stopped safely on a 512 KiB stack, and a program nested 300 levels deep parses and renders on 1 MiB, the Windows default for a main thread; deeper programs need more, so this project's Windows executables reserve 8 MiB, as Linux and macOS give. Apps that render untrusted text on Windows should do the same (`/STACK:8388608`). |
## 13. JavaScript semantics the C++ core must emulate

- **Object key order**: integer-like keys (`"0"`, `"12"`, canonical array indices) come first in ascending numeric order, then other keys in insertion order. This shows in evaluated objects, JSON output and `Object.keys`. [`value.cpp`, `JsObject`]
- `__proto__` as an object-literal key is not an own property after `o[k] = v`. [`materialize.cpp`]
- `undefined` versus `null`: member access can produce `undefined`; `JSON.stringify` drops undefined object members and writes `null` in arrays. [`Value::Undefined`]
- `Number::toString` (shortest round-trip, exponent rules at 1e21 and 1e-7) for string concatenation and JSON. [`jsnum.cpp`]
- `Number(string)` (whitespace trim, hex/octal/binary prefixes, `Infinity`, empty → 0). [`jsnum.cpp`]
- `IsLooselyEqual`, `String()` of arrays (`join(",")`, nested, null → empty) and objects (`[object Object]`). [`jsops.cpp`]
- String length and indexing are in UTF-16 code units. [`utf.cpp`]
- `localeCompare` with no locale: ICU root collation in Node. The core uses a portable approximation (case-insensitive primary, lowercase first on ties, digits before letters); the oracle and the core agree on the ASCII fixtures. Divergences are listed in `CONFORMANCE.md`.
- Regular expressions for `pattern` rules use `std::regex` ECMAScript grammar, which covers the subset the spec requires (spec §5.4).
