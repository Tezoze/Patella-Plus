// SecretElement.h: <secret name="password"/>, a field for what no module may know. Its letters are in the client's own memory (ISecrets
// in Page.h) and never in an element, an attribute or an event: it draws one star for each, or the letter itself where the player may
// read it, takes the keys and pasted text by itself, and tells the page only whether it is empty, as its class "empty". Only on the
// modules' screen.

#pragma once

#include "ui/Drawing.h"
#include "ui/Page.h"

#include <RmlUi/Core/ElementInstancer.h>

#include <string_view>

namespace patella::ui {

class TFonts;

class TSecretInstancer final : public Rml::ElementInstancer {
public:
	TSecretInstancer(IPictures &From, TDrawing &To, TFonts &With) : Pictures(From), Drawing(To), Fonts(With) {}
	Rml::ElementPtr InstanceElement(Rml::Element *Parent, const Rml::String &Tag, const Rml::XMLAttributes &Attributes) override;
	void ReleaseElement(Rml::Element *Element) override;

private:
	friend class TSecretElement;
	IPictures &Pictures;
	TDrawing &Drawing;
	TFonts &Fonts;
};

[[nodiscard]] bool IsSecret(const Rml::Element &Its);
// The keyboard, straight to it: RmlUi's own events would tell others of the letters. Inside of a page's Do.
void TypeSecret(Rml::Element &Its, std::string_view Utf8);
void PressSecret(Rml::Element &Its, TPageKey Key, bool Control);
void EndSecret(Rml::Element &Its); // the caret to its end

} // namespace patella::ui
