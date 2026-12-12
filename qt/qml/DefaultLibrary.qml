// SPDX-License-Identifier: MIT
// react-ui's `openuiLibrary`, with a native delegate per component.
pragma Singleton
import QtQuick
import OpenUI

Library {
    source: Qt.resolvedUrl("library/openui.json")
    delegates: Qt.resolvedUrl("components/")
}
