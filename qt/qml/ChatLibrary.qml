// SPDX-License-Identifier: MIT
// react-ui's `openuiChatLibrary` (chat-tuned root and prompt), sharing the default delegates.
pragma Singleton
import QtQuick
import OpenUI

Library {
    source: Qt.resolvedUrl("library/openui-chat.json")
    delegates: Qt.resolvedUrl("components/")
}
