// SPDX-License-Identifier: MIT
// The OpenUI message protocol (language.md §7): `]]>openui:content?k=v`, `]]>openui:context`,
// `]]>openui:end` marker lines around a stored response (lang-core message.ts), and the OpenUI
// Cloud scripts section (runtime/renderer/response.ts).
#pragma once

#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "openui/value.hpp"

namespace openui {

struct ParsedMessage {
    /// Body of the last `content` section, or the whole text when there is none.
    std::string content;
    /// Body of the `context` section: parsed JSON, else the raw text. null when absent.
    Value context = nullptr;
    /// Attributes of the winning `content` marker.
    Object attributes;
    /// An `end` line follows the winning `content` section.
    bool end = false;
};

/// Split a stored message. With `streaming`, a last line that may still become a marker (or a
/// mid-line `]]>openui:con…` of a regenerated response) is held back.
ParsedMessage parseMessage(std::string_view raw, bool streaming = false);

struct BuildMessageInput {
    std::string content;
    /// Written as is when a string, else as JSON. Omitted when null or undefined.
    Value context;
    Object attributes;
    bool end = false;
};

std::string buildMessage(const BuildMessageInput& input);

/// What `parseResponseBundle` returns: the program to parse and the gates around it.
struct ResponseBundle {
    std::string program;
    /// `{ name? }`: the content marker's `name` attribute when framed (react-lang 1.3).
    Object metadata;
    std::set<std::string> scripts;
    bool complete = true;
    /// Framed (markers or a scripts section): actions wait until it is complete.
    bool isBundle = false;
    std::optional<std::string> error;
    std::optional<std::string> scriptRevision;
};

ResponseBundle parseResponseBundle(std::string_view response, bool streaming);

/// `encodeURIComponent` as URLSearchParams writes it (`+` for space, `!'()~` escaped).
std::string encodeAttribute(std::string_view s);
/// The inverse; returns the input unchanged when it is not valid percent-encoding.
std::string decodeAttribute(std::string_view s);

}  // namespace openui
