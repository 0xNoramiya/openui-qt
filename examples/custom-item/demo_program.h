// SPDX-License-Identifier: MIT
// The response the example streams (and the test replays): a native item bound to two $variables,
// buttons that set them, and a readout that follows them.
#pragma once

inline constexpr const char* kImageViewportProgram = R"($zoom = 1
$brightness = 0
root = Stack([title, viewport, controls, readout, tip])
title = TextContent("Image viewport", "large-heavy")
viewport = ImageViewport("test-pattern", $zoom, $brightness, 1.2)
controls = Buttons([Button("Brighter", Action([@Set($brightness, 0.3)])), Button("Zoom 2x", Action([@Set($zoom, 2)])), Button("Reset", Action([@Set($zoom, 1), @Set($brightness, 0)]))])
readout = TextContent("Zoom " + $zoom + ", brightness " + $brightness)
tip = Callout("info", "A native item", "Drag across the image: left and right change brightness, up and down zoom.")
)";
