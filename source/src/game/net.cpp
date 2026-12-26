// Online co-op: the link between two PCs.
//
// The owner, 2026-12-22: "implement ... peer to peer online coop for it", and the same night: "find a way to do it
// peer to peer without tailscale. research the easiest way to have the best latency, each person on their own
// client, and then implement that, and don't require port forwarding for either party." (An online co-op was in the
// port for three days in November and was taken out for split screen alone; this is its return, with what was
// learnt then.) One PC runs the game: the host. The friend's PC shows the picture the host's game makes for Player 2,
// plays the host's sound and sends its controller; in the host's game he is Player 2 exactly as a second controller
// would be, so every rule of the split screen holds for him.
//
// How the two PCs reach each other, with nothing set on a router and nothing installed beside the game:
//   - Each game asks three address servers on the internet (STUN: a 20 byte question from the game's own socket)
//     what address and port its packets come from as the internet sees them. The same port from all: the router
//     gives this socket one port for every destination, and a packet from the other PC can be let in ("one port for
//     everyone"). Different ports: it gives every destination a port of its own ("a port for each destination").
//   - The host's game leaves that address at the meeting point (meet.cpp: a small service that only swaps
//     addresses) and gets an invite code like WOLF-4271. The friend's game shows the code to the meeting point,
//     gets the host's address and leaves its own.
//   - Both games then send to each other: the friend's game its knocks (type 15), the host's game its rings
//     (type 16). Each router has seen a packet go out to the other PC before one comes in from it, and lets it
//     through. From then on everything goes straight from PC to PC: no relay, no server in between, the shortest
//     way there is.
//   - Who sends first matters (found on 2026-12-23, in the first test between two real networks, with the owner's
//     own connection as the host's): there are routers, a provider's above all, that remember a packet they did
//     not let in. When the PC behind such a router then sends to where that packet came from, the router gives
//     this one conversation another outside port than the one everybody was told, and the two games never meet.
//     (The friend's game knocked the moment it had the host's address; the host's game heard of the friend seconds
//     later, from the meeting point. Every call to the owner's PC failed that way against a friend's ordinary
//     router. It is also what the first online session of November was: "the host's port changed while his friend
//     was calling".) So no packet of a call may reach the other PC's router before that PC has sent one itself:
//       - the friend's game asks the meeting point where the host is without leaving its own address, and sends
//         its knocks as opening packets: with a life of a few hops (the IP header's TTL), enough to pass its own
//         router, which opens for the host's answer, and too few to reach the host's. How many: one more than the
//         first hop with a public address on the way to an address server, which the game finds as tracert does
//         (OpenerTrace); four when no hop answers.
//       - only then it leaves its address for the host. The host's game rings as before, the moment it hears of
//         the caller: its router is open for him from then on, and the friend's is open already.
//       - the friend's game sends knocks that travel the whole way when the first ring has come, which says both
//         that the host's router is open and where the host really is. If none has come twenty seconds after
//         it left its address (its opening packets did not open its own router: a wrong count of hops), it knocks
//         all the same, as it did before. Twenty, because a host that has waited long asks the meeting point
//         only every fifteen, and a question can take seconds on a bad line: by then every host has heard of the
//         caller and has rung.
//       - a game that cannot be rung has nothing to open and knocks at once, as before: one whose router gives
//         every destination a port of its own at random (the host cannot be told the one), and one the address
//         servers do not answer. (A router that counts its ports up can be told ahead, see below, and is opened.)
//     A typed address (a PC of the same network) is knocked at as before, at once.
//     What is left: a call cannot be made when both routers are of the remembering kind and the caller's is
//     further from its PC than its opening packets live (z04 of 2026-12-23: the host's rings arrive first and
//     the caller's router remembers them).
//     And a conversation a router has spoilt stays spoilt for as long as either game sends into it, so no call
//     goes out twice from one port: every joining by code has a socket of its own, and a game that loses the
//     host in the middle calls again from a new one (the socket, "A call never goes out twice from one port").
//   - A router that gives every destination its own port shows the other PC a port nobody was told. So whoever
//     gets a knock or a ring answers to where it came from, not to where it was expected from. Many such routers
//     hand out their ports one after the other, so a game behind one names the port after the highest the address
//     servers saw: the one its first packet to the other PC will get, if nothing else on its network takes a port in
//     between. For that case the other game, if its own router has one port for everyone, tries the six ports
//     after the named one too. (A game behind the other kind tries nothing but the named port: every try would be a
//     new port of its own.) Two routers that count up meet when both guesses are right; a router that hands out
//     ports at random meets only a router that lets in any port of an address it has sent to. What cannot be
//     connected directly ends after half a minute with a message that says so.
//   - Two PCs behind one router (or one provider's shared address): the meeting point gives the friend the host's
//     address on its own network as well, and the friend's game calls both; the first that answers is used.
//   - When packets stop in the middle of a game (an address changed: a router restarted, a provider gave out a new
//     one; or the line only stalled), the friend's game goes on as it was on its port, and beside that calls the
//     host's game again from a new port, the careful way of a first call: both games ask the address servers and
//     the meeting point, the friend's opens its router, the host's rings. Whichever way hears the host first is
//     used. The friend is still Player 2 when they meet again within ten seconds, and joins again by himself
//     after that. (A game joined by a typed address has no meeting point to ask: it knocks on, from the port it
//     has, at the place the host was.)
//
// What goes over the link (UDP, port 27025 when it is free; every packet starts with 'S2T1' and a type):
//   1  the friend's controller, 250 times a second from a thread of its own, with what his PC has to say: the size of
//      his window's picture, the pictures he lost, how long packets wait on the way, whether he can unpack video, his
//      own look settings, volume and character, and his clock (to time the way there and back). And whether anything
//      of the host's still reaches his PC: when nothing has for a second, his packets say so, and the host lets his
//      controller go and counts him as quiet (the pictures he steers by are old; before, a friend whose PC heard
//      nothing walked on with the stick as it was and kept a pause menu of his for the 45 s his own game waits)
//   2  a part of a picture: the picture Player 2's view makes in the host's frame (gpu::g_friend: the lower of two
//      stacked views with his bars, ammunition and arrow; or the whole frame in a scene, a pause or the menus), packed
//      as H.264 video by Windows' own encoder (video.cpp), or as JPEG where a PC has none, in parts of 1200 bytes
//      (with all heads 1262 bytes: under what every kind of internet line carries in one piece). Each part says
//      when the host showed that frame and which controller packet the frame was made with: the friend's PC knows
//      how old a picture is and how long his stick takes.
//   11 a repair packet for a group of parts. Every group has two (the sums P and Q of RAID 6): any two packets of a
//      group, parts or repair packets, can be lost and the group is whole all the same. A picture's parts are dealt
//      out to its groups in turn, so that packets lost one after the other fall into different groups.
//   4  the host's sound, 48 kHz, 5 ms a packet
//   5  leaving, from either side
//   8  the host's state four times a second: a level is in play, a scene shows Player 1's view, the friend's settings
//      as the host's menu has them
//   9  the answer to every sixteenth controller packet, with the host's clock
//   13 refused: another version of the link, somebody is in already, or that game does not host
//   14 the rumble of Player 2's controller
//   15 a knock, from the game that wants in: the invite code's key (0 for a typed address) and its session. Twenty
//      a second while it calls, once a second while it plays (the host's router keeps the way open for it, and an
//      address that changed is known at once). Byte 7: 0, or the life in hops this knock was sent with (an opening
//      packet: it should never arrive; one that does is a knock like any other)
//   16 a ring, from the host: the answer to a knock (to where the knock came from), or the host's own call to the
//      address the meeting point named, ten a second for half a minute
//
// The picture follows the line. The friend's PC reports lost pictures and how much longer than the best case its
// packets take; when either gets bad the host packs less sharply, then smaller, and goes up again when the line is
// clean (Adapt). A lost unit of video means a key picture is asked for. Nothing is ever sent again: what is late is
// worthless.
//
// Who may talk to the game. An address of this PC or of a home network (127.x, 10.x, 172.16 to 31.x, 192.168.x,
// 169.254.x) may always ask: that is the Address row, a friend in the same house. Any other address is read only
// while it is admitted: the meeting point named it as this game's caller, its knock showed this game's invite
// code, or it is the game this PC is calling. A packet from anybody else is dropped unread. The providers' shared
// range (100.64 to 100.127.x) is not a home network: a PC that has such an address itself (one without a router of
// its own, on a provider that shares addresses out) is on one network with the provider's other customers, and
// they are strangers. (It was let in while the link went over a virtual network of that range.) (Tests:
// S2_COOP_ANY=1 reads everybody, S2_COOP_STRICT=1 nobody by his address alone; S2_COOP_SEEN_AS=<address>=<address>
// judges packets from the first as coming from the second, whatever STRICT says; S2_COOP_SHARED_NEAR=1 is the rule
// as it was, with the shared range let in.)
//
// Tests (two copies of the game on one PC; tools\pair.ps1, tools\natsim.py for two routers, tools\meetlocal.py for
// the meeting point):
//   S2_COOP_HOST=1            hosts whatever the setting says
//   S2_COOP_JOIN=<address>    joins there six seconds after the start ("127.0.0.1")
//   S2_COOP_JOIN_CODE=<code>  joins with that invite code; "@<file>": the code is read from that file once it is
//                             there (the test's runner writes the host's code into it)
//   S2_COOP_PORT=<n>          this game's port (27025); S2_COOP_PEER_PORT=<n> the port a typed address is asked at
//   S2_COOP_BIND=<address>    the socket listens on this address only ("127.0.0.1": Windows' firewall does not ask)
//   S2_STUN=<a.b.c.d:port,...>  the address servers ("off": none)
//   S2_OPENER_TTL=<n>         the life of the opening packets in hops, whatever the way to the internet looks like
//                             (0: none are sent and the knocks travel the whole way from the start, as before
//                             2026-12-23)
//   S2_OPEN_HOLD=<ms>         how long a call waits for the host's first ring before it knocks all the same (20000)
//   S2_TEST_FRESH_ASBEFORE=1  one socket for everything, as before 2026-12-23: a joining calls from the game's own
//                             port, and a game that has lost the host looks for it from the port it has
//   S2_TEST_MOVED_ASBEFORE=1  a call during which the host's address changes goes on from the port it has
//   S2_TEST_FAR_ASBEFORE=1    new ports come in a row (as Windows gave them in f02), not far from one another
//   S2_TEST_HELD_ASBEFORE=1   a call that starts over knocks before it has asked the address servers (g15)
//   S2_TEST_SPOIL_AT=<s>[,<s>] joined: so long after the host's game first answered, the port in use is dead both
//                             ways while the PC's line is fine (a script's "!SPOIL"): what a router does to a game
//                             whose conversation it has put on another outside port
//   S2_MEET_URL=<address>     the meeting point (meet.cpp)
//   S2_TEST_NAME=<name>       this PC's name as the other one shows it
//   S2_NET_VIDEO=0            JPEG pictures only
//   S2_NET_PLAIN_VIDEO=1      no graphics card for the video, the processor packs (host) or unpacks (friend)
//   S2_TEST_PACE_ASBEFORE=1   a picture's packets are spread by naps and not by the clock; S2_TEST_PRIORITY_ASBEFORE=1
//                             the link's threads wait for a processor like any other
//   S2_TEST_RATE_ASBEFORE=1   the friend gets no more pictures a second than this game's own Frame rate setting
//   S2_NET_DROP=<per cent>    the joined game loses that share of the picture packets that come in
//   S2_NET_LINE=<delay ms>,<jitter ms>,<loss per cent>[,<stall ms>,<every s>[,<overtaking per cent>[,<burst per cent>]]]
//                             a line like the internet's: every packet this game sends waits the delay and up to the
//                             jitter more, in the order they were sent (a line's queue) but for the share that
//                             overtakes; the loss share never arrives, and after a lost packet the next one is lost
//                             too in the burst share of cases; every so many seconds nothing gets through for the
//                             stall. Given to both copies: the two ways of the line.
//   S2_NET_ROWS=<n>, S2_NET_QUALITY=<n>   the picture's rows and the video's quality, fixed
//   S2_JOIN_DUMP=<file.bmp>, S2_JOIN_DUMPS=<seconds,...>   the picture the joined game shows, at those seconds after
//                             the first one
//   S2_TEST_WINDOW=<w>x<h>    the joined game says its window is this size
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#pragma comment(lib, "iphlpapi.lib")
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <imgui.h>

#include "app/app.h"
#include "audio/audio.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "kernel/kernel.h"
#include "net.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"
#define STBI_WRITE_NO_STDIO
#include "third_party/stb_image_write.h"  // (built in record.cpp)

namespace game_coop {  // coop.cpp
bool InLevel();    // a level is in play
bool SceneNow();   // ... and it shows one view, Player 1's, to both players (a scene, a film)
int Pauser();      // 0 not paused, 1 or 2: whose pause menu is up
float TakeHold();  // Player 1's START in Player 2's pause menu: -1 none, 0 the line alone, up to 1 how far his hold is
void RemotePlayer(bool connected);
void RemoteFrom(uint32_t invert, uint32_t speed, uint32_t volume, uint32_t body);  // the friend's own settings, from his PC
void RemoteForget();
void RemoteNow(uint32_t& invert, uint32_t& speed, uint32_t& volume, uint32_t& body, uint32_t& edits);  // ... as the host's menu has them now
extern uint32_t g_mode_setting;  // 0 off, 1 split screen, 2 online: this PC hosts
extern uint32_t g_p2_invert, g_p2_speed, g_p2_volume;  // this PC's Player 2 settings: its player's own when he joins a game
}  // namespace game_coop
namespace game_skins {
extern uint32_t g_p2_body;
}
namespace game_view {  // view.cpp
float OwnShape();                    // the shape of this PC's picture (width / height)
void SetFriendShape(float aspect);   // the shape of the joined player's picture
void SetFriendRows(uint32_t rows);   // ... and the rows it may have: the frame is drawn large enough for them
}
namespace game_detail {  // detail.cpp
bool On();
void Line(const char* fmt, ...);
std::string PicturesDir();
}
namespace game_record {  // record.cpp
uint32_t Marks(std::string* why);
}
namespace game_watchdog {
void Held();  // watchdog.cpp: a present made while the game stands still on purpose counts as a frame
}
namespace game_video {  // video.cpp: H.264 by the graphics card or by Windows' own encoder and decoder
bool CanEncode();
bool CanDecode();
void CheckCard();
void TriesOver();
bool PackedByCard();
std::string EncoderName();
void DecoderWarm();
const char* DecoderName();
bool Encode(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t pitch, bool key, uint32_t quality, std::vector<uint8_t>& unit, bool& was_key, uint32_t& out_w, uint32_t& out_h);
bool Decode(const uint8_t* unit, size_t size, const std::function<void(const uint8_t* y, const uint8_t* uv, int stride, int w, int h)>& show);
void Nv12ToBgra(const uint8_t* y, const uint8_t* uv, int stride, int w, int h, uint8_t* out, int out_pitch);
void DecoderFlush();
void EncoderClose();
void DecoderClose();
}  // namespace game_video

namespace game_net {
// The most rows the joined player's picture gets (the settings file: friend_rows). His window, the line and the two
// PCs' speed decide below that (Adapt).
uint32_t g_friend_rows = 2160;

namespace {
using Sock = SOCKET;
constexpr Sock kBad = INVALID_SOCKET;
using Clock = std::chrono::steady_clock;
using Ms = std::chrono::milliseconds;

constexpr uint8_t kProtocol = 3;  // both games must have the same: a change to any packet makes it another number
constexpr uint16_t kGamePort = 27025;
constexpr char kMark[4] = {'S', '2', 'T', '1'};
enum : uint8_t { kPad = 1, kPart = 2, kSound = 4, kBye = 5, kState = 8, kEcho = 9, kRepair = 11, kRefuse = 13, kRumble = 14, kKnock = 15, kRing = 16 };
constexpr size_t kChunk = 1200;        // a part of a picture: with its head 1234 bytes, 1262 on the line
constexpr size_t kPartHead = 34;
constexpr size_t kPadBytes = 76, kStateBytes = 24, kKnockBytes = 24, kRingBytes = 48;
constexpr size_t kPadLeast = 72;       // a controller packet without its last two fields (the tests' stand-in for a friend's game sends these)
constexpr int kRepairGroup = 20;       // parts of a JPEG that share two repair packets
constexpr int kVideoRepairGroup = 10;  // ... of a unit of video
constexpr int kKeyRepairGroup = 5;     // ... of a key picture (it is sent when the line has just lost something)
constexpr size_t kVideoLine = 8;       // units waiting to go out at sixty a second (an eighth of a second): more, and the sending cannot keep up
constexpr int kJpegQuality = 70;
// The rows the picture can have, and how sharp it is as video: the encoder's quality (80 is as close to the picture
// as a good JPEG, for a quarter of the data; each step down is a fifth to a quarter less data).
constexpr uint32_t kPictureCols = 4096;  // the widest picture H.264 encoders and decoders take
constexpr uint32_t kRowSteps[] = {480, 600, 720, 900, 1080, 1200, 1440, 1600, 1800, 2160};
constexpr uint32_t kQualitySteps[] = {40, 48, 56, 64, 72, 80};
constexpr int kPadQuiet = 500;         // ms without a controller packet: the friend's sticks and buttons are let go
constexpr int kClientTimeout = 10000;  // ... and this long: he is gone
constexpr int kHostQuiet = 2000;       // joined: ms without anything from the host: the screen says so
constexpr int kHostTimeout = 45000;    // ... and this long: the game is left
constexpr int kConnectTimeout = 20000; // ms without any answer at all from a typed address
constexpr int kCallTimeout = 30000;    // ... from a game found through its invite code, from when its address is known
constexpr int kLinkQuiet = 1000;       // ms without anything from the other PC: the two look for each other again
constexpr int kExpectMs = 30000;       // host: the caller the meeting point named is called this long
constexpr int kAdmitMs = 120000;       // an address that showed the invite code may talk to the game this long after
constexpr int kProbePorts = 6;         // the ports after the expected one that are tried when nothing comes from it
constexpr int kOpenHold = 20000;       // joining: ms after its address was left that a call waits for the host's first ring (the slowest host asks the meeting point every 15 s, and its question can take a few seconds on a bad day)
constexpr int kOpenerLife = 4;         // hops an opening packet lives when the way to the internet does not say
constexpr int kLeaveHold = 2000;       // ms of BACK held to leave a game
constexpr int kJoiningMs = 1200;       // the joiner's "joining" moment before the host's picture is shown
constexpr int kHoldMs = 15;            // joined: a whole unit of video waits this long for the one before it
constexpr uint32_t kAudioFrames = 240; // stereo frames in a sound packet: 5 ms at 48 kHz
constexpr double kPicturesASecond = 60.0;  // the friend's pictures: of a host that draws more frames, this many are his unless he asks for more (Adapt)
constexpr uint32_t kPicturesMost = 240;    // ... and the most he can ask for

template <typename T>
void Put(uint8_t* p, size_t at, T v) {
    std::memcpy(p + at, &v, sizeof v);
}
template <typename T>
T Get(const uint8_t* p, size_t at) {
    T v;
    std::memcpy(&v, p + at, sizeof v);
    return v;
}
void Head(uint8_t* p, uint8_t type) {
    std::memcpy(p, kMark, 4);
    p[4] = type;
}

int64_t MicrosNow() { return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count(); }
uint32_t MsNow() { return uint32_t(MicrosNow() / 1000); }
void Most(std::atomic<uint32_t>& a, uint32_t v) {
    uint32_t was = a.load();
    while (v > was && !a.compare_exchange_weak(was, v)) {}
}

// How long a picture takes to pack (on the host) or to unpack (on the joined PC): the value three quarters of the last
// second's pictures stayed under, in tenths of a millisecond, and 0 for "not known" while that second had fewer than
// thirty pictures. Key pictures are not counted. The first picture of a game takes several times as long as the rest
// (the encoder and the decoder start with it), and a loading screen makes only a few pictures a second: evened out
// over all pictures as it was at first, the encoder's first 21 ms held the picture at 600 rows for two minutes in the
// first test of two copies of the game (2026-12-22), on a PC that packs 600 rows in 2.5 ms.
struct Took {
    std::mutex lock;
    std::deque<std::pair<int64_t, uint32_t>> last;  // when (microseconds), how long (microseconds)
    void Add(uint32_t us) {
        int64_t now = MicrosNow();
        std::lock_guard l(lock);
        last.emplace_back(now, us);
        while (!last.empty() && now - last.front().first > 1000000) last.pop_front();
    }
    void Clear() {
        std::lock_guard l(lock);
        last.clear();
    }
    uint32_t Tenths() {
        int64_t now = MicrosNow();
        std::vector<uint32_t> v;
        {
            std::lock_guard l(lock);
            while (!last.empty() && now - last.front().first > 1000000) last.pop_front();
            if (last.size() < 30) return 0;
            v.reserve(last.size());
            for (const auto& one : last) v.push_back(one.second);
        }
        size_t at = v.size() * 3 / 4;
        std::nth_element(v.begin(), v.begin() + at, v.end());
        return std::max<uint32_t>(1, v[at] / 100);
    }
} g_pack, g_unpack;

bool VideoWanted() {
    static const bool off = std::getenv("S2_NET_VIDEO") && std::atoi(std::getenv("S2_NET_VIDEO")) == 0;
    return !off;
}

std::string IpText(uint32_t ip_be) {
    in_addr a;
    a.s_addr = ip_be;
    char b[32] = "?";
    inet_ntop(AF_INET, &a, b, sizeof b);
    return b;
}
bool SameAddress(const sockaddr_in& a, const sockaddr_in& b) { return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port; }

// Whose packets are read: see the head of this file.
// (an address of this PC or of a home network; the number in the PC's own byte order)
bool HomeRange(uint32_t ip) {
    static const bool shared_near = std::getenv("S2_COOP_SHARED_NEAR") != nullptr;
    if (shared_near && (ip & 0xFFC00000u) == 0x64400000u) return true;
    return (ip >> 24) == 127 || (ip >> 24) == 10 || (ip & 0xFFF00000u) == 0xAC100000u || (ip & 0xFFFF0000u) == 0xC0A80000u || (ip & 0xFFFF0000u) == 0xA9FE0000u;
}
bool RangeAllowed(uint32_t ip_be) {
    static const bool any = std::getenv("S2_COOP_ANY") != nullptr, strict = std::getenv("S2_COOP_STRICT") != nullptr;
    static const std::pair<uint32_t, uint32_t> seen_as = [] {
        std::pair<uint32_t, uint32_t> out{0, 0};
        const char* v = std::getenv("S2_COOP_SEEN_AS");
        const char* eq = v ? std::strchr(v, '=') : nullptr;
        in_addr a{}, b{};
        if (eq && inet_pton(AF_INET, std::string(v, eq).c_str(), &a) == 1 && inet_pton(AF_INET, eq + 1, &b) == 1) out = {ntohl(a.s_addr), ntohl(b.s_addr)};
        return out;
    }();
    if (any) return true;
    uint32_t ip = ntohl(ip_be);
    if (seen_as.first && ip == seen_as.first) return HomeRange(seen_as.second);
    if (strict) return false;
    return HomeRange(ip);
}
struct Admitted {
    std::mutex lock;
    struct One {
        uint32_t ip = 0;
        Clock::time_point until{};
    };
    std::vector<One> list;
    std::atomic<uint32_t> friend_ip{0}, host_ip{0};  // the PC that is in this game, the PC whose game this one is in
} g_admitted;
std::atomic<bool> g_joining{false};  // this game is calling another, or is in it (ClientState, below)
void Admit(uint32_t ip_be, int ms) {
    Clock::time_point now = Clock::now();
    std::lock_guard l(g_admitted.lock);
    auto& list = g_admitted.list;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Admitted::One& o) { return o.until < now || o.ip == ip_be; }), list.end());
    if (list.size() >= 16) list.erase(list.begin());
    list.push_back({ip_be, now + Ms(ms)});
}
bool Allowed(uint32_t ip_be) {
    if (RangeAllowed(ip_be)) return true;
    if (ip_be && (ip_be == g_admitted.friend_ip.load() || ip_be == g_admitted.host_ip.load())) return true;
    Clock::time_point now = Clock::now();
    std::lock_guard l(g_admitted.lock);
    for (const Admitted::One& o : g_admitted.list)
        if (o.ip == ip_be && now < o.until) return true;
    return false;
}
// An address for the log. Logs are sent around, so an address of the internet shows its first half only; its port
// is what a reader of the log needs.
std::string Shown(const sockaddr_in& a) {
    uint32_t ip = ntohl(a.sin_addr.s_addr);
    static const bool strict = std::getenv("S2_COOP_STRICT") != nullptr;
    bool own = (ip >> 24) == 127 || (ip >> 24) == 10 || (ip & 0xFFF00000u) == 0xAC100000u || (ip & 0xFFFF0000u) == 0xC0A80000u || (ip & 0xFFFF0000u) == 0xA9FE0000u;
    char out[48];
    if (own || strict) std::snprintf(out, sizeof out, "%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, unsigned(ntohs(a.sin_port)));
    else std::snprintf(out, sizeof out, "%u.%u.x.x:%u", ip >> 24, (ip >> 16) & 255, unsigned(ntohs(a.sin_port)));
    return out;
}
// "a.b.c.d:port" as an address (false: it is none)
bool Parse(const std::string& text, sockaddr_in& out) {
    size_t colon = text.rfind(':');
    if (colon == std::string::npos) return false;
    int port = std::atoi(text.c_str() + colon + 1);
    in_addr ip{};
    if (port <= 0 || port > 65535 || inet_pton(AF_INET, text.substr(0, colon).c_str(), &ip) != 1 || !ip.s_addr) return false;
    out = {};
    out.sin_family = AF_INET;
    out.sin_addr = ip;
    out.sin_port = htons(uint16_t(port));
    return true;
}

// A name the game's font can show: capital letters, digits and a few signs, twenty at most.
std::string Plain(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (c >= 'a' && c <= 'z') c = uint8_t(c - 32);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ' || c == '.') out += char(c);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (out.size() > 20) out.resize(20);
    return out.empty() ? "PC" : out;
}
// This PC's name, as the other PC's game shows it: Windows' name for it.
std::string MyNameNow() {
    static const std::string name = [] {
        if (const char* test = std::getenv("S2_TEST_NAME")) return Plain(test);
        char b[MAX_COMPUTERNAME_LENGTH + 1] = {};
        DWORD n = sizeof b;
        return GetComputerNameA(b, &n) ? Plain(b) : std::string("PC");
    }();
    return name;
}

// the last thing that went wrong or ended, for the menu; and the same without the other PC's name or the typed
// address in it, for a name or an address that is too wide for the menu's box (menu.cpp, Refresh)
std::mutex g_note_lock;
std::string g_note, g_note_plain;
void Note(const std::string& n, const std::string& plain = std::string()) {
    std::lock_guard l(g_note_lock);
    g_note = n;
    g_note_plain = plain.empty() ? n : plain;
}

// ---- the record of the link (both sides, a line every five seconds while two are connected) -------------------------
struct NetRecord {
    std::atomic<uint32_t> pads{0}, pads_missing{0}, pads_late{0}, pad_gap_ms{0};             // host: controller packets in
    std::atomic<uint32_t> pictures{0}, picture_bytes{0}, encode_us{0}, encode_worst_us{0}, send_us{0}, send_worst_us{0};   // host: pictures out
    std::atomic<uint32_t> video_pictures{0}, keys{0}, keys_asked{0}, fell_behind{0}, left_out{0}, packets_out{0};
    std::atomic<uint32_t> too_close{0}, gap_worst_us{0};  // host: pictures the renderer made too soon after the one before; the longest wait between two it handed over
    std::atomic<uint32_t> video_shown{0}, video_waited{0}, video_us{0}, video_worst_us{0}, keys_in{0}, key_asks{0};  // joiner: unpacked
    std::atomic<uint32_t> sound_dry{0}, sound_mended{0}, sound_late{0}, sound_ahead{0}, sounds{0};
    std::atomic<uint32_t> pads_out{0}, bytes_in{0};
    std::atomic<uint32_t> trip_us{0}, trip_worst_us{0}, trips{0};                              // joiner: there and back
    std::atomic<uint32_t> age_ms{0}, age_worst_ms{0}, ages{0};                                 // joiner: a picture's age when shown
    std::atomic<uint32_t> loop_ms{0}, loop_worst_ms{0}, loops{0};                              // joiner: controller to picture
    std::atomic<uint32_t> shown{0}, strangers{0};
    std::atomic<uint32_t> openers{0};  // joiner: opening packets sent in this call
    // joiner: pictures a newer one replaced before the screen had them, how long a picture waited for the screen,
    // this game's own frame (from one picture's wait to the next), and how the frames waited for pictures
    std::atomic<uint32_t> skipped{0}, shown_again{0}, wait_us{0}, wait_worst_us{0};
    std::atomic<uint32_t> frames{0}, frame_us{0}, frame_worst_us{0}, paced_at_once{0}, paced_out{0}, pace_us{0};
} g_rec;

// ---- the socket ------------------------------------------------------------------------------------------------------
// One UDP socket for everything this game sends and gets. The first is opened the first time online play is touched
// and kept for the whole run, on the game's own port when it is free (only then can this PC host; a second copy of
// the game on one PC gets any free port and can still join): `home`. Hosting, and joining a typed address of the
// same network, go through it.
//
// A call never goes out twice from one port (2026-12-23). A router between a PC and the internet keeps a
// conversation, this PC's port with that address and port, for minutes after its last packet, and the remembering
// kind (the head of this file, "who sends first matters") keeps a spoilt one as well: one that got another outside
// port because the other side's packet came first. A new call from the same port to the same game falls into the
// old conversation and fails as the last one ended. Seen in two test games (d17, d17m): a router gave its game a
// new outside port in the middle of play, the other game's packets from before arrived first at the new place,
// and from then on the two could not find each other; a friend who then joined again with the code, from his
// game's usual port, could not either, for as long as either game went on trying (each try keeps the routers'
// memory alive). So:
//   - every joining by code opens a socket of its own, on a port this game has not had and none near one it had
//     (FarPort; `sock`; `home` rests meanwhile and is the game's again when the joining ends);
//   - when nothing has come from the host's game for a second in the middle of play, the joined game goes on as
//     it was on its port (`old`: its controller packets and knocks, as before, for a line that only stalled), and
//     beside that makes the call again from a new port, the careful way of a first call: where is the host now,
//     opening packets, this PC's new address for the host, knocks when its ring comes. Whichever hears the host
//     first is the game's socket from then on, and the other is closed;
//   - a call during which the meeting point names another address for the host after this PC's own was left
//     starts over from another new port: the host may have rung from its new address before this PC's router was
//     open for it, and a remembering router has spoilt that conversation too.
// The host needs none of it: the port its caller comes from is new, so the conversation is.
// (Only the receiving thread closes a socket: nobody else may hold a handle that is gone.)
// (Tests: S2_TEST_FRESH_ASBEFORE=1 is the game as it was, one socket for everything; S2_TEST_MOVED_ASBEFORE=1 has
// the new ports and not the third point; S2_TEST_FAR_ASBEFORE=1 takes its new ports in a row, as Windows gave
// them in f02. Shown on the real internet with the owner's own line on one side, whose provider is of the
// remembering kind: tools\realhost.sh and tools\realjoin.sh with a stand-in whose port changes in the middle,
// runs real6, real7, rj4 and rj5 of 2026-12-23: back after 1.2 to 2.2 s.)
struct Link {
    std::atomic<Sock> sock{kBad};  // the socket in use
    Sock home = kBad;              // the first one (never closed)
    std::atomic<Sock> old{kBad};   // joined: the socket of before a new one, while both ways are tried
    std::atomic<uint16_t> port{0}; // sock's port
    uint16_t home_port = 0, old_port = 0;
    std::atomic<uint32_t> epoch{0};  // goes up when `sock` becomes another socket: a packet made for the one before is not sent from this one
    std::vector<Sock> retired;       // sockets nobody uses any more, for the receiving thread to close (send_lock)
    bool own_port = false;
    uint32_t instance = 0;  // this run's number: a game knows its own hellos by it
    std::once_flag once;
    std::atomic<bool> open{false};
    std::mutex send_lock;   // every packet out: an opening packet changes the socket's life in hops for itself alone
    int life = 128;         // the life in hops Windows gives this socket's packets
    std::atomic<int> opener_life{0};   // what OpenerTrace found (0: not known yet)
    std::atomic<uint32_t> traces{0};
} g_link;

uint16_t GamePort() {
    static const uint16_t port = std::getenv("S2_COOP_PORT") ? uint16_t(std::atoi(std::getenv("S2_COOP_PORT"))) : kGamePort;
    return port;
}
uint16_t PeerPort() {
    static const uint16_t port = std::getenv("S2_COOP_PEER_PORT") ? uint16_t(std::atoi(std::getenv("S2_COOP_PEER_PORT"))) : kGamePort;
    return port;
}

// The threads of the link get a processor as soon as they have something to do. Those that wait for a packet or for
// the clock work a few microseconds at a time: on a PC whose cores are all busy (a recording, a browser, another game) a
// thread like any other waits fifteen milliseconds for its turn, and a picture passes through five of them. The two
// that pack and unpack come next, before the games' own drawing.
void FirstInLine(bool network) {
    static const bool as_before = std::getenv("S2_TEST_PRIORITY_ASBEFORE") != nullptr;  // (tests: the twin)
    if (!as_before) SetThreadPriority(GetCurrentThread(), network ? THREAD_PRIORITY_HIGHEST : THREAD_PRIORITY_ABOVE_NORMAL);
}

Sock Bind(uint16_t port) {
    Sock s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == kBad) return kBad;
    // Room for whole pictures in the socket: Windows keeps 64 kB of what has come in and not been read yet, less than
    // one key picture. (Found in November: while the joined game unpacked one picture the next one's packets found
    // no room.)
    int room = 4 * 1024 * 1024;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&room), sizeof room);
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&room), sizeof room);
    // A packet sent to a PC whose game is not running comes back as an error on the next read of a UDP socket
    // (Windows: "connection reset"); every PC of the network is asked once a second, so that is switched off.
    BOOL off = FALSE;
    DWORD ret = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &off, sizeof off, nullptr, 0, &ret, nullptr, nullptr);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (const char* only = std::getenv("S2_COOP_BIND")) inet_pton(AF_INET, only, &a.sin_addr);
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        closesocket(s);
        return kBad;
    }
    DWORD t = 20;  // (a read waits this long at most: the thread has other things to look after)
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof t);
    return s;
}

// Every packet of the game leaves here. `life`: 0, or the hops this one packet may live (an opening packet).
// `epoch`: kAnyEpoch, or the socket's number the packet was made for (one that waited in the test line's queue
// while the game took a new port is dropped: sent from the new port it would be the first packet of a call, at
// full life).
constexpr uint32_t kAnyEpoch = 0xFFFFFFFFu;
std::atomic<Sock> g_spoilt{kBad};  // tests ("!SPOIL"): nothing leaves this socket and nothing that comes to it is read
void RawSend(const void* data, size_t n, const sockaddr_in& to, int life = 0, uint32_t epoch = kAnyEpoch) {
    std::lock_guard l(g_link.send_lock);
    const Sock s = g_link.sock.load();
    if (s == kBad || s == g_spoilt.load() || (epoch != kAnyEpoch && epoch != g_link.epoch.load())) return;
    if (life > 0) {
        DWORD hops = DWORD(life);
        if (setsockopt(s, IPPROTO_IP, IP_TTL, reinterpret_cast<const char*>(&hops), sizeof hops) != 0) return;  // (never with a full life by mistake)
    }
    sendto(s, static_cast<const char*>(data), int(n), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
    if (life > 0) {
        DWORD hops = DWORD(g_link.life);
        setsockopt(s, IPPROTO_IP, IP_TTL, reinterpret_cast<const char*>(&hops), sizeof hops);
    }
}
bool CutOut();
// ... and a packet from the port of before (joined, while the call from a new port is on its way)
void OldSend(const void* data, size_t n, const sockaddr_in& to) {
    if (CutOut()) return;
    std::lock_guard l(g_link.send_lock);
    const Sock s = g_link.old.load();
    if (s != kBad && s != g_spoilt.load()) sendto(s, static_cast<const char*>(data), int(n), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
}

bool FreshPorts() {
    static const bool on = std::getenv("S2_TEST_FRESH_ASBEFORE") == nullptr;  // (tests: the twin, one socket for everything)
    return on;
}
void StunFresh();
// A socket on a port of Windows' range for programs' own sockets (49152 to 65535), picked at random and at least
// 32 away from every port this game has had in this run. Windows itself hands its ports out in a row (64636, then
// 64637: test game f02), and the host's game rings the six ports after the one it was told when no knock comes
// (HostTick): a remembering router keeps those rings in mind for the ports they came to, and a new socket that got
// one of those ports would begin in a spoilt conversation.
Sock FarPort() {
    static std::mutex lock;
    static std::vector<uint16_t> had;
    static uint32_t seed = 0;
    std::lock_guard l(lock);
    // (Tests, the twin: Windows' own choice as it was in f02, a row. The first socket is Windows' to pick, each
    // later one is on the port after the last, or Windows' pick again when that one is taken.)
    static const bool as_before = std::getenv("S2_TEST_FAR_ASBEFORE") != nullptr;
    if (as_before) {
        static uint16_t last = 0;
        Sock s = last && last < 65535 ? Bind(uint16_t(last + 1)) : kBad;
        if (s == kBad) s = Bind(0);
        sockaddr_in a{};
        int len = sizeof a;
        if (s != kBad && getsockname(s, reinterpret_cast<sockaddr*>(&a), &len) == 0) last = ntohs(a.sin_port);
        return s;
    }
    if (!seed) seed = (g_link.instance ^ uint32_t(MicrosNow()) ^ GetCurrentProcessId() * 2654435761u) | 1;
    if (had.empty()) had.push_back(g_link.home_port);
    for (int i = 0; i < 64; i++) {
        seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
        const uint16_t port = uint16_t(49152 + seed % (65535 - 49152 - 8));
        bool beside = false;  // (not "near": that word is Windows' own)
        for (uint16_t h : had) beside |= std::abs(int(port) - int(h)) < 32;
        if (beside) continue;
        Sock s = Bind(port);
        if (s == kBad) continue;  // (taken, or one Windows keeps for something else)
        had.push_back(port);
        return s;
    }
    return Bind(0);  // (Windows' own choice, if none of those could be had)
}
// The game takes a new port (see above). `keep`: the socket in use stays open as the port of before (if there is
// none yet); else it is closed, unless it is the game's first. false: Windows gave no socket, and nothing changed.
bool FreshPort(bool keep) {
    Sock s = FarPort();
    if (s == kBad) {
        LOGE("net: no new UDP socket could be opened (%d): the game goes on with the port it has", WSAGetLastError());
        return false;
    }
    sockaddr_in a{};
    int len = sizeof a;
    getsockname(s, reinterpret_cast<sockaddr*>(&a), &len);
    {
        std::lock_guard l(g_link.send_lock);
        const Sock was = g_link.sock.load();
        if (keep && g_link.old.load() == kBad) g_link.old = was, g_link.old_port = g_link.port.load();
        else if (was != g_link.home && was != kBad) g_link.retired.push_back(was);
        g_link.sock = s;
        g_link.port = ntohs(a.sin_port);
        g_link.epoch++;
    }
    StunFresh();  // (what the address servers said was the other port's)
    return true;
}
// The port of before is given up (the call from the new port got through), or `back`: it is the game's again and
// the new one is given up (the old way works after all).
void OldPort(bool back) {
    {
        std::lock_guard l(g_link.send_lock);
        const Sock old = g_link.old.exchange(kBad);
        if (old == kBad) return;
        if (!back) {
            if (old != g_link.home) g_link.retired.push_back(old);
            return;
        }
        const Sock was = g_link.sock.load();
        if (was != g_link.home && was != kBad) g_link.retired.push_back(was);
        g_link.sock = old;
        g_link.port = g_link.old_port;
        g_link.epoch++;
    }
    StunFresh();
}
// A joining is over: the game's first socket is the one in use again.
void HomePort() {
    {
        std::lock_guard l(g_link.send_lock);
        const Sock old = g_link.old.exchange(kBad), was = g_link.sock.load();
        if (old != kBad && old != g_link.home) g_link.retired.push_back(old);
        if (was == g_link.home || g_link.home == kBad) return;
        if (was != kBad) g_link.retired.push_back(was);
        g_link.sock = g_link.home;
        g_link.port = g_link.home_port;
        g_link.epoch++;
    }
    StunFresh();
}

void Recv();
void LineStart();
bool OpenLink() {
    std::call_once(g_link.once, [] {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            LOGE("net: Windows' network could not be started");
            return;
        }
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        g_link.instance = uint32_t(t.QuadPart) * 2654435761u ^ GetCurrentProcessId() ^ uint32_t(MicrosNow());
        Sock s = Bind(GamePort());
        g_link.own_port = s != kBad;
        if (s == kBad) s = Bind(0);
        if (s == kBad) {
            LOGE("net: no UDP socket could be opened (%d)", WSAGetLastError());
            return;
        }
        sockaddr_in a{};
        int len = sizeof a;
        getsockname(s, reinterpret_cast<sockaddr*>(&a), &len);
        g_link.port = g_link.home_port = ntohs(a.sin_port);
        {
            DWORD hops = 0;
            int size = sizeof hops;
            if (getsockopt(s, IPPROTO_IP, IP_TTL, reinterpret_cast<char*>(&hops), &size) == 0 && hops >= 16 && hops <= 255) g_link.life = int(hops);
        }
        g_link.home = s;
        g_link.sock = s;
        g_link.open = true;
        LineStart();
        std::thread(Recv).detach();
        LOGR("net: online play uses UDP port %u%s", unsigned(g_link.port.load()), g_link.own_port ? "" : " (the game's own port is taken on this PC, by another copy of the game)");
    });
    return g_link.open.load();
}
// Tests: this game's line is cut (a script's "!SILENT", "!MUTE" and "!DEAF", pad.cpp): nothing goes out, nothing comes
// in, or both, for so many seconds or for good. What an online game sees when a PC's internet connection drops, or
// when a router on the way stops passing one direction. The meeting point is cut with the sending (meet.cpp asks).
std::atomic<int64_t> g_cut_out{0}, g_cut_in{0};  // the moment (MicrosNow) until which; 0: not cut
bool CutOut() {
    int64_t until = g_cut_out.load(std::memory_order_relaxed);
    return until && MicrosNow() < until;
}
bool CutIn() {
    int64_t until = g_cut_in.load(std::memory_order_relaxed);
    return until && MicrosNow() < until;
}

// Tests: the line between two copies of the game on one PC is perfect (nothing waits, nothing is lost), and no
// line between two homes is. S2_NET_LINE (the head of this file) makes this game's sending like a real one's: a packet
// is kept for its delay and sent by a thread of its own when it is due. The jitter is a queue's: the wait goes up and
// down from packet to packet and the packets keep their order, as they do on one path through the internet; the
// share that overtakes gets a wait of its own and can pass the packets before it.
struct Line {
    bool on = false;
    int delay = 0, jitter = 0, loss = 0, stall = 0, every = 0;  // ms, ms, hundredths of a per cent, ms, s
    int overtake = 0, burst = 0;                                // hundredths of a per cent
    bool lost_last = false;
    int64_t last_due = 0;
    struct Item {
        int64_t due = 0;
        uint64_t order = 0;
        uint32_t epoch = 0;  // the socket it was given to the line for
        sockaddr_in to{};
        std::vector<uint8_t> bytes;
        bool operator>(const Item& o) const { return due != o.due ? due > o.due : order > o.order; }
    };
    std::mutex lock;
    std::condition_variable cv;
    std::vector<Item> heap;
    uint64_t order = 0;
    uint32_t seed = 0x2545F491;
    int64_t began = 0;
    std::atomic<uint32_t> sent{0}, lost{0}, stalled{0}, longest{0};
} g_line;
uint32_t LineRandom() {  // (under g_line.lock)
    g_line.seed ^= g_line.seed << 13, g_line.seed ^= g_line.seed >> 17, g_line.seed ^= g_line.seed << 5;
    return g_line.seed;
}
void LineThread() {
    FirstInLine(true);
    std::unique_lock l(g_line.lock);
    for (;;) {
        if (g_line.heap.empty()) {
            g_line.cv.wait(l);
            continue;
        }
        int64_t now = MicrosNow(), due = g_line.heap.front().due;
        if (due > now) {
            g_line.cv.wait_for(l, std::chrono::microseconds(due - now));
            continue;
        }
        std::pop_heap(g_line.heap.begin(), g_line.heap.end(), std::greater<>());
        Line::Item item = std::move(g_line.heap.back());
        g_line.heap.pop_back();
        l.unlock();
        if (!CutOut()) RawSend(item.bytes.data(), item.bytes.size(), item.to, 0, item.epoch);
        l.lock();
    }
}
void LineStart() {
    const char* v = std::getenv("S2_NET_LINE");
    if (!v || !*v) return;
    double f[7] = {};
    int count = 0;
    for (const char* p = v; p && *p && count < 7; p = std::strchr(p, ',') ? std::strchr(p, ',') + 1 : nullptr) f[count++] = std::atof(p);
    g_line.delay = std::clamp(int(f[0]), 0, 2000), g_line.jitter = std::clamp(int(f[1]), 0, 2000);
    g_line.loss = std::clamp(int(f[2] * 100.0 + 0.5), 0, 10000);
    g_line.stall = std::clamp(int(f[3]), 0, 60000), g_line.every = std::clamp(int(f[4]), 0, 3600);
    g_line.overtake = std::clamp(int(f[5] * 100.0 + 0.5), 0, 10000), g_line.burst = std::clamp(int(f[6] * 100.0 + 0.5), 0, 9900);
    g_line.began = MicrosNow();
    g_line.seed ^= GetCurrentProcessId() * 2654435761u;
    if (!g_line.seed) g_line.seed = 1;
    g_line.on = true;
    std::thread(LineThread).detach();
    LOGR("net: test: this game's packets go over a made-up line: %d ms and up to %d ms more, %.2f%% of them overtaking, %.2f%% lost (after a lost one the next too in %.0f%% of cases)%s", g_line.delay,
         g_line.jitter, g_line.overtake / 100.0, g_line.loss / 100.0, g_line.burst / 100.0,
         g_line.stall && g_line.every ? (", nothing for " + std::to_string(g_line.stall) + " ms every " + std::to_string(g_line.every) + " s").c_str() : "");
}
void LineTick(Clock::time_point now) {  // (the receiving thread, every 20 ms)
    static Clock::time_point said = now;
    if (!g_line.on || now - said < std::chrono::seconds(10)) return;
    said = now;
    uint32_t sent = g_line.sent.exchange(0), lost = g_line.lost.exchange(0), stalled = g_line.stalled.exchange(0), longest = g_line.longest.exchange(0);
    if (sent) LOGI("net: test line, last 10 s: %u packets given to it, %u of them lost, %u more in a stall, %u waiting at most", sent, lost, stalled, longest);
}
void SendTo(const sockaddr_in& to, const void* data, size_t n) {
    if (g_link.sock == kBad || CutOut()) return;
    {   // no packet may be longer than every kind of internet line carries in one piece (1280 bytes with the two
        // heads is the least a line must carry): a longer one would be cut in two on the way, and one lost half
        // loses both
        static std::atomic<bool> said{false};
        if (n > 1252 && !said.exchange(true)) LOGE("net: a packet of %zu bytes (type %u) is longer than every line carries in one piece", n, n > 4 ? unsigned(static_cast<const uint8_t*>(data)[4]) : 0u);
    }
    if (!g_line.on) {
        RawSend(data, n, to);
        return;
    }
    int64_t now = MicrosNow();
    {
        std::lock_guard l(g_line.lock);
        g_line.sent++;
        if (g_line.stall && g_line.every) {
            int64_t in = (now - g_line.began) % (int64_t(g_line.every) * 1000000);
            if (in < int64_t(g_line.stall) * 1000 && now - g_line.began > int64_t(g_line.every) * 1000000) {
                g_line.stalled++;
                return;
            }
        }
        if (int(LineRandom() % 10000) < (g_line.lost_last && g_line.burst ? g_line.burst : g_line.loss)) {
            g_line.lost++;
            g_line.lost_last = true;
            return;
        }
        g_line.lost_last = false;
        Line::Item item;
        item.due = now + int64_t(g_line.delay) * 1000 + (g_line.jitter ? int64_t(LineRandom() % uint32_t(g_line.jitter * 1000 + 1)) : 0);
        if (g_line.overtake && int(LineRandom() % 10000) < g_line.overtake) {
        } else {
            item.due = std::max(item.due, g_line.last_due + 1);  // (the queue: none before the one sent before it)
            g_line.last_due = item.due;
        }
        item.order = g_line.order++;
        item.epoch = g_link.epoch.load();
        item.to = to;
        item.bytes.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + n);
        g_line.heap.push_back(std::move(item));
        std::push_heap(g_line.heap.begin(), g_line.heap.end(), std::greater<>());
        Most(g_line.longest, uint32_t(g_line.heap.size()));
    }
    g_line.cv.notify_one();
}
sockaddr_in Address(uint32_t ip_be, uint16_t port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = ip_be;
    a.sin_port = htons(port);
    return a;
}

// ---- how this PC's game port looks from outside ----------------------------------------------------------------------
// See the head of this file. An address server answers a 20 byte question (RFC 5389, a binding request) with the
// address and port it saw the question come from. Three are asked from the game's own socket, all at the same
// moment (a round), every five seconds while somebody needs the answer (a host nobody is in yet, a game that is
// calling, two games that have lost each other, the menu's rows): that also keeps the router's entry for the socket
// alive, and a port that changes is known within seconds. (The owner's first online session, 2026-11-26: the host's
// port as seen from outside changed from 27025 to 22611 while his friend was calling the old one.) Only the answers
// of one round are compared with each other: a port that changed between two rounds is a change, not "a port for
// each destination". The questions do not go through the test line: they are not on the way between the two games.
struct Stun {
    std::mutex lock;
    struct Server {
        std::string host, port;
        sockaddr_in at{};
        bool resolved = false;
        uint8_t id[12] = {};        // the question on its way
        uint32_t asked_round = 0;   // ... and the round it belongs to
        uint32_t ip = 0;            // what it answered: this PC's address (network order) and port from outside
        uint16_t seen_port = 0;
        uint32_t round = 0;         // the round that answer belongs to
        Clock::time_point answered{};
    };
    std::vector<Server> servers;
    bool set = false, off = false;
    Clock::time_point asked{}, first_asked{}, resolve_tried{};
    uint32_t asks = 0, round = 0;
    // What the last round that is settled said (a round is settled when every server asked has answered, or a
    // second after it was asked): the address and port from outside (the highest port, when they differ), and the
    // kind of connection.
    struct Result {
        int kind = 0;
        uint32_t ip = 0, round = 0;
        uint16_t port = 0;
        Clock::time_point at{};
    } result;
    std::string said;
    std::atomic<int64_t> wanted{0};  // (ms on the steady clock) somebody needs the answer until then
    std::atomic<int> kind{0};        // 0 not known yet, 1 one port for everyone, 2 a port for each destination, 3 the servers do not answer
    std::atomic<bool> counting{false};  // kind 2: the ports seen lie close together (a router that counts them up: the next can be told ahead)
} g_stun;
int64_t SteadyMs() { return std::chrono::duration_cast<Ms>(Clock::now().time_since_epoch()).count(); }
void StunWant(int ms = 12000) { g_stun.wanted = SteadyMs() + ms; }

void StunSetup() {  // (g_stun.lock is held)
    if (g_stun.set) return;
    g_stun.set = true;
    std::string list = "stun.l.google.com:19302,stun.cloudflare.com:3478,stun1.l.google.com:19302";
    if (const char* v = std::getenv("S2_STUN")) list = v;
    if (list == "off") {
        g_stun.off = true;
        return;
    }
    size_t at = 0;
    while (at < list.size()) {
        size_t comma = list.find(',', at);
        std::string one = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
        at = comma == std::string::npos ? list.size() : comma + 1;
        size_t colon = one.rfind(':');
        if (one.empty() || colon == std::string::npos) continue;
        Stun::Server s;
        s.host = one.substr(0, colon), s.port = one.substr(colon + 1);
        g_stun.servers.push_back(s);
    }
}
// The servers' names are looked up (this can take seconds: never on the receiving thread; meet.cpp's thread does
// it, five times a second: nothing happens when all are known, and a name that was not found is tried again after
// three seconds).
void StunResolveNow() {
    std::vector<std::pair<size_t, Stun::Server>> todo;
    {
        std::lock_guard l(g_stun.lock);
        StunSetup();
        Clock::time_point now = Clock::now();
        if (g_stun.resolve_tried != Clock::time_point{} && now - g_stun.resolve_tried < std::chrono::seconds(3)) return;
        for (size_t i = 0; i < g_stun.servers.size(); i++)
            if (!g_stun.servers[i].resolved) todo.push_back({i, g_stun.servers[i]});
        if (todo.empty()) return;
        g_stun.resolve_tried = now;
    }
    for (auto& [i, s] : todo) {
        addrinfo hints{}, *found = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        if (getaddrinfo(s.host.c_str(), s.port.c_str(), &hints, &found) == 0 && found) {
            std::lock_guard l(g_stun.lock);
            std::memcpy(&g_stun.servers[i].at, found->ai_addr, sizeof(sockaddr_in));
            g_stun.servers[i].resolved = true;
        }
        if (found) freeaddrinfo(found);
    }
}
// The newest round is settled, if it can be (g_stun.lock is held).
void StunSettle(Clock::time_point now) {
    Stun::Result& r = g_stun.result;
    std::string ports;
    if (g_stun.off) r.kind = 3;
    else {
        if (!g_stun.round || r.round == g_stun.round) return;
        int asked = 0, got = 0;
        bool same = true;
        const Stun::Server *first = nullptr, *high = nullptr;
        uint16_t low = 65535;
        for (const Stun::Server& s : g_stun.servers) {
            if (!s.resolved || s.asked_round != g_stun.round) continue;
            asked++;
            if (s.round != g_stun.round) continue;  // (its answer to this round's question is not in)
            got++;
            if (!first) first = &s;
            else same &= s.ip == first->ip && s.seen_port == first->seen_port;
            if (!high || s.seen_port > high->seen_port) high = &s;
            low = std::min(low, s.seen_port);
            ports += (ports.empty() ? "" : ", ") + std::to_string(s.seen_port);
        }
        if (!(asked > 0 && got == asked) && now - g_stun.asked < Ms(1000)) return;  // (answers are still on their way)
        r.round = g_stun.round;
        if (got) {
            // (one answer alone cannot say whether every destination gets the same port: what was known stands)
            r.kind = got >= 2 ? (same ? 1 : 2) : (r.kind == 2 ? 2 : 1);
            if (got >= 2) g_stun.counting = !same && high->seen_port - low <= 16;
            r.ip = high->ip, r.port = high->seen_port, r.at = now;
        } else if (r.at == Clock::time_point{} || now - r.at > std::chrono::seconds(12)) {
            r.ip = 0;
            r.kind = g_stun.asks >= 3 ? 3 : (r.kind == 3 ? 3 : 0);
        }
    }
    g_stun.kind = r.kind;
    std::string line;
    if (r.kind == 1) line = "this game's port " + std::to_string(g_link.port.load()) + " is port " + std::to_string(r.port) + " from outside for every destination: a friend's game can be let in directly";
    else if (r.kind == 2)
        line = "this game's port " + std::to_string(g_link.port.load()) + " is another port from outside for each destination (" + ports +
               "): a friend's game gets in only if his own router is the open kind, or if this router counts its ports up";
    else if (r.kind == 3) line = g_stun.off ? "no address servers are set up" : "the address servers do not answer (no internet connection, or something keeps the game's packets back)";
    if (!line.empty() && line != g_stun.said) LOGR("net: internet: %s", line.c_str()), g_stun.said = line;
}
// the receiving thread, fifty times a second
void StunTick(Clock::time_point now) {
    if (SteadyMs() >= g_stun.wanted.load() || g_link.sock == kBad) return;
    std::lock_guard l(g_stun.lock);
    StunSetup();
    StunSettle(now);
    if (g_stun.off) return;
    // (the first questions a second apart: one may get lost, and the answer is wanted soon; then every ten seconds,
    // which also keeps the router from forgetting the port: the quickest to forget keep one for half a minute.
    // Every second for as long as there is no answer at all: a line that was down is back at some moment, and a
    // game that calls again from a new port needs its address then, not up to ten seconds later.)
    if (now - g_stun.asked < (g_stun.asks < 3 || !g_stun.result.ip ? Ms(1000) : Ms(10000))) return;
    bool any = false;
    for (const Stun::Server& s : g_stun.servers) any |= s.resolved;
    if (!any) return;  // (their names are still being looked up)
    if (g_stun.asked == Clock::time_point{} || now - g_stun.asked > std::chrono::seconds(30)) g_stun.first_asked = now, g_stun.asks = 0;
    g_stun.asked = now;
    g_stun.asks++;
    g_stun.round++;
    for (size_t i = 0; i < g_stun.servers.size(); i++) {
        Stun::Server& s = g_stun.servers[i];
        if (!s.resolved) continue;
        uint8_t ask[20] = {0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xA4, 0x42};
        s.id[0] = 'S', s.id[1] = '2', s.id[2] = uint8_t(i);
        uint64_t r = uint64_t(MicrosNow()) * 6364136223846793005ull + g_link.instance + i * 0x9E3779B97F4A7C15ull;
        for (int k = 3; k < 12; k++) r = r * 6364136223846793005ull + 1442695040888963407ull, s.id[k] = uint8_t(r >> 56);
        s.asked_round = g_stun.round;
        std::memcpy(ask + 8, s.id, 12);
        if (!CutOut()) RawSend(ask, sizeof ask, s.at);
    }
}
// An address server's answer on the game's socket? (true: the packet was one of theirs and is done with)
bool StunAnswer(const uint8_t* b, int n, const sockaddr_in& from) {
    if (n < 20 || b[0] != 0x01 || b[1] != 0x01 || b[4] != 0x21 || b[5] != 0x12 || b[6] != 0xA4 || b[7] != 0x42) return false;
    std::lock_guard l(g_stun.lock);
    size_t which = b[10];
    if (b[8] != 'S' || b[9] != '2' || which >= g_stun.servers.size()) return true;
    Stun::Server& s = g_stun.servers[which];
    if (std::memcmp(b + 8, s.id, 12) != 0 || !SameAddress(from, s.at)) return true;  // (not the answer to the question on its way)
    for (int at = 20; at + 4 <= n;) {
        int type = b[at] << 8 | b[at + 1], size = b[at + 2] << 8 | b[at + 3];
        if (type == 0x0020 && size >= 8 && at + 12 <= n && b[at + 5] == 0x01) {  // XOR-MAPPED-ADDRESS, IPv4
            s.seen_port = uint16_t((b[at + 6] << 8 | b[at + 7]) ^ 0x2112);
            uint8_t ip[4] = {uint8_t(b[at + 8] ^ 0x21), uint8_t(b[at + 9] ^ 0x12), uint8_t(b[at + 10] ^ 0xA4), uint8_t(b[at + 11] ^ 0x42)};
            std::memcpy(&s.ip, ip, 4);
            s.answered = Clock::now();
            s.round = s.asked_round;
            StunSettle(s.answered);
            return true;
        }
        at += 4 + ((size + 3) & ~3);
    }
    return true;
}
// The two games have lost each other: what the address servers said before no longer counts (this PC's address may
// be what changed), and they are asked again at once.
void StunFresh() {
    std::lock_guard l(g_stun.lock);
    g_stun.result = {};
    g_stun.result.round = g_stun.round;
    if (!g_stun.off) g_stun.kind = 0;
    g_stun.asked = Clock::time_point{};
    g_stun.asks = 0;
}
// Where the other game has to send to reach this one (false: not known, or not for a minute). With one port for
// every destination: that port. With a port for each destination the ports the address servers saw are theirs
// alone, and the one the other game will get does not exist yet: a router that counts its ports up gives it the
// next one, so that one is named, the highest seen plus one. (The other game tries the six after it as well, if its
// own router is the kind that can: something else on this PC's network may take a port in between.)
bool Outside(sockaddr_in& out) {
    std::lock_guard l(g_stun.lock);
    const Stun::Result& r = g_stun.result;
    if (!r.ip || Clock::now() - r.at > std::chrono::seconds(60)) return false;
    out = {};
    out.sin_family = AF_INET;
    out.sin_addr.s_addr = r.ip;
    out.sin_port = htons(uint16_t(r.kind == 2 && r.port < 65535 ? r.port + 1 : r.port));
    return true;
}

// ---- the opening packets' life ---------------------------------------------------------------------------------------
// See the head of this file ("who sends first matters"). A joining game's first knocks must pass this PC's own
// router, or routers (one at home, one at the provider), and die before they reach the host's. How many hops that
// is the game finds as tracert does, with Windows' own helper (no administrator's rights, no window of the
// firewall): an echo request towards an address server with a life of 1, 2, 3 ... hops; each router on the way
// that ends its life says so, with its own address. Routers inside a home or a provider's network have addresses
// that are not the internet's (10.x, 172.16 to 31.x, 192.168.x; 100.64 to 100.127.x, the providers' shared range);
// the first hop with a public address is outside every router that rewrites addresses. One hop more than that is
// the life: a router that answers with a public address may still be the rewriting one itself. No public hop
// among the first eight, or no answer from any (some networks say nothing): four hops, which passes a home
// router and a provider's behind it, and ends long before a PC in another network. The log has the kinds of the
// hops and never an address.
int HopKind(uint32_t ip_be) {  // 0 this PC itself, 1 a home network, 2 the providers' shared range, 3 public
    uint32_t ip = ntohl(ip_be);
    if ((ip >> 24) == 127 || (ip >> 24) == 0) return 0;
    if ((ip >> 24) == 10 || (ip & 0xFFF00000u) == 0xAC100000u || (ip & 0xFFFF0000u) == 0xC0A80000u || (ip & 0xFFFF0000u) == 0xA9FE0000u) return 1;
    // (100.64.0.0/10, and what providers' equipment also answers from: 192.0.0.0/24 and 198.18.0.0/15)
    if ((ip & 0xFFC00000u) == 0x64400000u || (ip & 0xFFFFFF00u) == 0xC0000000u || (ip & 0xFFFE0000u) == 0xC6120000u) return 2;
    if ((ip >> 28) >= 14) return 2;  // (not an address of a PC or a router at all)
    return 3;
}
int OpenerLife() {
    static const int fixed = std::getenv("S2_OPENER_TTL") ? std::clamp(std::atoi(std::getenv("S2_OPENER_TTL")), 0, 64) : -1;
    if (fixed >= 0) return fixed;
    int found = g_link.opener_life.load();
    return found ? found : kOpenerLife;
}
void OpenerTrace() {
    if (std::getenv("S2_OPENER_TTL")) {
        LOGR("net: this PC's opening packets live for %d hops (set by the test)%s", OpenerLife(), OpenerLife() ? "" : ": none are sent, the knocks travel the whole way from the start");
        return;
    }
    uint32_t mine = ++g_link.traces;
    std::thread([mine] {
        sockaddr_in to{};
        bool have = false;
        for (int tries = 0; tries < 30 && !have; tries++) {  // (an address server's address: the meeting point's thread looks them up)
            {
                std::lock_guard l(g_stun.lock);
                for (const Stun::Server& s : g_stun.servers)
                    if (s.resolved && !have) to = s.at, have = true;
            }
            if (!have) std::this_thread::sleep_for(Ms(100));
        }
        HANDLE icmp = have ? IcmpCreateFile() : INVALID_HANDLE_VALUE;
        if (icmp == INVALID_HANDLE_VALUE) {
            LOGR("net: the way to the internet could not be looked at (%s): this PC's opening packets live for %d hops, the usual", have ? "Windows gave no handle for it" : "no address server is known", kOpenerLife);
            return;
        }
        static const char* const kinds[] = {"this PC", "a home network", "a provider's shared range", "public"};
        std::string way;
        int first_public = 0;
        for (int hop = 1; hop <= 8 && !first_public && mine == g_link.traces.load(); hop++) {
            IP_OPTION_INFORMATION opt{};
            opt.Ttl = UCHAR(hop);
            char data[2] = {'S', '2'};
            uint8_t reply[sizeof(ICMP_ECHO_REPLY) + 64] = {};
            DWORD n = IcmpSendEcho(icmp, to.sin_addr.s_addr, data, sizeof data, &opt, reply, sizeof reply, 300);
            way += (way.empty() ? "hop " : ", ") + std::to_string(hop) + " ";
            if (!n) {
                way += "silent";
                continue;
            }
            const ICMP_ECHO_REPLY* r = reinterpret_cast<const ICMP_ECHO_REPLY*>(reply);
            int kind = HopKind(r->Address);
            way += kinds[kind];
            if (r->Status == IP_SUCCESS) {  // (the address server itself, this near: nothing rewrites addresses on the way)
                way += " (the address server itself)";
                if (kind == 3) first_public = hop;
                break;
            }
            if (kind == 3) first_public = hop;
        }
        IcmpCloseHandle(icmp);
        if (mine != g_link.traces.load()) return;
        int life = first_public ? std::clamp(first_public + 1, 2, 9) : kOpenerLife;
        g_link.opener_life = life;
        LOGR("net: the way to the internet: %s: this PC's opening packets live for %d hops%s", way.c_str(), life, first_public ? "" : " (the usual: no hop with a public address answered)");
    }).detach();
}

// ---- host ------------------------------------------------------------------------------------------------------------
struct Pad {
    uint16_t buttons = 0;
    uint8_t analog[8] = {};
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

struct HostState {
    std::atomic<bool> run{false};
    std::thread encode;
    std::mutex lock;  // the friend: who he is and what his controller says
    sockaddr_in client{};
    uint32_t session = 0;
    bool have_client = false, connected = false;
    Clock::time_point last_input{}, came{};
    // The last controller packet of a friend whose game hears this one (packet 1's flag 2 is not set). A friend whose
    // PC gets nothing from this one any more still sends: he sees a picture that stands still, so what he presses
    // is not meant for the game as it is now. His controller is let go and his pause menu is given to Player 1 as
    // for a friend who is not heard at all (until 2026-12-23 he walked on for the 45 seconds his own game waits,
    // and a pause menu he had up stayed his for as long: pa_deaf); he stays in the game as long as his packets come.
    Clock::time_point last_live{};
    bool client_deaf = false;
    Pad pad;
    uint32_t seq = 0;
    std::string client_name;
    // The caller: the address the meeting point named, or the one a knock came from. Rings go to it ten times a
    // second until `expect_until` (half a minute from when the meeting point first named it), then once a second
    // for as long as the meeting point goes on naming it (`expect_slow_until`): a friend who tries again from the
    // same address finds the way still open. `expect_heard` is when a knock last came from that PC.
    sockaddr_in expect{};
    Clock::time_point expect_since{}, expect_until{}, expect_slow_until{}, expect_heard{}, expect_said{};
    sockaddr_in expect_named{};  // the place the meeting point named last
    // A friend who said goodbye: the meeting point goes on naming his address for a moment (his game takes it back,
    // JoinLeft, which takes a second to get round), and he is not to be called for that long.
    sockaddr_in gone{};
    Clock::time_point gone_until{};
    // ... and his joining's number: a packet of it that arrives after the goodbye (the closing game's threads send
    // for a moment longer, and the internet does not keep packets in order) is not a friend who joins. Seen in a
    // test: the host's game kept a Player 2 who was not there for ten seconds. Coming back is a new joining with a
    // number of its own.
    uint32_t gone_session = 0;
    Clock::time_point gone_session_until{};
    Clock::time_point idle_since{};  // nobody has been in since then
    // the newest picture from the renderer, for the packing thread
    std::mutex frame_lock;
    std::condition_variable frame_cv;
    std::vector<uint8_t> raw;  // rows of blue, green, red and a fourth byte, raw_w * 4 apart
    uint32_t raw_w = 0, raw_h = 0, raw_views = 0, raw_tag = 0;
    uint64_t raw_made_us = 0;
    bool frame_new = false;
    // what the friend's PC says of itself
    std::atomic<uint32_t> client_w{0}, client_h{0}, client_lost{0}, client_queue{0}, client_unpack{0}, client_trip{0};
    std::atomic<uint32_t> client_unpack_tenths{0};  // (the same time in tenths of a millisecond; 0: his game does not say)
    // How many pictures a second he asks for (his own Frame rate setting; sixty from a game that does not say), how
    // many he gets now (Adapt), and how many frames a second this game hands over (Sink): no more can be his.
    std::atomic<uint32_t> client_rate{60}, rate{60}, drawn{0};
    std::atomic<uint32_t> drawn_play{0};  // the same for a second that was play from end to end, else 0 (a loading screen, a film, a pause)
    std::atomic<bool> client_video{false}, key_wanted{false};
    std::atomic<uint32_t> client_key{0};
    // the picture as it is sent now
    std::atomic<uint32_t> rows{720}, quality{64}, pack_tenths{0};
    std::atomic<bool> as_video{false}, by_card{false};  // (packed as video; by the graphics card)
    // Player 2's rumble, as the game last set it
    std::atomic<uint32_t> rumble{0}, rumble_count{0};
} g_host;

bool ClientConnected() {
    std::lock_guard l(g_host.lock);
    return g_host.have_client && g_host.connected && Clock::now() - g_host.last_input < Ms(kClientTimeout);
}
// the invite code's key, as a caller's knock must show it: this game's code now, and the one before it
std::atomic<uint64_t> g_invite_key{0}, g_invite_key_before{0};
uint64_t KeyOf(const std::string& code) {
    uint64_t h = 1469598103934665603ull;
    for (char c : "S2 invite " + code) h = (h ^ uint8_t(c)) * 1099511628211ull;
    return h ? h : 1;
}
void HostSend(const void* data, size_t n) {
    sockaddr_in to;
    {
        std::lock_guard l(g_host.lock);
        if (!g_host.have_client) return;
        to = g_host.client;
    }
    SendTo(to, data, n);
}

// what a controller packet holds, when it changes: the friend's buttons and sticks as the host got them (a play
// session's log must be able to say what he pressed)
const char* StickWay(int x, int y, bool was_out) {
    static const char* const kNames[9] = {"the middle", "up", "up and right", "right", "down and right", "down", "down and left", "left", "up and left"};
    double r = std::sqrt(double(x) * x + double(y) * y) / 32767.0;
    if (r < (was_out ? 0.25 : 0.40)) return kNames[0];
    double a = std::atan2(double(x), double(y)) * 57.29578;  // 0 up, 90 right
    if (a < 0) a += 360;
    return kNames[1 + int((a + 22.5) / 45.0) % 8];
}
void RemoteInput(const Pad& p) {
    static uint16_t before = 0;
    static bool held[8] = {};
    static const char* left = nullptr;
    static const char* right = nullptr;
    const char* middle = StickWay(0, 0, true);
    const char* l = StickWay(p.lx, p.ly, left && left != middle);
    const char* r = StickWay(p.rx, p.ry, right && right != middle);
    if (left && l != left) LOGI("input: the joined player: left stick %s", l);
    if (right && r != right) LOGI("input: the joined player: right stick %s", r);
    left = l, right = r;
    static const struct {
        uint16_t bit;
        const char* name;
    } kButtons[] = {{0x01, "D-pad up"}, {0x02, "D-pad down"}, {0x04, "D-pad left"}, {0x08, "D-pad right"}, {0x10, "START"}, {0x20, "BACK"}, {0x40, "left stick click"}, {0x80, "right stick click"}};
    static const char* const kAnalog[8] = {"A", "B", "X", "Y", "black", "white", "left trigger", "right trigger"};
    for (const auto& b : kButtons)
        if ((p.buttons ^ before) & b.bit) LOGI("input: the joined player: %s %s", b.name, (p.buttons & b.bit) ? "down" : "up");
    before = p.buttons;
    for (int i = 0; i < 8; i++) {
        bool now = p.analog[i] > (held[i] ? 30 : 60);
        if (now != held[i]) LOGI("input: the joined player: %s %s", kAnalog[i], now ? "down" : "up");
        held[i] = now;
    }
}

// The picture follows the line and the two PCs' speed. Called with every controller packet of the friend's game.
//   Sixty pictures a second come before their size (the owner, 2026-11-26: "It wasn't 60 fps for him?"): a size at
//   which a picture takes more than 13 ms to pack here (15 when the graphics card packs: its times are even), or
//   13 to unpack there, for two seconds cannot be had sixty times
//   a second; the picture goes down a step and stays under that size (tried once more two minutes later). A step up
//   is not taken when the times say it would take too long, nor while they are not known (see Took: a loading
//   screen, the first second of a game).
//   Lost pictures (4 in 100 of the last two seconds) or packets that take 80 ms longer than the best case: as video
//   the picture first gets less sharp, then smaller. A clean line for four seconds: larger first, then sharper. As
//   long as the line has carried everything since he came in, two sizes at once and every three seconds: a 4K window
//   has its whole picture after twelve seconds instead of twenty-eight.
//   More than sixty a second (the owner, 2026-12-23: "Player should be able to play at any resolution, any FPS that
//   they want"): the joined player's own Frame rate setting asks for them (60, 120, his monitor's). He gets them
//   when his picture has the size his window asks for and the sharpest video, the line is clean, and a picture
//   takes no longer to pack here and to unpack there than two thirds of the time one then has (four fifths to pack
//   on the graphics card). They are the first thing given up: when a picture takes longer than 78 in 100 of its time
//   (95 on the card) for two seconds, or the line loses
//   pictures, he is back at sixty, and more are tried again two minutes later, then after four, eight and sixteen
//   (five good minutes begin that count anew). So nobody's picture is smaller or less sharp for them than it was at
//   sixty.
//   This PC's own Frame rate setting does not hold him back: a game set to 60 draws the 120 frames he asks for
//   while he is in (app::g_pace_floor), and one at 57 (a 60 Hz monitor's own rate) draws his sixty. Two limits: with
//   VSync on here no more than this PC's monitor shows (less three, as with its own rate: a frame never waits a
//   whole refresh), and a PC that does not draw four fifths of them for four seconds of play goes back to its own
//   setting, he to sixty: an even sixty is better for both than seventy or eighty that come as they can.
void Adapt(bool fresh) {
    static Clock::time_point changed{}, said{}, slow_since{}, slow_at{};
    static uint32_t before = 0, too_many = 0;
    static int times_slow = 0;
    static bool ever_bad = false;  // (this friend's line has failed to carry something)
    static Clock::time_point fast_slow_since{}, fast_changed{}, fast_failed_at{}, behind_since{}, own_read{};
    static int fast_fails = 0;
    static uint32_t own = 60, top = 0;  // the frames a second of this PC's own setting (0: no limit), and the most to go up to with VSync on (0: it is off)
    static const uint32_t fixed_rows = std::getenv("S2_NET_ROWS") ? uint32_t(std::atoi(std::getenv("S2_NET_ROWS"))) : 0;
    static const uint32_t fixed_quality = std::getenv("S2_NET_QUALITY") ? uint32_t(std::atoi(std::getenv("S2_NET_QUALITY"))) : 0;
    Clock::time_point now = Clock::now();
    uint32_t window = g_host.client_h.load();
    uint32_t most = std::max<uint32_t>(480, std::min<uint32_t>(std::clamp<uint32_t>(g_friend_rows, 480, 4320), window ? window : 720));
    const uint32_t asked_rows = most;  // (the size his window asks for, before anything takes rows away)
    auto below = [](uint32_t rows) {
        uint32_t out = kRowSteps[0];
        for (uint32_t s : kRowSteps)
            if (s < rows) out = s;
        return out;
    };
    if (fresh) too_many = 0, times_slow = 0, slow_since = Clock::time_point{}, g_pack.Clear(), ever_bad = false;
    if (fresh) fast_fails = 0, fast_slow_since = fast_failed_at = behind_since = Clock::time_point{}, fast_changed = now;
    if (fresh || now - own_read > Ms(500)) {
        own_read = now;
        const app::Settings& s = app::Get();
        const uint32_t monitor = s.vsync || s.fps_cap == app::kFpsCapRefresh ? app::MonitorRate() : 0;
        const uint32_t under = monitor > 3 ? monitor - 3 : 0;  // (as app::Pace counts it)
        own = s.fps_cap == app::kFpsCapRefresh ? under : s.fps_cap;
        top = s.vsync ? under : 0;
    }
    // what Pace has to be told so that this game draws `pictures` frames a second (0: nothing, its own setting does)
    static const bool own_only = std::getenv("S2_TEST_RATE_ASBEFORE") != nullptr;  // (tests: the twin, no more than its own setting)
    auto floor_for = [&](uint32_t pictures) {
        const uint32_t could = top ? std::min(pictures, top) : pictures;
        return own && could > own && !own_only ? could : 0u;
    };
    // how many minutes after a try that failed the next one comes
    auto next_try = [&] { return fast_fails ? 2 << std::min(fast_fails - 1, 3) : 0; };
    if (too_many && times_slow == 1 && now - slow_at > std::chrono::seconds(120)) {
        LOGR("net: the joined player's picture may be %u rows again: two minutes ago that took too long, it is tried once more", too_many);
        too_many = 0;
    }
    if (too_many) most = std::min(most, below(too_many));
    uint32_t rows = std::clamp<uint32_t>(g_host.rows.load(), 480, most), quality = g_host.quality.load();
    uint32_t lost = g_host.client_lost.load(), queue = g_host.client_queue.load(), unpack = g_host.client_unpack.load();
    float pack = float(g_host.pack_tenths.load()) / 10.0f;
    float unpack_ms = g_host.client_unpack_tenths.load() ? float(g_host.client_unpack_tenths.load()) / 10.0f : float(unpack);
    // (the pictures a second: what he asks for, or sixty; fewer than sixty if he asks for fewer)
    const uint32_t wish = std::clamp<uint32_t>(g_host.client_rate.load(), 30, kPicturesMost), drawn = g_host.drawn.load();
    uint32_t rate = g_host.rate.load();
    bool said_rate = false;
    if (fresh || wish <= 60) rate = std::min<uint32_t>(wish, 60);
    else rate = rate > 60 ? wish : 60;
    if (fresh) {
        // (he has just come in: a middling picture that goes up)
        rows = std::min<uint32_t>(most, 720), quality = 64, changed = now;
    }
    bool video = g_host.as_video.load();
    // (the graphics card takes the same time for every picture of a size, the processor up to three times as long
    // when something moves or another program wants it: with the card more of a picture's time can be used)
    const bool card = video && g_host.by_card.load();
    const float most_pack = card ? 15.0f : 13.0f, room_pack = card ? 13.0f : 11.0f, late_pack = card ? 0.95f : 0.78f, try_pack = card ? 0.80f : 0.66f;
    if (rate > 60) {
        if (fast_fails && now - fast_changed > std::chrono::minutes(5)) fast_fails = 0;
        float each = 1000.0f / std::max(60.0f, std::min(float(rate), drawn ? float(drawn) : float(rate)));
        bool late = pack > late_pack * each || unpack_ms > 0.78f * each;
        if (!late) fast_slow_since = Clock::time_point{};
        else if (fast_slow_since == Clock::time_point{}) fast_slow_since = now;
        bool too_slow = late && now - fast_slow_since > std::chrono::seconds(2) && now - fast_changed > std::chrono::seconds(3);
        bool line = (lost >= 4 || queue >= 80) && now - fast_changed > Ms(1200);
        if (too_slow || line) {
            fast_fails++, fast_failed_at = now, fast_changed = now, changed = now, fast_slow_since = Clock::time_point{};
            LOGR("net: %u pictures a second are too many just now (a picture takes %.1f ms to pack here and %.1f to unpack on the joined player's PC, and has %.1f; he lost %u%% of the last pictures, "
                 "his packets wait %u ms): he gets sixty a second, and more are tried again in %d minutes",
                 rate, pack, unpack_ms, each, lost, queue, next_try());
            rate = 60, said_rate = true;
        }
        // (does this PC draw them? Only seconds of play count: a loading screen and a film have a pace of their own)
        const uint32_t set = rate > 60 ? floor_for(rate) : 0, play = g_host.drawn_play.load();
        const bool behind = set && play && play * 5 < set * 4;
        if (!behind) behind_since = Clock::time_point{};
        else if (behind_since == Clock::time_point{}) behind_since = now;
        if (behind && now - behind_since > std::chrono::seconds(4) && now - fast_changed > std::chrono::seconds(5)) {
            fast_fails++, fast_failed_at = now, fast_changed = now, behind_since = Clock::time_point{};
            LOGR("net: this PC draws %u frames a second and not the %u the joined player asks for: its own Frame rate setting (%u) counts again, and he gets sixty pictures a second; more are tried again in %d minutes",
                 play, set, own, next_try());
            rate = 60, said_rate = true;
        }
    }
    {
        bool slow = rate <= 60 && rows > 480 && (pack > most_pack || unpack > 13);
        if (!slow) slow_since = Clock::time_point{};
        else if (slow_since == Clock::time_point{}) slow_since = now;
        else if (now - slow_since > std::chrono::seconds(2) && now - changed > std::chrono::seconds(3)) {
            too_many = rows, times_slow++, slow_at = now;
            most = std::min(most, below(too_many));
            LOGR("net: at %u rows a picture takes %.1f ms to pack here and %u ms to unpack on the joined player's PC: too long for sixty a second. His picture is %u rows at most from now on",
                 rows, pack, unpack, most);
            rows = std::min(rows, most), changed = now, slow_since = Clock::time_point{};
        }
    }
    auto row_step = [&](int dir) {
        int at = 0;
        for (int i = 0; i < int(std::size(kRowSteps)); i++)
            if (kRowSteps[i] <= rows) at = i;
        return std::min(kRowSteps[std::clamp(at + dir, 0, int(std::size(kRowSteps)) - 1)], most);
    };
    auto quality_step = [&](int dir) {
        int at = 0;
        for (int i = 0; i < int(std::size(kQualitySteps)); i++)
            if (kQualitySteps[i] <= quality) at = i;
        return kQualitySteps[std::clamp(at + dir, 0, int(std::size(kQualitySteps)) - 1)];
    };
    bool bad = lost >= 4 || queue >= 80, very_bad = lost >= 15 || queue >= 250, good = lost == 0 && queue < 30;
    if (bad) ever_bad = true;
    if (bad && now - changed > (very_bad ? Ms(1200) : Ms(2500))) {
        for (int n = very_bad ? 2 : 1; n > 0; n--) {
            if (video && !fixed_quality && quality > kQualitySteps[0]) quality = quality_step(-1);
            else rows = row_step(-1);
        }
        changed = now;
    } else if (good && now - changed > std::chrono::seconds(ever_bad ? 4 : 3)) {
        // (a picture with more rows has that much more to pack and unpack: as the square of the rows)
        auto fits = [&](uint32_t to) {
            float grow = float(to) * float(to) / (float(rows) * float(rows));
            return pack * grow < room_pack && unpack_ms * grow < 11.5f;
        };
        uint32_t up = row_step(ever_bad ? +1 : +2);
        if (up > rows && !fits(up)) up = row_step(+1);
        bool known = pack > 0.0f && unpack > 0;
        if (up > rows && known && fits(up)) rows = up, changed = now;
        else if (video && !fixed_quality && (up <= rows || known) && quality < kQualitySteps[std::size(kQualitySteps) - 1]) quality = quality_step(+1), changed = now;
        else if (rate == 60 && wish > 60 && rows >= asked_rows && known && now - fast_changed > std::chrono::seconds(4) &&
                 (fast_fails == 0 || now - fast_failed_at > std::chrono::minutes(next_try()))) {
            // (the size his window asks for and the sharpest video are his: now the pictures a second he asks for,
            // if this game draws them, or can be told to, and they fit)
            const uint32_t faster = std::max(drawn, floor_for(wish));
            float would = std::min(float(wish), float(faster));
            float each = 1000.0f / std::max(60.0f, would);
            if (would > 66.0f && pack < try_pack * each && unpack_ms < 0.69f * each) {
                rate = wish, fast_changed = now, changed = now, fast_slow_since = behind_since = Clock::time_point{}, said_rate = true;
                LOGR("net: the joined player gets %u pictures a second from now on: his own Frame rate setting asks for them, this game draws %u frames a second%s, and a picture takes %.1f ms to pack here "
                     "and %.1f to unpack on his PC (it has %.1f)", rate, faster, floor_for(wish) ? " for him (more than its own setting)" : "", pack, unpack_ms, each);
            }
        }
    }
    if (fixed_quality) quality = std::clamp<uint32_t>(fixed_quality, 1, 100);
    if (fixed_rows) rows = std::clamp<uint32_t>(fixed_rows, 64, 4320);
    if (quality != g_host.quality.load()) {
        LOGR("net: the joined player's video is now packed at quality %u (it was %u; he lost %u%% of the last pictures, his packets wait %u ms)", quality, g_host.quality.load(), lost, queue);
        g_host.quality = quality;
    }
    if (rate != g_host.rate.load()) {
        if (!said_rate && !fresh) LOGR("net: the joined player gets %u pictures a second from now on (his own Frame rate setting asks for %u)", rate, wish);
        g_host.rate = rate;
    }
    if (const uint32_t set = floor_for(rate); set != app::g_pace_floor.load()) {
        app::g_pace_floor = set;
        if (set) LOGR("net: this game draws %u frames a second for the joined player from now on (its own Frame rate setting is %u)", set, own);
        else LOGR("net: this game's own Frame rate setting (%u) counts again", own);
    }
    g_host.rows = rows;
    if (rows != before && now - said > Ms(500)) {
        LOGR("net: the joined player's picture is now %u rows (his window's picture %u x %u, the setting allows %u; he lost %u%% of the last pictures, his packets wait %u ms; %.1f ms to pack, %u to unpack)",
             rows, g_host.client_w.load(), g_host.client_h.load(), g_friend_rows, lost, queue, pack, unpack);
        before = rows, said = now;
    }
}

void SendRefusal(const sockaddr_in& to, uint8_t why) {
    static Clock::time_point said{};
    if (Clock::now() - said < Ms(500)) return;
    said = Clock::now();
    uint8_t pkt[7];
    Head(pkt, kRefuse);
    pkt[5] = why, pkt[6] = kProtocol;
    SendTo(to, pkt, sizeof pkt);
}

void SendRumble() {
    uint8_t pkt[13];
    Head(pkt, kRumble);
    uint32_t both = g_host.rumble.load();
    Put<uint16_t>(pkt, 5, uint16_t(both >> 16));
    Put<uint16_t>(pkt, 7, uint16_t(both));
    Put<uint32_t>(pkt, 9, g_host.rumble_count.load());
    HostSend(pkt, sizeof pkt);
}

// The friend is gone (he said so, or nothing came for ten seconds). g_host.lock is held.
void ClientGone(const char* how) {
    if (!g_host.have_client) return;
    bool was = g_host.connected;
    g_host.connected = g_host.have_client = false;
    g_host.client_video = false;
    if (app::g_pace_floor.exchange(0)) LOGR("net: this game's own Frame rate setting counts again");
    g_host.idle_since = Clock::now();
    if (was) {
        LOGR("coop: the joined player (%s) left: %s", g_host.client_name.c_str(), how);
        game_coop::RemotePlayer(false);
    }
}

// A friend whose game is gone without a word (a crash, the Task Manager, a power cut) keeps his place for ten
// seconds, in case it was his line. If he starts his game again inside those ten seconds, the new game is another
// joining (another session number) and was told "somebody is playing with <host> already" until they were over.
// Now: a game that calls from the address the friend had (his router's; the port may be another), while nothing
// has come from the friend for two seconds, is the friend come back, and takes his place at once. (Anybody else
// waits the ten seconds: a friend whose line stalled is not put out by a caller from another place.)
// g_host.lock held.
bool StartedAgain(const sockaddr_in& from, uint32_t session, Clock::time_point now) {
    static const bool before = std::getenv("S2_TEST_AGAIN_ASBEFORE") != nullptr;  // (tests: the twin)
    return !before && g_host.have_client && session != g_host.session && from.sin_addr.s_addr == g_host.client.sin_addr.s_addr &&
           now - g_host.last_input >= Ms(kHostQuiet);
}

// a controller packet (the receiving thread)
void OnPad(const uint8_t* b, int n, const sockaddr_in& from) {
    if (n < int(kPadLeast)) return;
    if (b[5] != kProtocol) {
        static Clock::time_point said{};
        if (Clock::now() - said > std::chrono::seconds(10)) said = Clock::now(), LOGR("net: a game with another version of the link (%u, this one has %u) asked to join: refused. Both PCs need the same update", unsigned(b[5]), unsigned(kProtocol));
        SendRefusal(from, 1);
        return;
    }
    uint32_t seq = Get<uint32_t>(b, 6), session = Get<uint32_t>(b, 48);
    Pad p;
    p.buttons = Get<uint16_t>(b, 10);
    std::memcpy(p.analog, b + 12, 8);
    p.lx = Get<int16_t>(b, 20), p.ly = Get<int16_t>(b, 22), p.rx = Get<int16_t>(b, 24), p.ry = Get<int16_t>(b, 26);
    bool fresh = false, newer = false;
    static const bool deaf_before = std::getenv("S2_TEST_DEAF_ASBEFORE") != nullptr;  // (tests: the twin)
    bool deaf = (b[28] & 2) != 0 && !deaf_before;  // his game says that nothing from this one has reached it for a second
    {
        std::lock_guard l(g_host.lock);
        Clock::time_point now = Clock::now();
        if (session == g_host.gone_session && now < g_host.gone_session_until) return;  // (a joining that said goodbye)
        bool same = g_host.have_client && session == g_host.session && SameAddress(from, g_host.client);
        if (!same) {
            bool alive = g_host.have_client && now - g_host.last_input < Ms(kClientTimeout);
            if (alive && session != g_host.session && !StartedAgain(from, session, now)) {  // one friend at a time
                SendRefusal(from, 2);
                return;
            }
            if (alive && session != g_host.session) ClientGone("his game was started again: the new one takes his place");
            // (A packet of his that was on its way from where he was before, overtaken by the first from where he
            // is now: his game calls again from a new port beside the old one, and for a moment both send. It
            // must not take the pictures back to the old place.)
            if (g_host.have_client && session == g_host.session && g_host.seq && int32_t(seq - g_host.seq) <= 0) return;
            // (somebody new; or the same friend from another address: his network changed under him)
            if (g_host.have_client && session == g_host.session) LOGR("net: the joined player's packets come from another address now (%s)", Shown(from).c_str());
            else g_host.connected = false, g_host.seq = 0;
            g_host.client = from;
            g_host.session = session;
            g_host.have_client = true;
            g_admitted.friend_ip = from.sin_addr.s_addr;
        }
        static Clock::time_point last{};
        if (g_host.connected && last != Clock::time_point{}) Most(g_rec.pad_gap_ms, uint32_t(std::chrono::duration_cast<Ms>(now - last).count()));
        last = now;
        g_rec.pads++;
        if (g_host.seq && int32_t(seq - g_host.seq) > 1) g_rec.pads_missing += seq - g_host.seq - 1;
        if (g_host.seq && int32_t(seq - g_host.seq) <= 0) g_rec.pads_late++;
        newer = int32_t(seq - g_host.seq) > 0 || !g_host.seq;
        if (newer) {
            g_host.seq = seq;
            if (!deaf) {
                g_host.pad = p;
                if (g_host.connected) RemoteInput(p);
            }
        }
        g_host.last_input = now;
        if (!deaf || !g_host.connected) g_host.last_live = now;
        if (g_host.connected && newer && deaf != g_host.client_deaf) {
            g_host.client_deaf = deaf;
            LOGR(deaf ? "net: the joined player's PC says that nothing from this PC reaches it: his controller is let go until it does" : "net: the joined player's PC hears this PC again");
        }
        if (newer) {
            char name[21] = {};
            std::memcpy(name, b + 52, 20);
            g_host.client_name = Plain(name);
        }
        if (!g_host.connected) {
            g_host.connected = true;
            g_host.client_deaf = false;
            g_host.came = now;
            fresh = true;
            g_host.expect_until = g_host.expect_slow_until = Clock::time_point{};  // (he is in: nobody is called any more)
            LOGR("coop: %s joined from %s", g_host.client_name.c_str(), Shown(from).c_str());
        }
    }
    if (seq % 16 == 0) {  // the joiner times the way there and back with this, and sets his clock by the host's
        uint8_t echo[17];
        Head(echo, kEcho);
        Put<uint32_t>(echo, 5, seq);
        Put<uint32_t>(echo, 9, Get<uint32_t>(b, 44));
        Put<uint32_t>(echo, 13, MsNow());
        SendTo(from, echo, sizeof echo);
    }
    // (A packet that was overtaken on the way says what was true before the newest one: it shows that he is there
    // and nothing else. Taken at its word, its older count of key pictures asked for read as a new asking, twice: one
    // lost unit of video brought three key pictures.)
    if (!newer && !fresh) return;
    // what his PC says of itself
    uint16_t cw = Get<uint16_t>(b, 34), ch = Get<uint16_t>(b, 36);
    g_host.client_w = cw, g_host.client_h = ch;
    g_host.client_lost = b[38], g_host.client_unpack = b[39];
    g_host.client_queue = Get<uint16_t>(b, 40), g_host.client_trip = Get<uint16_t>(b, 42);
    g_host.client_rate = n >= int(kPadBytes) ? std::clamp<uint32_t>(Get<uint16_t>(b, 72), 30, kPicturesMost) : 60;
    g_host.client_unpack_tenths = n >= int(kPadBytes) ? Get<uint16_t>(b, 74) : 0;
    bool video = (b[28] & 1) != 0;
    if (video != g_host.client_video.load()) g_host.client_video = video, g_host.key_wanted = true;
    // (he counts how often he has asked for a key picture: a count that has gone up is a key picture owed)
    if (b[29] != uint8_t(g_host.client_key.load())) {
        g_host.client_key = b[29];
        if (!fresh) g_host.key_wanted = true, g_rec.keys_asked++;
    }
    if (fresh) {
        g_host.key_wanted = true;  // (video: he has none of what went before)
        g_host.rumble = 0;
        game_coop::RemoteForget();
    }
    game_coop::RemoteFrom(b[30], b[31], b[32], b[33]);
    if (fresh) game_coop::RemotePlayer(true);
    Adapt(fresh);
}

// the friend says he is leaving
void OnBye(const uint8_t* b, int n, const sockaddr_in& from) {
    if (n < 9) return;
    uint32_t session = Get<uint32_t>(b, 5);
    std::lock_guard l(g_host.lock);
    if (g_host.have_client && session == g_host.session && SameAddress(from, g_host.client)) {
        g_host.gone = g_host.client, g_host.gone_until = Clock::now() + std::chrono::seconds(6);
        g_host.gone_session = session, g_host.gone_session_until = Clock::now() + std::chrono::minutes(2);
        g_host.expect_until = g_host.expect_slow_until = Clock::time_point{};
        ClientGone("he said so");
    }
}

// four times a second, and when it changes: what the friend's PC has to know of the host's game
void SendState() {
    uint8_t pkt[kStateBytes] = {};
    Head(pkt, kState);
    pkt[5] = kProtocol;
    bool level = game_coop::InLevel();
    int pauser = game_coop::Pauser();
    pkt[6] = uint8_t((level ? 1 : 0) | (level && game_coop::SceneNow() ? 2 : 0) | (pauser ? 4 : 0) | (pauser == 2 ? 8 : 0));
    uint32_t invert = 0, speed = 100, volume = 100, body = 0, edits = 0;
    game_coop::RemoteNow(invert, speed, volume, body, edits);
    pkt[7] = uint8_t(edits), pkt[8] = uint8_t(invert), pkt[9] = uint8_t(speed), pkt[10] = uint8_t(volume), pkt[11] = uint8_t(body);
    Put<uint16_t>(pkt, 12, uint16_t(g_host.rows.load()));
    pkt[14] = uint8_t(g_host.quality.load()), pkt[15] = g_host.as_video.load() ? 1 : 0;
    Put<uint32_t>(pkt, 16, MsNow());
    uint32_t session;
    {
        std::lock_guard l(g_host.lock);
        session = g_host.session;
    }
    Put<uint32_t>(pkt, 20, session);
    HostSend(pkt, sizeof pkt);
}

// ---- the two games find each other: knocks and rings (the head of this file) ------------------------------------------
void SendRing(const sockaddr_in& to, uint8_t flags, uint64_t key, uint32_t session) {
    uint8_t pkt[kRingBytes] = {};
    Head(pkt, kRing);
    pkt[5] = kProtocol, pkt[6] = flags;
    Put<uint64_t>(pkt, 8, key);
    Put<uint32_t>(pkt, 16, session);
    Put<uint32_t>(pkt, 20, g_link.instance);
    std::string name = MyNameNow();
    std::memcpy(pkt + 24, name.c_str(), std::min<size_t>(name.size(), 20));
    SendTo(to, pkt, sizeof pkt);
}

// A knock (the receiving thread): a game wants in. It is let in when it shows this game's invite code, from
// wherever it comes; without a code (an address was typed there) only from this PC's own networks. The answer goes
// to where the knock came from.
void OnKnock(const uint8_t* b, int n, const sockaddr_in& from) {
    if (n < int(kKnockBytes) || Get<uint32_t>(b, 20) == g_link.instance) return;
    uint64_t key = Get<uint64_t>(b, 8);
    bool ranged = RangeAllowed(from.sin_addr.s_addr);
    if (!g_host.run.load()) {  // (this game does not host: a PC that may ask is told at once, any other hears nothing)
        if (ranged && !key && !g_joining.load()) SendRefusal(from, 3);
        return;
    }
    // A knock with a key that is not this game's: a friend with the code of a game that has been started again
    // since, or somebody guessing. The friend is told that the code is not this game's (which helps no guesser), and
    // an address that has shown twenty different wrong keys within a minute is not read for ten minutes: the codes
    // are short, and nobody shall try them all.
    struct Wrong {
        int count = 0;
        uint64_t last = 0;
        Clock::time_point first{}, barred{};
    };
    static std::map<uint32_t, Wrong> wrong;
    Clock::time_point at = Clock::now();
    auto bar = wrong.find(from.sin_addr.s_addr);
    if (bar != wrong.end() && at < bar->second.barred) return;
    bool coded = key != 0 && (key == g_invite_key.load() || key == g_invite_key_before.load());
    if (!coded && !(ranged && key == 0)) {
        g_rec.strangers++;
        if (!key) return;
        if (wrong.size() > 256) wrong.clear();
        Wrong& w = wrong[from.sin_addr.s_addr];
        if (at - w.first > std::chrono::seconds(60)) w.first = at, w.count = 0, w.last = 0;
        if (key != w.last) {
            w.last = key;
            if (++w.count > 20) {
                w.barred = at + std::chrono::minutes(10);
                LOGR("net: %s showed more than twenty invite codes that are not this game's within a minute: nothing from there is read for ten minutes", Shown(from).c_str());
                return;
            }
            if (w.count == 1) LOGR("net: a game calls from %s with an invite code that is not this game's (one of before, or a wrong one): it is told so", Shown(from).c_str());
        }
        SendRefusal(from, 4);
        return;
    }
    if (b[5] != kProtocol) {
        static Clock::time_point said{};
        if (Clock::now() - said > std::chrono::seconds(10)) said = Clock::now(), LOGR("net: a game with another version of the link (%u, this one has %u) asked to join: refused. Both PCs need the same update", unsigned(b[5]), unsigned(kProtocol));
        SendRefusal(from, 1);
        return;
    }
    Admit(from.sin_addr.s_addr, kAdmitMs);
    uint32_t session = Get<uint32_t>(b, 16);
    uint8_t flags = 1;
    bool news = false;
    if (b[7]) {  // (an opening packet that arrived: it is a knock like any other, and worth a line)
        static Clock::time_point said{};
        if (Clock::now() - said > std::chrono::seconds(30))
            said = Clock::now(), LOGR("net: an opening packet of the caller's game arrived (sent with a life of %u hops): the two PCs are near each other, or its count of hops is too high", unsigned(b[7]));
    }
    {
        std::lock_guard l(g_host.lock);
        Clock::time_point now = Clock::now();
        bool alive = g_host.have_client && now - g_host.last_input < Ms(kClientTimeout);
        if (session == g_host.gone_session && now < g_host.gone_session_until) return;  // (a late knock of a joining that said goodbye)
        g_host.gone_until = Clock::time_point{};  // (whoever said goodbye from there wants in again)
        if (alive && session != g_host.session && !StartedAgain(from, session, now)) flags |= 2;  // (somebody else is in)
        else {
            news = !SameAddress(from, g_host.expect) || now - g_host.expect_heard > std::chrono::seconds(20);
            // (rings go to where he is, which need not be where the meeting point had him)
            if (!SameAddress(from, g_host.expect)) g_host.expect = from, g_host.expect_since = now;
            g_host.expect_heard = now;
        }
    }
    if (game_coop::InLevel()) flags |= 4;
    SendRing(from, flags, key, session);
    if (news) LOGR("net: a game calls from %s (%s)%s", Shown(from).c_str(), coded ? "it has the invite code" : "an address of this PC's own networks", (flags & 2) ? ": somebody is in already" : "");
}

// the receiving thread, fifty times a second
void HostTick(Clock::time_point now) {
    if (!g_host.run) return;
    bool quiet = false, calling = false, fast = false;
    sockaddr_in to{};
    Clock::time_point since{}, heard{};
    {
        std::lock_guard l(g_host.lock);
        if (g_host.have_client && now - g_host.last_input >= Ms(kClientTimeout)) ClientGone("nothing came from his PC for ten seconds");
        bool in = g_host.have_client && g_host.connected;
        quiet = in && now - g_host.last_live > Ms(kLinkQuiet);
        fast = now < g_host.expect_until;
        calling = (!in || quiet) && (fast || now < g_host.expect_slow_until) && g_host.expect.sin_port != 0;
        to = g_host.expect, since = g_host.expect_since, heard = g_host.expect_heard;
        if (calling && fast && now - g_host.expect_said > std::chrono::seconds(5)) {
            g_host.expect_said = now;
            LOGI("net: calling the game at %s for %.0f s: %s", Shown(to).c_str(), std::chrono::duration<double>(now - since).count(),
                 heard >= since ? "its knocks come in" : "nothing has come from it yet");
        }
    }
    if (calling) {
        // Ten rings a second to the caller. Each one is a packet out to his address: this PC's router lets his
        // knocks in from then on. Nothing from him after a second: the six ports after his are tried too (his
        // router may give the way to this PC a port of its own, and if something else on his network took the
        // one he named, his is one of the next). Only a game behind a router with one port for every destination
        // does that: for the other kind every port tried is a new port of its own from outside, and the one the
        // caller was told would no longer be the one he reaches.
        static Clock::time_point rang{}, probed{};
        uint64_t key = g_invite_key.load();
        if (now - rang >= Ms(fast ? 100 : 1000)) {
            rang = now;
            SendRing(to, uint8_t(game_coop::InLevel() ? 4 : 0), key, 0);
            if (fast && heard < since && now - since > std::chrono::seconds(1) && now - since < std::chrono::seconds(14) && now - probed >= Ms(200) && g_stun.kind.load() != 2 &&
                !RangeAllowed(to.sin_addr.s_addr)) {
                probed = now;
                for (int d = 1; d <= kProbePorts; d++) {
                    uint32_t port = uint32_t(ntohs(to.sin_port)) + uint32_t(d);
                    if (port <= 65535) SendRing(Address(to.sin_addr.s_addr, uint16_t(port)), uint8_t(game_coop::InLevel() ? 4 : 0), key, 0);
                }
            }
        }
    }
    {   // (nothing from the friend's PC for a moment: one of the two addresses may have changed)
        static bool was_quiet = false;
        static Clock::time_point since{};
        if (quiet && !was_quiet) {
            since = now - Ms(kLinkQuiet);
            StunFresh();
            LOGR("net: nothing has come from the joined player's PC for %.1f s: the two games look for each other again", kLinkQuiet / 1000.0);
        }
        if (!quiet && was_quiet && ClientConnected()) LOGR("net: the joined player's PC is heard again, after %.1f s", std::chrono::duration<double>(now - since).count());
        was_quiet = quiet;
    }
    if (!ClientConnected() || quiet) StunWant();
    if (!ClientConnected()) return;
    static Clock::time_point stated{}, rumbled{};
    if (now - stated >= Ms(250)) stated = now, SendState();
    // (the rumble is said again ten times a second while it is on: a lost packet must not leave his controller shaking
    // or still)
    if (now - rumbled >= Ms(100)) rumbled = now, SendRumble();
}

// ---- the repair packets' arithmetic ----------------------------------------------------------------------------------
// Bytes as the numbers of the field GF(256) (polynomial 0x11D, generator 2: RAID 6's). A group's two repair packets
// are P, the sum of its parts, and Q, the sum of the parts each times a power of 2 of its own. With both, any two
// missing parts are two unknowns in two equations.
struct Field {
    uint8_t exp[512], log[256];
    Field() {
        int x = 1;
        for (int i = 0; i < 255; i++) {
            exp[i] = uint8_t(x), log[x] = uint8_t(i);
            x <<= 1;
            if (x & 0x100) x ^= 0x11D;
        }
        for (int i = 255; i < 512; i++) exp[i] = exp[i - 255];
        log[0] = 0;
    }
    uint8_t Inverse(uint8_t a) const { return exp[255 - log[a]]; }  // (a is not 0)
    uint8_t Power(int n) const { return exp[n % 255]; }             // 2 to the n, n from 0
};
const Field g_field;
// to[i] += c * from[i]
void MulAdd(uint8_t* to, const uint8_t* from, size_t n, uint8_t c) {
    if (!c) return;
    if (c == 1) {
        for (size_t i = 0; i < n; i++) to[i] ^= from[i];
        return;
    }
    const uint8_t* e = g_field.exp + g_field.log[c];
    for (size_t i = 0; i < n; i++)
        if (from[i]) to[i] ^= e[g_field.log[from[i]]];
}
// A picture of `parts` parts has this many groups; part i is in group i % groups, as its number i / groups. Two
// groups at least where there are two parts: packets are lost in runs, and a run of three or four is then two in
// each group at most (in the tests over a made-up line the pictures that were still lost were the small ones of a
// single group, to a run of three).
int Groups(int parts, int size) { return std::clamp((parts + size - 1) / size, parts >= 2 ? 2 : 1, 127); }
// Every packet of a picture carries the check sum of the whole picture (CRC-32): one that was put together or made
// again wrongly is never shown.
uint32_t Crc(const uint8_t* data, size_t n) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}

// What waits to go out. A JPEG stands for itself: a newer one takes the place of one that has not gone yet. A unit
// of video builds on the one before it: none may be left out, they wait in a line (and when the line gets long, the
// sending cannot keep up: all of it is dropped and the next picture is a key picture).
struct Outgoing {
    struct Item {
        std::vector<uint8_t> bytes;
        uint32_t id = 0, w = 0, h = 0, made_ms = 0, tag = 0;
        uint8_t flags = 0;  // 1 video, 2 a key picture, 4 Player 2's own view (else the frame for both players)
    };
    std::mutex lock;
    std::condition_variable cv;
    std::deque<Item> line;
} g_out;

// One picture to the friend, in packets. Its packets go out over some milliseconds, not in one burst: a hundred
// packets at once overran a home router's queue now and then (November), and a lost packet can be a lost picture.
// After the parts come the repair packets, two for every group of parts. A unit of video that does not arrive costs
// more than a JPEG that does not (the pictures after it wait for a key picture, a tenth of a second on a line of
// 60 ms there and back), so its groups are half as long, and a key picture's a quarter.
//   (Until the first tests over a made-up line, 2026-12-22, a group had one repair packet, its parts' XOR, and the
//   groups were runs of parts: two packets lost one after the other were a lost picture, and with half a per cent of
//   the packets lost, a third of them in pairs, the picture stood still for a tenth of a second every few seconds.)
// `behind`: how many more wait already
void SendPicture(const Outgoing::Item& it, size_t behind) {
    const std::vector<uint8_t>& data = it.bytes;
    if (data.empty()) return;
    const bool video = (it.flags & 1) != 0;
    uint16_t parts = uint16_t((data.size() + kChunk - 1) / kChunk);
    uint16_t last_len = uint16_t(data.size() - size_t(parts - 1) * kChunk);
    const int groups = Groups(parts, !video ? kRepairGroup : (it.flags & 2) ? kKeyRepairGroup : kVideoRepairGroup);
    const size_t repair_len = parts == 1 ? last_len : kChunk;  // (as long as the group's longest part)
    static thread_local std::vector<uint8_t> sums;             // each group's P and Q
    sums.assign(size_t(groups) * 2 * kChunk, 0);
    const uint32_t crc = Crc(data.data(), data.size());
    int total = int(parts) + 2 * groups;
    // (all of it within about ten milliseconds; within six tenths of a picture's time when he gets more than sixty a
    // second; in two when others wait behind it)
    // The packets go by the clock. Until 2026-12-23 there was a nap of a millisecond after every so many packets, and
    // a nap of a millisecond takes one and a half to two, and fifteen or thirty when other programs want every core:
    // at 120 pictures of 1440p a second the pictures queued up behind it, and the whole line of eight was dropped
    // every ten seconds. Now a late nap is made up for by the packets after it.
    static const bool by_naps = std::getenv("S2_TEST_PACE_ASBEFORE") != nullptr;  // (tests: the twin)
    const int within = behind && !by_naps ? 2 : std::clamp(600 / int(std::max<uint32_t>(g_host.rate.load(), 60)), 3, 10);
    const int per_ms = std::max(6, (total + within - 1) / within);
    const int64_t begun = MicrosNow();
    int sent = 0;
    auto breathe = [&] {
        g_rec.packets_out++;
        if (++sent % per_ms) return;
        if (by_naps || begun + int64_t(sent / per_ms) * 1000 > MicrosNow() + 300) std::this_thread::sleep_for(Ms(1));
    };
    uint8_t pkt[kPartHead + kChunk];
    auto head = [&](uint8_t* p, uint8_t type, uint16_t part, uint16_t bytes) {
        Head(p, type);
        Put<uint32_t>(p, 5, it.id);
        Put<uint16_t>(p, 9, uint16_t(it.w));
        Put<uint16_t>(p, 11, uint16_t(it.h));
        Put<uint16_t>(p, 13, parts);
        Put<uint16_t>(p, 15, part);
        Put<uint16_t>(p, 17, bytes);
        Put<uint16_t>(p, 19, last_len);
        Put<uint32_t>(p, 21, it.made_ms);
        Put<uint32_t>(p, 25, it.tag);
        p[29] = it.flags;
        Put<uint32_t>(p, 30, crc);
    };
    for (uint16_t i = 0; i < parts; i++) {
        size_t at = size_t(i) * kChunk, len = std::min(kChunk, data.size() - at);
        head(pkt, kPart, i, uint16_t(len));
        std::memcpy(pkt + kPartHead, data.data() + at, len);
        HostSend(pkt, kPartHead + len);
        breathe();
        uint8_t* sum = sums.data() + size_t(i % groups) * 2 * kChunk;
        MulAdd(sum, data.data() + at, len, 1);
        MulAdd(sum + kChunk, data.data() + at, len, g_field.Power(i / groups));
    }
    // The repair packets: all the P, then all the Q, each row beginning with the group whose turn it would be if the
    // parts went on. So any run of `groups` packets holds one of each group, and as many as twice that can be lost
    // in a row. (A repair packet says its group in the head's place for the part's number, and in the place for the
    // part's length how many parts the group has, how many groups there are and which of the two it is.)
    for (int which = 0; which < 2; which++)
        for (int turn = 0; turn < groups; turn++) {
            int k = (int(parts) + turn) % groups;
            int count = (int(parts) - k + groups - 1) / groups;
            head(pkt, kRepair, uint16_t(k), uint16_t(count | (groups << 8) | (which ? 0x8000 : 0)));
            std::memcpy(pkt + kPartHead, sums.data() + (size_t(k) * 2 + size_t(which)) * kChunk, repair_len);
            HostSend(pkt, kPartHead + repair_len);
            breathe();
        }
    const uint32_t took = uint32_t(MicrosNow() - begun);
    g_rec.send_us += took;
    Most(g_rec.send_worst_us, took);
}

// A picture packed as JPEG by Windows' own encoder (WIC): measured in November, 3.5 ms for 1440 x 1080 where the
// encoder the port carries takes 20.8. Takes the pixels as blue, green, red; false when Windows has none.
bool WicJpeg(const uint8_t* bgr, uint32_t w, uint32_t h, int quality, std::vector<uint8_t>& out) {
    using Microsoft::WRL::ComPtr;
    static thread_local ComPtr<IWICImagingFactory> factory;
    static thread_local bool tried = false;
    if (!tried) {
        tried = true;
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) factory.Reset();
    }
    if (!factory) return false;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> props;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || FAILED(factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) || FAILED(encoder->CreateNewFrame(&frame, &props)))
        return false;
    PROPBAG2 option{};
    option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
    VARIANT v{};
    v.vt = VT_R4, v.fltVal = float(quality) / 100.0f;
    props->Write(1, &option, &v);
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (FAILED(frame->Initialize(props.Get())) || FAILED(frame->SetSize(w, h)) || FAILED(frame->SetPixelFormat(&format)) || !IsEqualGUID(format, GUID_WICPixelFormat24bppBGR) ||
        FAILED(frame->WritePixels(h, w * 3, w * 3 * h, const_cast<BYTE*>(bgr))) || FAILED(frame->Commit()) || FAILED(encoder->Commit()))
        return false;
    HGLOBAL memory = nullptr;
    STATSTG stat{};
    if (FAILED(GetHGlobalFromStream(stream.Get(), &memory)) || FAILED(stream->Stat(&stat, STATFLAG_NONAME)) || !stat.cbSize.QuadPart) return false;
    const uint8_t* bytes = static_cast<const uint8_t*>(GlobalLock(memory));
    if (!bytes) return false;
    out.assign(bytes, bytes + size_t(stat.cbSize.QuadPart));
    GlobalUnlock(memory);
    return true;
}
// ... from the renderer's rows (blue, green, red and a fourth byte): by Windows' encoder, else by the port's own
bool Jpeg(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t pitch, int quality, std::vector<uint8_t>& out, bool* by_windows) {
    static thread_local std::vector<uint8_t> three;
    three.resize(size_t(w) * h * 3);
    static const bool stb_only = std::getenv("S2_NET_STB") != nullptr;  // tests: the port's own encoder alone
    static bool wic = !stb_only;
    for (int pass = 0; pass < 2; pass++) {
        const bool use_wic = wic && pass == 0;
        if (pass == 0 && !wic) continue;
        for (uint32_t y = 0; y < h; y++) {
            const uint8_t* s = bgra + size_t(y) * pitch;
            uint8_t* d = three.data() + size_t(y) * w * 3;
            if (use_wic)
                for (uint32_t x = 0; x < w; x++, s += 4, d += 3) d[0] = s[0], d[1] = s[1], d[2] = s[2];
            else
                for (uint32_t x = 0; x < w; x++, s += 4, d += 3) d[0] = s[2], d[1] = s[1], d[2] = s[0];
        }
        out.clear();
        if (use_wic) {
            if (WicJpeg(three.data(), w, h, quality, out)) {
                if (by_windows) *by_windows = true;
                return true;
            }
            wic = false;
            LOGW("net: Windows' JPEG encoder is not to be had on this PC: the pictures are packed by the slower one");
            continue;
        }
        auto put = [](void* ctx, void* data, int size) {
            auto* v = static_cast<std::vector<uint8_t>*>(ctx);
            v->insert(v->end(), static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + size);
        };
        if (by_windows) *by_windows = false;
        return stbi_write_jpg_to_func(put, &out, int(w), int(h), 3, three.data(), quality) != 0;
    }
    return false;
}

// The stills of the detail record (the picture the friend is sent, kept every three seconds and at every mark) are
// packed and written by a thread of their own. They were written by the packing thread, and a disk that took
// seconds held it with a picture in its hand: in a test game on the owner's PC under load the friend saw no picture
// for 3.4 s, and the next one was 3.5 s old ("205 left out: the packing was busy"). While a still is being written
// the next one is left out: the record loses a still, the friend nothing.
//   S2_TEST_STILL_STALL=<second>:<ms>  tests: the first still written after that second of the session takes that long
//   S2_TEST_STILL_DIRECT=1             tests: stills are written by the packing thread, as before
struct Stills {
    std::mutex lock;
    std::condition_variable cv;
    bool have = false, busy = false, started = false;
    std::vector<uint8_t> raw, jpeg;  // the renderer's rows, or the JPEG as it was sent
    uint32_t w = 0, h = 0;
    std::string path;
} g_stills;
void WriteStill(const std::string& path, const std::vector<uint8_t>& raw, const std::vector<uint8_t>& jpeg, uint32_t w, uint32_t h) {
    static thread_local std::vector<uint8_t> made;
    const std::vector<uint8_t>* file = !jpeg.empty() ? &jpeg : raw.size() >= size_t(w) * h * 4 && Jpeg(raw.data(), w, h, w * 4, kJpegQuality, made, nullptr) ? &made : nullptr;
    static std::atomic<bool> stalled{false};
    if (const char* v = std::getenv("S2_TEST_STILL_STALL"); v && logx::Seconds() >= std::atof(v) && !stalled.exchange(true)) {
        int ms = std::strchr(v, ':') ? std::atoi(std::strchr(v, ':') + 1) : 3000;
        LOGR("net: test: the disk stands still for %d ms while a still of the joined player's picture is written", ms);
        std::this_thread::sleep_for(Ms(ms));
    }
    if (FILE* f = file ? std::fopen(path.c_str(), "wb") : nullptr) {
        std::fwrite(file->data(), 1, file->size(), f);
        std::fclose(f);
    }
}
void StillThread() {
    std::vector<uint8_t> raw, jpeg;
    for (;;) {
        std::string path;
        uint32_t w = 0, h = 0;
        {
            std::unique_lock l(g_stills.lock);
            g_stills.cv.wait(l, [] { return g_stills.have; });
            g_stills.have = false, g_stills.busy = true;
            raw.swap(g_stills.raw), jpeg.swap(g_stills.jpeg);
            path = g_stills.path, w = g_stills.w, h = g_stills.h;
        }
        WriteStill(path, raw, jpeg, w, h);
        std::lock_guard l(g_stills.lock);
        g_stills.busy = false;
    }
}
// (the packing thread: `raw` is taken, not copied; it gets back a buffer the renderer's next picture is put into)
void KeepStill(const std::string& path, std::vector<uint8_t>& raw, const std::vector<uint8_t>* jpeg, uint32_t w, uint32_t h) {
    static const bool direct = std::getenv("S2_TEST_STILL_DIRECT") != nullptr;
    if (direct) {
        WriteStill(path, raw, jpeg ? *jpeg : std::vector<uint8_t>(), w, h);
        return;
    }
    static std::atomic<uint32_t> left_out{0};
    {
        std::lock_guard l(g_stills.lock);
        if (g_stills.have || g_stills.busy) {
            if (++left_out == 1 || left_out % 20 == 0) LOGI("net: a still of the joined player's picture is left out of the record: the one before is not written yet (%u so far)", left_out.load());
            return;
        }
        if (!g_stills.started) g_stills.started = true, std::thread(StillThread).detach();
        if (jpeg) g_stills.jpeg = *jpeg, g_stills.raw.clear();
        else g_stills.raw.swap(raw), g_stills.jpeg.clear();
        g_stills.w = w, g_stills.h = h, g_stills.path = path;
        g_stills.have = true;
    }
    g_stills.cv.notify_one();
}

// The packing thread: the newest picture of the renderer becomes a unit of video or a JPEG and joins the line.
void HostEncode() {
    std::vector<uint8_t> raw, packed, unit;
    uint32_t id = 0, rw = 0, rh = 0, views = 0, tag = 0;
    uint64_t made_us = 0;
    FirstInLine(false);
    std::thread sender([] {
        FirstInLine(true);
        Outgoing::Item mine;
        while (g_host.run) {
            size_t behind = 0;
            {
                std::unique_lock o(g_out.lock);
                g_out.cv.wait_for(o, Ms(100), [] { return !g_out.line.empty() || !g_host.run; });
                if (g_out.line.empty()) continue;
                mine = std::move(g_out.line.front());
                g_out.line.pop_front();
                behind = g_out.line.size();
            }
            SendPicture(mine, behind);
        }
    });
    bool was_video = false, said_encoder = false, was_card = false;
    int video_fails = 0;
    Clock::time_point last_key{}, video_off_until{}, kept{}, since = Clock::now();
    uint32_t marks_seen = game_record::Marks(nullptr);
    while (g_host.run) {
        {
            std::unique_lock l(g_host.frame_lock);
            g_host.frame_cv.wait_for(l, Ms(100), [] { return g_host.frame_new || !g_host.run; });
            if (!g_host.frame_new) continue;
            g_host.frame_new = false;
            raw.swap(g_host.raw);
            rw = g_host.raw_w, rh = g_host.raw_h, views = g_host.raw_views, tag = g_host.raw_tag, made_us = g_host.raw_made_us;
        }
        if (!ClientConnected() || !rw || !rh || raw.size() < size_t(rw) * rh * 4) {
            was_video = false;  // (nobody is in: whoever comes next starts with a key picture)
            continue;
        }
        int64_t from = MicrosNow();
        // ---- as video (video.cpp), when the friend's game says it can unpack it and this PC can pack it. The first
        // unit, the first after a JPEG, a unit of a new size and one the friend's game asked for (it lost a picture
        // for good: what follows cannot be unpacked without) are key pictures; at most eight a second, a key picture
        // being four times a plain one.
        bool as_video = false, was_key = false;
        uint32_t w = rw, h = rh;
        Clock::time_point t = Clock::now();
        if (VideoWanted() && g_host.client_video.load() && t >= video_off_until) {
            bool key = !was_video;
            if (g_host.key_wanted.load() && t - last_key > Ms(120)) key = true;
            if (key) g_host.key_wanted = false;
            uint32_t vw = rw, vh = rh;
            if (game_video::Encode(raw.data(), rw, rh, rw * 4, key, g_host.quality.load(), unit, was_key, vw, vh)) {
                packed.swap(unit);
                as_video = true, video_fails = 0;
                w = vw, h = vh;  // (the picture as it is: the even part)
                if (was_key) last_key = t, g_rec.keys++;
                else if (key) g_host.key_wanted = true;  // (it was asked for and did not come: asked again)
                g_rec.video_pictures++;
            } else if (++video_fails >= 3) {
                // (three pictures in a row gave no unit: JPEG for half a minute, then the encoder is tried again; on
                // a PC that has no encoder at all, JPEG for good)
                video_fails = 0;
                if (game_video::CanEncode()) {
                    video_off_until = t + std::chrono::seconds(30);
                    LOGW("net: the pictures cannot be packed as video just now (%u x %u): they go out as JPEG, and video is tried again in half a minute", rw, rh);
                } else {
                    video_off_until = t + std::chrono::hours(24 * 365);
                    LOGW("net: this PC cannot pack video: the joined player's pictures go out as JPEG");
                }
            }
        }
        bool by_windows = false;
        if (!as_video && !Jpeg(raw.data(), rw, rh, rw * 4, kJpegQuality, packed, &by_windows)) continue;
        const bool by_card = as_video && game_video::PackedByCard();
        if (as_video != was_video || by_card != was_card || !said_encoder) {
            said_encoder = true, was_card = by_card;
            if (by_card != g_host.by_card.exchange(by_card)) g_pack.Clear();  // (the times of the one say nothing of the other's)
            const std::string who = as_video ? "H.264 video (" + game_video::EncoderName() + ")" : by_windows ? "JPEG pictures (Windows' encoder)" : "JPEG pictures (the port's own encoder)";
            LOGR("net: the joined player's pictures go out as %s", who.c_str());
        }
        was_video = as_video;
        g_host.as_video = as_video;
        uint32_t us = uint32_t(MicrosNow() - from);
        if (!was_key) g_pack.Add(us);  // (for Adapt: this picture's time from the renderer's rows to the packed bytes)
        g_host.pack_tenths = g_pack.Tenths();
        g_rec.encode_us += us;
        Most(g_rec.encode_worst_us, us);
        g_rec.pictures++;
        g_rec.picture_bytes += uint32_t(packed.size());
        if (t - since >= std::chrono::seconds(5)) {  // the record
            double span = std::chrono::duration<double>(t - since).count();
            uint32_t pictures = g_rec.pictures.exchange(0), pads = g_rec.pads.exchange(0);
            LOGI("net: host, last %.0f s: %u pictures sent (%u x %u, %.0f kB a second in %u packets, %.1f ms to pack one, %.1f at worst; %u left out: the packing was busy), %u sound packets; "
                 "%u controller packets came (%u missing, %u out of order, longest gap %u ms)",
                 span, pictures, w, h, g_rec.picture_bytes.exchange(0) / 1024.0 / span, g_rec.packets_out.exchange(0), pictures ? g_rec.encode_us.exchange(0) / 1000.0 / pictures : 0.0,
                 g_rec.encode_worst_us.exchange(0) / 1000.0, g_rec.left_out.exchange(0), g_rec.sounds.exchange(0), pads, g_rec.pads_missing.exchange(0), g_rec.pads_late.exchange(0),
                 g_rec.pad_gap_ms.exchange(0));
            LOGI("net: host: %u of them H.264 at quality %u, %u key pictures (%u asked for by the joined game), the sending took %.1f ms a picture (%.1f at worst) and fell behind %u times; the joined game says: %u%% of its pictures lost, "
                 "its packets wait %u ms, %u ms to unpack a picture, %u ms there and back; %u packets from strangers dropped",
                 g_rec.video_pictures.exchange(0), g_host.quality.load(), g_rec.keys.exchange(0), g_rec.keys_asked.exchange(0),
                 pictures ? g_rec.send_us.exchange(0) / 1000.0 / pictures : 0.0, g_rec.send_worst_us.exchange(0) / 1000.0, g_rec.fell_behind.exchange(0), g_host.client_lost.load(),
                 g_host.client_queue.load(), g_host.client_unpack.load(), g_host.client_trip.load(), g_rec.strangers.exchange(0));
            // (where the pictures of these seconds came from: a frame of the game is one picture of his, so fewer
            // than sixty a second here means the game drew fewer, or one of the three places below left some out)
            static uint32_t made_before = 0, dropped_before = 0;
            uint32_t made = gpu::g_friend.made.load(), dropped = gpu::g_friend.dropped.load();
            LOGI("net: host: the renderer made %u pictures of his view in these %.0f s (%u more it could not hand over: its buffers were all on their way), the longest wait from one to the next %.1f ms; "
                 "%u were more than the %u a second he gets and were left out (he asks for %u, this game draws %u frames a second)",
                 made - made_before, span, dropped - dropped_before, g_rec.gap_worst_us.exchange(0) / 1000.0, g_rec.too_close.exchange(0), g_host.rate.load(), g_host.client_rate.load(),
                 g_host.drawn.load());
            made_before = made, dropped_before = dropped;
            since = t;
        }
        id++;
        if (id == 1 || id % 600 == 0) LOGI("coop: picture %u to the joined player: %u x %u, %zu bytes%s", id, w, h, packed.size(), as_video ? " (video)" : "");
        // the detail record: a line for each picture, and the picture he is sent kept every three seconds exactly as
        // it was made (what HE saw: his view is not on this PC's screen), and at every mark (F9, or a check that
        // found something odd), beside the full picture of the window
        if (game_detail::On()) {
            game_detail::Line("sent %u %ux%u %zu bytes%s tag %u layout %u", id, w, h, packed.size(), as_video ? (was_key ? " video key" : " video") : "", tag, views);
            uint32_t marks = game_record::Marks(nullptr);
            bool marked = marks != marks_seen;
            marks_seen = marks;
            if (marked || t - kept >= std::chrono::seconds(3)) {
                if (!marked) kept = t;
                char name[64];
                std::snprintf(name, sizeof name, marked ? "/mark_%07.1f_p2.jpg" : "/%07.1f_p2.jpg", logx::Seconds());
                KeepStill(game_detail::PicturesDir() + name, raw, as_video ? nullptr : &packed, rw, rh);
            }
        }
        {   // to the sending thread (see Outgoing)
            std::lock_guard o(g_out.lock);
            if (!as_video) {
                while (!g_out.line.empty() && !(g_out.line.back().flags & 1)) g_out.line.pop_back();
            } else if (g_out.line.size() >= kVideoLine * std::max<uint32_t>(g_host.rate.load(), 60) / 60) {
                g_out.line.clear();
                g_host.key_wanted = true;
                g_rec.fell_behind++;
            }
            Outgoing::Item item;
            item.bytes = packed;
            item.id = id, item.w = w, item.h = h, item.made_ms = uint32_t(made_us / 1000), item.tag = tag;
            item.flags = uint8_t((as_video ? 1 : 0) | (was_key ? 2 : 0) | (views == 1 ? 4 : 0));
            g_out.line.push_back(std::move(item));
        }
        g_out.cv.notify_one();
    }
    g_out.cv.notify_all();
    if (sender.joinable()) sender.join();
    game_video::EncoderClose();
    std::lock_guard o(g_out.lock);
    g_out.line.clear();
}

// The renderer's picture for the friend (its own thread, a few milliseconds after the frame was shown).
void Sink(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t pitch, uint64_t made_us, uint32_t views, uint32_t tag) {
    static thread_local const bool first = (FirstInLine(false), true);
    (void)first;
    static std::atomic<uint32_t> calls{0};
    if (++calls == 1) LOGI("coop: the renderer hands over the joined player's pictures (%u x %u)", w, h);
    if (!g_host.run) return;
    // (a host that draws 120 frames a second: every second one is the friend's)
    // (A host that draws 120 frames a second: every second one is the friend's. Counted as a store that fills at
    // sixty a second and holds two at most, so that a frame which comes early after a late one, the game catching
    // up, is his picture too. Until 2026-12-23 a picture less than 12 ms after the one before was left out, which
    // took exactly those: up to nine in five seconds on a busy PC, each a picture shown twice on his screen.)
    // (Sixty, or as many as he asks for with his own Frame rate setting while the two PCs keep up: g_host.rate, Adapt.)
    static uint64_t seen = 0;
    static double store = 1.0;
    if (seen && made_us > seen) {
        Most(g_rec.gap_worst_us, uint32_t(std::min<uint64_t>(made_us - seen, 4000000000u)));
        store = std::min(2.0, store + double(made_us - seen) * double(std::clamp<uint32_t>(g_host.rate.load(), 30, kPicturesMost)) / 1e6);
    }
    seen = made_us;
    {   // how many frames a second this game hands over, counted over each second
        static uint64_t from = 0;
        static uint32_t count = 0;
        static bool play = true;
        if (!from || made_us < from) from = made_us, count = 0, play = true;
        count++;
        play &= views == 1;  // (the two players' own views, not the whole frame of a scene, a pause or a loading screen)
        if (made_us - from >= 1000000) {
            g_host.drawn = uint32_t(double(count - 1) * 1e6 / double(made_us - from) + 0.5);
            g_host.drawn_play = play ? g_host.drawn.load() : 0u;
            from = made_us, count = 1, play = views == 1;
        }
    }
    static const bool as_before = std::getenv("S2_TEST_PICTURE_GAP") != nullptr;  // (tests: the 12 ms rule, as it was)
    static uint64_t taken = 0;
    if (as_before ? (made_us - taken < 12000 && made_us >= taken) : store < 0.98) {
        g_rec.too_close++;
        return;
    }
    taken = made_us;
    store = std::max(0.0, store - 1.0);
    {
        std::lock_guard l(g_host.frame_lock);
        if (g_host.frame_new) g_rec.left_out++;
        g_host.raw.resize(size_t(w) * h * 4);
        for (uint32_t y = 0; y < h; y++) std::memcpy(g_host.raw.data() + size_t(y) * w * 4, bgra + size_t(y) * pitch, size_t(w) * 4);
        g_host.raw_w = w, g_host.raw_h = h, g_host.raw_views = views, g_host.raw_tag = tag, g_host.raw_made_us = made_us;
        g_host.frame_new = true;
    }
    g_host.frame_cv.notify_one();
}

// ---- joined ----------------------------------------------------------------------------------------------------------
struct Unit {
    uint32_t id = 0, made_ms = 0, tag = 0;
    std::vector<uint8_t> bytes;
    uint8_t flags = 0;
    uint16_t w = 0, h = 0;
};
struct ClientState {
    std::atomic<bool> run{false};
    std::thread unpack, pad;
    // Where the host's game is. While it is called, the places it may be at (`candidates`: its address from outside,
    // its address on its own network, an address its ring came from); once one of them has answered a knock,
    // `host` is that one (`picked`). All four under `lock`, with `called`: since when the candidates are called.
    sockaddr_in host{};
    std::vector<sockaddr_in> candidates;
    bool picked = false;
    Clock::time_point called{};
    Clock::time_point told{};      // when this PC's own address was first left for the host at the meeting point
    Clock::time_point heard{};     // when the host's first ring came (its packets reach this PC, its router is open)
    // The call made again in the middle of a game (the socket, "A call never goes out twice from one port"). Under
    // `lock` too.
    int again = 0;                 // 0 no; 1 it is on its way from a new port, beside the port of before; 2 the game goes on with the port it has (no other could be had, or the test's twin)
    sockaddr_in old_host{};        // 1: where the host's game was, for the port of before
    std::vector<sockaddr_in> old_candidates;
    uint32_t call = 0;             // goes up with every call of a joining: meet.cpp and the controller's thread begin again
    bool moved = false;            // the meeting point named another address for the host after this PC's own was left: the call starts over
    Clock::time_point held{};      // ... since then, behind a router that counts its ports up: no knock before the address servers have been asked from the new port
    std::string code;              // the invite code this joining began with ("": an address was typed)
    std::atomic<uint64_t> key{0};  // ... and its key (0 for a typed address)
    std::atomic<int> lookup{0};    // 0 no meeting point is needed, 1 it is being asked where the host is, 2 it has answered
    std::string name;
    uint32_t session = 0;
    std::atomic<uint32_t> generation{0};  // goes up with every joining: the receiving thread forgets the pictures it was building
    std::mutex lock;  // everything from here to `have_frame`
    std::condition_variable shown_cv;
    Clock::time_point joined{}, last_packet{}, last_frame{}, first_frame{};
    // the pictures: the unpacking thread fills its own buffer and swaps it with `ready`; the renderer swaps `ready`
    // with `front` when it is newer and shows `front`
    std::vector<uint8_t> ready, front;
    int ready_w = 0, ready_h = 0, front_w = 0, front_h = 0;
    uint32_t ready_serial = 0, front_serial = 0, paced_serial = 0;
    uint32_t ready_made = 0, ready_tag = 0;
    int64_t ready_us = 0;  // when the newest picture was handed over (microseconds)
    bool have_frame = false;
    // the units the receiving thread has put together wait here for the unpacking thread
    std::mutex unit_lock;
    std::condition_variable unit_cv;
    std::deque<Unit> units;
    std::atomic<bool> video_ok{false};       // this game unpacks H.264 (told to the host)
    std::atomic<uint32_t> key_asks{0};       // how often it has asked for a key picture (told to the host)
    std::atomic<uint32_t> unpack_tenths{0};  // how long a picture takes to unpack, evened out
    std::atomic<uint32_t> lost_percent{0}, queue_ms{0}, trip_ms{0};
    std::atomic<int> end{0};  // a thread asks for the end of the joining (EndJoin has the numbers)
    // (the first reason stands: a host that stops hosting says goodbye, and its "this game does not host" to a
    // controller packet that was on its way comes right behind)
    void End(int why) {
        int none = 0;
        end.compare_exchange_strong(none, why);
    }
    // the host's game, as its state packets have it
    std::atomic<uint32_t> host_flags{0}, host_rows{0};
    std::atomic<int64_t> host_state_at{0}, host_scene_since{0}, level_since{0};
    std::atomic<int> seen_edits{-1};
    std::atomic<bool> save_settings{false};
    // the host's clock less this PC's (ms), from the answers with the shortest way there and back
    std::atomic<int32_t> clock_offset{0};
    std::atomic<bool> have_offset{false};
    std::array<std::atomic<uint32_t>, 1024> sent_ms{};  // when each controller packet went out, by its number
    std::atomic<uint32_t> seq{0};
    std::atomic<int64_t> back_since{0};  // BACK is held since then (0: it is not)
    std::atomic<uint32_t> rumble_at{0}, rumble_seen{0};
    std::atomic<bool> rumbling{false};
} g_client;
std::atomic<bool> g_swallow{false};  // the BACK that left a game stays away from this game's menu until it is let go

// the unpacking thread publishes a picture
void Publish(std::vector<uint8_t>& mine, int w, int h, uint32_t made, uint32_t tag) {
    {
        std::lock_guard l(g_client.lock);
        if (!g_client.have_frame) {
            LOGR("coop: joined %s, the first picture is in (%d x %d)", g_client.name.c_str(), w, h);
            g_client.first_frame = Clock::now();
        }
        g_client.ready.swap(mine);
        g_client.ready_w = w, g_client.ready_h = h;
        g_client.ready_made = made, g_client.ready_tag = tag;
        g_client.ready_us = MicrosNow();
        g_client.ready_serial++;
        g_client.have_frame = true;
        g_client.last_frame = Clock::now();
    }
    g_client.shown_cv.notify_all();
}

// The unpacking thread. The receiving thread puts a unit together from its packets and leaves it here; this thread
// unpacks it and hands the picture to the renderer (a thread of its own, so that the host's sound and the next
// packets are not kept waiting for the milliseconds a picture takes).
// A unit of video builds on the picture before it. When one is missing (lost on the way for good, or the unpacker
// failed), nothing can be made of those that follow: the picture on the screen stays, the host is asked for a key
// picture (the count in this game's controller packets goes up, at most every 150 ms), and the units that come
// meanwhile are passed over. A key picture builds on nothing: with it the unpacker starts afresh.
void ClientUnpack() {
    FirstInLine(false);
    g_client.video_ok = VideoWanted() && game_video::CanDecode();
    LOGI("net: joined: this game %s", g_client.video_ok.load() ? "can unpack H.264 video: the host is told so" : "takes the host's pictures as JPEG");
    if (g_client.video_ok.load()) game_video::DecoderWarm();
    uint32_t last = 0;
    bool have = false, waiting = true;
    Clock::time_point asked{}, said = Clock::now();
    std::vector<uint8_t> mine;
    int fails = 0, pw = 0, ph = 0;
    auto ask = [&] {
        Clock::time_point t = Clock::now();
        if (t - asked < Ms(150)) return;
        asked = t;
        g_client.key_asks++;
        g_rec.key_asks++;
    };
    while (g_client.run) {
        Unit u;
        {
            std::unique_lock l(g_client.unit_lock);
            g_client.unit_cv.wait_for(l, Ms(100), [] { return !g_client.units.empty() || !g_client.run; });
            if (g_client.units.empty()) continue;
            u = std::move(g_client.units.front());
            g_client.units.pop_front();
        }
        int64_t from = MicrosNow();
        int w = 0, h = 0;
        if (u.flags & 1) {
            bool key = (u.flags & 2) != 0, in_order = have && u.id == last + 1;
            if (!key && (waiting || !in_order)) {
                if (!waiting && game_detail::On()) game_detail::Line("video: unit %u does not follow %u: a key picture is asked for", u.id, last);
                waiting = true;
                g_rec.video_waited++;
                ask();
                continue;
            }
            if (key) {
                if (have && (waiting || !in_order)) game_video::DecoderFlush();
                g_rec.keys_in++;
            }
            bool ok = game_video::Decode(u.bytes.data(), u.bytes.size(), [&](const uint8_t* y, const uint8_t* uv, int stride, int vw, int vh) {
                w = vw, h = vh;
                mine.resize(size_t(vw) * vh * 4);
                game_video::Nv12ToBgra(y, uv, stride, vw, vh, mine.data(), vw * 4);
            });
            if (!ok || w <= 0 || h <= 0) {
                // (the unpacker gave nothing for it: what follows builds on it)
                waiting = true, have = false;
                ask();
                if (++fails == 20) {
                    g_client.video_ok = false;
                    LOGW("net: joined: the video cannot be unpacked on this PC (20 units in a row gave no picture): the host is told to send JPEG pictures");
                }
                continue;
            }
            fails = 0, waiting = false, have = true, last = u.id;
        } else {
            int comp = 0;
            uint8_t* px = stbi_load_from_memory(u.bytes.data(), int(u.bytes.size()), &w, &h, &comp, 4);
            if (!px) continue;
            mine.resize(size_t(w) * h * 4);
            const uint8_t* s = px;
            uint8_t* d = mine.data();
            for (size_t i = 0, count = size_t(w) * h; i < count; i++, s += 4, d += 4) d[0] = s[2], d[1] = s[1], d[2] = s[0], d[3] = 255;
            stbi_image_free(px);
            have = false, waiting = true;  // (video that follows starts with a key picture)
        }
        uint32_t us = uint32_t(MicrosNow() - from);
        if (!(u.flags & 2)) g_unpack.Add(us);
        g_client.unpack_tenths = g_unpack.Tenths();
        g_rec.video_shown++;
        g_rec.video_us += us;
        Most(g_rec.video_worst_us, us);
        pw = w, ph = h;
        if (Clock::now() - said >= std::chrono::seconds(5)) {
            said = Clock::now();
            uint32_t count = g_rec.video_shown.exchange(0);
            LOGI("net: joined: %u pictures of %d x %d unpacked in 5 s (%s%s, %.1f ms each, %.1f at worst), %u key pictures came, %u units were passed over waiting for one, asked for one %u times",
                 count, pw, ph, (u.flags & 1) ? "video by " : "JPEG", (u.flags & 1) ? game_video::DecoderName() : "", count ? g_rec.video_us.exchange(0) / 1000.0 / count : 0.0, g_rec.video_worst_us.exchange(0) / 1000.0, g_rec.keys_in.exchange(0),
                 g_rec.video_waited.exchange(0), g_rec.key_asks.exchange(0));
        }
        Publish(mine, w, h, u.made_ms, u.tag);
    }
    game_video::DecoderClose();
}

void SoundIn(const uint8_t* b, int n);
std::string JoinNameNow();
uint32_t SoundExtraMs();
void HostRumble(uint16_t left, uint16_t right);

// A packet from the host (the receiving thread). The pictures are put together here: every part says which picture
// it is of and how many parts that has; a group's repair packet gives back one part of the group that did not come.
struct Building {
    uint16_t parts = 0, have = 0, last_len = 0, w = 0, h = 0;
    uint8_t flags = 0;
    uint32_t made = 0, tag = 0, crc = 0;
    std::vector<uint8_t> data;  // parts * kChunk bytes, a part that has not come is zeros
    std::vector<uint8_t> got;   // a byte for each part
    struct Group {
        uint16_t first = 0, step = 0, count = 0;  // its parts: first, first + step, ... (count of them)
        std::vector<uint8_t> p, q;                // its repair packets as they came (kChunk bytes each), empty: not here
    };
    std::vector<Group> groups;
};

// Every group of the picture that misses one or two parts and has the repair packets for it gets them back (the
// receiving thread; SendPicture has the arithmetic's account). Returns how many parts were made again.
uint32_t Mend(Building& p) {
    static thread_local std::vector<uint8_t> ps(kChunk), qs(kChunk);
    uint32_t mended = 0;
    for (const Building::Group& g : p.groups) {
        int miss[2] = {-1, -1}, missing = 0;
        for (int j = 0; j < int(g.count); j++)
            if (!p.got[size_t(g.first) + size_t(j) * g.step]) {
                if (missing < 2) miss[missing] = j;
                missing++;
            }
        const bool have_p = !g.p.empty(), have_q = !g.q.empty();
        if (!missing || missing > 2 || (missing == 1 && !have_p && !have_q) || (missing == 2 && !(have_p && have_q))) continue;
        // what the parts that are here leave of the two sums
        uint8_t* P = ps.data();
        uint8_t* Q = qs.data();
        if (have_p) std::memcpy(P, g.p.data(), kChunk);
        if (have_q) std::memcpy(Q, g.q.data(), kChunk);
        auto slot = [&](int j) { return p.data.data() + (size_t(g.first) + size_t(j) * g.step) * kChunk; };
        for (int j = 0; j < int(g.count); j++) {
            if (j == miss[0] || j == miss[1]) continue;
            if (have_p) MulAdd(P, slot(j), kChunk, 1);
            if (have_q) MulAdd(Q, slot(j), kChunk, g_field.Power(j));
        }
        if (missing == 1) {
            uint8_t* fix = slot(miss[0]);
            if (have_p) {
                std::memcpy(fix, P, kChunk);
            } else {  // Q is the part times its power of 2
                std::memset(fix, 0, kChunk);
                MulAdd(fix, Q, kChunk, g_field.Inverse(g_field.Power(miss[0])));
            }
        } else {
            // P = x + y and Q = a x + b y (a and b their powers of 2): x = (Q + b P) / (a + b), y = P + x
            const uint8_t a = g_field.Power(miss[0]), b = g_field.Power(miss[1]);
            uint8_t* x = slot(miss[0]);
            uint8_t* y = slot(miss[1]);
            MulAdd(Q, P, kChunk, b);
            std::memset(x, 0, kChunk);
            MulAdd(x, Q, kChunk, g_field.Inverse(uint8_t(a ^ b)));
            for (size_t i = 0; i < kChunk; i++) y[i] = P[i] ^ x[i];
        }
        for (int k = 0; k < missing; k++) p.got[size_t(g.first) + size_t(miss[k]) * g.step] = 1, p.have++, mended++;
    }
    return mended;
}
// A ring (the receiving thread): the host's game answers a knock, or calls this PC because the meeting point told it
// to. Its key says it is the game this one is calling, so it is believed wherever it comes from: the first answer
// decides where the host's game is, and a ring from a new place is a place to knock at.
void OnRing(const uint8_t* b, int n, const sockaddr_in& from, Clock::time_point now) {
    if (n < int(kRingBytes) || !g_client.run.load() || Get<uint32_t>(b, 20) == g_link.instance) return;
    uint64_t key = g_client.key.load();
    if (Get<uint64_t>(b, 8) != key) return;
    uint8_t flags = b[6];
    bool answer = (flags & 1) != 0;
    if (answer && Get<uint32_t>(b, 16) != g_client.session) return;  // (the answer to another joining's knock)
    char raw[21] = {};
    std::memcpy(raw, b + 24, 20);
    bool picked_now = false, moved = false, added = false, again_done = false;
    {
        std::lock_guard l(g_client.lock);
        bool known = false, same_pc = false;
        for (const sockaddr_in& c : g_client.candidates) known |= SameAddress(c, from), same_pc |= c.sin_addr.s_addr == from.sin_addr.s_addr;
        if (!key && !same_pc) return;  // (a typed address: only that PC is believed)
        if (b[5] != kProtocol) {
            g_client.End(5);
            return;
        }
        if (raw[0]) g_client.name = Plain(raw);
        if (flags & 2) {
            g_client.End(6);
            return;
        }
        if (!known && g_client.candidates.size() < 8) g_client.candidates.push_back(from), added = true;
        if (g_client.heard == Clock::time_point{}) g_client.heard = now;
        if (answer) {
            if (!g_client.picked) picked_now = true;
            // (it answers from another place than the one this game sends to, and nothing comes from that one: the
            // host's address changed under the game)
            else if (!SameAddress(from, g_client.host) && now - g_client.last_packet > Ms(1000)) moved = true;
            if (picked_now || moved) {
                g_client.host = from;
                g_client.picked = true;
                g_client.last_packet = now;
            }
            if (picked_now && g_client.again == 1) {  // (the call from the new port got through: the port of before is done with)
                g_client.again = 0;
                g_client.old_candidates.clear();
                OldPort(false);
                again_done = true;
            }
        }
    }
    Admit(from.sin_addr.s_addr, kAdmitMs);
    if (picked_now || moved) g_admitted.host_ip = from.sin_addr.s_addr;
    if (again_done) LOGR("net: the host's game answers the call from the new port (%u): that is the game's port from now on, the one of before is closed", unsigned(g_link.port.load()));
    if (picked_now) LOGR("coop: %s answers from %s%s", JoinNameNow().c_str(), Shown(from).c_str(), RangeAllowed(from.sin_addr.s_addr) ? " (an address of this PC's own networks)" : " (straight over the internet)");
    else if (moved) LOGR("net: the host's game answers from another address now (%s)", Shown(from).c_str());
    else if (added) LOGI("net: the host's game calls this PC from %s: knocks go there too", Shown(from).c_str());
}

// the joining ends before the host's game was reached: 5 another version, 6 full, 7 it does not host, 10 the code
// is not that game's
void OnRefusal(const uint8_t* b, int n, const sockaddr_in& from) {
    if (n < 7 || !g_client.run.load()) return;
    std::lock_guard l(g_client.lock);
    bool one = g_client.picked && SameAddress(from, g_client.host);
    for (const sockaddr_in& c : g_client.candidates) one |= c.sin_addr.s_addr == from.sin_addr.s_addr;
    if (one) g_client.End(b[5] == 1 ? 5 : b[5] == 3 ? 7 : b[5] == 4 ? 10 : 6);
}

void OnHostPacket(const uint8_t* b, int n, const sockaddr_in& from, Clock::time_point now) {
    static std::map<uint32_t, Building> open;  // the pictures being put together, by their numbers
    static uint32_t generation = 0, shown = 0;
    static std::vector<std::pair<Clock::time_point, uint32_t>> window;  // pictures that came, and lost before each, in the last 2 s
    static int32_t transit_min[2] = {INT32_MAX, INT32_MAX};             // the shortest way of a picture, this five seconds and the five before
    static Clock::time_point transit_turn{};
    static double queue = 0;
    static uint32_t trip_best = UINT32_MAX;
    static Clock::time_point trip_best_at{};
    static uint32_t stat_done = 0, stat_lost = 0, stat_repaired = 0, stat_held = 0, stat_given_up = 0, stat_bad = 0;
    static uint32_t state_stamp = 0;
    static bool have_state = false, have_rumble = false;
    struct Done {
        Unit unit;
        Clock::time_point at;
    };
    static std::map<uint32_t, Done> done;  // whole pictures that wait for the one before them
    {
        std::lock_guard l(g_client.lock);
        if (!g_client.picked || !SameAddress(from, g_client.host)) return;
    }
    if (uint32_t g = g_client.generation.load(); g != generation) {
        generation = g, shown = 0, queue = 0, trip_best = UINT32_MAX;
        open.clear(), window.clear(), done.clear();
        transit_min[0] = transit_min[1] = INT32_MAX;
        stat_done = stat_lost = stat_repaired = stat_held = stat_given_up = 0;
        have_state = have_rumble = false;
    }
    // Whole pictures go to the unpacker in the order they were made. A unit of video builds on the one before it:
    // when one is whole and the one before it is not, it waits a moment (kHoldMs), for on a line whose packets
    // overtake each other the missing part is a few milliseconds behind, and passing the unit over costs a key
    // picture and a tenth of a second without a new picture. A key picture and a JPEG stand for themselves: they
    // never wait, and what waited before them is dropped.
    auto release = [&] {
        for (auto it = done.end(); it != done.begin();) {
            --it;
            const Unit& u = it->second.unit;
            if (!(u.flags & 1) || (u.flags & 2)) {
                done.erase(done.begin(), it);
                break;
            }
        }
        while (!done.empty()) {
            auto first = done.begin();
            uint32_t id = first->first;
            Unit& u = first->second.unit;
            bool follows = !shown || id == shown + 1, alone = !(u.flags & 1) || (u.flags & 2);
            if (!follows && !alone) {
                if (now - first->second.at < Ms(kHoldMs)) break;
                stat_given_up++;
            }
            uint32_t lost_now = shown && id > shown + 1 ? std::min<uint32_t>(id - shown - 1, 1000) : 0;
            stat_lost += lost_now, stat_done++;
            {   // the share of pictures lost in the last two seconds, for the host
                window.push_back({now, lost_now});
                while (!window.empty() && now - window.front().first > std::chrono::seconds(2)) window.erase(window.begin());
                uint32_t lost_sum = 0;
                for (const auto& w2 : window) lost_sum += w2.second;
                g_client.lost_percent = uint32_t(std::min<size_t>(100, lost_sum * 100 / (lost_sum + window.size())));
            }
            if (game_detail::On())
                game_detail::Line("got %u %ux%u %zu bytes%s tag %u, lost before it %u, wait %u ms, held %lld ms", id, unsigned(u.w), unsigned(u.h), u.bytes.size(),
                                  (u.flags & 1) ? ((u.flags & 2) ? " video key" : " video") : "", u.tag, lost_now, g_client.queue_ms.load(),
                                  static_cast<long long>(std::chrono::duration_cast<Ms>(now - first->second.at).count()));
            for (auto it = open.begin(); it != open.end();) it = int32_t(it->first - id) <= 0 ? open.erase(it) : std::next(it);
            shown = id;
            {
                std::lock_guard v(g_client.unit_lock);
                // (a JPEG stands for itself: one that still waits is passed over. Video that cannot keep up, by a second:
                // what waits is dropped and it starts again at a key picture)
                if (!(u.flags & 1))
                    while (!g_client.units.empty() && !(g_client.units.back().flags & 1)) g_client.units.pop_back();
                if (g_client.units.size() >= 60) g_client.units.clear();
                g_client.units.push_back(std::move(u));
            }
            g_client.unit_cv.notify_one();
            done.erase(first);
        }
    };
    if (!done.empty()) release();
    g_rec.bytes_in += uint32_t(n);
    {
        std::lock_guard l(g_client.lock);
        g_client.last_packet = now;
    }
    uint8_t type = b[4];
    if (type == kSound) {
        if (n >= 11) g_rec.sounds++, SoundIn(b, n);
        return;
    }
    if (type == kEcho) {  // the answer to a timed controller packet
        if (n < 17) return;
        uint32_t t = MsNow(), trip = t - Get<uint32_t>(b, 9);
        if (trip > 5000) return;
        g_rec.trip_us += trip * 1000, g_rec.trips++;
        Most(g_rec.trip_worst_us, trip * 1000);
        uint32_t even = g_client.trip_ms.load();
        g_client.trip_ms = even ? (even * 7 + trip + 4) / 8 : trip;
        // (the two PCs' clocks: the answers with the shortest way there and back say best how far apart they are)
        if (trip <= trip_best + 2 || now - trip_best_at > std::chrono::seconds(30)) {
            trip_best = trip, trip_best_at = now;
            g_client.clock_offset = int32_t(Get<uint32_t>(b, 13) + trip / 2 - t);
            g_client.have_offset = true;
        }
        return;
    }
    if (type == kState) {
        if (n < int(kStateBytes) || Get<uint32_t>(b, 20) != g_client.session) return;
        {   // (one that was overtaken on the way says what was true before the newest: passed over)
            uint32_t stamp = Get<uint32_t>(b, 16);
            if (have_state && int32_t(stamp - state_stamp) < 0) return;
            state_stamp = stamp, have_state = true;
        }
        uint32_t flags = b[6], before = g_client.host_flags.load();
        int64_t ms = SteadyMs();
        if ((flags & 2) && !(before & 2)) g_client.host_scene_since = ms, LOGI("coop: the host's game is in a scene: the picture is Player 1's view and this controller waits");
        if ((flags & 1) && !(before & 1)) g_client.level_since = ms, LOGI("coop: the host's game has a level in play");
        if (!(flags & 1) && ((before & 1) || !g_client.host_state_at.load())) LOGI("coop: the host's game has no level in play (its menus, or a loading screen)");
        g_client.host_flags = flags;
        g_client.host_rows = Get<uint16_t>(b, 12);
        g_client.host_state_at = ms;
        // my own settings, changed in the host's menu: they are mine, so they are kept on this PC
        int edits = b[7], seen = g_client.seen_edits.load();
        if (seen < 0) g_client.seen_edits = edits;
        else if (edits != seen) {
            g_client.seen_edits = edits;
            uint32_t invert = b[8] ? 1 : 0, speed = std::clamp<uint32_t>(b[9], 40, 100), volume = std::min<uint32_t>(b[10], 100), body = b[11];
            game_coop::g_p2_invert = invert, game_coop::g_p2_speed = speed, game_coop::g_p2_volume = volume, game_skins::g_p2_body = body;
            g_client.save_settings = true;
            LOGR("coop: my settings were changed in the host's menu and are kept on this PC (look %s, %u%%; volume %u%%; character %u)", invert ? "inverted" : "normal", speed, volume, body);
        }
        return;
    }
    if (type == kRumble) {
        if (n < 13) return;
        uint32_t count = Get<uint32_t>(b, 9);
        if (have_rumble && int32_t(count - g_client.rumble_seen.load()) < 0) return;  // (overtaken on the way)
        have_rumble = true;
        g_client.rumble_at = MsNow();
        if (count != g_client.rumble_seen.load() || !g_client.rumbling.load()) {
            g_client.rumble_seen = count;
            uint16_t left = Get<uint16_t>(b, 5), right = Get<uint16_t>(b, 7);
            g_client.rumbling = left || right;
            HostRumble(left, right);
        }
        return;
    }
    if (type == kBye) {
        if (n >= 9 && Get<uint32_t>(b, 5) == g_client.session) g_client.End(4);
        return;
    }
    if (type != kPart && type != kRepair) return;
    // ---- a part of a picture, or a group's repair packet
    if (n < int(kPartHead)) return;
    // (tests: S2_NET_DROP=<per cent> loses that share of these packets; 0.5 is half a per cent)
    static const int drop = std::getenv("S2_NET_DROP") ? int(std::atof(std::getenv("S2_NET_DROP")) * 100.0 + 0.5) : 0;
    if (drop && std::rand() % 10000 < drop) return;
    uint32_t id = Get<uint32_t>(b, 5);
    uint16_t parts = Get<uint16_t>(b, 13), part = Get<uint16_t>(b, 15), bytes = Get<uint16_t>(b, 17), last_len = Get<uint16_t>(b, 19);
    if (shown && int32_t(id - shown) <= 0) return;  // (a picture that is done with)
    if (!parts || parts > 4096 || !last_len || last_len > kChunk || part >= parts) return;
    if (type == kPart && (bytes != (part + 1 == parts ? last_len : uint16_t(kChunk)) || n < int(kPartHead) + int(bytes))) return;
    // (a repair packet: its group's first part where a part has its number; the group's count of parts, the count of
    // groups and which of the two it is where a part has its length)
    const uint16_t g_count = bytes & 0xFF, g_step = (bytes >> 8) & 0x7F;
    const bool g_q = (bytes & 0x8000) != 0;
    const size_t repair_len = parts == 1 ? last_len : kChunk;
    if (type == kRepair && (!g_step || part >= g_step || !g_count || int(g_count) != (int(parts) - int(part) + int(g_step) - 1) / int(g_step) || n < int(kPartHead + repair_len))) return;
    if (open.size() > 8 && !open.count(id)) open.erase(open.begin());  // (never more than a few half pictures)
    Building& p = open[id];
    if (!p.parts) {
        p.parts = parts, p.last_len = last_len;
        p.w = Get<uint16_t>(b, 9), p.h = Get<uint16_t>(b, 11);
        p.made = Get<uint32_t>(b, 21), p.tag = Get<uint32_t>(b, 25), p.flags = b[29], p.crc = Get<uint32_t>(b, 30);
        p.data.assign(size_t(parts) * kChunk, 0);
        p.got.assign(parts, 0);
    }
    if (p.parts != parts || p.last_len != last_len) return;
    if (type == kPart) {
        if (p.got[part]) return;
        std::memcpy(p.data.data() + size_t(part) * kChunk, b + kPartHead, bytes);
        p.got[part] = 1, p.have++;
    } else {
        Building::Group* g = nullptr;
        for (Building::Group& e2 : p.groups)
            if (e2.first == part && e2.step == g_step) g = &e2;
        if (!g && p.groups.size() < 128) {
            p.groups.push_back({});
            g = &p.groups.back();
            g->first = part, g->step = g_step, g->count = g_count;
        }
        if (g) {
            std::vector<uint8_t>& sum = g_q ? g->q : g->p;
            if (sum.empty()) {
                sum.assign(kChunk, 0);
                std::memcpy(sum.data(), b + kPartHead, repair_len);
            }
        }
    }
    if (p.have < p.parts) stat_repaired += Mend(p);
    if (p.have < p.parts) return;
    // ---- the picture is whole
    if (Crc(p.data.data(), size_t(p.parts - 1) * kChunk + p.last_len) != p.crc) {
        // (never seen in a test; if it ever is, the picture is dropped as if it had not come: for video the next one
        // finds it missing and a key picture is asked for)
        static Clock::time_point said_bad{};
        if (now - said_bad > std::chrono::seconds(10)) said_bad = now, LOGE("coop: picture %u came whole with a wrong check sum (%u parts): dropped", id, unsigned(p.parts));
        stat_bad++;
        open.erase(id);
        return;
    }
    {   // how much longer than the best case this picture took from the host's screen to here: the packets wait
        // somewhere on the way when more is sent than the line carries
        int32_t transit = int32_t(MsNow() - p.made);
        if (now - transit_turn > std::chrono::seconds(5)) transit_turn = now, transit_min[1] = transit_min[0], transit_min[0] = INT32_MAX;
        transit_min[0] = std::min(transit_min[0], transit);
        int32_t best = std::min(transit_min[0], transit_min[1]);
        queue += (double(transit - best) - queue) / 8.0;
        g_client.queue_ms = uint32_t(std::clamp(queue, 0.0, 60000.0));
    }
    {
        Done d;
        Unit& u = d.unit;
        u.id = id, u.made_ms = p.made, u.tag = p.tag, u.flags = p.flags, u.w = p.w, u.h = p.h;
        u.bytes.assign(p.data.begin(), p.data.begin() + (size_t(p.parts - 1) * kChunk + p.last_len));
        d.at = now;
        if (shown && id != shown + 1 && (u.flags & 1) && !(u.flags & 2)) stat_held++;
        open.erase(id);
        if (done.size() >= 16) done.erase(done.begin());
        done[id] = std::move(d);
    }
    release();
    static Clock::time_point said{};
    if (now - said >= std::chrono::seconds(5)) {
        said = now;
        LOGI("coop: stream: %u pictures came whole in 5 s, %u lost, %u parts made again from repair packets, %u with a wrong check sum; %u were whole before the one before them and waited for it, %u of those in vain",
             stat_done, stat_lost, stat_repaired, stat_bad, stat_held, stat_given_up);
        stat_done = stat_lost = stat_repaired = stat_held = stat_given_up = stat_bad = 0;
    }
}

// the receiving thread, fifty times a second, while joined
void ClientTick(Clock::time_point now) {
    if (!g_client.run) return;
    Clock::time_point joined, last_packet, called;
    bool have, coded;
    {
        std::lock_guard l(g_client.lock);
        joined = g_client.joined, last_packet = g_client.last_packet, have = g_client.have_frame, called = g_client.called;
        coded = !g_client.code.empty();
    }
    bool answered = last_packet != Clock::time_point{};
    // (a game found through its code is called for half a minute from when the meeting point said where it is; the
    // asking itself is meet.cpp's and ends by itself)
    if (!answered && called != Clock::time_point{} && now - called > Ms(coded ? kCallTimeout : kConnectTimeout)) g_client.End(2);
    if (answered && now - last_packet > Ms(kHostTimeout)) g_client.End(3);
    {   // (nothing from the host's PC for a moment: one of the two addresses may have changed)
        static bool was_quiet = false;
        static uint32_t generation = 0;
        static Clock::time_point since{};
        bool quiet = answered && now - last_packet > Ms(kLinkQuiet);
        if (generation != g_client.generation.load()) generation = g_client.generation.load(), was_quiet = false;
        if (quiet && !was_quiet) {
            // (a game joined by code takes a new port for it, and asks the address servers from that one: CallAgain)
            since = last_packet;
            if (!coded || !FreshPorts()) StunFresh();
            LOGR("net: nothing has come from the host's PC for %.1f s: the two games look for each other again", kLinkQuiet / 1000.0);
        }
        if (!quiet && was_quiet) LOGR("net: the host's PC is heard again, after %.1f s", std::chrono::duration<double>(now - since).count());
        was_quiet = quiet;
    }
    if (!answered || now - last_packet > Ms(kLinkQuiet)) StunWant();
    {   // tests: S2_TEST_SPOIL_AT=<seconds>[,<seconds>...] is a script's "!SPOIL" without a script: so long after the
        // host's game first answered this joining, the port in use is dead
        static const std::vector<double> at = [] {
            std::vector<double> v;
            if (const char* text = std::getenv("S2_TEST_SPOIL_AT"))
                for (const char* p = text; *p;) {
                    char* end = nullptr;
                    double s = std::strtod(p, &end);
                    if (end == p) break;
                    v.push_back(s);
                    p = *end == ',' ? end + 1 : end;
                }
            return v;
        }();
        static size_t done = 0;
        static uint32_t generation = 0;
        static Clock::time_point first{};
        if (!at.empty()) {
            if (generation != g_client.generation.load()) generation = g_client.generation.load(), done = 0, first = Clock::time_point{};
            if (answered && first == Clock::time_point{}) first = now;
            if (first != Clock::time_point{} && done < at.size() && std::chrono::duration<double>(now - first).count() >= at[done]) done++, game_net::TestSpoil();
        }
    }
    // (the rumble ends when the host stops saying it is on)
    if (g_client.rumbling.load() && MsNow() - g_client.rumble_at.load() > 400) g_client.rumbling = false, HostRumble(0, 0);
    static Clock::time_point said = now, waiting_said{};
    if (!have && now - joined > std::chrono::seconds(8) && now - waiting_said > std::chrono::seconds(10)) {
        waiting_said = now;
        LOGI("net: joining, no picture yet after %.0f s: %s", std::chrono::duration<double>(now - joined).count(),
             answered ? "the host's game answers (it has no level in play, or its first picture is on the way)" : "nothing has come back from the host's PC");
    }
    if (now - said < std::chrono::seconds(5)) return;
    said = now;
    if (!answered) return;
    uint32_t trips = g_rec.trips.exchange(0), trip = g_rec.trip_us.exchange(0), worst = g_rec.trip_worst_us.exchange(0);
    uint32_t ages = g_rec.ages.exchange(0), age = g_rec.age_ms.exchange(0), age_worst = g_rec.age_worst_ms.exchange(0);
    uint32_t loops = g_rec.loops.exchange(0), loop = g_rec.loop_ms.exchange(0), loop_worst = g_rec.loop_worst_ms.exchange(0);
    const uint32_t shown_now = g_rec.shown.load();
    LOGI("net: joined, last 5 s: %u pictures shown, %.0f kB a second came in, %u sound packets (%u came before an earlier one and waited for it, %u places were covered, %u came too late, the sound ran dry %u times; %u ms more are kept in store), %u controller packets sent; to the host and back %.1f ms "
         "(%.1f at worst); a picture is %.0f ms old when this PC shows it (%u at worst); the controller is in the picture after %.0f ms (%u at worst); packets wait %u ms; %u%% of the pictures lost",
         g_rec.shown.exchange(0), g_rec.bytes_in.exchange(0) / 1024.0 / 5.0, g_rec.sounds.exchange(0), g_rec.sound_ahead.exchange(0), g_rec.sound_mended.exchange(0), g_rec.sound_late.exchange(0), g_rec.sound_dry.exchange(0), SoundExtraMs(), g_rec.pads_out.exchange(0),
         trips ? trip / 1000.0 / trips : 0.0, worst / 1000.0, ages ? double(age) / ages : 0.0, age_worst, loops ? double(loop) / loops : 0.0, loop_worst, g_client.queue_ms.load(),
         g_client.lost_percent.load());
    uint32_t shown = std::max<uint32_t>(1, shown_now), frames = g_rec.frames.exchange(0);
    LOGI("net: joined: %u pictures never reached the screen (a newer one was there first), %u frames showed a picture again; a picture waited %.1f ms for the screen (%.1f at worst); "
         "from one picture's wait to the next %.1f ms went by (%.1f at worst) %u times; %u times a picture was waiting already, %u times none came in 30 ms, the wait was %.1f ms",
         g_rec.skipped.exchange(0), g_rec.shown_again.exchange(0), g_rec.wait_us.exchange(0) / 1000.0 / shown, g_rec.wait_worst_us.exchange(0) / 1000.0,
         frames ? g_rec.frame_us.exchange(0) / 1000.0 / frames : 0.0, g_rec.frame_worst_us.exchange(0) / 1000.0, frames, g_rec.paced_at_once.exchange(0), g_rec.paced_out.exchange(0),
         frames ? g_rec.pace_us.exchange(0) / 1000.0 / frames : 0.0);
}

// ---- the picture on the joined PC's screen ---------------------------------------------------------------------------
// The renderer asks for the picture at every present (gpu::g_join): the newest one, as rows of blue, green, red and a
// fourth byte. Nothing until the first picture has been there a moment: cut straight from his menu to the middle of
// the host's game, a player could not tell what had happened (the first online session, November).
const uint8_t* Source(uint32_t& w, uint32_t& h, uint32_t& pitch, uint32_t& serial) {
    if (!g_client.run) return nullptr;
    std::lock_guard l(g_client.lock);
    if (!g_client.have_frame) return nullptr;
    Clock::time_point now = Clock::now();
    if (now - g_client.first_frame < Ms(kJoiningMs)) return nullptr;
    if (g_client.ready_serial != g_client.front_serial) {
        g_client.front.swap(g_client.ready);
        g_client.front_w = g_client.ready_w, g_client.front_h = g_client.ready_h;
        if (g_client.front_serial) g_rec.skipped += g_client.ready_serial - g_client.front_serial - 1;
        g_client.front_serial = g_client.ready_serial;
        g_rec.shown++;
        {
            uint32_t waited = uint32_t(std::clamp<int64_t>(MicrosNow() - g_client.ready_us, 0, 1000000));
            g_rec.wait_us += waited;
            Most(g_rec.wait_worst_us, waited);
        }
        // how old the picture is now, by the host's clock, and how long ago the controller packet it was made with left
        uint32_t t = MsNow();
        if (g_client.have_offset.load()) {
            int32_t age = int32_t(t + uint32_t(g_client.clock_offset.load()) - g_client.ready_made);
            if (age >= 0 && age < 5000) g_rec.age_ms += uint32_t(age), g_rec.ages++, Most(g_rec.age_worst_ms, uint32_t(age));
        }
        if (uint32_t tag = g_client.ready_tag) {
            uint32_t sent = g_client.sent_ms[tag & 1023].load();
            int32_t loop = int32_t(t - sent);
            if (sent && loop >= 0 && loop < 2000 && g_client.seq.load() - tag < 1000) g_rec.loop_ms += uint32_t(loop), g_rec.loops++, Most(g_rec.loop_worst_ms, uint32_t(loop));
        }
    } else {
        g_rec.shown_again++;
    }
    int pw = g_client.front_w, ph = g_client.front_h;
    if (pw <= 0 || ph <= 0 || g_client.front.size() < size_t(pw) * ph * 4) return nullptr;
    static uint32_t calls = 0;
    if (++calls % 600 == 1) {  // (a check now and then: is there a picture in it)
        uint64_t sum = 0;
        for (size_t i = 0; i + 2 < g_client.front.size(); i += 4 * 37) sum += g_client.front[i] + g_client.front[i + 1] + g_client.front[i + 2];
        LOGI("coop: showing the host's picture (present %u, %d x %d, average level %.1f of 255)", calls, pw, ph, double(sum) / double(g_client.front.size() / (4 * 37) * 3 + 1));
    }
    {   // tests: S2_JOIN_DUMPS=<seconds,seconds,...> with S2_JOIN_DUMP=<file.bmp>: the picture shown at those seconds
        // after the first one, as <file>_<seconds>.bmp; without the list, one picture after 20 s
        static const char* path = std::getenv("S2_JOIN_DUMP");
        static const std::vector<int> times = [] {
            std::vector<int> out;
            for (const char* c = std::getenv("S2_JOIN_DUMPS"); c && *c;) {
                out.push_back(std::atoi(c));
                c = std::strchr(c, ',');
                if (c) c++;
            }
            if (out.empty()) out.push_back(20);
            return out;
        }();
        static size_t next = 0;
        if (path && next < times.size() && now - g_client.first_frame >= std::chrono::seconds(times[next])) {
            std::string name = path;
            if (name.size() > 4) name.resize(name.size() - 4);
            name += "_" + std::to_string(times[next]) + ".bmp";
            // (written by a thread of its own: on a slow disk these megabytes took 4 and 5 seconds, in which this
            // game stood still with the link's lock held and took the host for gone: the test disturbed its game)
            uint32_t bytes = uint32_t(pw) * uint32_t(ph) * 4u;
            std::vector<uint8_t> copy(g_client.front.begin(), g_client.front.begin() + bytes);
            std::thread([name, copy = std::move(copy), pw, ph, bytes, seconds = times[next]] {
                if (FILE* f = std::fopen(name.c_str(), "wb")) {
                    uint32_t head[13] = {bytes + 54u, 0, 54, 40, uint32_t(pw), uint32_t(-ph), 1u | (32u << 16), 0, bytes, 2835, 2835, 0, 0};
                    std::fwrite("BM", 1, 2, f);
                    std::fwrite(head, 4, 13, f);
                    std::fwrite(copy.data(), 1, bytes, f);
                    std::fclose(f);
                    LOGI("coop: the picture shown %d s after the first one was written to %s", seconds, name.c_str());
                }
            }).detach();
            next++;
        }
    }
    w = uint32_t(pw), h = uint32_t(ph), pitch = uint32_t(pw) * 4, serial = g_client.front_serial;
    return g_client.front.data();
}

// The joined game stands still while its window shows the host's pictures (app::g_hold_frame, asked on the game's
// own thread after every frame it has shown). Each call waits for a picture that has not been shown yet, 30 ms at
// most, and the frame is then presented again with that picture over it: every picture is shown once and the moment
// it has come, whatever this PC's own game would be doing.
//   As it was at first, the game went on with its own frames (its main menu, hidden behind the pictures) and each
//   frame waited for a picture: the 7 ms of such a frame lay between a picture's arrival and the screen, so a picture
//   was 10 ms older when it was shown, and the next one came during those milliseconds often enough that one picture
//   in six was never shown (measured in the first tests of two copies of the game, 2026-12-22; on a PC that was
//   busy with something else it was one in three).
//   What a frame of the game does for the online game is done from here meanwhile (Frame: the end of the joining).
bool HoldFrame() {
    if (!g_client.run) return false;
    game_net::Frame();
    if (!g_client.run) return false;
    static int64_t left = 0;
    int64_t in = MicrosNow();
    std::unique_lock l(g_client.lock);
    // (until the first picture is on the screen this PC's own menu goes on, with the words that say what is happening)
    if (!g_client.have_frame || Clock::now() - g_client.first_frame < Ms(kJoiningMs)) {
        left = 0;
        return false;
    }
    if (left) {
        uint32_t frame = uint32_t(std::clamp<int64_t>(in - left, 0, 1000000));
        g_rec.frames++, g_rec.frame_us += frame;
        Most(g_rec.frame_worst_us, frame);
    }
    if (g_client.ready_serial != g_client.paced_serial) g_rec.paced_at_once++;
    else if (!g_client.shown_cv.wait_for(l, Ms(30), [] { return g_client.ready_serial != g_client.paced_serial || !g_client.run; })) g_rec.paced_out++;
    g_client.paced_serial = g_client.ready_serial;
    left = MicrosNow();
    g_rec.pace_us += uint32_t(std::clamp<int64_t>(left - in, 0, 1000000));
    game_watchdog::Held();
    return g_client.run.load();
}

// How many of the host's pictures a second this PC asks for: its own Frame rate setting (Options, Display: 60, 120,
// the monitor's rate, or no limit, which is the monitor's rate here: more than it shows cannot be seen), and no more
// than the monitor shows while VSync is on. The host's game sends that many if it draws that many frames itself and
// the two PCs keep up (Adapt); sixty otherwise, as before.
uint32_t WantedPictures() {
    const app::Settings& s = app::Get();
    uint32_t monitor = app::MonitorRate(), want = s.fps_cap;
    if (want == app::kFpsCapRefresh) want = monitor > 3 ? monitor - 3 : 60;  // (as app::Pace counts it)
    else if (!want) want = monitor ? monitor : 60;
    if (s.vsync && monitor) want = std::min(want, monitor);
    return std::clamp<uint32_t>(want, 30, kPicturesMost);
}

// ---- the call, made again ------------------------------------------------------------------------------------------
// See the socket ("A call never goes out twice from one port"). Both on the controller's thread, with g_client.lock
// held.
// Nothing has come from the host's game for a second, in a game joined by code: the game goes on as it was on its
// port, and the call is made again from a new one, from the start: where the host is now is the meeting point's to
// say, so no place is called until it has.
void CallAgain() {
    const unsigned was = g_link.port.load();
    if (!FreshPorts() || !FreshPort(true)) {
        if (FreshPorts()) StunFresh();  // (as before 2026-12-23: on the port it has; the twin's own asking is ClientTick's)
        g_client.again = 2;
        return;
    }
    g_client.again = 1;
    g_client.old_host = g_client.host;
    g_client.old_candidates = g_client.candidates;
    g_client.picked = false;
    g_client.candidates.clear();
    g_client.called = g_client.told = g_client.heard = Clock::time_point{};
    g_client.call++;
    g_rec.openers = 0;
    LOGR("net: nothing has come from the host's PC for %.1f s: the game goes on as it was on its port (%u), and calls the host's game again from a new one (%u), the careful way of a first call",
         kLinkQuiet / 1000.0, was, unsigned(g_link.port.load()));
}
// During a call, the meeting point names another address for the host's game after this PC's own was left for it,
// and no ring has come: the host may have rung from there before this PC's router was open for that address, and
// a remembering router has spoilt the conversation between this port and that address. From another new port,
// with the opening packets first again.
void CallMoved(Clock::time_point now) {
    const int kind = g_stun.kind.load();
    if (g_client.picked || g_client.again == 2 || g_client.candidates.empty() || kind == 3 || (kind == 2 && !g_stun.counting)) return;
    const unsigned was = g_link.port.load();
    if (!FreshPort(false)) return;
    // (A router that gives every destination the next port: the address servers must be sent to from the new port
    // before the host is, as in a first call, where meet.cpp asks them first. The host's game is told the port after
    // the highest they saw, and that has to be the one the first knock gets. Until 2026-12-23 the knocks went first
    // here, the host was already known: it rang port 52019 while the way through this PC's router was 52008, and
    // the friend was lost for good, test game g15. S2_TEST_HELD_ASBEFORE=1 is that, for the test's twin.)
    static const bool held_before = std::getenv("S2_TEST_HELD_ASBEFORE") != nullptr;
    const bool hold = g_stun.counting.load() && !held_before;  // (what this PC's router did the last time it was seen: the answer for the port of a moment ago may not be in yet)
    g_client.held = hold ? now : Clock::time_point{};
    g_client.called = hold ? Clock::time_point{} : now;
    g_client.told = g_client.heard = Clock::time_point{};
    g_client.call++;
    g_rec.openers = 0;
    LOGR("net: the meeting point names another address for the host's game (%s) after this PC's own was left for it: the call starts over from a new port (%u; it was %u)",
         Shown(g_client.candidates[0]).c_str(), unsigned(g_link.port.load()), was);
}

// ---- the joined PC's controller ---------------------------------------------------------------------------------------
// A thread of its own reads the controller 250 times a second and sends it (the game's own frames read it sixty times
// a second: up to 16 ms of a press's way to the host would be spent waiting here). BACK held for two seconds leaves.
void PadThread() {
    FirstInLine(true);
    // (as pad.cpp: a hidden test run plays its scripts and nothing else, the controllers of this PC are in the
    // owner's hands)
    const bool hidden = std::getenv("XBE_TEST_HIDDEN") != nullptr && !input::TestPads() && !std::getenv("S2_TEST_REAL_PADS");
    uint16_t cw = 0, ch = 0, wish = 60;
    Clock::time_point read{}, knocked{}, probed{};
    std::string name = MyNameNow();
    // (`life`: 0 a knock that travels the whole way; else an opening packet with that many hops to live. Opening
    // packets do not go through the test line: they are not on the way between the two games.)
    // (`old`: from the port of before, while the call from a new port is on its way)
    auto knock = [](const sockaddr_in& to, int life = 0, bool old = false) {
        uint8_t pkt[kKnockBytes] = {};
        Head(pkt, kKnock);
        pkt[5] = kProtocol;
        pkt[6] = uint8_t(g_stun.kind.load() == 2 ? 1 : 0);
        pkt[7] = uint8_t(life);
        Put<uint64_t>(pkt, 8, g_client.key.load());
        Put<uint32_t>(pkt, 16, g_client.session);
        Put<uint32_t>(pkt, 20, g_link.instance);
        if (old) OldSend(pkt, sizeof pkt, to);
        else if (!life) SendTo(to, pkt, sizeof pkt);
        else if (!CutOut()) RawSend(pkt, sizeof pkt, to, life), g_rec.openers++;
    };
    static const int open_hold = std::getenv("S2_OPEN_HOLD") ? std::atoi(std::getenv("S2_OPEN_HOLD")) : kOpenHold;
    int holding = 0;  // 0 not yet, 1 the call's careful beginning, 2 over
    uint32_t call_seen = 0;
    Clock::time_point old_knocked{};
    while (g_client.run) {
        Clock::time_point now = Clock::now();
        input::Pad p{};
        if (!hidden) p = input::PollRaw(0);
        p.connected = true;
        game_pad::Made(p);
        HWND window = static_cast<HWND>(app::Window());
        // the keyboard's teleport: T held is A+B+X+Y held (coop.cpp counts the five seconds)
        if (GetForegroundWindow() == window && (GetAsyncKeyState('T') & 0x8000)) p.analog[0] = p.analog[1] = p.analog[2] = p.analog[3] = 255;
        bool back = (p.buttons & 32) != 0;
        int64_t ms = SteadyMs(), since = g_client.back_since.load();
        if (!back) g_client.back_since = 0;
        else if (!since) g_client.back_since = ms;
        else if (ms - since > kLeaveHold) g_client.End(1);
        // Where the host's game is, and the knocks: twenty a second at every place it may be until one answers (ten
        // after three seconds), then one a second to that place, and ten a second everywhere again when nothing
        // has come from it for a moment. A second of calling without an answer: the six ports after the first
        // place's are knocked at too, if this PC's router is the kind with one port for every destination (see
        // HostTick and the head of this file).
        sockaddr_in host, old_host;
        std::vector<sockaddr_in> places;
        bool picked, coded, deaf, again;
        uint32_t call;
        Clock::time_point began, told, heard;
        {
            std::lock_guard l(g_client.lock);
            coded = !g_client.code.empty();
            // (the socket, "A call never goes out twice from one port")
            if (g_client.again == 2 && g_client.picked && now - g_client.last_packet <= Ms(kLinkQuiet)) g_client.again = 0;  // (heard again: the next silence is a new one)
            if (coded && g_client.picked && !g_client.again && now - g_client.last_packet > Ms(kLinkQuiet)) CallAgain();
            if (g_client.moved) g_client.moved = false, CallMoved(now);
            host = g_client.host, places = g_client.candidates, picked = g_client.picked;
            if (g_client.held != Clock::time_point{}) {  // (see CallMoved)
                if (picked || g_stun.kind.load() != 0 || now - g_client.held > Ms(1500)) {
                    g_client.held = Clock::time_point{};
                    if (!picked) g_client.called = now;
                } else places.clear();
            }
            told = g_client.told, heard = g_client.heard;
            again = g_client.again == 1, old_host = g_client.old_host, call = g_client.call;
            bool quiet = picked && now - g_client.last_packet > Ms(kLinkQuiet);
            deaf = quiet || again;
            began = !picked ? g_client.called : quiet ? g_client.last_packet + Ms(kLinkQuiet) : Clock::time_point::max();
            if (picked && !quiet) places.clear();
        }
        if (call != call_seen) call_seen = call, holding = 0, knocked = probed = Clock::time_point{};  // (a call from the start)
        bool calling = began != Clock::time_point::max();
        // The careful beginning of a call by code (the head of this file, "who sends first matters"): until the
        // host's first ring has come, this PC's knocks to an address of the internet are opening packets. They
        // end with the first ring, or so long after this PC's address was left for the host without one (from
        // when the host's address was known, if this PC's own never could be left).
        int life = 0;
        if (coded && !picked && began != Clock::time_point{} && holding != 2 && OpenerLife() > 0) {
            Clock::time_point from = told != Clock::time_point{} ? told : began;
            int kind = g_stun.kind.load();
            // (In a call made again the address servers may only seem silent: the line was down a moment ago, and
            // they are asked every second. They have a second and a half from when the host's address is known,
            // and the knocks are opening packets meanwhile.)
            if (kind == 3 && again && now - began < Ms(1500)) kind = 0;
            if (kind == 3 || (kind == 2 && !g_stun.counting)) {  // (this PC cannot be rung: nothing to open, and nothing to wait for)
                LOGR("net: %s: this PC's knocks travel the whole way from the start", kind == 3 ? "the address servers do not answer, so the host's game cannot be told where this PC is"
                                                                                              : "this PC's router gives every destination another outside port at random, so the host's game cannot be told the one for it");
                holding = 2;
            } else if (heard != Clock::time_point{} || now - from >= Ms(open_hold)) {
                if (heard != Clock::time_point{})
                    LOGR("net: the host's game is heard %.1f s after its address was known (%u opening packets had gone out): this PC's knocks travel the whole way now",
                         std::chrono::duration<double>(heard - began).count(), g_rec.openers.load());
                else
                    LOGR("net: nothing has come from the host's game %.0f s after this PC's address was left for it (%u opening packets went out): this PC's knocks travel the whole way all the same",
                         std::chrono::duration<double>(now - from).count(), g_rec.openers.load());
                holding = 2;
            } else {
                life = OpenerLife();
                if (!holding) {
                    holding = 1;
                    LOGR("net: this PC's first knocks live for %d hops: they open this PC's router for the host's call and go no further; the host's game sends the first packet that arrives", life);
                }
            }
        }
        auto reach = [&](const sockaddr_in& to) { knock(to, life && !RangeAllowed(to.sin_addr.s_addr) ? life : 0); };
        if (now - knocked >= Ms(!calling ? 1000 : now - began < std::chrono::seconds(3) ? 50 : 100)) {
            knocked = now;
            if (picked) knock(host);
            for (const sockaddr_in& c : places)
                if (!picked || !SameAddress(c, host)) reach(c);
            // (As opening packets the six go from the start: a host behind a counting router rings from one of
            // those ports, and this PC's router has to be open for it before the ring comes. S2_TEST_PROBE_LATE=1:
            // after a second as before, for the test's twin.)
            static const bool probe_late = std::getenv("S2_TEST_PROBE_LATE") != nullptr;
            if (calling && coded && !places.empty() && ((life && !probe_late) || now - began > std::chrono::seconds(1)) && now - began < std::chrono::seconds(20) && now - probed >= Ms(200) &&
                g_stun.kind.load() != 2 && !RangeAllowed(places[0].sin_addr.s_addr)) {
                probed = now;
                for (int d = 1; d <= kProbePorts; d++) {
                    uint32_t port = uint32_t(ntohs(places[0].sin_port)) + uint32_t(d);
                    if (port <= 65535) reach(Address(places[0].sin_addr.s_addr, uint16_t(port)));
                }
            }
        }
        if (!picked && !again) {  // (no controller packets before the host's game has answered: they are for its game)
            std::this_thread::sleep_for(Ms(10));
            continue;
        }
        if (now - read > Ms(500)) {  // this window's picture: the window, in the shape this PC's settings give the picture
            read = now;
            RECT rc{};
            uint32_t ww = 0, wh = 0;
            if (GetClientRect(window, &rc) && rc.right > 0 && rc.bottom > 0) ww = uint32_t(rc.right), wh = uint32_t(rc.bottom);
            if (const char* test = std::getenv("S2_TEST_WINDOW")) std::sscanf(test, "%ux%u", &ww, &wh);
            float shape = game_view::OwnShape();
            if (ww && wh && shape > 0.2f) {
                float pw = std::min(float(ww), float(wh) * shape), ph = pw / shape;
                cw = uint16_t(std::clamp(int(pw + 0.5f) & ~1, 64, 16384)), ch = uint16_t(std::clamp(int(ph + 0.5f) & ~1, 64, 16384));
            }
            name = MyNameNow();
            uint16_t want = uint16_t(WantedPictures());
            if (want != wish) LOGR("net: this PC asks the host's game for %u pictures a second (its own Frame rate setting)", want);
            wish = want;
        }
        uint8_t pkt[kPadBytes] = {};
        Head(pkt, kPad);
        pkt[5] = kProtocol;
        uint32_t seq = ++g_client.seq;
        uint32_t t = MsNow();
        g_client.sent_ms[seq & 1023] = t ? t : 1;
        Put<uint32_t>(pkt, 6, seq);
        Put<uint16_t>(pkt, 10, p.buttons);
        std::memcpy(pkt + 12, p.analog, 8);
        Put<int16_t>(pkt, 20, p.lx), Put<int16_t>(pkt, 22, p.ly), Put<int16_t>(pkt, 24, p.rx), Put<int16_t>(pkt, 26, p.ry);
        // (2: nothing from the host has reached this PC for a second. What this player presses he presses at a
        // picture that stands still: the host lets his controller go until this PC hears it again.)
        pkt[28] = uint8_t((g_client.video_ok.load() ? 1 : 0) | (deaf ? 2 : 0));
        pkt[29] = uint8_t(g_client.key_asks.load());
        // this player's own settings go with his controller and the host applies them: he is Player 2 in the host's
        // game, and can change them in its pause menu (they come back in the host's state packets)
        pkt[30] = uint8_t(game_coop::g_p2_invert ? 1 : 0);
        pkt[31] = uint8_t(std::clamp<uint32_t>(game_coop::g_p2_speed, 40, 100));
        pkt[32] = uint8_t(std::min<uint32_t>(game_coop::g_p2_volume, 100));
        pkt[33] = uint8_t(std::min<uint32_t>(game_skins::g_p2_body, 255));
        Put<uint16_t>(pkt, 34, cw), Put<uint16_t>(pkt, 36, ch);
        pkt[38] = uint8_t(std::min<uint32_t>(g_client.lost_percent.load(), 100));
        {   // (milliseconds to unpack a picture; 0: not known yet)
            uint32_t tenths = g_client.unpack_tenths.load();
            pkt[39] = uint8_t(tenths ? std::clamp<uint32_t>((tenths + 5) / 10, 1, 255) : 0);
        }
        Put<uint16_t>(pkt, 40, uint16_t(std::min<uint32_t>(g_client.queue_ms.load(), 65535)));
        Put<uint16_t>(pkt, 42, uint16_t(std::min<uint32_t>(g_client.trip_ms.load(), 65535)));
        Put<uint32_t>(pkt, 44, t);
        Put<uint32_t>(pkt, 48, g_client.session);
        std::memcpy(pkt + 52, name.c_str(), std::min<size_t>(name.size(), 20));
        Put<uint16_t>(pkt, 72, wish);
        Put<uint16_t>(pkt, 74, uint16_t(std::min<uint32_t>(g_client.unpack_tenths.load(), 65535)));
        if (!picked) {
            // The call from a new port is on its way, and the port of before goes on as it was meanwhile: this PC's
            // controller, which says that nothing is heard (a line that carries only this direction keeps this
            // player's place in the host's game), and a knock ten times a second, to where the host's game was.
            OldSend(pkt, sizeof pkt, old_host);
            if (now - old_knocked >= Ms(100)) old_knocked = now, knock(old_host, 0, true);
            std::this_thread::sleep_for(Ms(10));
            continue;
        }
        SendTo(host, pkt, sizeof pkt);
        g_rec.pads_out++;
        std::this_thread::sleep_for(Ms(4));
    }
}

// ---- sound -----------------------------------------------------------------------------------------------------------
// The host's sound for the friend: what the host's mixer made (48 kHz, two channels), 16 bits, 5 ms a packet. On the
// friend's PC it is played in place of that game's own. The two PCs' sound cards do not run at exactly the same rate,
// so the store is kept between two marks by playing a little faster or slower (2 frames in 480, not to be heard).
//   Every packet has its place by its number. One that comes before an earlier one waits (`ahead`) until that one
// has come; the place of one that has still not come when the store is nearly played out is covered with the packet
// before it, fading, and if it comes after that it is too late. (At first a packet that was overtaken on the way
// was thrown away and covered at once: on a line with a few milliseconds of jitter a quarter of the sound was
// covering.) Late packets and a store that ran dry mean the line needs more in store: 10 ms more each time, up to
// 100, and less again after a quiet minute and a half.
struct Sound {
    std::mutex lock;
    std::deque<int16_t> ring;     // joined: the host's sound waiting to be played, in order
    std::map<uint32_t, std::vector<int16_t>> ahead;  // packets that came before one that is still missing
    uint32_t next = 0;            // the number of the packet the store ends before (0: none has come)
    uint32_t covered = 0;         // places in a row that were covered
    bool playing = false;
    std::vector<int16_t> last;    // the last packet's samples (to cover a gap with)
    uint32_t extra = 0;           // frames more kept in store after the sound ran dry or packets came too late
    Clock::time_point dry_at{}, late_at{};
    float prev[2] = {};
    std::vector<int16_t> pending;  // host: samples not yet sent
    uint32_t sent = 0;
} g_sound;
constexpr size_t kAudioStart = 1440, kAudioLow = 960, kAudioHigh = 2880, kAudioMost = 14400;  // frames: 30, 20, 60 and 300 ms
constexpr size_t kAheadMost = 40;  // packets waiting for an earlier one (200 ms): more, and that one is given up
uint32_t SoundExtraMs() {
    std::lock_guard l(g_sound.lock);
    return g_sound.extra / 48;
}

// (g_sound.lock is held) a packet's samples go into the store, and with them the ones that waited for it
void SoundAppend(const std::vector<int16_t>& pcm) {
    g_sound.ring.insert(g_sound.ring.end(), pcm.begin(), pcm.end());
    g_sound.last = pcm;
    g_sound.next++, g_sound.covered = 0;
}
void SoundDrain() {
    for (auto it = g_sound.ahead.begin(); it != g_sound.ahead.end() && it->first == g_sound.next; it = g_sound.ahead.erase(it)) SoundAppend(it->second);
}
// ... the place of the packet that is due is covered: the last one again, quieter each time, its ends faded so that
// nothing clicks; after four in a row, silence
void SoundCover() {
    static const float kGain[4] = {0.7f, 0.45f, 0.25f, 0.1f};
    size_t frames = g_sound.last.size() / 2;
    if (!frames) frames = kAudioFrames;
    if (g_sound.covered < 4 && g_sound.last.size() == frames * 2) {
        for (size_t i = 0; i < frames; i++) {
            float edge = std::min(1.0f, float(std::min(i, frames - 1 - i)) / 24.0f);
            for (int c = 0; c < 2; c++) g_sound.ring.push_back(int16_t(float(g_sound.last[i * 2 + size_t(c)]) * kGain[g_sound.covered] * edge));
        }
    } else {
        g_sound.ring.insert(g_sound.ring.end(), frames * 2, int16_t(0));
    }
    g_sound.next++, g_sound.covered++;
    g_rec.sound_mended++;
    SoundDrain();
}

void (*g_tap_before)(float* out, uint32_t frames) = nullptr;
// the output thread, each 10 ms block (48 kHz stereo float)
void SoundTap(float* out, uint32_t frames) {
    if (g_tap_before) g_tap_before(out, frames);  // (the test tooling's sound tap, when it is on)
    if (g_host.run.load() && ClientConnected()) {
        auto& p = g_sound.pending;
        for (uint32_t i = 0; i < frames * 2; i++) p.push_back(int16_t(std::lrintf(std::clamp(out[i], -1.0f, 1.0f) * 32767.0f)));
        uint8_t pkt[11 + kAudioFrames * 4];
        while (p.size() >= 2 * kAudioFrames) {
            Head(pkt, kSound);
            Put<uint32_t>(pkt, 5, ++g_sound.sent);
            Put<uint16_t>(pkt, 9, uint16_t(kAudioFrames));
            std::memcpy(pkt + 11, p.data(), kAudioFrames * 4);
            g_rec.sounds++;
            HostSend(pkt, sizeof pkt);
            p.erase(p.begin(), p.begin() + 2 * kAudioFrames);
        }
    } else if (!g_sound.pending.empty()) {
        g_sound.pending.clear();
    }
    if (!g_client.run.load()) return;
    // joined: the host's sound instead of this game's
    std::lock_guard l(g_sound.lock);
    auto& r = g_sound.ring;
    // a packet that has still not come while later ones wait for it: now its place is needed. Playing, it is covered
    // (a long gap is jumped: that was a stall, and its sound is old); not playing, the store starts at the next one
    while (!g_sound.ahead.empty() && r.size() / 2 < size_t(frames) + 48) {
        uint32_t gap = g_sound.ahead.begin()->first - g_sound.next;
        if (g_sound.playing && gap <= 12) {
            SoundCover();
        } else if (g_sound.playing || g_sound.ahead.size() >= 4) {
            g_rec.sound_mended += std::min<uint32_t>(gap, 1000);
            g_sound.next = g_sound.ahead.begin()->first, g_sound.covered = 4;
            SoundDrain();
        } else {
            break;
        }
    }
    size_t have = r.size() / 2, extra = g_sound.extra;
    if (!g_sound.playing && have >= kAudioStart + extra) g_sound.playing = true;
    if (g_sound.playing && have < size_t(frames) + 4) {  // ran dry: silence until it fills again, and more is kept in store from now on
        g_sound.playing = false;
        g_rec.sound_dry++;
        if (g_sound.extra < 4800) g_sound.extra += 480;
        g_sound.dry_at = Clock::now();
    }
    if (!g_sound.playing) {
        std::fill(out, out + frames * 2, 0.0f);
        return;
    }
    if (g_sound.extra && Clock::now() - g_sound.dry_at > std::chrono::seconds(90)) g_sound.extra -= 480, g_sound.dry_at = Clock::now();
    uint32_t m = frames;  // source frames this block
    if (have > kAudioHigh + extra) m += 2;
    else if (have < kAudioLow + extra) m -= 2;
    for (uint32_t i = 0; i < frames; i++) {
        float pos = float(i + 1) * float(m) / float(frames) - 1.0f;  // ends on the block's last source frame
        int j = int(std::floor(pos));
        float t = pos - float(j);
        for (int c = 0; c < 2; c++) {
            float a = j < 0 ? g_sound.prev[c] : float(r[size_t(2 * j + c)]) / 32768.0f;
            float b = float(r[size_t(2 * (j + 1) + c)]) / 32768.0f;
            out[2 * i + c] = a + (b - a) * t;
        }
    }
    for (int c = 0; c < 2; c++) g_sound.prev[c] = float(r[size_t(2 * (m - 1) + c)]) / 32768.0f;
    r.erase(r.begin(), r.begin() + 2 * m);
}

// the receiving thread: one sound packet
void SoundIn(const uint8_t* b, int n) {
    uint32_t seq = Get<uint32_t>(b, 5);
    uint16_t frames = Get<uint16_t>(b, 9);
    if (!frames || frames > 480 || 11 + int(frames) * 4 > n) return;
    std::lock_guard l(g_sound.lock);
    if (!g_sound.next) g_sound.next = seq;
    int32_t ahead_by = int32_t(seq - g_sound.next);
    if (ahead_by < 0) {
        // Its place has been played or covered (or it came twice). Too late by the store's measure: more is kept in
        // store from now on, as when the sound ran dry.
        g_rec.sound_late++;
        Clock::time_point t = Clock::now();
        if (t - g_sound.late_at > std::chrono::seconds(1)) {
            g_sound.late_at = t;
            if (g_sound.extra < 4800) g_sound.extra += 480;
            g_sound.dry_at = t;
        }
        return;
    }
    if (ahead_by > 2000) g_sound.ahead.clear(), g_sound.next = seq, g_sound.covered = 4, ahead_by = 0;  // (ten seconds on: another stream)
    const uint8_t* s = b + 11;
    uint32_t volume = std::min<uint32_t>(game_coop::g_p2_volume, 100);  // this player's own volume for the host's sound
    int32_t gain = int32_t(volume * volume * 65536 / 10000);          // (per cent to loudness: the square, so that 50% sounds about half as loud)
    std::vector<int16_t> pcm(size_t(frames) * 2);
    for (size_t i = 0; i < pcm.size(); i++) {
        int16_t v = Get<int16_t>(s, i * 2);
        if (volume != 100) v = int16_t((int32_t(v) * gain) >> 16);
        pcm[i] = v;
    }
    auto& r = g_sound.ring;
    if (ahead_by == 0) {
        SoundAppend(pcm);
        SoundDrain();
    } else {
        if (g_sound.ahead.emplace(seq, std::move(pcm)).second) g_rec.sound_ahead++;
        // (too many wait for the missing one: it is given up, as the output thread would when the store runs low)
        while (g_sound.ahead.size() > kAheadMost) {
            g_rec.sound_mended += std::min<uint32_t>(g_sound.ahead.begin()->first - g_sound.next, 1000);
            g_sound.next = g_sound.ahead.begin()->first, g_sound.covered = 4;
            SoundDrain();
        }
    }
    // (more than 300 ms in store: a stall on the way. The oldest go, the sound is at the picture again)
    if (r.size() / 2 > kAudioMost) r.erase(r.begin(), r.end() - std::ptrdiff_t((kAudioStart + g_sound.extra) * 2));
}

// ---- rumble ----------------------------------------------------------------------------------------------------------
thread_local bool t_from_host = false;
// joined: the host's game shakes this PC's controller (never in a hidden test: the runtime keeps it then)
void HostRumble(uint16_t left, uint16_t right) {
    t_from_host = true;
    input::Rumble(0, left, right);
    t_from_host = false;
}

// ---- starting and stopping (the game's thread) -----------------------------------------------------------------------
std::recursive_mutex g_state_lock;

// A game that leaves, or gives up calling, takes its address back at the meeting point (meet.cpp asks for the code
// here and does it): the host's game is told that nobody is there to be called, instead of calling this PC for
// two more minutes.
struct Left {
    std::mutex lock;
    std::string code;
} g_left;
void StopClient(bool tell_host) {
    if (!g_client.run) return;
    g_client.run = false;
    {
        std::scoped_lock l(g_client.lock, g_left.lock);
        // (the meeting point knew the code: it may have this PC's address)
        if (!g_client.code.empty() && (!g_client.candidates.empty() || g_client.again == 1)) g_left.code = g_client.code;
    }
    g_joining = false;
    gpu::g_join.source = nullptr;
    g_client.unit_cv.notify_all();
    g_client.shown_cv.notify_all();
    if (g_client.unpack.joinable()) g_client.unpack.join();
    if (g_client.pad.joinable()) g_client.pad.join();
    {
        std::lock_guard v(g_client.unit_lock);
        g_client.units.clear();
    }
    bool picked, again;
    {
        std::lock_guard l(g_client.lock);
        picked = g_client.picked, again = g_client.again == 1;
    }
    if (tell_host && (picked || again)) {  // (three times: a packet can get lost), so that Player 2 is out of its game at once
        uint8_t bye[9];
        Head(bye, kBye);
        Put<uint32_t>(bye, 5, g_client.session);
        // (not through the test line: what waits in its queue is not sent once the socket is another, below. A call
        // from a new port that is on its way: by the port of before, to where the host's game was.)
        for (int i = 0; i < 3; i++) {
            if (again) OldSend(bye, sizeof bye, g_client.old_host);
            else if (!CutOut()) RawSend(bye, sizeof bye, g_client.host);
        }
    }
    {
        std::lock_guard l(g_client.lock);
        g_client.again = 0, g_client.moved = false, g_client.held = Clock::time_point{};
        g_client.old_candidates.clear();
    }
    HomePort();  // (the joining's own socket is done with: the game's first is the one in use again)
    g_admitted.host_ip = 0;
    {
        std::lock_guard s(g_sound.lock);
        g_sound.ring.clear();
        g_sound.ahead.clear();
        g_sound.last.clear();
        g_sound.playing = false;
        g_sound.next = 0, g_sound.covered = 0;
        g_sound.extra = 0;
    }
    if (g_client.rumbling.exchange(false)) HostRumble(0, 0);
    g_swallow = true;
    std::lock_guard l(g_client.lock);
    g_client.have_frame = false;
    LOGR("coop: left %s", g_client.name.c_str());
}

// A thread asked for the end of the joining: 1 the player held BACK, 2 no answer, 3 the link broke, 4 the host
// ended it, 5 refused: another version, 6 refused: somebody is in already, 7 refused: that game does not host,
// 8 the meeting point does not know the code, 9 the meeting point cannot be reached, 10 the game at that address
// has another code by now.
// (Each end is said twice: in a line over the picture for a few seconds, wherever this PC's own game is when it
// shows again, and as the note the menu's rows explain themselves with.)
void Say(const std::string& text, int seconds);
void EndJoin(int why) {
    std::string name, code;
    {
        std::lock_guard l(g_client.lock);
        name = g_client.name.substr(0, 24), code = g_client.code;  // (a PC's name, or the address as it was typed)
    }
    switch (why) {
        case 1:
            Note("You left the game.");
            Say("YOU LEFT THE GAME", 4);
            break;
        case 2:
            if (code.empty()) {
                Note("No answer from " + name + ". Is the game running there, with Co-op set to Online?",
                     "No answer. Is the game running there, with Co-op set to Online?");
                Say("NO ANSWER FROM " + name, 6);
                LOGR("coop: no answer from %s, giving up", name.c_str());
            } else {
                // (the meeting point knew the game, so it is there: the way between the two routers is what failed)
                int kind = g_stun.kind.load();
                Note(kind == 2 ? "No direct connection could be made. This PC's internet connection uses another port for every destination, and your friend's does not let that in."
                     : kind == 3 ? "No direct connection could be made: this PC's game gets no answer from the internet. A firewall or a security program may be keeping it back."
                                 : "Your friend's game did not answer. If it is still running and hosting, one of the two internet connections does not let a direct connection through.");
                Say("NO DIRECT CONNECTION COULD BE MADE", 8);
                LOGR("coop: the game of the code %s was called for %d s and never answered: no direct connection (this PC's internet kind: %d)", code.c_str(), kCallTimeout / 1000, kind);
            }
            break;
        case 3:
            Note("The connection to " + name + " was lost.", "The connection to your friend's game was lost.");
            Say("THE CONNECTION TO " + name + " WAS LOST", 6);
            LOGR("coop: nothing came from %s for %d s, leaving", name.c_str(), kHostTimeout / 1000);
            break;
        case 4:
            Note(name + " ended the game.", "Your friend ended the game.");
            Say(name + " ENDED THE GAME", 6);
            LOGR("coop: %s ended the game", name.c_str());
            break;
        case 5:
            Note(name + " has another version of the game. Both PCs need the same update.",
                 "Your friend's game is another version. Both PCs need the same update.");
            Say(name + " HAS ANOTHER VERSION OF THE GAME", 8);
            LOGR("coop: %s refused: its game has another version of the link", name.c_str());
            break;
        case 6:
            Note("Somebody is playing with " + name + " already.", "Somebody is playing in that game already.");
            Say("SOMEBODY IS PLAYING WITH " + name + " ALREADY", 6);
            LOGR("coop: %s refused: somebody is in already", name.c_str());
            break;
        case 7:
            Note(name + " is not hosting. Co-op must be set to Online there.", "That game is not hosting. Co-op must be set to Online there.");
            Say(name + " IS NOT HOSTING", 6);
            LOGR("coop: %s refused: its game is not hosting", name.c_str());
            break;
        case 8:
            Note("Code not found. Check it with your friend: a code stops working when the game there closes or stops hosting.");
            Say("CODE " + code + " NOT FOUND", 6);
            LOGR("coop: the meeting point does not know the code %s", code.c_str());
            break;
        case 9:
            Note("The meeting point cannot be reached. Check this PC's internet connection and try again.");
            Say("THE MEETING POINT CANNOT BE REACHED", 6);
            LOGR("coop: the meeting point gave no answer about the code %s", code.c_str());
            break;
        case 10:
            Note("That code is out of date: your friend's game has a new one. A game has a new code each time it is started.");
            Say("THE CODE " + code + " IS OUT OF DATE", 6);
            LOGR("coop: the game at the code %s's address says the code is not its own", code.c_str());
            break;
    }
    StopClient(why == 1 || why == 2 || why == 3);
}

void StopHost() {
    if (!g_host.run) return;
    {   // the friend's game is told (three times: a packet can get lost)
        uint32_t session;
        bool have;
        {
            std::lock_guard l(g_host.lock);
            session = g_host.session, have = g_host.have_client;
        }
        if (have) {
            uint8_t bye[9];
            Head(bye, kBye);
            Put<uint32_t>(bye, 5, session);
            for (int i = 0; i < 3; i++) HostSend(bye, sizeof bye);
        }
    }
    g_host.run = false;
    gpu::g_friend.on = false;
    g_host.frame_cv.notify_all();
    g_out.cv.notify_all();
    if (g_host.encode.joinable()) g_host.encode.join();
    {
        std::lock_guard l(g_host.lock);
        ClientGone("hosting was switched off");
        g_host.expect = {};
        g_host.expect_until = g_host.expect_slow_until = Clock::time_point{};
    }
    g_admitted.friend_ip = 0;
    LOGR("coop: hosting off");
}

// The game closed while a friend was in, or while joined: the other PC is told, so that it does not wait ten
// seconds for packets that will not come.
// The game closes (kernel::g_last_words): the other PC is told, so that it does not wait for packets that will not
// come, and a code this game holds is given up (meet.cpp).
void LastWords() {
    if (g_link.sock != kBad && !CutOut()) {
        uint8_t bye[9];
        Head(bye, kBye);
        if (g_client.run.load()) {
            sockaddr_in host, old_host;
            bool picked, again;
            {
                std::lock_guard l(g_client.lock);
                host = g_client.host, picked = g_client.picked;
                old_host = g_client.old_host, again = g_client.again == 1;
            }
            Put<uint32_t>(bye, 5, g_client.session);
            for (int i = 0; picked && i < 3; i++) RawSend(bye, sizeof bye, host);
            for (int i = 0; again && !picked && i < 3; i++) OldSend(bye, sizeof bye, old_host);
        }
        if (g_host.run.load()) {
            sockaddr_in client;
            bool have;
            uint32_t session;
            {
                std::lock_guard l(g_host.lock);
                client = g_host.client, have = g_host.have_client, session = g_host.session;
            }
            Put<uint32_t>(bye, 5, session);
            for (int i = 0; have && i < 3; i++) RawSend(bye, sizeof bye, client);
        }
    }
    std::string joined;
    if (g_client.run.load()) {
        std::lock_guard l(g_client.lock);
        if (!g_client.candidates.empty() || g_client.again == 1) joined = g_client.code;
    }
    game_meet::LastWords(joined);
    game_video::TriesOver();
}

// A packet has come to the port of before, while the call from a new port is on its way (the receiving thread).
// From where the host's game was, and one of a host's: the old way works after all (the line had only stalled).
// The port of before is the game's again, the new one is given up, and the packet is read (true).
bool OldWay(const uint8_t* b, int n, const sockaddr_in& from, Clock::time_point now) {
    const uint8_t type = b[4];
    if (type == kKnock || type == kPad) return false;
    {
        std::lock_guard l(g_client.lock);
        if (!g_client.run.load() || g_client.again != 1 || !SameAddress(from, g_client.old_host)) return false;
        if (type == kRing && (n < int(kRingBytes) || Get<uint64_t>(b, 8) != g_client.key.load())) return false;
        OldPort(true);
        g_client.again = 0;
        g_client.host = g_client.old_host;
        g_client.candidates = g_client.old_candidates;
        g_client.old_candidates.clear();
        g_client.picked = true;
        g_client.last_packet = now;
        g_client.moved = false, g_client.held = Clock::time_point{};
        g_client.call++;
    }
    LOGR("net: the host's game is heard again on the port of before (%u): the game goes on there, and the call from the new port is given up", unsigned(g_link.port.load()));
    return true;
}

// One packet of the game's own kind, from the socket in use.
void Packet(const uint8_t* b, int n, const sockaddr_in& from, Clock::time_point now) {
    uint8_t type = b[4];
    // (a knock asks to be let in and a ring answers one: each is judged by the key it carries, not by where it
    // comes from)
    if (type == kKnock) {
        OnKnock(b, n, from);
        return;
    }
    if (type == kRing) {
        OnRing(b, n, from, now);
        return;
    }
    if (!Allowed(from.sin_addr.s_addr)) {
        g_rec.strangers++;
        return;
    }
    if (type == kPad) {
        if (g_host.run.load()) OnPad(b, n, from);
        else if (!g_client.run.load()) SendRefusal(from, 3);  // (this game does not host: the one that asks is told at once)
    } else if (type == kBye && g_host.run.load() && !g_client.run.load()) OnBye(b, n, from);
    else if (type == kRefuse) OnRefusal(b, n, from);
    else if (g_client.run.load()) OnHostPacket(b, n, from, now);
}

// The receiving thread: every packet that comes, and the things to look after between them.
void Recv() {
    FirstInLine(true);
    std::vector<uint8_t> buf(2048);
    Clock::time_point ticked = Clock::now();
    Sock last = kBad;
    // is anything waiting at that socket? (never waits itself)
    auto waiting = [](Sock s) {
        u_long bytes = 0;
        return s != kBad && ioctlsocket(s, FIONREAD, &bytes) == 0 && bytes > 0;
    };
    for (;;) {
        const Sock s = g_link.sock.load();
        if (s != last) {
            // (The game's first socket is the one in use again after a joining: what came to it meanwhile is
            // nobody's any more.)
            if (s == g_link.home && last != kBad) {
                int dropped = 0;
                sockaddr_in from{};
                for (; dropped < 4096 && waiting(s); dropped++) {
                    int len = sizeof from;
                    if (recvfrom(s, reinterpret_cast<char*>(buf.data()), int(buf.size()), 0, reinterpret_cast<sockaddr*>(&from), &len) < 0) break;
                }
                if (dropped) LOGI("net: %d packets had come to the game's own port while it was joined elsewhere: dropped unread", dropped);
            }
            last = s;
        }
        sockaddr_in from{};
        int len = sizeof from;
        int n = recvfrom(s, reinterpret_cast<char*>(buf.data()), int(buf.size()), 0, reinterpret_cast<sockaddr*>(&from), &len);
        Clock::time_point now = Clock::now();
        if (now - ticked >= Ms(20)) ticked = now, HostTick(now), ClientTick(now), LineTick(now), StunTick(now);
        {   // sockets nobody uses any more are closed here and nowhere else
            std::vector<Sock> gone;
            {
                std::lock_guard l(g_link.send_lock);
                gone.swap(g_link.retired);
            }
            for (Sock g : gone) {
                if (g == kBad || g == g_link.home) continue;
                closesocket(g);
                Sock spoilt = g;
                g_spoilt.compare_exchange_strong(spoilt, kBad);  // (tests: Windows may give its number to the next socket)
            }
        }
        const bool cut = CutIn();  // (tests: nothing comes in)
        if (!cut && n >= 5 && s != g_spoilt.load()) {
            // (the game took another socket while this read waited: the packet came to the one of before)
            const bool mine = s == g_link.sock.load();
            if (mine && n >= 20 && StunAnswer(buf.data(), n, from)) {
            } else if (std::memcmp(buf.data(), kMark, 4) == 0 && (mine || (s == g_link.old.load() && OldWay(buf.data(), n, from, now)))) Packet(buf.data(), n, from, now);
        }
        // the port of before, while the call from a new port is on its way
        for (int k = 0; k < 256; k++) {
            const Sock old = g_link.old.load();
            if (!waiting(old)) break;
            len = sizeof from;
            n = recvfrom(old, reinterpret_cast<char*>(buf.data()), int(buf.size()), 0, reinterpret_cast<sockaddr*>(&from), &len);
            if (n < 0) break;
            if (cut || n < 5 || old == g_spoilt.load() || std::memcmp(buf.data(), kMark, 4) != 0) continue;
            if (OldWay(buf.data(), n, from, Clock::now())) Packet(buf.data(), n, from, Clock::now());  // (and the rest come by the socket in use: it is that one now)
        }
    }
}

// the picture a word of the overlay is drawn in
ImFont* g_font = nullptr;
struct Banner {
    std::mutex lock;
    std::string text;
    Clock::time_point until{};
} g_banner;
void Say(const std::string& text, int seconds) {
    LOGR("net: the screen says \"%s\" for %d s", text.c_str(), seconds);
    std::lock_guard l(g_banner.lock);
    g_banner.text = text;
    g_banner.until = Clock::now() + std::chrono::seconds(seconds);
}
}  // namespace

// tests: this game's line is cut from now on, for so many seconds (0: for good). what: 1 nothing goes out, 2 nothing
// comes in, 3 both
void TestCut(int what, double seconds) {
    int64_t until = seconds > 0 ? MicrosNow() + int64_t(seconds * 1e6) : INT64_MAX;
    if (what & 1) g_cut_out = until;
    if (what & 2) g_cut_in = until;
    LOGR("net: test: this game's line is cut %s: %s", seconds > 0 ? ("for " + std::to_string(int(seconds)) + " s").c_str() : "for good",
         what == 3 ? "nothing goes out and nothing comes in" : what == 1 ? "nothing goes out" : "nothing comes in");
}
bool TestCutNow() { return CutOut(); }
// tests: the port in use is dead from now on, as for a game whose router has put its conversation with the other
// game on another outside port: what it sends does not arrive, and nothing comes in by it. The PC's line is fine,
// and a socket the game opens after this works.
void TestSpoil() {
    g_spoilt = g_link.sock.load();
    LOGR("net: test: this game's port %u is dead from now on: nothing sent from it arrives and nothing comes in by it", unsigned(g_link.port.load()));
}

// ---- the menu's side -------------------------------------------------------------------------------------------------
bool Hosting() { return g_host.run.load(); }
bool HostHasPlayer() { return g_host.run.load() && ClientConnected(); }
bool Joined() { return g_client.run.load(); }

std::string FriendName() {
    std::lock_guard l(g_host.lock);
    return g_host.have_client && g_host.connected ? g_host.client_name : std::string();
}
namespace {
std::string LinkWords(uint32_t ip_be, uint32_t trip_ms) {
    char out[96];
    // (short: a row of the menu holds it behind a PC's name. Every link is direct: there is no relay.)
    if ((ntohl(ip_be) >> 24) == 127) std::snprintf(out, sizeof out, "on this PC, %u ms", trip_ms);
    else if (RangeAllowed(ip_be)) std::snprintf(out, sizeof out, "own network, %u ms", trip_ms);
    else std::snprintf(out, sizeof out, "direct, %u ms", trip_ms);
    return out;
}
std::string JoinNameNow() {
    std::lock_guard l(g_client.lock);
    return g_client.name;
}
}  // namespace
std::string FriendLink() {
    uint32_t ip;
    {
        std::lock_guard l(g_host.lock);
        if (!g_host.have_client || !g_host.connected) return "";
        ip = g_host.client.sin_addr.s_addr;
    }
    return LinkWords(ip, g_host.client_trip.load());
}
std::string HostLink() {
    if (!g_client.run.load()) return "";
    uint32_t ip;
    {
        std::lock_guard l(g_client.lock);
        if (!g_client.picked) return "";
        ip = g_client.host.sin_addr.s_addr;
    }
    return LinkWords(ip, g_client.trip_ms.load());
}
bool HostInLevel() { return g_client.run.load() && (g_client.host_flags.load() & 1) != 0; }

bool Host(bool on) {
    std::lock_guard s(g_state_lock);
    if (!on) {
        StopHost();
        return true;
    }
    if (g_host.run) return true;
    if (g_client.run) return false;
    if (!OpenLink()) {
        static bool said = false;
        if (!said) said = true, LOGE("coop: cannot host, no UDP port could be opened on this PC");
        Note("Cannot host: the network could not be used on this PC.");
        return false;
    }
    // (only a note about hosting goes: hosting begins again when a joining ends, and what that joining came to is
    // for the player to read)
    if (LastNote().rfind("Cannot host", 0) == 0) Note("");
    {
        std::lock_guard l(g_host.lock);
        g_host.have_client = g_host.connected = false;
        g_host.expect = {};
        g_host.expect_until = g_host.expect_slow_until = Clock::time_point{};
        g_host.idle_since = Clock::now();
    }
    {
        std::lock_guard l(g_host.frame_lock);
        g_host.frame_new = false;
    }
    g_host.run = true;
    game_video::CheckCard();  // (once: is this PC's graphics card fit to pack his pictures)
    g_host.encode = std::thread(HostEncode);
    gpu::g_friend.sink = Sink;
    StunWant();
    LOGR("coop: hosting on UDP port %u", unsigned(g_link.port.load()));
    return true;
}

int JoinPhase() {
    if (!g_client.run.load()) return 0;
    std::lock_guard l(g_client.lock);
    if (g_client.have_frame) return Clock::now() - g_client.first_frame >= Ms(kJoiningMs) ? 4 : 3;
    return g_client.last_packet != Clock::time_point{} ? 2 : 1;
}
std::string JoinName() { return JoinNameNow(); }
std::string LastNote(bool plain) {
    std::lock_guard l(g_note_lock);
    return plain ? g_note_plain : g_note;
}
void ClearNote() { Note(""); }

namespace {
// A joining begins (the game's thread; g_state_lock is held): hosting rests, the threads start, and the places in
// `at` are called. With a code and no place yet, meet.cpp asks the meeting point where the host's game is.
bool StartJoin(const std::string& name, const std::vector<sockaddr_in>& at, const std::string& code) {
    if (!OpenLink()) {
        Note("The network could not be used on this PC.");
        return false;
    }
    StopHost();
    StopClient(true);
    // (a call by code never goes out from a port this game has used before: see the socket)
    if (!code.empty() && FreshPorts() && FreshPort(false)) LOGR("net: this call goes out from a port of its own (%u)", unsigned(g_link.port.load()));
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    g_client.session = (uint32_t(t.QuadPart) * 2246822519u) ^ g_link.instance ^ uint32_t(MicrosNow() >> 3);
    if (!g_client.session) g_client.session = 1;
    g_client.generation++;
    g_client.key = code.empty() ? 0 : KeyOf(code);
    g_client.lookup = code.empty() ? 0 : 1;
    {
        std::lock_guard l(g_client.lock);
        g_client.name = name;
        g_client.code = code;
        g_client.host = {};
        g_client.candidates = at;
        g_client.picked = false;
        g_client.joined = Clock::now();
        g_client.called = at.empty() ? Clock::time_point{} : g_client.joined;
        g_client.told = g_client.heard = Clock::time_point{};
        g_client.again = 0, g_client.moved = false, g_client.held = Clock::time_point{};
        g_client.old_candidates.clear();
        g_client.call++;
        g_client.last_packet = g_client.last_frame = g_client.first_frame = Clock::time_point{};
        g_client.have_frame = false;
        g_client.ready_serial = g_client.front_serial = g_client.paced_serial = 0;
    }
    for (const sockaddr_in& a : at) Admit(a.sin_addr.s_addr, kAdmitMs);
    {
        std::lock_guard v(g_client.unit_lock);
        g_client.units.clear();
    }
    g_client.end = 0;
    g_client.key_asks = 0, g_client.unpack_tenths = 0, g_client.lost_percent = 0, g_client.queue_ms = 0, g_client.trip_ms = 0;
    g_unpack.Clear();
    g_client.host_flags = 0, g_client.host_state_at = 0, g_client.host_scene_since = 0, g_client.level_since = 0;
    g_client.seen_edits = -1;
    g_client.have_offset = false;
    g_client.back_since = 0;
    g_client.video_ok = false;
    g_client.rumbling = false;
    g_client.rumble_seen = 0;
    for (auto& s2 : g_client.sent_ms) s2 = 0;
    Note("");
    StunWant();
    g_rec.openers = 0;
    if (!code.empty()) OpenerTrace();  // (how far this PC's opening packets may travel: known before the host's address is)
    g_client.run = true;
    g_joining = true;
    g_client.unpack = std::thread(ClientUnpack);
    g_client.pad = std::thread(PadThread);
    gpu::g_join.source = Source;
    app::g_hold_frame = HoldFrame;
    return true;
}
}  // namespace

// Join by a typed address: "192.168.1.20", with ":port" when it is not the game's own, or a PC's name. Kept as
// join_ip for the next time. For a PC of this PC's own home network: the invite code is the way over the internet.
bool JoinAddress(const std::string& typed) {
    std::string text = typed;
    text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }), text.end());
    if (text.empty()) return false;
    uint16_t port = PeerPort();
    std::string host = text;
    if (size_t colon = text.rfind(':'); colon != std::string::npos) {
        host = text.substr(0, colon);
        int p = std::atoi(text.c_str() + colon + 1);
        if (p <= 0 || p > 65535) return Note("The port in " + text + " is not a number from 1 to 65535.", "The port is not a number from 1 to 65535."), false;
        port = uint16_t(p);
    }
    // a name, or a dotted address: "31" alone would be taken as 0.0.0.31
    bool letters = std::any_of(host.begin(), host.end(), [](char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; });
    if (!letters && std::count(host.begin(), host.end(), '.') != 3) return Note("That is not an address. One looks like 192.168.1.20."), false;
    {
        std::lock_guard s(g_state_lock);
        OpenLink();
    }
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
        Note("Cannot find " + text + ".", "Cannot find that address.");
        LOGR("coop: cannot find %s", text.c_str());
        return false;
    }
    uint32_t ip = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr.s_addr;
    freeaddrinfo(res);
    if (!RangeAllowed(ip)) {
        Note(text + " is not an address of a home network. Over the internet, join with your friend's invite code.");
        return false;
    }
    if (app::Get().join_ip != text) {
        app::Get().join_ip = text;
        app::Save();
    }
    std::lock_guard s(g_state_lock);
    sockaddr_in to = Address(ip, port);
    if (!StartJoin(text.substr(0, 21), {to}, "")) return false;
    LOGR("coop: joining the game at %s", Shown(to).c_str());
    return true;
}

// Join with a friend's invite code ("WOLF-4271", as the host's menu shows it): the meeting point is asked where his
// game is (meet.cpp), then it is called.
bool JoinCode(const std::string& code) {
    if (code.empty()) return false;
    std::lock_guard s(g_state_lock);
    if (!StartJoin(code, {}, code)) return false;
    LOGR("coop: joining with the invite code %s", code.c_str());
    return true;
}

void Leave() {
    std::lock_guard s(g_state_lock);
    if (!g_client.run) return;
    Note("You left the game.");
    StopClient(true);
}

// ---- the meeting point's side (meet.cpp's thread) ----------------------------------------------------------------------
// the host: nobody is in, or the friend's packets have stopped: the meeting point is asked who calls
bool HostWantsCaller(double* idle_seconds, bool* lost) {
    if (!g_host.run.load()) return false;
    std::lock_guard l(g_host.lock);
    Clock::time_point now = Clock::now();
    bool in = g_host.have_client && g_host.connected && now - g_host.last_input < Ms(kClientTimeout);
    if (idle_seconds) *idle_seconds = std::chrono::duration<double>(now - g_host.idle_since).count();
    // (a friend who was in a moment ago: the meeting point is asked more often, he is waiting in the game)
    if (lost) *lost = in && now - g_host.last_live > Ms(kLinkQuiet);
    return !in || now - g_host.last_live > Ms(kLinkQuiet);
}
// The meeting point names a caller ("a.b.c.d:port"; meet.cpp, every two seconds while it does): he may talk to the
// game, and rings go to him: ten a second for half a minute from when he is first named, once a second for as
// long as he is named after that.
bool HostExpect(const std::string& address) {
    sockaddr_in to;
    if (!g_host.run.load() || !Parse(address, to)) return false;
    bool fresh = false;
    {
        std::lock_guard l(g_host.lock);
        if (Clock::now() < g_host.gone_until && SameAddress(to, g_host.gone)) return false;  // (he has just said goodbye)
        fresh = !SameAddress(g_host.expect, to);
    }
    Admit(to.sin_addr.s_addr, kAdmitMs);
    if (fresh) {  // (a new caller: is this game's own address still what the meeting point told him? Asked at once.)
        std::lock_guard s(g_stun.lock);
        g_stun.asked = Clock::time_point{};
    }
    std::lock_guard l(g_host.lock);
    Clock::time_point now = Clock::now();
    // (somebody has the code and is trying: the meeting point is asked often again for the next minutes, so that a
    // second try of his is heard of at once)
    if (fresh) g_host.idle_since = now;
    bool lapsed = now >= g_host.expect_slow_until;  // (nobody has been named for a while: a new call)
    // (Knocks are coming in from that PC right now: rings go on to where they come from, which is where he is.
    // Not when the meeting point names another place than the last time: his game has left a new address there,
    // it calls from a new port, and the knocks of a moment ago were the old one's. Until 2026-12-23 the rings went
    // on to the old place for up to three seconds then: a joined game that called again after its router had
    // changed its port waited a second longer for its ring, f01.)
    bool renamed = !SameAddress(g_host.expect_named, to);
    g_host.expect_named = to;
    bool heard = !renamed && g_host.expect.sin_addr.s_addr == to.sin_addr.s_addr && now - g_host.expect_heard < std::chrono::seconds(3);
    bool same = heard || SameAddress(g_host.expect, to);
    if (!same && g_host.have_client && g_host.connected) LOGR("net: the meeting point names another place for the joined player's game (%s): it is rung there", Shown(to).c_str());
    if (!same) g_host.expect = to, g_host.expect_heard = Clock::time_point{};
    if (!same || lapsed) g_host.expect_since = now, g_host.expect_until = now + Ms(kExpectMs);
    g_host.expect_slow_until = now + std::chrono::seconds(10);
    return true;
}
// The meeting point says the friend's game has taken its address back (it left, or gave up calling): nobody is called.
void HostNobody() {
    std::lock_guard l(g_host.lock);
    if (Clock::now() < g_host.expect_until || Clock::now() < g_host.expect_slow_until) LOGR("net: the friend's game has taken its address back: nobody is called any more");
    g_host.expect_until = g_host.expect_slow_until = Clock::time_point{};
}
bool HostCalling() {
    if (!g_host.run.load()) return false;
    std::lock_guard l(g_host.lock);
    return Clock::now() < g_host.expect_until && !(g_host.have_client && g_host.connected);
}
// this game's invite code ("": none): a caller whose knock shows it is let in
void SetInvite(const std::string& code) {
    uint64_t key = code.empty() ? 0 : KeyOf(code);
    if (key == g_invite_key.load()) return;
    g_invite_key_before = g_invite_key.load();
    g_invite_key = key;
}
// this game's port as the address servers see it ("a.b.c.d:port"; "": not known)
std::string OutsideAddress() {
    sockaddr_in a;
    if (!Outside(a)) return "";
    return IpText(a.sin_addr.s_addr) + ":" + std::to_string(ntohs(a.sin_port));
}
// this PC's address on its own network, with the game's port ("": none). No packet is sent: Windows is asked which
// of the PC's addresses a packet to the internet would leave from.
std::string LocalAddress() {
    if (g_link.sock == kBad) return "";
    in_addr ip{};
    if (const char* only = std::getenv("S2_COOP_BIND")) inet_pton(AF_INET, only, &ip);
    else {
        Sock s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s == kBad) return "";
        sockaddr_in to = Address(htonl(0xC0000201u), 9), mine{};  // (192.0.2.1: an address kept for examples; nothing goes there)
        int len = sizeof mine;
        if (connect(s, reinterpret_cast<sockaddr*>(&to), sizeof to) == 0 && getsockname(s, reinterpret_cast<sockaddr*>(&mine), &len) == 0) ip = mine.sin_addr;
        closesocket(s);
    }
    if (!ip.s_addr) return "";
    return IpText(ip.s_addr) + ":" + std::to_string(g_link.port.load());
}
// the same, when it is a home network's address: one a friend in the same house can enter in the Address row. "" on
// a PC whose own address is the internet's or a provider's shared one (a PC without a router of its own).
std::string HomeAddress() {
    std::string mine = LocalAddress();
    sockaddr_in a{};
    return Parse(mine, a) && HomeRange(ntohl(a.sin_addr.s_addr)) ? mine : std::string();
}
// 0 not known yet, 1 one port for everyone, 2 a port for each destination, 3 the address servers do not answer.
// Asking keeps the servers asked for the next seconds (the menu's rows).
int OutsideKind() {
    {
        std::lock_guard s(g_state_lock);
        if (!OpenLink()) return 3;
    }
    StunWant(8000);
    return g_stun.kind.load();
}
void StunResolve() {
    if (g_link.sock != kBad && SteadyMs() < g_stun.wanted.load() + 60000) StunResolveNow();
}
// joining through a code, and the host's game has not answered or has gone quiet: the meeting point is asked where
// it is (true, with the code; `have`: an answer has been had before)
// (`call`: the call's number. Another one than the last time: the asking begins again, as for a new joining.)
bool JoinWantsHost(std::string& code, bool* have, bool* lost, uint32_t* call) {
    if (!g_client.run.load()) return false;
    std::lock_guard l(g_client.lock);
    if (g_client.code.empty()) return false;
    Clock::time_point now = Clock::now();
    bool quiet = g_client.picked && now - g_client.last_packet > Ms(kLinkQuiet);
    if (g_client.picked && !quiet) return false;
    // (gone quiet this moment: the controller's thread is about to make the call again from a new port, and the
    // asking begins with that call)
    if (g_client.picked && !g_client.again && FreshPorts()) return false;
    code = g_client.code;
    if (have) *have = !g_client.candidates.empty();
    // (in the game a moment ago)
    if (lost) *lost = (quiet || g_client.again == 1) && g_client.last_packet != Clock::time_point{} && now - g_client.last_packet < std::chrono::seconds(20);
    if (call) *call = g_client.call;
    return true;
}
// the meeting point's answer: the host's address from outside, and on its own network when both PCs come from one
// public address ("": none)
void JoinCandidates(const std::string& code, const std::string& host, const std::string& lan) {
    sockaddr_in a{}, b{};
    bool have_a = Parse(host, a), have_b = Parse(lan, b);
    if (!have_a && !have_b) return;
    std::string news;
    {
        std::lock_guard l(g_client.lock);
        if (!g_client.run.load() || g_client.code != code) return;
        auto& c = g_client.candidates;
        auto has = [&](const sockaddr_in& x) { return std::any_of(c.begin(), c.end(), [&](const sockaddr_in& y) { return SameAddress(x, y); }); };
        // (the host's address from outside is the first place: its neighbours are the ones tried when nothing comes)
        if (have_a && (c.empty() || !SameAddress(c[0], a))) {
            // (Another address than the one this PC's router was opened for, and this PC's own address has been
            // left for the host already, and no ring has come: the controller's thread starts the call over from
            // a new port. See the socket.)
            static const bool moved_before = std::getenv("S2_TEST_MOVED_ASBEFORE") != nullptr;  // (tests: the twin)
            if (!c.empty() && !g_client.picked && g_client.told != Clock::time_point{} && g_client.heard == Clock::time_point{} && FreshPorts() && !moved_before) g_client.moved = true;
            c.erase(std::remove_if(c.begin(), c.end(), [&](const sockaddr_in& y) { return SameAddress(a, y); }), c.end());
            c.insert(c.begin(), a);
            news += " " + Shown(a);
        }
        if (have_b && !has(b)) c.push_back(b), news += " " + Shown(b) + " (its own network)";
        if (c.size() > 8) c.resize(8);
        if (g_client.called == Clock::time_point{} && g_client.held == Clock::time_point{}) g_client.called = Clock::now();
    }
    g_client.lookup = 2;
    if (have_a) Admit(a.sin_addr.s_addr, kAdmitMs);
    if (have_b) Admit(b.sin_addr.s_addr, kAdmitMs);
    if (!news.empty()) LOGR("coop: the game of the code %s is at%s: calling it", code.c_str(), news.c_str());
}
// meet.cpp has left this PC's address for the host of that code: the host's game calls this PC from now on
void JoinTold(const std::string& code) {
    std::lock_guard l(g_client.lock);
    if (g_client.run.load() && g_client.code == code && g_client.told == Clock::time_point{}) g_client.told = Clock::now();
}
// ... and may it be left yet? Not before this PC's router is open for the host's call: a moment after the first
// opening packets went out.
bool JoinMayTell(const std::string& code) {
    std::lock_guard l(g_client.lock);
    if (!g_client.run.load() || g_client.code != code) return false;
    if (g_client.moved || g_client.held != Clock::time_point{}) return false;  // (the call is about to start over from another port, or has and has not knocked yet: that port's address is the one to leave)
    return g_client.called != Clock::time_point{} && Clock::now() - g_client.called >= Ms(300);
}
bool JoinLeft(std::string& code) {
    std::lock_guard l(g_left.lock);
    if (g_left.code.empty()) return false;
    code.swap(g_left.code);
    g_left.code.clear();
    return true;
}
// (Only a joining that has not reached the host's game yet ends by what the meeting point says, or by its silence:
// one that was in the game and calls again goes on until the host's game has been silent for too long.)
void JoinFailed(const std::string& code, int why) {
    std::lock_guard l(g_client.lock);
    if (g_client.run.load() && g_client.code == code && !g_client.picked && g_client.last_packet == Clock::time_point{}) g_client.End(why);
}
bool JoinAsking() { return g_client.run.load() && g_client.lookup.load() == 1; }

// ---- the controllers ------------------------------------------------------------------------------------------------
// joined: this PC's own game gets no controller (its picture is behind the host's), and the BACK that left a game
// stays away from its menu until it is let go
bool PadTaken(const input::Pad& p) {
    if (g_client.run.load()) return true;
    if (g_swallow.load() && !(p.buttons & 32)) g_swallow = false;
    return g_swallow.load();
}

// host: the friend's controller, for port 1. In the host's menus only the host steers. When nothing has come for
// half a second his sticks and buttons are let go: a Player 2 whose line has stalled must not keep running.
// how long nothing has come from the joined player, in milliseconds (0: nobody is in)
int FriendQuiet() {
    if (!g_host.run.load()) return 0;
    std::lock_guard l(g_host.lock);
    if (!g_host.have_client || !g_host.connected) return 0;
    return int(std::chrono::duration_cast<Ms>(Clock::now() - g_host.last_live).count());
}
bool RemotePad(input::Pad& p) {
    if (!g_host.run.load()) return false;
    std::lock_guard l(g_host.lock);
    Clock::time_point now = Clock::now();
    if (!g_host.have_client || !g_host.connected || now - g_host.last_input >= Ms(kClientTimeout)) return false;
    if (!game_coop::InLevel()) return false;
    p = {};
    p.connected = true;
    gpu::g_friend.tag = g_host.seq;
    if (now - g_host.last_live >= Ms(kPadQuiet)) return true;
    p.buttons = g_host.pad.buttons;
    std::memcpy(p.analog, g_host.pad.analog, 8);
    p.lx = g_host.pad.lx, p.ly = g_host.pad.ly, p.rx = g_host.pad.rx, p.ry = g_host.pad.ry;
    return true;
}

// GameInfo::rumble. Host: Player 2's rumble goes to the friend's PC and to no controller of this one. Joined: this
// PC's own game shakes nothing; the host's game does (HostRumble).
void Rumble(int port, uint16_t& left, uint16_t& right) {
    if (g_client.run.load()) {
        if (!t_from_host) left = right = 0;
        return;
    }
    if (port != 1 || !g_host.run.load() || !ClientConnected()) return;
    uint32_t both = (uint32_t(left) << 16) | right;
    if (g_host.rumble.exchange(both) != both) {
        g_host.rumble_count++;
        SendRumble();
    }
    left = right = 0;
}

// ---- once a frame on the game's thread ------------------------------------------------------------------------------
void Frame() {
    std::lock_guard s(g_state_lock);
    if (int why = g_client.end.exchange(0)) {
        if (g_client.run) EndJoin(why);
    }
    if (g_client.save_settings.exchange(false)) app::Save();
    // hosting follows the Co-op setting (Online), and rests while this PC's player has joined somebody else's game
    static const bool test = std::getenv("S2_COOP_HOST") != nullptr;
    bool want = (game_coop::g_mode_setting == 2 || test) && !g_client.run;
    static Clock::time_point tried{};
    if (want != g_host.run.load()) {
        if (!want) Host(false);
        else if (Clock::now() - tried > std::chrono::seconds(5)) tried = Clock::now(), Host(true);
    }
    // the friend's picture: his window's shape, as many rows as the line and the two PCs carry
    static bool mine = false, was_in = false;
    bool in = HostHasPlayer();
    if (in) {
        uint32_t cw = g_host.client_w.load(), ch = g_host.client_h.load();
        if (cw < 64 || ch < 64) cw = 1280, ch = 720;
        uint32_t rows = std::max<uint32_t>(64, std::min<uint32_t>(g_host.rows.load(), ch)) & ~1u;
        uint32_t cols = std::clamp<uint32_t>(uint32_t(uint64_t(rows) * cw / ch), 64, 7680) & ~1u;
        if (cols > kPictureCols) {  // (a window wider than that, two screens side by side for one: the same shape with fewer rows)
            cols = kPictureCols, rows = std::max<uint32_t>(64, uint32_t(uint64_t(kPictureCols) * ch / cw)) & ~1u;
        }
        gpu::g_friend.width = cols, gpu::g_friend.height = rows;
        gpu::g_friend.sink = Sink;
        gpu::g_friend.on = true;
        game_view::SetFriendShape(float(cw) / float(ch));
        game_view::SetFriendRows(rows);  // (the frame is drawn as large as his picture is just now)
        mine = true;
    } else if (mine) {
        mine = false;
        gpu::g_friend.on = false;
        game_view::SetFriendRows(0);
    }
    if (in != was_in) {
        std::string name = FriendName();
        if (in) Say(name + " JOINED AS PLAYER 2", 5);
        else Say("PLAYER 2 LEFT THE GAME", 5);
        was_in = in;
    }
}

// ---- words over the picture (inside the ImGui frame) ----------------------------------------------------------------
// The game's own font cannot be used on the joined PC: the host's picture goes over that game's whole frame. So the
// few lines this needs are Windows' Arial, drawn by the runtime's overlay: white on a dark band at the top of the
// picture, as large as the window makes it.
void Fonts() {
    ImGuiIO& io = ImGui::GetIO();
    char path[512] = {};
    const char* windir = std::getenv("WINDIR");
    std::snprintf(path, sizeof path, "%s\\Fonts\\arialbd.ttf", windir ? windir : "C:\\Windows");
    if (FILE* f = std::fopen(path, "rb")) {
        std::fclose(f);
        g_font = io.Fonts->AddFontFromFileTTF(path, 40.0f);
    }
    LOGI("net: the font for the online game's lines: %s", g_font ? path : "none (the runtime's own)");
}

void Ui() {
    std::string line1, line2;
    float hold = -1;  // BACK held: how far along (0 to 1)
    bool over_title = false;
    if (g_client.run.load()) {
        int phase = JoinPhase();
        std::string name = JoinName();
        int64_t ms = SteadyMs();
        Clock::time_point last;
        {
            std::lock_guard l(g_client.lock);
            last = g_client.last_packet;
        }
        uint32_t flags = g_client.host_flags.load();
        over_title = (flags & 4) != 0;  // (a pause menu is up in the host's picture)
        bool quiet = last != Clock::time_point{} && Clock::now() - last > Ms(kHostQuiet);
        if (int64_t since = g_client.back_since.load()) hold = std::clamp(float(ms - since) / float(kLeaveHold), 0.0f, 1.0f);
        if (hold > 0.15f) line1 = "LEAVING THE GAME...", line2 = "Keep BACK held.";
        else if (quiet) line1 = "NO CONNECTION TO " + name, line2 = "Waiting for it to come back. Hold BACK to leave.";
        else if (phase == 1 && JoinAsking()) line1 = "LOOKING FOR THE GAME OF " + name + "...", line2 = "Hold BACK to stop.";
        else if (phase == 1) line1 = "CALLING " + name + "...", line2 = "The two games are finding each other. Hold BACK to stop.";
        else if (phase == 2 || phase == 3) line1 = "CONNECTED TO " + name, line2 = phase == 2 ? "Waiting for the first picture. Hold BACK to leave." : "Joining the game...";
        else if (!(flags & 1)) line1 = "CONNECTED TO " + name, line2 = "You play as Player 2 when the game starts. Hold BACK for two seconds to leave.";
        else if ((flags & 2) && ms - g_client.host_scene_since.load() < 5000) line1 = "A SCENE IS PLAYING", line2 = "This is Player 1's view. You play again when it ends.";
        else if ((flags & 1) && ms - g_client.level_since.load() < 6000) line1 = "YOU ARE PLAYER 2", line2 = "Hold BACK for two seconds to leave the game.";
    } else if (float take = game_coop::TakeHold(); take >= 0) {
        // (Player 1 pressed START in Player 2's pause menu: held for two seconds it makes the menu his, coop.cpp)
        line1 = "PLAYER 2'S PAUSE MENU", line2 = "Player 1: hold START for two seconds to take it over.";
        if (take > 0) hold = std::max(take, 0.16f);
        over_title = true;
    } else {
        std::lock_guard l(g_banner.lock);
        if (Clock::now() < g_banner.until) line1 = g_banner.text;
        over_title = game_coop::Pauser() != 0;
    }
    if (line1.empty()) return;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    // (inside the picture: the window can be wider than the picture it shows)
    float px = gpu::g_picture[0], py = gpu::g_picture[1], pw = gpu::g_picture[2], ph = gpu::g_picture[3];
    if (pw < 16 || ph < 16) px = 0, py = 0, pw = screen.x, ph = screen.y;
    ImFont* font = g_font ? g_font : ImGui::GetFont();
    float size1 = std::max(15.0f, ph / 30.0f), size2 = size1 * 0.72f;
    // (a long line is made smaller until it fits the picture's width)
    ImVec2 t1 = font->CalcTextSizeA(size1, FLT_MAX, 0.0f, line1.c_str());
    ImVec2 t2 = line2.empty() ? ImVec2(0, 0) : font->CalcTextSizeA(size2, FLT_MAX, 0.0f, line2.c_str());
    float room = pw * 0.94f, widest = std::max(t1.x, t2.x);
    if (widest > room) {
        float k = room / widest;
        size1 *= k, size2 *= k;
        t1 = font->CalcTextSizeA(size1, FLT_MAX, 0.0f, line1.c_str());
        t2 = line2.empty() ? ImVec2(0, 0) : font->CalcTextSizeA(size2, FLT_MAX, 0.0f, line2.c_str());
    }
    float pad = size1 * 0.45f, gap = line2.empty() ? 0.0f : size1 * 0.18f;
    float box_w = std::max(t1.x, t2.x) + pad * 2.2f, box_h = t1.y + t2.y + gap + pad * 1.5f;
    // (While a pause menu is up, the lines stand above its title, otherwise a little lower. Seen 2026-12-23: a friend
    // who joined a paused game had "YOU ARE PLAYER 2" on top of the title "P1 PAUSED".)
    float x0 = px + (pw - box_w) / 2, y0 = py + ph * (over_title ? 0.012f : 0.045f);
    draw->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + box_w, y0 + box_h), IM_COL32(6, 8, 10, 215), size1 * 0.25f);
    draw->AddRect(ImVec2(x0, y0), ImVec2(x0 + box_w, y0 + box_h), IM_COL32(150, 170, 150, 200), size1 * 0.25f, 0, std::max(1.0f, size1 / 18.0f));
    float y = y0 + pad * 0.7f;
    draw->AddText(font, size1, ImVec2(px + (pw - t1.x) / 2, y), IM_COL32(244, 244, 238, 255), line1.c_str());
    if (!line2.empty()) draw->AddText(font, size2, ImVec2(px + (pw - t2.x) / 2, y + t1.y + gap), IM_COL32(200, 210, 200, 255), line2.c_str());
    if (hold > 0.15f) {  // how long BACK still has to be held
        float bar_y = y0 + box_h - pad * 0.35f, bar_h = std::max(2.0f, size1 * 0.12f);
        draw->AddRectFilled(ImVec2(x0 + pad, bar_y), ImVec2(x0 + pad + (box_w - 2 * pad) * hold, bar_y + bar_h), IM_COL32(226, 160, 60, 255), bar_h / 2);
    }
}

// once, before the first frame
void Init() {
    g_tap_before = audio::g_tap;
    audio::g_tap = SoundTap;
    game_meet::Init();
    kernel::g_last_words = LastWords;
    if (const char* address = std::getenv("S2_COOP_JOIN")) {
        std::string to = address;
        std::thread([to] {  // (the window and the renderer first)
            std::this_thread::sleep_for(std::chrono::seconds(6));
            JoinAddress(to);
        }).detach();
    }
    if (const char* given = std::getenv("S2_COOP_JOIN_CODE")) {
        std::string code = given;
        std::thread([code] {
            std::this_thread::sleep_for(std::chrono::seconds(6));
            std::string use = code;
            if (!code.empty() && code[0] == '@') {  // (the test's runner writes the host's code into that file)
                use.clear();
                for (int tries = 0; tries < 240 && use.empty(); tries++) {
                    if (FILE* f = std::fopen(code.c_str() + 1, "rb")) {
                        char b[32] = {};
                        size_t got = std::fread(b, 1, sizeof b - 1, f);
                        std::fclose(f);
                        for (size_t i = 0; i < got; i++)
                            if (std::isalnum(static_cast<unsigned char>(b[i])) || b[i] == '-') use += b[i];
                    }
                    if (use.size() != 9) use.clear(), std::this_thread::sleep_for(Ms(500));
                }
            }
            if (use.empty()) LOGE("coop: no invite code came for the test's joining");
            else JoinCode(use);
        }).detach();
    }
}
}  // namespace game_net
