// BaseStyle.h: the client's style sheet; it comes before a page's own, which may change all of it.

#pragma once

namespace patella::ui {

inline constexpr const char *BaseStyle = R"(
body {
	display: block; box-sizing: border-box; width: 100%; height: 100%; padding: 4px; overflow: hidden auto;
	font-family: smooth; font-size: 12px; line-height: 14px; color: #b0b0b0;
}
div, p, h1, h2, h3, h4, h5, h6, ul, ol, li, form, tabset, tabs, panels, panel { display: block; }
h1, h2, h3, h4, h5, h6 { color: #ffffff; margin: 2px 0; }
strong, b { color: #ffffff; }
ul, ol { margin: 2px 0; }
li { margin-left: 8px; }
hr { display: block; height: 1px; margin: 4px 0; background-color: #707070; }
table { box-sizing: border-box; display: table; width: 100%; }
tr { box-sizing: border-box; display: table-row; }
td, th { box-sizing: border-box; display: table-cell; padding: 0 2px; }
th { color: #ffffff; }
col { box-sizing: border-box; display: table-column; }
colgroup { display: table-column-group; }
thead, tbody, tfoot { display: table-row-group; }
img, item, outfit { display: inline-block; vertical-align: middle; }

button, input.button, input.submit, input.reset, tab {
	display: inline-block; box-sizing: border-box; height: 20px; padding: 3px 8px; vertical-align: middle; white-space: nowrap;
	decorator: skin(button); font-family: small; line-height: 14px; color: #ffffff; text-align: center;
}
button:active, input.button:active, input.submit:active, input.reset:active, tab:selected { decorator: skin(button-down); padding: 4px 7px 2px 9px; }
button:disabled, input:disabled, textarea:disabled, select:disabled { color: #707070; }

input.text, textarea, select {
	display: inline-block; box-sizing: border-box; width: 100px; height: 20px; padding: 3px; vertical-align: middle;
	decorator: skin(field); color: #e0e0e0; caret-color: #ffffff; text-align: left;
}
textarea { width: 100%; height: 62px; }
selection { background-color: #808080; color: #ffffff; }
input.checkbox, input.radio { display: inline-block; width: 12px; height: 12px; vertical-align: middle; decorator: skin(check-off); }
input.checkbox:checked, input.radio:checked { decorator: skin(check-on); }
input.range { display: inline-block; width: 100px; height: 12px; vertical-align: middle; }
input.range slidertrack { height: 12px; decorator: skin(field); }
input.range sliderbar { width: 12px; height: 12px; decorator: skin(button); }
input.range sliderarrowdec, input.range sliderarrowinc { width: 0; height: 0; }

select selectvalue { height: 14px; margin-right: 14px; }
select selectarrow { width: 12px; height: 12px; margin-top: 1px; decorator: skin(scroll-down); }
select selectbox { box-sizing: border-box; max-height: 142px; padding: 1px; background-color: #363636; border: 1px #707070; }
select selectbox option { display: block; padding: 0 3px; white-space: nowrap; }
select selectbox option:hover, select selectbox option:checked { background-color: #585858; color: #ffffff; }

progress { display: inline-block; box-sizing: border-box; width: 100px; height: 8px; vertical-align: middle; border: 1px #000000; background-color: #282828; }
progress fill { background-color: #b0b0b0; }

scrollbarvertical { width: 12px; }
scrollbarhorizontal { height: 12px; }
scrollbarvertical slidertrack { width: 12px; decorator: skin(scroll-back); }
scrollbarhorizontal slidertrack { height: 12px; decorator: skin(scroll-back); }
scrollbarvertical sliderbar { width: 12px; min-height: 12px; decorator: skin(scroll-bar); }
scrollbarhorizontal sliderbar { height: 12px; min-width: 12px; decorator: skin(scroll-bar); }
scrollbarvertical sliderarrowdec { width: 12px; height: 12px; decorator: skin(scroll-up); }
scrollbarvertical sliderarrowinc { width: 12px; height: 12px; decorator: skin(scroll-down); }
)";

// After BaseStyle, for a page over the game's map: the mouse goes through it, but not through its controls.
inline constexpr const char *OverlayStyle = R"(
body { overflow: hidden; pointer-events: none; }
button, input, textarea, select, tab, scrollbarvertical, scrollbarhorizontal, [data-event-click], [data-event-rightclick] { pointer-events: auto; }
)";

// After BaseStyle, for the modules' screen.
inline constexpr const char *ScreenStyle = R"(
body { padding: 0; overflow: hidden; }
part, map { display: block; }
)";

} // namespace patella::ui
