// SurfaceVulkan.cpp: the Vulkan engine's surface on the client's window (SurfaceVulkan.h).
//
// Every function follows its counterpart in the original's Direct3D 9 engine, surfaceDX9.cpp (the comments name it),
// with the Direct3D 9 calls replaced: ColorFill by TRenderer::Fill, the dynamic vertex buffer by TRenderer::Draw,
// LockRect by TRenderer::Upload, ApplyColorKey's read-back by TRenderer::ReplaceColor, Present by TRenderer::Present.
// The state surfaceDX9.cpp keeps in file statics (the current target and texture numbers, the colour keys, the queued
// vertices, the frame counter) is kept the same way, so it outlives the surface object as there. No PATELLA_ASSERT
// (an index out of range is ignored), and the Vulkan back end's failures become PROGRAM_ERROR 12, as Direct3D's
// device failures.
//
// The window system (vulkan/WindowSystem.h): the main window's client area, the screen's size and each device's
// surface come from SDL3 (SDL_Vulkan_CreateSurface). Still Win32: the devices' own windows (PresentWindow.h). The
// fullscreen display mode is the platform's IWindow::SetFullscreenMode (SDL3's SDL_SetWindowFullscreenMode on every
// system).
//
// Headless (platform/Window.h IWindow::Headless): the device gets no surface (TRenderer renders into its images and
// presents nothing), and fullscreen mode does not change the display's mode. The devices' windows are made as always.

#include "common.h"
#include "vulkan/SurfaceVulkan.h"
#include "vulkan/DeviceSettings.h"
#include "Preferences.h"
#include "Surface.h"
#include "graphics.h"
#include "log/Log.h"
#include "platform/Platform.h"
#include "vulkan/DeviceChoice.h"
#include "vulkan/PresentWindow.h"
#include "vulkan/Quads.h"
#include "vulkan/Renderer.h"
#include "vulkan/WindowSystem.h"
#include <algorithm>
#include <array>

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <span>
#include <string>
#include <vector>

// GUI.cpp (GUI.h is not warning-free at the full level; the engine needs only this).
void DrawSkin(int Surface, int x, int y, int width, int height, int skin, int srcx, int srcy);

using patella::vulkan::TDeviceKind;
using patella::vulkan::TDeviceRequest;
using patella::vulkan::TFilter;
using patella::vulkan::TQuad;
using patella::vulkan::TRenderer;
using patella::vulkan::TVulkanError;

namespace {

// surfaceDX9.cpp's file data.
int CurrentTargetNumber = -1;
std::array<uint32, NUMBER_OF_SURFACES_VULKAN> SurfaceKeys; // surfaceDX9.cpp ColorKey; 0 when the surface has none
std::vector<TQuad> Vertices;                               // the queued quads (6 vertices each)
int CurrentTexture;
uint32 FrameCount;
double LastFPSTime;
// Counts the devices, so that a page's image of an older one is known (Patella-Plus). A page's image is the generation's
// low bits and the renderer's image below them.
unsigned PageGeneration = 1;
constexpr int PlaceBits = 8;
constexpr unsigned GenerationMask = 0x7fffff;

// The windows the devices present in (PresentWindow.h): one per device, a child of the main
// window. They outlive the surface object (a device switch deletes it), so the window of the device
// before a switch keeps its last frame until the next device has shown one.
patella::vulkan::TPresentWindows PresentWindows;

constexpr double SettledTime = 5000.0; // milliseconds after which a new device may fail as well (Init)
const int VertexLimit = 9600;          // surfaceDX9.cpp's vertex buffer

// The window system of the client's window (WindowSystem.h).
patella::vulkan::IWindowSystem &WindowSystem()
{
	return patella::vulkan::SdlWindowSystem();
}

// A rectangle from the origin to Size.
patella::platform::TEdgeRect SizeRect(int Width, int Height)
{
	return patella::platform::TEdgeRect{0, 0, Width, Height};
}

uint32 Xrgb(int R, int G, int B)
{
	return 0xff000000u | (uint32)(R & 0xff) << 16 | (uint32)(G & 0xff) << 8 | (uint32)(B & 0xff);
}

} // namespace

// --- the engine choice (Surface.cpp) ---

bool IsVulkanInstalled()
{
	return patella::vulkan::LoaderAvailable();
}

TSurface *CreateSurfaceVulkan(patella::platform::TSurfaceShared &Shared)
{
	return new TSurfaceVulkan(Shared); // NOLINT(cppcoreguidelines-owning-memory): the factory of the engine selection, which owns the surface (Surface.cpp)
}

// The name of the device the engine runs on (DeviceSettings.h; the advanced options show it).
const char *GetDeviceName()
{
	const TSurfaceVulkan *Engine = static_cast<TSurfaceVulkan *>(GraphicsEngine().GetSurface());
	return Engine != nullptr ? Engine->DeviceName() : "";
}

const char *TSurfaceVulkan::DeviceName() const
{
	return Renderer != nullptr && Renderer->Created() ? Renderer->Device().Name.c_str() : "";
}

// The device request: the graphics device choice (DeviceSettings.h: the advanced options' buttons,
// Patella.ini, PATELLA_VULKAN), the CPU driver next to the executable, the window the device presents in
// (Window, a device's window; nullptr, or a headless client: no surface) and its surface through the
// window system.
TDeviceRequest TSurfaceVulkan::Request(patella::platform::TWindowHandle Window)
{
	TDeviceRequest Result;
	const patella::vulkan::TDeviceChoice Choice = GetDeviceChoice();
	Result.Kind = Choice.Kind;
	Result.GpuIndex = Choice.Kind == TDeviceKind::Gpu ? Choice.GpuIndex : -1;
	Result.CpuDriverManifest = GetCpuDriverManifest();
	const char *const Validation = std::getenv("PATELLA_VULKAN_VALIDATION"); // NOLINT(concurrency-mt-unsafe): read on the window's thread
	Result.Validation = Validation != nullptr && Validation[0] == '1';
	if (Window != nullptr && !patella::platform::Platform().Window.Headless()) {
		patella::vulkan::IWindowSystem &System = WindowSystem();
		Result.SurfaceExtension = System.SurfaceExtension();
		if (Result.SurfaceExtension.empty())
			throw TVulkanError("the window system names no surface extension");
		Result.CreateSurface = [&System, Window](VkInstance Instance) { return System.CreateSurface(Instance, Window); };
	}
	return Result;
}

// The device cannot go on (a driver that was reset or replaced, a window surface that is gone). Nothing is drawn until the
// next Init makes a new one.
void TSurfaceVulkan::DeviceFailed(const TVulkanError &Error)
{
	if (Failed)
		return;
	patella::log::Error("the graphics device failed: {}", Error.what());
	Failed = true;
}

// Work for the renderer, dropped while there is no device that works.
template <typename TWork>
void TSurfaceVulkan::Render(TWork Work)
{
	if (Renderer == nullptr || Failed)
		return;
	try {
		Work(*Renderer);
	} catch (const TVulkanError &Error) {
		DeviceFailed(Error);
	}
}

// A mod's image or window failed: that alone is no reason for a new device, unless it took the device with it.
void TSurfaceVulkan::PageFailed(const char *What, const TVulkanError &Error)
{
	patella::log::Warn("{}: {}", What, Error.what());
	if (!Renderer->Usable())
		DeviceFailed(Error);
}

// surfaceDX9.cpp TestEngine: a device for the window, released again. Its surface is on a hidden child
// window of its own (PresentWindow.h), so the test leaves nothing bound to the main window or to a window
// that shows frames.
bool TSurfaceVulkan::TestEngine()
{
	TSurface::TestEngine();
	if (!IsVulkanInstalled())
		return false;
	try {
		const patella::vulkan::TTestWindow Window(MainWindow());
		// A headless run has no window to test on (SDL's dummy driver has no Vulkan windows on Linux); its device is
		// created without a surface, as the headless client's are.
		if (hWindow != nullptr && Window.Handle() == nullptr && !patella::platform::Platform().Window.Headless())
			return false;
		TRenderer Test;
		Test.Create(Request(static_cast<patella::platform::TWindowHandle>(Window.Handle())));
	} catch (const TVulkanError &Error) {
		patella::log::Warn("the graphics device's test failed: {}", Error.what());
		return false;
	}
	return true;
}

// --- surfaceDX9.cpp's helpers ---

// AddShadeQuad: the texture coordinates are relative to TEMP_SURFACE.
void TSurfaceVulkan::AddShadeQuad(int Left, int Top, int Right, int Bottom, uint32 TopLeft, uint32 TopRight,
	uint32 BottomRight, uint32 BottomLeft)
{
	const double Left_u = (Left + 0.5) / Rect[TEMP_SURFACE].right;
	const double Right_u = (Right + 0.5) / Rect[TEMP_SURFACE].right;
	const double Top_v = (Top + 0.5) / Rect[TEMP_SURFACE].bottom;
	const double Bottom_v = (Bottom + 0.5) / Rect[TEMP_SURFACE].bottom;
	Shade.push_back({Left, Top, Right, Bottom, (float)Left_u, (float)Right_u, (float)Top_v, (float)Bottom_v, TopLeft,
		TopRight, BottomRight, BottomLeft});
}

// Patella-Plus, not in the original: without the anti-aliasing option the linear sampler state draws unsmoothed
// (Quads.h's Nearest).
static TFilter DrawFilter(TFilter Filter)
{
	return Filter == TFilter::Linear && !Preferences().GetAntialiasing() ? TFilter::Nearest : Filter;
}

// FlushVertices: the queued quads into the device's target with its texture and sampler.
void TSurfaceVulkan::FlushVertices()
{
	if (!Vertices.empty()) {
		if (DeviceTarget >= 0) {
			Render([this](TRenderer &To) {
				To.Draw(DeviceTarget, DeviceTexture >= 0 ? DeviceTexture : WhiteTexture, DrawFilter(Filter),
					Vertices.data(), Vertices.size());
			});
		}
		Vertices.clear();
	}
}

// SetTexture: SCREEN_SURFACE's texture is ScreenTexture.
void TSurfaceVulkan::SetTexture(int Surface)
{
	if (CurrentTexture != Surface) {
		FlushVertices();
		DeviceTexture = Surface == SCREEN_SURFACE ? ScreenTexture : Image[Surface];
		CurrentTexture = Surface;
	}
}

void TSurfaceVulkan::SetRenderTarget(int Surface)
{
	if (CurrentTargetNumber != Surface) {
		FlushVertices();
		DeviceTarget = Image[Surface];
		CurrentTargetNumber = Surface;
	}
	CurrentTarget = Image[Surface];
}

// The device goes before its window is retired (PresentWindow.h).
TSurfaceVulkan::~TSurfaceVulkan()
{
	Renderer.reset();
	PresentWindows.Retire();
}

bool TSurfaceVulkan::ClipRect(TRect Clip, patella::platform::TEdgeRect *Area, patella::platform::TEdgeRect *Source)
{
	const int ClipRight = Clip.x + Clip.width;
	const int ClipBottom = Clip.y + Clip.height;
	if (Area->left < ClipRight && Area->top < ClipBottom && Area->right > Clip.x && Area->bottom > Clip.y) {
		if (Area->left < Clip.x) {
			Source->left += Clip.x - Area->left;
			Area->left = Clip.x;
		}
		if (Area->top < Clip.y) {
			Source->top += Clip.y - Area->top;
			Area->top = Clip.y;
		}
		if (Area->right > ClipRight) {
			Source->right += Clip.width - Area->right + Clip.x;
			Area->right = ClipRight;
		}
		if (Area->bottom > ClipBottom) {
			Source->bottom += Clip.height - Area->bottom + Clip.y;
			Area->bottom = ClipBottom;
		}
		return true;
	}
	return false;
}

void TSurfaceVulkan::ResetFrameTimer()
{
	const double Now = patella::platform::Platform().Clock.Milliseconds();
	StartTime = Now;
	Framerate = 0xffff;
	NextFrame = Now;
	FPS = 0.0;
	FrameTime = 1000.0 / 0xffff;
}

void TSurfaceVulkan::WaitForNextFrame()
{
	const double Now = patella::platform::Platform().Clock.Milliseconds();
	FrameCount++;
	if (Now - LastFPSTime > 1000.0) {
		FPS = (FrameCount * 1000) / (Now - LastFPSTime);
		FrameCount = 0;
		LastFPSTime = Now;
	}
	NextFrame += FrameTime;
	if (NextFrame > Now)
		patella::platform::Platform().Clock.FrameWait(static_cast<std::uint32_t>((int)(NextFrame - Now)));
	else if (Now - NextFrame > 1.0)
		NextFrame = Now - 1.0;
}

// UpdateWindowRect. The canvas (SCREEN_SURFACE, surfaceDX9.cpp's back buffer of the screen's size)
// grows when the client area is larger than it (a window over several monitors).
void TSurfaceVulkan::UpdateWindowRect()
{
	if (ViewMode == WINDOWED_MODE) {
		const patella::vulkan::TWindowSize Client = WindowSystem().ClientSize(hWindow);
		Rect[PRIMARY_SURFACE] = SizeRect(Client.Width, Client.Height);
		Rect[SCREEN_SURFACE] = SizeRect(Client.Width, Client.Height);
		WindowRect = SizeRect(Client.Width, Client.Height);
		if (Renderer != nullptr && Image[SCREEN_SURFACE] >= 0) {
			const int Canvas = Image[SCREEN_SURFACE];
			const int CanvasWidth = Renderer->ImageWidth(Canvas);
			const int CanvasHeight = Renderer->ImageHeight(Canvas);
			if (Rect[SCREEN_SURFACE].right > CanvasWidth || Rect[SCREEN_SURFACE].bottom > CanvasHeight) {
				FlushVertices();
				Render([&](TRenderer &To) {
					To.ResizeImage(Canvas,
						Rect[SCREEN_SURFACE].right > CanvasWidth ? Rect[SCREEN_SURFACE].right : CanvasWidth,
						Rect[SCREEN_SURFACE].bottom > CanvasHeight ? Rect[SCREEN_SURFACE].bottom : CanvasHeight);
				});
			}
		}
	}
}

// Direct3D 9's ColorFill: a rectangle that does not lie inside the surface is refused (D3DERR_INVALIDCALL).
void TSurfaceVulkan::ColorFill(int Target, const patella::platform::TEdgeRect *R, uint32 Color)
{
	if (Renderer == nullptr || Target < 0)
		return;
	if (R->left < 0 || R->top < 0 || R->left >= R->right || R->top >= R->bottom
		|| R->right > Renderer->ImageWidth(Target) || R->bottom > Renderer->ImageHeight(Target))
		return;
	Render([&](TRenderer &To) { To.Fill(Target, R->left, R->top, R->right, R->bottom, Color); });
}

void TSurfaceVulkan::SetPixel(int Surface, int x, int y, TRGBColor Color)
{
	const patella::platform::TEdgeRect R = {x, y, x + 1, y + 1};
	SetRenderTarget(Surface);
	FlushVertices();
	ColorFill(CurrentTarget, &R, Xrgb(Color.R, Color.G, Color.B));
}

void TSurfaceVulkan::FillRectangle(int Surface, TRect Area, TRGBColor Color)
{
	const patella::platform::TEdgeRect R = {Area.x, Area.y, Area.x + Area.width, Area.y + Area.height};
	if (R.top != R.bottom && R.left != R.right) {
		SetRenderTarget(Surface);
		FlushVertices();
		ColorFill(CurrentTarget, &R, Xrgb(Color.R, Color.G, Color.B));
	}
}

void TSurfaceVulkan::FillRectangleClipped(int Surface, TRect Area, TRGBColor Color, TRect Clip)
{
	patella::platform::TEdgeRect R = {Area.x, Area.y, Area.x + Area.width, Area.y + Area.height};
	if (R.top != R.bottom && R.left != R.right) {
		patella::platform::TEdgeRect Unused = R;
		if (ClipRect(Clip, &R, &Unused)) {
			SetRenderTarget(Surface);
			FlushVertices();
			ColorFill(CurrentTarget, &R, Xrgb(Color.R, Color.G, Color.B));
		}
	}
}

void TSurfaceVulkan::DrawHorizontalLine(int Surface, int x, int y, int Length, TRGBColor Color)
{
	const patella::platform::TEdgeRect R = {x, y, x + Length, y + 1};
	if (R.top != R.bottom && R.left != R.right) {
		SetRenderTarget(Surface);
		FlushVertices();
		ColorFill(CurrentTarget, &R, Xrgb(Color.R, Color.G, Color.B));
	}
}

void TSurfaceVulkan::DrawVerticalLine(int Surface, int x, int y, int Length, TRGBColor Color)
{
	const patella::platform::TEdgeRect R = {x, y, x + 1, y + Length};
	if (R.top != R.bottom && R.left != R.right) {
		SetRenderTarget(Surface);
		FlushVertices();
		ColorFill(CurrentTarget, &R, Xrgb(Color.R, Color.G, Color.B));
	}
}

// WriteImage: RGB data into a cache surface's texture; the pixels of the surface's colour key become
// transparent. Below SPRITE_SURFACE the data goes into ScreenTexture at (x, y) and the whole 106x106
// texture is blitted to AUTOMAP_SURFACE with point filtering, whatever ToSurface is.
void TSurfaceVulkan::WriteImage(int ToSurface, int x, int y, int PartWidth, int PartHeight, uint8 *Data)
{
	if (ToSurface < 0 || ToSurface >= NUMBER_OF_SURFACES_VULKAN || PartWidth <= 0 || PartHeight <= 0)
		return;
	std::vector<uint32_t> Pixels((size_t)PartWidth * (size_t)PartHeight);
	for (int i = 0; i < PartHeight; i++) {
		for (int j = 0; j < PartWidth; j++) {
			uint32 Color = Xrgb(Data[0], Data[1], Data[2]);
			if (Color == SurfaceKeys[ToSurface])
				Color = (uint32)Data[0] << 16 | (uint32)Data[1] << 8 | Data[2];
			Data += 3;
			Pixels[(size_t)i * (size_t)PartWidth + (size_t)j] = Color;
		}
	}
	if (ToSurface < SPRITE_SURFACE) {
		Render([&](TRenderer &To) {
			To.Upload(ScreenTexture, x, y, PartWidth, PartHeight, Pixels.data(), (size_t)PartWidth);
		});
		Filter = TFilter::Point;
		BlitRect(AUTOMAP_SURFACE, 0, 0, SCREEN_SURFACE, TRect(0, 0, 106, 106));
		FlushVertices();
		Filter = TFilter::Linear;
		return;
	}
	if (Image[ToSurface] >= 0) {
		Render([&](TRenderer &To) {
			To.Upload(Image[ToSurface], x, y, PartWidth, PartHeight, Pixels.data(), (size_t)PartWidth);
		});
	}
}

// ApplyColorKey: the pixels of ColorKey in the top left 64x64 of Surface become transparent white
// (0x00ffffff), written back to STRETCH_SURFACE from Rect[Surface]'s corner.
void TSurfaceVulkan::ApplyColorKey(int Surface, TRGBColor Key)
{
	if (Image[Surface] < 0)
		return;
	Render([&](TRenderer &To) {
		To.ReplaceColor(Image[Surface], 0, 0, 64, 64, Xrgb(Key.R, Key.G, Key.B), 0x00ffffffu);
	});
}

// FlushShade: copies TEMP_SURFACE to PRIMARY_SURFACE and draws the shaded rectangles into TEMP_SURFACE.
void TSurfaceVulkan::FlushShade()
{
	StretchBlitRect(PRIMARY_SURFACE, TRect(0, 0, Rect[TEMP_SURFACE].right, Rect[TEMP_SURFACE].bottom), TEMP_SURFACE,
		TRect(0, 0, Rect[TEMP_SURFACE].right, Rect[TEMP_SURFACE].bottom));
	SetTexture(PRIMARY_SURFACE);
	SetRenderTarget(TEMP_SURFACE);
	if (DeviceTarget >= 0) {
		Render([this](TRenderer &To) {
			To.Draw(DeviceTarget, DeviceTexture >= 0 ? DeviceTexture : WhiteTexture, DrawFilter(Filter),
				Shade.data(), Shade.size());
		});
	}
	Shade.clear();
}

// ShadeRectangles: MapWindow.cpp's light, only on TEMP_SURFACE. The corner colours are top left, top
// right, bottom left, bottom right.
void TSurfaceVulkan::ShadeRectangles(int Surface, int Count, TRect *Rects, TRGBColor *Colors)
{
	if (Surface == TEMP_SURFACE && Renderer != nullptr) {
		Shade.clear();
		for (int i = 0; i < Count; i++) {
			const TRect *R = &Rects[i];
			const TRGBColor *C = &Colors[i * 4];
			AddShadeQuad(R->x, R->y, R->x + R->width, R->y + R->height, Xrgb(C[0].R, C[0].G, C[0].B),
				Xrgb(C[1].R, C[1].G, C[1].B), Xrgb(C[3].R, C[3].G, C[3].B), Xrgb(C[2].R, C[2].G, C[2].B));
		}
		if (!Shade.empty())
			FlushShade();
	}
}

// FinishFrame.
void TSurfaceVulkan::FinishFrame()
{
	if (ViewMode != 0) {
		WaitForNextFrame();
		FlushVertices();
		if (Renderer != nullptr && Image[SCREEN_SURFACE] >= 0) {
			const int x = Rect[SCREEN_SURFACE].left;
			const int y = Rect[SCREEN_SURFACE].top;
			const int ShownWidth = Rect[SCREEN_SURFACE].right - x;
			const int ShownHeight = Rect[SCREEN_SURFACE].bottom - y;
			Render([&](TRenderer &From) {
				// The device's window covers the main window's client area; once it shows a frame, the
				// window of the device before it goes.
				PresentWindows.Fit();
				if (From.Present(Image[SCREEN_SURFACE], x, y, ShownWidth, ShownHeight,
						(uint32_t)(WindowRect.right - WindowRect.left), (uint32_t)(WindowRect.bottom - WindowRect.top),
						Preferences().GetAntialiasing(), Preferences().GetVSync()))
					PresentWindows.Presented();
			});
		}
	}
}

// ExitDisplay: releases the device and its surfaces (only after InitSurfaces, as surfaceDX9.cpp's only
// while DirectDraw exists); a fullscreen display mode goes back to the desktop's, as when Direct3D 9
// releases a fullscreen device.
void TSurfaceVulkan::ExitDisplay()
{
	if (!Initialized)
		return;
	Vertices.clear();
	Shade.clear();
	Renderer.reset();
	Failed = false;
	PageGeneration++;
	PresentWindows.Retire();
	for (int i = 0; i < NUMBER_OF_SURFACES_VULKAN; i++)
		Image[i] = -1;
	ScreenTexture = -1;
	WhiteTexture = -1;
	DeviceTarget = -1;
	DeviceTexture = -1;
	CurrentTarget = -1;
	CacheSurfaces = 0;
	if (DisplayModeSet) {
		// The original's ChangeDisplaySettingsA(nullptr, 0): the platform's IWindow::SetFullscreenMode.
		patella::platform::Platform().Window.SetFullscreenMode(hWindow, nullptr);
		DisplayModeSet = false;
	}
	ViewMode = 0;
}

void TSurfaceVulkan::ResetDisplay(int VMode, TFullscreenMode *GMode)
{
	try {
		InitDisplay(VMode, GMode);
		CreateSurfaces();
	} catch (const TProgramError &Error) {
		try {
			ExitDisplay();
		} catch (...) { // NOLINT(bugprone-empty-catch): the clean-up's own failure must not replace the error thrown on below
		}
		throw Error;
	}
}

// RestoreSurfaces: nothing to reset (surfaceDX9.cpp's TestCooperativeLevel); Init replaces a device that failed.
void TSurfaceVulkan::RestoreSurfaces(int, TFullscreenMode *)
{
	Unavailable = false;
}

// Init: switches to VMode (with the resolution Resolution in fullscreen mode) only when something
// changes, or always with Force. Patella-Plus: also when the device failed, but one that fails within SettledTime of
// the last is given up (PROGRAM_ERROR 12). A chosen device that does not come back is
// left for the automatic choice, as at the start (Surface.cpp SurfaceInitInstance); Patella.ini keeps the choice.
bool TSurfaceVulkan::Init(patella::platform::TWindowHandle *Window, int VMode, TFullscreenMode *Resolution, bool Force)
{
	Ready = false;
	if (Failed) {
		const double Now = patella::platform::Platform().Clock.Milliseconds();
		if (Rebuilt && Now - RebuildTime < SettledTime)
			throw TProgramError{PROGRAM_ERROR::SURFACE};
		ExitDisplay();
		hWindow = *Window;
		Rebuilt = true;
		RebuildTime = Now;
		try {
			ResetDisplay(VMode, Resolution);
		} catch (const TProgramError &) {
			if (GetDeviceChoice().Kind == TDeviceKind::Automatic)
				throw;
			SetDeviceChoice(patella::vulkan::TDeviceChoice{});
			ResetDisplay(VMode, Resolution);
		}
		patella::log::Warn("a new graphics device: {}", DeviceName());
	} else if (Force) {
		ExitDisplay();
		hWindow = *Window;
		ResetDisplay(VMode, Resolution);
	} else if (VMode == WINDOWED_MODE) {
		switch (ViewMode) {
		case FULLSCREEN_MODE:
			ExitDisplay();
			[[fallthrough]];
		case 0:
			hWindow = *Window;
			ResetDisplay(WINDOWED_MODE, nullptr);
			break;
		case WINDOWED_MODE:
			if (hWindow != *Window)
				hWindow = *Window;
			UpdateWindowRect();
			break;
		default:
			break;
		}
	} else if (VMode == FULLSCREEN_MODE) {
		if (ViewMode != FULLSCREEN_MODE || Resolution->Width != Width || Resolution->Height != Height
			|| Resolution->Depth != Depth) {
			ExitDisplay();
			hWindow = *Window;
			ResetDisplay(FULLSCREEN_MODE, Resolution);
		}
	}
	RestoreSurfaces(VMode, Resolution);
	return true;
}

// The display modes as surfaceDX9.cpp's DirectDraw 4 EnumDisplayModes(0) and its callback gave them: the
// display's modes in the order EnumDisplaySettings lists them, each size and depth once (without
// DDEDM_REFRESHRATES DirectDraw folds the refresh rates), at least 640x480 and 16 bits. Frequency is 0:
// DirectDraw then reports none, and the callback tested the refresh rate's flag in the pixel format's
// flags, where it is never set. The modes are the platform's IWindow::DisplayMode (platform/Window.h;
// SDL3's list on every system, with the deliberate differences of platform/DisplayModeList.h).
int TSurfaceVulkan::GetFullscreenModes(TFullscreenMode **Modes)
{
	*Modes = nullptr;
	if (!Initialized)
		return 0;
	std::vector<TFullscreenMode> Found;
	patella::platform::TDisplayMode Mode;
	for (unsigned int Index = 0; patella::platform::Platform().Window.DisplayMode(Index, Mode); Index++) {
		TFullscreenMode Listed;
		Listed.Width = Mode.Width;
		Listed.Height = Mode.Height;
		Listed.Depth = Mode.Depth;
		Listed.Frequency = 0;
		if (Listed.Width < 640 || Listed.Height < 480 || Listed.Depth < 16)
			continue;
		bool Known = false;
		for (const TFullscreenMode &Other : Found)
			Known = Known || (Other.Width == Listed.Width && Other.Height == Listed.Height && Other.Depth == Listed.Depth);
		if (!Known)
			Found.push_back(Listed);
	}
	NumberOfModes = (int)Found.size();
	if (Found.empty())
		return 0;
	*Modes = new TFullscreenMode[Found.size()]; // NOLINT(cppcoreguidelines-owning-memory): TSurface's interface: the caller frees the array (delete[])
	for (size_t i = 0; i < Found.size(); i++)
		(*Modes)[i] = Found[i];
	return NumberOfModes;
}

bool TSurfaceVulkan::SurfaceRecreated(int)
{
	return Ready;
}

bool TSurfaceVulkan::CanShadeRectangles()
{
	return Renderer != nullptr;
}

void TSurfaceVulkan::ExitSurfaces()
{
	ExitDisplay();
	Initialized = false;
}

TSurfaceVulkan::TSurfaceVulkan(patella::platform::TSurfaceShared &Shared) : TSurface(Shared)
{
	Ready = false;
	Rect.fill(patella::platform::TEdgeRect{});
	WindowRect = patella::platform::TEdgeRect{};
	Initialized = false;
	for (int i = 0; i < NUMBER_OF_SURFACES_VULKAN; i++)
		Image[i] = -1;
	ScreenTexture = -1;
	WhiteTexture = -1;
	DeviceTarget = -1;
	DeviceTexture = -1;
	CurrentTarget = -1;
	Filter = TFilter::Linear;
	DisplayModeSet = false;
}

// AddQuad: six vertices of a textured quad; a full buffer is drawn.
void TSurfaceVulkan::AddQuad(int Left, int Top, int Right, int Bottom, double Left_u, double Right_u, double Top_v,
	double Bottom_v, uint32 TopLeft, uint32 TopRight, uint32 BottomRight, uint32 BottomLeft)
{
	Vertices.push_back({Left, Top, Right, Bottom, (float)Left_u, (float)Right_u, (float)Top_v, (float)Bottom_v,
		TopLeft, TopRight, BottomRight, BottomLeft});
	if ((int)Vertices.size() * 6 == VertexLimit)
		FlushVertices();
}

void TSurfaceVulkan::StretchBlitRect(int ToSurface, TRect Destination, int FromSurface, TRect Source)
{
	SetRenderTarget(ToSurface);
	SetTexture(FromSurface);
	AddQuad(Destination.x, Destination.y, Destination.x + Destination.width, Destination.y + Destination.height,
		(Source.x + 0.5) / Rect[FromSurface].right, (Source.x + Source.width + 0.5) / Rect[FromSurface].right,
		(Source.y + 0.5) / Rect[FromSurface].bottom, (Source.y + Source.height + 0.5) / Rect[FromSurface].bottom,
		0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff);
}

// BlitRectClipped: ScreenTexture (SCREEN_SURFACE) is always mapped as a whole.
void TSurfaceVulkan::BlitRectClipped(int ToSurface, int x, int y, int FromSurface, TRect FromRect, TRect Clip)
{
	patella::platform::TEdgeRect To = {x, y, x + FromRect.width, y + FromRect.height};
	patella::platform::TEdgeRect From = {FromRect.x, FromRect.y, FromRect.x + FromRect.width, FromRect.y + FromRect.height};
	if (ClipRect(Clip, &To, &From)) {
		SetRenderTarget(ToSurface);
		SetTexture(FromSurface);
		double Left_u, Right_u, Top_v, Bottom_v;
		if (FromSurface == SCREEN_SURFACE) {
			Left_u = 0.0;
			Right_u = 1.0;
			Top_v = 0.0;
			Bottom_v = 1.0;
		} else {
			Left_u = (From.left + 0.5) / Rect[FromSurface].right;
			Right_u = (From.right + 0.5) / Rect[FromSurface].right;
			Top_v = (From.top + 0.5) / Rect[FromSurface].bottom;
			Bottom_v = (From.bottom + 0.5) / Rect[FromSurface].bottom;
		}
		AddQuad(To.left, To.top, To.right, To.bottom, Left_u, Right_u, Top_v, Bottom_v, 0xffffffff, 0xffffffff,
			0xffffffff, 0xffffffff);
	}
}

// InitSurfaces: the start state. surfaceDX9.cpp creates DirectDraw 4 here for the modes and the stretch
// capabilities; the modes come from the platform's list now (GetFullscreenModes), and Vulkan stretches on
// every device, so CanStretch is set (surfaceDX9.cpp: DirectDraw's four stretch and shrink flags).
void TSurfaceVulkan::InitSurfaces()
{
	hWindow = nullptr;
	ViewMode = 0;
	Initialized = false;
	Renderer.reset();
	PresentWindows.Retire();
	Shared.CacheSurfaceWidth = 512;
	Shared.CacheSurfaceHeight = 512;
	CurrentTarget = -1;
	for (int i = 0; i < NUMBER_OF_SURFACES_VULKAN; i++) {
		Image[i] = -1;
		SurfaceKeys[i] = 0;
	}
	Rect[TEMP_SURFACE] = SizeRect(640, 480);
	Rect[STRETCH_SURFACE] = SizeRect(64, 64);
	Rect[CACHE_SURFACE] = SizeRect(512, 384);
	Rect[AUTOMAP_SURFACE] = SizeRect(106, 106);
	for (int i = SPRITE_SURFACE; i < NUMBER_OF_SURFACES_VULKAN; i++) {
		Rect[i].left = 0;
		Rect[i].top = 0;
		Rect[i].right = Shared.CacheSurfaceWidth;
		Rect[i].bottom = Shared.CacheSurfaceHeight;
	}
	Initialized = true;
	CanStretch = true;
	Preferences().SetDefaultNoStretching(CanStretch == false);
	ResetFrameTimer();
	SetFramerateLimit(Preferences().GetConfineFramerate());
}

void TSurfaceVulkan::SetSourceColorKey(int ToSurface, TRGBColor Key)
{
	if (ToSurface < 0 || ToSurface >= NUMBER_OF_SURFACES_VULKAN)
		return;
	SurfaceKeys[ToSurface] = Xrgb(Key.R, Key.G, Key.B);
}

// WriteMaskedImage: a 32x32 sprite with a colour mask; see surfaceDX9.cpp.
void TSurfaceVulkan::WriteMaskedImage(int ToSurface, int x, int y, int PartWidth, int PartHeight, uint8 *Data,
	uint8 *Mask, TRGBColor *Colors)
{
	if (ToSurface < 0 || ToSurface >= NUMBER_OF_SURFACES_VULKAN || PartWidth <= 0 || PartHeight <= 0)
		return;
	const int Size = PartWidth * PartHeight;
	std::vector<uint32_t> Pixels((size_t)Size);
	for (int i = 0; i < Size; i++) {
		const uint8 *From = &Data[i * 3];
		int Index = -1; // the colour of the tint, or -1: the pixel is copied
		uint8 R = 0, G = 0, B = 0, A = 0;
		if (Mask != nullptr) {
			const uint8 *M = &Mask[i * 3];
			if (M[0] == 0xff) {
				if (M[1] == 0xff) {
					if (M[2] == 0)
						Index = 0;
				} else if (M[1] == 0 && M[2] == 0) {
					Index = 1;
				}
			} else if (M[0] == 0) {
				if (M[1] == 0xff) {
					if (M[2] == 0)
						Index = 2;
				} else if (M[1] == 0 && M[2] == 0xff) {
					Index = 3;
				}
			}
		} else if (From[0] != Colors[1].R || From[1] != Colors[1].G || From[2] != Colors[1].B) {
			Index = 0;
		}
		if (Index >= 0) {
			const int Grey = (From[1] * 59 + From[0] * 30 + From[2] * 11) / 100;
			const TRGBColor *C = &Colors[Index];
			R = (uint8)(C->R * Grey / 256);
			G = (uint8)(C->G * Grey / 256);
			B = (uint8)(C->B * Grey / 256);
			A = 0xff;
		} else {
			R = From[0];
			G = From[1];
			B = From[2];
			A = Xrgb(From[0], From[1], From[2]) != SurfaceKeys[ToSurface] ? 0xff : 0;
		}
		Pixels[(size_t)i] = (uint32)A << 24 | (uint32)R << 16 | (uint32)G << 8 | B;
	}
	if (Image[ToSurface] >= 0) {
		Render([&](TRenderer &To) {
			To.Upload(Image[ToSurface], x, y, PartWidth, PartHeight, Pixels.data(), (size_t)PartWidth);
		});
	}
}

// StretchBlit: a scaled blit goes through TEMP_SURFACE (the source with a one-pixel border of
// Highlight, or skin 185 while Flag26 is set) and STRETCH_SURFACE; Highlight is the colour key of the
// result.
void TSurfaceVulkan::StretchBlit(int ToSurface, TRect ToRect, int FromSurface, TRect FromRect, TRGBColor ColorKey,
	TRGBColor Highlight, TRect Clip)
{
	if (ToRect.width == FromRect.width && ToRect.height == FromRect.height) {
		BlitClipped(ToSurface, ToRect.x, ToRect.y, FromSurface, FromRect, ColorKey, Clip);
		return;
	}
	if (Flag26)
		DrawSkin(TEMP_SURFACE, 0, 0, FromRect.width + 1, FromRect.height + 1, SKIN_CONSOLE_BACKGROUND, 0, 0);
	else
		FillRectangle(TEMP_SURFACE, TRect(0, 0, FromRect.width + 1, FromRect.height + 1), Highlight);
	Blit(TEMP_SURFACE, 0, 0, FromSurface, FromRect, ColorKey);
	StretchBlitRect(STRETCH_SURFACE, TRect(0, 0, ToRect.width, ToRect.height), TEMP_SURFACE,
		TRect(0, 0, FromRect.width, FromRect.height));
	if (!Flag26) {
		FlushVertices();
		ApplyColorKey(STRETCH_SURFACE, Highlight);
	}
	BlitClipped(ToSurface, ToRect.x, ToRect.y, STRETCH_SURFACE, TRect(0, 0, ToRect.width, ToRect.height), Highlight,
		Clip);
}

// Blit: clipped to the target surface.
void TSurfaceVulkan::Blit(int ToSurface, int x, int y, int FromSurface, TRect FromRect, TRGBColor ColorKey)
{
	TRect Clip;
	GetSurfaceRect(ToSurface, &Clip);
	BlitClipped(ToSurface, x, y, FromSurface, FromRect, ColorKey, Clip);
}

void TSurfaceVulkan::BlitRect(int ToSurface, int x, int y, int FromSurface, TRect FromRect)
{
	TRect Clip;
	GetSurfaceRect(ToSurface, &Clip);
	BlitRectClipped(ToSurface, x, y, FromSurface, FromRect, Clip);
}

// InitDisplay: fullscreen mode takes GMode's size if GetFullscreenModes lists it, otherwise the last mode
// listed (written back into GMode, without its frequency).
void TSurfaceVulkan::InitDisplay(int VMode, TFullscreenMode *GMode)
{
	if (VMode == WINDOWED_MODE) {
		const patella::vulkan::TWindowSize Client = WindowSystem().ClientSize(hWindow);
		Rect[PRIMARY_SURFACE] = SizeRect(Client.Width, Client.Height);
		Rect[SCREEN_SURFACE] = SizeRect(Client.Width, Client.Height);
		WindowRect = SizeRect(Client.Width, Client.Height);
	} else {
		TFullscreenMode *Modes;
		const int Number = GetFullscreenModes(&Modes);
		int i;
		for (i = 0; i < Number; i++) {
			if (GMode->Width == Modes[i].Width && GMode->Height == Modes[i].Height)
				break;
		}
		if (i == Number && Number > 0) {
			GMode->Width = Modes[Number - 1].Width;
			GMode->Height = Modes[Number - 1].Height;
			GMode->Depth = Modes[Number - 1].Depth;
		}
		if (Modes != nullptr)
			delete[] Modes; // NOLINT(cppcoreguidelines-owning-memory): TSurface's interface, above
		Width = GMode->Width;
		Height = GMode->Height;
		Depth = GMode->Depth;
		Rect[PRIMARY_SURFACE] = SizeRect(Width, Height);
		Rect[SCREEN_SURFACE] = SizeRect(Width, Height);
		WindowRect = SizeRect(Width, Height);
	}
	ViewMode = VMode;
}

// CreateSurfaces: the device for ViewMode and every surface, in surfaceDX9.cpp's order. PROGRAM_ERRORs: 8 below 16 bits per pixel on the
// desktop, 12 without a Vulkan device.
void TSurfaceVulkan::CreateSurfaces()
{
	// surfaceDX9.cpp: DirectDraw's GetDisplayMode, the desktop's depth (0 before InitSurfaces). Here the platform's
	// IWindow::DesktopMode (platform/Window.h; SDL3's SDL_GetCurrentDisplayMode).
	patella::platform::TDisplayMode Desktop;
	if (!Initialized || !patella::platform::Platform().Window.DesktopMode(Desktop))
		Desktop.Depth = 0;
	if (Desktop.Depth < 16)
		throw TProgramError{PROGRAM_ERROR::COLOR_DEPTH};
	if (ViewMode == FULLSCREEN_MODE) {
		// Direct3D 9's fullscreen device sets the display mode; the window is already a popup over the
		// whole screen (SdlFrame.cpp's SetDisplayMode: SDL's fullscreen window). Here the platform's
		// IWindow::SetFullscreenMode does (the width, height and bits per pixel; SDL3's SDL_SetWindowFullscreenMode
		// on every system).
		patella::platform::TDisplayMode Mode;
		Mode.Width = Width;
		Mode.Height = Height;
		Mode.Depth = Depth;
		// Headless, the display's mode stays the desktop's (the change counts as made).
		if (!patella::platform::Platform().Window.Headless()) {
			if (!patella::platform::Platform().Window.SetFullscreenMode(hWindow, &Mode))
				throw TProgramError{PROGRAM_ERROR::SURFACE};
			DisplayModeSet = true;
		}
	}
	try {
		// A window of its own for the new device (PresentWindow.h).
		patella::platform::TWindowHandle Window = nullptr;
		if (hWindow != nullptr) {
			Window = PresentWindows.Open(MainWindow());
			if (Window == nullptr)
				throw TVulkanError("the device's window could not be created");
		}
		Renderer = std::make_unique<TRenderer>();
		PageGeneration++;
		Renderer->Create(Request(Window));
		int CanvasWidth, CanvasHeight;
		if (ViewMode == WINDOWED_MODE) {
			const patella::vulkan::TWindowSize Screen = WindowSystem().ScreenSize();
			CanvasWidth = Screen.Width;
			CanvasHeight = Screen.Height;
			if (CanvasWidth < Rect[SCREEN_SURFACE].right)
				CanvasWidth = Rect[SCREEN_SURFACE].right;
			if (CanvasHeight < Rect[SCREEN_SURFACE].bottom)
				CanvasHeight = Rect[SCREEN_SURFACE].bottom;
		} else {
			CanvasWidth = Width;
			CanvasHeight = Height;
		}
		Image[SCREEN_SURFACE] = Renderer->CreateImage(CanvasWidth, CanvasHeight);
		WhiteTexture = Renderer->CreateImage(1, 1);
		Renderer->Fill(WhiteTexture, 0, 0, 1, 1, 0xffffffffu);

		Image[PRIMARY_SURFACE] = Renderer->CreateImage(Rect[TEMP_SURFACE].right, Rect[TEMP_SURFACE].bottom);
		Renderer->Fill(Image[PRIMARY_SURFACE], 0, 0, Rect[TEMP_SURFACE].right, Rect[TEMP_SURFACE].bottom, 0xffff0000u);

		ScreenTexture = Renderer->CreateImage(106, 106);

		Image[TEMP_SURFACE] = Renderer->CreateImage(Rect[TEMP_SURFACE].right, Rect[TEMP_SURFACE].bottom);
		Image[STRETCH_SURFACE] = Renderer->CreateImage(Rect[STRETCH_SURFACE].right, Rect[STRETCH_SURFACE].bottom);
		Image[CACHE_SURFACE] = Renderer->CreateImage(Rect[CACHE_SURFACE].right, Rect[CACHE_SURFACE].bottom);
		Image[AUTOMAP_SURFACE] = Renderer->CreateImage(Rect[AUTOMAP_SURFACE].right, Rect[AUTOMAP_SURFACE].bottom);
		for (int i = 0; i < 16; i++) {
			const int Surface = SPRITE_SURFACE + i;
			Image[Surface] = Renderer->CreateImage(Rect[Surface].right, Rect[Surface].bottom);
			CacheSurfaces++;
		}
	} catch (const TVulkanError &Error) {
		patella::log::Error("no graphics device: {}", Error.what());
		Renderer.reset();
		PresentWindows.Retire();
		throw TProgramError{PROGRAM_ERROR::SURFACE};
	}
	// A new device draws into the back buffer and has no texture. Patella-Plus: the numbers above are forgotten with the old
	// device's (surfaceDX9.cpp's statics outlive it): the map is drawn first now, and would keep sprites without a texture.
	DeviceTarget = Image[SCREEN_SURFACE];
	DeviceTexture = -1;
	CurrentTargetNumber = -1;
	CurrentTexture = -1;
	Filter = TFilter::Linear;
	Unavailable = false;
	Ready = true;
}

void TSurfaceVulkan::GetSurfaceRect(int Surface, TRect *Result)
{
	if (Surface < 0 || Surface >= NUMBER_OF_SURFACES_VULKAN) {
		*Result = TRect();
		return;
	}
	Result->x = Rect[Surface].left;
	Result->y = Rect[Surface].top;
	Result->width = Rect[Surface].right - Rect[Surface].left;
	Result->height = Rect[Surface].bottom - Rect[Surface].top;
}

// A frame thinner than twice the line is filled.
void TSurfaceVulkan::DrawFrameClipped(int Surface, TRect Area, int LineWidth, TRGBColor Color, TRect Clip)
{
	if (Area.width < 2 * LineWidth || Area.height < 2 * LineWidth) {
		FillRectangleClipped(Surface, Area, Color, Clip);
		return;
	}
	FillRectangleClipped(Surface, TRect(Area.x, Area.y, Area.width - LineWidth, LineWidth), Color, Clip);
	FillRectangleClipped(Surface,
		TRect(Area.x + LineWidth, Area.y + Area.height - LineWidth, Area.width - LineWidth, LineWidth), Color, Clip);
	FillRectangleClipped(Surface, TRect(Area.x, Area.y + LineWidth, LineWidth, Area.height - LineWidth), Color, Clip);
	FillRectangleClipped(Surface, TRect(Area.x + Area.width - LineWidth, Area.y, LineWidth, Area.height - LineWidth),
		Color, Clip);
}

void TSurfaceVulkan::DrawFrame(int Surface, TRect Area, int LineWidth, TRGBColor Color)
{
	if (Area.width < 2 * LineWidth || Area.height < 2 * LineWidth) {
		FillRectangle(Surface, Area, Color);
		return;
	}
	FillRectangle(Surface, TRect(Area.x, Area.y, Area.width - LineWidth, LineWidth), Color);
	FillRectangle(Surface, TRect(Area.x + LineWidth, Area.y + Area.height - LineWidth, Area.width - LineWidth, LineWidth),
		Color);
	FillRectangle(Surface, TRect(Area.x, Area.y + LineWidth, LineWidth, Area.height - LineWidth), Color);
	FillRectangle(Surface, TRect(Area.x + Area.width - LineWidth, Area.y, LineWidth, Area.height - LineWidth), Color);
}

// BlitClipped: the colour key is not used.
void TSurfaceVulkan::BlitClipped(int ToSurface, int x, int y, int FromSurface, TRect FromRect, TRGBColor,
	TRect Clip)
{
	BlitRectClipped(ToSurface, x, y, FromSurface, FromRect, Clip);
}

int TSurfaceVulkan::GetCacheSurfaces()
{
	return CacheSurfaces;
}

bool TSurfaceVulkan::IsUnavailable()
{
	return Unavailable;
}

// --- the mods' pages (Patella-Plus, not in the original) ---

unsigned TSurfaceVulkan::PageImageGeneration()
{
	return PageGeneration;
}

// The renderer's image, or -1: none, or of an older device.
int TSurfaceVulkan::PageImagePlace(int PageImage) const
{
	if (Renderer == nullptr || Failed || PageImage <= 0 || static_cast<unsigned>(PageImage) >> PlaceBits != (PageGeneration & GenerationMask))
		return -1;
	const int Place = PageImage & ((1 << PlaceBits) - 1);
	return Renderer->IsPageImage(Place) ? Place : -1;
}

int TSurfaceVulkan::CreatePageImage(int ImageWidth, int ImageHeight, const std::uint32_t *Pixels, bool Smooth)
{
	if (Renderer == nullptr || Failed)
		return 0;
	try {
		const int Place = Renderer->CreatePageImage(ImageWidth, ImageHeight, Smooth);
		if (Place < 0) {
			patella::log::Warn("no room for an image of a mod's window ({}x{})", ImageWidth, ImageHeight);
			return 0;
		}
		Renderer->Upload(Place, 0, 0, ImageWidth, ImageHeight, Pixels, (size_t)ImageWidth);
		return static_cast<int>((PageGeneration & GenerationMask) << PlaceBits | static_cast<unsigned>(Place));
	} catch (const TVulkanError &Error) {
		PageFailed("an image of a mod's window", Error);
	}
	return 0;
}

void TSurfaceVulkan::UpdatePageImage(int PageImage, int x, int y, int PartWidth, int PartHeight, const std::uint32_t *Pixels)
{
	const int Place = PageImagePlace(PageImage);
	if (Place < 0 || x < 0 || y < 0 || PartWidth > Renderer->ImageWidth(Place) - x || PartHeight > Renderer->ImageHeight(Place) - y)
		return;
	try {
		Renderer->Upload(Place, x, y, PartWidth, PartHeight, Pixels, (size_t)PartWidth);
	} catch (const TVulkanError &Error) {
		PageFailed("an image of a mod's window", Error);
	}
}

void TSurfaceVulkan::FreePageImage(int PageImage)
{
	if (const int Place = PageImagePlace(PageImage); Place >= 0)
		Renderer->FreePageImage(Place);
}

void TSurfaceVulkan::DrawPage(std::span<const TPageVertex> PageVertices, std::span<const int> Indices, float x, float y,
	int PageImage, patella::platform::TEdgeRect Clip)
{
	if (Renderer == nullptr || Failed || Image[SCREEN_SURFACE] < 0)
		return;
	const int Place = PageImage == 0 ? WhiteTexture : PageImagePlace(PageImage);
	if (Place < 0)
		return;
	const TEdgeRect &Screen = Rect[SCREEN_SURFACE];
	Clip.left = (std::max)(Clip.left, Screen.left);
	Clip.top = (std::max)(Clip.top, Screen.top);
	Clip.right = (std::min)(Clip.right, Screen.right);
	Clip.bottom = (std::min)(Clip.bottom, Screen.bottom);
	try {
		FlushVertices();
		if (Failed)
			return;
		Renderer->DrawPage(Image[SCREEN_SURFACE], Place, PageVertices, Indices, x, y, Clip);
	} catch (const TVulkanError &Error) {
		PageFailed("a mod's window", Error);
	}
}

void TSurfaceVulkan::SetPartClip(std::optional<patella::platform::TEdgeRect> Clip)
{
	if (Renderer == nullptr || Failed || Image[SCREEN_SURFACE] < 0)
		return;
	try {
		FlushVertices(); // what was drawn before has another clip
		if (Failed)
			return;
		Renderer->SetClip(Image[SCREEN_SURFACE], Clip);
	} catch (const TVulkanError &Error) {
		PageFailed("a part of the screen", Error);
	}
}

// Limits from 10 to 200 frames per second; others mean no limit (0xffff).
void TSurfaceVulkan::SetFramerateLimit(int Limit)
{
	if (Limit < 10 || Limit >= 201)
		Framerate = 0xffff;
	else
		Framerate = Limit;
	FrameTime = 1000.0 / Framerate;
}

double TSurfaceVulkan::GetFPS()
{
	return FPS;
}
