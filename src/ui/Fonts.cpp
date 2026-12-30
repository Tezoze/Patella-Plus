#include "ui/Fonts.h"

#include "types/Cp1252.h"
#include "ui/Library.h"

#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/TextShapingContext.h>

#include <RmlUi/Core/StringUtilities.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <random>
#include <utility>

namespace patella::ui {

namespace {

constexpr std::size_t BlankLike = 12;   // a blank is as wide as ','
constexpr std::size_t ControlLike = 95; // what the client shows for a control character

// As TGraphics::PrintTextPart; -1 for a blank.
int LetterOf(unsigned char Code)
{
	if (Code == ' ' || Code == '\n') return -1;
	if (Code < ' ') return static_cast<int>(ControlLike);
	return Code - 32;
}

// The byte in the client's code page of the character at Pos, which moves on.
unsigned char Next(std::string_view Text, std::size_t &Pos)
{
	const auto Decoded = text::detail::DecodeUtf8(Text, Pos);
	Pos += Decoded.Length;
	const int Byte = Decoded.Valid ? text::CodePointToCp1252(Decoded.CodePoint) : -1;
	return Byte >= 0 ? static_cast<unsigned char>(Byte) : static_cast<unsigned char>('?');
}

} // namespace

TFonts::TFonts(IPictures &From, TDrawing &To) : Pictures(From), Drawing(To)
{
	// RmlUi asks for a texture by a name that begins with '?' as it is: a page must not guess it.
	std::random_device Random;
	for (std::size_t Index = 0; Index < PageFonts; ++Index) {
		Faces[Index].ImageName = std::format("?{:08x}{:08x}{}", Random(), Random(), Index);
		Drawing.AddOwn(Faces[Index].ImageName, &Faces[Index].Image);
		Read(static_cast<TPageFont>(Index));
	}
	Generation = Pictures.Generation();
}

void TFonts::Read(TPageFont Font)
{
	TFace &Its = Faces[static_cast<std::size_t>(Font)];
	TLetters Letters;
	if (!Pictures.Letters(Font, Letters)) return;
	Drawing.Forget(Its.Image);
	Its.Image.Pixels = std::move(Letters.Image);
	Its.Image.IsLetters = true;
	Its.Letters = std::move(Letters);
	Rml::FontMetrics &Metrics = Its.Metrics;
	const auto Height = static_cast<float>(Its.Letters.Height);
	Metrics.size = Its.Letters.LineHeight;
	Metrics.descent = std::floor(Height / 4);
	Metrics.ascent = Height - Metrics.descent;
	Metrics.line_spacing = static_cast<float>(Its.Letters.LineHeight);
	Metrics.x_height = std::floor(Height / 2);
	Metrics.underline_position = 1;
	Metrics.underline_thickness = 1;
	Metrics.has_ellipsis = false;
}

void TFonts::Refresh()
{
	if (Pictures.Generation() == Generation) return;
	for (std::size_t Index = 0; Index < PageFonts; ++Index) Read(static_cast<TPageFont>(Index));
	Generation = Pictures.Generation();
	++Version;
}

float TFonts::AddLetters(TQuads *Quads, const TFace &Face, float x, float y, std::string_view Text, float Extra, Rml::ColourbPremultiplied Color)
{
	const TLetters &Letters = Face.Letters;
	if (Letters.PerLine <= 0) return x;
	const float Between = static_cast<float>(Letters.Spacing) + Extra;
	for (std::size_t Pos = 0; Pos < Text.size();) {
		const bool IsFirst = Pos == 0;
		const int Letter = LetterOf(Next(Text, Pos));
		if (!IsFirst) x += Between;
		const int Width = Letters.Widths[Letter < 0 ? BlankLike : static_cast<std::size_t>(Letter)];
		if (Letter >= 0 && Quads != nullptr) {
			const int u = Letter % Letters.PerLine * Letters.CellWidth, v = Letter / Letters.PerLine * Letters.CellHeight;
			Quads->Add(x, y, static_cast<float>(Width), static_cast<float>(Letters.Height), static_cast<float>(u), static_cast<float>(v), static_cast<float>(Width), static_cast<float>(Letters.Height), Color);
		}
		x += static_cast<float>(Width);
	}
	return x;
}

int TFonts::Height(TPageFont Font, std::string_view Text) const
{
	const TLetters &Letters = Faces[static_cast<std::size_t>(Font)].Letters;
	int Highest = 0;
	for (std::size_t Pos = 0; Pos < Text.size();)
		if (const int Letter = LetterOf(Next(Text, Pos)); Letter >= 0) Highest = (std::max)(Highest, Letters.Heights[static_cast<std::size_t>(Letter)]);
	return Highest;
}

void TFonts::AddText(TQuads &Quads, TPageFont Font, float x, float y, std::string_view Text, Rml::ColourbPremultiplied Color, bool IsRight)
{
	const TFace &Its = Faces[static_cast<std::size_t>(Font)];
	if (IsRight) x -= AddLetters(nullptr, Its, 0, 0, Text, 0, Color);
	AddLetters(&Quads, Its, x, y, Text, 0, Color);
}

void TFonts::AddBytes(TQuads &Quads, TPageFont Font, float x, float y, std::string_view Bytes, Rml::ColourbPremultiplied Color) const
{
	const TLetters &Letters = Faces[static_cast<std::size_t>(Font)].Letters;
	if (Letters.PerLine <= 0) return;
	const auto High = static_cast<float>(Letters.Height);
	for (const char Byte : Bytes) {
		const int Letter = LetterOf(static_cast<unsigned char>(Byte));
		const auto Wide = static_cast<float>(Letters.Widths[Letter < 0 ? BlankLike : static_cast<std::size_t>(Letter)]);
		if (Letter >= 0) Quads.Add(x, y, Wide, High, static_cast<float>(Letter % Letters.PerLine * Letters.CellWidth), static_cast<float>(Letter / Letters.PerLine * Letters.CellHeight), Wide, High, Color);
		x += Wide + static_cast<float>(Letters.Spacing);
	}
}

int TFonts::Width(TPageFont Font, std::string_view Bytes) const
{
	const TLetters &Letters = Faces[static_cast<std::size_t>(Font)].Letters;
	int Result = Bytes.empty() ? 0 : -Letters.Spacing;
	for (const char Byte : Bytes) {
		const int Letter = LetterOf(static_cast<unsigned char>(Byte));
		Result += Letters.Widths[Letter < 0 ? BlankLike : static_cast<std::size_t>(Letter)] + Letters.Spacing;
	}
	return Result;
}

int TFonts::Fitting(TPageFont Font, std::string_view Bytes, int Width) const
{
	const TLetters &Letters = Faces[static_cast<std::size_t>(Font)].Letters;
	int End = -Letters.Spacing;
	for (std::size_t Index = 0; Index < Bytes.size(); ++Index) {
		const int Letter = LetterOf(static_cast<unsigned char>(Bytes[Index]));
		End += Letters.Widths[Letter < 0 ? BlankLike : static_cast<std::size_t>(Letter)] + Letters.Spacing;
		if (End > Width) return static_cast<int>(Index);
	}
	return static_cast<int>(Bytes.size());
}

// ---- What RmlUi asks. Nothing may be thrown into it. ----

TFonts::TFace &TFonts::Face(Rml::FontFaceHandle Handle)
{
	return Faces[Handle >= 1 && Handle <= PageFonts ? Handle - 1 : 0];
}

Rml::FontFaceHandle TFonts::GetFontFaceHandle(const Rml::String &Family, Rml::Style::FontStyle, Rml::Style::FontWeight, int)
{
	// Another name can only come from a variable or from a value of the mod.
	const auto Found = std::ranges::find(FontNames, std::string_view(Family));
	return Found != FontNames.end() ? static_cast<Rml::FontFaceHandle>(Found - FontNames.begin()) + 1 : 1;
}

const Rml::FontMetrics &TFonts::GetFontMetrics(Rml::FontFaceHandle Handle)
{
	return Face(Handle).Metrics;
}

int TFonts::GetStringWidth(Rml::FontFaceHandle Handle, Rml::StringView Text, const Rml::TextShapingContext &Shaping, Rml::Character Before)
{
	const TFace &Its = Face(Handle);
	std::string_view Letters(Text.begin(), Text.size());
	if (Letters.size() > 1 && Letters.ends_with('\n')) Letters.remove_suffix(1); // the end of a line is no letter, or its box would be wider; an empty line without a width would have no height
	const float Extra = std::round(Shaping.letter_spacing);
	// RmlUi adds the widths of the words of a line: the space before the first letter belongs to it, but not at the beginning.
	const float From = Before != Rml::Character::Null && !Letters.empty() ? static_cast<float>(Its.Letters.Spacing) + Extra : 0;
	return static_cast<int>(AddLetters(nullptr, Its, From, 0, Letters, Extra, {}));
}

int TFonts::GenerateString(Rml::RenderManager &Manager, Rml::FontFaceHandle Handle, Rml::FontEffectsHandle, Rml::StringView Text, Rml::Vector2f Place, Rml::ColourbPremultiplied Color, float,
	const Rml::TextShapingContext &Shaping, Rml::TexturedMeshList &Out)
{
	try {
		TFace &Its = Face(Handle);
		TQuads Quads(Its.Image);
		if (!MayDraw(4 * Text.size())) return 0;
		const float x = std::round(Place.x), y = std::round(Place.y - Its.Metrics.ascent);
		const float End = AddLetters(&Quads, Its, x, y, {Text.begin(), Text.size()}, std::round(Shaping.letter_spacing), Color);
		if (!Quads.Indices.empty()) Out.push_back({{std::move(Quads.Vertices), std::move(Quads.Indices)}, Manager.LoadTexture(Its.ImageName)});
		return static_cast<int>(End - x);
	} catch (...) {
		return 0;
	}
}

int TFonts::GetVersion(Rml::FontFaceHandle)
{
	return Version;
}

} // namespace patella::ui
