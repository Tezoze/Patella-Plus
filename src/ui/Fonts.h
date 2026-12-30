// Fonts.h: the client's four bitmap fonts for RmlUi. A font-family is one of their names; they have no other sizes, weights or
// styles. Letters that Windows-1252 doesn't have are shown as '?'.

#pragma once

#include "ui/Drawing.h"
#include "ui/Page.h"

#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/FontMetrics.h>
#include <RmlUi/Core/Texture.h>

#include <array>
#include <string>
#include <string_view>

namespace patella::ui {

inline constexpr std::array<std::string_view, PageFonts> FontNames{"smooth", "sharp", "bordered", "small"}; // as TPageFont

class TFonts final : public Rml::FontEngineInterface {
public:
	TFonts(IPictures &From, TDrawing &To);

	// Reads them again where the client's files are others now.
	void Refresh();

	// A text that the client writes into a page itself. x: its left end, or its right end.
	void AddText(TQuads &Quads, TPageFont Font, float x, float y, std::string_view Text, Rml::ColourbPremultiplied Color, bool IsRight);
	// The same for the client's own text, whose bytes are its letters.
	void AddBytes(TQuads &Quads, TPageFont Font, float x, float y, std::string_view Bytes, Rml::ColourbPremultiplied Color) const;
	[[nodiscard]] int Width(TPageFont Font, std::string_view Bytes) const;
	[[nodiscard]] int Fitting(TPageFont Font, std::string_view Bytes, int Width) const; // how many are at most so wide
	[[nodiscard]] int LineHeight(TPageFont Font) const { return Faces[static_cast<std::size_t>(Font)].Letters.LineHeight; }
	[[nodiscard]] int LetterHeight(TPageFont Font) const { return Faces[static_cast<std::size_t>(Font)].Letters.Height; }
	[[nodiscard]] TImage &Image(TPageFont Font) { return Faces[static_cast<std::size_t>(Font)].Image; }
	[[nodiscard]] int Height(TPageFont Font, std::string_view Text) const; // of its highest letter

	Rml::FontFaceHandle GetFontFaceHandle(const Rml::String &Family, Rml::Style::FontStyle Style, Rml::Style::FontWeight Weight, int Size) override;
	const Rml::FontMetrics &GetFontMetrics(Rml::FontFaceHandle Handle) override;
	int GetStringWidth(Rml::FontFaceHandle Handle, Rml::StringView Text, const Rml::TextShapingContext &Shaping, Rml::Character Before) override;
	int GenerateString(Rml::RenderManager &Manager, Rml::FontFaceHandle Handle, Rml::FontEffectsHandle Effects, Rml::StringView Text, Rml::Vector2f Place, Rml::ColourbPremultiplied Color,
		float Opacity, const Rml::TextShapingContext &Shaping, Rml::TexturedMeshList &Out) override;
	int GetVersion(Rml::FontFaceHandle Handle) override;

private:
	struct TFace {
		TLetters Letters; // without the image
		TImage Image;
		Rml::FontMetrics Metrics{};
		std::string ImageName;
	};
	[[nodiscard]] TFace &Face(Rml::FontFaceHandle Handle);
	void Read(TPageFont Font);
	// Adds the letters from x on and gives where the next one would begin; the space after the last isn't in it.
	static float AddLetters(TQuads *Quads, const TFace &Face, float x, float y, std::string_view Text, float Extra, Rml::ColourbPremultiplied Color);

	IPictures &Pictures;
	TDrawing &Drawing;
	std::array<TFace, PageFonts> Faces;
	unsigned Generation = 0;
	int Version = 0;
};

} // namespace patella::ui
