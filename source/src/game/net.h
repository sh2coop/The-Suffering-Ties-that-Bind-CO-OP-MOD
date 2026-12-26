// The online co-op's own interfaces: the link between two games (net.cpp) and the meeting point (meet.cpp).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace input {
struct Pad;
}

namespace game_net {  // net.cpp
// ---- hosting: this PC's game is the game, a friend's PC shows Player 2's picture and sends his controller
bool Host(bool on);     // start or stop; false: the network could not be used (LastNote says so)
bool Hosting();
bool HostHasPlayer();   // a friend is in
bool HostCalling();     // a friend's game is on its way in: the meeting point named it, and it is being called
std::string FriendName();  // his PC's name ("" nobody)
int FriendQuiet();         // how long nothing has come from him, in milliseconds (0: nobody is in)
// one line on how the link to him is: "direct, 24 ms" ("" nobody)
std::string FriendLink();

// ---- joining
bool JoinCode(const std::string& code);      // "WOLF-4271", the host's invite code: over the internet, or in one house
bool JoinAddress(const std::string& typed);  // "192.168.1.20", with ":port" if it is not the game's own: a PC of one's own network
void Leave();
bool Joined();
// 0 not joined, 1 nothing has come back from the host's PC yet, 2 the host's game answers and has no level in play,
// 3 the first pictures are in (the "joining" moment), 4 playing
int JoinPhase();
bool JoinAsking();       // ... and in phase 1: the meeting point is still being asked where the host's game is
std::string JoinName();  // the host's PC, once its game has answered; until then the code or the address
std::string LastNote(bool plain = false);  // the last thing that went wrong or ended, for the menu ("" nothing); plain: without the other PC's name in it
void ClearNote();
// one line on how the link to the host is ("" not joined)
std::string HostLink();
bool HostInLevel();  // joined, and the host's game says a level is in play

// ---- this PC's internet connection, as the address servers see it
// 0 not known yet, 1 one port for every destination (a friend's game can be let in), 2 a port for each destination
// (only a friend with an open router gets in), 3 the address servers do not answer. Asking keeps them asked.
int OutsideKind();
std::string OutsideAddress();  // "a.b.c.d:port" ("" not known)
std::string LocalAddress();    // this PC on its own network, with the game's port ("" none)
std::string HomeAddress();     // the same when that is a home network's address ("": this PC is not on a home network)

// ---- the meeting point's side (meet.cpp's thread)
bool HostWantsCaller(double* idle_seconds, bool* lost = nullptr);    // hosting, and nobody is in (for so long) or the friend's packets have stopped
bool HostExpect(const std::string& address);   // the meeting point named a caller: he is called, and may talk to the game
void HostNobody();                             // ... or says that the friend's game took its address back: nobody is called
bool JoinLeft(std::string& code);              // this game left the host of that code, or gave up calling it (true once)
bool JoinMayTell(const std::string& code);     // joining: this PC's router is open for the host's call, its address may be left for him
void JoinTold(const std::string& code);        // ... and has been left: the host's game calls this PC from now on
void SetInvite(const std::string& code);       // this game's invite code ("": none)
bool JoinWantsHost(std::string& code, bool* have, bool* lost = nullptr, uint32_t* call = nullptr);  // joining through that code, and the host's game has not answered or has gone quiet
void JoinCandidates(const std::string& code, const std::string& host, const std::string& lan);
void JoinFailed(const std::string& code, int why);  // 8 the code is not known, 9 the meeting point cannot be reached
void StunResolve();  // the address servers' names are looked up (it can take seconds)

// ---- the controllers
bool RemotePad(input::Pad& p);       // host: the friend's controller for port 1 (false: nobody is in, or no level is in play)
bool PadTaken(const input::Pad& p);  // joined: this PC's own game gets no controller
void Rumble(int port, uint16_t& left, uint16_t& right);  // GameInfo::rumble

// ---- once, before the first frame; when the window is up (the overlay's font); once a frame on the game's thread;
// inside the ImGui frame
void Init();
void Fonts();
void Frame();
void Ui();
extern uint32_t g_friend_rows;  // the most rows a joined player's picture gets (the settings file: friend_rows)
// tests (a script's "!SILENT", "!MUTE", "!DEAF"): this game's line is cut for so many seconds (0: for good);
// what: 1 nothing goes out, 2 nothing comes in, 3 both
void TestCut(int what, double seconds);
bool TestCutNow();  // nothing goes out just now (the meeting point is not reached either)
void TestSpoil();   // tests (a script's "!SPOIL"): the port in use is dead from now on, the PC's line is not
}  // namespace game_net

namespace game_meet {  // meet.cpp: the meeting point, which swaps two games' addresses for an invite code
bool Available();        // a meeting point is set up
// the host: 0 not hosting, 1 asking for a code, 2 the code is there, 3 no code (Note says why)
int HostState();
std::string HostCode();  // "WOLF-4271" ("" none)
std::string Note();
// what a player typed or pasted, as a code: "wolf4271" and " Wolf-4271 " are WOLF-4271 ("": it is no code)
std::string Tidy(const std::string& typed);
void Init();
void LastWords(const std::string& joined_code);  // the game closes: its own code is given up, its address at the game it joined taken back
}  // namespace game_meet

namespace game_pad {  // pad.cpp
void Made(input::Pad& p);  // a controller as read becomes the game's controller 1: the test scripts and the keyboard
}
