// graphics.cpp: sprites (Tibia.spr), pictures (Tibia.pic), the fonts cut from pictures, the memory and video caches of
// 32x32 tiles, and the functions that draw sprites, objects, outfits, pictures and text through the engine's surface
// (Surface.h).
//
// Only the loaders catch errors: they turn a file error into a PROGRAM_ERROR.

#include "graphics.h"
#include "ClientVersion.h"
#include "BuildConfig.h"
#include "Objects.h"
#include "Script.h"
#include "Status.h"
#include "Surface.h"
#include "Utils.h"
#include "common.h"
#include "compat/span.h"
#include "types/FixedString.h"
#include "Skins.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

// cppcoreguidelines-owning-memory off for the file: the original's raw owners: the window tree owns its children, the
// message queue its blocks, the lists their entries
// NOLINTBEGIN(cppcoreguidelines-owning-memory)

// The data is TGraphics' (graphics.h).

// The six tables are std::unique_ptrs. Their elements have no destructors that act (a picture's Offsets stays raw:
// Exit frees them first), so a table still set when FatalError calls exit(1) is only memory freed during static
// destruction. Where the original stored a new table over one it may still have held (InitMemoryCache, InitFonts,
// LoadSprites, LoadPictures, InitVideoCache), release() drops the old one unfreed first: the leak is the original's.

// Clears the four colours, then the font colour, which overlaps them.
TVideoCacheItem::TVideoCacheItem()
{
	for (int i = 0; i < 4; i++)
		Colors[i] = TRGBColor(0, 0, 0);
	Tile.Color = TRGBColor(0, 0, 0);
}

// The line distance of a font. Numbers below 0 or above NumberOfFonts
// give font 3's; 0 is not caught and reads before the table (sic).
int patella::TGraphics::GetFontLineHeight(int FontNumber) const
{
	if (FontNumber < 0 || FontNumber > NumberOfFonts)
		FontNumber = FONT_SMALL;
	return Fonts[FontNumber - 1].LineHeight;
}

// Called by ExitControl.
void patella::TGraphics::Exit()
{
	VideoCache.reset();
	VideoCache = nullptr;
	MemoryCacheData.reset();
	MemoryCacheData = nullptr;
	MemoryCache.reset();
	MemoryCache = nullptr;
	Fonts.reset();
	Fonts = nullptr;
	for (int i = 0; i < NumberOfPictures; i++)
		delete[] Pictures[i].Offsets;
	Pictures.reset();
	Pictures = nullptr;
	Sprites.reset();
	Sprites = nullptr;
}

// --- Files ---------------------------------------------------------------------

// Tibia.spr: signature, number of sprites, one offset per sprite. A
// file error becomes PROGRAM_ERROR 2. The file is closed twice: by
// close() and by the destructor.
void patella::TGraphics::LoadSprites(const char *FileName)
{
	PATELLA_ASSERT(FileName!=nullptr);
	PATELLA_ASSERT(strlen(FileName)<GRAPHICS_PATH_MAX);
	SpriteFileName.Assign(FileName);
	try {
		TReadBinaryFile File;
		File.open(FileName);
		SpriteSignature = File.readQuad();
		NumberOfSprites = patella::HasFiles1098(ObjectTypes().LoadedVersion) ? static_cast<int>(File.readQuad()) : File.readWord(); // Patella-Plus: 10.98 has more than a word counts
		static_cast<void>(Sprites.release());                                                                                       // NOLINT(bugprone-unused-return-value): a table still held leaks, as in the original
		Sprites.reset(new TSprite[NumberOfSprites]);
		for (int i = 0; i < NumberOfSprites; i++)
			Sprites[i].Offset = File.readQuad();
		File.close();
	} catch (TMyException &) {
		throw TProgramError{PROGRAM_ERROR::SPRITES_FILE};
	}
}

// Decodes a sprite into 32*32 RGB triples: the colour key, then runs of transparent and coloured pixels. Opens
// Tibia.spr for every sprite. An empty sprite (offset 0) gets the colour key 0,0,0. A file error becomes PROGRAM_ERROR
// 4. A deliberate difference from the original: a run past the 1024th pixel is a data error too (each byte is read,
// then the pixel checked, then written, so every sprite the original decoded without writing past the buffer decodes as
// before); the original wrote past the buffer.
void patella::TGraphics::LoadSprite(int SpriteNumber, uint8 *Buffer)
{
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	PATELLA_ASSERT(Buffer!=nullptr);
	TSprite &Sprite = Sprites[SpriteNumber - 1];
	if (Sprite.Offset == 0) {
		Sprite.ColorKey.R = 0;
		Sprite.ColorKey.G = 0;
		Sprite.ColorKey.B = 0;
		for (int i = 0; i < 32 * 32; i++) {
			Buffer[i * 3] = 0;
			Buffer[i * 3 + 1] = 0;
			Buffer[i * 3 + 2] = 0;
		}
	} else {
		try {
			TReadBinaryFile File;
			File.open(SpriteFileName);
			File.seek(Sprite.Offset);
			Sprite.ColorKey.R = File.readByte();
			Sprite.ColorKey.G = File.readByte();
			Sprite.ColorKey.B = File.readByte();
			for (int i = 0; i < 32 * 32; i++) {
				Buffer[i * 3] = (uint8)Sprite.ColorKey.R;
				Buffer[i * 3 + 1] = (uint8)Sprite.ColorKey.G;
				Buffer[i * 3 + 2] = (uint8)Sprite.ColorKey.B;
			}
			const int Size = File.readWord();
			int Read = 0;
			int Pixel = 0;
			while (Read < Size) {
				Pixel += File.readWord();
				const int Count = File.readWord();
				Read += 4;
				for (int i = 0; i < Count; i++) {
					for (int c = 0; c < 3; c++) {
						const uint8 Value = File.readByte();
						PATELLA_ASSERT_VALUES(Pixel<32*32, Pixel);
						Buffer[Pixel * 3 + c] = Value;
					}
					Read += 3;
					Pixel++;
				}
			}
			File.close();
		} catch (TMyException &) {
			throw TProgramError{PROGRAM_ERROR::SPRITES_DATA};
		}
	}
}

// Tibia.pic: signature, number of pictures, then per picture its size in
// tiles, its colour key and the tile offsets. A file error becomes
// PROGRAM_ERROR 3.
void patella::TGraphics::LoadPictures(const char *FileName)
{
	PATELLA_ASSERT(FileName!=nullptr);
	PATELLA_ASSERT(strlen(FileName)<GRAPHICS_PATH_MAX);
	PictureFileName.Assign(FileName);
	try {
		TReadBinaryFile File;
		File.open(FileName);
		PictureSignature = File.readQuad();
		NumberOfPictures = File.readWord();
		static_cast<void>(Pictures.release()); // NOLINT(bugprone-unused-return-value): a table still held leaks, as in the original
		Pictures.reset(new TPicture[NumberOfPictures]);
		// A deliberate difference from the original: every picture's offsets start empty, so Exit, after a file
		// that ends before the last picture, deletes only the tables allocated here. The original left the later
		// pictures' Offsets indeterminate.
		for (int i = 0; i < NumberOfPictures; i++)
			Pictures[i].Offsets = nullptr;
		for (int i = 0; i < NumberOfPictures; i++) {
			Pictures[i].TilesX = File.readByte();
			Pictures[i].TilesY = File.readByte();
			Pictures[i].ColorKey.R = File.readByte();
			Pictures[i].ColorKey.G = File.readByte();
			Pictures[i].ColorKey.B = File.readByte();
			const int Tiles = Pictures[i].TilesY * Pictures[i].TilesX;
			Pictures[i].Offsets = new int[Tiles];
			for (int j = 0; j < Tiles; j++)
				Pictures[i].Offsets[j] = File.readQuad();
		}
		// Patella-Plus: 10.98's second picture is new, the game's name alone: put last, the others keep their numbers.
		if (patella::HasFiles1098(ObjectTypes().LoadedVersion) && NumberOfPictures > 2)
			std::rotate(&Pictures[1], &Pictures[2], &Pictures[0] + NumberOfPictures);
		File.close();
	} catch (TMyException &) {
		throw TProgramError{PROGRAM_ERROR::PICTURES_FILE};
	}
}

// Patella-Plus, not in the original: without files there are no sprites, and the pictures are of the sizes that the fonts
// (InitFonts) and the frames and buttons (Skins.cpp) need, with nothing on them. A skin has its own over them.
void patella::TGraphics::LoadFiles()
{
	IsNothing = !ObjectTypes().HasFiles();
	if (!IsNothing) {
		LoadSprites(patella::buildconfig::SpriteFileName);
		LoadPictures(patella::buildconfig::PictureFileName);
		return;
	}
	SpriteSignature = PictureSignature = 0;
	NumberOfSprites = 0;
	Sprites.reset();
	constexpr std::array<std::pair<uint8, uint8>, 8> Sizes{{{20, 15}, {1, 1}, {8, 4}, {11, 18}, {16, 4}, {8, 2}, {8, 1}, {8, 4}}};
	NumberOfPictures = static_cast<int>(Sizes.size());
	Pictures = std::make_unique<TPicture[]>(Sizes.size()); // NOLINT(modernize-avoid-c-arrays): the member's type
	for (std::size_t i = 0; i < Sizes.size(); i++) {
		Pictures[i].TilesX = Sizes.at(i).first;
		Pictures[i].TilesY = Sizes.at(i).second;
		Pictures[i].ColorKey = TRGBColor(0, 0, 255);
		Pictures[i].Offsets = nullptr;
	}
}

// Decodes one tile of a picture like a sprite. The tile assertions are inside the inner try block, so a bad tile also
// becomes PROGRAM_ERROR 5, like a file error; so does a run past the 1024th pixel (as in LoadSprite).
void patella::TGraphics::LoadPictureTile(int PictureNumber, int TileX, int TileY, uint8 *Buffer)
{
	PATELLA_ASSERT_VALUES(In(PictureNumber,1,NumberOfPictures), PictureNumber, NumberOfPictures);
	PATELLA_ASSERT(Buffer!=nullptr);
	const TPicture &Picture = Pictures[PictureNumber - 1];
	if (IsNothing) { // Patella-Plus
		for (std::size_t i = 0; i < std::size_t{32} * 32 * 3; i += 3) {
			Buffer[i] = static_cast<uint8>(Picture.ColorKey.R);
			Buffer[i + 1] = static_cast<uint8>(Picture.ColorKey.G);
			Buffer[i + 2] = static_cast<uint8>(Picture.ColorKey.B);
		}
	} else {
		try {
			TReadBinaryFile File;
			File.open(PictureFileName);
			PATELLA_ASSERT_VALUES(In(TileX,0,Picture.TilesX-1), TileX, Picture.TilesX-1);
			PATELLA_ASSERT_VALUES(In(TileY,0,Picture.TilesY-1), TileY, Picture.TilesY-1);
			File.seek(Picture.Offsets[Picture.TilesX * TileY + TileX]);
			for (int i = 0; i < 32 * 32; i++) {
				Buffer[i * 3] = (uint8)Picture.ColorKey.R;
				Buffer[i * 3 + 1] = (uint8)Picture.ColorKey.G;
				Buffer[i * 3 + 2] = (uint8)Picture.ColorKey.B;
			}
			const int Size = File.readWord();
			int Read = 0;
			int Pixel = 0;
			while (Read < Size) {
				Pixel += File.readWord();
				const int Count = File.readWord();
				Read += 4;
				for (int i = 0; i < Count; i++) {
					for (int c = 0; c < 3; c++) {
						const uint8 Value = File.readByte();
						PATELLA_ASSERT_VALUES(Pixel<32*32, Pixel);
						Buffer[Pixel * 3 + c] = Value;
					}
					Read += 3;
					Pixel++;
				}
			}
			File.close();
		} catch (TMyException &) {
			throw TProgramError{PROGRAM_ERROR::PICTURES_DATA};
		}
	}
	if (PictureNumber != SkinPictureNumber) return; // Patella-Plus
	const auto Width = static_cast<std::size_t>(Picture.TilesX) * 32;
	for (std::size_t y = 0; y < 32; ++y)
		for (std::size_t x = 0; x < 32; ++x) {
			const std::uint32_t Color = SkinPixels[(static_cast<std::size_t>(TileY) * 32 + y) * Width + static_cast<std::size_t>(TileX) * 32 + x];
			const std::array Key{Picture.ColorKey.R, Picture.ColorKey.G, Picture.ColorKey.B};
			if (Color >> 24 != 255 && Color != SkinHole) continue;
			for (std::size_t c = 0; c < 3; ++c) Buffer[(y * 32 + x) * 3 + c] = static_cast<uint8>(Color == SkinHole ? static_cast<std::uint32_t>(Key.at(c)) : Color >> (16 - 8 * c));
		}
}

// --- Fonts ---------------------------------------------------------------------

// The picture holds 224 characters, CharsPerLine per row. The visible width
// of a character is one more than its rightmost column with a pixel that is
// not the colour key, searched from column CharWidth-1 down to 1; without
// one it is CharWidth. The visible height likewise from the rows
// CharHeight-1 down to 1, else 1. Column 0 and row 0 are never looked at.
// Height becomes the highest row found (not the stored height: a blank
// character counts -1).
void patella::TGraphics::InitFont(int FontName, int PictureNumber, int CharsPerLine, int CharWidth, int CharHeight,
	int Spacing, int LineHeight)
{
	PATELLA_ASSERT_VALUES(CharsPerLine>0, CharsPerLine);
	PATELLA_ASSERT_VALUES(CharWidth>0, CharWidth);
	PATELLA_ASSERT_VALUES(CharHeight>0, CharHeight);
	TFontInfo &Font = Fonts[FontName - 1];
	Font.CharHeight = CharHeight;
	Font.Spacing = Spacing;
	Font.Height = 0;
	Font.PictureNumber = PictureNumber;
	Font.CharsPerLine = CharsPerLine;
	Font.CharWidth = CharWidth;
	Font.LineHeight = LineHeight;
	const TRGBColor &ColorKey = Pictures[PictureNumber - 1].ColorKey;
	for (int c = 0; c < 224; c++) {
		const int y = c / CharsPerLine * CharHeight;
		const int x = c % CharsPerLine * CharWidth;
		const TMemoryCacheItem *Item = GetMemoryPicture(PictureNumber, x / 32, y / 32);
		int Right = -1;
		for (int i = CharWidth - 1; i > 0 && Right == -1; i--) {
			for (int j = 0; j < CharHeight && Right == -1; j++) {
				const uint8 *Pixel = &Item->Data[((x % 32) + ((y % 32) + j) * 32 + i) * 3];
				if (Pixel[0] != ColorKey.R || Pixel[1] != ColorKey.G || Pixel[2] != ColorKey.B)
					Right = i + 1;
			}
		}
		int Bottom = -1;
		for (int j = CharHeight - 1; j > 0 && Bottom == -1; j--) {
			for (int i = 0; i < CharWidth && Bottom == -1; i++) {
				const uint8 *Pixel = &Item->Data[((x % 32) + ((y % 32) + j) * 32 + i) * 3];
				if (Pixel[0] != ColorKey.R || Pixel[1] != ColorKey.G || Pixel[2] != ColorKey.B)
					Bottom = j + 1;
			}
		}
		Font.Widths[c] = (Right != -1 ? Right : CharWidth);
		Font.Heights[c] = (Bottom != -1 ? Bottom : 1);
		if (Bottom < Font.Height)
			Bottom = Font.Height;
		Font.Height = Bottom;
	}
}

// The four fonts and their pictures.
void patella::TGraphics::InitFonts()
{
	NumberOfFonts = 4;
	static_cast<void>(Fonts.release()); // NOLINT(bugprone-unused-return-value): a table still held leaks, as in the original
	Fonts.reset(new TFontInfo[4]);
	InitFont(FONT_SHARP, 3, 32, 8, 16, 1, 12);
	InitFont(FONT_BORDERED, 5, 32, 16, 16, -1, 15);
	InitFont(FONT_SMALL, 6, 32, 8, 8, 0, 10);
	InitFont(FONT_SMOOTH, 8, 32, 8, 16, 1, 14);
}

// --- The memory cache ------------------------------------------------------------

// Items in one LRU list, item 0 the most recent.
void patella::TGraphics::InitMemoryCache(int MemoryCacheBytes)
{
	MemoryCacheSize = MemoryCacheBytes / (32 * 32 * 3);
	static_cast<void>(MemoryCacheData.release()); // NOLINT(bugprone-unused-return-value): a table still held leaks, as in the original
	MemoryCacheData.reset(new uint8[MemoryCacheSize * 32 * 32 * 3]);
	static_cast<void>(MemoryCache.release()); // NOLINT(bugprone-unused-return-value): a table still held leaks, as in the original
	MemoryCache.reset(new TMemoryCacheItem[MemoryCacheSize]);
	EmptyMemoryCache();
}

// Patella-Plus: InitMemoryCache's second half, also for SetSkinPicture.
void patella::TGraphics::EmptyMemoryCache()
{
	for (int i = 0; i < MemoryCacheSize; i++) {
		TMemoryCacheItem &Item = MemoryCache[i];
		Item.Data = &MemoryCacheData[i * 32 * 32 * 3];
		Item.Type = EMPTY_ITEM;
		Item.Next = i + 1;
		Item.Previous = i - 1;
		Item.HashNext = -1;
		Item.HashPrevious = -1;
		Item.HashValue = -1;
	}
	MemoryCache[0].Previous = -1;
	MemoryCache[MemoryCacheSize - 1].Next = -1;
	LeastRecentMemoryItem = MemoryCacheSize - 1;
	MostRecentMemoryItem = 0;
	for (int i = 0; i < HASH_TABLE_SIZE; i++)
		MemoryHashTable[i] = -1;
}

// Makes an item the most recent one.
void patella::TGraphics::TouchMemoryItem(int Position)
{
	PATELLA_ASSERT_VALUES(In(Position,0,MemoryCacheSize-1), Position);
	if (Position == MostRecentMemoryItem)
		return;
	TMemoryCacheItem &Item = MemoryCache[Position];
	if (Item.Next != -1)
		MemoryCache[Item.Next].Previous = Item.Previous;
	if (Item.Previous != -1)
		MemoryCache[Item.Previous].Next = Item.Next;
	if (Position == LeastRecentMemoryItem)
		LeastRecentMemoryItem = Item.Previous;
	Item.Previous = -1;
	Item.Next = MostRecentMemoryItem;
	MemoryCache[MostRecentMemoryItem].Previous = Position;
	MostRecentMemoryItem = Position;
}

int patella::TGraphics::FindMemorySprite(int SpriteNumber) const
{
	int Position = MemoryHashTable[SpriteNumber % HASH_TABLE_SIZE];
	while (Position != -1) {
		const TMemoryCacheItem &Item = MemoryCache[Position];
		if (Item.Type == SPRITE_ITEM && Item.Number == SpriteNumber)
			return Position;
		Position = Item.HashNext;
	}
	return -1;
}

int patella::TGraphics::FindMemoryPicture(int PictureNumber, int TileX, int TileY) const
{
	int Position = MemoryHashTable[(PictureNumber + TileX + TileY) % HASH_TABLE_SIZE];
	while (Position != -1) {
		const TMemoryCacheItem &Item = MemoryCache[Position];
		if (Item.Type == PICTURE_ITEM && Item.Number == PictureNumber && Item.TileX == TileX
			&& Item.TileY == TileY)
			return Position;
		Position = Item.HashNext;
	}
	return -1;
}

// Empties an item and takes it out of its hash chain.
void patella::TGraphics::RemoveMemoryItem(int Position)
{
	PATELLA_ASSERT_VALUES(In(Position,0,MemoryCacheSize-1), Position);
	TMemoryCacheItem &Item = MemoryCache[Position];
	if (Item.Type == EMPTY_ITEM)
		return;
	Item.Type = EMPTY_ITEM;
	if (Item.HashNext != -1)
		MemoryCache[Item.HashNext].HashPrevious = Item.HashPrevious;
	if (Item.HashPrevious != -1)
		MemoryCache[Item.HashPrevious].HashNext = Item.HashNext;
	if (Item.HashPrevious == -1)
		MemoryHashTable[Item.HashValue] = Item.HashNext;
}

// Puts a filled item at the head of a hash chain.
void patella::TGraphics::InsertMemoryItem(int Position, int HashValue)
{
	PATELLA_ASSERT_VALUES(In(Position,0,MemoryCacheSize-1), Position);
	PATELLA_ASSERT_VALUES(In(HashValue,0,HASH_TABLE_SIZE-1), HashValue, Position);
	TMemoryCacheItem &Item = MemoryCache[Position];
	PATELLA_ASSERT_VALUES(Item.Type!=EMPTY_ITEM, Position);
	Item.HashValue = HashValue;
	Item.HashPrevious = -1;
	Item.HashNext = MemoryHashTable[HashValue];
	if (MemoryHashTable[HashValue] != -1)
		MemoryCache[MemoryHashTable[HashValue]].HashPrevious = Position;
	MemoryHashTable[HashValue] = Position;
}

// A missing sprite replaces the least recent item.
TMemoryCacheItem *patella::TGraphics::GetMemorySprite(int SpriteNumber)
{
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	int Position = -1;
	Position = FindMemorySprite(SpriteNumber);
	if (Position == -1) {
		RemoveMemoryItem(LeastRecentMemoryItem);
		Position = LeastRecentMemoryItem;
		TMemoryCacheItem &Item = MemoryCache[LeastRecentMemoryItem];
		LoadSprite(SpriteNumber, Item.Data);
		Item.Type = SPRITE_ITEM;
		Item.Number = SpriteNumber;
		InsertMemoryItem(Position, SpriteNumber % HASH_TABLE_SIZE);
	}
	TouchMemoryItem(Position);
	return &MemoryCache[Position];
}

TMemoryCacheItem *patella::TGraphics::GetMemoryPicture(int PictureNumber, int TileX, int TileY)
{
	PATELLA_ASSERT_VALUES(In(PictureNumber,1,NumberOfPictures), PictureNumber, NumberOfPictures);
	int Position = FindMemoryPicture(PictureNumber, TileX, TileY);
	if (Position == -1) {
		RemoveMemoryItem(LeastRecentMemoryItem);
		Position = LeastRecentMemoryItem;
		TMemoryCacheItem &Item = MemoryCache[LeastRecentMemoryItem];
		LoadPictureTile(PictureNumber, TileX, TileY, Item.Data);
		Item.TileX = TileX;
		Item.Number = PictureNumber;
		Item.Type = PICTURE_ITEM;
		Item.TileY = TileY;
		InsertMemoryItem(Position, (TileX + PictureNumber + TileY) % HASH_TABLE_SIZE);
	}
	TouchMemoryItem(Position);
	return &MemoryCache[Position];
}

namespace {

// A decoded tile; Stride: pixels from one row of Out to the next.
void CopyTile(const TMemoryCacheItem &Tile, const TRGBColor &ColorKey, std::uint32_t *Out, int Stride)
{
	const uint8 *Pixel = Tile.Data;
	for (int y = 0; y < 32; ++y) {
		for (int x = 0; x < 32; ++x, Pixel += 3) {
			const bool IsNothing = Pixel[0] == ColorKey.R && Pixel[1] == ColorKey.G && Pixel[2] == ColorKey.B;
			Out[y * Stride + x] = IsNothing ? 0U : 0xFF000000U | static_cast<std::uint32_t>(Pixel[0]) << 16 | static_cast<std::uint32_t>(Pixel[1]) << 8 | Pixel[2];
		}
	}
}

} // namespace

bool patella::TGraphics::ReadSprite(int SpriteNumber, std::span<std::uint32_t, 1024> Pixels)
{
	if (!In(SpriteNumber, 1, NumberOfSprites)) return false;
	CopyTile(*GetMemorySprite(SpriteNumber), Sprites[SpriteNumber - 1].ColorKey, Pixels.data(), 32);
	return true;
}

bool patella::TGraphics::ReadPicture(int PictureNumber, std::vector<std::uint32_t> &Pixels, int &Width, int &Height)
{
	if (!In(PictureNumber, 1, NumberOfPictures)) return false;
	const TPicture &Picture = Pictures[PictureNumber - 1];
	Width = Picture.TilesX * 32;
	Height = Picture.TilesY * 32;
	Pixels.assign(static_cast<std::size_t>(Width) * static_cast<std::size_t>(Height), 0);
	for (int TileY = 0; TileY < Picture.TilesY; ++TileY)
		for (int TileX = 0; TileX < Picture.TilesX; ++TileX)
			CopyTile(*GetMemoryPicture(PictureNumber, TileX, TileY), Picture.ColorKey, &Pixels[static_cast<std::size_t>((TileY * Width + TileX) * 32)], Width);
	return true;
}

// --- The video cache -------------------------------------------------------------

// Called by Player.cpp once the surfaces exist and by ResetVideoCache.
// The slots fill the cache surfaces (all as large as surface 6) row by
// row. Without cache surfaces the cache is NULL and VideoCacheSize keeps
// its old value.
void patella::TGraphics::InitVideoCache()
{
	const int Surfaces = Engine.GetSurface()->GetCacheSurfaces();
	if (Surfaces == 0) {
		static_cast<void>(VideoCache.release()); // NOLINT(bugprone-unused-return-value): a table still held leaks, as in the original
		return;
	}
	TRect Rect = {0, 0, 0, 0};
	Engine.GetSurface()->GetSurfaceRect(6, &Rect);
	const int PerSurface = (Rect.height / 32) * (Rect.width / 32);
	VideoCacheSize = PerSurface * Surfaces;
	static_cast<void>(VideoCache.release()); // NOLINT(bugprone-unused-return-value): a table still held leaks, as in the original
	VideoCache.reset(new TVideoCacheItem[VideoCacheSize]);
	for (int i = 0; i < VideoCacheSize; i++) {
		TVideoCacheItem &Item = VideoCache[i];
		Item.Surface = i / PerSurface;
		Item.y = i % PerSurface / (Rect.width / 32) * 32;
		Item.x = i % PerSurface % (Rect.width / 32) * 32;
		Item.Type = EMPTY_ITEM;
		Item.Next = i + 1;
		Item.Previous = i - 1;
		Item.HashNext = -1;
		Item.HashPrevious = -1;
		Item.HashValue = -1;
	}
	VideoCache[0].Previous = -1;
	VideoCache[VideoCacheSize - 1].Next = -1;
	LeastRecentVideoItem = VideoCacheSize - 1;
	MostRecentVideoItem = 0;
	for (int i = 0; i < HASH_TABLE_SIZE; i++)
		VideoHashTable[i] = -1;
}

void patella::TGraphics::TouchVideoItem(int Position)
{
	PATELLA_ASSERT_VALUES(In(Position,0,VideoCacheSize-1), Position);
	if (Position == MostRecentVideoItem)
		return;
	TVideoCacheItem &Item = VideoCache[Position];
	if (Item.Next != -1)
		VideoCache[Item.Next].Previous = Item.Previous;
	if (Item.Previous != -1)
		VideoCache[Item.Previous].Next = Item.Next;
	if (Position == LeastRecentVideoItem)
		LeastRecentVideoItem = Item.Previous;
	Item.Previous = -1;
	Item.Next = MostRecentVideoItem;
	VideoCache[MostRecentVideoItem].Previous = Position;
	MostRecentVideoItem = Position;
}

// The video Find functions give up after VideoCacheSize+2 chain steps:
// the chains can be corrupt, see RemoveVideoItem.
int patella::TGraphics::FindVideoSprite(int SpriteNumber) const
{
	int Position = VideoHashTable[SpriteNumber % HASH_TABLE_SIZE];
	int Count = 0;
	while (Position != -1) {
		const TVideoCacheItem &Item = VideoCache[Position];
		if (Item.Type == SPRITE_ITEM && Item.Number == SpriteNumber && Item.MaskNumber == 0)
			return Position;
		Position = Item.HashNext;
		if (Count++ > VideoCacheSize)
			return -1;
	}
	return -1;
}

int patella::TGraphics::FindVideoMaskedSprite(int SpriteNumber, int MaskNumber, TRGBColor *Colors) const
{
	int Position = VideoHashTable[(MaskNumber + SpriteNumber) % HASH_TABLE_SIZE];
	int Count = 0;
	while (Position != -1) {
		const TVideoCacheItem &Item = VideoCache[Position];
		if (Item.Type == SPRITE_ITEM && Item.Number == SpriteNumber && Item.MaskNumber == MaskNumber
			&& Item.Colors[0] == Colors[0] && Item.Colors[1] == Colors[1]
			&& Item.Colors[2] == Colors[2] && Item.Colors[3] == Colors[3])
			return Position;
		Position = Item.HashNext;
		if (Count++ > VideoCacheSize)
			return -1;
	}
	return -1;
}

// Matches font characters of the picture too (sic).
int patella::TGraphics::FindVideoPicture(int PictureNumber, int TileX, int TileY) const
{
	int Position = VideoHashTable[(TileX + PictureNumber + TileY) % HASH_TABLE_SIZE];
	int Count = 0;
	while (Position != -1) {
		const TVideoCacheItem &Item = VideoCache[Position];
		if (Item.Type == PICTURE_ITEM && Item.Number == PictureNumber && Item.TileX == TileX
			&& Item.Tile.TileY == TileY)
			return Position;
		Position = Item.HashNext;
		if (Count++ > VideoCacheSize)
			return -1;
	}
	return -1;
}

// A plain picture tile matches colour 0,0,0 (sic).
int patella::TGraphics::FindVideoFontChar(int PictureNumber, int TileX, int TileY, TRGBColor Color) const
{
	int Position = VideoHashTable[(TileX + PictureNumber + TileY) % HASH_TABLE_SIZE];
	int Count = 0;
	while (Position != -1) {
		const TVideoCacheItem &Item = VideoCache[Position];
		if (Item.Type == PICTURE_ITEM && Item.Number == PictureNumber && Item.TileX == TileX
			&& Item.Tile.TileY == TileY && Item.Tile.Color == Color)
			return Position;
		Position = Item.HashNext;
		if (Count++ > VideoCacheSize)
			return -1;
	}
	return -1;
}

// Unlike RemoveMemoryItem this ignores position 0 (sic): when slot 0 is
// reused it stays in its old hash chain, and InsertVideoItem links it into a
// second one.
void patella::TGraphics::RemoveVideoItem(int Position)
{
	if (Position <= 0)
		return;
	PATELLA_ASSERT_VALUES(In(Position,0,VideoCacheSize-1), Position);
	TVideoCacheItem &Item = VideoCache[Position];
	if (Item.Type == EMPTY_ITEM)
		return;
	Item.Type = EMPTY_ITEM;
	if (Item.HashNext != -1)
		VideoCache[Item.HashNext].HashPrevious = Item.HashPrevious;
	if (Item.HashPrevious != -1)
		VideoCache[Item.HashPrevious].HashNext = Item.HashNext;
	if (Item.HashPrevious == -1)
		VideoHashTable[Item.HashValue] = Item.HashNext;
}

void patella::TGraphics::InsertVideoItem(int Position, int HashValue)
{
	PATELLA_ASSERT_VALUES(In(Position,0,VideoCacheSize-1), Position);
	PATELLA_ASSERT_VALUES(In(HashValue,0,HASH_TABLE_SIZE-1), HashValue, Position);
	TVideoCacheItem &Item = VideoCache[Position];
	PATELLA_ASSERT_VALUES(Item.Type!=EMPTY_ITEM, Position, HashValue);
	Item.HashValue = HashValue;
	Item.HashPrevious = -1;
	Item.HashNext = VideoHashTable[HashValue];
	if (VideoHashTable[HashValue] != -1)
		VideoCache[VideoHashTable[HashValue]].HashPrevious = Position;
	VideoHashTable[HashValue] = Position;
}

// The slot's surface gets the sprite's colour key first.
TVideoCacheItem *patella::TGraphics::GetVideoSprite(int SpriteNumber)
{
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	int Position = -1;
	Position = FindVideoSprite(SpriteNumber);
	if (Position == -1) {
		RemoveVideoItem(LeastRecentVideoItem);
		Position = LeastRecentVideoItem;
		TVideoCacheItem &Item = VideoCache[LeastRecentVideoItem];
		const TMemoryCacheItem *Tile = GetMemorySprite(SpriteNumber);
		Engine.GetSurface()->SetColorKey(Item.Surface + 6, Sprites[SpriteNumber - 1].ColorKey);
		Engine.GetSurface()->WriteImage(Item.Surface + 6, Item.x, Item.y, 32, 32, Tile->Data);
		Item.Type = SPRITE_ITEM;
		Item.Number = SpriteNumber;
		Item.MaskNumber = 0;
		InsertVideoItem(Position, SpriteNumber % HASH_TABLE_SIZE);
	}
	TouchVideoItem(Position);
	return &VideoCache[Position];
}

// A sprite coloured through a mask (outfits).
TVideoCacheItem *patella::TGraphics::GetVideoMaskedSprite(int SpriteNumber, int MaskNumber, TRGBColor *Colors)
{
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	PATELLA_ASSERT_VALUES(In(MaskNumber,1,NumberOfSprites), MaskNumber, NumberOfSprites);
	int Position = FindVideoMaskedSprite(SpriteNumber, MaskNumber, Colors);
	if (Position == -1) {
		RemoveVideoItem(LeastRecentVideoItem);
		Position = LeastRecentVideoItem;
		TVideoCacheItem &Item = VideoCache[LeastRecentVideoItem];
		const TMemoryCacheItem *Tile = GetMemorySprite(SpriteNumber);
		const TMemoryCacheItem *Mask = GetMemorySprite(MaskNumber);
		Engine.GetSurface()->SetColorKey(Item.Surface + 6, Sprites[SpriteNumber - 1].ColorKey);
		Engine.GetSurface()->WriteMaskedImage(Item.Surface + 6, Item.x, Item.y, 32, 32, Tile->Data, Mask->Data,
			Colors);
		Item.MaskNumber = MaskNumber;
		Item.Type = SPRITE_ITEM;
		Item.Number = SpriteNumber;
		for (int i = 0; i < 4; i++)
			Item.Colors[i] = Colors[i];
		InsertVideoItem(Position, (SpriteNumber + MaskNumber) % HASH_TABLE_SIZE);
	}
	TouchVideoItem(Position);
	return &VideoCache[Position];
}

// The colour key test reads the next picture's key (Pictures[PictureNumber], past the end for the last picture), and
// both of its branches set the same key (sic). Under AddressSanitizer that read is a heap overflow, in
// TRGBColor::operator== (graphics.h).
TVideoCacheItem *patella::TGraphics::GetVideoPicture(int PictureNumber, int TileX, int TileY)
{
	PATELLA_ASSERT_VALUES(In(PictureNumber,1,NumberOfPictures), PictureNumber, NumberOfPictures);
	int Position = -1;
	Position = FindVideoPicture(PictureNumber, TileX, TileY);
	if (Position == -1) {
		RemoveVideoItem(LeastRecentVideoItem);
		Position = LeastRecentVideoItem;
		TVideoCacheItem &Item = VideoCache[LeastRecentVideoItem];
		const TMemoryCacheItem *Tile = GetMemoryPicture(PictureNumber, TileX, TileY);
		// NOLINTNEXTLINE(bugprone-branch-clone): the original's two identical branches (both the previous picture's key)
		if (Pictures[PictureNumber].ColorKey != TRGBColor(1, 1, 1))
			Engine.GetSurface()->SetColorKey(Item.Surface + 6, Pictures[PictureNumber - 1].ColorKey);
		else
			Engine.GetSurface()->SetColorKey(Item.Surface + 6, Pictures[PictureNumber - 1].ColorKey);
		Engine.GetSurface()->WriteImage(Item.Surface + 6, Item.x, Item.y, 32, 32, Tile->Data);
		Item.Tile.TileY = TileY;
		Item.TileX = TileX;
		Item.Number = PictureNumber;
		Item.Type = PICTURE_ITEM;
		Item.Tile.Color = TRGBColor(0, 0, 0);
		InsertVideoItem(Position, (PictureNumber + TileX + TileY) % HASH_TABLE_SIZE);
	}
	TouchVideoItem(Position);
	return &VideoCache[Position];
}

// A tile of a font's picture in a text colour: the surface paints the
// pixels that are not the colour key in Color.
TVideoCacheItem *patella::TGraphics::GetVideoFontChar(int FontNumber, int TileX, int TileY, TRGBColor Color)
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	int Position = -1;
	const int PictureNumber = Fonts[FontNumber - 1].PictureNumber;
	Position = FindVideoFontChar(PictureNumber, TileX, TileY, Color);
	if (Position == -1) {
		RemoveVideoItem(LeastRecentVideoItem);
		Position = LeastRecentVideoItem;
		TVideoCacheItem &Item = VideoCache[LeastRecentVideoItem];
		const TMemoryCacheItem *Tile = GetMemoryPicture(PictureNumber, TileX, TileY);
		std::array<TRGBColor, 4> Colors = {Color, Pictures[PictureNumber - 1].ColorKey, TRGBColor(0, 0, 0),
			TRGBColor(0, 0, 0)};
		Engine.GetSurface()->SetColorKey(Item.Surface + 6, Pictures[PictureNumber - 1].ColorKey);
		Engine.GetSurface()->WriteMaskedImage(Item.Surface + 6, Item.x, Item.y, 32, 32, Tile->Data, nullptr,
			Colors.data());
		Item.TileX = TileX;
		Item.Tile.TileY = TileY;
		Item.Type = PICTURE_ITEM;
		Item.Number = PictureNumber;
		Item.Tile.Color = Color;
		InsertVideoItem(Position, (TileX + PictureNumber + TileY) % HASH_TABLE_SIZE);
	}
	TouchVideoItem(Position);
	return &VideoCache[Position];
}

// --- Sprites ---------------------------------------------------------------------

void patella::TGraphics::DrawSprite(int Surface, int x, int y, int SpriteNumber)
{
	if (SpriteNumber == 0)
		return;
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	const TVideoCacheItem *Item = GetVideoSprite(SpriteNumber);
	Engine.GetSurface()->Blit(Surface, x, y, Item->Surface + 6, TRect(Item->x, Item->y, 32, 32),
		Sprites[SpriteNumber - 1].ColorKey);
}

// Unlike DrawSprite this skips negative numbers too.
void patella::TGraphics::DrawSpriteClipped(int Surface, int x, int y, int SpriteNumber, TRect Clip)
{
	if (SpriteNumber <= 0)
		return;
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	const TVideoCacheItem *Item = GetVideoSprite(SpriteNumber);
	Engine.GetSurface()->BlitClipped(Surface, x, y, Item->Surface + 6, TRect(Item->x, Item->y, 32, 32),
		Sprites[SpriteNumber - 1].ColorKey, Clip);
}

void patella::TGraphics::DrawSpriteScaled(int Surface, int x, int y, int Width, int Height, int SpriteNumber,
	TRGBColor Highlight, TRect Clip)
{
	if (SpriteNumber == 0)
		return;
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	const TVideoCacheItem *Item = GetVideoSprite(SpriteNumber);
	Engine.GetSurface()->StretchBlit(Surface, TRect(x, y, Width, Height), Item->Surface + 6,
		TRect(Item->x, Item->y, 32, 32), Sprites[SpriteNumber - 1].ColorKey, Highlight, Clip);
}

void patella::TGraphics::DrawMaskedSprite(int Surface, int x, int y, int SpriteNumber, int MaskNumber, TRGBColor *Colors)
{
	if (MaskNumber == 0) {
		DrawSprite(Surface, x, y, SpriteNumber);
		return;
	}
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	PATELLA_ASSERT_VALUES(In(MaskNumber,1,NumberOfSprites), MaskNumber, NumberOfSprites);
	const TVideoCacheItem *Item = GetVideoMaskedSprite(SpriteNumber, MaskNumber, Colors);
	Engine.GetSurface()->Blit(Surface, x, y, Item->Surface + 6, TRect(Item->x, Item->y, 32, 32),
		Sprites[SpriteNumber - 1].ColorKey);
}

void patella::TGraphics::DrawMaskedSpriteScaled(int Surface, int x, int y, int Width, int Height, int SpriteNumber,
	int MaskNumber, TRGBColor *Colors, TRGBColor Highlight, TRect Clip)
{
	if (MaskNumber == 0) {
		DrawSpriteScaled(Surface, x, y, Width, Height, SpriteNumber, Highlight, Clip);
		return;
	}
	PATELLA_ASSERT_VALUES(In(SpriteNumber,1,NumberOfSprites), SpriteNumber, NumberOfSprites);
	PATELLA_ASSERT_VALUES(In(MaskNumber,1,NumberOfSprites), MaskNumber, NumberOfSprites);
	const TVideoCacheItem *Item = GetVideoMaskedSprite(SpriteNumber, MaskNumber, Colors);
	Engine.GetSurface()->StretchBlit(Surface, TRect(x, y, Width, Height), Item->Surface + 6,
		TRect(Item->x, Item->y, 32, 32), Sprites[SpriteNumber - 1].ColorKey, Highlight, Clip);
}

// An object in a Size x Size box whose bottom right corner is x+Size,
// y+Size, in the animation phase of the action counter; the count of a
// cumulative object above 1 (or any count with ShowCount) is written in its
// bottom right corner. Count holds three digits; more overflow it (sic). A
// phase count or exact size of 0 in Tibia.dat throws a TMyException
// (PATELLA_DIVISOR).
void patella::TGraphics::DrawObject(int Surface, int x, int y, int Size, TObject Obj, TRGBColor Highlight, TRect Clip,
	TFont Font, bool ShowCount)
{
	if (Obj.Type == 0)
		return;
	int PatternX = 1;
	int PatternY = 1;
	if (ObjectTypes().GetObjectFlag(Obj.Type, CUMULATIVE))
		ObjectTypes().GetCumulativePattern(Obj, &PatternX, &PatternY);
	if (ObjectTypes().GetObjectFlag(Obj.Type, LIQUIDPOOL) || ObjectTypes().GetObjectFlag(Obj.Type, LIQUIDCONTAINER))
		ObjectTypes().GetLiquidPattern(Obj, &PatternX, &PatternY);
	const int Phase = ObjectTypes().GetObjectPhase(Obj.Type);
	const int Scale = Size * 32 / PATELLA_DIVISOR(ObjectTypes().GetObjectExactSize(Obj.Type));
	for (int Layer = 1; Layer <= ObjectTypes().GetObjectLayers(Obj.Type); Layer++) {
		for (int px = 1; px <= ObjectTypes().GetObjectWidth(Obj.Type); px++) {
			for (int py = 1; py <= ObjectTypes().GetObjectHeight(Obj.Type); py++) {
				const int SpriteNumber = ObjectTypes().GetObjectSpriteNumber(Obj.Type, px, py, Layer, PatternX,
					PatternY, 1,
					Phase);
				DrawSpriteScaled(Surface, x - px * Scale + Size, y - py * Scale + Size, Scale, Scale,
					SpriteNumber, Highlight, Clip);
			}
		}
	}
	if (ObjectTypes().GetObjectFlag(Obj.Type, CUMULATIVE) && (Obj.Data > 1 || ShowCount)) {
		TFixedString<4> Count; // the count, a byte of the server (three digits)
		Count.Format("{}", Obj.Data);
		const int Height = GetTextHeight(Font.FontNumber, Count);
		PrintFormattedTextClipped(Surface, x - 1 + Size, y - Height - 1 + Size, Font, Count, Clip);
	}
	// Patella-Plus: 8.00's charges (a rune's), written in the top right corner (Tibia.exe 8.00 FUN_004a43c0); 8.60 has
	// none, its bit 31 is LOOKTHROUGH (Tibia.exe 8.60 FUN_004b5990 writes only the cumulative count).
	if (ObjectTypes().GetObjectCharges(Obj.Type) && (Obj.Data > 1 || ShowCount)) {
		TFixedString<4> Charges;
		Charges.Format("{}", Obj.Data);
		PrintFormattedTextClipped(Surface, x - 1 + Size, y + 1, Font, Charges, Clip);
	}
}

// A creature's outfit facing south (direction 2) in its four colours
// (indices of the outfit palette), with the colour mask on layer 2. Outfit 0
// shows the object Colors[0] instead (none if 0). An exact size of 0 in
// Tibia.dat throws a TMyException (PATELLA_DIVISOR).
void patella::TGraphics::DrawOutfit(int Surface, int x, int y, int Size, int OutfitNumber, patella::TSpan<const int, 4> Colors,
	TRGBColor Highlight, TRect Clip, TFont Font, int Addons, int Mount)
{
	if (OutfitNumber == 0) {
		if (Colors[0] != 0) {
			const TObject Obj = {Colors[0], 0, 0};
			DrawObject(Surface, x, y, Size, Obj, Highlight, Clip, Font, false);
		}
		return;
	}
	std::array<TRGBColor, 4> OutfitColors; // zeroed by the constructor
	int R, G, B;
	GetOutfitColor(Colors[0], &R, &G, &B);
	OutfitColors[0] = TRGBColor(R, G, B);
	GetOutfitColor(Colors[1], &R, &G, &B);
	OutfitColors[1] = TRGBColor(R, G, B);
	GetOutfitColor(Colors[2], &R, &G, &B);
	OutfitColors[2] = TRGBColor(R, G, B);
	GetOutfitColor(Colors[3], &R, &G, &B);
	OutfitColors[3] = TRGBColor(R, G, B);
	OutfitNumber = ObjectTypes().GetStandingOutfit(OutfitNumber); // Patella-Plus: 10.98's own pictures for it
	int ExactSize = ObjectTypes().GetOutfitExactSize(OutfitNumber);
	int PatternZ = 1;
	if (Mount != 0) {
		// Patella-Plus: 10.98's mount, below its rider, who has other pictures on it.
		Mount = ObjectTypes().GetStandingOutfit(Mount);
		ExactSize = (std::max)(ExactSize, ObjectTypes().GetOutfitExactSize(Mount));
		PatternZ = (std::min)(2, ObjectTypes().GetOutfitPatternDepth(OutfitNumber));
		const int MountScale = Size * 32 / PATELLA_DIVISOR(ExactSize);
		for (int px = 1; px <= ObjectTypes().GetOutfitWidth(Mount); px++)
			for (int py = 1; py <= ObjectTypes().GetOutfitHeight(Mount); py++)
				DrawSpriteScaled(Surface, x - px * MountScale + Size, y - py * MountScale + Size, MountScale, MountScale,
					ObjectTypes().GetOutfitSpriteNumber(Mount, px, py, 1, DIRECTION_SOUTH, 1), Highlight, Clip);
	}
	const int Scale = Size * 32 / PATELLA_DIVISOR(ExactSize);
	// Patella-Plus: the outfit's row 1, then the row of each addon it wears (row 2 addon 1, row 3 addon 2).
	for (int Row = 1; Row <= ObjectTypes().GetOutfitPatternHeight(OutfitNumber); Row++) {
		if (Row > 1 && (Addons & (1 << (Row - 2))) == 0)
			continue;
		for (int px = 1; px <= ObjectTypes().GetOutfitWidth(OutfitNumber); px++) {
			for (int py = 1; py <= ObjectTypes().GetOutfitHeight(OutfitNumber); py++) {
				const int SpriteNumber = ObjectTypes().GetOutfitSpriteNumber(OutfitNumber, px, py, 1, DIRECTION_SOUTH, 1, Row, PatternZ);
				int MaskNumber;
				if (ObjectTypes().GetOutfitLayers(OutfitNumber) == 2)
					MaskNumber = ObjectTypes().GetOutfitSpriteNumber(OutfitNumber, px, py, 2, DIRECTION_SOUTH, 1, Row, PatternZ);
				else
					MaskNumber = 0;
				DrawMaskedSpriteScaled(Surface, x - px * Scale + Size, y - py * Scale + Size, Scale, Scale,
					SpriteNumber, MaskNumber, OutfitColors.data(), Highlight, Clip);
			}
		}
	}
}

// --- Pictures --------------------------------------------------------------------

void patella::TGraphics::DrawPicture(int Surface, int x, int y, int PictureNumber)
{
	PATELLA_ASSERT_VALUES(In(PictureNumber,1,NumberOfPictures), PictureNumber, NumberOfPictures);
	const TPicture &Picture = Pictures[PictureNumber - 1];
	for (int TileY = 0; TileY < Picture.TilesY; TileY++) {
		for (int TileX = 0; TileX < Picture.TilesX; TileX++) {
			const TVideoCacheItem *Item = GetVideoPicture(PictureNumber, TileX, TileY);
			Engine.GetSurface()->Blit(Surface, TileX * 32 + x, TileY * 32 + y, Item->Surface + 6,
				TRect(Item->x, Item->y, 32, 32), Picture.ColorKey);
		}
	}
}

// The part SourceX, SourceY, Width, Height of a picture, tile by tile.
void patella::TGraphics::DrawPicturePart(int Surface, int x, int y, int PictureNumber, int SourceX, int SourceY,
	int Width, int Height)
{
	PATELLA_ASSERT_VALUES(In(PictureNumber,1,NumberOfPictures), PictureNumber, NumberOfPictures);
	if (Width <= 0 || Height <= 0)
		return;
	PATELLA_ASSERT_VALUES(Width>0, Width);
	PATELLA_ASSERT_VALUES(Height>0, Height);
	const TPicture &Picture = Pictures[PictureNumber - 1];
	for (int TileY = (SourceY / 32 < 0 ? 0 : SourceY / 32);
		TileY < ((SourceY + Height + 31) / 32 > Picture.TilesY ? Picture.TilesY : (SourceY + Height + 31) / 32);
		TileY++) {
		for (int TileX = (SourceX / 32 < 0 ? 0 : SourceX / 32);
			TileX < ((SourceX + Width + 31) / 32 > Picture.TilesX ? Picture.TilesX : (SourceX + Width + 31) / 32);
			TileX++) {
			const TVideoCacheItem *Item = GetVideoPicture(PictureNumber, TileX, TileY);
			const int OffsetY = SourceY - TileY * 32;
			const int PartHeight = (Height + OffsetY > 32 ? 32 : Height + OffsetY);
			const int OffsetX = SourceX - TileX * 32;
			const int PartWidth = (Width + OffsetX > 32 ? 32 : Width + OffsetX);
			const int LeftX = (OffsetX < 0 ? 0 : OffsetX);
			const int TopY = (OffsetY < 0 ? 0 : OffsetY);
			const int DestX = (TileX * 32 - SourceX < 0 ? 0 : TileX * 32 - SourceX);
			const int DestY = (TileY * 32 - SourceY < 0 ? 0 : TileY * 32 - SourceY);
			Engine.GetSurface()->Blit(Surface, DestX + x, DestY + y, Item->Surface + 6,
				TRect(Item->x + LeftX, Item->y + TopY, PartWidth - LeftX, PartHeight - TopY), Picture.ColorKey);
		}
	}
}

// As DrawPicturePart, with a clipping rectangle; an empty part fails the
// assertions.
void patella::TGraphics::DrawPicturePartClipped(int Surface, int x, int y, int PictureNumber, int SourceX, int SourceY,
	int Width, int Height, TRect Clip)
{
	PATELLA_ASSERT_VALUES(In(PictureNumber,1,NumberOfPictures), PictureNumber, NumberOfPictures);
	PATELLA_ASSERT_VALUES(Width>0, Width);
	PATELLA_ASSERT_VALUES(Height>0, Height);
	const TPicture &Picture = Pictures[PictureNumber - 1];
	for (int TileY = (SourceY / 32 < 0 ? 0 : SourceY / 32);
		TileY < ((SourceY + Height + 31) / 32 > Picture.TilesY ? Picture.TilesY : (SourceY + Height + 31) / 32);
		TileY++) {
		for (int TileX = (SourceX / 32 < 0 ? 0 : SourceX / 32);
			TileX < ((SourceX + Width + 31) / 32 > Picture.TilesX ? Picture.TilesX : (SourceX + Width + 31) / 32);
			TileX++) {
			const TVideoCacheItem *Item = GetVideoPicture(PictureNumber, TileX, TileY);
			const int OffsetY = SourceY - TileY * 32;
			const int PartHeight = (OffsetY + Height > 32 ? 32 : OffsetY + Height);
			const int OffsetX = SourceX - TileX * 32;
			const int PartWidth = (Width + OffsetX > 32 ? 32 : Width + OffsetX);
			const int LeftX = (OffsetX < 0 ? 0 : OffsetX);
			const int TopY = (OffsetY < 0 ? 0 : OffsetY);
			const int DestX = (TileX * 32 - SourceX < 0 ? 0 : TileX * 32 - SourceX);
			const int DestY = (TileY * 32 - SourceY < 0 ? 0 : TileY * 32 - SourceY);
			Engine.GetSurface()->BlitClipped(Surface, DestX + x, DestY + y, Item->Surface + 6,
				TRect(Item->x + LeftX, Item->y + TopY, PartWidth - LeftX, PartHeight - TopY), Picture.ColorKey,
				Clip);
		}
	}
}

// --- Text ------------------------------------------------------------------------

// The first Length characters of Text; x is the left end, the middle or the
// right end by Alignment. Each character is cut from its font picture's
// tile in Color. A blank advances by the width of character index 12 (',')
// (sic).
void patella::TGraphics::PrintTextPart(int Surface, int x, int y, int FontNumber, TRGBColor Color, const char *Text,
	int Length, int Alignment)
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	PATELLA_ASSERT(Text!=nullptr);
	PATELLA_ASSERT_VALUES(Length<=(int)strlen(Text), Length, strlen(Text));
	PATELLA_ASSERT_VALUES(Alignment==LEFT_ALIGN || Alignment==CENTER_ALIGN || Alignment==RIGHT_ALIGN, Alignment);
	const TFontInfo &Font = Fonts[FontNumber - 1];
	if (Alignment != LEFT_ALIGN) {
		const int Width = GetTextPartWidth(FontNumber, Text, Length);
		if (Alignment == CENTER_ALIGN)
			x -= Width / 2;
		else if (Alignment == RIGHT_ALIGN)
			x -= Width;
	}
	for (int i = 0; i < Length; i++) {
		const char c = Text[i];
		int Index;
		if (c > ' ')
			Index = c - 32;
		else if (c < 0)
			Index = c + 224;
		else if (c == '\n' || c == ' ')
			Index = -1;
		else
			Index = 95;
		if (Index == -1) {
			x += Font.Spacing + Font.Widths[12];
			continue;
		}
		const int SourceY = Font.CharHeight * (Index / Font.CharsPerLine);
		const int SourceX = Font.CharWidth * (Index % Font.CharsPerLine);
		const TVideoCacheItem *Item = GetVideoFontChar(FontNumber, SourceX / 32, SourceY / 32, Color);
		Engine.GetSurface()->Blit(Surface, x, y, Item->Surface + 6,
			TRect(Item->x + SourceX % 32, Item->y + SourceY % 32, Font.CharWidth, Font.CharHeight),
			Pictures[Font.PictureNumber - 1].ColorKey);
		x += Font.Widths[Index] + Font.Spacing;
	}
}

// The whole text, with a clipping rectangle.
void patella::TGraphics::PrintTextClipped(int Surface, int x, int y, int FontNumber, TRGBColor Color, const char *Text,
	int Alignment, TRect Clip)
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	PATELLA_ASSERT(Text!=nullptr);
	PATELLA_ASSERT_VALUES(Alignment==LEFT_ALIGN || Alignment==CENTER_ALIGN || Alignment==RIGHT_ALIGN, Alignment);
	const TFontInfo &Font = Fonts[FontNumber - 1];
	const int Length = (int)strlen(Text);
	if (Alignment != LEFT_ALIGN) {
		const int Width = GetTextPartWidth(FontNumber, Text, Length);
		if (Alignment == CENTER_ALIGN)
			x -= Width / 2;
		else if (Alignment == RIGHT_ALIGN)
			x -= Width;
	}
	for (int i = 0; i < Length; i++) {
		const char c = Text[i];
		int Index;
		if (c > ' ')
			Index = c - 32;
		else if (c < 0)
			Index = c + 224;
		else if (c == '\n' || c == ' ')
			Index = -1;
		else
			Index = 95;
		if (Index == -1) {
			x += Font.Spacing + Font.Widths[12];
			continue;
		}
		const int SourceY = Font.CharHeight * (Index / Font.CharsPerLine);
		const int SourceX = Font.CharWidth * (Index % Font.CharsPerLine);
		const TVideoCacheItem *Item = GetVideoFontChar(FontNumber, SourceX / 32, SourceY / 32, Color);
		Engine.GetSurface()->BlitClipped(Surface, x, y, Item->Surface + 6,
			TRect(Item->x + SourceX % 32, Item->y + SourceY % 32, Font.CharWidth, Font.CharHeight),
			Pictures[Font.PictureNumber - 1].ColorKey, Clip);
		x += Font.Widths[Index] + Font.Spacing;
	}
}

// The whole text.
void patella::TGraphics::PrintText(int Surface, int x, int y, int FontNumber, TRGBColor Color, const char *Text,
	int Alignment)
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	PATELLA_ASSERT(Text!=nullptr);
	PATELLA_ASSERT_VALUES(Alignment==LEFT_ALIGN || Alignment==CENTER_ALIGN || Alignment==RIGHT_ALIGN, Alignment);
	PrintTextPart(Surface, x, y, FontNumber, Color, Text, (int)strlen(Text), Alignment);
}

void patella::TGraphics::PrintFormattedText(int Surface, int x, int y, TFont Format, const char *Text)
{
	PATELLA_ASSERT_VALUES(Format.Alignment==LEFT_ALIGN || Format.Alignment==CENTER_ALIGN || Format.Alignment==RIGHT_ALIGN,
		Format.Alignment);
	PrintText(Surface, x, y, Format.FontNumber, Format.Color, Text, Format.Alignment);
}

void patella::TGraphics::PrintFormattedTextClipped(int Surface, int x, int y, TFont Format, const char *Text, TRect Clip)
{
	PrintTextClipped(Surface, x, y, Format.FontNumber, Format.Color, Text, Format.Alignment, Clip);
}

void patella::TGraphics::PrintFormattedTextPart(int Surface, int x, int y, TFont Format, const char *Text, int Length)
{
	PrintTextPart(Surface, x, y, Format.FontNumber, Format.Color, Text, Length, Format.Alignment);
}

int patella::TGraphics::GetFontHeight(int FontNumber) const
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	return Fonts[FontNumber - 1].Height;
}

// The highest visible character of the text.
int patella::TGraphics::GetTextHeight(int FontNumber, const char *Text) const
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	PATELLA_ASSERT(Text!=nullptr);
	const int Length = (int)strlen(Text);
	int Height = 0;
	for (int i = 0; i < Length; i++) {
		const char c = Text[i];
		int Index;
		if (c > ' ')
			Index = c - 32;
		else if (c < 0)
			Index = c + 224;
		else if (c == '\n' || c == ' ')
			Index = -1;
		else
			Index = 95;
		if (Index != -1 && Fonts[FontNumber - 1].Heights[Index] >= Height)
			Height = Fonts[FontNumber - 1].Heights[Index];
	}
	return Height;
}

int patella::TGraphics::GetTextWidth(int FontNumber, const char *Text) const
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	PATELLA_ASSERT(Text!=nullptr);
	return GetTextPartWidth(FontNumber, Text, (int)strlen(Text));
}

// The width of the first Length characters, without the spacing after
// the last.
int patella::TGraphics::GetTextPartWidth(int FontNumber, const char *Text, int Length) const
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	PATELLA_ASSERT(Text!=nullptr);
	PATELLA_ASSERT_VALUES(Length<=(int)strlen(Text), Length);
	const TFontInfo &Font = Fonts[FontNumber - 1];
	int Width = 0;
	for (int i = 0; i < Length; i++) {
		const char c = Text[i];
		int Index;
		if (c > ' ')
			Index = c - 32;
		else if (c < 0)
			Index = c + 224;
		else if (c == '\n' || c == ' ')
			Index = -1;
		else
			Index = 95;
		if (Index == -1)
			Width += Font.Widths[12] + Font.Spacing;
		else
			Width += Font.Widths[Index] + Font.Spacing;
	}
	if (Length > 0)
		Width -= Font.Spacing;
	return Width;
}

// The number of characters that fit into Width: the index of the first
// character whose right end (with its spacing) lies beyond Width, else the
// length.
int patella::TGraphics::GetFittingTextLength(int FontNumber, const char *Text, int Width) const
{
	PATELLA_ASSERT_VALUES(In(FontNumber,1,NumberOfFonts), FontNumber, NumberOfFonts);
	PATELLA_ASSERT(Text!=nullptr);
	const TFontInfo &Font = Fonts[FontNumber - 1];
	int Position = -Font.Spacing;
	const int Length = (int)strlen(Text);
	for (int i = 0; i < Length; i++) {
		const char c = Text[i];
		int Index;
		if (c > ' ')
			Index = c - 32;
		else if (c < 0)
			Index = c + 224;
		else if (c == '\n' || c == ' ')
			Index = -1;
		else
			Index = 95;
		if (Index == -1)
			Position += Font.Widths[12] + Font.Spacing;
		else
			Position += Font.Widths[Index] + Font.Spacing;
		if (Position > Width)
			return i;
	}
	return Length;
}

// Where a text with Format goes in the box x, y, Width, Height:
// horizontally by its alignment, vertically centred.
void patella::TGraphics::GetTextPosition(int *TextX, int *TextY, int x, int y, int Width, int Height, TFont *Format) const
{
	int Offset = 0;
	if (Format->Alignment == LEFT_ALIGN)
		Offset = 0;
	else if (Format->Alignment == CENTER_ALIGN)
		Offset = Width / 2;
	else if (Format->Alignment == RIGHT_ALIGN)
		Offset = Width;
	*TextX = Offset + x;
	*TextY = (Height - GetFontHeight(Format->FontNumber)) / 2 + y;
}

// --- Start-up and shut-down ----------------------------------------------------

// Empties the video cache and builds it again for the current surface
// (ChangeDevice calls it after a new surface is set up).
void patella::TGraphics::ResetVideoCache()
{
	if (VideoCache != nullptr) {
		for (int i = 0; i < VideoCacheSize; i++)
			VideoCache[i].Type = EMPTY_ITEM;
		for (int i = 0; i < HASH_TABLE_SIZE; i++)
			VideoHashTable[i] = -1;
		if (VideoCache != nullptr)
			VideoCache.reset();
		VideoCache = nullptr;
	}
	InitVideoCache();
}

// Patella-Plus, not in the original: Tibia.spr and Tibia.pic read again (another client version's, which the login
// dialog chose): both caches emptied, the fonts made again from the new pictures. Errors as LoadSprites' and
// LoadPictures'.
void patella::TGraphics::ReloadFiles()
{
	FileGeneration++;
	SkinPixels.clear(); // of the other version
	SkinPictureNumber = 0;
	const int MemoryCacheBytes = MemoryCacheSize * 32 * 32 * 3;
	for (int i = 0; i < NumberOfPictures; i++)
		delete[] Pictures[i].Offsets;
	Pictures.reset();
	NumberOfPictures = 0;
	Sprites.reset();
	NumberOfSprites = 0;
	MemoryCacheData.reset();
	MemoryCache.reset();
	Fonts.reset();
	LoadFiles();
	InitMemoryCache(MemoryCacheBytes);
	InitFonts();
	ResetVideoCache();
}

bool patella::TGraphics::SetSkinPicture(int PictureNumber, std::vector<std::uint32_t> Pixels, int Width, int Height)
{
	if (Pixels.empty() && SkinPixels.empty()) return true;
	if (!Pixels.empty()) {
		if (!In(PictureNumber, 1, NumberOfPictures)) return false;
		const TPicture &Its = Pictures[PictureNumber - 1];
		if (Width != Its.TilesX * 32 || Height != Its.TilesY * 32 || Pixels.size() != static_cast<std::size_t>(Width) * static_cast<std::size_t>(Height)) return false;
	}
	SkinPictureNumber = Pixels.empty() ? 0 : PictureNumber;
	SkinPixels = std::move(Pixels);
	FileGeneration++;
	EmptyMemoryCache();
	ResetVideoCache();
	return true;
}

bool patella::TGraphics::ReadOwnPicture(int PictureNumber, std::vector<std::uint32_t> &Pixels, int &Width, int &Height)
{
	const int Skinned = std::exchange(SkinPictureNumber, 0);
	if (Skinned != 0) EmptyMemoryCache();
	const bool Result = ReadPicture(PictureNumber, Pixels, Width, Height);
	SkinPictureNumber = Skinned;
	if (Skinned != 0) EmptyMemoryCache();
	return Result;
}

// Called by InitControl with 10 MB. The video cache comes later
// (InitVideoCache), when the surfaces exist.
void patella::TGraphics::Init(int MemoryCacheBytes)
{
	LoadFiles();
	InitMemoryCache(MemoryCacheBytes);
	InitFonts();
}

// NOLINTEND(cppcoreguidelines-owning-memory)
