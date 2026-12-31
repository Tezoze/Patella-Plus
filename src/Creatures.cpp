// Creatures.cpp: the creature table, the player's statistics and walk, the battle list and the VIP list.

#include "Creatures.h"
#include "types/GraphicsTypes.h" // TRGBColor
#include "Map.h"
#include "Objects.h"
#include "Preferences.h"
#include "ClientVersion.h"
#include "sysinc.h"
#include "common.h"
#include "platform/Platform.h"
#include "types/FixedString.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

// The data is TCreatures' and TPlayerState's (Creatures.h).

patella::TCreatures::TCreatures(TCreaturesPlayer &PlayerStateRef, TCreaturesGUI &GUIRef)
	: PlayerState(PlayerStateRef), GUI(GUIRef)
{
}

patella::TPlayerState::TPlayerState(TObjectTypes &ObjectTypesRef, TMap &MapRef, TCreatures &CreaturesRef,
	TCreaturesGUI &GUIRef)
	: ObjectTypes(ObjectTypesRef), Map(MapRef), Creatures(CreaturesRef), GUI(GUIRef)
{
}

// Health in percent.
TRGBColor TCreature::GetHealthColor() const
{
	TRGBColor Color;
	if (In(Health, 0, 3)) {
		Color.R = 0x60;
		Color.G = 0;
		Color.B = 0;
	} else if (In(Health, 4, 9)) {
		Color.R = 0xc0;
		Color.G = 0;
		Color.B = 0;
	} else if (In(Health, 10, 29)) {
		Color.R = 0xc0;
		Color.G = 0x30;
		Color.B = 0x30;
	} else if (In(Health, 30, 59)) {
		Color.R = 0xc0;
		Color.G = 0xc0;
		Color.B = 0;
	} else if (In(Health, 60, 94)) {
		Color.R = 0x60;
		Color.G = 0xc0;
		Color.B = 0x60;
	} else {
		Color.R = 0;
		Color.G = 0xc0;
		Color.B = 0;
	}
	return Color;
}

bool TCreature::IsMarked() const
{
	return GetMilliseconds() <= MarkTime;
}

// With Delay a removed skull is kept and UpdateSkulls takes it away four
// seconds later.
void TCreature::SetSkull(int Skull, bool Delay)
{
	if (Delay && this->PKFlag != PK_NONE && Skull == PK_NONE) {
		SkullTime = patella::platform::Platform().Clock.WallSeconds();
		return;
	}
	SkullTime = 0;
	this->PKFlag = Skull;
}

int patella::TPlayerState::GetNumberOfSteps() const
{
	return NumberOfPlayerSteps;
}

// The map centre (TMap::GetPosition) plus the step that the server has not
// confirmed yet.
void patella::TPlayerState::GetPosition(int *x, int *y, int *z) const
{
	Map.GetPosition(x, y, z);
	*x += PlayerStepDX;
	*y += PlayerStepDY;
}

void patella::TPlayerState::ClearSteps()
{
	DestinationX = 0;
	NumberOfPlayerSteps = 0;
	CurrentPlayerStep = 0;
	NewPlayerDestination = false;
}

void patella::TCreatures::HideAll()
{
	for (int i = 0; i < Slots; i++)
		Creatures[i].Visible = false;
}

void patella::TCreatures::SetBeat(int Value)
{
	Beat = Value;
}

bool patella::TCreatures::IsPlayer(uint32 CreatureID)
{
	return CreatureID < 0x40000000;
}

void patella::TPlayerState::SetID(uint32 CreatureID)
{
	PlayerID = CreatureID;
}

void patella::TPlayerState::SetHealth(int Health, int MaxHealth)
{
	PlayerHealth = Health;
	PlayerMaxHealth = MaxHealth;
}

void patella::TPlayerState::SetMagicLevel(int Level, int Progress)
{
	PlayerMagicLevel = Level;
	PlayerMagicLevelProgress = Progress;
}

void patella::TPlayerState::SetMana(int Mana, int MaxMana)
{
	PlayerMana = Mana;
	PlayerMaxMana = MaxMana;
}

void patella::TPlayerState::SetSoul(int Soul)
{
	PlayerSoul = Soul;
}

void patella::TPlayerState::SetCapacity(int Capacity)
{
	PlayerCapacity = Capacity;
	PlayerCapacityHundredths = Capacity * 100; // Patella-Plus
}

// Patella-Plus: 8.60 keeps the capacity in hundredths of an ounce and shows the whole ounces (Tibia.exe 8.60
// FUN_004302e0 and FUN_004374e0: the value / 100).
void patella::TPlayerState::SetCapacityHundredths(int Hundredths)
{
	PlayerCapacity = Hundredths / 100;
	PlayerCapacityHundredths = Hundredths;
}

void patella::TPlayerState::SetState(int State)
{
	PlayerState = State;
}

uint32 patella::TPlayerState::GetID() const
{
	return PlayerID;
}

int patella::TPlayerState::GetHealth() const
{
	return PlayerHealth;
}

int patella::TPlayerState::GetMaxHealth() const
{
	return PlayerMaxHealth;
}

int patella::TPlayerState::GetExperience() const
{
	return PlayerExperience;
}

int patella::TPlayerState::GetLevel() const
{
	return PlayerLevel;
}

int patella::TPlayerState::GetLevelProgress() const
{
	return PlayerLevelProgress;
}

int patella::TPlayerState::GetMana() const
{
	return PlayerMana;
}

int patella::TPlayerState::GetMaxMana() const
{
	return PlayerMaxMana;
}

int patella::TPlayerState::GetSoul() const
{
	return PlayerSoul;
}

int patella::TPlayerState::GetMagicLevel() const
{
	return PlayerMagicLevel;
}

int patella::TPlayerState::GetMagicLevelProgress() const
{
	return PlayerMagicLevelProgress;
}

int patella::TPlayerState::GetCapacity() const
{
	return PlayerCapacity;
}

int patella::TPlayerState::GetCapacityHundredths() const
{
	return PlayerCapacityHundredths;
}

// The state bits in the order of the protocol's icons.
bool patella::TPlayerState::IsPoisoned() const
{
	return (PlayerState & 1) != 0;
}

bool patella::TPlayerState::IsBurning() const
{
	return (PlayerState >> 1 & 1) != 0;
}

bool patella::TPlayerState::IsElectrified() const
{
	return (PlayerState >> 2 & 1) != 0;
}

bool patella::TPlayerState::IsDrunk() const
{
	return (PlayerState >> 3 & 1) != 0;
}

bool patella::TPlayerState::IsManaShielded() const
{
	return (PlayerState >> 4 & 1) != 0;
}

bool patella::TPlayerState::IsParalyzed() const
{
	return (PlayerState >> 5 & 1) != 0;
}

bool patella::TPlayerState::IsHasted() const
{
	return (PlayerState >> 6 & 1) != 0;
}

bool patella::TPlayerState::IsInFight() const
{
	return (PlayerState >> 7 & 1) != 0;
}

bool patella::TPlayerState::IsDrowning() const
{
	return (PlayerState >> 8 & 1) != 0;
}

bool patella::TPlayerState::IsFreezing() const
{
	return (PlayerState >> 9 & 1) != 0;
}

bool patella::TPlayerState::IsDazzled() const
{
	return (PlayerState >> 10 & 1) != 0;
}

bool patella::TPlayerState::IsCursed() const
{
	return (PlayerState >> 11 & 1) != 0;
}

bool patella::TPlayerState::IsStrengthened() const
{
	return (PlayerState >> 12 & 1) != 0;
}

bool patella::TPlayerState::IsPZBlocked() const
{
	return (PlayerState >> 13 & 1) != 0;
}

bool patella::TPlayerState::IsInPZ() const
{
	return (PlayerState >> 14 & 1) != 0;
}

bool patella::TPlayerState::IsBleeding() const
{
	return (PlayerState >> 15 & 1) != 0;
}

void patella::TPlayerState::SetStamina(int Minutes)
{
	PlayerStamina = Minutes;
}

// Patella-Plus: 10.98's.
std::int64_t patella::TPlayerState::CooldownClock()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void patella::TPlayerState::StartCooldown(bool IsGroup, int Number, std::int64_t Length)
{
	std::erase_if(Cooldowns, [&](const TCooldown &Its) { return Its.IsGroup == IsGroup && Its.Number == Number; });
	if (Length <= 0)
		return;
	const auto Place = IsGroup ? std::ranges::find(Cooldowns, false, &TCooldown::IsGroup) : Cooldowns.end();
	Cooldowns.insert(Place, {IsGroup, Number, Length, CooldownClock() + Length});
}

const std::vector<patella::TCooldown> &patella::TPlayerState::GetCooldowns()
{
	if (!Cooldowns.empty())
		std::erase_if(Cooldowns, [Now = CooldownClock()](const TCooldown &Its) { return Its.End <= Now; });
	return Cooldowns;
}

// Patella-Plus, not in the original.
void patella::TPlayerState::NoteStats()
{
	HasStats = true;
}

// Patella-Plus, not in the original.
void patella::TPlayerState::NoteSkills()
{
	HasSkills = true;
}

// Patella-Plus, not in the original.
bool patella::TPlayerState::HasStatsAndSkills() const
{
	return HasStats && HasSkills;
}

int patella::TPlayerState::GetStamina() const
{
	return PlayerStamina;
}

void patella::TCreatures::SetAttackID(uint32 CreatureID)
{
	AttackID = CreatureID;
	FollowID = 0;
}

void patella::TCreatures::SetFollowID(uint32 CreatureID)
{
	FollowID = CreatureID;
	AttackID = 0;
}

void patella::TCreatures::SetHighlightID(uint32 CreatureID)
{
	HighlightID = CreatureID;
}

uint32 patella::TCreatures::GetAttackID() const
{
	return AttackID;
}

uint32 patella::TCreatures::GetFollowID() const
{
	return FollowID;
}

uint32 patella::TCreatures::GetHighlightID() const
{
	return HighlightID;
}

int patella::TCreatures::GetBuddyPosition(uint32 CharacterID) const
{
	for (int i = 0; i < NumberOfBuddies; i++) {
		if (Buddies[i].CharacterID == CharacterID)
			return i;
	}
	return -1;
}

bool patella::TCreatures::IsBuddy(const char *Name) const
{
	for (int i = 0; i < NumberOfBuddies; i++) {
		if (MsvcStricmp(Name, Buddies[i].Name) == 0)
			return true;
	}
	return false;
}

// --- Creatures -------------------------------------------------------------

void TCreature::SetPosition(int x, int y, int z)
{
	if (RealX != x || RealY != y || RealZ != z) {
		RealX = x;
		RealY = y;
		RealZ = z;
		DeltaX = 0;
		DeltaY = 0;
		Moving = false;
		Creatures().CheckMonsterHint(this);
	}
}

// For the player the step not confirmed yet is already drawn.
int TCreature::GetDeltaX() const
{
	const patella::TPlayerState &Player = PlayerState();
	if (CreatureID == Player.PlayerID)
		return Player.PlayerStepDX * 32 + DeltaX;
	return DeltaX;
}

int TCreature::GetDeltaY() const
{
	const patella::TPlayerState &Player = PlayerState();
	if (CreatureID == Player.PlayerID)
		return Player.PlayerStepDY * 32 + DeltaY;
	return DeltaY;
}

int TCreature::GetDrawDirection() const
{
	const patella::TPlayerState &Player = PlayerState();
	if (CreatureID == Player.PlayerID && (Player.PlayerStepDX != 0 || Player.PlayerStepDY != 0))
		return Player.PlayerStepDirection;
	if (Moving)
		return MoveDirection;
	return Direction;
}

// Starts the animation of a step by (dx,dy) onto a ground with the given
// waypoints. For the player a step that TPlayerState::StartStep predicted only clears
// the prediction (the animation runs already); any other step counts as the
// next one of the walk. A diagonal step blocks the next step for three
// times the unrounded duration.
void TCreature::StartMovement(int dx, int dy, int Waypoints)
{
	if (dx > 0)
		Direction = DIRECTION_EAST;
	else if (dx < 0)
		Direction = DIRECTION_WEST;
	else if (dy < 0)
		Direction = DIRECTION_NORTH;
	else if (dy > 0)
		Direction = DIRECTION_SOUTH;
	patella::TPlayerState &Player = PlayerState();
	if (Waypoints != 0 && CreatureID == Player.PlayerID) {
		const bool Predicted = Player.PlayerStepDX == dx && Player.PlayerStepDY == dy;
		Player.PlayerStepDX = 0;
		Player.PlayerStepDY = 0;
		if (Predicted)
			return;
		Player.CurrentPlayerStep++;
	}
	MoveDirection = Direction;
	int Duration;
	const int StepSpeed = GetStepSpeed();
	if (StepSpeed > 0)
		Duration = Waypoints * 1000 / StepSpeed;
	else
		Duration = 1000;
	// Beat is the game login's word (Communication.cpp ReceiveGameLogin): a 0 from the server throws a TMyException
	// here (PATELLA_DIVISOR).
	const int Beat = Creatures().Beat;
	Duration = (Beat - 1 + Duration) / PATELLA_DIVISOR(Beat) * Beat;
	DeltaX = -dx * 32;
	DeltaY = -dy * 32;
	StepX = abs(dx) * 32;
	StepY = abs(dy) * 32;
	StepDuration = Duration;
	StepEnd = GetMilliseconds() + Duration;
	if (dx != 0 && dy != 0) {
		if (StepSpeed > 0)
			Duration = Waypoints * 3000 / StepSpeed;
		else
			Duration = 1000;
	}
	NextStep = GetMilliseconds() + Duration;
	Moving = true;
}

void TCreature::SetMark(int Value)
{
	Mark = Value;
	MarkTime = GetMilliseconds() + 1000;
}

// Phase 1 stands still; walking runs through phases 2 to
// AvailablePhases, one every 8 pixels. Patella-Plus, not in the original: a step's 32 pixels change the frame four
// times, so a step shorter than four FrameTime (milliseconds, Patella.ini's WalkFrameTime; 0: no such step) would show
// a frame for less than FrameTime. Such a creature changes its frame every FrameTime on the clock instead, offset by its
// ID so that fast walkers side by side do not move their legs in step; a slower one keeps the original's frames.
int TCreature::GetAnimationPhase(int AvailablePhases, int FrameTime) const
{
	PATELLA_ASSERT_VALUES(AvailablePhases>=1, AvailablePhases);
	if (AvailablePhases == 1)
		return 1;
	const int Now = GetMilliseconds();
	if (DeltaX == 0 && DeltaY == 0 && Now > StepEnd)
		return 1;
	if (FrameTime > 0 && StepDuration < 4 * FrameTime)
		return (Now + static_cast<int>(CreatureID % 1024)) / FrameTime % (AvailablePhases - 1) + 2;
	int Distance = abs(DeltaX);
	if (Distance <= abs(DeltaY))
		Distance = abs(DeltaY);
	return Distance / 8 % (AvailablePhases - 1) + 2;
}

bool TCreature::IsWalking() const
{
	return Moving && GetMilliseconds() < StepEnd;
}

// The pictures of a walk go round in 280 to 720 milliseconds, longer with a longer step of 100 to 550 (Tibia.exe 10.98
// FUN_00411320). By the clock, offset by its ID, so that a next step goes on where the last one was.
int TCreature::GetWalkPhase(int AvailablePhases) const
{
	PATELLA_ASSERT_VALUES(AvailablePhases>=1, AvailablePhases);
	const int Round = 280 + 440 * (std::clamp(StepDuration, 100, 550) - 100) / 450;
	const int PhaseTime = (std::max)(Round / AvailablePhases, 1);
	return (GetMilliseconds() + static_cast<int>(CreatureID % 1024)) / PhaseTime % AvailablePhases + 1;
}

int TCreature::GetStepSpeed() const
{
	const std::array<double, 3> &Law = Creatures().SpeedLaw;
	if (Law[0] == 0)
		return Speed;
	if (Speed <= -Law[1])
		return 1;
	return (std::max)(static_cast<int>(Law[0] * std::log(Speed + Law[1]) + Law[2] + 0.5), 1);
}

// --- The player's walk -----------------------------------------------------

int patella::TPlayerState::GetStep(int Step) const
{
	PATELLA_ASSERT_VALUES(In(Step,0,NumberOfPlayerSteps-1), Step, NumberOfPlayerSteps-1);
	return PlayerSteps[Step];
}

// Starts the current step of the walk at once, before the server confirms
// it, if the field is free and not more than one level higher. The map
// functions take screen coordinates; the player stands at (8,6).
void patella::TPlayerState::StartStep()
{
	PATELLA_ASSERT_VALUES(CurrentPlayerStep<NumberOfPlayerSteps, CurrentPlayerStep);
	if (NewPlayerDestination || PlayerHealth == 0)
		return;
	TCreature *Player = Creatures.GetCreature(GetID());
	if (Player == nullptr)
		return;
	if (PlayerStepDX != 0 || PlayerStepDY != 0) {
		Player->Moving = true;
		return;
	}
	int dx = 0;
	int dy = 0;
	switch (PlayerSteps[CurrentPlayerStep]) {
		// clang-format off
	case STEP_EAST: dx = 1; dy = 0; break;
	case STEP_NORTHEAST: dx = 1; dy = -1; break;
	case STEP_NORTH: dx = 0; dy = -1; break;
	case STEP_NORTHWEST: dx = -1; dy = -1; break;
	case STEP_WEST: dx = -1; dy = 0; break;
	case STEP_SOUTHWEST: dx = -1; dy = 1; break;
	case STEP_SOUTH: dx = 0; dy = 1; break;
	case STEP_SOUTHEAST: dx = 1; dy = 1; break;
	default: break; // no step: dx and dy stay 0, as without it (bugprone-switch-missing-default-case)
		// clang-format on
	}
	const TObject Bank = Map.GetFirstObject(dx + 8, dy + 6, Map.GetLevel());
	if (Bank.Type == 0 || !ObjectTypes.GetObjectFlag(Bank.Type, BANK))
		return;
	if (!Map.IsFieldPassable(dx + 8, dy + 6, Map.GetLevel(), false))
		return;
	const int Height = Map.GetFieldHeight(8, 6, Map.GetLevel());
	if (Map.GetFieldHeight(dx + 8, dy + 6, Map.GetLevel()) > Height + 1)
		return;
	Player->StartMovement(dx, dy, ObjectTypes.GetObjectWaypoints(Bank.Type));
	PlayerStepDX = dx;
	PlayerStepDY = dy;
	if (dx > 0)
		PlayerStepDirection = DIRECTION_EAST;
	else if (dx < 0)
		PlayerStepDirection = DIRECTION_WEST;
	else if (dy < 0)
		PlayerStepDirection = DIRECTION_NORTH;
	else if (dy > 0)
		PlayerStepDirection = DIRECTION_SOUTH;
}

// Computes the path to the destination and starts its first step; 1 if
// there is a path. A result of 2 from the path finder (FindPath) keeps
// the destination.
int patella::TPlayerState::FindPath()
{
	NumberOfPlayerSteps = 0;
	NewPlayerDestination = false;
	if (DestinationX == 0)
		return 0;
	if (abs(PlayerStepDY) + abs(PlayerStepDX) > 1) {
		TCreature *Player = Creatures.GetCreature(GetID());
		if (Player != nullptr)
			Player->Moving = true;
		return 0;
	}
	int x, y, z;
	Map.GetPosition(&x, &y, &z);
	x += PlayerStepDX;
	y += PlayerStepDY;
	const int Result = Map.FindPath(x, y, z, DestinationX, DestinationY, DestinationZ, DestinationExact,
		&NumberOfPlayerSteps, PlayerSteps.data(), DestinationDiagonal);
	if (Result != 2)
		DestinationX = 0;
	if (Result > 0) {
		CurrentPlayerStep = 0;
		StartStep();
		return 1;
	}
	switch (Result) {
	case -4:
		GUI.SetStatusMessage("There is no way.", false);
		return 0;
	case -3:
		GUI.SetStatusMessage("Destination is out of range.", false);
		return 0;
	case -2:
		GUI.SetStatusMessage("First go downstairs.", false);
		return 0;
	case -1:
		GUI.SetStatusMessage("First go upstairs.", false);
		return 0;
	default: // the 0 below, as without it (bugprone-switch-missing-default-case)
		break;
	}
	return 0;
}

// 0 if nothing is to be sent, otherwise the result of TPlayerState::FindPath, or 2
// when the new path waits for the current step. The second comparison adds
// the unconfirmed step twice (TPlayerState::GetPosition has added it already);
// kept from the binary.
int patella::TPlayerState::SetDestination(int x, int y, int z, bool Exact, bool Diagonal)
{
	int PlayerX, PlayerY, PlayerZ;
	GetPosition(&PlayerX, &PlayerY, &PlayerZ);
	if (x == DestinationX && y == DestinationY && z == DestinationZ)
		return 0;
	if (x == PlayerX + PlayerStepDX && y == PlayerY + PlayerStepDY && z == PlayerZ)
		return 0;
	DestinationX = x;
	DestinationY = y;
	DestinationZ = z;
	DestinationExact = Exact;
	DestinationDiagonal = Diagonal;
	Map.WorldToMap(&x, &y, &z);
	if (In(x, 1, 15) && In(y, 1, 11) && z == Map.GetLevel() && (x != 8 || y != 6)) {
		if (!Map.IsFieldPassable(x, y, z, true)) {
			GUI.SetStatusMessage("Sorry, not possible.", false);
			DestinationX = 0;
			return 0;
		}
	}
	if (!NewPlayerDestination) {
		if (NumberOfPlayerSteps == 0)
			return FindPath();
		if (CurrentPlayerStep < NumberOfPlayerSteps) {
			NewPlayerDestination = true;
			return 2;
		}
	}
	return 0;
}

// Patella-Plus, not in the original: whether the player's creature stands with nothing of a walk left: no step that the
// server has not confirmed, no step of the path, no destination waiting. TMainWindow::WalkHeldKey takes the next step
// with a held walking key then.
bool patella::TPlayerState::IsStanding() const
{
	if (PlayerID == 0 || PlayerStepDX != 0 || PlayerStepDY != 0 || NewPlayerDestination || DestinationX != 0
		|| CurrentPlayerStep < NumberOfPlayerSteps)
		return false;
	const TCreature *Player = Creatures.GetCreature(PlayerID);
	return Player != nullptr && !Player->Moving;
}

// Patella-Plus, not in the original: whether this destination is set and waits for a step to be over: SetDestination gives 0
// for it as it does for one that it refused.
bool patella::TPlayerState::IsOnTheWayTo(int x, int y, int z) const
{
	return DestinationX != 0 && x == DestinationX && y == DestinationY && z == DestinationZ;
}

// Patella-Plus, not in the original: whether SetDestination ignores this field because its second comparison adds the step
// that the server has not confirmed twice: the field one beyond that step's end.
bool patella::TPlayerState::IsBeyondStep(int x, int y, int z) const
{
	int PlayerX, PlayerY, PlayerZ;
	GetPosition(&PlayerX, &PlayerY, &PlayerZ);
	return (PlayerStepDX != 0 || PlayerStepDY != 0) && x == PlayerX + PlayerStepDX && y == PlayerY + PlayerStepDY && z == PlayerZ;
}

void patella::TPlayerState::Stop()
{
	DestinationX = 0;
	NumberOfPlayerSteps = 0;
	CurrentPlayerStep = 0;
	NewPlayerDestination = false;
	PlayerStepDX = 0;
	PlayerStepDY = 0;
	TCreature *Player = Creatures.GetCreature(GetID());
	if (Player != nullptr) {
		Player->MoveDirection = Player->Direction;
		Player->Moving = false;
		Player->DeltaX = 0;
		Player->DeltaY = 0;
	}
}

// The server refused a step: turn to NewDirection and plan the path
// again; true if a new walk is to be sent.
bool patella::TPlayerState::CancelWalk(int NewDirection)
{
	NumberOfPlayerSteps = 0;
	TCreature *Player = Creatures.GetCreature(GetID());
	if (Player == nullptr) {
		PlayerStepDX = 0;
		PlayerStepDY = 0;
	} else {
		Player->Direction = NewDirection;
		if (PlayerStepDX != 0 || PlayerStepDY != 0 || !Player->Moving) {
			Player->StartMovement(0, 0, -1);
			return FindPath() == 1;
		}
	}
	return false;
}

// --- The creature table ----------------------------------------------------

// Takes the slot of RemoveID (a free slot when RemoveID is 0); without one
// the last slot is overwritten. A reused slot keeps its name, position and
// battle list links.
TCreature *patella::TCreatures::AddCreature(uint32 RemoveID, uint32 NewCreatureID)
{
	PATELLA_ASSERT(NewCreatureID!=0);
	int Index = -1;
	for (int i = 0; i < CREATURES; i++) {
		if (Creatures[i].CreatureID == RemoveID) {
			Index = i;
			break;
		}
	}
	if (Index == -1)
		Index = CREATURES - 1;
	Slots = (std::max)(Slots, Index + 1);
	TCreature *Creature = &Creatures[Index];
	if (Creature->CreatureID == 0)
		Creature->NextOpponent = NOT_AN_OPPONENT;
	Creature->PKFlag = PK_NONE;
	Creature->PARTYFlag = PARTY_NONE;
	Creature->Addons = 0;
	Creature->SkullTime = 0;
	Creature->WarEmblem = 0;
	Creature->Unpassable = true;
	Creature->Mount = 0;
	Creature->CreatureType = CREATURE_TYPE_PLAYER;
	Creature->SpeechBubble = 0;
	Creature->PermanentMark = 0;
	Creature->Helpers = 0;
	Creature->CreatureID = NewCreatureID;
	return Creature;
}

TCreature *patella::TCreatures::GetCreature(uint32 CreatureID)
{
	PATELLA_ASSERT(CreatureID!=0);
	for (int i = 0; i < Slots; i++) {
		if (Creatures[i].CreatureID == CreatureID)
			return &Creatures[i];
	}
	return nullptr;
}

// Removes the skulls that SetSkull kept.
void patella::TCreatures::UpdateSkulls()
{
	const std::int64_t Now = patella::platform::Platform().Clock.WallSeconds();
	for (int i = 0; i < Slots; i++) {
		TCreature *Creature = &Creatures[i];
		if (Creature->SkullTime != 0 && !Creature->SkullKept(Now)) {
			Creature->SkullTime = 0;
			Creature->PKFlag = PK_NONE;
		}
	}
}

void patella::TCreatures::HideCreature(int CreatureID)
{
	TCreature *Creature = GetCreature(CreatureID);
	if (Creature != nullptr)
		Creature->Visible = false;
}

// Advances the walk animations; when the player's step is over the next
// one starts. True if a new walk is to be sent.
bool patella::TCreatures::MoveCreatures()
{
	bool Result = false;
	const int Now = GetMilliseconds();
	for (int i = 0; i < Slots; i++) {
		TCreature *Creature = &Creatures[i];
		if (!Creature->Moving)
			continue;
		if (Creature->DeltaX != 0) {
			while (Creature->DeltaX > 0
				&& Creature->StepDuration * Creature->DeltaX > (Creature->StepEnd - Now) * Creature->StepX)
				Creature->DeltaX--;
			while (Creature->DeltaX < 0
				&& -(Creature->StepDuration * Creature->DeltaX) > (Creature->StepEnd - Now) * Creature->StepX)
				Creature->DeltaX++;
		}
		if (Creature->DeltaY != 0) {
			while (Creature->DeltaY > 0
				&& Creature->StepDuration * Creature->DeltaY > (Creature->StepEnd - Now) * Creature->StepY)
				Creature->DeltaY--;
			while (Creature->DeltaY < 0
				&& -(Creature->StepDuration * Creature->DeltaY) > (Creature->StepEnd - Now) * Creature->StepY)
				Creature->DeltaY++;
		}
		if (Creature->DeltaX == 0 && Creature->DeltaY == 0 && Now > Creature->NextStep) {
			Creature->Moving = false;
			if (Creature->CreatureID == PlayerState.GetPlayerID() && PlayerState.ContinuePlayerWalk())
				Result = true;
		}
	}
	return Result;
}

// Help hints (CheckEventHelpName) for the monsters next to the player. Without a
// player creature a monster in the battle list fails IsOpponent's assertion.
void patella::TCreatures::CheckMonsterHint(TCreature *Creature)
{
	PATELLA_ASSERT(Creature!=nullptr);
	if (!Creature->Visible)
		return;
	const TCreature *Player = GetCreature(PlayerState.GetPlayerID());
	if (Player != nullptr && Creature->CreatureID == Player->CreatureID) {
		const int Number = GetNumberOfOpponents();
		for (int i = 0; i < Number; i++) {
			TCreature *Opponent = GetOpponent(i);
			PATELLA_ASSERT(Opponent!=nullptr);
			if (!IsPlayer(Opponent->CreatureID) && abs(Opponent->RealX - Player->RealX) <= 2
				&& abs(Opponent->RealY - Player->RealY) <= 2)
				GUI.CheckEventHelpName(Opponent->Name);
		}
	} else if (!IsPlayer(Creature->CreatureID) && IsOpponent(Creature)
		// IsOpponent asserts the player creature (a null Player throws there; MSVC /analyze's C6011).
		PATELLA_MSVC_WARNING(suppress : 6011)
		&& abs(Creature->RealX - Player->RealX) <= 2 && abs(Creature->RealY - Player->RealY) <= 2) {
		GUI.CheckEventHelpName(Creature->Name);
	}
}

// Communication.cpp passes the skull of every creature it reads.
void patella::TCreatures::NotifySkull(int Flag)
{
	if (Flag != PK_NONE)
		GUI.AddEventHelp(HINT_PLAYER_KILLING);
}

// --- Experience and skills -------------------------------------------------

// The help hints for the first experience and the levels 2, 8 and 20; none
// while the level is unknown (0).
void patella::TPlayerState::SetExperience(int Experience, int Level, int Progress)
{
	PATELLA_ASSERT_VALUES(In(Progress,-1,100), Progress);
	// Patella-Plus: 8.60 counts each gain for the experience per hour and starts it again after a loss (Tibia.exe 8.60
	// FUN_0045ec30).
	if (patella::HasExperienceBar(Preferences().GetClientVersion())) {
		if (Experience < PlayerExperience)
			ResetExperienceCounter();
		else if (PlayerExperience != 0)
			AddExperienceGain(Experience - PlayerExperience);
	}
	if (PlayerLevel != 0 && PlayerExperience == 0 && Experience > 0)
		GUI.AddEventHelp(HINT_FIRST_EXPERIENCE_POINTS);
	if (PlayerLevel != 0 && PlayerLevel < 2 && Level >= 2)
		GUI.AddEventHelp(HINT_LEVEL_2);
	if (PlayerLevel != 0 && PlayerLevel < 8 && Level >= 8)
		GUI.AddEventHelp(HINT_LEVEL_8);
	if (PlayerLevel != 0 && PlayerLevel < 20 && Level >= 20)
		GUI.AddEventHelp(HINT_LEVEL_20);
	PlayerExperience = Experience;
	PlayerLevel = Level;
	PlayerLevelProgress = Progress;
}

// SkillNumber is not checked.
void patella::TPlayerState::SetSkill(int SkillNumber, int Value, int Progress)
{
	PATELLA_ASSERT_VALUES(In(Progress,0,100), Progress);
	if (PlayerSkillValue[SkillNumber] != 0 && PlayerSkillValue[SkillNumber] < Value)
		GUI.AddEventHelp(HINT_FIRST_SKILL_ADVANCE);
	PlayerSkillProgress[SkillNumber] = Progress;
	PlayerSkillValue[SkillNumber] = Value;
}

int patella::TPlayerState::GetSkillValue(int SkillNumber) const
{
	PATELLA_ASSERT_VALUES(In(SkillNumber,0,SKILLS-1), SkillNumber);
	return PlayerSkillValue[SkillNumber];
}

int patella::TPlayerState::GetSkillProgress(int SkillNumber) const
{
	PATELLA_ASSERT_VALUES(In(SkillNumber,0,SKILLS-1), SkillNumber);
	return PlayerSkillProgress[SkillNumber];
}

const char *patella::TPlayerState::GetSkillName(int SkillNumber)
{
	PATELLA_ASSERT_VALUES(In(SkillNumber,0,SKILLS-1), SkillNumber);
	switch (SkillNumber) {
	case 0: return "Fist Fighting";
	case 1: return "Club Fighting";
	case 2: return "Sword Fighting";
	case 3: return "Axe Fighting";
	case 4: return "Distance Fighting";
	case 5: return "Shielding";
	case 6: return "Fishing";
	default: return "";
	}
}

// Patella-Plus: PK_NONE and PARTY_NONE without a player creature. There is none from packet 0x0a, which opens the game's
// windows, until the map that holds it, which can come in a later packet with a redraw in between; the original had no
// check here and crashed then.
int patella::TPlayerState::GetSkull() const
{
	const TCreature *Player = Creatures.GetCreature(GetID());
	return Player != nullptr ? static_cast<int>(Player->PKFlag) : static_cast<int>(PK_NONE);
}

// Party flag 1, 3 or 4; ContextMenus.cpp offers "Leave Party" then. Patella-Plus: in 8.60 also 5-10, its shared
// experience shields (Tibia.exe 8.60 FUN_0045fc80).
bool patella::TPlayerState::IsInParty() const
{
	const int Shield = GetPartyFlag();
	return Shield == PARTY_LEADER || Shield == PARTY_MEMBER || Shield == PARTY_INVITER
		|| (patella::HasCreatureMarks860(Preferences().GetClientVersion()) && In(Shield, 5, 10));
}

int patella::TPlayerState::GetPartyFlag() const
{
	const TCreature *Player = Creatures.GetCreature(GetID());
	return Player != nullptr ? static_cast<int>(Player->PARTYFlag) : static_cast<int>(PARTY_NONE);
}

// Patella-Plus: 8.60 has shields 5-10 (7 and 8 blink), the black skull and the guild war emblem besides (Tibia.exe 8.60
// FUN_004472e0). An unknown flag is none.
TCreatureMarks patella::TPlayerState::GetMarks(const TCreature &Creature) const
{
	TCreatureMarks Marks;
	const bool Marks860 = patella::HasCreatureMarks860(Preferences().GetClientVersion());
	const int Flag = Creature.PARTYFlag;
	if (In(Flag, PARTY_INVITER, PARTY_LEADER)) {
		if (Flag != PARTY_INVITER || !IsInParty())
			Marks.Shield = Flag;
	} else if (Flag == PARTY_OTHER && patella::HasMounts(Preferences().GetClientVersion())) {
		Marks.Shield = 9;
	} else if (Marks860 && In(Flag, 5, 10)) {
		Marks.Shield = Flag > 8 ? Flag - 2 : Flag;
		Marks.ShieldBlinks = Flag == 7 || Flag == 8;
	}
	const bool Marks1098 = patella::HasMounts(Preferences().GetClientVersion());
	if (In(Creature.PKFlag, PK_YELLOW, Marks1098 ? PK_ORANGE : Marks860 ? PK_BLACK
																		: PK_RED)) {
		Marks.Skull = Creature.PKFlag;
		Marks.SkullBlinks = Creature.SkullTime != 0 && Creature.SkullKept(patella::platform::Platform().Clock.WallSeconds());
	}
	if (Marks860 && In(Creature.WarEmblem, 1, Marks1098 ? 5 : 3))
		Marks.Emblem = Creature.WarEmblem;
	return Marks;
}

// Patella-Plus: 8.60's experience counter (Tibia.exe 8.60 FUN_0045d980): a gain goes into its minute's slot, which a
// gain of another minute takes over.
void patella::TPlayerState::AddExperienceGain(int Gain)
{
	const int Minute = static_cast<int>(patella::platform::Platform().Clock.WallSeconds() / 60);
	const std::size_t Slot = static_cast<std::size_t>(Minute % 15);
	if (ExperienceMinutes[Slot] == Minute) {
		ExperienceGains[Slot] += Gain;
	} else {
		ExperienceMinutes[Slot] = Minute;
		ExperienceGains[Slot] = Gain;
	}
}

// Patella-Plus: the gains of the slots of the last 15 minutes and the current one, times 60 / 15 (Tibia.exe 8.60
// FUN_0045d4a0, which FUN_0045da20 calls when the minute has changed; computed on each call here, the same value).
int patella::TPlayerState::GetExperiencePerHour() const
{
	const int Minute = static_cast<int>(patella::platform::Platform().Clock.WallSeconds() / 60);
	int Sum = 0;
	for (std::size_t Slot = 0; Slot < ExperienceMinutes.size(); Slot++)
		if (Minute <= ExperienceMinutes[Slot] + 15)
			Sum += ExperienceGains[Slot];
	return Sum * 60 / 15;
}

// Patella-Plus: Tibia.exe 8.60 FUN_0045d610 (the menu) and FUN_0045d480 (a loss of experience).
void patella::TPlayerState::ResetExperienceCounter()
{
	ExperienceMinutes.fill(0);
	ExperienceGains.fill(0);
}

// Patella-Plus: 8.60's party leader, who may switch the shared experience: shield 1, 4, 6, 8 or 10 (Tibia.exe 8.60
// FUN_0045faf0). 7.72 and 8.00 have no shield above 4.
bool patella::TPlayerState::IsPartyLeader() const
{
	const int Shield = GetPartyFlag();
	return Shield == PARTY_INVITER || Shield == PARTY_LEADER || Shield == 6 || Shield == 8 || Shield == 10;
}

// Patella-Plus: 8.60's party with the shared experience on, active or not: shield 5-10 (Tibia.exe 8.60 FUN_0045fe30).
bool patella::TPlayerState::IsSharingExperience() const
{
	return In(GetPartyFlag(), 5, 10);
}

// --- The battle list -------------------------------------------------------

// A visible, living creature on the player's level within the screen; not
// monsters that are invisible (outfit 0 showing object 0).
bool patella::TCreatures::IsOpponent(TCreature *Creature)
{
	PATELLA_ASSERT(Creature!=nullptr);
	if (Creature->CreatureID == 0 || Creature->CreatureID == PlayerState.GetPlayerID() || !Creature->Visible)
		return false;
	if (!IsPlayer(Creature->CreatureID) && Creature->OutfitType == 0 && Creature->Colors[0] == 0)
		return false;
	if (Creature->Health < 1)
		return false;
	const TCreature *Player = GetCreature(PlayerState.GetPlayerID());
	PATELLA_ASSERT(Player!=nullptr);
	if (Creature->RealZ != Player->RealZ || abs(Creature->RealX - Player->RealX) > 7)
		return false;
	return abs(Creature->RealY - Player->RealY) <= 5;
}

// Brings the battle list up to date: new opponents are appended, the others
// taken out. Returns the number of opponents.
int patella::TCreatures::GetNumberOfOpponents()
{
	int Number = 0;
	for (int i = 0; i < Slots; i++) {
		TCreature *Creature = &Creatures[i];
		if (Creature->CreatureID == 0)
			continue;
		if (IsOpponent(Creature)) {
			if (Creature->NextOpponent == NOT_AN_OPPONENT) {
				Creature->NextOpponent = -1;
				Creature->PrevOpponent = LastOpponent;
				if (LastOpponent != -1)
					Creatures[LastOpponent].NextOpponent = i;
				LastOpponent = i;
				if (FirstOpponent == -1)
					FirstOpponent = i;
			}
			Number++;
		} else if (Creature->NextOpponent != NOT_AN_OPPONENT) {
			if (Creature->NextOpponent != -1)
				Creatures[Creature->NextOpponent].PrevOpponent = Creature->PrevOpponent;
			if (Creature->PrevOpponent != -1)
				Creatures[Creature->PrevOpponent].NextOpponent = Creature->NextOpponent;
			if (FirstOpponent == i)
				FirstOpponent = Creature->NextOpponent;
			if (LastOpponent == i)
				LastOpponent = Creature->PrevOpponent;
			Creature->NextOpponent = NOT_AN_OPPONENT;
		}
	}
	return Number;
}

// Patella-Plus, not in the original: IsOpponent throws without the player's creature.
void patella::TCreatures::ListOpponents(std::vector<const TCreature *> &Result)
{
	Result.clear();
	const uint32 PlayerID = PlayerState.GetPlayerID();
	if (PlayerID == 0 || GetCreature(PlayerID) == nullptr)
		return;
	for (int i = 0; i < Slots; i++) {
		TCreature &Creature = Creatures[i];
		if (IsOpponent(&Creature))
			Result.push_back(&Creature);
	}
}

const TCreature *patella::TCreatures::FindOpponent(uint32 CreatureID)
{
	std::vector<const TCreature *> Opponents;
	ListOpponents(Opponents);
	for (const TCreature *Creature : Opponents) {
		if (Creature->CreatureID == CreatureID)
			return Creature;
	}
	return nullptr;
}

const TCreature *patella::TCreatures::SeenCreature(uint32 CreatureID)
{
	if (CreatureID == 0)
		return nullptr;
	return CreatureID == PlayerState.GetPlayerID() ? GetCreature(CreatureID) : FindOpponent(CreatureID);
}

// Number counts from 0 in list order.
TCreature *patella::TCreatures::GetOpponent(int Number)
{
	PATELLA_ASSERT_VALUES(Number>=0, Number);
	int i = FirstOpponent;
	while (i != -1 && Number > 0) {
		i = Creatures[i].NextOpponent;
		Number--;
	}
	if (i == -1)
		return nullptr;
	return &Creatures[i];
}

// --- The VIP list ----------------------------------------------------------

// True if buddy i may stand before buddy j (also when they are
// equal).
bool patella::TCreatures::CompareBuddies(int i, int j) const
{
	PATELLA_ASSERT_VALUES(i!=j, i);
	PATELLA_ASSERT_VALUES(In(i,0,NumberOfBuddies-1), i, NumberOfBuddies-1);
	PATELLA_ASSERT_VALUES(In(j,0,NumberOfBuddies-1), j, NumberOfBuddies-1);
	for (int k = 0; k < 3; k++) {
		switch (BuddySortMethods[k]) {
		case 0: {
			const int Result = strcmp(Buddies[i].Name, Buddies[j].Name);
			if (Result < 0)
				return true;
			if (Result > 0)
				return false;
			break;
		}
		case 1:
			if (Buddies[i].Icon < Buddies[j].Icon)
				return true;
			if (Buddies[i].Icon > Buddies[j].Icon)
				return false;
			break;
		case 2:
			if (Buddies[i].Online && !Buddies[j].Online)
				return true;
			if (!Buddies[i].Online && Buddies[j].Online)
				return false;
			break;
		default: // another method compares nothing, as without it (bugprone-switch-missing-default-case)
			break;
		}
	}
	return true;
}

void patella::TCreatures::SwapBuddies(int i, int j)
{
	PATELLA_ASSERT_VALUES(i!=j, i);
	PATELLA_ASSERT_VALUES(In(i,0,NumberOfBuddies-1), i, NumberOfBuddies-1);
	PATELLA_ASSERT_VALUES(In(j,0,NumberOfBuddies-1), j, NumberOfBuddies-1);
	const TBuddyEntry Help = Buddies[i];
	Buddies[i] = Buddies[j];
	Buddies[j] = Help;
}

void patella::TCreatures::SortBuddies()
{
	for (int i = 0; i < NumberOfBuddies - 1; i++) {
		for (int j = i + 1; j < NumberOfBuddies; j++) {
			if (!CompareBuddies(i, j))
				SwapBuddies(i, j);
		}
	}
}

// Moves buddy i to its place. CompareBuddies is also true for equal
// buddies, so i first moves up past every equal one.
void patella::TCreatures::MoveBuddyToSortedPlace(int i)
{
	PATELLA_ASSERT_VALUES(In(i,0,NumberOfBuddies-1), i, NumberOfBuddies-1);
	while (i > 0 && CompareBuddies(i, i - 1)) {
		SwapBuddies(i, i - 1);
		i--;
	}
	while (i < NumberOfBuddies - 1 && !CompareBuddies(i, i + 1)) {
		SwapBuddies(i, i + 1);
		i++;
	}
}

// Adds the buddy or updates the entry. An entry that was online and is
// updated as offline stays counted as online.
void patella::TCreatures::AddBuddy(uint32 CharacterID, const char *Name, bool Online)
{
	PATELLA_ASSERT(Name!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Name)<30, strlen(Name));
	int Position = GetBuddyPosition(CharacterID);
	if (Position == -1) {
		PATELLA_ASSERT_VALUES(NumberOfBuddies<BUDDIES, NumberOfBuddies);
		Position = NumberOfBuddies++;
		if (Online)
			NumberOfOnlineBuddies++;
	} else {
		PATELLA_ASSERT_VALUES(NumberOfBuddies<=BUDDIES, NumberOfBuddies);
		if (Online && !Buddies[Position].Online)
			NumberOfOnlineBuddies++;
	}
	TBuddyEntry *Buddy = &Buddies[Position];
	Buddy->CharacterID = CharacterID;
	Buddy->Name.Assign(Name);
	Buddy->Online = Online;
	Buddy->LoginAction = 0;
	Buddy->Icon = Preferences().GetBuddyIcon(CharacterID);
	MoveBuddyToSortedPlace(Position);
}

void patella::TCreatures::SetBuddyState(uint32 CharacterID, bool Online)
{
	const int Position = GetBuddyPosition(CharacterID);
	if (Position == -1)
		return;
	TBuddyEntry *Buddy = &Buddies[Position];
	if (Buddy->Online)
		NumberOfOnlineBuddies--;
	Buddy->Online = Online;
	if (Online)
		NumberOfOnlineBuddies++;
	Buddy->LoginAction = GUI.GetActionNumber();
	if (Online && Preferences().GetBuddyNotify(CharacterID)) {
		TFixedString<256> Text;
		Text.Format("{} has logged in.", Buddy->Name);
		GUI.SetStatusMessage(Text, false);
	}
	MoveBuddyToSortedPlace(Position);
}

// Stores the buddy's data in the preferences (an empty entry deletes it
// there) and resorts the list.
void patella::TCreatures::EditBuddy(int CharacterID, int Icon, const char *Description, bool Notify)
{
	PATELLA_ASSERT(CharacterID!=0);
	PATELLA_ASSERT(Description!=nullptr);
	if (Icon == 0 && Description[0] == 0 && !Notify)
		Preferences().DeleteBuddy(CharacterID);
	else
		Preferences().SetBuddy(CharacterID, Icon, Description, Notify);
	const int Position = GetBuddyPosition(CharacterID);
	if (Position != -1) {
		Buddies[Position].Icon = Icon;
		MoveBuddyToSortedPlace(Position);
	}
}

// Message 0x1a (Status.cpp) gets a copy of the name.
void patella::TCreatures::RemoveBuddy(uint32 CharacterID)
{
	const int Position = GetBuddyPosition(CharacterID);
	if (Position == -1)
		return;
	GUI.AddMessage(MESSAGE_TEMPORARY_UNIGNORE, reinterpret_cast<std::intptr_t>(MsvcStrdup(Buddies[Position].Name)), 0);
	if (Buddies[Position].Online)
		NumberOfOnlineBuddies--;
	for (int i = Position; i < NumberOfBuddies - 1; i++)
		Buddies[i] = Buddies[i + 1];
	NumberOfBuddies--;
	Preferences().DeleteBuddy(CharacterID);
}

// Method becomes the most significant sort key. With offline buddies
// hidden the online state is made the first key at once.
void patella::TCreatures::SetBuddySortMethod(int Method)
{
	if (Method == BuddySortMethods[0])
		return;
	if (Method == BuddySortMethods[2])
		BuddySortMethods[2] = BuddySortMethods[1];
	BuddySortMethods[1] = BuddySortMethods[0];
	BuddySortMethods[0] = Method;
	if (!Preferences().GetBuddyHideOffline() || Method == 2)
		SortBuddies();
	else
		SetBuddySortMethod(2);
	std::array<int, 3> Methods;
	for (int i = 0; i < 3; i++)
		Methods[i] = BuddySortMethods[i];
	Preferences().SetBuddySortmethods(Methods.data());
}

void patella::TCreatures::HideOfflineBuddies(bool Hide)
{
	Preferences().SetBuddyHideOffline(Hide);
	if (Hide)
		SetBuddySortMethod(2);
}

int patella::TCreatures::GetNumberOfBuddies() const
{
	if (Preferences().GetBuddyHideOffline())
		return NumberOfOnlineBuddies;
	return NumberOfBuddies;
}

uint32 patella::TCreatures::GetBuddyListID(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,NumberOfBuddies-1), Position, NumberOfBuddies-1);
	return Buddies[Position].CharacterID;
}

const char *patella::TCreatures::GetBuddyListName(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,NumberOfBuddies-1), Position, NumberOfBuddies-1);
	return Buddies[Position].Name;
}

bool patella::TCreatures::IsBuddyOnline(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,NumberOfBuddies-1), Position, NumberOfBuddies-1);
	return Buddies[Position].Online;
}

// Online and logged in less than ten actions ago.
bool patella::TCreatures::IsBuddyNewlyOnline(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,NumberOfBuddies-1), Position, NumberOfBuddies-1);
	if (Buddies[Position].Online && GUI.GetActionNumber() - 10 < Buddies[Position].LoginAction)
		return true;
	return false;
}

int patella::TCreatures::GetBuddyListIcon(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,NumberOfBuddies-1), Position, NumberOfBuddies-1);
	return Buddies[Position].Icon;
}

const char *patella::TCreatures::GetBuddyListDescription(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,NumberOfBuddies-1), Position, NumberOfBuddies-1);
	return Preferences().GetBuddyDescription(Buddies[Position].CharacterID);
}

bool patella::TCreatures::GetBuddyListNotify(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,NumberOfBuddies-1), Position, NumberOfBuddies-1);
	return Preferences().GetBuddyNotify(Buddies[Position].CharacterID);
}

// --- Initialisation --------------------------------------------------------

// Called by InitControl.
void patella::TCreatures::Init()
{
	Reset();
}

// Called by TCreatures::Init and EnterGame. The beat, soul, highlighted
// creature, step direction and the destination's y and z stay; the sort
// methods come from the preferences when they are valid.
void patella::TCreatures::Reset()
{
	memset(Creatures.data(), 0, sizeof(Creatures));
	Slots = 0;
	for (int i = 0; i < CREATURES; i++)
		Creatures[i].CreatureID = 0;
	FirstOpponent = -1;
	LastOpponent = -1;
	PlayerState.ResetPlayer();
	AttackID = 0;
	FollowID = 0;
	NumberOfBuddies = 0;
	NumberOfOnlineBuddies = 0;
	BuddySortMethods[0] = 2;
	BuddySortMethods[1] = 1;
	BuddySortMethods[2] = 0;
	std::array<int, 3> Methods;
	Preferences().GetBuddySortmethods(Methods.data());
	for (int i = 0; i < 3; i++) {
		if (In(Methods[i], 0, 2))
			BuddySortMethods[i] = Methods[i];
	}
}

// Ours (TCreaturesPlayer): TCreatures::Reset's writes of the player's state, in its order (it wrote AttackID and
// FollowID between PlayerCapacity and PlayerState; nothing reads between the writes).
void patella::TPlayerState::Reset()
{
	PlayerStepDX = 0;
	PlayerStepDY = 0;
	DestinationX = 0;
	NumberOfPlayerSteps = 0;
	CurrentPlayerStep = 0;
	NewPlayerDestination = false;
	PlayerID = 0;
	PlayerHealth = 0;
	PlayerMaxHealth = 0;
	PlayerExperience = 0;
	PlayerLevel = 0;
	PlayerLevelProgress = 0;
	PlayerMana = 0;
	PlayerMaxMana = 0;
	PlayerMagicLevel = 0;
	PlayerMagicLevelProgress = 0;
	PlayerCapacity = 0;
	PlayerCapacityHundredths = 0; // Patella-Plus
	Details = {};                 // Patella-Plus
	Cooldowns.clear();            // Patella-Plus
	PlayerState = 0;
	HasStats = false;  // Patella-Plus
	HasSkills = false; // Patella-Plus
	for (int i = 0; i < SKILLS; i++) {
		PlayerSkillValue[i] = 0;
		PlayerSkillProgress[i] = 0;
	}
}

// Ours (TCreaturesPlayer): MoveCreatures' code for the player's creature once its step is over: the next step of the
// walk, or the path again; true if a new walk is to be sent.
bool patella::TPlayerState::ContinueWalk()
{
	if (CurrentPlayerStep < NumberOfPlayerSteps) {
		StartStep();
		return false;
	}
	return FindPath() == 1;
}

// Empty. ExitControl calls it where Creatures.cpp's exit belongs in the reverse order of InitControl.
void patella::TCreatures::Exit()
{
}
