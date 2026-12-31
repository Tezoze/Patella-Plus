// BaseStyle.h: what every page has of the client's look is in modules/corelib/style.rcss (SetBaseStyle in Page.h). Here is what holds
// whatever the player writes there. All of it comes before the page's own styles.

#pragma once

namespace patella::ui {

// Before that file: without a font RmlUi can't show any text, and an inline element has no size.
inline constexpr const char *FirstStyle = "body { font-family: smooth; font-size: 12px; line-height: 14px; } minimap { display: block; } chat { display: block; drag: drag; }";

// After it, for a page over the game's map: the mouse goes through it, but not through its controls.
inline constexpr const char *OverlayStyle = R"(
body { overflow: hidden; pointer-events: none; }
button, input, textarea, select, tab, scrollbarvertical, scrollbarhorizontal, [data-event-click], [data-event-rightclick], [data-event-itemdrop] { pointer-events: auto; }
)";

// After it, for the modules' screen.
inline constexpr const char *ScreenStyle = R"(
body { padding: 0; overflow: hidden; }
part, map { display: block; }
)";

} // namespace patella::ui
