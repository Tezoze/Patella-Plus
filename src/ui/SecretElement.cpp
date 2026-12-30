#include "ui/SecretElement.h"

#include "types/Cp1252.h"
#include "ui/Fonts.h"
#include "ui/RmlPage.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/SystemInterface.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace patella::ui {

namespace {

constexpr TPageFont Font = TPageFont::Smooth;
constexpr double BlinkSeconds = 0.5;

} // namespace

void Wipe(std::string &Its) noexcept
{
	volatile char *Letter = Its.data();
	for (std::size_t Left = Its.capacity(); Left > 0; --Left) *Letter++ = 0;
	Its.clear();
}

class TSecretElement final : public Rml::Element {
public:
	TSecretElement(const Rml::String &Tag, TSecretInstancer &By) : Element(Tag), Maker(By) {}

	void Type(std::string_view Utf8)
	{
		std::string *const Text = Its();
		if (Text == nullptr) return;
		std::string Letters = text::Utf8ToCp1252(Utf8);
		if (!Letters.empty()) RemoveAll(*Text);
		const auto Most = static_cast<std::size_t>((std::max)(Secrets()->Most(Name()), 0));
		const bool IsDigits = Secrets()->TakesDigitsOnly(Name());
		for (const char Letter : Letters) {
			if (Letter == '\n' || Letter == '\r') break;
			const auto Code = static_cast<unsigned char>(Letter);
			if (Code < ' ' || Code == 0x7F || Text->size() >= Most || (IsDigits && (Letter < '0' || Letter > '9'))) continue;
			if (Text->capacity() < Most) Grow(*Text, Most);
			const int At = CaretIn(*Text);
			Text->insert(static_cast<std::size_t>(At), 1, Letter);
			Caret = At + 1;
		}
		Wipe(Letters);
		Changed(*Text);
	}

	// Copying and cutting do nothing.
	void Press(TPageKey Key, bool Control)
	{
		std::string *const Text = Its();
		if (Text == nullptr) return;
		if ((Key == TPageKey::Backspace || Key == TPageKey::Delete) && IsAll) {
			RemoveAll(*Text);
			return Changed(*Text);
		}
		if (Key != TPageKey::V) IsAll = false;
		const int Now = CaretIn(*Text), Size = static_cast<int>(Text->size());
		switch (Key) {
		case TPageKey::A: // only what the player can read
			if (!Control || !Secrets()->IsReadable(Name())) return;
			IsAll = Size > 0;
			break;
		case TPageKey::Left: Caret = (std::max)(Now - 1, 0); break;
		case TPageKey::Right: Caret = (std::min)(Now + 1, Size); break;
		case TPageKey::Home: Caret = 0; break;
		case TPageKey::End: Caret = Size; break;
		case TPageKey::Backspace:
			if (Now == 0) return;
			Remove(*Text, Now - 1);
			Caret = Now - 1;
			break;
		case TPageKey::Delete:
			if (Now == Size) return;
			Remove(*Text, Now);
			break;
		case TPageKey::V: {
			if (!Control) return;
			std::string Pasted = Maker.Pictures.ClipboardText();
			while (!Pasted.empty() && (Pasted.back() == ' ' || Pasted.back() == '\n' || Pasted.back() == '\r')) { // a line's end, which the clipboard makes a blank
				Pasted.back() = '\0';
				Pasted.pop_back();
			}
			Type(Pasted);
			Wipe(Pasted);
			return;
		}
		default: return;
		}
		Changed(*Text);
	}

	void End()
	{
		Caret = AtEnd;
		IsAll = false;
	}

protected:
	void OnUpdate() override
	{
		Element::OnUpdate();
		const std::string *const Text = Its();
		const bool IsEmpty = Text == nullptr || Text->empty();
		if (IsClassSet("empty") != IsEmpty) SetClass("empty", IsEmpty);
		if (HasKeyboard()) GetContext()->RequestNextUpdate(BlinkSeconds / 2);
	}

	// No children, whoever may want to put some there: they would be seen behind the stars.
	void OnRender() override
	{
		try {
			Render();
		} catch (...) {
			Maker.Drawing.Miss();
		}
	}

	void ProcessDefaultAction(Rml::Event &Event) override
	{
		Element::ProcessDefaultAction(Event);
		const std::string *const Text = Its();
		if (Event.GetId() != Rml::EventId::Mousedown || Event.GetParameter<int>("button", 0) != 0 || Text == nullptr) return;
		const int x = Event.GetParameter<int>("mouse_x", 0) - static_cast<int>(std::lround(GetAbsoluteOffset(Rml::BoxArea::Content).x));
		std::string Shown = Seen(*Text).substr(static_cast<std::size_t>((std::min)(First, static_cast<int>(Text->size()))));
		Caret = First + Maker.Fonts.Fitting(Font, Shown, (std::max)(x, 0));
		IsAll = false;
		Typed = Seconds();
	}

private:
	[[nodiscard]] static double Seconds() { return Rml::GetSystemInterface()->GetElapsedTime(); }
	[[nodiscard]] static ISecrets *Secrets()
	{
		TRmlPage *const Page = RunningPage();
		return Page == nullptr ? nullptr : Page->GetSecrets();
	}
	[[nodiscard]] std::string Name() const { return GetAttribute<Rml::String>("name", ""); }
	[[nodiscard]] std::string *Its() const { return Secrets() == nullptr ? nullptr : Secrets()->Text(Name()); }
	[[nodiscard]] int CaretIn(const std::string &Text) const { return std::clamp(Caret, 0, static_cast<int>(Text.size())); }
	[[nodiscard]] bool HasKeyboard() { return GetContext() != nullptr && GetContext()->GetFocusElement() == this; }
	[[nodiscard]] std::string Seen(const std::string &Text) const { return Secrets()->IsReadable(Name()) ? Text : std::string(Text.size(), '*'); }

	// A string that grows by itself leaves its old letters in the memory.
	static void Grow(std::string &Text, std::size_t Most)
	{
		std::string Larger;
		Larger.reserve(Most);
		Larger = Text;
		std::string Old = std::exchange(Text, std::move(Larger));
		Wipe(Old);
	}
	static void Remove(std::string &Text, int At)
	{
		std::copy(Text.begin() + At + 1, Text.end(), Text.begin() + At);
		Text.back() = '\0';
		Text.pop_back();
	}
	void RemoveAll(std::string &Text)
	{
		if (std::exchange(IsAll, false)) Wipe(Text);
	}
	void Changed(const std::string &Text)
	{
		Caret = CaretIn(Text);
		SetClass("empty", Text.empty());
		Typed = Seconds();
	}

	void Render()
	{
		const std::string *const Text = Its();
		if (Text == nullptr) return;
		const Rml::Vector2f Place = GetAbsoluteOffset(Rml::BoxArea::Content).Round();
		const std::string All = Seen(*Text);
		const int Room = static_cast<int>(std::lround(GetBox().GetSize().x)), Now = CaretIn(*Text);
		const auto Part = [&](int From, int To) { return std::string_view(All).substr(static_cast<std::size_t>(From), static_cast<std::size_t>(To - From)); };
		First = std::clamp(First, 0, Now);
		while (First < Now && Maker.Fonts.Width(Font, Part(First, Now)) > Room) ++First;
		const float Opacity = std::clamp(GetComputedValues().opacity(), 0.F, 1.F);
		TQuads Stars(Maker.Fonts.Image(Font)), Line;
		std::string_view Shown = Part(First, static_cast<int>(All.size()));
		Shown = Shown.substr(0, static_cast<std::size_t>(Maker.Fonts.Fitting(Font, Shown, Room)));
		if (IsAll && HasKeyboard()) {
			TQuads Marked;
			Marked.Add(Place.x, Place.y, static_cast<float>(Maker.Fonts.Width(Font, Shown)), static_cast<float>(Maker.Fonts.LetterHeight(Font)), Rml::Colourb(128, 128, 128).ToPremultiplied(Opacity));
			Maker.Drawing.Draw(Marked);
		}
		Maker.Fonts.AddBytes(Stars, Font, Place.x, Place.y, Shown, GetComputedValues().color().ToPremultiplied(Opacity));
		Maker.Drawing.Draw(Stars);
		if (!HasKeyboard() || static_cast<int>((Seconds() - Typed) / BlinkSeconds) % 2 != 0) return;
		Line.Add(Place.x + static_cast<float>(Maker.Fonts.Width(Font, Part(First, Now))), Place.y, 1, static_cast<float>(Maker.Fonts.LetterHeight(Font)), Rml::Colourb(255, 255, 255).ToPremultiplied(Opacity));
		Maker.Drawing.Draw(Line);
	}

	TSecretInstancer &Maker;
	static constexpr int AtEnd = 1 << 20;
	int Caret = AtEnd, First = 0; // the first letter that is seen
	bool IsAll = false;           // marked: the next letter is in the place of them
	double Typed = 0;             // the caret is there for a while after each key
};

Rml::ElementPtr TSecretInstancer::InstanceElement(Rml::Element *, const Rml::String &Tag, const Rml::XMLAttributes &) { return Rml::ElementPtr(new TSecretElement(Tag, *this)); }

void TSecretInstancer::ReleaseElement(Rml::Element *Element) { delete Element; }

bool IsSecret(const Rml::Element &Its) { return Its.GetTagName() == "secret"; }

void TypeSecret(Rml::Element &Its, std::string_view Utf8) { static_cast<TSecretElement &>(Its).Type(Utf8); }

void PressSecret(Rml::Element &Its, TPageKey Key, bool Control) { static_cast<TSecretElement &>(Its).Press(Key, Control); }

void EndSecret(Rml::Element &Its) { static_cast<TSecretElement &>(Its).End(); }

} // namespace patella::ui
