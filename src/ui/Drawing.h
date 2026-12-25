// Drawing.h: how RmlUi's triangles reach the client's surface.

#pragma once

#include "ui/Page.h"

#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/Vertex.h>

#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace patella::ui {

// The pixels stay in memory, the surface's image is made when it is first drawn, and again when the surface lost it.
struct TImage {
	TPixels Pixels;
	bool IsSmooth = false;
	bool IsLetters = false; // a font: its grey is coloured as the client's own text is

	int Number = 0; // the surface's; 0: none, or none could be made
	unsigned Generation = 0;
	bool WasAsked = false; // in this generation
};

// The part of a page that is drawn: right and bottom outside.
struct TView {
	float Left = 0, Top = 0, Right = 0, Bottom = 0;
	[[nodiscard]] bool Shows(float x, float y, float Width, float Height) const { return Left < Right && Top < Bottom && x < Right && y < Bottom && x + Width > Left && y + Height > Top; }
};

// Two triangles for each rectangle.
class TQuads {
public:
	explicit TQuads(TImage &Its) : Image(&Its) {}
	TQuads() = default; // colours alone
	// The place in the page and the place in the image, in pixels.
	void Add(float x, float y, float Width, float Height, float u, float v, float SourceWidth, float SourceHeight, Rml::ColourbPremultiplied Color);
	void Add(float x, float y, float Width, float Height, Rml::ColourbPremultiplied Color) { Add(x, y, Width, Height, 0, 0, 0, 0, Color); }

	std::vector<Rml::Vertex> Vertices;
	std::vector<int> Indices;
	TImage *Image = nullptr;
};

// What a page draws anew in every picture: it moves by itself, or it isn't RmlUi's. DrawNow may draw other pages.
class IMoving {
public:
	IMoving() = default;
	IMoving(const IMoving &) = delete;
	IMoving &operator=(const IMoving &) = delete;
	virtual void DrawNow() = 0;

protected:
	~IMoving() = default;
};

class TDrawing final : public Rml::RenderInterface {
	struct TGeometry {
		std::vector<TPageVertex> Vertices;
		std::vector<int> Indices;
		TView Box;
	};
	struct TStep {
		std::shared_ptr<const TGeometry> Geometry; // null: Moving's turn
		Rml::Vector2f Move;
		TView Room; // what of it is seen
		TImage *Image = nullptr;
		IMoving *Moving = nullptr;
		bool HasScissor = false;
		Rml::Rectanglei Scissor;
	};

public:
	// What drew a page, to draw it again for as long as nothing in it has changed: RmlUi goes through all the elements, seen
	// or not. The page forgets it with every call into RmlUi.
	class TRecord {
	public:
		void Forget() { IsWhole = false; }

	private:
		friend class TDrawing;
		std::vector<TStep> Steps;
		bool IsWhole = false;
		patella::platform::TEdgeRect Clip; // from the page's corner
		unsigned Gone = 0;
	};

	// Reads the picture of a page by its whole path.
	using TReadPicture = std::function<bool(const std::string &Path, TPixels &Out)>;
	explicit TDrawing(TReadPicture Read) : ReadPicture(std::move(Read)) {}

	// Between them a page is drawn, with its corner at (x, y). OnlyRecord: Into is written, and nothing is drawn.
	void Begin(IPainter &To, int x, int y, int Width, int Height, patella::platform::TEdgeRect ClipTo, TRecord *Into = nullptr, bool OnlyRecord = false);
	void End();
	// Instead of what RmlUi does between them. False: the record isn't of this picture.
	bool Repeat(TRecord &From);
	// Also one in which something is missing.
	void Play(const TRecord &From);
	// Puts together what has the same image, where nothing that lies between is touched: fewer calls, the same picture.
	static void Gather(TRecord &Its);
	// Something couldn't be drawn, and may be the next time.
	void Miss() { Run.HasMissed = true; }

	// For what the client draws into a page itself.
	void Draw(const TQuads &Quads, Rml::Vector2f Move = {});
	void Draw(IMoving &Its, TView Room); // Room: nothing is drawn outside, in the page
	[[nodiscard]] TView Visible() const;
	[[nodiscard]] Rml::Vector2i Corner() const { return {Run.Left, Run.Top}; } // of the page, in the client's window
	// Changes a part of the image that has been drawn before, too.
	void Change(TImage &Image, int x, int y, int Width, int Height, std::span<const std::uint32_t> Colors);
	// The surface forgets the image; the next drawing makes it anew.
	void Forget(TImage &Image);

	// An image that isn't a page's file, by a name that no page can know.
	void AddOwn(std::string Name, TImage *Image) { Own.insert_or_assign(std::move(Name), Image); }

	Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> Vertices, Rml::Span<const int> Indices) override;
	void RenderGeometry(Rml::CompiledGeometryHandle Geometry, Rml::Vector2f Move, Rml::TextureHandle Texture) override;
	void ReleaseGeometry(Rml::CompiledGeometryHandle Geometry) override;
	Rml::TextureHandle LoadTexture(Rml::Vector2i &Size, const Rml::String &Source) override;
	Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> Source, Rml::Vector2i Size) override;
	void ReleaseTexture(Rml::TextureHandle Texture) override;
	void EnableScissorRegion(bool Enable) override { Run.HasScissor = Enable; }
	void SetScissorRegion(Rml::Rectanglei Region) override { Run.Scissor = Region; }

private:
	// The page that is drawn; another one may be drawn in the middle of it.
	struct TRun {
		IPainter *Painter = nullptr;
		int Left = 0, Top = 0;
		patella::platform::TEdgeRect Clip; // in the client's window
		bool HasScissor = false;
		Rml::Rectanglei Scissor;
		TRecord *Record = nullptr;
		bool OnlyRecord = false;
		bool HasMissed = false;
		bool IsMoving = false; // what is drawn isn't written down: the next time it is another
	};

	[[nodiscard]] static std::shared_ptr<TGeometry> MakeGeometry(std::span<const Rml::Vertex> Vertices, std::span<const int> Indices);
	static void MarkLetters(TGeometry &Its, const TImage *Image);
	void Draw(const std::shared_ptr<const TGeometry> &Geometry, Rml::Vector2f Move, TImage *Image);
	void DrawNow(IMoving &Its);
	[[nodiscard]] patella::platform::TEdgeRect FromCorner() const { return {Run.Clip.left - Run.Left, Run.Clip.top - Run.Top, Run.Clip.right - Run.Left, Run.Clip.bottom - Run.Top}; }
	int NumberOf(TImage &Image);

	TReadPicture ReadPicture;
	std::map<std::string, TImage *, std::less<>> Own;
	std::vector<std::pair<int, unsigned>> Freed; // images of the surface that nothing needs any more, with their generation
	TRun Run;
	unsigned Gone = 0; // counts the images that RmlUi gave back; a record may have had one of them
};

} // namespace patella::ui
