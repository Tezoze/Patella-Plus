// PageCheck.h: reads a page before RmlUi does and names what is wrong in it. RmlUi would say it only when it comes to that part,
// a row of a list or a click, or not at all.

#pragma once

#include "ui/Page.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace patella::ui {

struct TPageCheck {
	std::string_view FileName; // as the messages have it
	const TPageData *Data = nullptr;
	const std::vector<std::string> &Actions;
	std::function<std::string(std::string_view Name)> Picture; // what is wrong with a picture; empty: nothing
	bool IsScreen = false;                                     // scripts look for elements by their id, and the client has parts there
};

// At most Most messages: "tracker.rml:3: no value "gaind"; there are: gained, perHour".
[[nodiscard]] std::vector<std::string> CheckPage(const std::string &Rml, const TPageCheck &Check, std::size_t Most);

// The page without its <body>'s inside: what its styles are read from. The lines stay.
[[nodiscard]] std::string HeadOf(const std::string &Rml);

} // namespace patella::ui
