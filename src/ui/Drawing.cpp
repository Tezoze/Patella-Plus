#include "ui/Drawing.h"

#include "ui/Library.h"

#include <algorithm>
#include <format>
#include <memory>

namespace patella::ui {

namespace {

// Gather looks at so many earlier calls, and at so many places of each.
constexpr std::size_t MostBack = 16;
constexpr std::size_t MostPlaces = 64;

bool Touch(const TView &A, const TView &B) { return A.Left < B.Right && B.Left < A.Right && A.Top < B.Bottom && B.Top < A.Bottom; }

} // namespace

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

void TDrawing::Begin(IPainter &To, int x, int y, int Width, int Height, patella::platform::TEdgeRect ClipTo, TRecord *Into, bool OnlyRecord)
{
	Run = {};
	Run.Painter = &To;
	Run.Left = x;
	Run.Top = y;
	Run.Clip = {(std::max)(ClipTo.left, x), (std::max)(ClipTo.top, y), (std::min)(ClipTo.right, x + Width), (std::min)(ClipTo.bottom, y + Height)};
	for (const auto &[Number, Generation] : Freed)
		if (Generation == To.PageImageGeneration()) To.FreePageImage(Number);
	Freed.clear();
	Run.Record = Into;
	Run.OnlyRecord = OnlyRecord;
}

void TDrawing::End()
{
	if (Run.Record != nullptr && !Run.HasMissed) {
		Run.Record->IsWhole = true;
		Run.Record->Clip = FromCorner();
		Run.Record->Gone = Gone;
	}
	Run = {};
}

bool TDrawing::Repeat(TRecord &From)
{
	const auto Now = FromCorner(), &Then = From.Clip;
	if (!From.IsWhole || From.Gone != Gone || Now.left != Then.left || Now.top != Then.top || Now.right != Then.right || Now.bottom != Then.bottom) {
		From.IsWhole = false;
		From.Steps.clear();
		return false;
	}
	Play(From);
	return true;
}

void TDrawing::Play(const TRecord &From)
{
	Run.Record = nullptr; // it is there already
	for (const TStep &Step : From.Steps) {
		Run.HasScissor = Step.HasScissor;
		Run.Scissor = Step.Scissor;
		if (Step.Moving != nullptr)
			DrawNow(*Step.Moving);
		else
			Draw(Step.Geometry, Step.Move, Step.Image);
	}
}

void TDrawing::Gather(TRecord &Its)
{
	struct TGroup {
		std::vector<std::size_t> Steps;
		std::vector<TView> Places;
		std::size_t Corners = 0;
	};
	std::vector<TStep> &Steps = Its.Steps;
	std::vector<TGroup> Groups;
	for (std::size_t Index = 0; Index < Steps.size(); ++Index) {
		TStep &Step = Steps[Index];
		const TView &Room = Step.Room;
		// One that nothing is cut from by its scissor needs none.
		if (Step.Moving == nullptr && Step.HasScissor) {
			const TView &Box = Step.Geometry->Box;
			const Rml::Rectanglei &Cut = Step.Scissor;
			Step.HasScissor = Box.Left + Step.Move.x < static_cast<float>(Cut.Left()) || Box.Top + Step.Move.y < static_cast<float>(Cut.Top()) || Box.Right + Step.Move.x > static_cast<float>(Cut.Right()) || Box.Bottom + Step.Move.y > static_cast<float>(Cut.Bottom());
		}
		TGroup *Found = nullptr;
		for (std::size_t Back = 0; Step.Moving == nullptr && Back < (std::min)(MostBack, Groups.size()); ++Back) {
			TGroup &Group = Groups[Groups.size() - 1 - Back];
			const TStep &First = Steps[Group.Steps.front()];
			if (First.Moving == nullptr && First.Image == Step.Image && First.HasScissor == Step.HasScissor && (!Step.HasScissor || First.Scissor == Step.Scissor)) {
				Found = &Group;
				break;
			}
			if (std::ranges::any_of(Group.Places, [&Room](const TView &Place) { return Touch(Place, Room); })) break;
		}
		if (Found == nullptr) Found = &Groups.emplace_back();
		Found->Steps.push_back(Index);
		if (Step.Moving == nullptr) Found->Corners += Step.Geometry->Vertices.size();
		if (Found->Places.size() < MostPlaces) {
			Found->Places.push_back(Room);
		} else {
			TView &Last = Found->Places.back();
			Last = {(std::min)(Last.Left, Room.Left), (std::min)(Last.Top, Room.Top), (std::max)(Last.Right, Room.Right), (std::max)(Last.Bottom, Room.Bottom)};
		}
	}
	std::vector<TStep> Result;
	Result.reserve(Groups.size());
	for (const TGroup &Group : Groups) {
		TStep &Step = Result.emplace_back(Steps[Group.Steps.front()]);
		if (Group.Steps.size() == 1) continue;
		auto Whole = std::make_shared<TGeometry>();
		Whole->Vertices.reserve(Group.Corners);
		Whole->Box = Step.Geometry->Box;
		Whole->Box = {Whole->Box.Left + Step.Move.x, Whole->Box.Top + Step.Move.y, Whole->Box.Right + Step.Move.x, Whole->Box.Bottom + Step.Move.y};
		for (const std::size_t Index : Group.Steps) {
			const TStep &One = Steps[Index];
			const int First = static_cast<int>(Whole->Vertices.size());
			for (TPageVertex Corner : One.Geometry->Vertices) {
				Corner.x += One.Move.x;
				Corner.y += One.Move.y;
				Whole->Vertices.push_back(Corner);
			}
			for (const int Corner : One.Geometry->Indices) Whole->Indices.push_back(First + Corner);
			const TView &Box = One.Geometry->Box;
			Whole->Box = {(std::min)(Whole->Box.Left, Box.Left + One.Move.x), (std::min)(Whole->Box.Top, Box.Top + One.Move.y), (std::max)(Whole->Box.Right, Box.Right + One.Move.x), (std::max)(Whole->Box.Bottom, Box.Bottom + One.Move.y)};
		}
		Step.Geometry = std::move(Whole);
		Step.Move = {};
	}
	Steps = std::move(Result);
}

TView TDrawing::Visible() const
{
	TView Result{static_cast<float>(Run.Clip.left - Run.Left), static_cast<float>(Run.Clip.top - Run.Top), static_cast<float>(Run.Clip.right - Run.Left), static_cast<float>(Run.Clip.bottom - Run.Top)};
	if (Run.HasScissor) {
		Result.Left = (std::max)(Result.Left, static_cast<float>(Run.Scissor.Left()));
		Result.Top = (std::max)(Result.Top, static_cast<float>(Run.Scissor.Top()));
		Result.Right = (std::min)(Result.Right, static_cast<float>(Run.Scissor.Right()));
		Result.Bottom = (std::min)(Result.Bottom, static_cast<float>(Run.Scissor.Bottom()));
	}
	return Result;
}

int TDrawing::NumberOf(TImage &Image)
{
	const unsigned Generation = Run.Painter->PageImageGeneration();
	if (!Image.WasAsked || Image.Generation != Generation) {
		Image.WasAsked = true;
		Image.Generation = Generation;
		Image.Number = Run.Painter->CreatePageImage(Image.Pixels.Width, Image.Pixels.Height, Image.Pixels.Colors.data(), Image.IsSmooth);
	}
	return Image.Number;
}

void TDrawing::Change(TImage &Image, int x, int y, int Width, int Height, std::span<const std::uint32_t> Colors)
{
	const auto Columns = static_cast<std::size_t>(Width);
	for (std::size_t Row = 0; Row < static_cast<std::size_t>(Height); ++Row)
		std::ranges::copy(Colors.subspan(Row * Columns, Columns), Image.Pixels.Colors.begin() + (y + static_cast<int>(Row)) * Image.Pixels.Width + x);
	if (Run.Painter != nullptr && Image.Number != 0 && Image.Generation == Run.Painter->PageImageGeneration()) Run.Painter->UpdatePageImage(Image.Number, x, y, Width, Height, Colors.data());
}

void TDrawing::Forget(TImage &Image)
{
	if (Image.Number != 0) Freed.emplace_back(Image.Number, Image.Generation);
	Image.Number = 0;
	Image.WasAsked = false;
}

std::shared_ptr<TDrawing::TGeometry> TDrawing::MakeGeometry(std::span<const Rml::Vertex> Vertices, std::span<const int> Indices)
{
	auto Result = std::make_shared<TGeometry>();
	if (Vertices.empty() || Indices.empty()) return Result;
	Result->Vertices.reserve(Vertices.size());
	for (const Rml::Vertex &Its : Vertices) Result->Vertices.push_back({Its.position.x, Its.position.y, Its.colour.red, Its.colour.green, Its.colour.blue, Its.colour.alpha, Its.tex_coord.x, Its.tex_coord.y, 0});
	Result->Indices.assign(Indices.begin(), Indices.end());
	const auto [x1, x2] = std::ranges::minmax(Result->Vertices, {}, &TPageVertex::x);
	const auto [y1, y2] = std::ranges::minmax(Result->Vertices, {}, &TPageVertex::y);
	Result->Box = {x1.x, y1.y, x2.x, y2.y};
	return Result;
}

// Only now it is known what the triangles show. They don't change it any more.
void TDrawing::MarkLetters(TGeometry &Its, const TImage *Image)
{
	if (Image == nullptr || !Image->IsLetters || Its.Vertices.empty() || Its.Vertices.front().IsLetter != 0) return;
	for (TPageVertex &Corner : Its.Vertices) Corner.IsLetter = 1;
}

void TDrawing::Draw(const std::shared_ptr<const TGeometry> &Geometry, Rml::Vector2f Move, TImage *Image)
{
	if (Run.Painter == nullptr || Geometry->Indices.empty()) return;
	const TView View = Visible();
	const TView &Box = Geometry->Box;
	if (!View.Shows(Box.Left + Move.x, Box.Top + Move.y, Box.Right - Box.Left, Box.Bottom - Box.Top)) return;
	if (Run.Record != nullptr && !Run.IsMoving) {
		const TView Room{(std::max)(View.Left, Box.Left + Move.x), (std::max)(View.Top, Box.Top + Move.y), (std::min)(View.Right, Box.Right + Move.x), (std::min)(View.Bottom, Box.Bottom + Move.y)};
		Run.Record->Steps.push_back({Geometry, Move, Room, Image, nullptr, Run.HasScissor, Run.Scissor});
	}
	if (Run.OnlyRecord) return;
	int Number = 0;
	if (Image != nullptr) {
		Number = NumberOf(*Image);
		if (Number == 0) return;
	}
	const patella::platform::TEdgeRect Part{Run.Left + static_cast<int>(View.Left), Run.Top + static_cast<int>(View.Top), Run.Left + static_cast<int>(View.Right), Run.Top + static_cast<int>(View.Bottom)};
	Run.Painter->DrawPage(Geometry->Vertices, Geometry->Indices, static_cast<float>(Run.Left) + Move.x, static_cast<float>(Run.Top) + Move.y, Number, Part);
}

void TDrawing::Draw(const TQuads &Quads, Rml::Vector2f Move)
{
	if (Quads.Indices.empty()) return;
	const auto Its = MakeGeometry(Quads.Vertices, Quads.Indices);
	MarkLetters(*Its, Quads.Image);
	Draw(Its, Move, Quads.Image);
}

void TDrawing::Draw(IMoving &Its, TView Room)
{
	if (Run.Painter == nullptr) return;
	if (Run.Record != nullptr) Run.Record->Steps.push_back({nullptr, {}, Room, nullptr, &Its, Run.HasScissor, Run.Scissor});
	if (!Run.OnlyRecord) DrawNow(Its);
}

void TDrawing::DrawNow(IMoving &Its)
{
	const TRun Before = Run;
	Run.IsMoving = true;
	Its.DrawNow();
	const bool HasMissed = Run.HasMissed;
	Run = Before;
	Run.HasMissed = HasMissed;
}

// ---- What RmlUi asks. Nothing may be thrown into it. ----

Rml::CompiledGeometryHandle TDrawing::CompileGeometry(Rml::Span<const Rml::Vertex> Vertices, Rml::Span<const int> Indices)
{
	try {
		if (!MayDraw(Vertices.size())) return 0;
		const auto Result = reinterpret_cast<Rml::CompiledGeometryHandle>(new std::shared_ptr<TGeometry>(MakeGeometry({Vertices.data(), Vertices.size()}, {Indices.data(), Indices.size()})));
		if (TPageCount *const Page = TDeadline::Paying()) Page->Corners += static_cast<int>(Vertices.size());
		return Result;
	} catch (...) {
		return 0;
	}
}

void TDrawing::RenderGeometry(Rml::CompiledGeometryHandle Geometry, Rml::Vector2f Move, Rml::TextureHandle Texture)
{
	try {
		const auto &Its = *reinterpret_cast<const std::shared_ptr<TGeometry> *>(Geometry);
		auto *const Image = reinterpret_cast<TImage *>(Texture);
		MarkLetters(*Its, Image);
		Draw(Its, Move, Image);
	} catch (...) {
		Miss();
	}
}

void TDrawing::ReleaseGeometry(Rml::CompiledGeometryHandle Geometry)
{
	const auto *Its = reinterpret_cast<const std::shared_ptr<TGeometry> *>(Geometry);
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
