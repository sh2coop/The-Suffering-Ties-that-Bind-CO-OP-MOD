// The computer partner: Player 2 played by the computer in split screen (the owner, 2026-12-05: "implement an AI
// companion that will play via splitscreen", and then: "Research the best ways to implement AI companions, and amek
// sure its smooth, and doesn't get stuck"). The setting is his too (2026-12-06): "the setting should be in the
// gameplay menu as experimental ai, and have the option to shut splitscreen off".
//
// It plays the way a person on the second controller would: once a frame it looks at the level (where both players
// are, which way his camera looks, who is against them) and decides what to press, and that is handed to the game as
// controller 2 (pad.cpp, port 1). So everything that is true of a person's Player 2 is true of it: the co-op rules
// of coop.cpp (Player 1 alone uses things and sees scenes through; Player 2 is never saved; he goes down and comes
// back beside Player 1), his own half of the screen, his pickups and his ammunition. It never presses START or BACK,
// and use (X) only at the foot of a ladder Player 1 has climbed and at a shut door he has opened and gone through
// (which a person on the second controller can open too: below).
//
// HOW IT STAYS WITH PLAYER 1. The game gives us no map of where a Player can walk and no test for walls (its own
// creatures have a walk map, too deep in the engine to borrow: xbox\NOTES.md). What is known to be walkable is where
// somebody has walked. So, as the companions of shipped games do it (Ellie of The Last of Us, the Survivor bots of
// Left 4 Dead, Elizabeth of BioShock Infinite, the buddies of Uncharted 4; the sources are in xbox\NOTES.md):
//   - The ground that has been walked is kept as a map: a crumb every 0.4 m of Player 1's way, with what he did
//     there (a jump, a drop off an edge, crouching, the foot of a ladder, a ledge he took, a door he opened), and
//     the partner's own steps wherever it left his way. Crumbs at the same place are joined, so the map knows where
//     his way crosses itself or comes back along itself, and where the partner's own steps meet it. Over that map
//     the shortest way to him is worked out from every crumb. The partner walks that way: not the whole of a loop he
//     walked, and back along its own steps after a fight.
//   - It steers at a point further along its way, as far ahead as the straight line there stays within a hand's
//     breadth of the walked ground. So it rounds corners instead of going from crumb to crumb, and does not cut
//     through what he went round.
//   - What he did, it does where he did it. A jump: right behind him, while he is still in the air, and in its
//     stride (it runs through the place within 0.4 m to either side, at three quarters of his speed or more,
//     heading within twenty degrees of where his jump went, with its view within 23 degrees of it and its stick
//     held that way). When it comes to the place slowly, from another side or with its view elsewhere, it takes
//     the jump from the place: it lets go of its stick and comes to rest (from a run it begins three frames' way
//     before the place), steps to the place if it stands more than a foot's length from it, waits until he is down if he is
//     still in the air (a second at most: where his jump went is known only then), turns its view to where his
//     jump went, holds its stick forward for four frames, and jumps. What the left stick did in the frames before
//     the button makes a jump of this game, not the body's speed (StickHeld): held forward at a run it is the
//     running jump of 4 m, also from a standstill; at rest it is the jump from a standstill, 2.4 m; pulled back, a
//     hop of 0.7 m. The stick goes forward from rest only: out of a step backward the same frames of stick gave
//     the full jump, a jump backward, or a hop at a roof's edge. A jump of its own that comes down less than half
//     as far as his did, on the level it left, is taken again (twice at most). In the air its
//     view is turned to where he came down: a Player flies where his view points. A jump of his that came down
//     where it began is nothing to do after him (HisStep).
//     Where he jumped from a standstill and came down somewhere else, onto something, it jumps with the stick
//     still and pushes it once its feet are above where he came down: the stick pushed against something while a
//     jump winds up ends the jump (StandingJumpTo). It
//     walks off the edge he dropped from. It holds the crouch button over the ground he crouched on, and while he is
//     down near it. And it takes the ladder or the ledge he took: such a thing says yes only from the right spot
//     with the body turned the right way, so it comes onto the spot he stood on from behind, along the way he
//     faced, asks the thing itself every frame whether it would take it (the thing's method +0xAC, the question the
//     game asks when the button is pressed: coop.cpp SecondCouldUse), and presses the button when it says yes.
//     The game's own rules for it (xbox\NOTES.md, "using a thing"): a use cannot begin in the air or while he
//     lands (the table of states, 0x371220), so a ledge he took out of a jump is taken from the ground where that
//     jump comes down, and before a jump of its own it waits for its landing to be over. A ladder's yes goes by how
//     far he is from its foot (1.7 m), how much higher or lower (0.85 m) and which way he looks (a quarter turn).
//   - A shut door on his way. A door's reach is kept from Player 2 (coop.cpp NotForSecond), so a door is among the
//     things he can use only while he touches it: the partner goes to the spot Player 1 opened it from, walks on
//     into the door the way he faced, and presses use when the door says yes and is on its list. It is open when
//     the game has it using a switch; then on along his way. Only a door he opened and went through: a switch he
//     only pressed, or a door he walked away from, is left alone. If the door does not open to it, the teleport.
//     A door Player 1 finds locked and only tries (UseLocked: the game's own word) is no use of his at all: the
//     partner follows him past it like anywhere else. A door he went through that has been locked behind him it
//     does not try: the teleport at once.
//     While the game walks him into a doorway it goes to 0.8 m behind him on his line, and through behind him
//     along that line when he goes on: the doorway is a hand's breadth wider than a body, and the leaf swings back
//     within a second. A door that is open or closing (DoorMoves) is not pressed and not pushed at:
//     it stands back half a metre behind his spot until the door has shut, then opens it. (A press at a moving
//     door the game took for a use from the far side: it carried the partner back out and shut the door. And a
//     door cannot finish shutting while somebody pushes against it.)
//   - It stays close and does not fidget (Ellie: close enough beats exact): it sets off when he is 3.4 m of way
//     ahead and stops 2.2 m behind him, walks when he walks and runs when he runs (the game has only those two
//     speeds), and never runs past him.
//   - It can never be in his way. Two players stop each other dead in this game, and a partner that follows a few
//     steps behind stands exactly where he turns back to. While the computer plays Player 2 the two walk through
//     each other (coop.cpp, the hook of 0x24B00), and it still steps aside when he comes straight at it, and away
//     when it stands in him.
//   - It steers as a person does, with its view (WHAT THE STICKS DO, below): its view is turned to where it wants
//     to go, the way a thumb turns it (faster the further off it is, slowing as it arrives, staying put once
//     there), and the left stick is held straight ahead of it. Only for a sharp turn does the stick point where it
//     goes, until the view has come round (at a run it keeps going meanwhile, backward and sideways as a person
//     turning round does; at a walk, with its way behind it, it stands and turns first). While it stands its
//     view stays where it is; only when it has stood a second and a half does it turn, in no hurry, to where its
//     way leads (toward him, or the corner he went round), and only when that lies well off its view.
//   - Pushing and getting nowhere is noticed after a third of a second (not while it is only getting up speed
//     after setting off or turning back; and a moment "in the air" of under a quarter second does not begin the
//     measure anew: against something at an edge a body sinks and is set back up three times a second),
//     and answered in quick steps. First the very line he walked, as on a rail
//     (where he walked is free; a hand's breadth beside it there can be the corner of what he walked round): it
//     stands, turns its view along his line, steps straight across onto the line and walks along it (and gives
//     that up when a second and a quarter of it have not taken it 0.4 m on: something stands on his line). At a door
//     his way went through, the door is opened as he opened it (a switch he only pressed, or a door he walked
//     away from, is left alone). Then a step to one side (toward his line first), then the other (its view stays
//     where it is); a jump, where his way runs straight and level for the length of one (never before a drop: off
//     a roof of 03c such a jump took it over the parapet); a step back; and after 2.3 s the co-op teleport to him
//     if he is more than 5 m of way off, else it waits a moment. (Left 4 Dead and BioShock Infinite do the same:
//     a companion far out of place is put near the player.) It "gets on again" when it has itself come half a
//     metre from where it was held up and is half a metre nearer, by the map, to the place of its way it was
//     steering at then (or past it); once it is two metres from there, when it is half a metre nearer to him
//     than when the trouble began, not counting what he has put on his way since. Finding the walked ground
//     anew in the middle of those steps (the step back takes it off its stretch of his way) is not getting on.
//     Right after it has come down from a jump or a drop it keeps exactly to his way for a moment.
//   - Before a jump, a drop or a climb of his (within six metres of way) it keeps nearer to his line: as far
//     beside his line as it is at the edge of a roof, so far beside his landing it comes down.
//   - Its clock is the game's. For a vision, a change of form and the like the game slows its own time (the scale
//     of its clock), and Player 2 then moves and turns a fifth as fast. By this PC's clock that looked like being
//     blocked, and ended in a teleport or in a jump off a roof.
//   - A straight line over ground nobody has walked is taken only when it saves a long way round (a metre of it
//     counts as four). When one ends against something, it has nothing to feel its way by: the teleport at once if
//     he is more than 4 m off or on another floor, else it stays where it is, near him; and no such line from that
//     place for a quarter minute. With no way to him at all for 2 s (and he is not near), or more than 30 m of way
//     behind: the teleport. And the last resort, whatever its body's states say: its stick well over for four
//     seconds on end while it follows, and its body where it was (the numbers' own measure): the teleport. And
//     one by place alone: five seconds on end of wanting to go on without getting 2.5 m away from one place,
//     with him more than 5 m of way ahead: the teleport.
// WHAT THE STICKS DO (measured in the game with S2_BOT_CAL=1 and 2: runs before_cal and w8_cal2; xbox\NOTES.md)
//   - The left stick walks by the view, and each of its two axes has a dead zone of its own, 0.30. Pushed under
//     0.30 in all nothing happens, up to 0.76 he walks (1.6 m/s), from 0.80 he runs. A push whose sideways part
//     falls inside the dead zone goes straight ahead of his view: that is everything less than 17.5 degrees off
//     straight ahead at a run, and less than 30 at a walk. So small corrections with the left stick do nothing at
//     all: he goes where his view points. The same for the other axis: at a run a push between 72.5 and 107.5
//     degrees off is a pure step sideways (at a walk between 60 and 120), and from 162.5 (150) straight backward.
//   - Between those he goes exactly where the stick points: at a run up to 45 degrees off his view at full speed
//     (5.6 m/s) with his body turned that way; beyond that as a side-step run (4.3 m/s; coming back it stays one
//     down to 33 degrees), and backward at 3.5 m/s, at a walk's push too.
//   - A jump from a settled run goes 4.1 m (3.5 m of it in the air), the same with the stick up to 30 degrees
//     off the view.
//   - The right stick: nothing under 0.30, then 315 degrees a second for each unit above it. The turning builds
//     up at about 220 degrees a second each second and stops within a tenth of a second: a quarter turn takes
//     0.9 s.
// WHAT ELSE IT DOES
//   - It fights what is against the players: the creatures, and anyone else who has hurt one of them. It turns its
//     camera onto the nearest one with the right stick and fires (taps of the right trigger), or with a melee weapon in
//     hand goes up to it and swings. Close in, the second attack (B). A target whose health does not go down while it
//     is fired at (behind a wall, out of reach) is left alone for a while. When Player 1 is more than 9 m off, or
//     runs on and is more than 5 m off, it leaves the fight and goes after him.
//     Its own walking in a fight is over known ground only: with a gun it does not walk at an enemy at all, with
//     a melee weapon it goes up to one when the straight way there lies within 1.2 m of where a player has walked,
//     and otherwise waits for the enemy to come (staying with Player 1 while that one is more than 6 m off).
//     It has no test for a wall: when it goes at an enemy and does not get nearer for 0.6 s, something is between
//     them, and it stays with Player 1 until that enemy has moved.
//     With nothing in its hands it does not fight: the game has no attack without a weapon. It stays with Player 1.
//   - A Mainliner that has it: the buttons one after another until it lets go.
//   - Its flashlight is on when Player 1's is.
//   - When a second controller is used (a button, a trigger, a stick pushed well over), the person on it plays
//     Player 2 and the computer waits; 10 s after it was last used the computer plays again. (Not in the Full
//     screen: there is no picture to play by, so a second controller is left alone there.)
// Switched on by the row "Experimental AI" of the game's own Gameplay Settings page (menu.cpp; the setting
// experimental_ai): 1 "Split screen", the two halves as with a person; 2 "Full screen", Player 1 has the whole
// picture and the partner plays along beside him (coop.cpp Rects: its view is still worked out, under his). It does
// not ask what the Co-op row says. Tests: S2_COOP_BOT=1 for the split screen and 2 for the Full screen
// (S2_BOT_NO_FIGHT=1: it only follows; S2_BOT_CAL=1 or 2: it measures the sticks; S2_BOT_TRACE=1: its line four times a
// second, 2: every frame; S2_BOT_SOLID=1: the players stop each other as with a person; S2_BOT_HOLD=<from>-<to>: it stands still in
// those seconds of the test's route, as a person who has put the controller down). Its own line in the session log every two
// seconds ("partner:"), a line for each thing it decides, and every 10 s its numbers ("partner numbers", added up by
// tools\botsum.py).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <queue>
#include <string>
#include <vector>

#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace game_coop {
extern uint32_t g_player, g_player_object, g_second, g_second_object, g_camera2_object, g_ai_setting;
extern uint64_t g_down_until;
extern bool g_one_view, g_full, g_cab, g_paused_now, g_stopped_now, g_carried;
extern std::atomic<bool> g_teleport2, g_teleport2_own;
extern std::map<uint32_t, int> g_hurt_us;
uint32_t ClassOf(uint32_t object);
uint32_t FlashlightOf(uint32_t player);
uint32_t Named(uint32_t player, uint32_t at);
bool GameInverted();
bool Held(uint32_t player);
extern uint32_t g_could_use[2];  // coop.cpp: the thing's two answers the last time SecondCouldUse asked (3 is no)
bool SecondCouldUse(X86Context& ctx, uint32_t object);  // coop.cpp: a ladder, a ledge or a door asked whether Player 2 could use it
double GhostRouteSeconds();  // ghost.cpp (tests): the second of the route Player 1 is walked along, -1 without one

namespace {
constexpr uint32_t kMatrix = 0x14, kPosition = 0x44, kClassObject = 0x60, kObjectManager = 0x394678;
constexpr uint32_t kRanged = 0x9710D816, kMelee = 0x22E48520, kLadderClass = 0x671882A1, kLedgeClass = 0xEC32498A, kSwitchClass = 0x3F4C759C;
constexpr float kPi = 3.14159265f, kDeg = kPi / 180.0f;

// What the sticks do, measured in the game (S2_BOT_CAL, runs before_cal and before2_cal, 60 pictures a second).
//   The left stick: under 0.3 of its way nothing; from 0.32 to 0.76 he walks, 1.6 m/s whichever way; from 0.80 he
//   runs, 5.6 m/s. The run needs the stick within about 35 degrees of straight ahead by his view (his body turns
//   that way under him); further round he side-steps at 4.3 m/s, and backward he goes 3.5 m/s at any strength.
//   Full speed a quarter second after the push; let go, he stands 0.2 s later (0.7 m further on from a run, 0.15 m
//   from a walk).
//   The right stick: under 0.30 nothing; above it the view turns 315 degrees a second for each unit of the stick
//   (0.35: 16, 0.55: 79, 0.85: 173, full: 220). It only gets to that rate at about 220 degrees a second each
//   second (full over, the full rate comes after 0.9 s), and it stops within a tenth of a second when let go. Up
//   and down: about 60 degrees a second for each unit above 0.30.
constexpr float kWalkStick = 0.60f, kRunStick = 1.0f, kWalkSpeed = 1.6f, kRunSpeed = 5.6f;
constexpr float kCrouchSpeed = 1.0f;  // (crouched, whatever the stick says; to be measured: run c2_crouch)
constexpr float kTurnDead = 0.30f, kTurnPerUnit = 315.0f, kPitchPerUnit = 60.0f, kRestPitch = -4.5f;

using Clock = std::chrono::steady_clock;
double Now() {
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}
float ReadF(uint32_t at) {
    float f;
    std::memcpy(&f, kernel::HostPtr(at), 4);
    return f;
}
// The partner's clock is the game's. For a vision, a change of form and other moments the game slows its time (the
// scale of its clock, 0x3934A4 +0x2C: xbox\NOTES.md, "the game's timer"), and Player 2 then moves, turns and falls
// that much slower. By this PC's clock the partner saw itself make a fifth of its speed, called that "blocked" and
// went through its getting-unstuck steps: to a teleport, or to a jump off a roof. (The vision at the end of the
// roofs of 03c caught it in every test game there, runs w7 to w9.)
constexpr uint32_t kClockScale = 0x3934A4 + 0x2C;
double GameNow() {
    static double sum = 0, last = -1;
    const double real = Now();
    float scale = ReadF(kClockScale);
    if (!(scale > 0.0f) || !(scale < 100.0f)) scale = 1.0f;  // (not a number, or none: as if it ran as ever)
    scale = std::clamp(scale, 0.05f, 4.0f);
    if (last >= 0) sum += (real - last) * double(scale);
    last = real;
    return sum;
}
struct V3 {
    float x = 0, y = 0, z = 0;
};
V3 Read3(uint32_t at) { return {ReadF(at), ReadF(at + 4), ReadF(at + 8)}; }
V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 Add(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 Mul(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float Flat(V3 d) { return std::sqrt(d.x * d.x + d.z * d.z); }
float Len(V3 d) { return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z); }
V3 FlatUnit(V3 d) {
    float n = Flat(d);
    return n > 1e-4f ? V3{d.x / n, 0, d.z / n} : V3{};
}
// how far p is from the stretch a..b on the flat, and how far along it (0 at a, 1 at b; beyond them too)
float FromStretch(V3 p, V3 a, V3 b, float* along = nullptr) {
    float dx = b.x - a.x, dz = b.z - a.z, l2 = dx * dx + dz * dz;
    float t = l2 > 1e-6f ? ((p.x - a.x) * dx + (p.z - a.z) * dz) / l2 : 0.0f;
    if (along) *along = t;
    t = std::clamp(t, 0.0f, 1.0f);
    return std::hypot(p.x - (a.x + dx * t), p.z - (a.z + dz * t));
}
bool Alive(uint32_t object) { return object >= 0x400000 && mem::IsCommitted(object) && mem::Spans(object, 0x114) && int32_t(kernel::R32(object + 8)) >= 0; }
uint32_t ClassNamed(uint32_t player, uint32_t at) {  // the class of what a Player uses (+0x33E) or could use now (+0x340)
    uint32_t o = Named(player, at);
    return o ? ClassOf(o) : 0;
}
// the object a handle names, if it still is that object (the handle table 0x394678: +0x0C the table, six bytes an
// entry, +0x14 how many; an object's own handle is its word at +0xE6)
uint32_t ByHandle(uint16_t h) {
    uint32_t table = kernel::R32(0x394678 + 0x0C);
    uint32_t object = table && h && h < kernel::R32(0x394678 + 0x14) && mem::IsCommitted(table + h * 6 + 4) ? kernel::R32(table + h * 6) : 0;
    return object && Alive(object) && kernel::R16(object + 0xE6) == h ? object : 0;
}
// Whether a thing is on Player 2's own list of what he can use in this frame (Player +0x342: six bytes an entry, the
// handle first; how many at +0x34A). When a button is pressed the game's use routine (0x41BA0) asks the things on
// that list and no others. A ladder and a ledge are on it while he is in their reach. A door or a switch is on it
// only while he touches it, pushes against it: its other touch, the one of its reach, is kept from Player 2
// (coop.cpp NotForSecond), and the touch of a solid thing still comes through.
bool OnHisList(uint16_t handle) {
    if (!handle || !g_second || !mem::Spans(g_second, 0x350)) return false;
    const uint32_t list = kernel::R32(g_second + 0x342), count = kernel::R32(g_second + 0x34A);
    if (!list || !count || count > 64 || !mem::Spans(list, count * 6)) return false;
    for (uint32_t i = 0; i < count; i++)
        if (kernel::R16(list + i * 6) == handle) return true;
    return false;
}

// the creatures: against the players whatever they have done
bool Creature(uint32_t cls) {
    switch (cls) {
        case 0x4E28364F:  // Slayer
        case 0x127243E5:  // Mainliner
        case 0x285A9A1F:  // Burrower
        case 0x137B74CF:  // InfernaBurrower
        case 0x26EB0742:  // Wretch
        case 0xDB1BE225:  // CartWheeler
        case 0xE2EBCB51:  // Fester
            return true;
    }
    return false;
}
// Anything with health has it at +0x16 of its class object, the most at +0x1A (coop.cpp, "who hurts whom").
bool Health(uint32_t object, float& now, float& most) {
    uint32_t c = kernel::R32(object + kClassObject);
    if (c < 0x10000 || !mem::Spans(c, 0x20) || kernel::R32(c + 4) != object) return false;
    now = ReadF(c + 0x16), most = ReadF(c + 0x1A);
    return std::isfinite(now) && std::isfinite(most) && most >= 5 && most < 100000 && now <= most * 1.01f;
}

// ---- what it presses, handed over from the game's frame to the controller hook
std::mutex g_lock;
input::Pad g_pad;        // what the computer presses now
bool g_driving = false;  // it plays Player 2 now (a level, Player 2 in, the setting on)
double g_person_at = -100;  // when a second controller was last used by a person
bool g_person = false;      // ... and he plays Player 2 now
std::atomic<int> g_first_lx{0}, g_first_ly{0};  // Player 1's left stick as the game last read it (pad.cpp)

// (the setting "Experimental AI", coop.cpp g_ai_setting: 1 split screen, 2 Full screen; S2_COOP_BOT=1 or 2: tests)
bool Wanted() {
    static const bool test = std::getenv("S2_COOP_BOT") != nullptr;
    return test || g_ai_setting != 0;
}

// ---- the ground that has been walked ----------------------------------------------------------------------------
// Player 1's way and the partner's own steps off it, as crumbs: one every 0.4 m, with what was done there. Together
// they are a map of ground that is known to be walkable. From a crumb one can walk on to the next of its track (and
// back, where that stretch was plain walking), and to any crumb of either track at the same place (within half a
// metre: where his way crosses itself or comes back along itself, where the partner left his way and where it met it
// again). Whenever a crumb is added, the way to Player 1 is worked out from every crumb (the shortest over the map,
// Dijkstra's way): each crumb knows how many metres of walked ground it is from him, and which crumb is next.
constexpr uint8_t kJumped = 1, kDropped = 2, kCrouched = 4, kLadderFoot = 8, kLedgeFoot = 16, kBreak = 32, kLanded = 64, kUsed = 128;
constexpr uint8_t kDoIt = kJumped | kLadderFoot | kLedgeFoot;  // what has to be done there as he did it
constexpr float kNoWay = 1e9f;
using Id = int64_t;  // a crumb: its number on its track, twice, plus one for the partner's own track; -1 none
struct Crumb {
    V3 at;
    V3 look;               // the way he faced there (flat, length one)
    float speed = 0;       // how fast he went there, metres a second
    uint8_t what = 0;
    uint16_t thing = 0;    // the handle of what he used from here: the ladder, the ledge, the switch or the door
    float to_go = kNoWay;  // metres of walked ground from here to the end of Player 1's way (kNoWay: none known)
    Id via = -1;           // ... and the crumb that way goes to next
    Id link[4] = {-1, -1, -1, -1};  // crumbs at the same place
};
struct Track {
    std::deque<Crumb> c;
    int64_t base = 0;  // the number of the oldest crumb kept: a crumb keeps its number when old ones are dropped
    int64_t End() const { return base + int64_t(c.size()); }
    bool Has(int64_t n) const { return n >= base && n < End(); }
    Crumb& At(int64_t n) { return c[size_t(n - base)]; }
};
struct Walked {
    Track t[2];  // 0: Player 1's way, 1: the partner's own steps
    bool changed = false;
    // Player 1 the frame before, and how he moves (metres a second, smoothed)
    bool have = false;
    V3 was, look_was, vel;
    uint32_t state_was = 0, use_was = 0;
    bool carried_was = false;
    float speed = 0;
    float his_len = 0;  // metres of Player 1's way, all that was ever put on it (how far its end has gone on)
    Id used_last = -1;  // the crumb of his last use of a switch or a door
    // the partner's own steps
    bool own_have = false, own_anew = true;  // (anew: its next crumb does not follow from the one before)
    V3 own_was;
} g_walked;

Crumb* Get(Id id) {
    if (id < 0) return nullptr;
    Track& t = g_walked.t[id & 1];
    return t.Has(id >> 1) ? &t.At(id >> 1) : nullptr;
}
Id Push(int track, V3 p, V3 look, float speed, uint8_t what, uint16_t thing = 0) {
    Walked& g = g_walked;
    Track& t = g.t[track];
    Crumb k;
    k.at = p, k.look = look, k.speed = speed, k.what = what, k.thing = thing;
    t.c.push_back(k);
    if (track == 0 && t.c.size() >= 2) g.his_len += std::min(1.0f, Len(Sub(p, t.c[t.c.size() - 2].at)));
    if (t.c.size() > (track ? 300u : 800u)) t.c.pop_front(), t.base++;
    const int64_t n = t.End() - 1;
    const Id id = n * 2 + track;
    // the crumbs of either track at this place (its own last few lie along its track anyway)
    Crumb& mine = t.c.back();
    int taken = 0;
    for (int o = 0; o < 2 && taken < 4; o++) {
        Track& u = g.t[o];
        for (int64_t m = u.base; m < u.End() && taken < 4; m++) {
            if (o == track && m >= n - 3) break;
            Crumb& c = u.At(m);
            if (std::fabs(c.at.y - p.y) > 0.4f || Flat(Sub(c.at, p)) > 0.5f) continue;
            int slot = 0;
            while (slot < 4 && Get(c.link[slot])) slot++;  // (a link to a crumb that has been dropped is a free place)
            if (slot == 4) continue;
            c.link[slot] = id, mine.link[taken++] = m * 2 + o;
        }
    }
    g.changed = true;
    return id;
}

// The way to Player 1 from every crumb: how far, and by which crumb next.
void Solve() {
    Walked& g = g_walked;
    g.changed = false;
    for (Track& t : g.t)
        for (Crumb& c : t.c) c.to_go = kNoWay, c.via = -1;
    Track& his = g.t[0];
    if (his.c.empty()) return;
    using Item = std::pair<float, Id>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    his.c.back().to_go = 0;
    open.push({0.0f, (his.End() - 1) * 2});
    while (!open.empty()) {
        const float d = open.top().first;
        const Id u = open.top().second;
        open.pop();
        Crumb* cu = Get(u);
        if (!cu || d > cu->to_go) continue;
        auto from = [&](Id v) {  // from crumb v one can walk to u
            Crumb* cv = Get(v);
            if (!cv) return;
            const float nd = d + Len(Sub(cv->at, cu->at));
            if (nd < cv->to_go) cv->to_go = nd, cv->via = u, open.push({nd, v});
        };
        Track& t = g.t[u & 1];
        const int64_t n = u >> 1;
        // the crumb before it on its track walks on to it (not when this one begins anew: he was moved there)
        if (n > t.base && !(cu->what & kBreak)) from(u - 2);
        // the crumb after it walks back to it, where that stretch was plain walking (no jump, drop, ladder or ledge)
        if (n + 1 < t.End()) {
            const Crumb& nx = t.At(n + 1);
            if (!(nx.what & (kBreak | kLanded)) && !(cu->what & (kDoIt | kDropped)) && std::fabs(nx.at.y - cu->at.y) < 0.6f) from(u + 2);
        }
        for (Id l : cu->link) from(l);
    }
}

// Tests: S2_TEST_BOB_AS_BEFORE=1 is the partner's measure of pushing and getting nowhere as it was until
// 2026-12-06 (every moment in the air begins it anew, and there is no last resort: FollowStep); =2 is that old
// measure with the last resort of four seconds' pushing, to see that last resort by itself; =3 is that old
// measure with the last resort by place, by itself.
int BobAsBefore() {
    static const int v = std::getenv("S2_TEST_BOB_AS_BEFORE") ? std::max(1, std::atoi(std::getenv("S2_TEST_BOB_AS_BEFORE"))) : 0;
    return v;
}

// Tests: S2_TEST_STUCK_AS_BEFORE=1 is its getting unstuck as it was before the rail learned to give up (FollowStep,
// "the rail gives up"): the rail keeps its three seconds whatever comes of them, "it gets on again" goes by how
// long Player 1's way has got, finding the walked ground anew ends a trouble, and there is no last resort by
// place.
bool StuckAsBefore() {
    static const bool v = std::getenv("S2_TEST_STUCK_AS_BEFORE") != nullptr;
    return v;
}

// Tests: S2_TEST_BOT_POCKET=<x>,<z>,<degrees>[,<form>] puts something in the partner's way that only its stick knows
// of, at <x> <z> on the way <degrees> (0 is +z, 90 is +x). Within three metres of it the part of its left stick
// that pushes into the thing is taken away before the game gets it, as a wall takes it away, and it cannot
// jump. Its own measures and numbers see the stick as it pushed it.
//   form 0, a pocket: two walls that meet at the place and stand 45 degrees to either side of the way, open
//       toward where it comes from. It slides along a wall into the corner and stays there.
//   form 1, a body on the line: from half a metre before the place its push along the way comes to nothing,
//       and within 0.3 m of the line through the place it slides off to one side instead, at a walk. Walking
//       along the line it slides off it, steps back onto it and walks on, over and over: what a creature on the
//       line Player 1 walked did to it in run z6_building (FollowStep, "the rail gives up").
void TestPocket(input::Pad& p, V3 me, V3 fwd, V3 right) {
    static const char* v = std::getenv("S2_TEST_BOT_POCKET");
    static float x = 0, z = 0, deg = 0;
    static int form = 0;
    static const bool on = v && std::sscanf(v, "%f,%f,%f,%d", &x, &z, &deg, &form) >= 3;
    if (!on) return;
    const V3 rel{me.x - x, 0, me.z - z};
    if (Flat(rel) > 3.0f) return;
    const float a = deg * kDeg, h = 0.70710678f;
    const V3 d{std::sin(a), 0, std::cos(a)}, across{d.z, 0, -d.x};
    V3 w = Add(Mul(right, float(p.lx) / 32767.0f), Mul(fwd, float(p.ly) / 32767.0f));
    bool there = false;
    if (form == 1) {
        const float along = rel.x * d.x + rel.z * d.z, side = rel.x * across.x + rel.z * across.z, push = w.x * d.x + w.z * d.z;
        there = along > -0.5f;
        if (there && push > 0) {
            w = Sub(w, Mul(d, push));
            if (std::fabs(side) < 0.3f && push > 0.3f) w = Add(w, Mul(across, 0.6f));
        }
    } else {
        // (the walls' normals, into the room it comes from: against the way, turned 45 degrees to either side)
        const V3 n[2] = {{(-d.x + across.x) * h, 0, (-d.z + across.z) * h}, {(-d.x - across.x) * h, 0, (-d.z - across.z) * h}};
        bool at[2];
        for (int i = 0; i < 2; i++) {
            at[i] = rel.x * n[i].x + rel.z * n[i].z < 0.05f;
            const float into = w.x * n[i].x + w.z * n[i].z;
            if (at[i] && into < 0) w = Sub(w, Mul(n[i], into));
        }
        for (int i = 0; i < 2; i++)
            if (at[i] && w.x * n[i].x + w.z * n[i].z < -0.01f) w = V3{};  // (in the corner: no way on at all)
        there = at[0] || at[1];
    }
    p.lx = int16_t(std::clamp(w.x * right.x + w.z * right.z, -1.0f, 1.0f) * 32767.0f);
    p.ly = int16_t(std::clamp(w.x * fwd.x + w.z * fwd.z, -1.0f, 1.0f) * 32767.0f);
    p.analog[0] = 0;
    static bool said = false;
    if (!said && there) {
        said = true;
        LOGI("partner: test: it is at the thing of S2_TEST_BOT_POCKET (form %d at %.2f %.2f; it is at %.2f %.2f)", form, x, z, me.x, me.z);
    }
}

// A door or a switch whose use is locked. The game's own word: bit 3 of the word at +0x46 of the thing's class
// object is "its use is allowed" (0xD6B50 reads it; the thing's method +0xE0 sets it). The door's "can he use me"
// (its method +0xAC, 0xE75A0 for a Switch) answers 1 while it is off, where it answers 0 for a door that will open,
// 2 for one that is in use or moving and 3 for "not from where he stands"; and with 1 the Player's use is the try
// of a locked door: the game turns him to it, holds him 2.2 s and the leaf stays shut. (The first door of 02a, a
// Switch at 253.1 25.0 445.6: runs f4_b02a and gate4, with pictures of the whole try.) That same question, asked of
// a locked door by somebody in the right place, spends the first Player's key for it if he has one (0xE76CD on:
// property 0x2D names the key, his things are at +0x128) and unlocks it.
bool UseLocked(uint32_t thing) {
    static const bool as_before = std::getenv("S2_TEST_LOCKED_AS_BEFORE") != nullptr;  // (a test: the partner without this knowledge)
    if (as_before) return false;
    const uint32_t self = thing && mem::Spans(thing, 0x110) ? kernel::R32(thing + kClassObject) : 0;
    return self && mem::Spans(self, 0x4C) && !(kernel::R32(self + 0x46) & 8);
}

// once a frame: Player 1's place, the way he faces, his states (Player +0xBC), crouching, the class of what he uses
// and its handle (Player +0x33E)
void HisStep(V3 p, V3 look, uint32_t state, bool crouched, uint32_t use, uint16_t handle, double dt) {
    Walked& g = g_walked;
    Track& t = g.t[0];
    const uint8_t what = crouched ? kCrouched : 0;
    // (in the air: states 8 Jump and 9 Fall; carried by a move of the game: on a ladder, state 26, or on a ladder
    // or a ledge he has taken hold of)
    const bool air = (state & 0x300) != 0, carried = use == kLadderClass || use == kLedgeClass || (state >> 26 & 1) != 0;
    if (!g.have || t.c.empty()) {
        g.have = true, g.was = p, g.look_was = look, g.state_was = state, g.use_was = use, g.carried_was = carried, g.vel = {}, g.speed = 0;
        Push(0, p, look, 0, what | kBreak);
        return;
    }
    const float step = Len(Sub(p, g.was));
    if (dt > 1e-4) {
        V3 v = Mul(Sub(p, g.was), 1.0f / float(dt));
        g.vel = Add(g.vel, Mul(Sub(v, g.vel), std::min(1.0f, float(dt) / 0.15f)));
        g.speed = Flat(g.vel);
    }
    const float d = Len(Sub(p, t.c.back().at));
    const bool air_was = (g.state_was & 0x300) != 0;
    if (step > 1.5f) {  // he was moved, he did not walk: a scene, a test's put
        g.vel = {}, g.speed = 0;
        Push(0, p, look, 0, what | kBreak);
    } else if (use == kLedgeClass && g.use_was != kLedgeClass) {  // he takes hold of a ledge (on the ground or out of a jump)
        // (A thing that is used says yes only from the right spot, facing the right way, and the use moves him onto
        // it at once: so the crumb is where he stood the frame before, facing as he faced then. With its handle.)
        Push(0, g.was, g.look_was, g.speed, what | kLedgeFoot, handle);
    } else if ((state & ~g.state_was) & 0x100) {  // a jump begins (kept: the way he went, which is the way he will fly)
        Push(0, p, g.speed > 1.0f ? FlatUnit(g.vel) : look, g.speed, what | kJumped);
    } else if (use == kLadderClass && g.use_was != kLadderClass && !(g.state_was >> 26 & 1)) {  // he takes a ladder
        Push(0, g.was, g.look_was, g.speed, what | kLadderFoot, handle);
    } else if (use == kSwitchClass && g.use_was != kSwitchClass) {  // he uses a switch or a door
        if (UseLocked(ByHandle(handle))) {
            // A door he finds locked. He only tries it and walks on: that is no use of his to do after him and no
            // doorway to go through behind him. (The partner took the first door of 02a for one he went through,
            // because his way led on past it the way he had faced when he pressed: it stood behind him for the
            // try, went "to open it" when he walked on, pushed and pressed at it for five seconds and was put
            // beside him. Run f4_b02a.)
            LOGI("partner: Player 1 tries a door or a switch that is locked (handle %04X, at %.2f %.2f %.2f): nothing to do there after him", handle, p.x, p.y, p.z);
            g.used_last = -1;
            if (d >= 0.4f) Push(0, p, look, g.speed, what);
        } else {
            g.used_last = Push(0, g.was, g.look_was, g.speed, what | kUsed, handle);
        }
    } else if (carried || air) {
        if (air && !air_was && !carried && !g.carried_was) Push(0, p, look, g.speed, what | kDropped);  // (off an edge without a jump)
    } else if (g.carried_was || air_was) {
        // A jump that comes down where it began (within a metre, on the same level) is no move of his way: he
        // hopped on the spot, or jumped at something and did not get up it. The partner has nothing to do there
        // after him, and the crumb is ground to walk over like any other. (It used to copy such a hop as a jump
        // the way he faced, with the stick pushed whenever he had still been slowing down from a run as he pressed
        // the button: the speed kept with a crumb is smoothed over 0.15 s. In run fin3_b03c he had backed up to a
        // wall and hopped there a quarter of a second later. The partner came to the place, turned to where he had
        // faced, which was back the way it had come, flew 2.4 m back along his way, walked to the place again and
        // jumped again: eight times in 13 s, until "is far behind" put it beside him. The same round in runs
        // fin3_b09a and fin3_b01a, three jumps each.) Played with the cases `hop` and `hop_before` of
        // scripts\bot_routes.txt: as it was, eleven jumps in 25 s, thrown two metres back each time and never past
        // the place (run j2_hop_before); with this, no jump and it stands by him five seconds later (run j2_hop).
        // S2_TEST_HOP_AS_BEFORE=1: as it was.
        static const bool hop_as_before = std::getenv("S2_TEST_HOP_AS_BEFORE") != nullptr;
        Crumb& j = t.c.back();
        if (air_was && !g.carried_was && (j.what & kJumped) && Flat(Sub(p, j.at)) < 1.0f && std::fabs(p.y - j.at.y) < 0.4f && !hop_as_before) {
            LOGI("partner: Player 1 jumped at %.1f %.1f %.1f and came down %.2f m from there, on the same level: nothing to do there after him", j.at.x, j.at.y, j.at.z,
                 Flat(Sub(p, j.at)));
            j.what &= uint8_t(~kJumped), g.changed = true;
            if (d >= 0.4f) Push(0, p, look, g.speed, what);
        } else {
            Push(0, p, look, g.speed, what | kLanded);  // (where the jump, the drop, the ladder or the ledge left him)
        }
    } else if (d >= 0.4f) {
        Push(0, p, look, g.speed, what);
    }
    g.was = p, g.look_was = look, g.state_was = state, g.use_was = use, g.carried_was = carried;
}

// once a frame: the partner's own steps. Where it walks on his way his crumbs say it already; off it (a fight, a step
// aside, a straight line to him) its own steps are walked ground too, and the way back.
void OwnStep(V3 me, bool on_ground, bool crouched) {
    Walked& g = g_walked;
    Track& t = g.t[1];
    if (g.own_have && Len(Sub(me, g.own_was)) > 1.5f) g.own_anew = true;  // (it was put somewhere)
    g.own_was = me, g.own_have = true;
    if (!on_ground) {
        g.own_anew = true;
        return;
    }
    const float d = t.c.empty() ? 1e9f : Len(Sub(me, t.c.back().at));
    if (d < 0.4f) return;
    Track& his = g.t[0];
    for (int64_t n = his.End() - 1; n >= his.base; n--) {
        const Crumb& c = his.At(n);
        if (std::fabs(c.at.y - me.y) < 0.4f && Flat(Sub(c.at, me)) < 0.25f) return;
    }
    Push(1, me, {}, 0, ((g.own_anew || d > 0.8f) ? kBreak : 0) | (crouched ? kCrouched : 0));
    g.own_anew = false;
}

// The crumb to make for from where it stands. One it stands on (within 0.6 m: walked ground) costs the metres to it
// and its way to Player 1. Failing that, or when it saves a long way round, one within 5 m over ground nobody has
// walked (`hops`): a metre of that counts as four.
Id Entry(V3 me, bool hops, float& cost, bool& hop) {
    Id best = -1;
    cost = kNoWay, hop = false;
    for (int o = 0; o < 2; o++) {
        Track& t = g_walked.t[o];
        for (int64_t n = t.base; n < t.End(); n++) {
            const Crumb& c = t.At(n);
            if (c.to_go >= kNoWay) continue;
            const float dy = std::fabs(c.at.y - me.y);
            if (dy > 0.8f) continue;
            const float d = Flat(Sub(c.at, me));
            const bool sure = d <= 0.6f && dy <= 0.5f;
            if (!sure && (!hops || d > 5.0f)) continue;
            const float k = (sure ? d : 4.0f * d) + c.to_go;
            if (k < cost) cost = k, best = n * 2 + o, hop = !sure;
        }
    }
    return best;
}

// How far a place is from ground that has been walked: flat metres to the nearest crumb of either track at its
// height (kNoWay: none)
float FromWalked(V3 p) {
    float best = kNoWay;
    for (int o = 0; o < 2; o++) {
        Track& t = g_walked.t[o];
        for (int64_t n = t.base; n < t.End(); n++) {
            const Crumb& c = t.At(n);
            if (std::fabs(c.at.y - p.y) > 0.8f) continue;
            best = std::min(best, Flat(Sub(c.at, p)));
        }
    }
    return best;
}
// A straight walk from a to b, on the floor a is on, stays on ground that is known: every half metre of it lies
// within `beside` of where somebody has walked
bool WalkedLine(V3 a, V3 b, float beside) {
    const V3 d = Sub(b, a);
    const int steps = std::max(1, int(Flat(d) / 0.5f) + 1);
    for (int i = 1; i <= steps; i++) {
        const float k = float(i) / float(steps);
        if (FromWalked({a.x + d.x * k, a.y, a.z + d.z * k}) > beside) return false;
    }
    return true;
}

// How far beyond the spot he opened it from the door itself stands, along the way he faced
float DoorBeyond(const Crumb& c) {
    float door_at = 0.7f;
    if (const uint32_t o = ByHandle(c.thing)) {
        const V3 t = Sub(Read3(o + kPosition), c.at);
        door_at = std::clamp(t.x * c.look.x + t.z * c.look.z, 0.3f, 1.5f);
    }
    return door_at;
}
// A door is open or moving. The flags (+8) of a door's object have 8 from the press that opens it until it has shut
// itself again (the doors of 03c, template 6257: 3.5 to 4.5 s, with 0x40000 off while it stands open; runs w10_door,
// x1_door, y1_uses, from the object lines of the detail record). The doors of 03b's building (templates 8351, 6122)
// have it for two seconds or so after a press and show nothing else: for those this says "at rest" sooner.
bool DoorMoves(const Crumb& c) {
    const uint32_t o = ByHandle(c.thing);
    return o && mem::Spans(o, 0x110) && (kernel::R32(o + 8) & 8) != 0;
}
// A door Player 1 went through that may be shut in front of the partner: a crumb where he used a switch or a door
// near here, from which his way went on through it, the way he faced (a switch on a wall, or a door he found locked,
// he walked away from: run after2, the two uses before the building's last door), with the partner still on this side
// of it and its way going by there.
Id DoorNear(V3 me, const Crumb* k) {
    Track& his = g_walked.t[0];
    Id best = -1;
    float best_d = 2.5f;
    for (int64_t n = his.End() - 1; n >= his.base; n--) {
        const Crumb& c = his.At(n);
        if (!(c.what & kUsed) || !c.thing || c.to_go >= kNoWay || std::fabs(c.at.y - me.y) > 1.0f) continue;
        const float d = Flat(Sub(c.at, me));
        if (d >= best_d) continue;
        if (k && k->to_go > c.to_go + 0.5f) continue;  // (its way does not go by there)
        // (It is past it already: beyond the door itself, which stands a step from where he opened it. Run u1: the
        // partner pushed against the shut door 0.55 m beyond his spot, "past it" was half a metre, and it did not try.)
        const V3 rel = Sub(me, c.at);
        const float door_at = DoorBeyond(c);
        if (rel.x * c.look.x + rel.z * c.look.z > door_at + 0.3f) continue;
        bool through = false;
        float way = 0;
        for (int64_t m = n + 1; m < his.End() && way < 4.0f && !through; m++) {
            const Crumb& x = his.At(m);
            if (x.what & kBreak) break;
            way += Len(Sub(x.at, his.At(m - 1).at));
            const V3 r = Sub(x.at, c.at);
            through = r.x * c.look.x + r.z * c.look.z > 0.8f && std::fabs(r.x * c.look.z - r.z * c.look.x) < 1.2f;
        }
        if (!through) continue;
        best_d = d, best = n * 2;
    }
    return best;
}

// ---- its state
struct Brain {
    uint32_t level = 0;              // Player 1's object when it was set up (another one: a new level or a load)
    uint32_t target = 0;             // the object it fights
    float target_health = 0;         // its health when it was last seen to go down (or picked)
    double target_since = 0, target_hurt_at = 0;
    std::map<uint32_t, double> skip;  // objects left alone until then,
    std::map<uint32_t, int> skip_hurt;  // ... and how often each had hurt a player by then (one that hurts again is fought again)
    bool leashed = false;            // Player 1 is too far off for a fight: it goes after him
    double leash_at = -10;           // ... when that last changed
    // going up to an enemy with a melee weapon
    bool goes = false;               // it is going up to one (not waiting for it to come) ...
    double goes_at = -10;            // ... since when; once it waits, it waits three quarters of a second at least
    uint32_t near_for = 0;           // the enemy it is going up to ...
    float near_d = 0;                // ... the nearest it has been to it on this go ...
    double near_at = 0;              // ... and when it last came nearer
    uint32_t no_way_to = 0;          // an enemy it could not get nearer to ...
    V3 no_way_it;                    // ... where the enemy was ...
    double no_way_time = -100;       // ... and when
    double teleport_at = -100;
    double torch_at = -100, torch_wrong_since = -1;
    uint64_t frames = 0;
    double said_at = 0;
    const char* doing = "";
    double fire_time = 0;  // how long it has fired at its target since it last saw it hurt
    double last_now = 0;
    float my_health = 0;
    double escape_until = 0;
    double unarmed_said = -100;  // when it last said that it has nothing to fight with
    double empty_since = -1;     // since when its hands have been empty (-1: they are not)
    V3 escape;
    V3 born;                     // where it was when the level began (or where "play begins" last put it)
    bool rested = false, rest_ride = false;  // the frame before was a rest (a scene, a stop, down, the ride); the ride was part of it
    double begins_at = 0;        // a rest is over: at this time it looks whether it begins in Player 1's place (0: no)
} g_brain;

// following Player 1
constexpr int kInAir = 1, kAtLadder = 2, kOnLadder = 3, kAtLedge = 4, kOnLedge = 5, kAtDoor = 6, kRunUp = 7;
struct Follow {
    Id next = -1;           // the crumb it goes to next (the end of his way: it is as far as he is); -1: none
    Id from = -1;           // ... and the one it came by
    bool hop = false;       // it makes for `next` in a straight line over ground nobody has walked
    double no_hop_until = 0;
    int gait = 0;           // 0 it stands, 1 walks, 2 runs
    V3 dir, view;           // the way it walks and the way it looks, smoothed (flat, length one)
    bool have_dir = false, have_view = false;
    V3 was;                 // its place the frame before
    bool have_was = false;
    int doing = 0;          // a move of his that it is in the middle of (kInAir ...)
    double doing_since = 0, press_at = -10;
    int presses = 0;        // how often it has pressed the button at the thing it is at
    bool said_touch = false;  // ... and it has said that the ladder does not touch it
    float doing_stick = 0;
    Id door = -1;           // kAtDoor: the crumb where he opened it
    double door_pressed = -10;
    bool door_moved = false;  // kAtDoor: it has said that the door is open or closing,
    bool door_back = false;   // ... it stands where it waits for it to shut,
    bool door_shut = false;   // ... and it has said that it has shut
    double door_rest = -10;   // ... when the door was last seen open or closing (the time to open it counts from then)
    // Through a door behind him (see FollowStep, "through a door behind him")
    int thru = 0;              // 1 the game walks him into a doorway, 2 he stands in it, 3 he has gone on: through, along his line
    V3 thru_at, thru_way;      // the doorway (where the game let him go) and the way through it (flat, length one)
    double thru_since = 0;     // since when (1: when the game was last seen walking him)
    bool thru_waits = false;   // it stands behind him at the doorway
    float last_cost = 0;       // what it had to go the frame before
    int spot_phase = 0;     // getting onto the spot he used a thing from: 0 to a place behind it, 1 forward onto it, 2 a little further
    int spot_tries = 0;
    double spot_since = 0, spot_said = -10;
    bool spot_yes = false;  // the thing has said yes at least once
    V3 no_hop_at;           // where a straight line over unwalked ground ended against something
    std::map<Id, double> door_at;  // when it last tried each door
    // pushing and getting nowhere
    std::deque<std::pair<double, V3>> places;  // where it was over the last third of a second, while it pushed
    V3 push_dir;                               // the way it pushed the frame before
    bool have_push = false;
    double settle_until = 0;                   // it has just set off or turned back: a body needs a moment to get going
    float pace = 0;                            // how fast it goes, metres a second (smoothed)
    bool flew = false;                         // kInAir: it has left the ground
    V3 took_off;                               // ... and where it pressed the button
    V3 jump_dir;                               // ... and the way he went when he jumped there
    bool onto = false;                         // ... a jump of his from a standstill that came down elsewhere (StandingJumpTo)
    V3 onto_at;                                // ... where he came down
    bool onto_up = false;                      // ... and it has risen clear of what it stands against: the stick may be pushed
    V3 vel;                                    // how it moves, metres a second (smoothed)
    Id ran_up_for = -1;                        // the jump of his that it has taken a run at already
    Id lined_for = -1;                         // the jump of his that it turns its view for, standing at the place,
    double lined_since = 0, lined_seen = -10;  // ... since when, and when it last did
    struct Push {                              // the left stick of one of its frames:
        double t = -10;                        // ... when,
        float x = 0, z = 0;                    // ... and where it pushed on the flat, as long as it was pushed far (nothing at rest)
    };
    Push sticks[64];                           // ... of its last frames (StickHeld, StickRested),
    int sticks_at = 0;                         // ... and where the next one goes
    int stick_test_n = 0, stick_test_left = 0; // tests: S2_TEST_BOT_STICK_BACK
    Id stick_test_for = -1;
    Id at_jump = -1;                           // the jump of his that it takes from the place (it stops, waits, turns, holds its stick),
    double at_jump_seen = -10;                 // ... when it last did,
    bool steps_to = false, holds = false;      // ... it is stepping to the place; it has begun to hold its stick forward,
    double at_jump_since = 0, holds_since = 0; // ... since when it has been at it, and since when it holds its stick,
    float turn_last = 0;                       // ... how far its view was off the jump's way a frame ago,
    double turned_at = -10;                    // ... and when it last came nearer to it
    Id no_steps_for = -1;                      // tests: S2_TEST_BOT_SHORT_JUMP (the button right after the pull)
    Id short_for = -1;                         // the jump of his that it came down short of and takes again,
    int short_n = 0;                           // ... how often,
    double short_until = -10;                  // ... and until when it makes for that jump's place and nothing else
    struct Step {                              // where it was in one of its frames:
        double t = -10;                        // ... when,
        V3 at{};                               // ... and where
    };
    Step trail[8];                             // ... of its last frames (Lately),
    int trail_at = 0;                          // ... and where the next one goes
    Id waits_for = -1;                         // the jump of his that it waits at until he is down, to see where it went,
    double waits_since = 0;                    // ... and since when
    Id again_for = -1;                         // the climb of his (the crumb at its foot) that it has begun again
    int again = 0;                             // ... and how often
    V3 run_from;                               // kRunUp: where its run begins
    double trouble_since = -1;                 // since when it does not get on
    double trouble_time = 0, hop_at = -10;     // ... and for how long it has tried (the steps go by this)
    float trouble_cost = 0;                    // ... and how far it had to go then
    float trouble_len = 0;                     // ... and how long Player 1's way was then (Walked::his_len)
    V3 trouble_at;                             // ... and where it was then,
    Id trouble_next = -1;                      // ... and the place of its way it was steering at,
    float trouble_left = 0;                    // ... and what it had to go to that place
    double rail_until = 0;                     // until then it keeps to the very line he walked, at a walk (it was blocked)
    bool was_air = false;                      // it was in the air the frame before
    double air_since = -10;                    // when it left the ground
    double follow_seen = -10, follow_from = 0;  // the last frame it followed, and since when it has without a break
    double measure_seen = -10;                 // the last frame its measure of getting nowhere was taken
    bool in_flight = false;                    // it is in the air for more than a moment (FollowStep, flight)
    V3 anchor;                                 // a place it has not got 2.5 m away from while it wanted to go on,
    double anchor_at = 0, anchor_seen = -10;   // ... since when, and the last frame that was looked at
    float air_from = 0;                        // ... and at what height
    double steered_at = -10;                   // when it last steered by its way (what it eased toward is forgotten after a break)
    V3 note_go, note_view;                     // for its line in the log: where it steered and where it turned its view this frame
    int note_marks = 0;                        // ... and 1 at the place of a move of his, 2 in its stride, 4 on the rail, 8 a step aside, 16 the line to a jump,
                                               // 32 its stick points where it goes, 64 it stands and turns its view
    bool free_stick = false;                   // its stick points where it goes (a sharp turn); otherwise straight ahead of its view, and its view steers
    bool hold = false;                         // it stands and turns its view first (its way lies behind it)
    int rail_step = 0;                         // on the rail: 1 it stands and turns its view along his line, 2 steps across onto the line, 3 walks along it
    double rail_step_at = 0;                   // ... since when
    bool rail_walks = false;                   // ... it has begun to walk along it,
    V3 rail_from;                              // ... from here,
    double rail_walked = 0;                    // ... and for how long it has stepped and walked on it since
    int stage = 0, side = 1;
    double strict_until = 0, wait_until = 0;
    float best_cost = kNoWay;                  // the least it has had to go since it set off
    double progress_at = 0;
    double lost_since = -1, far_since = -1, crouch_at = -10, close_since = -1;
    bool crouching = false;                    // it holds the crouch button
    double aside_until = 0, aside_again = 0;
    V3 aside;
    float aside_stick = 0;
    // (the step out of Player 1's very place: where he stood when it last took one, how many it has taken while he
    // stood there, whether one of them took it off the ground it stood on, and the step under way)
    V3 step_at{1e9f, 0, 0};
    int steps_here = 0;
    bool no_step_here = false, stepping = false, step_moved = false;
    double step_began = -100, step_ref_at = 0;
    float step_y = 0;
    V3 step_ref{};
    bool turning = false, pitching = false;  // the right stick is turning the view (it does not start and stop at one angle)
    double stood_since = 0, stood_seen = -10;  // since when it stands (and when it last did: a stand begins anew)
    float gap = 0;                             // metres of way to Player 1 (for its line in the log)
} g_follow;

void Say(const char* what) {
    if (g_brain.doing == what) return;
    g_brain.doing = what;
    LOGI("partner: %s", what);
}

// what it sees in a frame
struct Scene {
    V3 me, first;         // the two players
    V3 eye, way;          // its camera: where it is, where it looks
    V3 right, fwd;        // the camera's right and forward on the flat (the left stick walks by these)
    V3 first_fwd;         // where Player 1's camera looks, on the flat
    double now = 0, dt = 0;
    X86Context* ctx = nullptr;  // the frame's hook (for a question to a thing of the game)
};

// the stick that walks along the flat direction d (world), from the camera's right and forward
void Walk(input::Pad& p, V3 d, float speed, V3 right, V3 fwd) {
    float n = Flat(d);
    if (n < 1e-3f) return;
    float side = (d.x * right.x + d.z * right.z) / n, ahead = (d.x * fwd.x + d.z * fwd.z) / n;
    float m = std::sqrt(side * side + ahead * ahead);
    if (m < 1e-3f) return;
    p.lx = int16_t(std::clamp(side / m * speed * 32767.0f, -32767.0f, 32767.0f));
    p.ly = int16_t(std::clamp(ahead / m * speed * 32767.0f, -32767.0f, 32767.0f));
}

// How the view is turned onto something: it starts once it is `begin` degrees off, turns at `gain` times what is left
// each second (never under `least`, never over `top` degrees a second) and lets go `end` degrees from it. So the view
// sets off, slows as it arrives and stays; it does not go on and off at one angle, which is what made it twitch.
struct Aim {
    float begin, end, gain, least, top;
};
constexpr Aim kAimFight{0.6f, 0.25f, 7.0f, 6.0f, 220.0f};   // onto an enemy: at once, to a quarter of a degree
constexpr Aim kAimWalk{5.0f, 1.2f, 4.0f, 8.0f, 200.0f};     // along its way
constexpr Aim kAimStand{50.0f, 5.0f, 2.0f, 8.0f, 80.0f};    // standing a while: to where its way leads, in no hurry, once that lies well off its view
constexpr Aim kAimFoot{2.5f, 0.8f, 5.0f, 8.0f, 150.0f};     // at a ladder or a ledge: as he faced it
constexpr Aim kAimPitch{1.0f, 0.4f, 6.0f, 3.0f, 42.0f};     // up and down onto an enemy
constexpr Aim kAimLevel{7.0f, 1.5f, 2.0f, 4.0f, 25.0f};     // back to level when there is none
constexpr Aim kAimSteer{3.0f, 1.0f, 7.0f, 8.0f, 250.0f};    // where it wants to go: its view is what steers it ("What the sticks do")
constexpr Aim kAimLine{1.5f, 0.5f, 7.0f, 8.0f, 250.0f};     // ... along the very line he walked, and at a jump of his
float TurnStick(bool& turning, float off, const Aim& a, float per_unit) {
    float size = std::fabs(off);
    if (size > a.begin) turning = true;
    else if (size < a.end) turning = false;
    if (!turning) return 0.0f;
    float s = std::min(1.0f, kTurnDead + std::clamp(a.gain * size, a.least, a.top) / per_unit);
    return off < 0 ? -s : s;
}
// The right stick that turns the camera toward d, and up or down to d when `pitch` (else back to level); returns the
// angle still to turn (radians, flat)
float Look(input::Pad& p, V3 d, const Scene& sc, const Aim& a, bool pitch) {
    Follow& f = g_follow;
    float side = d.x * sc.right.x + d.z * sc.right.z, ahead = d.x * sc.fwd.x + d.z * sc.fwd.z;
    float err = std::atan2(side, ahead);
    p.rx = int16_t(TurnStick(f.turning, err / kDeg, a, kTurnPerUnit) * 32767.0f);
    float have = std::asin(std::clamp(sc.way.y, -1.0f, 1.0f)) / kDeg;
    float want = pitch ? std::atan2(d.y, std::max(0.1f, Flat(d))) / kDeg : kRestPitch;
    float s = TurnStick(f.pitching, want - have, pitch ? kAimPitch : kAimLevel, kPitchPerUnit);
    if (GameInverted()) s = -s;
    p.ry = int16_t(s * 32767.0f);
    return err;
}

struct Seen {
    V3 at;
    double at_time = 0, moved = -100;
};
std::map<uint32_t, Seen> g_seen;  // where each creature was, and when it last moved (cleared with a new level)

// tests: S2_BOT_HOLD=<from>-<to>: in those seconds of the test's route the partner stands still, as a person who has
// put the controller down (so that a door Player 1 opened has shut again when it comes to it)
bool TestHold() {
    static const char* v = std::getenv("S2_BOT_HOLD");
    static float from = 0, to = -1;
    static bool read = false;
    if (!v) return false;
    if (!read) read = true, std::sscanf(v, "%f-%f", &from, &to);
    const double t = GhostRouteSeconds();
    return t >= from && t < to;
}
bool Fists() {  // tests: with nothing in its hands it fights as with a melee weapon, as it did until 2026-12-06
    static const bool v = std::getenv("S2_TEST_BOT_FISTS") != nullptr;
    return v;
}
bool NoFight() {  // tests: it only follows
    static const bool no_fight = std::getenv("S2_BOT_NO_FIGHT") != nullptr;
    return no_fight;
}
// A target that does not go down, or cannot be got at, is left alone for a while: unless it hurts a player meanwhile
void LeaveAlone(uint32_t o, double until) {
    g_brain.skip[o] = until;
    auto h = g_hurt_us.find(o);
    g_brain.skip_hurt[o] = h != g_hurt_us.end() ? h->second : 0;
}
uint32_t PickTarget(V3 me, V3 first, double now) {
    if (NoFight()) return 0;
    uint32_t table = kernel::R32(kObjectManager + 0x0C), entries = std::min<uint32_t>(kernel::R32(kObjectManager + 0x14), 0x4000);
    uint32_t best = 0;
    float best_d = 1e9f;
    for (uint32_t i = 0; table && i < entries && mem::IsCommitted(table + i * 6 + 4); i++) {
        uint32_t o = kernel::R32(table + i * 6);
        if (!Alive(o) || o == g_player_object || o == g_second_object) continue;
        uint32_t cls = ClassOf(o);
        auto hurt = g_hurt_us.find(o);
        // (people only once they have hurt a player: guards and inmates, friend or foe, are the same class; what
        // else hurts a player, fire, a missile, a falling thing, is no one to fight: runs bot3_b00a, b05b)
        bool person = cls == 0x0E15C87E || cls == 0xC3F8C321;
        bool against = Creature(cls) || (person && hurt != g_hurt_us.end() && hurt->second > 0);
        if (!against) continue;
        float h, most;
        if (!Health(o, h, most) || h <= 0) continue;
        auto s = g_brain.skip.find(o);
        if (s != g_brain.skip.end() && s->second > now) {
            auto then = g_brain.skip_hurt.find(o);
            if ((hurt != g_hurt_us.end() ? hurt->second : 0) <= (then != g_brain.skip_hurt.end() ? then->second : 0)) continue;
        }
        V3 at = Read3(o + kPosition);
        V3 d = Sub(at, me);
        float dist = Len(d);
        // A creature that has not moved for a while and has hurt nobody is asleep, out of reach or behind something
        // (the Mainliners on 09A's walls, run bot_b09a): left alone unless it is close. One that moves is awake.
        Seen& seen = g_seen[o];
        if (seen.at_time == 0 || Len(Sub(at, seen.at)) > 0.4f) seen.at = at, seen.moved = seen.at_time == 0 ? -100.0 : now, seen.at_time = now;
        bool awake = now - seen.moved < 6.0 || (hurt != g_hurt_us.end() && hurt->second > 0) || dist < 5.0f;
        if (!awake) continue;
        if (dist > 22.0f || std::fabs(d.y) > 5.0f || Len(Sub(at, first)) > 28.0f) continue;
        if (hurt != g_hurt_us.end() && hurt->second > 0) dist -= 3.0f;  // (one that has hurt them first)
        if (o == g_brain.target) dist -= 2.0f;                         // (and not from one to another every frame)
        if (dist < best_d) best_d = dist, best = o;
    }
    return best;
}

// ---- how it plays, in numbers (tests): a line every 10 s, which tools\botsum.py adds up over a run. What a person
// watching Player 2's half would call smooth or not: how often it pushes against something and gets nowhere, how
// often it sets off and stops, how much its stick and its camera change their mind, and how long it stood in
// Player 1's way.
float WrapDeg(float a) {
    while (a > 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}
struct Numbers {
    double began = -1, last = 0;
    double active = 0, resting = 0, moving = 0, blocked = 0, block_now = 0, worst_block = 0, in_way = 0;
    int blocks = 0, starts = 0, sharp = 0, teleports = 0, cam_starts = 0, cam_reversals = 0;
    double stick_turned = 0, cam_turned = 0, cam_variation = 0, apart_sum = 0;
    float apart_most = 0;
    int apart_n = 0, bins[7] = {};
    // the frame before
    bool was_moving = false, was_turning = false, have_yaw = false;
    float stick_angle = 0, yaw = 0, rate = 0;
    V3 me_was;
    bool have_me = false;
    int cam_sign = 0;
    double cam_sign_at = -10;
    std::deque<std::pair<double, V3>> places;  // where it was over the last third of a second, while it pushed
    std::map<std::string, double> blocked_by;  // seconds of pushing and getting nowhere, by what it was doing
    void Line(const char* why) {
        if (began < 0 || active + resting < 1.0) return;
        LOGI("partner numbers (%s): %.1f s played, %.1f s resting; apart sum %.1f over %d, most %.1f, under 2 m %d, 4 m %d, 6 m %d, 8 m %d, 12 m %d, 20 m %d, "
             "beyond %d; moving %.1f s, blocked %.2f s in %d stretches, the longest %.2f s; teleports %d; left stick: %d starts, turned %.0f degrees, %d sharp turns; "
             "camera: turned %.0f degrees, %d starts, %d reversals, variation %.0f; in Player 1's way %.2f s",
             why, active, resting, apart_sum, apart_n, apart_most, bins[0], bins[1], bins[2], bins[3], bins[4], bins[5], bins[6], moving, blocked, blocks, worst_block,
             teleports, starts, stick_turned, sharp, cam_turned, cam_starts, cam_reversals, cam_variation, in_way);
        if (!blocked_by.empty()) {
            std::string all;
            char one[160];
            for (const auto& b : blocked_by) {
                std::snprintf(one, sizeof one, "%s%s %.2f s", all.empty() ? "" : ", ", b.first.c_str(), b.second);
                all += one;
            }
            LOGI("partner numbers: it pushed and got nowhere while: %s", all.c_str());
        }
        Numbers fresh;
        fresh.began = last, fresh.last = last;
        fresh.was_moving = was_moving, fresh.was_turning = was_turning, fresh.have_yaw = have_yaw, fresh.stick_angle = stick_angle, fresh.yaw = yaw, fresh.rate = rate;
        fresh.cam_sign = cam_sign, fresh.cam_sign_at = cam_sign_at, fresh.block_now = block_now;
        fresh.places = places;
        *this = fresh;
    }
    // (in_his_way: Player 1 pushes his stick toward it from less than a metre and makes no way)
    void Step(double now, const input::Pad& p, V3 me, V3 first, V3 way, bool rest, bool in_his_way, const char* doing) {
        double dt = std::clamp(now - last, 0.0, 0.1);
        last = now;
        if (began < 0) began = now;
        if (rest) {
            resting += dt;
            was_moving = was_turning = have_yaw = have_me = false;
            places.clear();
            block_now = 0;
        } else {
            active += dt;
            if (in_his_way) in_way += dt;
            float apart = Len(Sub(first, me));
            apart_sum += apart, apart_n++, apart_most = std::max(apart_most, apart);
            bins[apart < 2 ? 0 : apart < 4 ? 1 : apart < 6 ? 2 : apart < 8 ? 3 : apart < 12 ? 4 : apart < 20 ? 5 : 6]++;
            float mag = std::sqrt(float(p.lx) * p.lx + float(p.ly) * p.ly) / 32767.0f;
            bool mv = mag >= 0.2f;
            if (mv) {
                moving += dt;
                float ang = std::atan2(float(p.lx), float(p.ly)) / kDeg;
                if (was_moving) {
                    float d = std::fabs(WrapDeg(ang - stick_angle));
                    stick_turned += d;
                    if (d > 60.0f) {
                        sharp++;
                        static const bool trace = std::getenv("S2_BOT_TRACE") != nullptr;
                        if (trace) LOGI("partner numbers: a sharp turn of its left stick, from %.0f to %.0f degrees off its view, while it: %s", stick_angle, ang, doing);
                    }
                } else starts++;
                stick_angle = ang;
            }
            was_moving = mv;
            // blocked: the stick well over, and hardly any way made in the last third of a second
            if (mag < 0.5f) places.clear();
            else places.push_back({now, me});
            while (!places.empty() && places.front().first < now - 0.33) places.pop_front();
            bool blk = !places.empty() && now - places.front().first > 0.25 && Len(Sub(me, places.front().second)) / float(now - places.front().first) < 0.5f;
            if (blk) {
                blocked += dt;
                blocked_by[doing ? doing : ""] += dt;
                if (block_now < 0.5 && block_now + dt >= 0.5) blocks++;
                block_now += dt;
                worst_block = std::max(worst_block, block_now);
            } else block_now = 0;
            // the camera
            float y = std::atan2(way.x, way.z) / kDeg;
            // (not over a frame in which it was put somewhere, a teleport or a test's put: its view jumps with it,
            // and one such jump counted for more than a minute of turning: runs before2 to after2)
            const bool put = have_me && Len(Sub(me, me_was)) > 1.0f;
            me_was = me, have_me = true;
            if (have_yaw && dt > 1e-4 && !put) {
                float w = WrapDeg(y - yaw) / float(dt);
                cam_turned += std::fabs(w) * dt;
                cam_variation += std::fabs(w - rate);
                rate = w;
            } else rate = 0;
            yaw = y, have_yaw = true;
            int sign = p.rx > 4900 ? 1 : p.rx < -4900 ? -1 : 0;
            if (sign && !was_turning) cam_starts++;
            if (sign) {
                if (cam_sign && sign != cam_sign && now - cam_sign_at < 0.6) cam_reversals++;
                cam_sign = sign, cam_sign_at = now;
            }
            was_turning = sign != 0;
        }
        if (active + resting >= 10.0) Line("10 s");
    }
} g_numbers;

// ---- tests: S2_BOT_CAL=1: instead of playing, it measures how Player 2 answers his sticks, and writes it down
// twenty times a second ("cal:" lines): the left stick forward at strengths around where the walk begins and where
// it becomes a run, then full over at angles away from straight ahead (how fast he goes sideways and backward),
// then the right stick (how fast the view turns, and how soon), up and down. Between the walks it goes back to
// where it began, so that it stays on the same ground.
struct CalStep {
    // 'r' rest, 'o' this is home, 'h' back home, 'f' left stick forward, 'd' left stick full at an angle, 'e' the same
    // at a walk, 'x' 'y' right stick; 's' the left stick full while its angle goes from `from` to `value`, 't' the same
    // at a walk; 'j' full at an angle for half a second, then a jump
    char kind;
    float value, seconds, from = 0;
};
const CalStep kCal1[] = {
    {'r', 0, 3.0f}, {'f', 0.4f, 1.2f}, {'r', 0, 1.2f}, {'o', 0, 0.3f},
    {'f', 0.32f, 0.6f}, {'h', 0, 3}, {'f', 0.36f, 0.6f}, {'h', 0, 3}, {'f', 0.72f, 0.6f}, {'h', 0, 3}, {'f', 0.76f, 0.6f}, {'h', 0, 3},
    {'f', 0.80f, 0.6f}, {'h', 0, 3}, {'f', 0.84f, 0.6f}, {'h', 0, 3}, {'f', 1.0f, 0.6f}, {'h', 0, 3},
    {'d', -20, 0.6f}, {'h', 0, 3}, {'d', -35, 0.6f}, {'h', 0, 3}, {'d', -50, 0.6f}, {'h', 0, 3}, {'d', -65, 0.6f}, {'h', 0, 3},
    {'d', -80, 0.6f}, {'h', 0, 3}, {'d', -110, 0.6f}, {'h', 0, 3}, {'d', -135, 0.6f}, {'h', 0, 3}, {'d', -160, 0.6f}, {'h', 0, 3},
    {'e', -45, 0.6f}, {'h', 0, 3}, {'e', -90, 0.6f}, {'h', 0, 3}, {'e', 180, 0.6f}, {'h', 0, 3},
    {'x', 0.32f, 1.0f}, {'r', 0, 0.5f}, {'x', 0.35f, 1.5f}, {'r', 0, 0.7f}, {'x', 0.55f, 1.5f}, {'r', 0, 0.7f}, {'x', 1.0f, 1.5f}, {'r', 0, 0.7f},
    {'x', -1.0f, 0.3f}, {'r', 0, 0.7f}, {'x', -0.45f, 0.5f}, {'r', 0, 0.7f},
    {'y', 0.35f, 0.8f}, {'r', 0, 0.5f}, {'y', -0.35f, 0.8f}, {'r', 0, 0.5f}, {'y', 0.5f, 0.6f}, {'r', 0, 0.5f}, {'y', -0.5f, 0.6f}, {'r', 0, 0.5f},
    {'y', 1.0f, 1.2f}, {'r', 0, 0.5f}, {'y', -1.0f, 1.2f}, {'r', 0, 0.5f},
};
// S2_BOT_CAL=2: the left stick at angles to the view. Which way he goes at each angle (the run and the walk each have
// a forward way, a sideways way and a backward way of going, and his body swings round from one to the next), how
// fast, what a slow sweep of the angle through those changes costs, and how far a jump goes when the stick is not
// straight ahead of the view.
const CalStep kCal2[] = {
    {'r', 0, 3.0f}, {'f', 0.4f, 1.2f}, {'r', 0, 1.2f}, {'o', 0, 0.3f},
    {'d', -10, 0.9f}, {'h', 0, 3}, {'d', -25, 0.9f}, {'h', 0, 3}, {'d', -30, 0.9f}, {'h', 0, 3}, {'d', -40, 0.9f}, {'h', 0, 3}, {'d', -45, 0.9f}, {'h', 0, 3},
    {'d', -55, 0.9f}, {'h', 0, 3}, {'d', -95, 0.9f}, {'h', 0, 3}, {'d', -120, 0.9f}, {'h', 0, 3}, {'d', -145, 0.9f}, {'h', 0, 3}, {'d', -170, 0.9f}, {'h', 0, 3},
    {'e', -15, 0.9f}, {'h', 0, 3}, {'e', -30, 0.9f}, {'h', 0, 3}, {'e', -55, 0.9f}, {'h', 0, 3}, {'e', -65, 0.9f}, {'h', 0, 3}, {'e', -75, 0.9f}, {'h', 0, 3},
    {'e', -105, 0.9f}, {'h', 0, 3}, {'e', -120, 0.9f}, {'h', 0, 3}, {'e', -135, 0.9f}, {'h', 0, 3}, {'e', -150, 0.9f}, {'h', 0, 3}, {'e', -165, 0.9f}, {'h', 0, 3},
    {'s', -60, 1.2f, -20}, {'h', 0, 4}, {'s', -20, 1.2f, -60}, {'h', 0, 4}, {'t', -100, 3.0f, 0}, {'h', 0, 4}, {'t', 0, 3.0f, -100}, {'h', 0, 4},
    {'j', 0, 1.7f}, {'h', 0, 4}, {'j', -10, 1.7f}, {'h', 0, 4}, {'j', -20, 1.7f}, {'h', 0, 4}, {'j', -30, 1.7f}, {'h', 0, 4}, {'j', 0, 1.7f}, {'h', 0, 4},
};
struct Cal {
    int step = -1;
    double step_at = 0, sample_at = 0;
    V3 from, home;
    float yaw_from = 0, yaw_last = 0, turned = 0;
} g_cal;
bool Calibrate(input::Pad& p, double now, V3 me, V3 way, V3 right, V3 fwd, uint32_t body) {
    static const int which = std::getenv("S2_BOT_CAL") ? std::max(1, std::atoi(std::getenv("S2_BOT_CAL"))) : 0;
    if (!which) return false;
    Cal& c = g_cal;
    const CalStep* const kCal = which >= 2 ? kCal2 : kCal1;
    const int steps = which >= 2 ? int(sizeof kCal2 / sizeof kCal2[0]) : int(sizeof kCal1 / sizeof kCal1[0]);
    if (c.step >= steps) return true;  // (done: it stands)
    float yaw = std::atan2(way.x, way.z) / kDeg;
    bool home = c.step >= 0 && kCal[c.step].kind == 'h' && Flat(Sub(c.home, me)) < 0.25f && now - c.step_at > 0.3;
    if (c.step < 0 || now - c.step_at >= kCal[c.step].seconds || home) {
        c.step++;
        c.step_at = now, c.sample_at = now, c.from = me, c.yaw_from = c.yaw_last = yaw, c.turned = 0;
        if (c.step >= steps) {
            LOGI("cal: done");
            return true;
        }
        if (kCal[c.step].kind == 'o') c.home = me;
        if (kCal[c.step].kind != 'h') LOGI("cal: step %d: %c %.2f for %.1f s", c.step, kCal[c.step].kind, kCal[c.step].value, kCal[c.step].seconds);
    }
    const CalStep& s = kCal[c.step];
    int16_t v = int16_t(s.value * 32767.0f);
    if (s.kind == 'x') p.rx = v;
    if (s.kind == 'y') p.ry = v;
    if (s.kind == 'f') p.ly = v;
    float angle = s.value;
    if (s.kind == 's' || s.kind == 't') angle = s.from + (s.value - s.from) * std::clamp(float((now - c.step_at) / s.seconds), 0.0f, 1.0f);
    if (s.kind == 'd' || s.kind == 'e' || s.kind == 's' || s.kind == 't' || s.kind == 'j') {
        float m = s.kind == 'e' || s.kind == 't' ? 0.6f * 32767.0f : 32767.0f;
        p.lx = int16_t(std::sin(angle * kDeg) * m), p.ly = int16_t(std::cos(angle * kDeg) * m);
    }
    if (s.kind == 'j' && now - c.step_at >= 0.5 && now - c.step_at < 0.65) p.analog[0] = 255;
    if (s.kind == 'h') {  // back to where it began, and there it waits half a second
        V3 d = Sub(c.home, me);
        float n = Flat(d);
        if (n > 0.2f && now - c.step_at > 0.5) {
            float m = (n > 2.0f ? 1.0f : 0.6f) * 32767.0f;
            p.lx = int16_t((d.x * right.x + d.z * right.z) / n * m), p.ly = int16_t((d.x * fwd.x + d.z * fwd.z) / n * m);
        }
        return true;
    }
    c.turned += WrapDeg(yaw - c.yaw_last);
    c.yaw_last = yaw;
    if (now >= c.sample_at) {
        c.sample_at += 0.05;
        V3 d = Sub(me, c.from), bk = Read3(body + kMatrix + 0x20);
        LOGI("cal: %d %c %.2f t %.3f turned %.2f pitch %.2f moved %.3f (%.3f %.3f %.3f) body faces %.1f view %.1f", c.step, s.kind, angle, now - c.step_at, c.turned,
             std::asin(std::clamp(way.y, -1.0f, 1.0f)) / kDeg, Flat(d), d.x, d.y, d.z, std::atan2(-bk.x, -bk.z) / kDeg, yaw);
    }
    return true;
}

// ---- following Player 1 ------------------------------------------------------------------------------------------

// What it knew of its place on the walked ground is forgotten (it was put somewhere).
void Lose(Follow& f) {
    f.next = f.from = -1, f.hop = false, f.doing = 0, f.door = -1, f.places.clear(), f.trouble_since = -1, f.stage = 0, f.have_dir = f.have_view = false;
    f.best_cost = kNoWay, f.have_push = false, f.no_hop_until = 0, f.thru = 0;
}

// The co-op teleport to Player 1 (coop.cpp BesideFirst: onto his own trail, a few steps behind him), no more often
// than every four seconds.
bool Teleport(const Scene& sc, const char* why) {
    Brain& b = g_brain;
    Follow& f = g_follow;
    if (sc.now - b.teleport_at < 4.0) return false;
    V3 d = Sub(sc.first, sc.me);
    LOGI("partner: %s at %.1f %.1f %.1f (%.1f m from Player 1, %.1f m up or down, %.1f m of way): teleports to him", why, sc.me.x, sc.me.y, sc.me.z, Len(d), d.y, f.gap);
    g_teleport2 = true;
    g_numbers.teleports++;
    b.teleport_at = sc.now;
    Lose(f);
    f.lost_since = f.far_since = -1, f.progress_at = sc.now, f.gait = 0;
    return true;
}

// A frame in which it does something else than follow (a fight, a step away from a fire): when it follows again it
// finds its way from where it stands then (its own steps are kept all the while, OwnStep).
void NotFollowing(const Scene& sc) {
    Follow& f = g_follow;
    f.was = sc.me, f.have_was = true;
    f.next = f.from = -1, f.hop = false, f.gait = 0, f.doing = 0, f.door = -1, f.places.clear(), f.trouble_since = -1, f.stage = 0, f.progress_at = sc.now, f.thru = 0;
    f.best_cost = kNoWay, f.have_dir = f.have_view = false, f.lost_since = f.far_since = f.close_since = -1;
}

// Getting onto the spot Player 1 used a thing from, and asking the thing. A ladder, a ledge or a door says yes only
// from the right spot with the body turned the right way, and a body faces the way it walks. So: to a place 0.45 m
// behind the spot on the line he faced along, forward onto the spot, and if the thing still says no, on at a walk for
// up to half a metre; then all of it once more. The thing itself is asked every frame (coop.cpp SecondCouldUse: its
// method +0xAC, which the game asks when the button is pressed). True while it says yes: the partner stands still
// then, and the caller presses the button.
void SpotBegins(double now) {
    Follow& f = g_follow;
    f.spot_phase = 0, f.spot_tries = 0, f.spot_since = now, f.spot_yes = false, f.spot_said = -10, f.presses = 0, f.said_touch = false;
}
// `push`: a door or a switch. It is on Player 2's list only while he touches it (OnHisList), so while it says yes
// the partner walks on into it, the way Player 1 faced.
bool OnSpot(input::Pad& p, const Scene& sc, const Crumb& c, bool push = false) {
    Follow& f = g_follow;
    const double now = sc.now;
    const uint32_t thing = ByHandle(c.thing);
    const bool yes = thing && sc.ctx && SecondCouldUse(*sc.ctx, thing);
    const V3 bk = Read3(g_second_object + kMatrix + 0x20), body = FlatUnit({-bk.x, 0, -bk.z});
    const V3 to = Sub(c.at, sc.me);
    const float ahead = to.x * c.look.x + to.z * c.look.z;              // the spot is this far in front of it, along the way he faced
    const float aside = std::fabs(to.x * c.look.z - to.z * c.look.x);  // ... and it is this far off that line
    const float turned = std::acos(std::clamp(body.x * c.look.x + body.z * c.look.z, -1.0f, 1.0f)) / kDeg;  // its body, degrees off his facing
    Look(p, c.look, sc, kAimFoot, false);
    if (yes) {
        if (!f.spot_yes)
            LOGI("partner: the thing Player 1 used (class %08X at %.1f %.1f %.1f) says yes to it: it is at %.2f %.2f %.2f, %.2f m short of his spot, %.2f m off his line, its body %.0f "
                 "degrees off his facing (step %d, try %d)",
                 ClassOf(thing), ReadF(thing + kPosition), ReadF(thing + kPosition + 4), ReadF(thing + kPosition + 8), sc.me.x, sc.me.y, sc.me.z, ahead, aside, turned, f.spot_phase,
                 f.spot_tries + 1);
        f.spot_yes = true;
        if (push) {
            // On into it the way he faced, and along his very line: a door's leaf sits back in its frame. A hand's
            // breadth beside his line the partner pushed against the frame for five seconds; the door never touched
            // it, so it was never among the things it could use (run w6_uses). Beside his line: back onto it first.
            const V3 across = Sub(V3{to.x, 0, to.z}, Mul(c.look, ahead));  // from it to his line, at right angles
            if (aside > 0.06f && !OnHisList(c.thing)) Walk(p, Sub(FlatUnit(across), Mul(c.look, 0.35f)), kWalkStick, sc.right, sc.fwd);
            else Walk(p, c.look, kWalkStick, sc.right, sc.fwd);
        }
    } else if (f.spot_phase == 0) {
        const V3 tb = Sub(Sub(c.at, Mul(c.look, 0.45f)), sc.me);
        if ((ahead > 0.25f && aside < 0.10f) || Flat(tb) < 0.10f || now - f.spot_since > 2.0) f.spot_phase = 1, f.spot_since = now;
        else Walk(p, tb, kWalkStick, sc.right, sc.fwd);
    } else if (f.spot_phase == 1) {
        if (ahead > 0.03f && now - f.spot_since < 1.5) Walk(p, aside > 0.08f ? to : c.look, kWalkStick, sc.right, sc.fwd);
        else f.spot_phase = 2, f.spot_since = now;
    } else {
        if (now - f.spot_since < 0.25) {
            // (a moment on the spot)
        } else if (ahead > (push ? -1.0f : -0.5f) && now - f.spot_since < 1.5) {
            Walk(p, c.look, kWalkStick, sc.right, sc.fwd);
        } else {
            f.spot_phase = 0, f.spot_since = now, f.spot_tries++;
        }
    }
    static const bool trace = std::getenv("S2_BOT_TRACE") != nullptr;
    if (now - f.spot_said > (trace ? 0.1 : 1.0)) {
        f.spot_said = now;
        LOGI("partner: at a thing Player 1 used (class %08X, handle %04X): his spot %.2f %.2f %.2f, it is at %.2f %.2f %.2f: %.2f m short of it, %.2f m off his line, its body %.0f "
             "degrees off his facing; step %d, try %d; the thing says %s (it answers %u, and %u when it is what he looks at; 3 is no) and is %s his list; what Player 2 could use by his own word: %08X",
             thing ? ClassOf(thing) : 0, c.thing, c.at.x, c.at.y, c.at.z, sc.me.x, sc.me.y, sc.me.z, ahead, aside, turned, f.spot_phase, f.spot_tries + 1,
             yes ? "yes" : thing ? "no" : "nothing (it is gone)", g_could_use[0], g_could_use[1], OnHisList(c.thing) ? "on" : "not on", ClassNamed(g_second, 0x340));
    }
    return yes;
}

// Under this angle off straight ahead of his view (degrees) the left stick, pushed `stick` far, does not steer: each
// of its axes has a dead zone of its own, and the sideways part of a push that falls inside it is thrown away. 17.5
// degrees at a run, 30 at a walk ("What the sticks do" at the top of this file).
constexpr float kAxisDead = 0.30f;
float DeadCone(float stick) { return std::asin(std::min(1.0f, kAxisDead / std::max(stick, kAxisDead))) / kDeg; }

// tests: S2_TEST_RUNUP_AS_BEFORE=1: a run at a jump of his as it was before the three rules of FollowStep's "a run at
// a jump of his" (no wait for where his jump went, the run ended by its stride or 4.5 s only, and its stride judged
// by where his jump went).
bool RunUpAsBefore() {
    static const bool v = std::getenv("S2_TEST_RUNUP_AS_BEFORE") != nullptr;
    return v;
}

// What the left stick did in the frames before the jump button makes the jump: not the body's speed. Seen in the
// frame record (the jump along the corridor of the owner's building route, the partner put beside Player 1 in the
// middle of it; the stick's own numbers are in the trace line):
//  - held forward at a run in those frames: the running jump. The body goes 5 to 6 m/s through the tenth of a
//    second the jump winds up in and flies 4 m and more in 0.77 s. Out of a run (run r2_start, 44.2 s), and just
//    the same from a standstill: in run r4_stickback it stood, the stick was held forward for five frames in which
//    it moved two centimetres, and the jump went 4.2 m; in run r4_putrun 4.1 m at 0.3 m/s;
//  - at rest: the jump from a standstill. The body stops dead in the jump's first frame, even out of a run at
//    5.8 m/s, and goes 3 m/s with the stick pushed from the button on: 2.4 m in 0.83 s (run r2_runup_b from a
//    stand; run r2_madejump_before_d out of a run, two frames after the stick was let go);
//  - pulled back: a hop that drifts at about 1 m/s and is down 0.7 m off after 0.73 s, whatever the stick does
//    from the button on. Runs r2_madejump_b and r2_madejump_d: it had come to rest 0.4 m past the place, walked
//    back to it (the stick pulled back, against its view) and pressed the button in the frame the stick went
//    forward: it flew backward. Run r1_runup: it ran through the place, the stick was pulled back for three frames
//    to bring it back, then it was "in its stride" at 3 m/s and pressed: 0.7 m. With three frames of rest between
//    the pull and the button the same walk back ended in the jump from a standstill (run r2_madejump). And with
//    the stick pulled back for three frames by a test just before the button (S2_TEST_BOT_STICK_BACK, the cases
//    `stickback_before`): the hop, three games of three.
// It is not the states a Player has for his first second (24 and 2), which were taken for the cause of the hop at
// first: r2_madejump_before_d jumped properly with them on, r2_madejump_b and _d jumped short without them.
// And how the body itself is moving when the stick goes forward counts as well. A step backward to the jump's place
// (a Player goes backward facing his view), then four to nine frames of the stick forward and the button, gave in
// batch w1: the full jump forward three times (w1_stickback_b, w1_viewoff, w1_viewoff_b: the button while it still
// went backward at 2 m/s), a jump of 2.4 m backward (w1_stickback: nine frames of the stick forward had just
// brought it to rest), and a hop of 0.9 m at a roof's edge, from where it walked on into the gap (w1_viewoff_c).
// From rest, with the stick at rest before, two, three, four and six frames of the stick forward gave the full jump
// eight times of eight (w1_frames2 to w1_frames6_b: 4.0 to 4.2 m in 0.77 s); one frame did not (w1_frames1 flew
// 2.5 m backward, w1_frames1_b 5.7 m). So the stick goes forward from rest only (Lately, and "what it does at a
// jump of his when it is not in its stride").
// So the stick's last frames are kept (Think), and the button of a jump goes down only when they are what the jump
// needs:
//  - a jump he made on the move, in its stride or from the place: the stick held along the jump's way in all of
//    them (StickHeld);
//  - a jump he made from a standstill: the stick at rest in all of them (StickRested).
// The frames: its last four, and all of the last 0.065 s of the game's time (S2_TEST_BOT_STICK_FRAMES=<n>: its last n).
// S2_TEST_JUMP_STICK_AS_BEFORE=1: as it was (the button whatever the stick did, and a run at a jump of his that it
// does not come to in its stride). S2_TEST_RUNUP_AS_BEFORE=1: as it was before that (RunUpAsBefore).
bool JumpStickAsBefore() {
    static const bool v = std::getenv("S2_TEST_JUMP_STICK_AS_BEFORE") != nullptr;
    return v;
}
bool OldJumps() { return JumpStickAsBefore() || RunUpAsBefore(); }
int StickFrames() {
    static const int n = std::getenv("S2_TEST_BOT_STICK_FRAMES") ? std::clamp(std::atoi(std::getenv("S2_TEST_BOT_STICK_FRAMES")), 1, 30) : 4;
    return n;
}
// (each of those frames, the newest first, until `each` says no)
template <class Each>
void LastSticks(const Follow& f, double now, Each each) {
    const int least = StickFrames();
    const double span = (least - 0.1) / 60.0;
    for (int i = 1; i <= 64; i++) {
        const Follow::Push& s = f.sticks[(f.sticks_at - i) & 63];
        if (now - s.t > 0.5 || (i > least && now - s.t > span)) break;
        if (!each(s)) break;
    }
}
// (pushed `least` far or more, within 60 degrees of `way`, in every one of them; and that many are on record)
bool StickHeld(const Follow& f, double now, V3 way, float least) {
    if (OldJumps()) return true;
    int n = 0;
    bool held = true;
    LastSticks(f, now, [&](const Follow::Push& s) {
        const float far = std::sqrt(s.x * s.x + s.z * s.z);
        held = far >= least && s.x * way.x + s.z * way.z >= 0.5f * far;
        n++;
        return held;
    });
    return held && n >= StickFrames();
}
// (at rest in every one of them)
bool StickRested(const Follow& f, double now) {
    if (OldJumps()) return true;
    bool rested = true;
    LastSticks(f, now, [&](const Follow::Push& s) {
        rested = s.x * s.x + s.z * s.z < 0.05f * 0.05f;
        return rested;
    });
    return rested;
}
// How it moved over its last `frames` frames, metres a second by the game's clock. (f.vel is smoothed over 0.15 s:
// it still says 2.5 m/s when the body has stood for a tenth of a second. A stop that went by it pulled the stick
// back for that long, and the body went backward at up to 3.6 m/s: runs w1_viewoff_b and w1_viewoff_c.)
V3 Lately(const Follow& f, double now, V3 me, int frames) {
    const Follow::Step& b = f.trail[(f.trail_at - 1 - frames) & 7];
    const double dt = now - b.t;
    if (dt < 1e-3 || dt > 0.25) return V3{};
    const V3 v = Mul(Sub(me, b.at), 1.0f / float(dt));
    return Len(v) > 30.0f ? V3{} : v;  // (not the frames after it was put somewhere)
}

// The way to run at a jump of his: along the line he ran along, with a pull back onto it from beside it (half a
// hand's breadth of pull for each hand's breadth beside it, seven degrees at most: where it is heading when it
// leaves the ground counts for more than a hand's breadth to the side).
V3 AtJump(const Crumb& j, V3 me) {
    const V3 rel = Sub(me, j.at), side{j.look.z, 0, -j.look.x};
    const float across = rel.x * side.x + rel.z * side.z;  // metres beside his line
    return FlatUnit(Sub(j.look, Mul(side, std::clamp(0.5f * across, -0.12f, 0.12f))));
}

// Where a jump of his went: from where he left the ground to where he came down, once that is known and more than a
// metre off. Not the way he was moving as he pressed the button: onto the crate of 03c he jumped out of a slow turn,
// 52 degrees off where he then flew, and from the first roof to the second he turned 13 degrees in the air.
V3 JumpWay(Id id, const Crumb& j) {
    if (id >= 0 && (id & 1) == 0) {
        if (const Crumb* l = Get(id + 2); l && !(l->what & kBreak)) {
            const V3 to = Sub(l->at, j.at);
            if (Flat(to) > 1.0f && Flat(to) < 7.0f) return FlatUnit(to);
        }
    }
    return j.look;
}

// A jump of his from a standstill that came down somewhere else: onto something beside him, or over something
// small. He stands against the thing's side, goes straight up, and the stick takes him over it once he is above its
// top (run fin3_b09a, 27.3 s: onto a thing 0.95 m high in 09a, down on it 0.54 m from where he stood, 3 m/s over it
// from the moment the stick was pushed). The speed kept with such a crumb is nothing, so the partner used to hop on
// the spot there, stay below and be "blocked" on its way to where he came down. Where he came down, if that is
// known and this is such a jump: the partner turns to that place, jumps, and pushes the stick from the moment it
// has risen clear until it is over the place.
//
// The stick has to wait. Pushed against the thing's side while the jump winds up (the 0.15 s between the button and
// leaving the ground), it ends the jump: the body makes a step of a centimetre against the side, and at the end of
// the wind-up the game sets "in the air" and the Landing state in the same frame, so it never rises (ten jumps of
// batches j1 and j2, all over after 0.30 s at the height they began at; run j3_t3_idle_only against run
// j3_t3_above, which differ in nothing but when the stick begins). How long the button is held, whether its view
// turns in the wind-up and whether it stood still or was still turning at the button make no difference (batch j2;
// in run j3_t3_above the Turn state is on through the whole wind-up and the jump is as Player 1's). Why the game
// ends such a jump was not looked for. So: no stick before it has left the ground, and where he came down higher
// than it stands, none before its feet are above that height. Only a place a metre and a half off or more that is
// not higher has the stick from the frame after the button: he cannot have got that far without it himself.
// (A jump that came down where it began is no jump of his way at all: HisStep.)
// S2_TEST_ONTO_AS_BEFORE=1: as it was, a hop on the spot. S2_TEST_ONTO_STICK_AT_ONCE=1: the stick from the frame
// after the button, as in the first try.
const Crumb* StandingJumpTo(Id id, const Crumb& j) {
    static const bool as_before = std::getenv("S2_TEST_ONTO_AS_BEFORE") != nullptr;
    if (as_before || id < 0 || (id & 1) != 0 || !(j.what & kJumped) || j.speed > 0.5f) return nullptr;
    const Crumb* l = Get(id + 2);
    if (!l || !(l->what & kLanded) || (l->what & kBreak)) return nullptr;
    const float flat = Flat(Sub(l->at, j.at));
    return flat > 0.3f && flat < 3.0f ? l : nullptr;
}

// In the air after a jump of his its view is turned to where he came down, and the stick is held straight ahead of
// it: a Player flies where his view points, and the owner turns in the air (from the first roof of 03c to the second
// his jump curves 13 degrees). Within a metre of the place the way to it swings round: the last way is kept.
V3 InAirWay(Follow& f, const Crumb* landing, V3 me, V3 otherwise) {
    if (landing) {
        const V3 to = Sub(landing->at, me);
        if (Flat(to) > 1.0f) f.jump_dir = FlatUnit(to);
    }
    return Flat(f.jump_dir) > 0.5f ? f.jump_dir : otherwise;
}

// tests: S2_TEST_BOT_VIEW_OFF=<n>,<degrees>: when its way comes within three metres of its n-th running jump of his
// (counted by the places it comes to), its view is turned that many degrees off its way for 0.7 s, while it goes on
// along its way with the stick: what a turn to an enemy a second before the jump leaves behind.
bool TestViewOff(Follow& f, V3 me, V3 u, V3& want) {
    static const char* v = std::getenv("S2_TEST_BOT_VIEW_OFF");
    static int n = 0, seen = 0;
    static float deg = 0;
    static Id last = -1;
    static double since = 0;
    static bool read = false;
    if (!v) return false;
    if (!read) read = true, std::sscanf(v, "%d,%f", &n, &deg);
    Id id = f.next;
    const Crumb* k = Get(id);
    float way = k ? Flat(Sub(k->at, me)) : 1e9f;
    for (int m = 0; k && m < 12 && way < 3.0f && !((k->what & kJumped) && k->speed > 2.2f); m++) {
        const Crumb* nx = Get(k->via);
        if (nx) way += Flat(Sub(nx->at, k->at)), id = k->via;
        k = nx;
    }
    if (!k || way >= 3.0f || !((k->what & kJumped) && k->speed > 2.2f)) return false;
    const double now = GameNow();
    if (id != last) {
        last = id, seen++, since = now;
        if (seen == n) LOGI("partner: test: its view is turned %.0f degrees off its way, %.1f m of way before its running jump %d (S2_TEST_BOT_VIEW_OFF)", deg, way, n);
    }
    if (seen != n || now - since > 0.7) return false;
    const float a = deg * kDeg, c = std::cos(a), sn = std::sin(a);
    want = V3{u.x * c - u.z * sn, 0, u.z * c + u.x * sn};
    return true;
}

void FollowStep(input::Pad& p, const Scene& sc) {
    Follow& f = g_follow;
    Walked& g = g_walked;
    Track& his = g.t[0];
    const V3 me = sc.me, first = sc.first;
    const double now = sc.now;
    if (now - f.follow_seen > 0.25) f.follow_from = now;  // (it fought, rested or was held until now)
    f.follow_seen = now;
    const uint32_t st2 = kernel::R32(g_second + 0xBC), hi2 = kernel::R32(g_second + 0xC0);
    const bool air2 = (st2 & 0x300) != 0, climbing2 = (st2 >> 26 & 1) != 0;
    const uint32_t use2 = ClassNamed(g_second, 0x33E), can2 = ClassNamed(g_second, 0x340);
    const V3 to_first = Sub(first, me);
    const float dist = Len(to_first);
    const bool same_floor = std::fabs(to_first.y) < 1.0f;
    const float end_gap = his.c.empty() ? 0.0f : Len(Sub(first, his.c.back().at));  // (from the end of his way to him: he is in the air, or on a ladder)
    const float v1 = g.speed;

    // What it eased its stick and its view toward is forgotten after a break in steering (a climb, a jump, a door, a
    // fight). Off the fire escape of 03c its first steps went where it had been heading before the climb, three
    // seconds earlier, and its view turned that way too: half a metre on it took the roof jump twelve degrees askew
    // and fell short (run w7_ladder).
    if (now - f.steered_at > 0.12) f.have_dir = f.have_view = false;
    f.note_go = f.note_view = V3{}, f.note_marks = 0;

    if (f.have_was && Len(Sub(me, f.was)) > 2.5f) Lose(f);  // (it was put somewhere: beside Player 1, or back after going down)
    // (a straight line over ground nobody has walked ended against something near here: not again from here for a while)
    const bool hops_ok = now >= f.no_hop_until || Flat(Sub(me, f.no_hop_at)) > 3.0f;
    if (f.have_was && sc.dt > 1e-4) {
        const V3 v = Mul(Sub(me, f.was), 1.0f / float(sc.dt));
        const float a = std::min(1.0f, float(sc.dt) / 0.15f);
        f.pace += (Flat(v) - f.pace) * a;
        f.vel = Len(v) > 30.0f ? V3{} : Add(f.vel, Mul(Sub(v, f.vel), a));  // (not the frame it was put somewhere)
    }
    f.was = me, f.have_was = true;
    f.trail[f.trail_at & 7].t = now, f.trail[f.trail_at & 7].at = me, f.trail_at++;
    // (It has just come down, from a jump or off an edge: exactly along his way for a moment. It seldom comes down on
    // his very line, and beside his line there can be what he walked round.)
    const bool landed = f.was_air && !air2;
    if (landed) f.strict_until = std::max(f.strict_until, now + 1.2);
    if (air2 && !f.was_air) f.air_since = now, f.air_from = me.y;
    f.was_air = air2;
    if (f.doing == 0 && climbing2) f.doing = kOnLadder, f.doing_since = now;  // (on a ladder, however it came there)
    Crumb* k = Get(f.next);
    if (!k || k->to_go >= kNoWay) f.next = f.from = -1, k = nullptr, f.hop = false;  // (the crumb is gone, or leads nowhere any more)

    // ---- a move of his that it is in the middle of
    if (f.doing == kInAir) {
        if (air2) f.flew = true;
        if (use2 == kLedgeClass) {
            f.doing = kOnLedge, f.doing_since = now;
            if (k && (k->what & kLedgeFoot) && Get(k->via)) f.from = f.next, f.next = k->via, k = Get(f.next);
            LOGI("partner: has hold of the ledge Player 1 took");
        } else if ((!air2 && now - f.doing_since > 0.3) || now - f.doing_since > 3.0) {
            f.doing = 0;
            LOGI("partner: the jump is over after %.2f s: %s; it is at %.1f %.1f %.1f, %.1f m from where it pressed the button (states %08X)", now - f.doing_since,
                 f.flew ? "it left the ground and came down" : "it never left the ground", me.x, me.y, me.z, Flat(Sub(me, f.took_off)), st2);
            if (k && k->at.y > me.y + 1.5f) {  // (it came down a floor below where his jump ended)
                LOGI("partner: missed the jump Player 1 made (it is at %.1f %.1f %.1f, he landed at %.1f %.1f %.1f)", me.x, me.y, me.z, k->at.x, k->at.y, k->at.z);
                Lose(f), k = nullptr;
            } else if (const Crumb* j = Get(f.from); j && k && (j->what & kJumped) && j->via == f.next && !(k->what & kBreak) && !f.onto && !OldJumps()) {
                // It came down short: on the level it left, and less than half of the way from his place to where
                // he came down (or behind his place: a jump that went backward). It goes back to his place and
                // takes the jump again, twice at most, and for ten seconds nothing else: where it stands, the map
                // would send it straight on to where he came down ("a straight line saves a long way round"), on
                // foot along the way he flew. It did that off a roof of 03c, into the gap between the roofs, after
                // a hop of 0.9 m, and was put beside him ten seconds later (run w1_viewoff_c). Whether the way he
                // flew can be walked it cannot know: along a corridor going back costs it a second for nothing.
                // S2_TEST_SHORT_AS_BEFORE=1: as it was. The cases `short` and `shortroof` bring such a jump about
                // (S2_TEST_BOT_SHORT_JUMP: a hop of 0.6 to 0.7 m backward). Played, batch w3: at the roof it was
                // on the far roof where he came down 1.1 to 1.6 s after the hop, three games of three; as it was,
                // it walked off the roof's edge into the gap and was put beside him 6.6 and 8.8 s later, two games
                // of two. Not played: a jump that comes down short ahead of the place (it has to turn round, go
                // back and turn again: the ten seconds are for that).
                static const bool short_as_before = std::getenv("S2_TEST_SHORT_AS_BEFORE") != nullptr;
                const float his_len = Flat(Sub(k->at, j->at));
                const V3 his_way = FlatUnit(Sub(k->at, j->at));
                const float got = (me.x - j->at.x) * his_way.x + (me.z - j->at.z) * his_way.z;
                if (his_len >= 2.0f && his_len <= 7.0f && got < 0.5f * his_len && std::fabs(me.y - j->at.y) < 0.6f && Flat(Sub(me, j->at)) < his_len + 1.0f) {
                    if (f.short_for != f.from) f.short_for = f.from, f.short_n = 0;
                    if (f.short_n < 2 && !short_as_before) {
                        f.short_n++, f.short_until = now + 10.0;
                        LOGI("partner: its jump came down short (%.1f m of the %.1f m his went; it is at %.1f %.1f %.1f, %.1f m from his place): it takes the jump again (%d)", got, his_len,
                             me.x, me.y, me.z, Flat(Sub(me, j->at)), f.short_n);
                        f.next = f.from, f.from = -1, k = Get(f.next), f.hop = false, f.progress_at = now;
                    } else {
                        LOGI("partner: its jump came down short (%.1f m of the %.1f m his went; it is at %.1f %.1f %.1f): it goes on as it is (%s)", got, his_len, me.x, me.y, me.z,
                             short_as_before ? "S2_TEST_SHORT_AS_BEFORE" : "it has taken this jump three times");
                    }
                }
            }
        } else {
            // (his landing, or the ledge he took hold of, has become known while it flies)
            if (!k) {
                const Crumb* j = Get(f.from);
                if (j && (j->what & kJumped) && Get(j->via)) f.next = j->via, k = Get(f.next);
            }
            // (its view to where he came down: InAirWay)
            const V3 go = InAirWay(f, k, me, to_first);
            // (A ledge he took after this jump is taken once it has come down: by the game's table of states,
            // 0x371220, a use, Interact 21, may not begin while Jump 8 or Fall 9 is on. Run u1: the ledge of 03c said
            // yes to a Player 1 in the air, and nothing began.)
            if (now - f.doing_since < 0.15) p.analog[0] = 255;  // (the button held as long as a thumb holds it)
            float stick = f.doing_stick;
            if (f.onto) {
                // (From a standstill to where he came down: the stick from the moment it has risen clear, of the
                // ground and of the height he came down at, until it is over that place: StandingJumpTo.)
                if (!f.onto_up && me.y > std::max(f.took_off.y, f.onto_at.y) + 0.02f) f.onto_up = true;
                const V3 left = Sub(f.onto_at, me);
                // (All the way to his place: a tenth of a metre short of it was the thing's edge, and it slid off to the
                // floor again, run j4_onto_full; 0.06 m short it stood, run j4_onto. A frame's step in the air is 0.05 m.)
                if (!f.onto_up || left.x * f.jump_dir.x + left.z * f.jump_dir.z < 0.025f) stick = 0;
            }
            Walk(p, sc.fwd, stick, sc.right, sc.fwd);
            Look(p, go, sc, kAimLine, false);
            Say("jumps as Player 1 jumped");
            return;
        }
    }
    if (f.doing == kOnLadder) {
        bool on = use2 == kLadderClass || climbing2;
        if ((!on && now - f.doing_since > 0.6) || now - f.doing_since > 20.0) {
            f.doing = 0;
            f.trouble_since = -1, f.stage = 0, f.places.clear(), f.best_cost = kNoWay, f.progress_at = now;  // (it has got on: what held it up at the foot is behind it)
            LOGI("partner: is off the ladder at %.1f %.1f %.1f, %.1f s after it took it", me.x, me.y, me.z, now - f.doing_since);
        } else {
            if (climbing2) p.ly = (k ? k->at.y : first.y) > me.y ? 32767 : -32767;
            // S2_BOT_TEST_LADDER_TELEPORT=1 (tests): the co-op teleport once, from the middle of the first ladder it
            // climbs (what the ladder makes of a Player 2 who was put elsewhere while he was on it: coop.cpp "off the
            // thing he is using")
            static const bool test = std::getenv("S2_BOT_TEST_LADDER_TELEPORT") != nullptr;
            static bool tested = false;
            if (test && !tested && climbing2 && now - f.doing_since > 2.0) {
                tested = true;
                LOGR("test: the partner teleports to Player 1 from the middle of the ladder (it is at %.1f %.1f %.1f)", me.x, me.y, me.z);
                g_brain.teleport_at = -10;
                Teleport(sc, "is told by the test to leave the ladder");
                return;
            }
            Say("climbs a ladder as Player 1 did");
            return;
        }
    }
    if (f.doing == kOnLedge) {
        bool on = use2 == kLedgeClass || air2;
        if ((!on && now - f.doing_since > 0.4) || now - f.doing_since > 6.0) {
            f.doing = 0;
            f.trouble_since = -1, f.stage = 0, f.places.clear(), f.best_cost = kNoWay, f.progress_at = now;
        } else {
            Say("climbs a ledge as Player 1 did");
            return;
        }
    }

    // (it is on its way back to a jump that came down short, to take it again: nothing else for now)
    const bool again = k && f.next == f.short_for && now < f.short_until;
    // ---- it is not where its way goes any more (pushed away, a step aside): where it stands decides anew
    if (k && !f.hop && !air2 && f.doing == 0 && !again) {
        const Crumb* fr = Get(f.from);
        const bool far_by_nature = fr && (fr->what & (kDoIt | kDropped)) != 0;  // (a jump, a drop, a ladder: the far end of such a stretch)
        const bool near = Flat(Sub(k->at, me)) < 1.3f || (fr && FromStretch(me, fr->at, k->at) < 1.3f);
        // A climb of his that it began and did not finish: it stands at the foot again, and its way goes on from the
        // other end. (The game saves a checkpoint as Player 1 steps off the fire escape of 03c; Player 2 is taken
        // out of the world for every save and came back under the ladder he had just taken. With its way going on
        // from the top, straight above, it pushed against the wall under the ladder for ten seconds and teleported:
        // runs v1_streets_nf_tr and w1_ladder.) From the foot again, twice; then the teleport.
        const bool climb = fr && (fr->what & (kLadderFoot | kLedgeFoot)) != 0;
        if (climb && std::fabs(k->at.y - me.y) > 1.2f && std::fabs(fr->at.y - me.y) < 1.0f && Flat(Sub(fr->at, me)) < 4.0f) {
            const bool ladder = (fr->what & kLadderFoot) != 0;
            if (f.again_for != f.from) f.again_for = f.from, f.again = 0;
            if (++f.again > 2) {
                f.again_for = -1;
                LOGI("partner: has begun the %s Player 1 took three times and is at its foot again", ladder ? "ladder" : "ledge");
                if (Teleport(sc, ladder ? "does not get up the ladder Player 1 climbed" : "does not get up the ledge Player 1 took")) return;
                f.next = f.from = -1, k = nullptr;
            } else {
                LOGI("partner: is at the foot of the %s Player 1 took and has not climbed it (it is at %.1f %.1f %.1f, he took it at %.1f %.1f %.1f and went on at %.1f %.1f %.1f): takes it again (%d)",
                     ladder ? "ladder" : "ledge", me.x, me.y, me.z, fr->at.x, fr->at.y, fr->at.z, k->at.x, k->at.y, k->at.z, f.again);
                f.next = f.from, f.from = -1, k = Get(f.next);
            }
        } else if (!near || (!far_by_nature && std::fabs(k->at.y - me.y) > 1.6f)) {
            f.next = f.from = -1, k = nullptr;
        }
    }
    // ---- the walked ground it stands on, or a shorter way than the one it is on (he came back past it, his way
    // crossed itself ahead, a straight line saves a long way round)
    if (!air2 && f.doing == 0 && !again) {
        float cost = kNoWay;
        bool hop = false;
        const Id e = Entry(me, hops_ok, cost, hop);
        const float mine = k ? (f.hop ? 4.0f : 1.0f) * Len(Sub(k->at, me)) + k->to_go : kNoWay;
        if (e >= 0 && e != f.next && cost < mine - (hop ? 3.0f : 1.0f)) {
            // A trouble it is in goes on over this. Its own steps of getting unstuck take it off its stretch of his
            // way (the step back is 1.2 m at a run, and "near", above, is 1.3 m): it then comes onto the walked
            // ground anew, a little further back, and that was "a new way" and the end of the trouble, the moment
            // before the teleport was due. It set off, was blocked by the same thing and began the round of
            // steps anew, for as long as Player 1 ran on: 15 s and 17 s at one place in runs pk2_slide_before and
            // pk2_pocket_before, and never the teleport. Whether it has got on is asked further down ("it gets
            // on again"), by the place it was steering at when the trouble began: a way that is really shorter
            // ends the trouble there once it has gone half a metre of it.
            const bool keeps = f.trouble_since >= 0 && f.stage >= 1 && !StuckAsBefore();
            if (f.trouble_since >= 0 && f.stage >= 1)
                LOGI("partner: comes onto the walked ground anew at %.1f %.1f %.1f while it is getting unstuck (step %d, %.1f m from where that began): %s", me.x, me.y, me.z, f.stage,
                     Len(Sub(me, f.trouble_at)), keeps ? "that goes on" : "that is over");
            f.from = -1, f.next = e, k = Get(e), f.hop = hop;
            f.places.clear(), f.best_cost = kNoWay, f.progress_at = now;
            if (!keeps) f.trouble_since = -1, f.stage = 0;
        }
    }
    // ---- the crumbs it has reached or passed
    bool at_foot = false, in_stride = false;
    float view_off = 0, head_off = 0;  // at a running jump of his: degrees its view, and the way it is moving, are off where his jump went
    while (k && !air2) {
        const float d = Flat(Sub(k->at, me)), dy = std::fabs(k->at.y - me.y);
        Crumb* nx = Get(k->via);
        const bool leads = (f.next & 1) == 0 && k->via == f.next + 2;  // its way goes on from here as he walked it
        // The end of his way, and he jumped from it: he is in the air now, and it jumps after him. (It used to wait
        // for him to come down: three metres behind a running Player 1 it reached the place first, ran past it,
        // turned back and jumped crooked, onto something beside his line: run c2_streets_clean.)
        const bool his_end = (f.next & 1) == 0 && (f.next >> 1) == his.End() - 1 && (k->what & kJumped) != 0;
        if ((leads && (k->what & kDoIt)) || his_end) {  // (what he did here is done here: never passed by)
            at_foot = d < 0.35f && dy < 1.0f;
            if ((k->what & kJumped) && dy < 1.0f) {
                // A jump of his is taken from where he took it, not from a step before it. A jump is as long as it is
                // (in the air a Player goes his 5.5 m/s whatever he came at: about 4.1 m on the level), and he may
                // have needed all of it: from the top of the fire escape of 03c to the next roof it is 4.2 m, the
                // partner pressed a third of a metre early, came down against the roof's edge and fell to the street
                // (run w6_ladder; in w5 it scraped over). The button goes down a little before his place: the jump
                // begins a frame or two after it, and that is further at a run than at a walk.
                const V3 rel = Sub(me, k->at);
                const float along = rel.x * k->look.x + rel.z * k->look.z, aside = std::fabs(rel.x * k->look.z - rel.z * k->look.x);
                const float mine = f.vel.x * k->look.x + f.vel.z * k->look.z;  // how fast it goes his way
                // (... and how it is heading against where his jump went: JumpWay)
                const V3 line = JumpWay(f.next, *k);
                const float toward = f.vel.x * line.x + f.vel.z * line.z, skew = std::fabs(f.vel.x * line.z - f.vel.z * line.x);
                const float lead = 0.03f + 1.8f * std::max(0.0f, mine) * float(sc.dt);
                at_foot = along > -lead && along < 0.45f && aside < 0.35f;
                if (k->speed > 2.2f) {
                    // A running jump is taken in its stride: as it runs through the place within 0.4 m to either
                    // side, at three quarters of his speed or more, and heading within twenty degrees of where his
                    // jump went. (In the air its view turns it the rest of the way, InAirWay: in runs w8 and w9 it
                    // left the first roof of 03c along his run, 13 degrees off where he came down, and came down
                    // within a hand's breadth of his place each time.)
                    const bool runs_at_it = aside < 0.4f && mine > 0.75f * k->speed && toward > 0 && skew < 0.36f * toward;  // it runs at the place as he did
                    // ... and its view is with it, within 23 degrees of where his jump went. A Player flies where
                    // his view points, and the 13 degrees its view turns in the air are not 40. (Three jumps from
                    // roof to roof of 03c missed, runs z1_streets, z2_streets and fin3_streets: each time it had
                    // turned to an enemy a second before and went on along its way with the stick while its view
                    // was still coming round, states 00000422. In fin3_streets it left the roof with its view 42
                    // degrees off, flew a curve to the wrong side first and came down on the far roof's edge, 0.7 m
                    // beside his line.) With its view off it is at the place and not in its stride: it takes the
                    // jump from the place, its view turned to where the jump went first (below). Played with its
                    // view turned 45 degrees off on the last metres before the second roof jump (the cases
                    // `viewoff` and `viewoff_before`, S2_TEST_BOT_VIEW_OFF): as it was, down on the far roof's
                    // edge 3.4 m out after 0.62 s (run j2_viewoff_before); from the place, down where he came
                    // down, 4.0 m out, four games of four (runs w2_viewoff to w2_viewoff_d).
                    // S2_TEST_STRIDE_AS_BEFORE=1: as it was.
                    static const bool stride_as_before = std::getenv("S2_TEST_STRIDE_AS_BEFORE") != nullptr;
                    const bool view_with_it = stride_as_before || sc.fwd.x * line.x + sc.fwd.z * line.z > 0.92f;
                    // (tests, OldJumps:) A run it takes at the jump (kRunUp, below) is in its stride by the place and its speed alone.
                    // That run goes along the line he ran along, with a pull back onto it of up to seven degrees
                    // (AtJump), and the owner turns in the air: on his own two routes his running jumps went 0, 1, 7,
                    // 17, 18, 22 and 24 degrees off the way he ran at them. So a run that is begun because his run led
                    // the way his jump went within twenty degrees can come to the place 27 degrees off it, and the
                    // twenty of `runs_at_it` would let it run on past the place without a jump: off a roof, at a roof
                    // jump. Whether his run led the way his jump went is asked when the run is begun and in every
                    // frame of it (below), and not a second time here.
                    const bool ran_at_it = !RunUpAsBefore() && f.doing == kRunUp && f.spot_phase == 1 && aside < 0.4f && mine > 0.75f * k->speed;
                    // ... and with the stick held that way in its last frames: let go or pulled back just before the
                    // button, it is another jump (StickHeld). Then it is at the place and not in its stride, and
                    // takes the jump from the place.
                    const bool held = StickHeld(f, now, ran_at_it ? k->look : line, 0.8f);
                    const bool his_way = ((runs_at_it && view_with_it) || ran_at_it) && held;
                    view_off = std::acos(std::clamp(sc.fwd.x * line.x + sc.fwd.z * line.z, -1.0f, 1.0f)) / kDeg;
                    head_off = std::fabs(std::atan2(skew, toward)) / kDeg;
                    in_stride = his_way && along > -lead && along < 0.6f;
                    // (Running at it as he did and not there yet: the jump waits for its stride. Run c3_streets_clean:
                    // a third of a metre before the place it was "at the place and not in its stride", began a run at
                    // the jump, and the one frame of stick backward before the stride came made two jumps go backward:
                    // the stick's last frames, StickHeld.)
                    // (Running at it and not in its stride, its view elsewhere or its stick not held: it is "at the
                    // place" as far before it as a running body goes on once its stick is let go. That is three
                    // frames at its speed, 0.28 m out of a run, and then it stands, from one frame to the next: run
                    // w2_viewoff, 5.15 m/s at 34.940 s and 0.00 at 34.958. With the stick pulled back instead it
                    // goes on for 0.6 to 0.8 m, losing half a metre a second each frame, and then backward: runs
                    // w1_viewoff_b and _c. So it comes to rest just before the place and not past it, where a roof
                    // may end.)
                    const float brake = OldJumps() || mine <= 0 ? 0.0f : 0.05f * mine;
                    at_foot = in_stride || (at_foot && !(his_way && along <= -lead)) || (runs_at_it && !(view_with_it && held) && along > -(lead + brake) && along < 0.6f);
                }
            }
            break;
        }
        bool reached = d < 0.45f && dy < 1.2f, passed = false;
        if (!reached && nx && !f.hop) {
            float along = 0, side = FromStretch(me, k->at, nx->at, &along);
            passed = along > 0 && side < 0.9f && (dy < 1.5f || (leads && (k->what & kDropped)));
        }
        if ((!reached && !passed) || !nx) break;
        f.from = f.next, f.next = k->via, k = nx, f.hop = false;
    }
    // (In the middle of taking a jump of his from the place, below: it stays at it, also a step outside the place.)
    if (k && !air2 && (k->what & kJumped) && f.at_jump == f.next && now - f.at_jump_seen < 0.1 && Flat(Sub(k->at, me)) < 1.5f && std::fabs(k->at.y - me.y) < 1.0f) at_foot = true;
    float d_goal = k ? Len(Sub(k->at, me)) : dist;
    float gap = k ? d_goal + k->to_go + end_gap : dist;  // metres of way to Player 1
    f.gap = gap;
    f.note_marks |= (at_foot ? 1 : 0) | (in_stride ? 2 : 0);

    // ---- what he did here
    if (f.doing == kRunUp) {
        // (Tests only, since the jump from the place: OldJumps. A body that stands with its stick held forward makes
        // the same jump as one that runs: "What it does at a jump of his when it is not in its stride", below.)
        // A run at a jump of his: back to where the run begins, the view along his way (a Player runs his fastest
        // only straight ahead of his view), and then at the place as he ran at it. The jump itself is taken in its
        // stride, below.
        // (In its stride ends the run-up only once it runs at the place. While it still walked back to where the
        // run begins, one frame "in its stride" let the jump go with the stick pulled back: onto the crate of 03c it
        // jumped backward, run w9_uses.)
        //
        // The run is given up, and the jump is taken from the place itself (below: its view turned to where his jump
        // went; `ran_up_for` keeps it from a second run), when
        //  - where his jump went has become known since the run was begun, and he did not run that way: it was begun
        //    while he was still in the air, on the way he ran (JumpWay), and he turned in the air;
        //  - it has run past the place without coming into its stride (beside it, or too slowly);
        //  - it has taken 4.5 s.
        // As it was, only its stride and the 4.5 s ended it. In three of six games of the owner's building route the
        // partner was put beside him in the middle of his one jump there, a jump along a corridor in which he turns to
        // the left (24 degrees in his own session, 34 in run fin4_building_nf). It took a run at the jump along the
        // way he had run. He came down, his jump's way was now 34 degrees off its run, no stride could come, and it
        // ran through the place at 5.6 m/s and on: into the wall 3.5 m further in run fin4_building_nf, where it
        // stood until a Mainliner took it down, and along the corridor to its end in runs fin4_building_clean and
        // fin3_building_nf, for the rest of the 4.5 s each time. S2_TEST_RUNUP_AS_BEFORE=1: as it was.
        const char* over = nullptr;
        float past = 0, turned = 0;
        if (k && (k->what & kJumped)) {
            const V3 rel = Sub(me, k->at), line = JumpWay(f.next, *k);
            const float with = k->look.x * line.x + k->look.z * line.z;
            past = rel.x * k->look.x + rel.z * k->look.z;
            turned = std::acos(std::clamp(with, -1.0f, 1.0f)) / kDeg;
            if (now - f.doing_since > 4.5) over = "it has taken 4.5 s";
            else if (RunUpAsBefore()) over = nullptr;
            else if (with <= 0.94f) over = "his jump went another way than he ran at it";
            else if (f.spot_phase == 1 && past > 0.6f) over = "it has run past the place";
            if (over)
                LOGI("partner: its run at a jump of Player 1's (%.1f %.1f %.1f) is given up after %.2f s: %s (it is %.2f m %s the place along his run; his jump went %.0f degrees off the way he ran): it jumps from the place",
                     k->at.x, k->at.y, k->at.z, now - f.doing_since, over, std::fabs(past), past > 0 ? "past" : "before", turned);
        }
        if (!k || !(k->what & kJumped) || over || (in_stride && f.spot_phase == 1)) {
            f.doing = 0;
        } else {
            const V3 u = k->look;
            if (f.spot_phase == 0) {
                const V3 to = Sub(f.run_from, me);
                Walk(p, to, Flat(to) > 1.0f ? kRunStick : kWalkStick, sc.right, sc.fwd);
                Look(p, u, sc, kAimFoot, false);
                if (Flat(to) < 0.3f || now - f.doing_since > 2.0) f.spot_phase = 1, f.spot_since = now;
            } else {
                // Its view first, to within eight degrees of the way he ran, and then straight ahead of its view: so
                // near straight ahead the stick does not steer (DeadCone), and it runs where its view points.
                const V3 at = AtJump(*k, me);
                Look(p, at, sc, kAimLine, false);
                if (sc.fwd.x * at.x + sc.fwd.z * at.z > 0.990f || now - f.spot_since > 1.2) Walk(p, sc.fwd, kRunStick, sc.right, sc.fwd);
            }
            Say("takes a run at a jump of Player 1's");
            return;
        }
    }
    if (at_foot && f.doing == 0) {
        if ((k->what & kJumped) && (st2 & 0x1000)) {
            // (a jump may not begin while he is landing from the one before, state 12: the table of states. Run u1:
            // "the jump is over: it never left the ground", twice in a row.)
            Say("lands, before its next jump");
            return;
        }
        if (k->what & kJumped) {
            // What it does at a jump of his when it is not in its stride. The jump is made by what the stick does in
            // the frames before the button and by how the body moves then (StickHeld), not by the body's speed: with
            // the run stick held forward for four frames a body that stood makes the same running jump as one that
            // came at a run (from a standstill 4.0 to 4.2 m in 0.77 s, runs r4_stickback, r4_putrun and w1_frames2
            // to w1_frames6_b; running, 4.0 to 4.2 m in 0.75 to 0.78 s). So it needs no run at the jump. One thing
            // after the other, and all of it at the place:
            //  - it lets go of its stick and comes to rest: a body whose stick is let go goes on for two to five
            //    frames and then stands, from one frame to the next (runs w2_viewoff, w3_viewoff, w3_viewoff_b: 0.18
            //    to 0.45 m at a run). (Not the stick pulled back: with that a running body went on for 0.6 to 0.8 m
            //    and then backward at up to 3.6 m/s, runs w1_viewoff_b and _c.) A body that runs at the place
            //    begins this three frames' way before it: `brake`, above;
            //  - it steps to the place, if it has come to rest more than a foot's length from it, lets go of the
            //    stick early enough to stand there, and comes to rest again;
            //  - it waits until he is down, a second at most, while he is still in the air: where his jump went is
            //    not known before, and its view has to point there (a jump of his at a walk is taken as it comes,
            //    its view to the way he went);
            //  - it turns its view to where his jump went: a Player jumps where his view points, and the way it
            //    came to the place need not be the way he flew. From a standstill onto something: to the place he
            //    came down at (StandingJumpTo: without it, a hop on the spot);
            //  - a jump he made on the move: it holds the stick he had forward for four frames, then the button. A
            //    jump he made from a standstill: the button.
            // "At rest": it has moved less than 0.3 m/s over its last three frames (Lately), and its stick has been
            // at rest for its last four. The stick goes forward from rest only: out of a step backward the same
            // frames of stick gave the full jump, a jump of 2.4 m backward, or a hop of 0.9 m at a roof's edge (runs
            // w1_stickback_b, w1_stickback and w1_viewoff_c: StickHeld has the list). Its own ways out: after three
            // seconds at the place it steps and rests no more, and a view that has not come nearer for half a second
            // is taken as it stands.
            // When it comes along the jump's way with the stick held forward and its view on it already, the
            // button goes down at once.
            // (Until this, a run at the jump: back along his way, then at the place as he ran at it, and the jump
            // in its stride. That run made nothing of the jump, and it had its own ways to fail: begun while he
            // was still in the air on the way he ran, it could not end in a jump when he came down elsewhere,
            // "a run at a jump of his" above. And with no run to take, a jump from the place with whatever the
            // stick had last done: 2.4 m, 4.1 m or a hop of 0.7 m by chance. S2_TEST_JUMP_STICK_AS_BEFORE=1 and
            // S2_TEST_RUNUP_AS_BEFORE=1: as it was.)
            const bool his_end = (f.next & 1) == 0 && (f.next >> 1) == his.End() - 1;
            // (from a standstill onto something: straight at the place he came down at, from where it stands)
            const Crumb* onto = StandingJumpTo(f.next, *k);
            if (onto && Flat(Sub(onto->at, me)) < 0.25f) onto = nullptr;
            const V3 line = onto ? FlatUnit(Sub(onto->at, me)) : JumpWay(f.next, *k);
            const float off = std::fabs(std::atan2(line.x * sc.right.x + line.z * sc.right.z, line.x * sc.fwd.x + line.z * sc.fwd.z)) / kDeg;
            const bool moving = k->speed > 0.5f;  // he was on the move when he jumped
            if (!in_stride && OldJumps()) {
                // (tests: as it was)
                if (his_end && !RunUpAsBefore() && (k->speed <= 0.5f || (k->speed > 2.2f && f.ran_up_for != f.next))) {
                    if (f.waits_for != f.next) {
                        f.waits_for = f.next, f.waits_since = now;
                        LOGI("partner: at a jump of Player 1's (%.1f %.1f %.1f, he went %.1f m/s) and not in its stride while he is still in the air: waits to see where his jump goes",
                             k->at.x, k->at.y, k->at.z, k->speed);
                    }
                    if (now - f.waits_since < 1.0) {
                        if (Flat(Sub(k->at, me)) > 0.3f) Walk(p, Sub(k->at, me), kWalkStick, sc.right, sc.fwd);
                        Look(p, k->look, sc, kAimLine, false);
                        f.have_dir = f.have_view = false, f.free_stick = f.hold = false;
                        Say("waits to see where Player 1's jump goes");
                        return;
                    }
                }
                // (a run at it only where his run led the way his jump went, within twenty degrees: else the run ends
                // as far off his jump's way as it began)
                const bool run_leads = k->look.x * line.x + k->look.z * line.z > 0.94f;
                if (f.ran_up_for != f.next && k->speed > 2.2f && run_leads) {
                    // It is at the place and not running at it as he did (it came slowly, or from another side): it
                    // takes the run he took, from the furthest of his steps before the jump that lies on his line.
                    f.ran_up_for = f.next;
                    const V3 u = k->look;
                    float best = 0;
                    for (int64_t n = (f.next >> 1) - 1, m = 0; his.Has(n) && m < 8; n--, m++) {
                        const Crumb& b = his.At(n);
                        if ((b.what & (kDoIt | kDropped | kLanded | kCrouched)) || std::fabs(b.at.y - k->at.y) > 0.3f) break;
                        const V3 rel = Sub(k->at, b.at);
                        const float behind = rel.x * u.x + rel.z * u.z, aside = std::fabs(rel.x * u.z - rel.z * u.x);
                        if (aside < 0.5f && behind > best) best = behind, f.run_from = b.at;
                        if (b.what & kBreak) break;
                    }
                    if (best >= 1.2f) {
                        f.doing = kRunUp, f.doing_since = now, f.spot_phase = 0;
                        LOGI("partner: at a jump of Player 1's (%.1f %.1f %.1f, he went %.1f m/s) and not in its stride (it goes %.1f m/s his way, heading %.0f degrees off where his jump went, its view %.0f degrees off): takes a run of %.1f m at it",
                             k->at.x, k->at.y, k->at.z, k->speed, f.vel.x * u.x + f.vel.z * u.z, head_off, view_off, best);
                        Walk(p, Sub(f.run_from, me), kRunStick, sc.right, sc.fwd);
                        return;
                    }
                }
                if (moving || onto) {
                    if (f.lined_for != f.next || now - f.lined_seen > 0.5) f.lined_for = f.next, f.lined_since = now;
                    f.lined_seen = now;
                    if (off > 8.0f && now - f.lined_since < 1.2) {
                        Look(p, line, sc, kAimLine, false);
                        f.have_dir = f.have_view = false, f.free_stick = f.hold = false;
                        Say("turns to where Player 1 jumped to");
                        return;
                    }
                }
            } else if (!in_stride && f.no_steps_for != f.next && f.stick_test_left == 0) {  // (not between the frames of a test's pull, below)
                if (f.waits_for != f.next && his_end && (!moving || k->speed > 2.2f)) {
                    f.waits_for = f.next, f.waits_since = now;
                    LOGI("partner: at a jump of Player 1's (%.1f %.1f %.1f, he went %.1f m/s) and not in its stride while he is still in the air: waits to see where his jump goes",
                         k->at.x, k->at.y, k->at.z, k->speed);
                }
                const bool waits = his_end && f.waits_for == f.next && now - f.waits_since < 1.0;
                const float push = k->speed > 2.2f ? kRunStick : kWalkStick;  // (the stick he had)
                const V3 lately = Lately(f, now, me, 3);
                const float went = Flat(lately);
                // (it comes along the jump's way with its stick held that way and its view on it: the button at once)
                const bool comes_right = moving && !waits && off <= 8.0f && lately.x * line.x + lately.z * line.z > 0.5f * went && StickHeld(f, now, line, 0.8f * push);
                const bool at_it = f.at_jump == f.next && now - f.at_jump_seen <= 0.1;
                if (at_it || !comes_right) {
                    const float from_it = Flat(Sub(k->at, me));
                    if (!at_it) {
                        f.at_jump = f.next, f.at_jump_since = now, f.steps_to = f.holds = false, f.lined_since = now;
                        LOGI("partner: at a jump of Player 1's (%.1f %.1f %.1f, he went %.1f m/s) and not in its stride (it is %.2f m from the place and goes %.1f m/s, its view %.0f degrees off where his jump went%s): takes it from the place",
                             k->at.x, k->at.y, k->at.z, k->speed, from_it, went, off, his_end ? "; he is still in the air" : "");
                    }
                    f.at_jump_seen = now;
                    f.have_dir = f.have_view = false, f.free_stick = f.hold = false;
                    const V3 view = waits ? k->look : line;
                    const bool calm = went < 0.3f && StickRested(f, now);
                    const bool hurry = now - f.at_jump_since > 3.0;
                    if (off < f.turn_last - 0.2f) f.turned_at = now;  // (its view is coming round)
                    f.turn_last = off;
                    bool ready = false;
                    if (f.holds) {
                        ready = StickHeld(f, now, line, 0.8f * push) || now - f.holds_since > 0.25;
                        if (!ready) {
                            Walk(p, sc.fwd, push, sc.right, sc.fwd);
                            Look(p, line, sc, kAimLine, false);
                            Say("holds its stick forward before its jump");
                        }
                    } else if (f.steps_to && !hurry) {
                        // (it lets go as far before the place as it will go on: three frames at its speed)
                        if (from_it < 0.12f + 0.05f * went) f.steps_to = false;
                        else Walk(p, Sub(k->at, me), kWalkStick, sc.right, sc.fwd);
                        Look(p, view, sc, kAimLine, false);
                        f.lined_since = now;
                        Say("steps to the place of Player 1's jump");
                    } else if (!calm && !hurry) {
                        Look(p, view, sc, kAimLine, false);
                        f.lined_since = now;
                        Say(went > 2.5f ? "stops at a jump of Player 1's" : moving ? "comes to rest before its jump" : "stands still before its jump");
                    } else if (from_it > 0.3f && !hurry) {
                        f.steps_to = true;
                        Walk(p, Sub(k->at, me), kWalkStick, sc.right, sc.fwd);
                        Look(p, view, sc, kAimLine, false);
                        f.lined_since = now;
                        Say("steps to the place of Player 1's jump");
                    } else if (waits) {
                        Look(p, view, sc, kAimLine, false);
                        f.lined_since = now;
                        Say("waits to see where Player 1's jump goes");
                    } else if ((moving || onto) && off > 8.0f && now - f.lined_since < 4.0 && now - std::max(f.turned_at, f.lined_since) < 0.5) {
                        // (for as long as its view is coming round, four seconds at most: it turns about 100 degrees
                        // a second, and back at the place after a jump that came down short it faces the other way.
                        // Until this, 1.2 s and then the jump as its view stood.)
                        Look(p, line, sc, kAimLine, false);
                        Say("turns to where Player 1 jumped to");
                    } else if (moving) {
                        f.holds = true, f.holds_since = now;
                        Walk(p, sc.fwd, push, sc.right, sc.fwd);
                        Look(p, line, sc, kAimLine, false);
                        Say("holds its stick forward before its jump");
                    } else {
                        ready = true;
                    }
                    if (!ready) return;
                    f.at_jump = -1;
                }
            }
            // tests: S2_TEST_BOT_STICK_BACK=<n>: before its n-th jump that is not in its stride, the stick is pulled
            // back (against the jump's way, at a walk) for three frames just as the button would go down: what a
            // walk back to the jump's place did in runs r2_madejump_b and r2_madejump_d, a hop of 0.7 m. After it
            // the partner comes to rest and holds its stick anew. With S2_TEST_BOT_SHORT_JUMP=<frames> as well it
            // may not: the pull lasts that many frames and the button follows it at once, for a jump that comes
            // down short (the cases `short` and `shortroof`).
            if (static const int nth = std::getenv("S2_TEST_BOT_STICK_BACK") ? std::atoi(std::getenv("S2_TEST_BOT_STICK_BACK")) : 0; nth > 0 && !in_stride) {
                static const int short_frames = std::getenv("S2_TEST_BOT_SHORT_JUMP") ? std::clamp(std::atoi(std::getenv("S2_TEST_BOT_SHORT_JUMP")), 1, 60) : 0;
                if (f.stick_test_for != f.next) {
                    f.stick_test_for = f.next;
                    if (++f.stick_test_n == nth) {
                        f.stick_test_left = short_frames ? short_frames : 3;
                        LOGI("partner: test: its jump %d that is not in its stride (at %.1f %.1f %.1f): the stick is pulled back for %d frames before the button (S2_TEST_BOT_STICK_BACK%s)", nth,
                             k->at.x, k->at.y, k->at.z, f.stick_test_left, short_frames ? ", and the button at once after it: S2_TEST_BOT_SHORT_JUMP" : "");
                    }
                }
                if (f.stick_test_left > 0) {
                    f.stick_test_left--;
                    f.at_jump = f.next, f.at_jump_seen = now, f.steps_to = f.holds = false;
                    if (short_frames) f.no_steps_for = f.next;
                    Walk(p, Mul(line, -1.0f), kWalkStick, sc.right, sc.fwd);
                    Look(p, line, sc, kAimLine, false);
                    f.have_dir = f.have_view = false, f.free_stick = f.hold = false;
                    Say("test: its stick is pulled back before its jump");
                    return;
                }
            }
            // (over a walk's 1.6: he was running, or getting there. From a standstill onto something: the walk's push
            // for a place within a metre and a half, which it flies to at 3 m/s, and the run's push for one further off.)
            f.doing = kInAir, f.doing_since = now, f.no_steps_for = -1;
            f.doing_stick = k->speed > 2.2f ? kRunStick : k->speed > 0.5f ? kWalkStick : onto ? (Flat(Sub(onto->at, me)) > 1.5f ? kRunStick : kWalkStick) : 0.0f;
            f.flew = false, f.took_off = me, f.jump_dir = line, f.ran_up_for = -1;
            f.onto = onto != nullptr;
            if (onto) {
                static const bool stick_at_once = std::getenv("S2_TEST_ONTO_STICK_AT_ONCE") != nullptr;
                f.onto_at = onto->at;
                f.onto_up = stick_at_once || (Flat(Sub(onto->at, me)) >= 1.5f && onto->at.y <= me.y + 0.3f);
                LOGI("partner: Player 1 jumped from a standstill here and came down at %.1f %.1f %.1f (%.2f m from it, %+.2f m up or down): it jumps there, the stick pushed %s until it is over that place",
                     onto->at.x, onto->at.y, onto->at.z, Flat(Sub(onto->at, me)), onto->at.y - me.y, f.onto_up ? "from the first" : "once it has risen clear");
            }
            LOGI("partner: jumps where Player 1 jumped (%.1f %.1f %.1f, he went %.1f m/s; it is %.2f m from there and goes %.1f m/s his way%s, states %08X, could use %08X)", k->at.x,
                 k->at.y, k->at.z, k->speed, Flat(Sub(k->at, me)), f.vel.x * k->look.x + f.vel.z * k->look.z, Get(k->via) ? "" : "; he is still in the air", st2, can2);
            f.from = f.next, f.next = k->via, k = Get(f.next);
            const V3 go = InAirWay(f, k, me, to_first);
            p.analog[0] = 255;
            Walk(p, sc.fwd, f.onto ? 0.0f : f.doing_stick, sc.right, sc.fwd);  // (to where he came down from a standstill: the stick in the air, StandingJumpTo)
            Look(p, go, sc, kAimLine, false);
            return;
        }
        f.doing = (k->what & kLadderFoot) ? kAtLadder : kAtLedge, f.doing_since = now;
        SpotBegins(now);
    }
    if (f.doing == kAtLadder || f.doing == kAtLedge) {
        const bool ladder = f.doing == kAtLadder;
        const uint32_t cls = ladder ? kLadderClass : kLedgeClass;
        if (!k || !(k->what & (ladder ? kLadderFoot : kLedgeFoot))) {
            f.doing = 0;
        } else if (use2 == cls || (ladder && climbing2)) {
            f.doing = ladder ? kOnLadder : kOnLedge, f.doing_since = now;
            if (Get(k->via)) f.from = f.next, f.next = k->via;
            LOGI("partner: %s", ladder ? "takes the ladder Player 1 climbed" : "takes the ledge Player 1 took");
            return;
        } else {
            // where he stood, facing as he faced; the button for a moment every 0.4 s while the thing says yes (as a
            // person presses it again when nothing happened)
            const bool yes = OnSpot(p, sc, *k);
            const bool listed = OnHisList(k->thing);
            if (yes && !listed && ladder && !f.said_touch) {
                // The ladder says yes and is not among the things he can use: it does not touch him, and the button
                // does nothing. (A ladder whose climber was taken out of the world in the middle of his climb stayed
                // marked "passed by", 0x400000 of its flags, and touched nobody again: coop.cpp "off the thing he
                // is using". Walking on into such a ladder did not help, run w3_ladder.) For the record:
                f.said_touch = true;
                const uint32_t thing = ByHandle(k->thing);
                LOGI("partner: the ladder says yes and is not among the things it can use (it does not touch it; the ladder's flags %08X)", thing ? kernel::R32(thing + 8) : 0);
            }
            if (yes && (listed || !ladder) && now - f.press_at > 0.4) {
                f.press_at = now, f.presses++;
                LOGI("partner: at the %s Player 1 took: presses the %s button (press %d; it is at %.2f %.2f %.2f; the thing answers %u and %u, 3 is no, and is %s its list)",
                     ladder ? "ladder" : "ledge", ladder ? "use" : "jump", f.presses, me.x, me.y, me.z, g_could_use[0], g_could_use[1], OnHisList(k->thing) ? "on" : "not on");
            }
            if (now - f.press_at < 0.12) p.analog[ladder ? 2 : 0] = 255;
            Say(ladder ? "at the foot of a ladder Player 1 climbed" : "at a ledge Player 1 took");
            if (f.spot_tries >= 2 || now - f.doing_since > 9.0) {
                LOGI("partner: the %s does not take it from where Player 1 took it (%s; what Player 2 could use by his own word: %08X)", ladder ? "ladder" : "ledge",
                     f.spot_yes ? "it said yes, and the button did nothing" : "it never said yes", can2);
                f.doing = 0, f.wait_until = now + 2.0;
                Teleport(sc, ladder ? "cannot get on the ladder Player 1 climbed" : "cannot get on the ledge Player 1 took");
            }
            return;
        }
    }
    // ---- a door he went through has closed in front of it: it opens it as he did. To where he stood, facing as he
    // faced, and on into the door at a walk (a door is on Player 2's list of what he can use only while he touches
    // it: OnHisList); the use button for a moment every 0.4 s while the door says yes and is on that list. It has
    // opened it when the game has it using a switch or a door (Player +0x33E), and goes on when that use is over.
    // (Until run c3 it stood still on a yes and pressed once: the door was not on the list in that frame, the game
    // never asked it, and the partner called the door open.)
    if (f.doing == kAtDoor) {
        Crumb* d = Get(f.door);
        const uint16_t offered = kernel::R16(g_second + 0x340);
        if (!d || now - f.doing_since > 16.0) {
            f.doing = 0;
        } else if (use2 == kSwitchClass) {  // (the game moves it, and the door)
            if (f.door_pressed < f.doing_since)
                LOGI("partner: opens the door Player 1 went through (press %d, %.1f s after it came to the door; it is at %.2f %.2f %.2f)", f.presses, now - f.doing_since, me.x, me.y, me.z);
            f.door_pressed = now;
            Say("opens a door Player 1 went through");
            return;
        } else if (f.door_pressed > f.doing_since) {  // (open: on along his way, from where he stood)
            f.doing = 0, f.from = -1, f.next = f.door, k = d, f.hop = false;
            // (It walked on into the door while it opened and stands past where he stood: on from his next place.
            // Back to where he stood was one frame of steering backward, and a quarter second to come out of it:
            // run w9_door.)
            if (Crumb* nx = Get(d->via)) {
                float along = 0;
                FromStretch(me, d->at, nx->at, &along);
                if (along > 0) f.from = f.door, f.next = d->via, k = nx;
            }
            f.strict_until = now + 4.0, f.trouble_since = -1, f.stage = 0, f.places.clear(), f.progress_at = now, f.best_cost = kNoWay;
            d_goal = Len(Sub(k->at, me)), gap = d_goal + k->to_go + end_gap, f.gap = gap;
        } else {
            // A door that is open or closing is left alone until it has shut. This kind of door swings shut by
            // itself about half a second after Player 1 has gone through (the game carries him to the doorway in
            // 1.6 s; the leaf is back 2.2 to 2.6 s after his press), its use is over a second or more after that
            // (until then the flags of its object have 8: DoorMoves), and it cannot finish shutting while somebody
            // pushes against it. The partner, a moment too late and blocked by the closing leaf, pushed at it for
            // 5.5 s before the door came to rest (run y2_uses); and a press before that the game took for a use
            // from the far side: it carried the partner back out through the door and shut it (run y1_uses; then
            // the teleport). So: back to half a metre behind where he opened it from, on his line, and there it
            // stands, facing the door, until the door is at rest. Then it opens it as he did.
            if (UseLocked(ByHandle(d->thing))) {
                // (It has been locked since he went through: a door that locks behind the player. Nobody opens it
                // from here, and the game's question to a locked door spends a key of Player 1's on it.)
                LOGI("partner: the door Player 1 went through is locked now (class %08X, handle %04X): it cannot open it", kSwitchClass, d->thing);
                f.doing = 0;
                if (!Teleport(sc, "is shut out by a door that was locked behind Player 1")) f.wait_until = now + 2.0;
                return;
            }
            if (DoorMoves(*d)) {
                if (!f.door_moved) {
                    f.door_moved = true;
                    const uint32_t o = ByHandle(d->thing);
                    LOGI("partner: the door Player 1 went through is open or closing (its flags %08X): it stands back from it until it has shut", o ? kernel::R32(o + 8) : 0);
                }
                const V3 back = Sub(Sub(d->at, Mul(d->look, 0.5f)), me);
                if (Flat(back) > (f.door_back ? 0.3f : 0.1f)) f.door_back = false, Walk(p, back, kWalkStick, sc.right, sc.fwd);
                else f.door_back = true;
                Look(p, d->look, sc, kAimFoot, false);
                f.door_rest = now;
                SpotBegins(now);  // (getting onto his spot begins when the door is at rest)
                Say("waits for a door Player 1 went through to shut");
                if (now - f.doing_since > 8.0) {
                    LOGI("partner: the door Player 1 went through does not come to rest (%.1f s; its place %.2f %.2f %.2f)", now - f.doing_since, me.x, me.y, me.z);
                    f.doing = 0;
                    if (!Teleport(sc, "a door Player 1 went through does not shut")) f.wait_until = now + 2.0;
                }
                return;
            }
            if (f.door_moved && !f.door_shut) {
                f.door_shut = true;
                LOGI("partner: the door Player 1 went through has shut (%.1f s after it came to the door): it opens it", now - f.doing_since);
            }
            const bool yes = OnSpot(p, sc, *d, true), listed = OnHisList(d->thing);
            if (yes && listed && now - f.press_at > 0.4) {
                f.press_at = now, f.presses++;
                LOGI("partner: at the door Player 1 went through: presses the use button (press %d; it is at %.2f %.2f %.2f, the door answers %u and %u, 3 is no)", f.presses, me.x, me.y,
                     me.z, g_could_use[0], g_could_use[1]);
            }
            if (const V3 rel = Sub(me, d->at); rel.x * d->look.x + rel.z * d->look.z > DoorBeyond(*d) + 0.6f && f.door_pressed < f.doing_since) {
                // (beyond the door itself: it stood open. Next frame: on along his way, as after a door it opened.)
                LOGI("partner: has walked through the door Player 1 went through, which stood open (%.1f s after it came to the door; it is at %.2f %.2f %.2f)", now - f.doing_since, me.x,
                     me.y, me.z);
                f.door_pressed = now;
            }
            if (now - f.press_at < 0.12) p.analog[2] = 255;
            Say("goes to a door Player 1 went through");
            if (f.spot_tries >= 2 || now - std::max(f.doing_since, f.door_rest) > 6.0) {
                LOGI("partner: the door does not open to it from where Player 1 opened it (%s; %d presses; what Player 2 could use by his own word: handle %04X, his door: %04X)",
                     f.spot_yes ? "it said yes" : "it never said yes", f.presses, offered, d->thing);
                f.doing = 0;
                // (shut out by a door he went through: to his side, however near he is)
                if (!Teleport(sc, "cannot open the door Player 1 went through")) f.wait_until = now + 2.0;
            }
            return;
        }
    }

    // ---- its way, crumb by crumb, for the next few metres
    struct Ahead {
        const Crumb* c;
        float s;     // metres of way from where it stands
        bool leads;  // the way goes on from this crumb as he walked it (what he did there is to be done)
    };
    Ahead path[48];
    int np = 0;
    if (k) {
        Id id = f.next;
        const Crumb* c = k;
        float s = d_goal;
        while (np < 48) {
            path[np++] = {c, s, (id & 1) == 0 && c->via == id + 2};
            const Crumb* nx = Get(c->via);
            if (!nx || s > 9.0f) break;
            s += Len(Sub(nx->at, c->at));
            id = c->via, c = nx;
        }
    }
    bool must_go = false, run_up = false, precise = false, careful = false;
    for (int i = 0; i < np && path[i].s <= 6.0f; i++) {
        const Ahead& a = path[i];
        if (!a.leads || !(a.c->what & (kDoIt | kDropped))) continue;
        // (A jump, a drop or a climb of his within the next six metres: it keeps nearer to his line on the way
        // there. As far beside his line as it is at the edge of a roof, so far beside his landing it comes down.)
        careful = true;
        if (a.s > 4.0f) break;
        // (he is on the far side of it: it does not stop in front of a jump, a drop or a ladder he has taken)
        if (a.s < 3.0f) must_go = true;
        if ((a.c->what & kJumped) && a.c->speed > 2.2f) run_up = true;
        if ((a.c->what & (kLadderFoot | kLedgeFoot)) && a.s < 1.5f) precise = true;
    }
    const bool unwalked = f.hop || !k;  // it is crossing ground nobody has walked (to a crumb, or with none in reach straight to him)
    const bool can_walk = k != nullptr || (same_floor && dist < 8.0f && hops_ok);

    // ---- stand, walk or run. It sets off at 3.4 m of way and stops 2.2 m behind him: not on and off at one
    // distance. The game has two speeds, so it walks when he walks and runs when he runs, and falls back to a walk
    // only when it comes too close.
    int gait = f.gait;
    if (!can_walk || now < f.wait_until) gait = 0;
    else if (gait == 0) {
        if (gap > 3.4f || (must_go && gap > 0.8f)) gait = (gap > 5.0f || v1 > 3.0f) ? 2 : 1;
    } else if (gait == 1) {
        if (gap < 2.2f && !must_go) gait = 0;
        else if (gap > 4.6f || (v1 > 3.0f && gap > 3.0f)) gait = 2;
    } else {
        if (gap < 2.0f && !must_go) gait = v1 > 1.0f ? 1 : 0;
        else if (gap < 3.0f && v1 < 3.0f && !must_go) gait = 1;
    }
    if (gait && run_up) gait = 2;        // (a jump he made at a run needs the run)
    if (gait == 2 && precise) gait = 1;  // (the last steps to a ladder's foot at a walk)

    // ---- through a door behind him. A door of this game is opened by a move of the game's own: it puts him in
    // front of the door, walks him into the doorway (1.6 s after his press) and lets him go there; the leaf swings
    // back 0.6 to 1.0 s later. And the doorway is a hand's breadth wider than a body: he goes through at the place
    // the game walked him to, and 0.1 m beside his line the partner stood against the frame (runs y2_uses and
    // y3_uses: at 242.85 where he went through at 242.93 to 242.96; in x1_uses it happened to come through at
    // 242.97). Its usual way, a straight line to a place of his a few metres on, rounds such a corner by more than
    // that. So, while the game walks him into a doorway (it has him using a switch or a door and has moved him
    // forward from where he pressed; a switch on a wall does not move him): to 0.8 m behind him, on the line he
    // faces along. When the game lets him go, where he stands is the doorway and the way he faces is the way
    // through; when he goes on, his first steps are. Then through behind him, steering at a point of that line
    // 0.6 m on from where it is, until it is a metre past the doorway. If the leaf is back first, it is blocked
    // like anywhere else, and the door routine above takes over.
    {
        const Crumb* u = Get(g.used_last);
        if (g.use_was == kSwitchClass && u) {
            const V3 on = Sub(first, u->at);
            if (on.x * u->look.x + on.z * u->look.z > 0.3f && Flat(on) < 2.5f && same_floor && dist < 6.0f && !air2) {
                if (f.thru != 1)
                    LOGI("partner: the game walks Player 1 into a doorway (he is at %.2f %.2f %.2f, it at %.2f %.2f %.2f): to 0.8 m behind him, on his line", first.x, first.y, first.z, me.x,
                         me.y, me.z);
                f.thru = 1, f.thru_at = first, f.thru_way = u->look, f.thru_since = now;
            }
        } else if (f.thru == 1) {
            // (the game has let him go: the doorway. The way he faces there, unless that is not the way he came in.)
            V3 way = g.look_was;
            if (u) {
                const V3 in = Sub(first, u->at);
                if (Flat(in) > 0.3f && (Flat(way) < 0.5f || way.x * in.x + way.z * in.z < 0.6f * Flat(in))) way = FlatUnit(in);
            }
            if (Flat(way) < 0.5f || now - f.thru_since > 0.5) {
                f.thru = 0;
            } else {
                f.thru = 2, f.thru_at = first, f.thru_way = FlatUnit(way), f.thru_since = now;
                LOGI("partner: the game has let Player 1 go in the doorway (at %.2f %.2f %.2f, facing %.2f %.2f): through it behind him, along his line (it is at %.2f %.2f %.2f)", first.x, first.y,
                     first.z, f.thru_way.x, f.thru_way.z, me.x, me.y, me.z);
            }
        }
        if (f.thru >= 2) {
            const V3 on = Sub(first, f.thru_at), rel = Sub(me, f.thru_at);
            const float along = rel.x * f.thru_way.x + rel.z * f.thru_way.z;
            if (f.thru == 2 && Flat(on) > 0.4f) {
                const V3 w = FlatUnit(on);
                const float same = w.x * f.thru_way.x + w.z * f.thru_way.z;
                if (same > 0.85f) f.thru_way = w;  // (his first steps on: the way through)
                f.thru = same > 0.5f ? 3 : 0;      // (he turned back out of it: nothing to go through)
                if (f.thru) LOGI("partner: Player 1 goes on through the doorway (the way %.2f %.2f): after him (it is at %.2f %.2f %.2f, %.2f m before the doorway)", f.thru_way.x, f.thru_way.z, me.x, me.y, me.z, -along);
            }
            if (f.thru && along > 1.0f) {
                LOGI("partner: is through the door behind Player 1 (%.1f s after the game let him go; it is at %.2f %.2f %.2f)", now - f.thru_since, me.x, me.y, me.z);
                f.thru = 0, f.strict_until = std::max(f.strict_until, now + 1.0);
            } else if (f.thru && (now - f.thru_since > (f.thru == 2 ? 2.5 : 4.0) || !same_floor || dist > 14.0f || air2)) {
                f.thru = 0;
            }
        }
        if (!f.thru) f.thru_waits = false;
        if (f.thru && can_walk && now >= f.wait_until) {
            if (f.thru == 3) {
                gait = v1 > 3.0f || gap > 3.0f ? 2 : 1;
            } else {
                // (behind him at the doorway: it walks there and stands)
                const float d = Flat(Sub(Sub(f.thru_at, Mul(f.thru_way, 0.8f)), me));
                f.thru_waits = d < (f.thru_waits ? 0.3f : 0.1f);
                gait = f.thru_waits ? 0 : d > 2.5f ? 2 : 1;
            }
        }
    }
    f.gait = gait;

    // ---- where it steers
    V3 go{}, way{}, rail_view{};  // (way: where its way leads, whatever a step of the rail makes of `go`)
    bool railing = false, rail_stands = false, exact = false;  // (railing: onto the very line he walked and along it, at a walk)
    bool rail_fails = false;                                   // (the rail has not got it on: the next step, below)
    if (gait && f.thru) {
        // (through a door behind him: to behind him on his line, or along it, at a point of it 0.6 m on)
        const V3 side{f.thru_way.z, 0, -f.thru_way.x}, rel = Sub(me, f.thru_at);
        if (f.thru == 3) go = Sub(Mul(f.thru_way, 0.6f), Mul(side, rel.x * side.x + rel.z * side.z));
        else go = Sub(Sub(f.thru_at, Mul(f.thru_way, 0.8f)), me);
        way = go, exact = true;
    } else if (gait) {
        const Crumb* fr = Get(f.from);
        if (k && fr && (f.from & 1) == 0 && f.next == f.from + 2 && (fr->what & kDropped) && me.y > k->at.y + 1.0f) {
            // The edge he dropped from: over it toward where he came down. (It went straight on, the way he went, and
            // came down as far beside his landing as it had been beside his line at the edge, and more: 0.3 m one time
            // and 0.6 m the next at the roof of 03c, where a gap between two crates comes right after. Runs w5_ladder,
            // w6_uses.) Nearly above the place: straight on, the way he went.
            go = Sub(k->at, fr->at);
            if (const Crumb* before = Get(f.from - 2); Flat(go) < 0.3f && before) go = Sub(fr->at, before->at);
            if (Flat(Sub(k->at, me)) > 0.6f || Flat(go) < 0.05f) go = Sub(k->at, me);
            exact = true;
        } else if (k && f.hop) {
            go = Sub(k->at, me);
        } else if (k) {
            // As far along its way as the straight line there keeps to the walked ground: every crumb between lies
            // within `width` of the line. Never past a crumb where something has to be done.
            const bool strict = now < f.strict_until;
            const float reach = careful ? (gait == 2 ? 2.0f : 1.4f) : gait == 2 ? 3.0f : 2.0f, width = strict ? 0.06f : careful || run_up ? 0.12f : 0.30f;
            int carrot = 0;
            for (int j = 1; j < np && path[j].s <= reach; j++) {
                if (path[j - 1].leads && (path[j - 1].c->what & (kDoIt | kDropped))) break;
                bool within = true;
                for (int m = 0; m < j && within; m++) within = FromStretch(path[m].c->at, me, path[j].c->at) <= width;
                if (!within) break;
                carrot = j;
            }
            go = Sub(path[carrot].c->at, me);
            exact = strict || careful || run_up;
            // A jump he made at a run, and it is behind the place and about on his line: along his line at it, not
            // straight at the place (AtJump).
            if (const Ahead& a = path[carrot]; a.leads && (a.c->what & kJumped) && a.c->speed > 2.2f && std::fabs(a.c->at.y - me.y) < 1.0f) {
                const V3 rel = Sub(me, a.c->at);
                const float along = rel.x * a.c->look.x + rel.z * a.c->look.z, across = std::fabs(rel.x * a.c->look.z - rel.z * a.c->look.x);
                if (along < -0.05f && across < 0.6f && -along > 2.0f * across) go = AtJump(*a.c, me), f.note_marks |= 16;
            }
            way = go;
            // The very line he walked: how far beside it the partner is, and the point of it nearest to it. Behind
            // the beginning of its first stretch the line is thought on backward: the partner is then beside it by
            // what it stands to the side of it, not by how far it is from the stretch's first place.
            float beside = 1e9f;
            V3 on = me;
            int stretch = 0;
            {
                const Crumb* b = Get(f.from);
                // (no place of his behind it that its way comes by: the line begins where it stands)
                V3 p0 = b && b->via == f.next && std::fabs(b->at.y - me.y) < 0.6f ? b->at : me;
                for (int j = 0; j < np && j < 3; j++) {
                    const V3 p1 = path[j].c->at;
                    if (std::fabs(p1.y - me.y) > 0.6f) break;
                    if (Flat(Sub(p1, p0)) > 0.05f) {
                        float along = 0;
                        FromStretch(me, p0, p1, &along);
                        const float t = std::clamp(along, j == 0 ? -4.0f : 0.0f, 1.0f);
                        const V3 q{p0.x + (p1.x - p0.x) * t, me.y, p0.z + (p1.z - p0.z) * t};
                        const float d = Flat(Sub(q, me));
                        if (d < beside - 0.02f) beside = d, stretch = j, on = q;
                    }
                    if (path[j].leads && (path[j].c->what & (kDoIt | kDropped))) break;
                    p0 = p1;
                }
            }
            // The rail. It was blocked a moment ago (the getting-unstuck step "exactly along the walked ground"):
            // onto the very line he walked and along it, at a walk. Where he walked is
            // free; a hand's breadth beside it there can be the corner of what he walked round. With moves the game
            // makes exactly ("What the sticks do"): it stands and turns its view along his line; then, if it is
            // beside the line, a step straight sideways onto it (the stick straight to one side of its view); then
            // along it, the stick straight ahead. (Until run w8 it walked at a point of his line with its view held
            // still. At a walk a push less than 30 degrees off straight ahead goes straight ahead of the view: it
            // walked where its view pointed, not at the line.) There is no such stop after a landing beside his
            // line any more (run w9 had one): what looked like a need for it, three seconds lost between the crates
            // behind the roofs of 03c in run w8_ladder, was the game's slow motion (GameNow).
            if (now < f.rail_until && beside < 1e8f && !run_up) {
                // (which way the line goes from the point of it nearest to the partner: to a point half a metre on)
                V3 target = on;
                float lead = 0.5f;
                for (int j = stretch; j < np && lead > 1e-3f; j++) {
                    const V3 end{path[j].c->at.x, me.y, path[j].c->at.z};
                    const float l = Flat(Sub(end, target));
                    if (l >= lead) {
                        target = Add(target, Mul(FlatUnit(Sub(end, target)), lead)), lead = 0;
                    } else {
                        target = end, lead -= l;
                        if (path[j].leads && (path[j].c->what & (kDoIt | kDropped))) break;
                    }
                }
                rail_view = Flat(Sub(target, on)) > 0.05f ? FlatUnit(Sub(target, on)) : FlatUnit(go);
                if (Flat(rail_view) > 0.5f) {
                    railing = true;
                    const float off = std::fabs(std::atan2(rail_view.x * sc.right.x + rail_view.z * sc.right.z, rail_view.x * sc.fwd.x + rail_view.z * sc.fwd.z)) / kDeg;
                    if (f.rail_step == 0) f.rail_step = 1, f.rail_step_at = now;
                    const int was = f.rail_step;
                    // (How far the line is to the side of its view: that is what a step straight across mends. A
                    // point of the line straight ahead is walked at, not stepped at: by "how far from the line" it
                    // stepped left and right in turn behind the beginning of his line, for 1.7 s and for 3.7 s in
                    // run w9_uses.)
                    const V3 to = Sub(on, me);
                    const float lat = to.x * sc.right.x + to.z * sc.right.z;
                    if (f.rail_step == 1) {
                        if (off < 6.0f || now - f.rail_step_at > 2.0) f.rail_step = std::fabs(lat) > 0.06f ? 2 : 3;
                    } else if (off > 14.0f) {
                        f.rail_step = 1;
                    } else if (f.rail_step == 2 && std::fabs(lat) < 0.03f) {
                        f.rail_step = 3;
                    } else if (f.rail_step == 3 && std::fabs(lat) > 0.10f) {
                        f.rail_step = 2;
                    }
                    if (f.rail_step != was) f.rail_step_at = now;
                    if (f.rail_step == 1) {
                        go = V3{}, rail_stands = true;
                    } else if (f.rail_step == 2) {
                        go = Mul(sc.right, lat >= 0 ? 1.0f : -1.0f);
                    } else {
                        go = sc.fwd;
                        if (!f.rail_walks) f.rail_walks = true, f.rail_from = me, f.rail_walked = 0;
                        // (a good step along it, and it is past what was in its way: on as before, exactly along his way for a while yet)
                        if (Flat(Sub(me, f.rail_from)) > 1.2f) f.rail_until = now;
                    }
                    // The rail gives up: a second and a quarter of stepping onto his line and walking along it
                    // have not taken it 0.4 m from where it began to walk. Something stands on his line. (Run
                    // z6_building, 394 to 403 s: a creature it had left stood 0.6 m before the next place of its
                    // way. It walked into it along his line, slid a hand's breadth aside, stepped back onto the
                    // line and walked on, twice a second. Each change between the walk and the step is a new
                    // direction to the measure below, which begins anew with every one: the steps after the rail
                    // never came, the rail's three seconds ran out, it was blocked again and went onto the rail
                    // again; and the stand at each beginning broke the four seconds of the last resort. 8.7 s on
                    // the spot while Player 1 ran on.) Then on to the next step at once.
                    if (f.rail_walks && f.rail_step != 1) f.rail_walked += sc.dt;
                    rail_fails = f.rail_walks && f.rail_walked > 1.25 && Flat(Sub(me, f.rail_from)) < 0.4f && !StuckAsBefore();
                }
            }
        } else {
            go = to_first;  // (no walked ground in reach: straight to him)
        }
    }

    if (Flat(way) < 0.02f) way = go;

    // ---- crouching where he crouched. The game's Crouch is on while the left stick's button is held (xbox\NOTES.md,
    // "Crouching"; a low place keeps him down by itself, Forced Crouch): the button is held from a little before
    // the ground he crouched on to a little after it, and beside him for as long as he stays down.
    bool crouched_now = false;
    {
        bool want = (kernel::R32(g_player + 0xC0) & 0xC) != 0 && dist < 6.0f;  // (he is down, and near: so is it)
        if (!want && gait && k) {
            const Crumb* b = Get(f.from);
            want = (k->what & kCrouched) != 0 || (b && (b->what & kCrouched) != 0 && Flat(Sub(b->at, me)) < 0.9f);
        }
        // (let go at once it would stand up under what he crouched for, and bob up between two stretches: half a
        // second more)
        if (want) f.crouch_at = now;
        const bool hold = want || now - f.crouch_at < 0.5;
        if (hold && !air2) p.buttons |= 64;
        if (hold != f.crouching) {
            f.crouching = hold;
            LOGI("partner: %s, as Player 1 did (its crouch states are %X)", hold ? "crouches" : "stands up", hi2 & 0xC);
        }
        crouched_now = (hi2 & 0xC) != 0;
    }

    // ---- pushing and getting nowhere
    float stick = gait == 2 && !railing ? kRunStick : gait ? kWalkStick : 0.0f;
    // (Not while it lands or reels from a hit, states 12 and 16: the stick does nothing then, and that is not being
    // blocked. Run w6_uses: "blocked" on a flat roof a quarter second after it had come down from a jump.)
    // (Nor while it stands and turns its view: on the rail, or with its way behind it.)
    const bool pushing = gait != 0 && !air2 && !(st2 & ((1u << 12) | (1u << 16))) && !rail_stands && !f.hold;
    const float cost = k ? (f.hop ? 4.0f : 1.0f) * d_goal + k->to_go : dist;
    // (What it has to go grew at a stroke: the end of his way was moved on, by a scene or a test's put, or its own
    // way was found anew. What it had to go before is no measure then. Run z2_streets, 101.2 s: it took a run at a
    // jump while the test put its Player 1 twelve metres on, and was "stuck" the moment it landed.)
    const bool grew = cost > f.last_cost + 2.0f;
    f.last_cost = cost;
    bool strafe = false;  // a step of getting unstuck: its view stays where it is
    // A body pushed against something at an edge sinks a hand's breadth and is set back up, three times a second,
    // and "falls" for a tenth of a second each time (state bit 9). That is no flight, and it must not start the
    // measurement anew every time: the 0.63 s it needs never came. (Run z3_streets_clean, 66 to 82 s: after the
    // level change into 03c Player 2 was set down a metre to the right of a Player 1 who was walking, outside
    // the railing of the landing the level begins on. The partner pushed at it for sixteen seconds, was never
    // "blocked", and was put beside Player 1 only when it was "far behind".) Flight is the air that lasts a
    // quarter second or takes the body more than 0.3 m up or down; over anything less the measurement goes on,
    // with those frames left out.
    const bool flight = air2 && (BobAsBefore() || now - f.air_since > 0.25 || std::fabs(me.y - f.air_from) > 0.3f);
    const bool bobs = gait != 0 && air2 && !flight && !(st2 & ((1u << 12) | (1u << 16))) && !rail_stands && !f.hold;
    // "It moves and comes no nearer" (3.5 s, below) counts only what this measure has seen. A run at a jump of
    // his, the jump, a ladder, a door are done above and never come here, and a flight is not measured: the clock
    // ran on through them while Player 1 walked on and made its way longer, and it was "stuck" a second after it
    // landed. (Run z4_streets, 217.1 s: two seconds of run at the jump out of which he takes the ledge of 03c, 0.8 s
    // in the air, and the teleport 1.0 s after it came down, 9.6 m of way behind him.) So after any such break,
    // and when it comes down from a flight, the clock and what it had to go begin anew.
    if (flight) f.in_flight = true;
    const bool came_down = f.in_flight && !air2;
    if (came_down) f.in_flight = false;
    if ((came_down || now - f.measure_seen > 0.25) && BobAsBefore() != 1) f.progress_at = now, f.best_cost = cost;
    f.measure_seen = now;
    if (!pushing) {
        if (!bobs) f.places.clear(), f.have_push = false;
        if (gait == 0) f.trouble_since = -1, f.stage = 0, f.progress_at = now, f.best_cost = cost;
    } else {
        // Setting off, or turning back on itself: a body needs a moment to get going (run tf1: it turned back after a
        // step aside and was called blocked a third of a second later, while it was only getting up speed). That
        // moment is not measured.
        const V3 pu = FlatUnit(go);
        if (!f.have_push || pu.x * f.push_dir.x + pu.z * f.push_dir.z < 0.3f) f.settle_until = now + 0.35, f.places.clear();
        f.push_dir = pu, f.have_push = true;
        if (now >= f.settle_until) f.places.push_back({now, me});
        while (!f.places.empty() && now - f.places.front().first > 0.35) f.places.pop_front();
        const double span = f.places.empty() ? 0.0 : now - f.places.front().first;
        // (he runs his 5.6 m/s only with the stick near straight ahead of his view; to the side and backward less)
        // (and crouched he is slow whatever the stick says: kCrouchSpeed)
        const float pace = crouched_now ? kCrouchSpeed : gait == 2 && !railing ? (pu.x * sc.fwd.x + pu.z * sc.fwd.z > 0.8f ? kRunSpeed : 2.3f) : kWalkSpeed;
        // (The way it has made in that third of a second, in steps of a tenth of a second: not how far it is from
        // where it was then. Player 1 turned back through it, its way swung right round within a quarter second,
        // and out and back again it was "no further" and so "blocked", and stood a second lining up on his line:
        // run w10_door.)
        float made = 0;
        {
            V3 from = f.places.empty() ? me : f.places.front().second;
            double since = f.places.empty() ? now : f.places.front().first;
            for (const auto& place : f.places)
                if (place.first - since >= 0.09) made += Len(Sub(place.second, from)), from = place.second, since = place.first;
            made += Len(Sub(me, from));
        }
        const float should = pace * float(span);
        // It moves and comes no nearer: counted only while Player 1 is not going anywhere himself. (Behind a Player 1
        // who runs, it keeps its three or four metres for as long as he runs, and that is following, not being
        // stuck: run c1_building_clean, where it stopped for two seconds in the middle of such a run.)
        if (grew || cost < f.best_cost - 0.4f || g_walked.speed > 1.0f) f.best_cost = cost, f.progress_at = now;
        const bool nowhere = now - f.progress_at > 3.5;
        const auto trouble_begins = [&] {
            f.trouble_since = now, f.trouble_time = 0, f.trouble_cost = cost, f.trouble_len = g.his_len, f.trouble_at = me, f.stage = 0;
            f.trouble_next = k ? f.next : -1, f.trouble_left = k ? d_goal : dist;
        };
        if (f.trouble_since < 0 && ((span >= 0.28 && made < 0.25f * should) || nowhere)) trouble_begins();
        // (The rail has given up, above: the step to the side is next, whatever became of the trouble it began in.)
        if (rail_fails) {
            LOGI("partner: the line Player 1 walked does not get it on (%.2f m in %.1f s of keeping to it): the next step", Flat(Sub(me, f.rail_from)), f.rail_walked);
            f.rail_until = now;
            if (f.trouble_since < 0) trouble_begins();
            f.trouble_time = std::max(f.trouble_time, 0.5);
        }
        // It gets on again: half a metre nearer than when the trouble began, not counting what Player 1 has put on his
        // way since. (His way grows while he runs on, and with it how far the partner has to go: over the crate that
        // had held it up it was "no nearer", went on with its steps, stepped back behind the crate and teleported.
        // Runs w3_uses, w5_ladder.)
        // That rule alone can end the trouble of a partner that has not got on at all. What it has to go is the
        // shortest way over the walked ground, and Player 1's way is every step he took: his way grows faster
        // than what the partner has to go whenever he does not run dead straight, and all the more when he comes
        // back nearer along another way than he went (in a building he does all the time). After a few seconds
        // of his running the partner is "half a metre nearer" where it stands. So it goes by the place of its
        // way it was steering at when the trouble began: it gets on when what it has to go to THAT place is half
        // a metre less, or it is past it, and it has itself come half a metre from where it was. Player 1's
        // running adds the same to both sides of that. The rule above still holds once it has got two metres
        // away from where the trouble began (no step of getting unstuck takes it that far): its way may lead
        // another way round by then, or that place may be gone from the map.
        if (f.trouble_since >= 0) {
            const Crumb* t = f.trouble_next >= 0 ? Get(f.trouble_next) : nullptr;
            const bool by_way = cost - std::max(0.0f, g.his_len - f.trouble_len) < f.trouble_cost - 0.5f;
            const float moved = Len(Sub(me, f.trouble_at));
            const bool by_him = StuckAsBefore() ? by_way : by_way && moved > 2.0f;
            const bool by_place = !StuckAsBefore() && k && t && t->to_go < kNoWay && moved > 0.5f && d_goal + k->to_go - t->to_go < f.trouble_left - 0.5f;
            if (by_him || by_place) {
                // (said from the step to the side on: before that it is a bump, and there are many)
                if (f.stage >= 2)
                    LOGI("partner: it gets on again (step %d of getting unstuck, %.1f s after it was held up, %.1f m from there, %s)", f.stage, now - f.trouble_since, moved,
                         by_place ? "nearer to the place it was going to" : "nearer to Player 1 by the way");
                f.trouble_since = -1, f.stage = 0;
            }
        }
        if (f.trouble_since >= 0) {
            // The steps come one after another as long as it does not get on: exactly along the walked ground, a step
            // to one side, to the other, a jump, a step back, and then the teleport (or a wait when he is near).
            if (f.stage >= 2 || (span >= 0.28 && made < 0.5f * should)) f.trouble_time += sc.dt;
            if (nowhere) f.trouble_time = std::max(f.trouble_time, 2.3);
            const double t = f.trouble_time;
            const int stage = t < 0.5 ? 1 : t < 0.9 ? 2 : t < 1.4 ? 3 : t < 1.8 ? 4 : t < 2.3 ? 5 : 6;
            const bool entered = stage != f.stage;
            f.stage = stage;
            const V3 u = FlatUnit(way), sideways{-u.z, 0, u.x};
            if (stage == 1) {
                if (entered) {
                    LOGI("partner: blocked at %.1f %.1f %.1f (%.1f m from the next place of its way, %.1f m of way from Player 1): %s", me.x, me.y, me.z, d_goal, gap,
                         unwalked ? "that was over ground nobody has walked, so the walked ground now" : "exactly along the walked ground now");
                    f.strict_until = now + 5.0;
                    if (unwalked) {
                        f.no_hop_until = now + 15.0, f.no_hop_at = me, f.next = f.from = -1, f.hop = false;
                        f.trouble_since = -1, f.stage = 0, f.places.clear(), f.best_cost = kNoWay, f.progress_at = now;
                        // (off the walked ground with something between it and his way: nothing to feel its way by)
                        if (dist > 4.0f || !same_floor) Teleport(sc, "cannot walk straight to Player 1's way");
                    } else if (const Id door = DoorNear(me, k); door >= 0) {
                        auto tried = f.door_at.find(door);
                        if (tried != f.door_at.end() && now - tried->second < 8.0) {
                            // (it has just been at that door, and is still kept: no second try, to his side)
                            f.trouble_since = -1, f.stage = 0, f.places.clear(), f.progress_at = now;
                            if (!Teleport(sc, "is kept by a door Player 1 went through")) f.wait_until = now + 2.0;
                        } else {
                            if (f.door_at.size() > 64) f.door_at.clear();
                            f.door_at[door] = now;
                            f.doing = kAtDoor, f.door = door, f.doing_since = now, f.door_pressed = -10, f.door_moved = f.door_back = f.door_shut = false, f.door_rest = -10;
                            f.thru = 0;
                            SpotBegins(now);
                            f.trouble_since = -1, f.stage = 0, f.places.clear(), f.progress_at = now;
                            const Crumb* d = Get(door);
                            LOGI("partner: a door Player 1 went through is %.1f m from here (he opened it from %.1f %.1f %.1f): goes to open it", Flat(Sub(d->at, me)), d->at.x, d->at.y,
                                 d->at.z);
                        }
                    }
                }
                // ... and then onto the very line he walked and along it, at a walk (above: the rail)
                if (entered && f.trouble_since >= 0 && f.doing == 0 && k && !unwalked) f.rail_until = now + 3.0, f.rail_step = 0, f.rail_walks = false, f.rail_walked = 0;
            } else if (stage == 2 || stage == 3) {
                if (entered && stage == 2) {
                    // (toward the line he walked first, when it is beside it; else the other side than the last time)
                    const Crumb* b = Get(f.from);
                    float along = 0;
                    const float beside = k && b && b->via == f.next ? FromStretch(me, b->at, k->at, &along) : 0.0f;
                    if (beside > 0.1f) {
                        const float t = std::clamp(along, 0.0f, 1.0f);
                        const float tx = b->at.x + (k->at.x - b->at.x) * t - me.x, tz = b->at.z + (k->at.z - b->at.z) * t - me.z;
                        f.side = tx * sideways.x + tz * sideways.z >= 0 ? 1 : -1;
                    } else {
                        f.side = -f.side;
                    }
                    LOGI("partner: stuck: steps to the side");
                }
                if (entered && stage == 3) LOGI("partner: stuck: steps to the other side");
                go = Add(Mul(sideways, stage == 2 ? float(f.side) : -float(f.side)), Mul(u, 0.25f));
                strafe = true, stick = kWalkStick;  // (a step, not a run: at a run it would be gone a metre and a half to the side)
            } else if (stage == 4) {
                // A jump: over what it is caught on. (Of all its steps the one that has most often ended the trouble:
                // 25 of 29 times over the test games up to run w8, the steps to the side 11 of 73 times.) A jump
                // goes four metres, so only where his way runs straight and level for that far: on the second roof
                // of 03c, a few steps before the edge he dropped from, such a jump took it over the roof's parapet
                // and down to the street (run w7_ladder_tp).
                if (entered) {
                    bool clear = false;
                    for (int i = 0; i < np; i++) {
                        const Ahead& a = path[i];
                        if (std::fabs(a.c->at.y - me.y) > 0.5f || (a.leads && (a.c->what & (kDoIt | kDropped)))) break;
                        if (a.s < 4.0f) continue;
                        const V3 rel = Sub(a.c->at, me);
                        clear = std::fabs(rel.x * u.z - rel.z * u.x) < 0.7f && rel.x * u.x + rel.z * u.z > 3.0f;
                        break;
                    }
                    f.hop_at = clear ? now : -10;
                    if (clear) LOGI("partner: stuck: jumps");
                    else LOGI("partner: stuck: no jump here (his way does not run straight and level for the length of one)");
                }
                if (now - f.hop_at < 0.15) p.analog[0] = 255;
            } else if (stage == 5) {
                if (entered) LOGI("partner: stuck: steps back");
                go = Mul(u, -1.0f);
                strafe = true;
            } else {
                if (!((gap > 5.0f || !same_floor) && Teleport(sc, "stuck"))) {
                    LOGI("partner: stuck %.1f m of way from Player 1: waits a moment", gap);
                    f.wait_until = now + 2.0;
                }
                f.trouble_since = -1, f.stage = 0, f.progress_at = now, f.places.clear();
                gait = f.gait = 0, stick = 0;
            }
        }
    }

    // ---- no way to him from here, or far behind: the teleport
    {
        bool lost = !can_walk;
        if (!lost) f.lost_since = -1;
        else if (f.lost_since < 0) f.lost_since = now;
        bool far = dist > 28.0f || (gap > 30.0f && dist > 10.0f);
        if (!far) f.far_since = -1;
        else if (f.far_since < 0) f.far_since = now;
        // (the place it has not got 2.5 m away from while it wanted to go on, and since when: the last resort by
        // place, below. It begins anew when it stands, and after anything that is done above and never comes here.)
        if (now - f.anchor_seen > 0.25 || gait == 0 || Len(Sub(me, f.anchor)) > 2.5f) f.anchor = me, f.anchor_at = now;
        f.anchor_seen = now;
        if (f.lost_since >= 0 && now - f.lost_since > 2.0 && (dist > 4.0f || !same_floor)) {  // (near him it stays where it is)
            if (Teleport(sc, "has no way to Player 1 from where it is")) return;
        } else if (f.far_since >= 0 && now - f.far_since > 2.0) {
            if (Teleport(sc, "is far behind")) return;
        } else if (g_numbers.block_now > 4.0 && now - f.follow_from > 4.0 && BobAsBefore() != 1 && BobAsBefore() != 3) {
            // The last resort, whatever its states say: its stick has been well over for four seconds on end and
            // its body is where it was. That is the numbers' own measure, which asks nothing of its states and
            // counted the sixteen seconds of run z3_streets_clean while the measure above saw none of them. The
            // steps of getting unstuck take three seconds at most and end in the teleport or in a wait (its stick
            // let go), so four seconds on end mean that none of what is above has seen it. The longest such
            // stretch in all the test games in which nothing was wrong is 2.8 s. (Only what it pushed while it
            // followed counts: in a fight it may stand against its enemy for as long as the fight lasts.)
            if (Teleport(sc, "has pushed for four seconds and is where it was")) return;
        } else if (now - f.anchor_at > 5.0 && gap > 5.0f && !StuckAsBefore() && BobAsBefore() != 1 && BobAsBefore() != 2) {
            // The last resort by place: for five seconds on end it has wanted to go on and has not got 2.5 m away
            // from one place, and Player 1 is more than 5 m of way ahead. It asks nothing of its stick either:
            // on the rail it stands and turns in between, and getting unstuck has steps with the stick let go,
            // which began the four seconds above anew each time (run z6_building, 394 to 403 s).
            if (Teleport(sc, "has not got away from one place for five seconds")) return;
        }
    }

    // ---- he comes straight at it while it stands: a step out of his way. (He can walk through it, see the top of
    // this file; it looks better when he does not have to.) And standing in him, after a teleport to his very place:
    // a step away.
    if (gait == 0 && now >= f.aside_until && same_floor) {
        const V3 v = FlatUnit(g.vel), t = Mul(to_first, -1.0f);  // (from him to it)
        const float ahead = v.x * t.x + v.z * t.z, side = v.x * t.z - v.z * t.x;  // metres ahead of him, and to the side of his line
        if (now >= f.aside_again && v1 > 1.0f && ahead > 0 && ahead < std::max(1.2f, v1 * 0.5f) && std::fabs(side) < 0.6f) {
            f.aside = side >= 0 ? V3{-v.z, 0, v.x} : V3{v.z, 0, -v.x};
            f.aside_stick = kRunStick, f.aside_until = now + 0.3, f.aside_again = now + 2.0;  // (0.3 s: about a metre)
            LOGI("partner: Player 1 comes straight at it: steps out of his way");
        } else if (dist < 0.7f && v1 < 0.5f) {
            // It stands in him: a step out of his body, over ground nobody has walked. So a short one, ended by
            // how far it has got (0.85 m from him) and not by the clock, and only ever to his side: a push of the
            // stick against its view runs a Player backward at 3.5 m/s, and the 0.6 s this step used to last were
            // two metres. At the start of 03c, where Player 2 is made in Player 1's place, it took one step of half
            // a metre and a second of two metres, backward off the landing, was put back in his place and did it
            // again, for as long as he stood (run r2_stand03c). Now: to his right, as the game sets a second player
            // down. A step is over when it is 0.85 m from him, or when something is in its way (for 0.3 s it has
            // not got 0.12 m on in the step's direction: sliding along a railing is not getting on), or after a
            // second and a half. A second step, to his left, only when the first got it less than 0.3 m out of
            // him. None behind him, however short: where he comes into 03c out of 03b he stands 0.8 m in front of
            // the landing's open end; the railing to his right ended the first step after half a metre, and the
            // step behind him, 3 m/s within a third of a second, was over the end before it was 0.85 m from him.
            // It came down on the street and was put back up two seconds later (runs fin_building,
            // fin_building_nf, fin_building_clean; at the place a new game of 03c begins at, a metre further
            // from that end, the same step had come to rest on the landing: runs tp5_stand03c). Half out of him
            // at a railing is where it stays until he walks.
            // (With steps of 0.6 s by the clock it went right, left and behind him at every level's start, half a
            // metre each time: a Player who has just been made does not move for his first second. Runs
            // tp3_stand03c to tp3_stand09a. With one step of two seconds it pushed along the railing of 03c for
            // 1.3 s: run tp4_stand03c.) Two steps at most while he stands at one place, and none there once a
            // step has taken it off the ground it stood on.
            // (S2_TEST_STEP_AS_BEFORE=1: as it was at first.)
            static const bool as_before = std::getenv("S2_TEST_STEP_AS_BEFORE") != nullptr;
            if (Len(Sub(first, f.step_at)) > 1.0f) f.step_at = first, f.steps_here = 0, f.no_step_here = false;
            if (f.close_since < 0) f.close_since = now;
            if (as_before) {
                if (now - f.close_since > 0.6) {
                    V3 away = Flat(t) > 0.1f ? t : Mul(sc.first_fwd, -1.0f);  // (in his very place: behind him)
                    f.aside = FlatUnit(away), f.aside_stick = kWalkStick, f.aside_until = now + 0.6, f.close_since = -1;
                    LOGI("partner: stands in Player 1: steps away");
                }
            } else if (now - f.close_since > 0.6 && !f.no_step_here && (f.steps_here == 0 || (f.steps_here == 1 && dist < 0.3f))) {
                const V3 right{-sc.first_fwd.z, 0, sc.first_fwd.x};
                const bool left = f.steps_here == 1;
                f.aside = FlatUnit(left ? Mul(right, -1.0f) : right), f.aside_stick = kWalkStick, f.aside_until = now + 1.5, f.close_since = -1;
                f.stepping = true, f.step_began = now, f.step_y = me.y;
                f.step_ref = me, f.step_ref_at = now, f.step_moved = false;
                LOGI("partner: stands in Player 1 (%.2f m from him): steps to his %s (step %d of at most 2 while he stands here)", dist, left ? "left" : "right",
                     f.steps_here + 1);
                f.steps_here++;
            }
        } else f.close_since = -1;
    } else if (gait != 0) f.close_since = -1;
    // (the step out of his place is over once it is 0.85 m from him, or something is in its way, or its time is
    // over; and one that took it off the ground it stood on is the last one here)
    if (f.stepping) {
        const V3 got = Sub(me, f.step_ref);
        if (got.x * f.aside.x + got.z * f.aside.z > 0.12f) f.step_ref = me, f.step_ref_at = now, f.step_moved = true;
        // (not getting on: for 0.3 s once it has moved; for a second before that, a Player just made stands that long)
        const bool held = now - f.step_ref_at > (f.step_moved ? 0.3 : 1.0), late = now >= f.aside_until;
        if (late || held || dist >= 0.85f) {
            if (!late) f.aside_until = now;
            f.stepping = false;
            LOGI("partner: the step out of Player 1's place is over after %.2f s, %.2f m from him (%s)", now - f.step_began, dist,
                 dist >= 0.85f ? "far enough" : held ? "something is in its way" : "its time is over");
        }
    }
    if (now - f.step_began < 3.0 && !f.no_step_here && (kernel::R32(g_second + 0xBC) & 0x200) && me.y < f.step_y - 0.3f) {
        f.no_step_here = true, f.stepping = false;
        if (now < f.aside_until) f.aside_until = now;
        LOGI("partner: the step out of Player 1's place took it off the ground it stood on (at %.1f %.1f %.1f, %.1f m lower): no step away from him while he stands there", me.x, me.y,
             me.z, f.step_y - me.y);
    }

    // ---- its hands
    if (gait == 0 && now < f.aside_until) {
        Walk(p, f.aside, f.aside_stick, sc.right, sc.fwd);
        Look(p, sc.fwd, sc, kAimWalk, false);  // (its view stays; only back to level)
        f.have_dir = f.have_view = false, f.free_stick = f.hold = false;
        Say("steps out of Player 1's way");
    } else if (gait && rail_stands) {
        // (the rail: it stands and turns its view along his line)
        f.have_dir = false, f.steered_at = now, f.free_stick = f.hold = false;
        f.view = rail_view, f.have_view = true, f.note_view = rail_view, f.note_marks |= 4 | 64;
        Look(p, rail_view, sc, kAimLine, false);
        Say("lines up on the line Player 1 walked");
    } else if (gait && Flat(go) > 0.02f) {
        V3 u = FlatUnit(go);
        // (smoothed a little: a thumb does not snap from one way to another either. Not through a turn right round:
        // halfway there the smoothed way is no way at all, and it took a quarter second to come out of it.)
        if (f.have_dir && f.stage == 0 && !railing && u.x * f.dir.x + u.z * f.dir.z > 0.5f) {
            V3 s = FlatUnit(Add(f.dir, Mul(Sub(u, f.dir), std::min(1.0f, float(sc.dt) / 0.08f))));
            if (Flat(s) > 0.5f) u = s;
        }
        f.dir = u, f.have_dir = true, f.steered_at = now;
        f.note_go = u, f.note_marks |= (railing ? 4 : 0) | (strafe ? 8 : 0);
        if (strafe) {
            Walk(p, u, stick, sc.right, sc.fwd);
            Look(p, sc.fwd, sc, kAimWalk, false);  // (a step aside or back: its view stays)
            f.have_view = false, f.free_stick = f.hold = false;
        } else if (railing) {
            // (the rail: straight across onto his line, or along it; its view keeps to the line)
            Walk(p, u, stick, sc.right, sc.fwd);
            f.view = rail_view, f.have_view = true, f.note_view = rail_view, f.free_stick = f.hold = false;
            Look(p, rail_view, sc, kAimLine, false);
        } else {
            // Its view is what steers it: it is turned to where the partner wants to go, and the stick is held
            // straight ahead of it. Small corrections with the left stick do nothing in this game (DeadCone): he
            // goes where his view points. (Until run w8 the stick pointed where it wanted to go and its view looked
            // further along its way, up to 30 degrees off: so it went where its view looked, cutting the corners
            // its steering had taken care to round.) Only when its way lies well off its view, a sharp turn, does
            // the stick point where it goes, which the game follows exactly from there on, until the view has come
            // round.
            const float off = std::fabs(std::atan2(u.x * sc.right.x + u.z * sc.right.z, u.x * sc.fwd.x + u.z * sc.fwd.z)) / kDeg;
            const float dead = DeadCone(stick);
            if (off > dead + 3.0f) f.free_stick = true;
            else if (off < dead + 0.5f) f.free_stick = false;
            // At a walk, with its way behind it, it stands and turns first (a walk's push backward runs him
            // backward, at 3.5 m/s). At a run it keeps going, backward and then sideways, while its view comes
            // round, as a person turning round does: standing for the turn cost a second and a half each time (run
            // w9_uses).
            if (stick >= kRunStick) f.hold = false;
            else if (off > 110.0f) f.hold = true;
            else if (off < 50.0f) f.hold = false;
            V3 want = u;
            if (f.have_view && want.x * f.view.x + want.z * f.view.z > 0.5f) {
                V3 s = FlatUnit(Add(f.view, Mul(Sub(want, f.view), std::min(1.0f, float(sc.dt) / 0.10f))));
                if (Flat(s) > 0.5f) want = s;
            }
            f.view = want, f.have_view = true, f.note_view = want;
            f.note_marks |= (f.free_stick ? 32 : 0) | (f.hold ? 64 : 0);
            const bool by_way = TestViewOff(f, me, u, want) || f.free_stick;
            if (!f.hold) Walk(p, by_way ? u : sc.fwd, stick, sc.right, sc.fwd);
            Look(p, want, sc, exact ? kAimLine : kAimSteer, false);
        }
        Say(f.thru            ? "goes through a door behind Player 1"
            : (f.next & 1) && k ? "goes back the way it came"
            : unwalked        ? "makes for Player 1's way"
            : f.stage >= 2    ? "is blocked: tries to get on"
            : railing         ? "keeps to the very line Player 1 walked"
            : f.stage         ? "is blocked: tries to get on"
                              : "follows Player 1");
    } else {
        f.have_dir = f.have_view = false, f.free_stick = f.hold = false;
        // While it stands its view stays where it is. Player 1 stops and goes on every few seconds (a person does:
        // the owner's own routes have a stand every five seconds, more than half of them under a second and a
        // half), and at each one it had turned its view to where he looks, and back again when it set off: 25 of
        // the 41 larger changes of direction of its view on the streets route and 48 of 78 in the building had a
        // turn it made standing (run x1, tools/botview.py). Only when it has stood a second and a half does it
        // turn, in no hurry and only when that lies well off its view, to where its way leads: toward him, or
        // toward the corner he went round, which is where it will set off to.
        if (now - f.stood_seen > 0.2) f.stood_since = now;
        f.stood_seen = now;
        V3 ahead = np ? Sub(path[0].c->at, me) : to_first;
        for (int j = 1; j < np && path[j].s <= 3.0f; j++) ahead = Sub(path[j].c->at, me);
        if (f.thru && f.thru_waits) Look(p, f.thru_way, sc, kAimFoot, false);  // (behind him at a doorway: along the way through, to set off straight)
        else if (now - f.stood_since > 1.5 && Flat(ahead) > 1.0f) Look(p, ahead, sc, kAimStand, false);
        else Look(p, sc.fwd, sc, kAimWalk, false);  // (its view stays; only back to level)
        Say(now < f.wait_until ? "waits a moment" : can_walk ? "stands by Player 1" : dist <= 4.0f && same_floor ? "stands near Player 1 (no walked way to him)" : "has no way to Player 1");
    }
}

void Think(X86Context& ctx) {
    input::Pad p;
    p.connected = true;
    double now = GameNow();
    Brain& b = g_brain;
    Follow& f = g_follow;
    b.frames++;
    uint32_t cam = g_camera2_object;
    if (!g_player || !g_player_object || !g_second_object || !g_second || !Alive(g_second_object) || !Alive(g_player_object) || !cam || !Alive(cam) ||
        !mem::Spans(g_player, 0x540) || !mem::Spans(g_second, 0x540)) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_driving = false;
        return;
    }
    if (b.level != g_player_object) {  // a new level, or a load
        Brain fresh;
        fresh.level = g_player_object;
        b = fresh;
        g_walked = Walked{};
        f = Follow{};
        g_seen.clear();
        b.born = Read3(g_second_object + kPosition);
        g_numbers.Line("a new level or a load");
        LOGI("partner: the computer plays Player 2 (a new level or a load)");
    }
    Scene sc;
    sc.ctx = &ctx;
    sc.now = now, sc.dt = b.last_now > 0 ? std::clamp(now - b.last_now, 0.0, 0.1) : 0.0;
    sc.me = Read3(g_second_object + kPosition), sc.first = Read3(g_player_object + kPosition);
    const V3 me = sc.me, first = sc.first;
    const bool scene = g_one_view || g_cab || g_stopped_now || g_paused_now;
    const bool resting = scene || g_down_until;
    {   // Play begins. A level that begins with a scene makes Player 1 where the scene needs him, and Player 2 is
        // made in that place while the computer plays him (coop.cpp SpawnSecond). When the scene is over the game
        // sets Player 1 down where he begins to play, and the partner begins there with him. In 00a the place the
        // level made the two at held its body fast: when Player 1 walked off it pushed for 0.6 s without getting a
        // hand's breadth away, and it was put beside him four seconds after the scene (run fin2_b00a. Made a
        // metre to his right, as until 2026-12-06, it walked off: runs f4_b00a to f6_b00a). So: a tenth of a second
        // after a rest is over, a scene, a stop or its being down, not the truck ride, which has its own end, it
        // looks: still where it was made, and Player 1 more than half a metre from there? Then it is put in his
        // very place, at the cut from the scene to the game, and steps to his side from there like at any
        // level's start. (S2_TEST_BEGIN_AS_BEFORE=1: without this.)
        static const bool as_before = std::getenv("S2_TEST_BEGIN_AS_BEFORE") != nullptr;
        if (resting) b.begins_at = 0;
        else if (b.rested && !b.rest_ride) b.begins_at = now + 0.1;
        if (b.begins_at > 0 && now >= b.begins_at) {
            b.begins_at = 0;
            const float moved = Len(Sub(me, b.born)), apart = Len(Sub(first, me));
            if (moved < 0.3f && apart > 0.5f && !as_before) {
                LOGI("partner: play begins and Player 1 is %.2f m from where the level made the two (it is still there, at %.2f %.2f %.2f): it begins in his place, at %.2f %.2f %.2f", apart,
                     me.x, me.y, me.z, first.x, first.y, first.z);
                g_teleport2_own = true, g_teleport2 = true;
                b.teleport_at = now, b.born = first;
                Lose(f);
                f.lost_since = f.far_since = -1, f.progress_at = now, f.gait = 0;
            }
        }
        b.rest_ride = resting && (b.rest_ride || g_cab);
        b.rested = resting;
    }
    {   // The ground that is walked (a body's third matrix row points back, as a camera's does). Not while a scene
        // plays or the game is stopped: where a scene takes him is not walked ground, and his way begins anew where
        // it leaves him if that is somewhere else.
        static bool was_scene = false;
        if (!scene) {
            V3 bk = Read3(g_player_object + kMatrix + 0x20);
            HisStep(first, FlatUnit({-bk.x, 0, -bk.z}), kernel::R32(g_player + 0xBC), (kernel::R32(g_player + 0xC0) & 0xC) != 0, ClassNamed(g_player, 0x33E),
                    kernel::R16(g_player + 0x33E), was_scene ? 0.0 : sc.dt);
        }
        was_scene = scene;
        const uint32_t st2 = kernel::R32(g_second + 0xBC), use2 = ClassNamed(g_second, 0x33E);
        OwnStep(me, !resting && !(st2 & 0x300) && !(st2 >> 26 & 1) && use2 != kLadderClass && use2 != kLedgeClass && !Held(g_second), (kernel::R32(g_second + 0xC0) & 0xC) != 0);
        if (g_walked.changed) Solve();
    }
    {   // S2_TEST_BOT_TELEPORT_IN_JUMP=<n>,<seconds>: the co-op teleport to Player 1 when his n-th jump of the run has
        // lasted that long. Where does it put Player 2 while Player 1 is in the air? (coop.cpp TrailStep)
        static const char* v = std::getenv("S2_TEST_BOT_TELEPORT_IN_JUMP");
        static int want = 0, jumps = 0;
        static float after = 0;
        static double since = -1;
        static uint32_t was = 0;
        static bool read = false, done = false;
        if (v && !read) read = true, std::sscanf(v, "%d,%f", &want, &after);
        if (v && want > 0 && !done && !resting) {
            const uint32_t st = kernel::R32(g_player + 0xBC);
            if (((st & ~was) & 0x100) && ++jumps == want) since = now;
            was = st;
            if (since >= 0 && now - since >= after) {
                done = true;
                LOGI("partner: test: Player 1's jump %d has lasted %.2f s (he is at %.2f %.2f %.2f, states %08X): the teleport to him (S2_TEST_BOT_TELEPORT_IN_JUMP)", want, now - since,
                     first.x, first.y, first.z, st);
                b.teleport_at = -100;
                Teleport(sc, "the test asks for it");
            }
        }
    }
    // His camera. A camera's (and a body's) third matrix row points BACK, away from where it looks: measured in the
    // game (run bot_axes: the stick forward walked against that row, the right stick to the right turned the view
    // toward this "right", up on it raised the view, and the row's height went down).
    V3 back = Read3(cam + kMatrix + 0x20);
    sc.eye = Read3(cam + kPosition);
    sc.way = {-back.x, -back.y, -back.z};  // where it looks
    sc.fwd = sc.way;
    sc.fwd.y = 0;
    {
        float n = Flat(sc.fwd);
        if (n < 1e-3f) {
            std::lock_guard<std::mutex> lock(g_lock);
            g_pad = p;
            g_driving = true;
            return;
        }
        sc.fwd.x /= n, sc.fwd.z /= n;
        sc.right = {-sc.fwd.z, 0, sc.fwd.x};
    }
    const V3 right = sc.right, fwd = sc.fwd, way = sc.way, eye = sc.eye;
    sc.first_fwd = sc.fwd;  // where Player 1's camera looks (the game's Camera is his)
    if (uint32_t c1 = kernel::R32(0x3947A8); c1 && Alive(c1)) {
        V3 b1 = Read3(c1 + kMatrix + 0x20);
        if (Flat(b1) > 0.1f) sc.first_fwd = FlatUnit({-b1.x, 0, -b1.z});
    }
    if (!resting && Calibrate(p, now, me, way, right, fwd, g_second_object)) {
        b.last_now = now;
        std::lock_guard<std::mutex> lock(g_lock);
        g_pad = p;
        g_driving = true;
        return;
    }
    // (a move it is in the middle of, a jump, a ladder, a ledge, is finished before anything else)
    const bool mid_move = f.doing == kInAir || f.doing == kOnLadder || f.doing == kOnLedge || (kernel::R32(g_second + 0xBC) >> 26 & 1) != 0;
    if (resting) {
        f.gait = 0, f.places.clear(), f.trouble_since = -1, f.stage = 0, f.progress_at = now, f.lost_since = f.far_since = -1, f.have_dir = false;
        Say(g_down_until ? "down: waits to come back" : g_cab ? "on the truck ride: looks out" : "waits (a scene or the game stopped)");
    } else if (Held(g_second)) {
        // a Mainliner has him: one button after another, never all four at once (the teleport's hold)
        int k = int(b.frames / 3) % 4;
        p.analog[k] = 255;
        NotFollowing(sc);
        Say("a Mainliner has him: presses the buttons to get free");
    } else {
        V3 to_first = Sub(first, me);
        float dist = Len(to_first);
        // a target
        if (b.target && (!Alive(b.target) || [&] {
                float h, m;
                return !Health(b.target, h, m) || h <= 0;
            }()))
            b.target = 0;
        uint32_t pick = PickTarget(me, first, now);
        // Nothing in its hands: nothing to fight with, it stays with Player 1. The game has no attack without a
        // weapon. (Until 2026-12-06 empty hands counted as a melee weapon: in level 01a, where the players begin
        // with nothing, it went up to a Mainliner and pressed the trigger for three seconds at a time. Its states never
        // left Idle and the Mainliner lost nothing: runs me1_melee to me1_melee_front. S2_TEST_BOT_FISTS=1: as it was.)
        // (Empty for a second on end: a weapon that is being put away or taken out leaves the hand empty for a
        // moment, and a fight is not given up for that.)
        if (Named(g_second, 0x3AC)) b.empty_since = -1;
        else if (b.empty_since < 0) b.empty_since = now;
        if (pick && b.empty_since >= 0 && now - b.empty_since > 1.0 && !Fists()) {
            if (now - b.unarmed_said > 10.0) {
                b.unarmed_said = now;
                LOGI("partner: an enemy of class %08X is %.1f m away and it has nothing in its hands: it does not fight, it stays with Player 1", ClassOf(pick),
                     Len(Sub(Read3(pick + kPosition), me)));
            }
            pick = 0;
        }
        if (pick != b.target) {
            b.target = pick;
            b.target_since = b.target_hurt_at = now;
            b.fire_time = 0;
            float m = 0;
            b.target_health = 0;
            if (pick) Health(pick, b.target_health, m);
            if (pick) LOGI("partner: fights an object of class %08X %.1f m away (health %.0f)", ClassOf(pick), Len(Sub(Read3(pick + kPosition), me)), b.target_health);
        }
        // Staying with Player 1 comes before a fight (Left 4 Dead's bots: the legs keep it with the team whatever the
        // rest of it wants): when he is more than 9 m off, or running on and more than 5 m off, it goes after him, and
        // takes the fight up again within 6 m.
        if (b.target) {
            // (The bounds for leaving and for taking up again are apart, in metres and in his speed, and a change
            // holds for three quarters of a second: with his speed hanging about 3 m/s it changed its mind four times
            // a second, its view swinging between the enemy and its way. Run z2_streets, 250 to 251 s.)
            const bool runs = g_walked.speed > (b.leashed ? 2.0f : 3.0f);
            bool leashed = b.leashed ? (dist > 6.0f || (runs && dist > 3.5f)) : (dist > 9.0f || (runs && dist > 5.0f));
            if (leashed != b.leashed && now - b.leash_at < 0.75) leashed = b.leashed;
            if (leashed != b.leashed) {
                LOGI("partner: %s", leashed ? "Player 1 is getting away: leaves the fight and goes after him" : "near Player 1 again: takes the fight up");
                b.leash_at = now;
            }
            b.leashed = leashed;
        } else b.leashed = false;
        {   // its own health: hurt with no target, it moves away
            float h = ReadF(g_second + 0x16);
            if (h < b.my_health - 0.5f && !b.target && now >= b.escape_until && now - b.escape_until > 1.0 && !NoFight()) {
                b.escape = dist > 1.5f ? to_first : V3{fwd.z, 0, -fwd.x};
                if ((b.frames / 120) % 2) b.escape = {-b.escape.z, 0, b.escape.x};  // (now and then to the side: the fire may be where Player 1 is)
                b.escape_until = now + 1.2;
            }
            b.my_health = h;
        }
        // Where its target is, what it has in hand, and whether it can walk there. Its own walking in a fight is
        // over ground that is known, and nowhere else: the only ground it knows to be walkable is where a player
        // has walked. With a gun it does not walk at an enemy at all. (It took "a few steps toward" one more than
        // 14 m off: on the fire escape of 03c that was into the railing, a quarter of its moving time, and a jump
        // after 1.2 s: run f3s_b03c.) With a melee weapon it goes up to an enemy when the straight way there, to
        // where it can hit it, lies within 1.2 m of walked ground and the enemy is on its floor. Otherwise it waits,
        // turned to it, for the enemy to come: one that attacks a player comes to where that player stands, which
        // is walked ground. And while such an enemy is still more than 6 m off it does not stand and wait at all:
        // it stays with Player 1.
        //
        // Walked ground on both sides of a wall is "known" all the same, and it has no test for a wall. So on its
        // way to an enemy it watches whether it gets nearer: 0.6 s of going at it without coming 0.3 m nearer, and
        // something is between them. Then it stays with Player 1, as with an enemy far off over ground it does not
        // know, and does not go at that enemy again until the enemy has moved a metre and a half, or half a minute
        // has passed. (Where it stands itself does not count. It did at first: following Player 1 took it a metre
        // and a half from where it had been stopped, it went at the wall again, came back within that metre and a
        // half and turned to follow him again, to and fro every 0.4 s for six seconds. Run k2_w_new1, 80.7 to
        // 87.2 s.) (It used to step to one side, to the other, and leave the enemy alone after three
        // seconds. Every step to the side counted as "moved", so the three seconds never came: in the apartment of
        // 02b it pushed at a wall with a CartWheeler behind it, stepping to the same side every second and a half,
        // for up to twelve seconds at a time, a fifth of its moving time: runs lev_b02b, lev_b02b_full, k1_w_old1.
        // S2_TEST_BOT_WALL_AS_BEFORE=1: as it was.) The time does not count while its body is not its own to move:
        // a Player who has just been made or put back after being down stands for a second (state 24), one who is
        // hit is thrown back (state 16), and one who lands stands for a moment (state 12). Run k1_melee_wait:
        // "cannot get nearer" to a Mainliner in the open tunnel 0.6 s after it had come back from being down, at
        // 65.3 s, and again at 69.4 s while the Mainliner's blow was throwing it back at 4 to 8 m/s.
        // Played in the apartment (cases b02b, b02b_full and b02b_wall_before of scripts\bot_cases.txt). As it was:
        // 12.6 to 21.7% of its moving time pushing in four games of five (runs lev_b02b, lev_b02b_full, k1_w_old1,
        // k2_w_old1). With this: 1.2 to 2.9% in three games, "cannot get nearer" twice in two of them and each
        // time once, then with Player 1 (runs k3_w_new1, k3_w_new2, k3_w_full). The melee cases as before (533,
        // 537, 411 and 274 of a Mainliner's 540 health taken in a minute: batch k3).
        static const bool wall_as_before = std::getenv("S2_TEST_BOT_WALL_AS_BEFORE") != nullptr;
        V3 at{}, walk{};
        float d = 0;
        bool melee = false, known = false, walled = false;
        if (b.target) {
            at = Read3(b.target + kPosition), walk = Sub(at, me), d = Flat(walk);
            const uint32_t hand = Named(g_second, 0x3AC);
            melee = (hand ? ClassOf(hand) : 0) != kRanged;  // (a melee weapon; with empty hands it has no target, above)
            if (melee && d > 1.6f) {
                const V3 to = FlatUnit(walk);
                known = std::fabs(at.y - me.y) < 1.5f && WalkedLine(me, {at.x - to.x * 1.4f, me.y, at.z - to.z * 1.4f}, 1.2f);
                walled = known && b.no_way_to == b.target && now - b.no_way_time < 30.0 && Flat(Sub(at, b.no_way_it)) < 1.5f;
                if (walled) known = false;
            }
        }
        // (And with a melee weapon an enemy that is not on its floor, one on a ceiling or a storey up or down, is
        // nothing to swing at: under one that was 3.9 m above it, it swung for three seconds. Run tp3_y02a.)
        const bool off_floor = b.target && melee && std::fabs(at.y - me.y) >= 1.5f;
        const bool not_yet = b.target && melee && ((d > 6.0f && !known) || off_floor || walled);
        if (b.target && !b.leashed && !mid_move && !not_yet) {
            NotFollowing(sc);
            bool want_move = false, attacking = false;
            V3 go{};
            float speed = 1.0f;
            float h, m;
            if (Health(b.target, h, m) && h < b.target_health - 0.01f) b.target_health = h, b.target_hurt_at = now, b.fire_time = 0;
            V3 aim = Sub(at, eye);  // (the shot goes along the camera's line: from its eye to the target's chest)
            aim.y += 1.0f;
            float err = Look(p, aim, sc, kAimFight, true);
            // on target: the line of its shot passes within half a metre of the target's middle (wider when close)
            float allowed = std::max(std::atan2(0.5f, std::max(d, 0.5f)), 1.2f * kDeg);
            bool facing = std::fabs(err) < allowed && d < 24.0f;  // (as far as it picks its targets: PickTarget)
            if (melee && d > 1.6f) {
                // (Once it waits, it waits three quarters of a second at least: at the edge of the ground it knows
                // it went and waited in turns, three times in a quarter second. Run lev_b02b_full, 136.3 s. It
                // stops going at once.)
                bool goes = known;
                if (goes && !b.goes && now - b.goes_at < 0.75 && !wall_as_before) goes = false;
                if (goes != b.goes) b.goes = goes, b.goes_at = now;
                if (goes) {
                    want_move = true, go = walk, speed = kRunStick;
                    Say("goes up to an enemy to hit it");
                } else {
                    Say("waits for an enemy to come onto ground it knows");
                }
            } else if (facing) {
                // taps: a gun that fires once a pull fires again, one that fires while held fires most of the time
                attacking = true;
                bool down = (b.frames % 10) < 6;
                if (d < 1.8f && !melee) p.analog[1] = down ? 255 : 0;  // close in: the second attack
                else p.analog[7] = down ? 255 : 0;
                Say(melee ? "hits an enemy" : "fires at an enemy");
            } else {
                Say("turns to an enemy");
            }
            // fired at for long and not hurt: behind something, or out of reach (the time counts only while it
            // fires or swings, not while it goes up to the enemy or waits for it)
            if (attacking) b.fire_time += sc.dt;
            if (b.fire_time > 3.0 || now - b.target_hurt_at > 12.0) {
                LOGI("partner: an object of class %08X does not go down where it is (%.1f m, fired %.1f s): left alone for 15 s", ClassOf(b.target), d, b.fire_time);
                LeaveAlone(b.target, now + 15.0);
                b.target = 0;
            }
            if (want_move && wall_as_before) {
                // (as it was: a step to each side, then the enemy is left alone)
                static V3 last_place;
                static double moved_at = 0, unstick_until = 0;
                static int unstick = 0;
                if (Len(Sub(me, last_place)) > 0.6f) last_place = me, moved_at = now, unstick = 0;
                double stuck = now - moved_at;
                if (stuck > 1.0 && unstick < 2) unstick = 2, unstick_until = now + 0.6, LOGI("partner: stuck on its way to an enemy: steps to the side");
                else if (stuck > 2.0 && unstick == 2) unstick = 3, unstick_until = now + 0.6, LOGI("partner: stuck on its way to an enemy: steps to the other side");
                else if (stuck > 3.0 && b.target) {
                    LOGI("partner: an object of class %08X cannot be got at: left alone for 15 s", ClassOf(b.target));
                    LeaveAlone(b.target, now + 15.0);
                    b.target = 0, moved_at = now, unstick = 0;
                }
                if ((unstick == 2 || unstick == 3) && now < unstick_until) {
                    V3 side{fwd.z, 0, -fwd.x};
                    if (unstick == 3) side.x = -side.x, side.z = -side.z;
                    go = side;
                }
                Walk(p, go, speed, right, fwd);
            } else if (want_move && b.target) {
                // (does it get nearer: above. No step to the side and no jump: a jump over ground it does not know
                // took it over a railing.)
                const bool cannot_move = (kernel::R32(g_second + 0xBC) & 0x05011B00) != 0;  // (in the air, a scripted move, landing, thrown, just made, climbing: states 8, 9, 11, 12, 16, 24, 26)
                if (b.near_for != b.target || d < b.near_d - 0.3f || cannot_move) b.near_for = b.target, b.near_d = d, b.near_at = now;
                if (now - b.near_at > 0.6) {
                    LOGI("partner: cannot get nearer to an object of class %08X (%.1f m off at %.1f %.1f %.1f; it is at %.1f %.1f %.1f): something is between them, it stays with Player 1 until the enemy has moved",
                         ClassOf(b.target), d, at.x, at.y, at.z, me.x, me.y, me.z);
                    b.no_way_to = b.target, b.no_way_it = at, b.no_way_time = now;
                    b.goes = false, b.goes_at = now, b.near_for = 0;
                } else {
                    Walk(p, go, speed, right, fwd);
                }
            } else {
                b.near_for = 0;
            }
        } else if (now < b.escape_until && !mid_move) {
            // hurt with no one to fight: fire, a fall of things, a missile; a few steps elsewhere (run bot3_b00a: it
            // stood in a fire beside Player 1 for four seconds)
            NotFollowing(sc);
            Walk(p, b.escape, kRunStick, right, fwd);
            Look(p, b.escape, sc, kAimWalk, false);
            Say("is hurt by something that is no enemy: steps away");
        } else if (TestHold() && !mid_move) {
            NotFollowing(sc);
            Say("is held by the test");
        } else {
            b.near_for = 0;
            FollowStep(p, sc);
        }
        // the flashlight as Player 1's (its button is the right stick's; the left stick's crouches: run bot_torch)
        uint32_t l1 = FlashlightOf(g_player), l2 = FlashlightOf(g_second);
        if (l1 && l2) {
            bool wrong = (kernel::R32(l1 + 0xA8) & 1) != (kernel::R32(l2 + 0xA8) & 1);
            if (!wrong) b.torch_wrong_since = -1;
            else if (b.torch_wrong_since < 0) b.torch_wrong_since = now;
            else if (now - b.torch_wrong_since > 0.8 && now - b.torch_at > 2.0) {
                b.torch_at = now;
                LOGI("partner: flashlight %s, as Player 1's", (kernel::R32(l1 + 0xA8) & 1) ? "on" : "off");
            }
            if (now - b.torch_at < 0.12) p.buttons |= 128;  // R3
        }
    }
    // (S2_BOT_TRACE=1: four times a second; 2: every frame, for a move that has to be looked at frame by frame)
    static const int trace = std::getenv("S2_BOT_TRACE") ? std::max(1, std::atoi(std::getenv("S2_BOT_TRACE"))) : 0;
    if (now - b.said_at > (trace >= 2 ? 0.0 : trace ? 0.25 : 2.0)) {
        b.said_at = now;
        uint32_t hand = Named(g_second, 0x3AC);
        float th = 0, tm = 0;
        if (b.target) Health(b.target, th, tm);
        V3 tat = b.target ? Read3(b.target + kPosition) : V3{};
        const Crumb* nk = Get(f.next);
        const V3 nat = nk ? nk->at : V3{};
        LOGI("partner: %s; at %.2f %.2f %.2f, %.1f m from Player 1 (%.1f m of way, crumb %lld%s of %lld, gait %d, stage %d, crouch %X); in hand %08X; target %08X (health %.0f of %.0f, %.1f m); "
             "camera looks %.2f %.2f %.2f; sticks %d %d / %d %d, buttons %X, A%u B%u X%u RT%u; its next place %.2f %.2f %.2f (what %02X), it came by crumb %lld, doing %d, steers %.2f %.2f, "
             "turns its view to %.2f %.2f, marks %X, rail %d, states %08X, clock %.2f",
             b.doing, me.x, me.y, me.z, Len(Sub(first, me)), f.gap, (long long)(f.next < 0 ? -1 : f.next >> 1), f.next >= 0 && (f.next & 1) ? " of its own" : "",
             (long long)g_walked.t[0].End(), f.gait, f.stage, kernel::R32(g_second + 0xC0) & 0xC, hand ? ClassOf(hand) : 0, b.target ? ClassOf(b.target) : 0, th, tm,
             b.target ? Len(Sub(tat, me)) : 0.0f, way.x, way.y, way.z, p.lx, p.ly, p.rx, p.ry, p.buttons, p.analog[0], p.analog[1], p.analog[2], p.analog[7], nat.x, nat.y, nat.z,
             nk ? nk->what : 0, (long long)(f.from < 0 ? -1 : f.from >> 1), f.doing, f.note_go.x, f.note_go.z, f.note_view.x, f.note_view.z, f.note_marks,
             now < f.rail_until ? f.rail_step : 0, kernel::R32(g_second + 0xBC), ReadF(kClockScale));
    }
    b.last_now = now;
    bool in_his_way = false;  // Player 1 pushes his stick toward it from less than a metre, and makes no way
    if (!resting) {
        const float lx = float(g_first_lx.load()), ly = float(g_first_ly.load());
        const V3 to_me = Sub(me, first), push = FlatUnit(Add(Mul(V3{-sc.first_fwd.z, 0, sc.first_fwd.x}, lx), Mul(sc.first_fwd, ly)));
        in_his_way = std::sqrt(lx * lx + ly * ly) > 16000.0f && g_walked.speed < 0.6f && Flat(to_me) > 0.05f && Flat(to_me) < 1.0f && std::fabs(to_me.y) < 1.0f &&
                     (push.x * to_me.x + push.z * to_me.z) / Flat(to_me) > 0.5f;
    }
    g_numbers.Step(now, p, me, first, way, resting, in_his_way, b.doing);
    if (!resting) TestPocket(p, me, fwd, right);
    {   // tests: S2_TEST_BOT_Y=<n>: in its n-th frame of the level it presses Y, for eight frames: the other of its two
        // weapons. (For a partner with a melee weapon in its hand: it never changes weapons by itself, it holds what
        // Player 1 held when Player 2 was made.)
        static const int at = std::getenv("S2_TEST_BOT_Y") ? std::atoi(std::getenv("S2_TEST_BOT_Y")) : 0;
        if (at > 0 && b.frames >= uint64_t(at) && b.frames < uint64_t(at) + 8) {
            p.analog[3] = 255;
            if (b.frames == uint64_t(at)) LOGI("partner: test: presses Y, the other of its two weapons (in hand now %08X of class %08X)", Named(g_second, 0x3AC), ClassOf(Named(g_second, 0x3AC)));
        }
        if (at > 0 && b.frames == uint64_t(at) + 120)
            LOGI("partner: test: two seconds after Y it has %08X of class %08X in hand", Named(g_second, 0x3AC), ClassOf(Named(g_second, 0x3AC)));
    }
    {   // its left stick of this frame, on the flat of the world: a jump goes by its last frames (StickHeld)
        Follow::Push& s = f.sticks[f.sticks_at];
        const float sx = float(p.lx) / 32767.0f, sy = float(p.ly) / 32767.0f;
        s.t = now, s.x = right.x * sx + fwd.x * sy, s.z = right.z * sx + fwd.z * sy;
        f.sticks_at = (f.sticks_at + 1) & 63;
    }
    std::lock_guard<std::mutex> lock(g_lock);
    g_pad = p;
    g_driving = true;
}
}  // namespace

bool PartnerWanted() { return Wanted(); }

// once a frame, from coop.cpp's Frame (the game's thread)
void PartnerFrame(X86Context& ctx) {
    if (!Wanted() || !g_second_object) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_driving = false;
        return;
    }
    Think(ctx);
}

// Controller 2 as the game polls it (pad.cpp): the computer's presses take its place, unless a person is using a
// second controller. True when the computer is playing (Player 2's own look settings are then left out: they are
// for a person's stick).
// In its Full screen (coop.cpp g_full) there is no picture a person could play Player 2 by: a second controller is
// left alone there, and the computer goes on playing.
bool PartnerPad(input::Pad& p) {
    if (!Wanted()) return false;
    double now = Now();
    bool used = !g_full && p.connected && (p.buttons || p.analog[0] > 60 || p.analog[1] > 60 || p.analog[2] > 60 || p.analog[3] > 60 || p.analog[4] > 60 ||
                                           p.analog[5] > 60 || p.analog[6] > 60 || p.analog[7] > 60 || std::abs(p.lx) > 16000 || std::abs(p.ly) > 16000 ||
                                           std::abs(p.rx) > 16000 || std::abs(p.ry) > 16000);
    static bool person = false;
    if (used) g_person_at = now;
    bool now_person = now - g_person_at < 10.0;
    if (now_person != person) {
        person = now_person;
        LOGI("partner: %s", person ? "a person uses the second controller: he plays Player 2" : "the second controller was left alone for 10 s: the computer plays Player 2");
    }
    std::lock_guard<std::mutex> lock(g_lock);
    g_person = person;
    if (person || !g_driving) return false;
    p = g_pad;
    return true;
}

// Player 1's controller as the game reads it (pad.cpp): what he pushes, for the partner's numbers
void FirstPad(const input::Pad& p) { g_first_lx = p.lx, g_first_ly = p.ly; }

// The computer is playing Player 2 at this moment: the two players then walk through each other (coop.cpp, the hook
// of 0x24B00). Also while a person has just taken the second controller and the two still stand in each other: they
// could not get apart otherwise.
bool PartnerPlays() {
    if (!Wanted() || !g_player_object || !g_second_object) return false;
    bool person;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (!g_driving) return false;
        person = g_person;
    }
    if (!person) return true;
    if (!mem::Spans(g_player_object, 0x60) || !mem::Spans(g_second_object, 0x60)) return false;
    V3 d = Sub(Read3(g_player_object + kPosition), Read3(g_second_object + kPosition));
    return Flat(d) < 0.8f && std::fabs(d.y) < 1.5f;
}
}  // namespace game_coop
