# Run in RmlUi's source folder after it is unpacked (cmake/RmlUi.cmake). A page of some 200 characters can keep RmlUi busy for
# hours, because each layer of some layouts doubles the work, and nothing in it knows a limit. So the places that can take
# long ask for the time, and those that create elements or read styles ask what a page may have. src/ui/Library.cpp answers.
# When the time is up, an element is laid out as an empty box and the layout ends in the normal way, without an exception.
# Each edit must find its text as often as said: an update of RmlUi that changes one of them stops the configure.

cmake_minimum_required(VERSION 3.28)

include("${CMAKE_CURRENT_LIST_DIR}/SourceEdit.cmake")

# ---- The time ----

# Flexboxes, tables, floats, inline blocks and absolute boxes: each formats its children more than once.
patella_edit(Source/Core/Layout/FormattingContext.cpp 1
"namespace Rml {
"
"namespace Rml {

bool PatellaOutOfTime(); // Patella
")
patella_edit(Source/Core/Layout/FormattingContext.cpp 1
"	if (element->IsReplaced())
"
"	if (element->IsReplaced() || PatellaOutOfTime()) // Patella
")
patella_edit(Source/Core/Layout/ReplacedFormattingContext.cpp 1
"namespace Rml {
"
"namespace Rml {

bool PatellaOutOfTime(); // Patella
")
patella_edit(Source/Core/Layout/ReplacedFormattingContext.cpp 1
"	if (element->HasChildNodes())
"
"	if (element->HasChildNodes() && !PatellaOutOfTime()) // Patella
")

# Every rule for every element.
patella_edit(Source/Core/StyleSheetNode.cpp 1
"bool StyleSheetNode::IsApplicable(const Element* element, const Element* scope) const
{
"
"bool PatellaOutOfTime(); // Patella

bool StyleSheetNode::IsApplicable(const Element* element, const Element* scope) const
{
	if (PatellaOutOfTime())
		return false;
")

# A line of text, word by word, and a word that is cut letter by letter.
patella_edit(Source/Core/ElementText.cpp 1
"void ElementText::OnRender()
"
"bool PatellaOutOfTime(); // Patella

void ElementText::OnRender()
")
patella_edit(Source/Core/ElementText.cpp 1
"	while (token_begin != string_end)
	{
		String token;
"
"	while (token_begin != string_end)
	{
		if (PatellaOutOfTime()) // Patella
			return true;
		String token;
")
patella_edit(Source/Core/ElementText.cpp 1
"					while (true)
					{
"
"					while (true)
					{
						if (PatellaOutOfTime()) // Patella
							return true;
")

# The letters of a text, which are made when it is first drawn: not for one above or below what is seen, and not without time.
patella_edit(Source/Core/ElementText.cpp 1
"	// Regenerate the geometry if the colour or font configuration has altered.
"
"	if (geometry_dirty) // Patella
	{
		const FontMetrics& metrics = GetFontEngineInterface()->GetFontMetrics(font_face_handle);
		const Rectanglei region = render_manager.GetScissorRegion().Valid() ? render_manager.GetScissorRegion() : Rectanglei::FromSize(render_manager.GetViewport());
		const float top = GetAbsoluteOffset().y;
		const bool is_seen = std::any_of(lines.begin(), lines.end(), [&](const Line& line) {
			return top + line.position.y + metrics.descent + 1.f >= float(region.Top()) && top + line.position.y - metrics.ascent - 1.f <= float(region.Bottom());
		});
		if (!is_seen || PatellaOutOfTime())
			return;
	}

	// Regenerate the geometry if the colour or font configuration has altered.
")
# text-overflow: a word shorter by one letter, again and again.
patella_edit(Source/Core/ElementText.cpp 1
"			for (; text_overflows_on_line(line) && view && view.get() != line.text.c_str(); --view)
"
"			for (; text_overflows_on_line(line) && view && view.get() != line.text.c_str() && !PatellaOutOfTime(); --view) // Patella
")

# An expression for each of many rows.
patella_edit(Source/Core/DataExpression.cpp 1
"class DataParser;
"
"class DataParser;

bool PatellaOutOfTime(); // Patella
String PatellaCut(String text);
")
patella_edit(Source/Core/DataExpression.cpp 1
"		while (i < program.size())
		{
"
"		while (i < program.size())
		{
			if (PatellaOutOfTime()) // Patella
				return false;
")

# ---- Sizes ----

# A variable that names two others, forty times.
patella_edit(Source/Core/ElementStyle.cpp 1
"	for (int i = 0; looping; i++)
	{
"
"	for (int i = 0; looping; i++)
	{
		if (value.size() > 4096) // Patella
			return false;
")

# Brackets inside each other: the parser calls itself.
patella_edit(Source/Core/DataExpression.cpp 1
"	RMLUI_ZoneScopedN(\"DataExpression::Parse\");
"
"	RMLUI_ZoneScopedN(\"DataExpression::Parse\");
	if (expression.size() > 500) // Patella
	{
		Log::Message(Log::LT_WARNING, \"An expression may have at most 500 characters.\");
		return false;
	}
")
patella_edit(Source/Core/DataExpression.cpp 1
"				R = Variant(L.Get<String>() + R.Get<String>());"
"				R = Variant(PatellaCut(L.Get<String>() + R.Get<String>())); // Patella")
patella_edit(Source/Core/DataViewDefault.cpp 1
"String DataViewText::BuildText() const
{
	size_t reserve_size = text.size();

	for (const DataEntry& entry : data_entries)
		reserve_size += entry.value.size();

	String result;
	result.reserve(reserve_size);

	size_t previous_index = 0;
	for (const DataEntry& entry : data_entries)
	{
"
"String PatellaCut(String text); // Patella

String DataViewText::BuildText() const
{
	String result;

	size_t previous_index = 0;
	for (const DataEntry& entry : data_entries)
	{
		if (result.size() > 4096) // Patella
			return PatellaCut(std::move(result));
")

# ---- What a page may have ----

# The elements a page names; the parts that RmlUi adds itself (scroll bars, a field's text) are never refused, it needs them.
patella_edit(Source/Core/Factory.cpp 1
"ElementPtr Factory::InstanceElement(Element* parent, const String& instancer_name, const String& tag, const XMLAttributes& attributes)
{
"
"bool PatellaMayCreate(const Element* parent, const String& tag); // Patella

ElementPtr Factory::InstanceElement(Element* parent, const String& instancer_name, const String& tag, const XMLAttributes& attributes)
{
	if (instancer_name == tag && tag != \"#text\" && !PatellaMayCreate(parent, tag)) // Patella
		return nullptr;
")
patella_edit(Source/Core/Factory.cpp 1
"	// See if we need to parse it as RML, and whether the text contains data expressions (curly brackets).
"
"	if (!PatellaMayCreate(parent, \"#text\")) // Patella
		return false;

	// See if we need to parse it as RML, and whether the text contains data expressions (curly brackets).
")
patella_edit(Source/Core/DataViewDefault.cpp 1
"			ElementPtr new_element_ptr = Factory::InstanceElement(nullptr, element->GetTagName(), element->GetTagName(), attributes);
"
"			ElementPtr new_element_ptr = Factory::InstanceElement(nullptr, element->GetTagName(), element->GetTagName(), attributes);
			if (!new_element_ptr) // Patella: the page is full, the list ends here
				break;
")
# A list that got shorter takes its rows away before their own attributes are looked at: those of a row that is no more have no value.
patella_edit(Source/Core/DataViewDefault.cpp 1
"DataViewFor::DataViewFor(Element* element) : DataView(element, 0) {}
"
"DataViewFor::DataViewFor(Element* element) : DataView(element, -1) {} // Patella
")

patella_edit(Source/Core/PropertySpecification.cpp 1
"bool PropertySpecification::ParsePropertyDeclaration(PropertyDictionary& dictionary, const String& property_name, const String& property_value) const
{
	RMLUI_ZoneScoped;
"
"bool PatellaAllows(const String& property, const String& value); // Patella

bool PropertySpecification::ParsePropertyDeclaration(PropertyDictionary& dictionary, const String& property_name, const String& property_value) const
{
	RMLUI_ZoneScoped;
	if (!PatellaAllows(property_name, property_value)) // Patella
		return false;
")
patella_edit(Source/Core/StyleSheetParser.cpp 1
"bool StyleSheetParser::Parse(MediaBlockList& style_sheets, Stream* _stream, int begin_line_number)
{
	RMLUI_ZoneScoped;
"
"bool PatellaMayRead(const String& style); // Patella

bool StyleSheetParser::Parse(MediaBlockList& style_sheets, Stream* _stream, int begin_line_number)
{
	RMLUI_ZoneScoped;
	{
		String style; // Patella
		_stream->Read(style, _stream->Length());
		_stream->Seek(0, SEEK_SET);
		if (!PatellaMayRead(style))
			return false;
	}
")

# ---- What the client's own look needs ----

# The arrows of a scroll bar move by 30 pixels: here by the element's scroll-step, if it has one.
patella_edit(Source/Core/WidgetScroll.cpp 1
"void WidgetScroll::ScrollLineDown()
{
	Scroll(SCROLL_LINE_LENGTH * ElementUtilities::GetDensityIndependentPixelRatio(parent), ScrollBehavior::Auto);
}
"
"static float PatellaLineLength(Element* bar) // Patella
{
	const Element* scrolled = bar->GetParentNode();
	const float step = scrolled ? scrolled->GetAttribute<float>(\"scroll-step\", 0.f) : 0.f;
	return step > 0.f ? step : SCROLL_LINE_LENGTH * ElementUtilities::GetDensityIndependentPixelRatio(bar);
}

void WidgetScroll::ScrollLineDown()
{
	Scroll(PatellaLineLength(parent), ScrollBehavior::Auto); // Patella
}
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"	Scroll(-SCROLL_LINE_LENGTH * ElementUtilities::GetDensityIndependentPixelRatio(parent), ScrollBehavior::Auto);
"
"	Scroll(-PatellaLineLength(parent), ScrollBehavior::Auto); // Patella
")

# An element with scroll-step has the client's own scroll bar at its right side, to the pixel: src/ui/Library.cpp has its
# numbers. Its arrows act when they are let go, and what is held goes on.
patella_edit(Source/Core/WidgetScroll.h 1
"	// Scrolls the parent element by the given distance.
"
"	bool PatellaProcess(Event& event); // Patella: false: as RmlUi does it
	void PatellaAct(Element* part);
	void PatellaRepeat();
	Element* patella_held = nullptr; // an arrow or the track
	float patella_left = 0;          // seconds until it acts again
	float patella_y = 0;             // of the mouse

	// Scrolls the parent element by the given distance.
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"static constexpr float DEFAULT_REPEAT_DELAY = 0.5f;
"
"int PatellaScrollStep(const Element* bar); // Patella: 0: none
int PatellaScrollPage(const Element* bar);
int PatellaSliderLength(const Element* bar, float track, float least);
int PatellaSliderTop(const Element* bar, float track, float length, float position);
int PatellaDragged(const Element* bar, float track, float length, float top);

static constexpr float DEFAULT_REPEAT_DELAY = 0.5f;
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"		track->RemoveEventListener(EventId::Click, this);
"
"	{
		track->RemoveEventListener(EventId::Click, this);
		track->RemoveEventListener(EventId::Mousedown, this); // Patella
	}
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"			arrows[i]->RemoveEventListener(EventId::Mousedown, this);
"
"			arrows[i]->RemoveEventListener(EventId::Click, this); // Patella
			arrows[i]->RemoveEventListener(EventId::Mousedown, this);
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"	track->AddEventListener(EventId::Click, this);
"
"	track->AddEventListener(EventId::Click, this);
	track->AddEventListener(EventId::Mousedown, this); // Patella
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"		arrows[i]->AddEventListener(EventId::Mousedown, this);
"
"		arrows[i]->AddEventListener(EventId::Click, this); // Patella
		arrows[i]->AddEventListener(EventId::Mousedown, this);
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"void WidgetScroll::Update()
{
"
"bool WidgetScroll::PatellaProcess(Event& event) // Patella
{
	Element* target = event.GetTargetElement();
	if (orientation != VERTICAL || PatellaScrollStep(parent) <= 0 || event == EventId::Dragstart)
		return false;
	patella_y = event.GetParameter(\"mouse_y\", 0.f);
	if (event == EventId::Drag)
	{
		const float top = patella_y - bar_drag_anchor - track->GetAbsoluteOffset().y;
		parent->GetParentNode()->SetScrollTop(float(PatellaDragged(parent, track->GetBox().GetSize().y, bar->GetBox().GetSize().y, top)));
	}
	else if (event == EventId::Mousedown)
	{
		patella_held = target;
		patella_left = 0.7f;
		last_update_time = Clock::GetElapsedTime();
	}
	else if (event == EventId::Click)
	{
		patella_held = nullptr;
		PatellaAct(target);
	}
	return true;
}

void WidgetScroll::PatellaAct(Element* part)
{
	float distance = 0.f;
	if (part == track)
	{
		const float top = bar->GetAbsoluteOffset().y;
		distance = patella_y < top ? -float(PatellaScrollPage(parent)) : patella_y > top + bar->GetBox().GetSize().y ? float(PatellaScrollPage(parent)) : 0.f;
	}
	else if (part == arrows[0] || part == arrows[1])
		distance = float(part == arrows[0] ? -PatellaScrollStep(parent) : PatellaScrollStep(parent));
	Element* scrolled = parent->GetParentNode();
	if (distance != 0.f)
		scrolled->SetScrollTop(scrolled->GetScrollTop() + distance);
}

void WidgetScroll::PatellaRepeat()
{
	if (!patella_held)
		return;
	if (!patella_held->IsPseudoClassSet(\"active\"))
	{
		patella_held = nullptr;
		return;
	}
	const double current_time = Clock::GetElapsedTime();
	patella_left -= float(current_time - last_update_time);
	last_update_time = current_time;
	for (; patella_left <= 0.f; patella_left += 0.1f)
	{
		if (patella_held->IsPseudoClassSet(\"hover\"))
			PatellaAct(patella_held);
	}
	if (Context* ctx = parent->GetContext())
		ctx->RequestNextUpdate(patella_left);
}

void WidgetScroll::Update()
{
	PatellaRepeat(); // Patella
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"		// Make sure we haven't gone further than we're allowed to (min-height may have made us too big).
"
"		if (PatellaScrollStep(parent) > 0) // Patella
			bar_box_content.y = float(PatellaSliderLength(parent, track_length, ResolveValue(computed.min_height(), track_length)));

		// Make sure we haven't gone further than we're allowed to (min-height may have made us too big).
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"void WidgetScroll::ProcessEvent(Event& event)
{
"
"void WidgetScroll::ProcessEvent(Event& event)
{
	if (PatellaProcess(event)) // Patella
		return;
")
patella_edit(Source/Core/WidgetScroll.cpp 1
"			track->GetRelativeOffset().y + traversable_track_length * bar_position,
		};
"
"			track->GetRelativeOffset().y +
				(PatellaScrollStep(parent) > 0 ? float(PatellaSliderTop(parent, track_dimensions.y, bar_dimensions.y, bar_position)) // Patella
											   : traversable_track_length * bar_position),
		};
")

# The screen of the modules has elements from many files, each with its pictures beside it.
patella_edit(Source/Core/Elements/ElementImage.cpp 1
"namespace Rml {
"
"namespace Rml {

String PatellaFileOf(const Element* element, const String& document); // Patella
")
patella_edit(Source/Core/Elements/ElementImage.cpp 1
"			source_url.SetURL(document->GetSourceURL());
"
"			source_url.SetURL(PatellaFileOf(this, document->GetSourceURL())); // Patella
")

# ev.shift_key and the like as true and false: they were 1 and 0, and in Luau 0 is true.
patella_edit(Source/Core/Context.cpp 1
"		parameters[property_names[i]] = (int)((key_modifier_state & (1 << i)) > 0);
"
"		parameters[property_names[i]] = (key_modifier_state & (1 << i)) != 0; // Patella
")

# ---- Without memory ----

# A copy that can't be made left the variant with the type of what it doesn't hold; its end then read whatever was there.
foreach(patella_type "STRING;String" "TRANSITIONLIST;TransitionList" "ANIMATIONLIST;AnimationList")
	list(GET patella_type 0 patella_name)
	list(GET patella_type 1 patella_class)
	patella_edit(Source/Core/Variant.cpp 1
"		type = ${patella_name};
		new (data) ${patella_class}(value);
"
"		new (data) ${patella_class}(value); // Patella
		type = ${patella_name};
")
endforeach()

# ---- Texts of other players ----

# A select shows the text of its option as it was when it was chosen: here also as it is later.
patella_edit(Source/Core/Elements/WidgetDropDown.h 1
"	bool value_rml_dirty = false;
"
"	bool value_rml_dirty = false;
	String patella_shown; // Patella
")
patella_edit(Source/Core/Elements/WidgetDropDown.cpp 1
"	if (value_rml_dirty)
	{
		String value_rml;
"
"	if (Element* option = value_rml_dirty ? nullptr : selection_element->GetChild(GetSelection())) // Patella
	{
		String rml;
		option->GetInnerRML(rml, {});
		value_rml_dirty = rml != patella_shown;
	}

	if (value_rml_dirty)
	{
		String value_rml;
")
patella_edit(Source/Core/Elements/WidgetDropDown.cpp 1
"		value_element->SetInnerRML(value_rml);
"
"		value_element->SetInnerRML(value_rml);
		patella_shown = std::move(value_rml); // Patella
")

# It reads that text as RML again. EncodeRml knows only the angle brackets, so "{{gold}}" in the
# name of a player would become a value of the page.
patella_edit(Source/Core/ElementText.cpp 1
"	content += StringUtilities::EncodeRml(text);
"
"	content += StringUtilities::Replace(StringUtilities::Replace(StringUtilities::EncodeRml(text), \"{\", \"&#123;\"), \"}\", \"&#125;\"); // Patella
")
