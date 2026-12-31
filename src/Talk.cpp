// Talk.cpp: the talk boxes over the map, the status message, the talk filters and ignore lists, and the console's text
// buffers.
#include "Talk.h"
#include "Utils.h"
#include "graphics.h"
#include "sysinc.h"
#include "types/IndexedVector.h"
#include "Preferences.h"
#include "ClientVersion.h"
#include "Creatures.h"
#include "common.h"
#include "platform/Platform.h"
#include "types/File.h"
#include "types/FixedString.h"
#include "compat/crt71.h"
#include <ctime>
#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

// The texts of the user interface that this file shows. The numbers are their places in the original's table of
// texts, a header every file included.
const char *TextPermanentlyIgnoring = "You are permanently ignoring players."; // 134

} // namespace

// cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory off for the file: the original's malloc'd entries and
// texts, freed by their lists; the original's raw owners: the window tree owns its children, the message queue its
// blocks, the lists their entries
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

// The data is TTalk's (Talk.h).

bool patella::TTalk::TakeTalkChanged()
{
	const bool Result = TalkChanged;
	TalkChanged = false;
	return Result;
}
int patella::TTalk::GetNumberOfTalkboxes() const
{
	int Count = 0;
	for (int Position = 0; Position < TALKBOXES; Position++)
		if (Talkboxes[Position].State == 1)
			Count++;
	return Count;
}
void patella::TTalk::SetTalkChanged() { TalkChanged = true; }
const char *patella::TTalk::GetStatusMessage() const { return StatusMessageTime != 0 ? StatusMessage.Chars : nullptr; }
void patella::TTalk::SetIgnoreEnabled(bool Value) { IgnoreEnabled = Value; }
bool patella::TTalk::GetIgnoreEnabled() const { return IgnoreEnabled; }
void patella::TTalk::SetBuddyIgnore(bool Value) { BuddyIgnore = Value; }
bool patella::TTalk::GetBuddyIgnore() const { return BuddyIgnore; }
void patella::TTalk::SetIgnoreListEnabled(bool Value) { IgnoreListEnabled = Value; }
bool patella::TTalk::GetIgnoreListEnabled() const { return IgnoreListEnabled; }
void patella::TTalk::StartThrottle() { TalkThrottle = GetMilliseconds() + 1000; }
bool patella::TTalk::IsThrottled()
{
	if (TalkThrottle != 0) {
		if (GetMilliseconds() < TalkThrottle)
			return true;
		TalkThrottle = 0;
	}
	return false;
}
bool patella::TTalk::TakeConsoleChanged()
{
	const bool Result = ConsoleChanged;
	ConsoleChanged = false;
	return Result;
}
void patella::TTalk::SetConsoleChanged() { ConsoleChanged = true; }

TRGBColor *patella::TTalk::GetColor(TRGBColor *Color, int TalkMode)
{
	switch (TalkMode) {
		// clang-format off
	case TALK_NONE: TERROR("none is talking");
	case TALK_SAY: case TALK_WHISPER: case TALK_YELL: case TALK_CHANNEL_CALL: case TALK_GAMEMASTER_ANSWER: case TALK_PLAYER_ANSWER:
		Color->R = 240; Color->G = 240; Color->B = 0; break;
	case TALK_PRIVATE_MESSAGE:
		Color->R = 96; Color->G = 248; Color->B = 248; break;
	case TALK_GAMEMASTER_REQUEST: case TALK_EVENT_MESSAGE: case TALK_EVENT_STATUS_MESSAGE: case TALK_STATUS_MESSAGE: case TALK_STATUS_ONLY_MESSAGE:
		Color->R = 240; Color->G = 240; Color->B = 240; break;
	case TALK_GAMEMASTER_BROADCAST: case TALK_GAMEMASTER_CHANNELCALL: case TALK_GAMEMASTER_MESSAGE: case TALK_ANONYMOUS_BROADCAST: case TALK_ANONYMOUS_CHANNELCALL: case TALK_ANONYMOUS_MESSAGE: case TALK_ADMIN_MESSAGE: case TALK_RED_CONSOLE_MESSAGE:
		Color->R = 248; Color->G = 96; Color->B = 96; break;
	case TALK_ORANGE_CHANNELCALL:
		Color->R = 240; Color->G = 180; Color->B = 0; break;
	case TALK_ANIMAL_LOW: case TALK_ANIMAL_LOUD:
		Color->R = 255; Color->G = 102; Color->B = 0; break;
	case TALK_INFO_MESSAGE:
		Color->R = 0; Color->G = 240; Color->B = 0; break;
	case TALK_BLUE_CONSOLE_MESSAGE:
		Color->R = 160; Color->G = 160; Color->B = 255; break;
	// Patella-Plus: 8.60's new modes, coloured as Tibia.exe 8.60's table (0x542d10) colours them: an NPC as a private
	// message, the player to the NPCs as the own notices, a channel line without a name white.
	case TALK_NPC_FROM:
		Color->R = 96; Color->G = 248; Color->B = 248; break;
	case TALK_NPC_TO:
		Color->R = 160; Color->G = 160; Color->B = 255; break;
	case TALK_CHANNEL_MESSAGE:
		Color->R = 240; Color->G = 240; Color->B = 240; break;
	case 26: // Patella-Plus: 8.60's text message class 29 (7.72 and 8.00 do not know it), red
		if (!patella::UsesTalkModes860(Preferences().GetClientVersion()))
			TERROR1("something unknown is talking", TalkMode);
		Color->R = 248; Color->G = 96; Color->B = 96; break;
	default: TERROR1("something unknown is talking", TalkMode);
		// clang-format on
	}
	return Color;
}
TTalkbox *patella::TTalk::GetTalkbox(int Number)
{
	PATELLA_ASSERT_VALUES(In(Number,1,GetNumberOfTalkboxes()), Number, GetNumberOfTalkboxes());
	int Position = 0;
	while (Talkboxes[Position].State != 1 || --Number != 0)
		Position++;
	// MSVC's analysis (C28020) takes Position as any int: the assertion keeps Number within the open talkboxes, so the
	// loop stops at one of them.
	PATELLA_MSVC_WARNING(suppress : 28020)
	return &Talkboxes[Position];
}
int patella::TTalk::GetTalkboxMode(int Number)
{
	return GetTalkbox(Number)->Mode;
}
void patella::TTalk::GetTalkboxPosition(int Number, int *x, int *y, int *z)
{
	const TTalkbox *Box = GetTalkbox(Number);
	const int Mode = Box->Mode;
	if (Mode == TALK_INFO_MESSAGE || Mode == TALK_EVENT_MESSAGE || Mode == TALK_ADMIN_MESSAGE || Mode == TALK_PRIVATE_MESSAGE || Mode == TALK_GAMEMASTER_BROADCAST || Mode == TALK_GAMEMASTER_MESSAGE)
		*x = *y = *z = 0;
	else {
		*x = Box->x;
		*y = Box->y;
		*z = Box->z;
	}
}
void patella::TTalk::GetTalkboxRectangle(int Number, int *x, int *y, int *Width, int *Height)
{
	const TTalkbox *Box = GetTalkbox(Number);
	*x = Box->Left;
	*y = Box->Top;
	*Width = Box->Width;
	*Height = Box->Height;
}
TRGBColor *patella::TTalk::GetTalkboxColor(TRGBColor *Color, int Number)
{
	GetColor(Color, GetTalkbox(Number)->Mode);
	return Color;
}
int patella::TTalk::GetTalkboxLines(int Number)
{
	return GetTalkbox(Number)->Lines;
}
const char *patella::TTalk::GetTalkboxLine(int Number, int Line)
{
	return GetTalkbox(Number)->Text[Line];
}
void patella::TTalk::RemoveTalkbox(int Position)
{
	PATELLA_ASSERT_VALUES(In(Position,0,TALKBOXES-1), Position);
	TTalkbox &Box = Talkboxes[Position];
	int Oldest = TalkOrder;
	int Replacement = -1;
	for (int Search = 0; Search < TALKBOXES; Search++) {
		TTalkbox &Other = Talkboxes[Search];
		if (Search == Position || Other.State != 2)
			continue;
		bool Match = false;
		// Patella-Plus: 8.60's NPC talk box as a said one (Tibia.exe 8.60 FUN_00543eb0).
		if (Box.Mode == TALK_SAY || Box.Mode == TALK_WHISPER || Box.Mode == TALK_YELL || Box.Mode == TALK_NPC_FROM)
			Match = Other.Mode == Box.Mode && strcmp(Other.Text[0], Box.Text[0]) == 0
				&& Other.x == Box.x && Other.y == Box.y && Other.z == Box.z;
		if (Box.Mode == TALK_ANIMAL_LOW || Box.Mode == TALK_ANIMAL_LOUD)
			Match = (Other.Mode == TALK_ANIMAL_LOW || Other.Mode == TALK_ANIMAL_LOUD)
				&& Other.x == Box.x && Other.y == Box.y && Other.z == Box.z;
		if (Box.Mode == TALK_EVENT_MESSAGE || Box.Mode == TALK_ADMIN_MESSAGE || Box.Mode == TALK_GAMEMASTER_BROADCAST || Box.Mode == TALK_GAMEMASTER_MESSAGE)
			Match = Other.Mode == TALK_EVENT_MESSAGE || Other.Mode == TALK_ADMIN_MESSAGE || Other.Mode == TALK_GAMEMASTER_BROADCAST || Other.Mode == TALK_GAMEMASTER_MESSAGE;
		if (Box.Mode == TALK_PRIVATE_MESSAGE)
			Match = Other.Mode == TALK_PRIVATE_MESSAGE;
		if (Match && Other.Order < Oldest) {
			Oldest = Other.Order;
			Replacement = Search;
		}
	}
	if (Replacement != -1)
		Talkboxes[Replacement].State = 1;
	Box.State = 0;
	TalkChanged = true;
}
int patella::TTalk::FindFreeTalkbox()
{
	int i;
	for (;;) {
		for (i = 0; i < TALKBOXES; i++)
			if (Talkboxes[i].State == 0)
				return i;
		RemoveOldestTalkbox();
	}
}
void patella::TTalk::WrapTalkbox(TTalkbox *Talkbox, const char *Text)
{
	while (Talkbox->Lines < 10 && *Text != 0) {
		int Count = 0, Space = -1;
		while (Count < 40 && Text[Count] != 0 && Text[Count] != '\n') {
			if (IsSpace(Text[Count]))
				Space = Count;
			Count++;
		}
		char *Line = Talkbox->Text[Talkbox->Lines++];
		if (Count < 40) {
			memcpy(Line, Text, Count);
			Line[Count] = 0;
			Text += Count + (Text[Count] == '\n' ? 1 : 0);
		} else if (Space == -1) {
			strncpy(Line, Text, 38);
			Line[38] = '-';
			Line[39] = 0;
			Text += 38;
		} else {
			strncpy(Line, Text, Space);
			Line[Space] = 0;
			Text += Space + 1;
		}
	}
}
void patella::TTalk::AddTalkbox(int Mode, const char *Speaker, int x, int y, int z, const char *Text)
{
	PATELLA_ASSERT_VALUES(Mode==TALK_SAY || Mode==TALK_WHISPER || Mode==TALK_YELL || Mode==TALK_PRIVATE_MESSAGE || Mode==TALK_GAMEMASTER_BROADCAST || Mode==TALK_GAMEMASTER_MESSAGE || Mode==TALK_ANIMAL_LOW || Mode==TALK_ANIMAL_LOUD || Mode==TALK_NPC_FROM, Mode);
	PATELLA_ASSERT(Speaker!=nullptr);
	PATELLA_ASSERT(Text!=nullptr);
	// Patella-Plus: 8.60's NPC talk box goes with the private ones (Tibia.exe 8.60 FUN_0054a6a0).
	if ((Mode == TALK_PRIVATE_MESSAGE || Mode == TALK_NPC_FROM) && !Preferences().GetPrivateMessages())
		return;
	const int Position = FindFreeTalkbox();
	TTalkbox &Box = Talkboxes[Position];
	Box.Order = TalkOrder++;
	Box.Mode = Mode;
	Box.x = x;
	Box.y = y;
	Box.z = z;
	Box.Lines = 0;
	Box.RemainingTime = ((int)(strlen(Text) >> 1) + 30) * 100;
	// The first line names the speaker: sprintf with "%s says:", "%s whispers:", "%s yells:" or "%s:".
	const char *Verb = nullptr;
	switch (Mode) {
	case TALK_SAY: Verb = " says:"; break;
	case TALK_WHISPER: Verb = " whispers:"; break;
	case TALK_YELL: Verb = " yells:"; break;
	case TALK_PRIVATE_MESSAGE:
	case TALK_GAMEMASTER_BROADCAST:
	case TALK_GAMEMASTER_MESSAGE:
	case TALK_NPC_FROM: Verb = ":"; break; // Patella-Plus: 8.60's NPC
	default:
		break;
	}
	if (Verb != nullptr) {
		Box.Lines = 1;
		Box.Text[0].Format("{}{}", Speaker, Verb);
	}
	WrapTalkbox(&Box, Text);
	Box.State = 1;
	int Delay = 0;
	for (int Search = 0; Search < TALKBOXES; Search++) {
		TTalkbox &Other = Talkboxes[Search];
		if (Search == Position || Other.State == 0)
			continue;
		if ((Mode == TALK_SAY || Mode == TALK_WHISPER || Mode == TALK_YELL || Mode == TALK_NPC_FROM) && Other.Mode == Mode
			&& strcmp(Other.Text[0], Box.Text[0]) == 0 && Other.x == x && Other.y == y && Other.z == z) {
			for (int Line = 1; Line < Box.Lines; Line++)
				if (Other.Lines < 10)
					Other.Text[Other.Lines++].Assign(Box.Text[Line]);
			Box.State = 2;
		}
		if ((Mode == TALK_ANIMAL_LOW || Mode == TALK_ANIMAL_LOUD) && (Other.Mode == TALK_ANIMAL_LOW || Other.Mode == TALK_ANIMAL_LOUD)
			&& Other.x == x && Other.y == y && Other.z == z) {
			for (int Line = 0; Line < Box.Lines; Line++)
				if (Other.Lines < 10)
					Other.Text[Other.Lines++].Assign(Box.Text[Line]);
			Box.State = 2;
		}
		bool Match = (Mode == TALK_GAMEMASTER_BROADCAST || Mode == TALK_GAMEMASTER_MESSAGE)
			&& (Other.Mode == TALK_EVENT_MESSAGE || Other.Mode == TALK_ADMIN_MESSAGE || Other.Mode == TALK_GAMEMASTER_BROADCAST || Other.Mode == TALK_GAMEMASTER_MESSAGE);
		if (Mode == TALK_PRIVATE_MESSAGE && Other.Mode == TALK_PRIVATE_MESSAGE)
			Match = true;
		if (Match) {
			if (Box.State == 1)
				Box.RemainingTime /= 2;
			Box.State = 2;
			if (Delay <= Other.RemainingTime)
				Delay = Other.RemainingTime;
		}
	}
	Box.RemainingTime += Delay;
	TalkChanged = true;
}
void patella::TTalk::AddMessageTalkbox(int Mode, const char *Text)
{
	PATELLA_ASSERT_VALUES(Mode==TALK_INFO_MESSAGE || Mode==TALK_EVENT_MESSAGE || Mode==TALK_ADMIN_MESSAGE, Mode);
	PATELLA_ASSERT(Text!=nullptr);
	if (Mode == TALK_INFO_MESSAGE)
		for (int Position = 0; Position < TALKBOXES; Position++)
			if (Talkboxes[Position].State != 0 && Talkboxes[Position].Mode == TALK_INFO_MESSAGE)
				RemoveTalkbox(Position);
	const int Position = FindFreeTalkbox();
	TTalkbox &Box = Talkboxes[Position];
	Box.Order = TalkOrder++;
	Box.Mode = Mode;
	Box.Lines = 0;
	Box.RemainingTime = ((int)(strlen(Text) >> 1) + 30) * (Mode == TALK_EVENT_MESSAGE || Mode == TALK_ADMIN_MESSAGE ? 200 : 100);
	WrapTalkbox(&Box, Text);
	Box.State = 1;
	int Delay = 0;
	if (Mode != TALK_INFO_MESSAGE) {
		for (int Search = 0; Search < TALKBOXES; Search++) {
			const TTalkbox &Other = Talkboxes[Search];
			if (Search != Position && Other.State != 0
				&& (Other.Mode == TALK_EVENT_MESSAGE || Other.Mode == TALK_ADMIN_MESSAGE || Other.Mode == TALK_GAMEMASTER_BROADCAST || Other.Mode == TALK_GAMEMASTER_MESSAGE)) {
				if (Box.State == 1)
					Box.RemainingTime /= 2;
				Box.State = 2;
				if (Delay <= Other.RemainingTime)
					Delay = Other.RemainingTime;
			}
		}
	}
	Box.RemainingTime += Delay;
	TalkChanged = true;
}
void patella::TTalk::SetTalkboxRectangle(int Number, int x, int y, int Width, int Height)
{
	TTalkbox *Box = GetTalkbox(Number);
	Box->Left = x;
	Box->Top = y;
	Box->Width = Width;
	Box->Height = Height;
}
// i is declared without a value, as in the original: MSVC's unoptimised build warns (C4701, a code generation warning,
// which a pragma turns off only outside the function).
PATELLA_MSVC_WARNING(push)
PATELLA_MSVC_WARNING(disable : 4701)
void patella::TTalk::UpdateTalkboxes()
{
	int i;
	if (!LastTimeSet) { // the original's function-local static, initialised on the first call
		LastTime = GetMilliseconds();
		LastTimeSet = true;
	}
	const int DiffTime = GetMilliseconds() - LastTime;
	for (i = 0; i < TALKBOXES; i++)
		// NOLINTNEXTLINE(bugprone-assignment-in-if-condition): the original's countdown in the condition
		if (Talkboxes[i].State != 0 && (Talkboxes[i].RemainingTime -= DiffTime) < 1)
			RemoveTalkbox(i);
	LastTime = GetMilliseconds();
}
PATELLA_MSVC_WARNING(pop)
void patella::TTalk::RemoveOldestTalkbox()
{
	int Oldest = TalkOrder, Position = -1;
	for (int Search = 0; Search < TALKBOXES; Search++)
		if (Talkboxes[Search].State != 0 && Talkboxes[Search].Order < Oldest) {
			Oldest = Talkboxes[Search].Order;
			Position = Search;
		}
	if (Position != -1)
		RemoveTalkbox(Position);
}
void patella::TTalk::SetStatusMessage(const char *Message, bool Permanent)
{
	TalkChanged = true;
	if (Message == nullptr) {
		StatusMessageTime = 0;
		return;
	}
	PATELLA_ASSERT_VALUES(strlen(Message)<STATUSMESSAGE_LENGTH, strlen(Message));
	StatusMessage.Assign(Message);
	StatusMessageTime = Permanent ? -1 : 50;
}
void patella::TTalk::UpdateStatusMessage()
{
	if (StatusMessageTime > 0 && --StatusMessageTime == 0) // NOLINT(bugprone-inc-dec-in-conditions): the original's countdown
		TalkChanged = true;
}
bool TTalkFilter::Matches(int _Mode, const char *_Addressee, int _Channel)
{
	if (_Mode == TALK_GAMEMASTER_MESSAGE || _Mode == TALK_GAMEMASTER_BROADCAST || _Mode == TALK_GAMEMASTER_CHANNELCALL || _Mode == TALK_ORANGE_CHANNELCALL)
		return false;
	// Patella-Plus: what the player says to the NPCs belongs to 8.60's NPCs tab (Tibia.exe 8.60 FUN_00544ef0).
	if (_Mode == TALK_NPC_TO && Mode == TALK_NPC_FROM && _Channel == TALK_NPC_CHANNEL && Channel == TALK_NPC_CHANNEL)
		return true;
	if ((Mode != _Mode && Mode != TALK_NONE) || (Channel != _Channel && Channel != -1))
		return false;
	if (strlen(Addressee) != 0 && _Addressee == nullptr)
		return false;
	if (strlen(Addressee) == 0)
		return true;
	PATELLA_ASSERT(_Addressee!=nullptr);
	return CompareStrings(Addressee, _Addressee, -1) == 0;
}
int patella::TTalk::FindTalkFilter(int Mode, const char *Addressee, int Channel, TIndexedVector<TTalkFilter *> &List)
{
	for (int i = List.min; i <= List.max; i++)
		if (List(i) != nullptr && List(i)->Matches(Mode, Addressee, Channel))
			return i;
	return -1;
}
int patella::TTalk::FindTextBuffer(TTalkBuffer *TextBuffer, TIndexedVector<TTalkFilter *> &List)
{
	PATELLA_ASSERT(TextBuffer!=nullptr);
	int i;
	for (i = List.min; i <= List.max; i++)
		if (List(i) != nullptr && List(i)->TextBuffer == TextBuffer)
			return i;
	return -1;
}
void patella::TTalk::AddTalkFilter(int Mode, const char *Addressee, int Channel, TTalkBuffer *TextBuffer,
	TIndexedVector<TTalkFilter *> &List, bool Permanent)
{
	int i = List.min;
	while (i <= List.max && List(i) != nullptr)
		i++;
	TTalkFilter *Filter = new (std::nothrow) TTalkFilter;
	if (Filter != nullptr) {
		Filter->TextBuffer = TextBuffer;
		Filter->Mode = Mode;
		if (Addressee == nullptr)
			Filter->Addressee[0] = 0;
		else
			CopyString(Filter->Addressee.Chars, Addressee);
		Filter->Channel = Channel;
		Filter->Permanent = Permanent;
	}
	List(i) = Filter;
}
// Buddy/temporary exceptions suppress the ignore list.
bool patella::TTalk::IsIgnored(int Mode, const char *Name, int Channel)
{
	if (IgnoreEnabled) {
		if (BuddyIgnore)
			for (int i = TemporaryIgnoreList.min; i <= TemporaryIgnoreList.max; i++)
				if (TemporaryIgnoreList(i) != nullptr && TemporaryIgnoreList(i)->Matches(Mode, Name, Channel))
					return false;
		for (int i = BuddyExemptionList.min; i <= BuddyExemptionList.max; i++)
			if (BuddyExemptionList(i) != nullptr && BuddyExemptionList(i)->Matches(Mode, Name, Channel))
				return false;
	}
	if (IgnoreListEnabled)
		for (int i = IgnoreList.min; i <= IgnoreList.max; i++)
			if (IgnoreList(i) != nullptr && IgnoreList(i)->Matches(Mode, Name, Channel))
				return true;
	return false;
}

char *patella::TTalk::GetBuddyIgnoreText()
{
	int Length = 0;
	for (int i = BuddyExemptionList.min; i <= BuddyExemptionList.max; i++)
		if (BuddyExemptionList(i) != nullptr)
			Length += (int)strlen(BuddyExemptionList(i)->Addressee) + 1;
	if (Length == 0)
		return nullptr;
	char *Text = new (std::nothrow) char[Length + 1];
	// MSVC's analysis (C28182): the original's unchecked allocation (VC7.1's new returned null), kept.
	PATELLA_MSVC_WARNING(suppress : 28182)
	Text[0] = 0;
	// The original wrote each name and its line break at Text + Length, the text's length so far.
	TStringBuffer Buffer(Text, static_cast<std::size_t>(Length) + 1);
	for (int i = BuddyExemptionList.min; i <= BuddyExemptionList.max; i++)
		if (BuddyExemptionList(i) != nullptr && strlen(BuddyExemptionList(i)->Addressee) != 0)
			Buffer.AppendFormat("{}\n", BuddyExemptionList(i)->Addressee);
	return Text;
}

void patella::TTalk::ClearBuddyIgnore()
{
	for (int i = BuddyExemptionList.min; i <= BuddyExemptionList.max; i++)
		if (BuddyExemptionList(i) != nullptr) {
			delete BuddyExemptionList(i);
			BuddyExemptionList(i) = nullptr;
		}
}

void patella::TTalk::AddBuddyIgnore(const char *Addressee, bool Permanent)
{
	const int Filter = FindTalkFilter(TALK_NONE, Addressee, -1, BuddyExemptionList);
	if (Filter != -1) {
		delete BuddyExemptionList(Filter);
		BuddyExemptionList(Filter) = nullptr;
	}
	AddTalkFilter(TALK_NONE, Addressee, -1, nullptr, BuddyExemptionList, Permanent);
}
bool patella::TTalk::IsPermanentBuddyIgnore(const char *Addressee)
{
	const int Filter = FindTalkFilter(TALK_NONE, Addressee, -1, BuddyExemptionList);
	return Filter != -1 ? BuddyExemptionList(Filter)->Permanent : false;
}

void patella::TTalk::ClearTemporaryIgnore()
{
	for (int i = TemporaryIgnoreList.min; i <= TemporaryIgnoreList.max; i++)
		if (TemporaryIgnoreList(i) != nullptr) {
			delete TemporaryIgnoreList(i);
			TemporaryIgnoreList(i) = nullptr;
		}
}

void patella::TTalk::AddTemporaryIgnore(const char *Addressee)
{
	const int Filter = FindTalkFilter(TALK_NONE, Addressee, -1, TemporaryIgnoreList);
	if (Filter != -1) {
		delete TemporaryIgnoreList(Filter);
		TemporaryIgnoreList(Filter) = nullptr;
	}
	AddTalkFilter(TALK_NONE, Addressee, -1, nullptr, TemporaryIgnoreList, false);
}
void patella::TTalk::RemoveTemporaryIgnore(const char *Addressee)
{
	const int Filter = FindTalkFilter(TALK_NONE, Addressee, -1, TemporaryIgnoreList);
	if (Filter != -1) {
		delete TemporaryIgnoreList(Filter);
		TemporaryIgnoreList(Filter) = nullptr;
	}
}
char *patella::TTalk::GetIgnoreListText()
{
	int Length = 0;
	for (int i = IgnoreList.min; i <= IgnoreList.max; i++)
		if (IgnoreList(i) != nullptr)
			Length += (int)strlen(IgnoreList(i)->Addressee) + 1;
	if (Length == 0)
		return nullptr;
	char *Text = new (std::nothrow) char[Length + 1];
	// MSVC's analysis (C28182): the original's unchecked allocation (VC7.1's new returned null), kept.
	PATELLA_MSVC_WARNING(suppress : 28182)
	Text[0] = 0;
	// The original wrote each name and its line break at Text + Length, the text's length so far.
	TStringBuffer Buffer(Text, static_cast<std::size_t>(Length) + 1);
	for (int i = IgnoreList.min; i <= IgnoreList.max; i++)
		if (IgnoreList(i) != nullptr && strlen(IgnoreList(i)->Addressee) != 0)
			Buffer.AppendFormat("{}\n", IgnoreList(i)->Addressee);
	return Text;
}

bool patella::TTalk::IsModeIgnored(int Mode)
{
	return FindTalkFilter(Mode, nullptr, -1, IgnoreList) != -1;
}

void patella::TTalk::ClearIgnoreList()
{
	for (int i = IgnoreList.min; i <= IgnoreList.max; i++)
		if (IgnoreList(i) != nullptr) {
			delete IgnoreList(i);
			IgnoreList(i) = nullptr;
		}
}

void patella::TTalk::AddIgnoreFilter(int Mode, const char *Addressee, bool Permanent)
{
	const int Filter = FindTalkFilter(Mode, Addressee, -1, IgnoreList);
	if (Filter != -1) {
		delete IgnoreList(Filter);
		IgnoreList(Filter) = nullptr;
	}
	AddTalkFilter(Mode, Addressee, -1, nullptr, IgnoreList, Permanent);
}
void patella::TTalk::IgnoreMode(int Mode)
{
	AddIgnoreFilter(Mode, nullptr, false);
}
void patella::TTalk::IgnoreName(const char *Addressee, bool Permanent)
{
	AddIgnoreFilter(TALK_NONE, Addressee, Permanent);
}
bool patella::TTalk::IsPermanentIgnore(const char *Addressee)
{
	const int Filter = FindTalkFilter(TALK_NONE, Addressee, -1, IgnoreList);
	return Filter != -1 ? IgnoreList(Filter)->Permanent : false;
}
void patella::TTalk::RemoveIgnoreFilter(int Mode, const char *Addressee)
{
	const int Filter = FindTalkFilter(Mode, Addressee, -1, IgnoreList);
	if (Filter != -1) {
		delete IgnoreList(Filter);
		IgnoreList(Filter) = nullptr;
	}
}
void patella::TTalk::UnignoreMode(int Mode)
{
	RemoveIgnoreFilter(Mode, nullptr);
}
void patella::TTalk::UnignoreName(const char *Addressee)
{
	RemoveIgnoreFilter(TALK_NONE, Addressee);
}
void patella::TTalk::ShowPermanentIgnoreWarning()
{
	int o, Counter = 0;
	for (o = IgnoreList.min; o <= IgnoreList.max; o++)
		if (IgnoreList(o) != nullptr && strlen(IgnoreList(o)->Addressee) != 0 && IgnoreList(o)->Permanent)
			Counter++;
	if (Counter > 0) {
		PATELLA_ASSERT(MessagesBuffer()!=nullptr);
		AddTextBufferLine(MessagesBuffer(), 0, TextPermanentlyIgnoring, TALK_EVENT_STATUS_MESSAGE, nullptr, 0);
		ConsoleChanged = true;
	}
}
void patella::TTalk::AddTextBufferLine(TTalkBuffer *TargetBuffer, uint32 StatementID, const char *Text,
	int TalkMode, const char *Name, int Time, int Level)
{
	PATELLA_ASSERT(TargetBuffer!=nullptr);
	TTalkLine *Line;
	if (Name == nullptr)
		Line = new (std::nothrow) TTalkLine(StatementID, TalkMode, Text, 0);
	else
		Line = new (std::nothrow) TTalkLine(StatementID, TalkMode, Name, Text, Time, Level);
	TargetBuffer->Append(Line);
	ConsoleChanged = true;
}
void patella::TTalk::AddConsoleText(uint32 StatementID, const char *Text, int TalkMode, const char *Name, int Channel, int Time, int Level)
{
	PATELLA_ASSERT(Text!=nullptr);
	bool Broadcast;
	// Patella-Plus: 8.60 shows a gamemaster's broadcast and message in every tab, as an admin message (Tibia.exe 8.60
	// FUN_0054e820).
	const bool Broadcast860 = (TalkMode == TALK_GAMEMASTER_BROADCAST || TalkMode == TALK_GAMEMASTER_MESSAGE)
		&& patella::UsesTalkModes860(Preferences().GetClientVersion());
	switch (Broadcast860 ? static_cast<int>(TALK_ADMIN_MESSAGE) : TalkMode) {
	case TALK_ADMIN_MESSAGE: Broadcast = true; break;
	case TALK_EVENT_MESSAGE:
	case TALK_EVENT_STATUS_MESSAGE: Broadcast = Preferences().GetEventMessages(); break;
	case TALK_STATUS_MESSAGE: Broadcast = Preferences().GetStatusMessages(); break;
	case TALK_INFO_MESSAGE: Broadcast = Preferences().GetInfoMessages(); break;
	case TALK_STATUS_ONLY_MESSAGE: return;
	default: {
		TTalkBuffer *TargetBuffer = DefaultTextBuffer;
		// Patella-Plus: 8.60's channel line without a name (TALK_CHANNEL_MESSAGE) as a channel call.
		if (TalkMode == TALK_CHANNEL_CALL || TalkMode == TALK_GAMEMASTER_REQUEST || TalkMode == TALK_GAMEMASTER_ANSWER || TalkMode == TALK_PLAYER_ANSWER
			|| TalkMode == TALK_GAMEMASTER_CHANNELCALL || TalkMode == TALK_ANONYMOUS_CHANNELCALL || TalkMode == TALK_ORANGE_CHANNELCALL
			|| TalkMode == TALK_CHANNEL_MESSAGE)
			TargetBuffer = nullptr;
		if (TalkMode == TALK_ANONYMOUS_CHANNELCALL || TalkMode == TALK_CHANNEL_MESSAGE)
			Name = nullptr;
		for (int i = ConsoleFilterList.min; i <= ConsoleFilterList.max; i++) {
			TTalkFilter *Filter = ConsoleFilterList(i);
			const int Mode = TalkMode == TALK_GAMEMASTER_CHANNELCALL || TalkMode == TALK_ANONYMOUS_CHANNELCALL || TalkMode == TALK_ORANGE_CHANNELCALL || TalkMode == TALK_CHANNEL_MESSAGE ? TALK_CHANNEL_CALL : TalkMode;
			if (Filter != nullptr && Filter->Matches(Mode, Name, Channel))
				TargetBuffer = Filter->TextBuffer;
		}
		if (TargetBuffer != nullptr)
			AddTextBufferLine(TargetBuffer, StatementID, Text, TalkMode, Name, Time, Level);
		return;
	}
	}
	if (Broadcast) {
		TTalkBuffer *TargetBuffer = MessagesBuffer();
		PATELLA_ASSERT(TargetBuffer!=nullptr);
		AddTextBufferLine(TargetBuffer, StatementID, Text, TalkMode, Name, Time, Level); // Level: 8.60's broadcasters'
		for (int i = ConsoleFilterList.min; i <= ConsoleFilterList.max; i++) {
			const TTalkFilter *Filter = ConsoleFilterList(i);
			if (Filter != nullptr) {
				TargetBuffer = Filter->TextBuffer;
				PATELLA_ASSERT(TargetBuffer!=nullptr);
				if (TargetBuffer->ShowMessages && !TargetBuffer->IsRuleViolationChannel())
					AddTextBufferLine(TargetBuffer, StatementID, Text, TalkMode, Name, Time, Level);
			}
		}
	}
}
void patella::TTalk::AddChannelNotice(const char *Addressee, const char *Text, int Mode, const char *Name, int Channel)
{
	TTalkBuffer *TargetBuffer = Mode == TALK_CHANNEL_CALL ? nullptr : DefaultTextBuffer;
	for (int i = ConsoleFilterList.min; i <= ConsoleFilterList.max; i++) {
		TTalkFilter *Filter = ConsoleFilterList(i);
		if (Filter != nullptr && Filter->Matches(Mode, Name, Channel))
			TargetBuffer = Filter->TextBuffer;
	}
	if (TargetBuffer != nullptr)
		// Patella-Plus: with the player's level from 8.00 on (Tibia.exe 8.00 FUN_00535290, 8.60 FUN_0054efe0).
		AddTextBufferLine(TargetBuffer, 0, Text, TALK_BLUE_CONSOLE_MESSAGE, Addressee, 0, patella::HasSpeakerLevel(Preferences().GetClientVersion()) ? PlayerState().GetLevel() : 0);
}
void patella::TTalk::ClearDefaultTextBuffer()
{
	if (DefaultTextBuffer != nullptr)
		DefaultTextBuffer->Clear();
	if (ServerLogBuffer != nullptr)
		ServerLogBuffer->Clear();
	ConsoleChanged = true;
}
void patella::TTalk::ClearTextBuffer(TTalkBuffer *TextBuffer)
{
	PATELLA_ASSERT(TextBuffer!=nullptr);
	TextBuffer->Clear();
	ConsoleChanged = true;
}
TTalkBuffer *patella::TTalk::GetTextBuffer(int Mode, const char *Name, int Channel)
{
	const int Filter = FindTalkFilter(Mode, Name, Channel, ConsoleFilterList);
	if (Filter == -1)
		return nullptr;
	PATELLA_ASSERT_VALUES(ConsoleFilterList(Filter)!=nullptr, Filter);
	return ConsoleFilterList(Filter)->TextBuffer;
}
TTalkBuffer *patella::TTalk::CreateTextBuffer(int ReceiveTalkMode, int SendTalkMode, const char *Name, int Channel)
{
	if (FindTalkFilter(ReceiveTalkMode, Name, Channel, ConsoleFilterList) != -1)
		return nullptr;
	TTalkBuffer *TextBuffer;
	if (Name == nullptr && Channel == -1 && ReceiveTalkMode == SendTalkMode)
		TextBuffer = new (std::nothrow) TTalkBuffer(ReceiveTalkMode);
	else if (Name == nullptr && Channel != -1 && ReceiveTalkMode == SendTalkMode) {
		if (Channel < 8)
			TextBuffer = new (std::nothrow) TChannelTalkBuffer(ReceiveTalkMode, Channel);
		else
			TextBuffer = new (std::nothrow) TPrivateChannel(ReceiveTalkMode, Channel);
	} else if (Name != nullptr && Channel == -1 && ReceiveTalkMode == SendTalkMode)
		TextBuffer = new (std::nothrow) TPrivateTalkBuffer(ReceiveTalkMode, Name);
	else if (Name == nullptr && Channel == TALK_NPC_CHANNEL && ReceiveTalkMode == TALK_NPC_FROM) {
		// Patella-Plus: 8.60's NPCs tab, a channel that receives the NPCs' mode and sends the player's (Tibia.exe 8.60
		// FUN_0054d5c0(5, 4, NULL, 0xfffe)).
		TextBuffer = new (std::nothrow) TChannelTalkBuffer(ReceiveTalkMode, Channel);
		if (TextBuffer != nullptr)
			TextBuffer->SendTalkMode = SendTalkMode;
	} else if (ReceiveTalkMode == TALK_GAMEMASTER_ANSWER || ReceiveTalkMode == TALK_PLAYER_ANSWER)
		TextBuffer = new (std::nothrow) TRuleViolationTalkBuffer(ReceiveTalkMode, SendTalkMode, Name);
	else {
		if (Name != nullptr || Channel == -1 || ReceiveTalkMode != TALK_GAMEMASTER_REQUEST)
			TERROR("can't create text buffer");
		if (FindTalkFilter(TALK_GAMEMASTER_REQUEST, nullptr, -1, ConsoleFilterList) != -1)
			return nullptr;
		TextBuffer = new (std::nothrow) TRuleViolationChannel(TALK_GAMEMASTER_REQUEST, Channel);
		Channel = -1;
	}
	AddTalkFilter(ReceiveTalkMode, Name, Channel, TextBuffer, ConsoleFilterList, false);
	return TextBuffer;
}
void patella::TTalk::DeleteTextBuffer(TTalkBuffer *TextBuffer)
{
	if (TextBuffer != DefaultTextBuffer && TextBuffer != ServerLogBuffer) {
		const int Filter = FindTextBuffer(TextBuffer, ConsoleFilterList);
		PATELLA_ASSERT(Filter!=-1);
		delete ConsoleFilterList(Filter);
		ConsoleFilterList(Filter) = nullptr;
		if (TextBuffer != nullptr) {
			TextBuffer->TTalkBuffer::~TTalkBuffer(); // non-virtual, by its qualified name (Clang's warning)
			::operator delete(TextBuffer);           // Patella-Plus: as new allocated it (the original's free)
		}
	}
}
// The player owns a private channel (the selected one; ChatSending.cpp's
// "#I"/"#X" commands work only then).
bool patella::TTalk::HasOwnPrivateChannel()
{
	int i;
	for (i = ConsoleFilterList.min; i <= ConsoleFilterList.max; i++) {
		const TTalkFilter *Filter = ConsoleFilterList(i);
		if (Filter != nullptr && Filter->TextBuffer != nullptr
			&& Filter->TextBuffer->IsSelected() && Filter->TextBuffer->IsPrivateChannel())
			return true;
	}
	return false;
}
// noexcept: Clear removes the first line until there is none, and Remove of
// the first line takes its first two branches, never the search with its
// assertion; free does not throw. In a destructor the virtual calls are
// TTalkBuffer's own.
TTalkBuffer::~TTalkBuffer() { Clear(); }
void TTalkBuffer::Clear()
{
	while (first != nullptr)
		Remove(first);
}
void TTalkBuffer::AddText(int Mode, const char *text, int DiffTime)
{
	if (Enabled) {
		PATELLA_ASSERT(text!=nullptr);
		Append(new (std::nothrow) TTalkLine(0, Mode, text, DiffTime));
	}
}
// The original frees with free() what AddText allocates with new (VC7.1's new was malloc). Patella-Plus: freed as
// allocated, the line's text with delete[] and the line without its destructor (as the original), ::operator delete.
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic push")
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wmismatched-new-delete\"")
void TTalkBuffer::Append(TTalkLine *line)
{
	if (!Enabled) {
		if (line != nullptr) {
			if (line->Line != nullptr)
				delete[] line->Line;
			::operator delete(line);
		}
		return;
	}
	PATELLA_ASSERT(line!=nullptr);
	line->Id = ++LastId; // Patella-Plus
	if (last == nullptr && first == nullptr) {
		last = first = line;
		line->Next = line->Previous = nullptr;
	} else {
		line->Next = nullptr;
		line->Previous = last;
		// MSVC's analysis (C6011): first and last are null together (the list's ends), so last is not null when first
		// is not.
		PATELLA_MSVC_WARNING(suppress : 6011)
		last->Next = line;
		last = line;
	}
	if (++lines > limit)
		Remove(first);
	Changed = LinesChanged = true;
}
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic pop")
void TTalkBuffer::Remove(TTalkLine *line)
{
	if (line == first && line == last)
		first = last = nullptr;
	else if (line == first) {
		first = line->Next;
		first->Previous = nullptr;
	} else if (line == last) {
		last = line->Previous;
		last->Next = nullptr;
	} else {
		const TTalkLine *Search = first;
		for (;;) {
			PATELLA_ASSERT(Search!=nullptr);
			if (Search == line)
				break;
			Search = Search->Next;
		}
		line->Previous->Next = line->Next;
		line->Next->Previous = line->Previous;
	}
	if (cursor == line)
		cursor = line->Next;
	if (line != nullptr) {
		if (line->Line != nullptr)
			delete[] line->Line;
		::operator delete(line);
	}
	lines--;
	if (cursor == nullptr)
		cursor = first;
	Complete = false;
	Changed = LinesChanged = true;
}
void TTalkBuffer::Remove(int lineNumber)
{
	PATELLA_ASSERT(first!=nullptr);
	int i = 0; // NOLINT(misc-const-correctness)
	TTalkLine *Search = first;
	while (i != lineNumber) {
		Search = Search->Next;
		PATELLA_ASSERT(Search!=nullptr);
		// The binary never increments i: nonzero indices eventually assert.
	}
	PATELLA_ASSERT(Search!=nullptr);
	Remove(Search);
}
TTalkLine *TTalkBuffer::GetLine(int lineNumber)
{
	int i = 0;
	TTalkLine *Search = first;
	if (Search == nullptr) {
		cursor = nullptr;
		return nullptr;
	}
	while (i != lineNumber) {
		Search = Search->Next;
		PATELLA_ASSERT(Search!=nullptr);
		i++;
	}
	cursor = Search;
	return Search;
}
// Returns the advanced cursor, not the previous line.
TTalkLine *TTalkBuffer::GetNext()
{
	PATELLA_ASSERT(cursor!=nullptr);
	cursor = cursor->Next;
	return cursor;
}
// One line each, in the file's mode: SaveChannel's text file ends them in CR LF.
int TTalkBuffer::Write(TFile &F) const
{
	PATELLA_ASSERT(F!=nullptr);
	[[maybe_unused]] const std::intptr_t bytes = static_cast<std::intptr_t>(F.Address());
	for (const TTalkLine *Line = first; Line != nullptr; Line = Line->Next)
		F.Print("{}\n", Line->GetText());
	return 0;
}
TPrivateTalkBuffer::TPrivateTalkBuffer(int TalkMode, const char *_Addressee) : TTalkBuffer(TalkMode)
{
	PATELLA_ASSERT(_Addressee!=nullptr);
	CopyString(Addressee.Chars, _Addressee);
}
TChannelTalkBuffer::TChannelTalkBuffer(int TalkMode, int _ChannelID) : TTalkBuffer(TalkMode)
{
	PATELLA_ASSERT(_ChannelID!=-1);
	ChannelID = _ChannelID;
}
TRuleViolationTalkBuffer::TRuleViolationTalkBuffer(int _ReceiveTalkMode, int _SendTalkMode,
	const char *_Addressee) : TTalkBuffer(_ReceiveTalkMode)
{
	SendTalkMode = _SendTalkMode;
	Closed = false;
	if (_Addressee == nullptr)
		Addressee[0] = 0;
	else
		CopyString(Addressee.Chars, _Addressee);
	WriteEnabled = true;
}
void TRuleViolationTalkBuffer::AddText(int Mode, const char *text, int DiffTime)
{
	WriteEnabled = true;
	TTalkBuffer::AddText(Mode, text, DiffTime);
}
void TRuleViolationTalkBuffer::Append(TTalkLine *line)
{
	WriteEnabled = true;
	TTalkBuffer::Append(line);
}
TRuleViolationChannel::TRuleViolationChannel(int TalkMode, int _ChannelID) : TTalkBuffer(TalkMode)
{
	SendTalkMode = TALK_NONE;
	Closed = false;
	PATELLA_ASSERT(_ChannelID!=-1);
	ChannelID = _ChannelID;
}
void TRuleViolationChannel::Remove(TTalkLine *line)
{
	const bool OldChanged = Changed;
	TTalkBuffer::Remove(line);
	Changed = OldChanged;
	if (first == nullptr)
		Closed = true;
}
void TRuleViolationChannel::Remove(int lineNumber)
{
	const bool OldChanged = Changed;
	TTalkBuffer::Remove(lineNumber);
	Changed = OldChanged;
	if (first == nullptr)
		Closed = true;
}
void TRuleViolationChannel::Append(TTalkLine *line)
{
	PATELLA_ASSERT(line!=nullptr);
	cursor = first;
	TTalkLine *Search = first;
	while (Search != nullptr) {
		TTalkLine *Next = GetNext();
		if (CompareStrings(line->Addressee, Search->Addressee, -1) == 0)
			Remove(Search);
		Search = Next;
	}
	TTalkBuffer::Append(line);
}
namespace {

// Ours: the local time of a talk line's 64-bit time, for its stamp: the C library's localtime (compat/crt71.h), which
// up to 2038 gives the fields _localtime32 gave. Where it gives none (before 1970 or after 3000, which only a time
// offset from the server reaches) the original read localtime's NULL and crashed; here the stamp is "00:00".
std::tm LineLocalTime(std::int64_t Time)
{
	std::tm Local{};
	if (!patella::compat::CRT71LocalTime(Time, Local))
		Local = std::tm{};
	return Local;
}

} // namespace

TTalkLine::TTalkLine(uint32 _StatementID, int _Mode, const char *_Line, int DiffTime)
{
	PATELLA_ASSERT_VALUES(_Mode>=0&&_Mode<TALK_MODE_BEYONDLAST, _Mode);
	PATELLA_ASSERT(_Line!=nullptr);
	Mode = _Mode;
	StatementID = _StatementID;
	const std::int64_t LineTime = patella::platform::Platform().Clock.WallSeconds() + DiffTime;
	const std::tm LocalTime = LineLocalTime(LineTime);
	TFixedString<8> Stamp;
	Stamp.Format("{:02}:{:02} ", LocalTime.tm_hour, LocalTime.tm_min);
	Addressee[0] = 0;
	const std::size_t Size = strlen(Stamp) + strlen(_Line) + 1;
	Line = new (std::nothrow) char[Size];
	TStringBuffer(Line, Size).Assign(Stamp);
	TrimString(Line + strlen(Stamp), _Line);
	WithoutTime = Text = Line + strlen(Stamp);
}
TTalkLine::TTalkLine(uint32 _StatementID, int _Mode, const char *_Addressee, const char *_Line, int DiffTime, int Level)
{
	PATELLA_ASSERT_VALUES(_Mode>=0&&_Mode<TALK_MODE_BEYONDLAST, _Mode);
	PATELLA_ASSERT(_Line!=nullptr);
	PATELLA_ASSERT(_Addressee!=nullptr);
	Mode = _Mode;
	StatementID = _StatementID;
	const std::int64_t LineTime = patella::platform::Platform().Clock.WallSeconds() + DiffTime;
	const std::tm LocalTime = LineLocalTime(LineTime);
	TFixedString<8> Stamp;
	Stamp.Format("{:02}:{:02} ", LocalTime.tm_hour, LocalTime.tm_min);
	CopyString(Addressee.Chars, _Addressee);
	TFixedString<48> Prefix;                             // Patella-Plus: with 8.00's level, "Name [Level]: "
	if (Level > 0 && Preferences().GetLevelsInConsole()) // 8.00's "Show Levels in Console"
		Prefix.Format("{} [{}]: ", Addressee, Level);
	else
		Prefix.Format("{}: ", Addressee);
	const std::size_t Size = strlen(Stamp) + strlen(Prefix) + strlen(_Line) + 1;
	Line = new (std::nothrow) char[Size];
	TStringBuffer(Line, Size).Assign(Stamp);
	WithoutTime = Line + strlen(Stamp);
	TStringBuffer(WithoutTime, Size - strlen(Stamp)).Assign(Prefix);
	Text = WithoutTime + strlen(Prefix);
	TrimString(Text, _Line);
}
void patella::TTalk::Reset()
{
	for (int Position = 0; Position < TALKBOXES; Position++)
		Talkboxes[Position].State = 0;
	TalkChanged = true;
	TalkOrder = 0;
	SetStatusMessage(nullptr, false);
	ClearDefaultTextBuffer();
}
void patella::TTalk::Init()
{
	IgnoreEnabled = true;
	BuddyIgnore = false;
	IgnoreListEnabled = true;
	Reset();
	DefaultTextBuffer = new (std::nothrow) TTalkBuffer(TALK_SAY);
	ServerLogBuffer = new (std::nothrow) TTalkBuffer(TALK_SAY);
}
TTalkBuffer *patella::TTalk::MessagesBuffer() const
{
	return patella::HasServerLog(Preferences().GetClientVersion()) ? ServerLogBuffer : DefaultTextBuffer;
}
TPrivateChannel::TPrivateChannel(int TalkMode, int _ChannelID) : TChannelTalkBuffer(TalkMode, _ChannelID)
{
	WriteEnabled = true;
}
void patella::TTalk::Exit()
{
	ClearBuddyIgnore();
	ClearTemporaryIgnore();
	ClearIgnoreList();
	for (TTalkBuffer **const Buffer : {&DefaultTextBuffer, &ServerLogBuffer}) {
		if (*Buffer != nullptr) {
			(*Buffer)->TTalkBuffer::~TTalkBuffer(); // non-virtual, by its qualified name
			// Patella-Plus: the memory goes back the way Init's new got it (the original's free; AddressSanitizer's
			// alloc-dealloc-mismatch).
			::operator delete(*Buffer);
		}
		*Buffer = nullptr;
	}
}

// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
