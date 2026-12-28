#include "ui/Drawing.h"

#include "ui/Library.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <memory>
#include <type_traits>

namespace patella::ui {

static_assert(sizeof(Rml::Vertex) == sizeof(TPageVertex) && std::is_trivially_copyable_v<Rml::Vertex>);

void TQuads::Add(float x, float y, float Width, float Height, float u, float v, float SourceWidth, float SourceHeight, Rml::ColourbPremultiplied Color)
{
	const float ImageWidth = Image != nullptr ? static_cast<float>(Image->Pixels.Width) : 1, ImageHeight = Image != nullptr ? static_cast<float>(Image->Pixels.Height) : 1;
	const float u1 = u / ImageWidth, v1 = v / ImageHeight, u2 = (u + SourceWidth) / ImageWidth, v2 = (v + SourceHeight) / ImageHeight;
	const int First = static_cast<int>(Vertices.size());
	Vertices.push_back({{x, y}, Color, {u1, v1}});
	Vertices.push_back({{x + Width, y}, Color, {u2, v1}});
	Vertices.push_back({{x + Width, y + Height}, Color, {u2, v2}});
	Vertices.push_back({{x, y + Height}, Color, {u1, v2}});
	for (const int Corner : {0, 1, 2, 0, 2, 3}) Indices.push_back(First + Corner);
}

void TDrawing::Begin(IPainter &To, int x, int y, int Width, int Height, patella::platform::TEdgeRect ClipTo, TRecord *Into)
{
	Painter = &To;
	Left = x;
	Top = y;
	Clip = {(std::max)(ClipTo.left, x), (std::max)(ClipTo.top, y), (std::min)(ClipTo.right, x + Width), (std::min)(ClipTo.bottom, y + Height)};
	HasScissor = false;
	for (const auto &[Number, Generation] : Freed)
		if (Generation == To.PageImageGeneration()) To.FreePageImage(Number);
	Freed.clear();
	Record = Into;
	HasMissed = false;
	IsMoving = false;
}

void TDrawing::End()
{
	if (Record != nullptr && !HasMissed) {
		Record->IsWhole = true;
		Record->Clip = FromCorner();
		Record->Gone = Gone;
	}
	Record = nullptr;
	Painter = nullptr;
}

bool TDrawing::Repeat(TRecord &From)
{
	const auto Now = FromCorner(), &Then = From.Clip;
	if (!From.IsWhole || From.Gone != Gone || Now.left != Then.left || Now.top != Then.top || Now.right != Then.right || Now.bottom != Then.bottom) {
		From.IsWhole = false;
		From.Steps.clear();
		return false;
	}
	Record = nullptr; // it is there already
	for (const TStep &Step : From.Steps) {
		HasScissor = Step.HasScissor;
		Scissor = Step.Scissor;
		if (Step.Moving != nullptr)
			Step.Moving->DrawNow();
		else
			Draw(Step.Geometry, Step.Move, Step.Image);
	}
	return true;
}

TView TDrawing::Visible() const
{
	TView Result{static_cast<float>(Clip.left - Left), static_cast<float>(Clip.top - Top), static_cast<float>(Clip.right - Left), static_cast<float>(Clip.bottom - Top)};
	if (HasScissor) {
		Result.Left = (std::max)(Result.Left, static_cast<float>(Scissor.Left()));
		Result.Top = (std::max)(Result.Top, static_cast<float>(Scissor.Top()));
		Result.Right = (std::min)(Result.Right, static_cast<float>(Scissor.Right()));
		Result.Bottom = (std::min)(Result.Bottom, static_cast<float>(Scissor.Bottom()));
	}
	return Result;
}

int TDrawing::NumberOf(TImage &Image)
{
	const unsigned Generation = Painter->PageImageGeneration();
	if (!Image.WasAsked || Image.Generation != Generation) {
		Image.WasAsked = true;
		Image.Generation = Generation;
		Image.Number = Painter->CreatePageImage(Image.Pixels.Width, Image.Pixels.Height, Image.Pixels.Colors.data(), Image.IsSmooth);
	}
	return Image.Number;
}

void TDrawing::Change(TImage &Image, int x, int y, int Width, int Height, std::span<const std::uint32_t> Colors)
{
	const auto Columns = static_cast<std::size_t>(Width);
	for (std::size_t Row = 0; Row < static_cast<std::size_t>(Height); ++Row)
		std::ranges::copy(Colors.subspan(Row * Columns, Columns), Image.Pixels.Colors.begin() + (y + static_cast<int>(Row)) * Image.Pixels.Width + x);
	if (Painter != nullptr && Image.Number != 0 && Image.Generation == Painter->PageImageGeneration()) Painter->UpdatePageImage(Image.Number, x, y, Width, Height, Colors.data());
}

void TDrawing::Forget(TImage &Image)
{
	if (Image.Number != 0) Freed.emplace_back(Image.Number, Image.Generation);
	Image.Number = 0;
	Image.WasAsked = false;
}

std::shared_ptr<const TDrawing::TGeometry> TDrawing::MakeGeometry(std::span<const Rml::Vertex> Vertices, std::span<const int> Indices)
{
	auto Result = std::make_shared<TGeometry>();
	if (Vertices.empty() || Indices.empty()) return Result;
	Result->Vertices.resize(Vertices.size());
	std::memcpy(Result->Vertices.data(), Vertices.data(), Vertices.size_bytes());
	Result->Indices.assign(Indices.begin(), Indices.end());
	const auto [x1, x2] = std::ranges::minmax(Result->Vertices, {}, &TPageVertex::x);
	const auto [y1, y2] = std::ranges::minmax(Result->Vertices, {}, &TPageVertex::y);
	Result->Box = {x1.x, y1.y, x2.x, y2.y};
	return Result;
}

void TDrawing::Draw(const std::shared_ptr<const TGeometry> &Geometry, Rml::Vector2f Move, TImage *Image)
{
	if (Painter == nullptr || Geometry->Indices.empty()) return;
	const TView View = Visible();
	const TView &Box = Geometry->Box;
	if (!View.Shows(Box.Left + Move.x, Box.Top + Move.y, Box.Right - Box.Left, Box.Bottom - Box.Top)) return;
	if (Record != nullptr && !IsMoving) Record->Steps.push_back({Geometry, Move, Image, nullptr, HasScissor, Scissor});
	int Number = 0;
	if (Image != nullptr) {
		Number = NumberOf(*Image);
		if (Number == 0) return;
	}
	const patella::platform::TEdgeRect Part{Left + static_cast<int>(View.Left), Top + static_cast<int>(View.Top), Left + static_cast<int>(View.Right), Top + static_cast<int>(View.Bottom)};
	Painter->DrawPage(Geometry->Vertices, Geometry->Indices, static_cast<float>(Left) + Move.x, static_cast<float>(Top) + Move.y, Number, Part);
}

void TDrawing::Draw(const TQuads &Quads, Rml::Vector2f Move)
{
	if (!Quads.Indices.empty()) Draw(MakeGeometry(Quads.Vertices, Quads.Indices), Move, Quads.Image);
}

void TDrawing::Draw(IMoving &Its)
{
	if (Painter == nullptr) return;
	if (Record != nullptr) Record->Steps.push_back({nullptr, {}, nullptr, &Its, HasScissor, Scissor});
	IsMoving = true;
	Its.DrawNow();
	IsMoving = false;
}

// ---- What RmlUi asks. Nothing may be thrown into it. ----

Rml::CompiledGeometryHandle TDrawing::CompileGeometry(Rml::Span<const Rml::Vertex> Vertices, Rml::Span<const int> Indices)
{
	try {
		if (!MayDraw(Vertices.size())) return 0;
		const auto Result = reinterpret_cast<Rml::CompiledGeometryHandle>(new std::shared_ptr<const TGeometry>(MakeGeometry({Vertices.data(), Vertices.size()}, {Indices.data(), Indices.size()})));
		if (TPageCount *const Page = TDeadline::Paying()) Page->Corners += static_cast<int>(Vertices.size());
		return Result;
	} catch (...) {
		return 0;
	}
}

void TDrawing::RenderGeometry(Rml::CompiledGeometryHandle Geometry, Rml::Vector2f Move, Rml::TextureHandle Texture)
{
	try {
		Draw(*reinterpret_cast<const std::shared_ptr<const TGeometry> *>(Geometry), Move, reinterpret_cast<TImage *>(Texture));
	} catch (...) {
		Miss();
	}
}

void TDrawing::ReleaseGeometry(Rml::CompiledGeometryHandle Geometry)
{
	const auto *Its = reinterpret_cast<const std::shared_ptr<const TGeometry> *>(Geometry);
	if (TPageCount *const Page = TDeadline::Paying()) Page->Corners -= static_cast<int>((*Its)->Vertices.size());
	delete Its;
}

Rml::TextureHandle TDrawing::LoadTexture(Rml::Vector2i &Size, const Rml::String &Source)
{
	try {
		if (const auto Found = Own.find(Source); Found != Own.end()) {
			Size = {Found->second->Pixels.Width, Found->second->Pixels.Height};
			return reinterpret_cast<Rml::TextureHandle>(Found->second);
		}
		auto Image = std::make_unique<TImage>();
		if (!ReadPicture(Source, Image->Pixels)) return 0;
		Size = {Image->Pixels.Width, Image->Pixels.Height};
		return reinterpret_cast<Rml::TextureHandle>(Image.release());
	} catch (...) {
		return 0;
	}
}

// RmlUi makes none for what a page may use.
Rml::TextureHandle TDrawing::GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i)
{
	return 0;
}

void TDrawing::ReleaseTexture(Rml::TextureHandle Texture)
{
	auto *Image = reinterpret_cast<TImage *>(Texture);
	if (std::ranges::any_of(Own, [Image](const auto &Entry) { return Entry.second == Image; })) return;
	++Gone;
	const std::unique_ptr<TImage> Its(Image);
	try {
		Forget(*Image);
	} catch (...) {
		// The surface keeps it until its next generation.
	}
}

} // namespace patella::ui
