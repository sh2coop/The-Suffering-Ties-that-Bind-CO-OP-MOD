// The meeting point: one invite code instead of two internet addresses swapped by hand.
//
// Two PCs behind home routers cannot simply call each other: neither knows where the other is, and each router lets
// a packet in only from a place its own PC has sent to. So the host's game leaves its address (the game's port as
// the internet sees it, which net.cpp learns from the address servers) with a small service on the internet and
// gets a code like WOLF-4271. The friend's game shows the code, gets the host's address and leaves its own; the
// host's game picks that up, and both games send to each other at the same moment (net.cpp, the knocks and rings).
// Only the two addresses ever pass through the service: picture, sound and controls go straight from PC to PC.
//
// The service (meeting-point\worker.js in this repository: a Cloudflare Worker with a small database, on the free
// plan, in the owner's own account since 2026-11-26) answers four calls, each a small JSON body by POST:
//   /host  {addr, secret, code?, lan?}  -> {code}             a new code, or the same one kept alive
//   /wait  {code, secret}               -> {joiner}           the host asks: has somebody shown the code?
//   /join  {code, addr?}                -> {host, lan?}       the friend asks where the host is, and leaves his address
//   /stop  {code, secret}               -> {ok}               the host stopped
// A code stops working 15 minutes after the host's last sign of life, a friend's address is kept for 2 minutes.
// `lan` is the host's address on its own network: the service hands it out only to a caller that comes from the
// same public address (two PCs in one house, or behind one provider's shared address).
//
// This thread asks on behalf of both sides, never the game's own threads (an answer can take seconds):
//   - hosting: the code is asked for as soon as the game's outside address is known, told again when the address
//     changes and every four minutes; while nobody is in the service is asked who calls: every two seconds for
//     five minutes (from when hosting began, a friend left, a caller was first named, or the menu last showed the
//     invite code), then every five, after half an hour every fifteen; and every second while a caller is being
//     called or a friend who was in is not heard (his address may be what changed, and he is waiting in the game).
//   - joining with a code: first one call that asks where the host is and leaves nothing (it waits up to a second
//     and a half for the address servers to say what this PC's own address is: this PC's router has handed out its
//     ports to the address servers before the first knock goes out, which is the order a counting router is
//     foretold by). net.cpp sends its opening packets to the host's address, which open this PC's router for the
//     host's call; a third of a second later this PC's address is left for the host, who calls it as soon as he
//     asks (the order matters: net.cpp, "who sends first matters"). Then the address again every three seconds
//     until the host's game answers, and every second when a game that was joined goes quiet. Each answer says
//     where the host is now, and net.cpp follows.
//   - a game that leaves the host's, gives up calling it, or closes while it is joined takes its address back: it
//     leaves "0.0.0.0:0" in its place (the service has no call for that, and would name the address to the host
//     for two more minutes), and the host's game stops calling a PC that is no longer there.
//   - the game closes while it hosts: the code is given up (/stop), so that a friend who tries it afterwards is
//     told that it is not known, and does not call a game that is not there.
//
//   S2_MEET_URL=<address>   another meeting point (tests: tools\meetlocal.py on this PC); "off": none
//   S2_MEET_QUICK=<seconds> the five minutes of asking every two seconds (tests; six times that is the half hour)
//   S2_MEET_FAST_MS=<ms>    those two seconds (tests: a host that hears of its caller at once)
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#endif
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <thread>

#include "core/log.h"
#include "net.h"

namespace game_meet {
namespace {
using Clock = std::chrono::steady_clock;

constexpr char kDefaultUrl[] = "https://s2-meet.meeting-point.workers.dev";

std::string Url() {
    static const std::string url = [] {
        const char* v = std::getenv("S2_MEET_URL");
        std::string u = v ? v : kDefaultUrl;
        if (u == "off") u.clear();
        while (!u.empty() && u.back() == '/') u.pop_back();
        return u;
    }();
    return url;
}

std::mutex g_lock;
std::atomic<int64_t> g_code_seen{0};  // when the menu last showed the invite code (ms of the steady clock; 0 never)
std::string g_code;    // the host's code ("" none)
std::string g_note;    // why there is no code, in plain words
std::string g_secret;  // what proves to the meeting point that a call about the code comes from this game
int g_host_state = 0;  // 0 not hosting, 1 asking for a code, 2 the code is there, 3 no code (see the note)
std::timed_mutex g_asking;  // one question to the meeting point at a time (the thread's, or the one at the game's end)

void Set(int state, const std::string& code, const std::string& note) {
    std::lock_guard l(g_lock);
    g_host_state = state, g_code = code, g_note = note;
}

#ifdef _WIN32
// One POST of a small JSON body: the HTTP status (0: no answer) and the answer's text. The connection is kept
// between calls (a host asks every two seconds while it waits for a friend). (g_asking is held.)
int Post(const std::string& path, const std::string& body, std::string& answer, bool quick = false) {
    static HINTERNET session = nullptr, connect = nullptr;
    static bool secure = false;
    static std::wstring base_path;
    answer.clear();
    if (game_net::TestCutNow()) {  // (tests: this PC's line is cut, the meeting point gives no answer)
        std::this_thread::sleep_for(std::chrono::milliseconds(quick ? 300 : 1500));
        if (session) {
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            session = connect = nullptr;
        }
        return 0;
    }
    if (!session) {
        std::string url = Url();
        std::wstring wide(url.begin(), url.end());
        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof parts;
        wchar_t host[256] = {}, way[512] = {};
        parts.lpszHostName = host, parts.dwHostNameLength = 256;
        parts.lpszUrlPath = way, parts.dwUrlPathLength = 512;
        if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) return 0;
        session = WinHttpOpen(L"S2-coop", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) session = WinHttpOpen(L"S2-coop", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) return 0;
        WinHttpSetTimeouts(session, 4000, 4000, 4000, 6000);
        connect = WinHttpConnect(session, host, parts.nPort, 0);
        secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
        base_path = way;
        while (!base_path.empty() && base_path.back() == L'/') base_path.pop_back();
        if (!connect) {
            WinHttpCloseHandle(session);
            session = nullptr;
            return 0;
        }
    }
    int status = 0;
    std::wstring way = base_path + std::wstring(path.begin(), path.end());
    HINTERNET request = WinHttpOpenRequest(connect, L"POST", way.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
    if (request && quick) WinHttpSetTimeouts(request, 1500, 1500, 1500, 1500);  // (the game is closing: it does not wait long)
    if (request && WinHttpSendRequest(request, L"content-type: application/json\r\n", DWORD(-1), const_cast<char*>(body.data()), DWORD(body.size()), DWORD(body.size()), 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD code = 0, size = sizeof code;
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX);
        status = int(code);
        char buf[512];
        DWORD got = 0;
        while (answer.size() < 2000 && WinHttpReadData(request, buf, sizeof buf, &got) && got) answer.append(buf, got);
    }
    if (request) WinHttpCloseHandle(request);
    if (!status) {  // (no answer: the next call starts afresh, the connection may be a dead one)
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        session = connect = nullptr;
    }
    return status;
}
#else
int Post(const std::string&, const std::string&, std::string&, bool = false) { return 0; }
#endif

// "key":"value" out of the answer ("" when it is not there or not a string)
std::string Field(const std::string& json, const char* key) {
    std::string k = std::string("\"") + key + "\"";
    size_t at = json.find(k);
    if (at == std::string::npos) return "";
    at = json.find(':', at + k.size());
    if (at == std::string::npos) return "";
    at = json.find_first_not_of(" \t", at + 1);
    if (at == std::string::npos || json[at] != '"') return "";
    size_t end = json.find('"', at + 1);
    return end == std::string::npos ? "" : json.substr(at + 1, end - at - 1);
}
// an address the service may be given: digits and dots with a port
bool Plain(const std::string& a) {
    return !a.empty() && a.size() < 24 && a.find(':') != std::string::npos && a.find_first_not_of("0123456789.:") == std::string::npos;
}

// The address a game leaves at the meeting point in place of its own when it is no longer there to be called
// ("0.0.0.0:0"): the service has no call for taking an address back, and keeps one for two minutes.
const char kNobody[] = "0.0.0.0:";
// (the menu's box holds five lines: scripts\online\menu_texts.txt has every text of the page, tools\menufit.sh lays them out)
const char kNoMeeting[] = "No invite code: the meeting point cannot be reached. Is this PC on the internet?";
const char kNoOutside[] = "No invite code: the internet does not answer this game. A firewall may be in the way.";
// (what is left without a code: the Address row, on a home network. A PC that is not on one, with the internet's
// address or its provider's as its own, is not told so: the game lets nobody in from there without the code.)
std::string ByAddress() { return game_net::HomeAddress().empty() ? "" : " A friend on your own network can join by address."; }

// the thread's own questions
int Ask(const std::string& path, const std::string& body, std::string& answer) {
    std::lock_guard l(g_asking);
    return Post(path, body, answer);
}

void Run() {
    std::string secret;
    {
        std::random_device rd;
        char hex[17];
        for (int i = 0; i < 2; i++) std::snprintf(hex, sizeof hex, "%08x%08x", rd(), rd()), secret += hex;
        std::lock_guard l(g_lock);
        g_secret = secret;
    }
    const bool have_url = !Url().empty();
    std::string code, told_addr, told_lan, last_joiner, answer;
    Clock::time_point told{}, asked{}, expected{}, hosting_since{};
    bool was_hosting = false;
    std::string join_code;
    uint32_t join_call = 0;
    Clock::time_point join_asked{}, join_told{}, join_since{};
    int join_fails = 0;
    bool soon = false;  // a friend's game is being looked for: the next round comes sooner
    LOGR("meet: the meeting point is %s", have_url ? Url().c_str() : "not set up (S2_MEET_URL=off): invite codes are off");
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(soon ? 40 : 200));
        soon = false;
        Clock::time_point now = Clock::now();
        game_net::StunResolve();
        // ---- the host
        bool hosting = game_net::Hosting();
        if (!hosting && was_hosting) {
            if (!code.empty()) {
                Ask("/stop", "{\"code\":\"" + code + "\",\"secret\":\"" + secret + "\"}", answer);
                LOGR("meet: the invite code %s is given up", code.c_str());
            }
            code.clear(), told_addr.clear(), told_lan.clear(), last_joiner.clear();
            told = {};
            game_net::SetInvite("");
            Set(0, "", "");
        }
        if (hosting && !was_hosting) hosting_since = now, Set(1, "", "");
        was_hosting = hosting;
        if (hosting && !have_url) Set(3, "", "No invite code: no meeting point is set up." + ByAddress());
        if (hosting && have_url) {
            std::string addr = game_net::OutsideAddress(), lan = game_net::LocalAddress();
            if (!Plain(lan)) lan.clear();
            if (addr.empty() && code.empty() && now - hosting_since > std::chrono::seconds(8) && game_net::OutsideKind() == 3) Set(3, "", kNoOutside + ByAddress());
            // (while a friend is in, the address servers are not asked and the address is not known: the code is
            // kept alive with the address it has)
            if (addr.empty() && !code.empty()) addr = told_addr;
            bool due = code.empty() ? now - told > std::chrono::seconds(5) : (addr != told_addr || lan != told_lan || now - told > std::chrono::minutes(4));
            {   // (tests, S2_TEST_HOST_TELL_LATE=<ms>: an address of this game that changed reaches the meeting point
                // that much later, as over a slow line: a friend's game that calls meanwhile is told the old one)
                static const int tell_late = std::getenv("S2_TEST_HOST_TELL_LATE") ? std::atoi(std::getenv("S2_TEST_HOST_TELL_LATE")) : 0;
                static Clock::time_point changed{};
                if (tell_late > 0 && !code.empty() && Plain(addr) && addr != told_addr) {
                    if (changed == Clock::time_point{}) changed = now;
                    if (now - changed < std::chrono::milliseconds(tell_late)) due = false;
                } else changed = {};
            }
            if (Plain(addr) && due) {
                told = now;
                int status = Ask("/host", "{\"addr\":\"" + addr + "\",\"secret\":\"" + secret + "\"" + (code.empty() ? "" : ",\"code\":\"" + code + "\"") +
                                               (lan.empty() ? "" : ",\"lan\":\"" + lan + "\"") + "}", answer);
                std::string got = Field(answer, "code");
                if (status == 200 && got.size() == 9) {
                    if (got != code) LOGR("meet: this game's invite code is %s", got.c_str());
                    else if (addr != told_addr) LOGR("meet: this game's address from outside changed; the meeting point has the new one for the code %s", code.c_str());
                    code = got, told_addr = addr, told_lan = lan;
                    game_net::SetInvite(code);
                    Set(2, code, "");
                } else {
                    LOGR("meet: no invite code from the meeting point (status %d, %s)", status, answer.substr(0, 80).c_str());
                    if (code.empty()) Set(3, "", kNoMeeting + ByAddress());
                    else told = now - std::chrono::minutes(4) + std::chrono::seconds(20);  // (the code it has is kept: asked again in a while)
                }
            }
            // has a friend shown the code?
            // (Every second while a friend who was in is not heard: his address may be what changed, and he is
            // waiting in the game. Else every two seconds for five minutes from when hosting began, a friend left
            // or the player last had his invite code on the screen; every five for half an hour; every fifteen
            // after that. A friend who comes then waits that much longer for the host's game to call him, well
            // inside the half minute his own game calls for, and inside the twenty seconds for which his game's
            // knocks stay opening packets (net.cpp kOpenHold: fifteen and a slow question fit, and they must: a
            // knock that reaches this PC's provider before this game has rung spoils the call on a line like the
            // owner's); and a game left on Online all day asks the service
            // six thousand times and not seventeen thousand, of the hundred thousand a day its free plan answers
            // for everybody together.)
            double idle = 0;
            bool lost = false;
            bool wants = !code.empty() && game_net::HostWantsCaller(&idle, &lost);
            if (int64_t seen = g_code_seen.load()) idle = std::min(idle, (std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() - seen) / 1000.0);
            static const double quick = std::getenv("S2_MEET_QUICK") ? std::atof(std::getenv("S2_MEET_QUICK")) : 300.0;  // (tests: the five minutes)
            static const int fast_ms = std::getenv("S2_MEET_FAST_MS") ? std::atoi(std::getenv("S2_MEET_FAST_MS")) : 2000;  // (tests: the two seconds)
            if (wants && now - asked > (lost || game_net::HostCalling() ? std::chrono::milliseconds(1000) : idle < quick ? std::chrono::milliseconds(fast_ms) : idle < quick * 6 ? std::chrono::milliseconds(5000) : std::chrono::milliseconds(15000))) {
                asked = now;
                int status = Ask("/wait", "{\"code\":\"" + code + "\",\"secret\":\"" + secret + "\"}", answer);
                std::string joiner = Field(answer, "joiner");
                if (status == 404) {
                    LOGR("meet: the invite code %s ran out, a new one is asked for", code.c_str());
                    code.clear(), told = {};
                    Set(1, "", "");
                } else if (status == 200 && joiner.rfind(kNobody, 0) == 0) {
                    // (the friend's game left, or gave up calling: its address is taken back)
                    last_joiner.clear();
                    game_net::HostNobody();
                } else if (status == 200 && Plain(joiner)) {
                    // (named for as long as the friend's game goes on leaving its address, and two minutes more:
                    // net.cpp calls it fast at first and slowly after)
                    if (joiner != last_joiner || now - expected > std::chrono::seconds(30)) LOGR("meet: a friend's game showed the invite code: it is called");
                    last_joiner = joiner, expected = now;
                    game_net::HostExpect(joiner);
                } else if (status == 200) last_joiner.clear();
            }
        }
        // ---- the one who joins
        // (this game left the host's, or gave up calling it: the address it left there is taken back, so that the
        // host's game does not go on calling this PC)
        if (std::string left; have_url && game_net::JoinLeft(left)) {
            int status = Ask("/join", "{\"code\":\"" + left + "\",\"addr\":\"" + std::string(kNobody) + "0\"}", answer);
            LOGI("meet: this PC's address is taken back from the host of the code %s (status %d)", left.c_str(), status);
        }
        std::string wanted;
        bool have = false, lost_host = false;
        uint32_t call = 0;
        if (!game_net::JoinWantsHost(wanted, &have, &lost_host, &call)) {
            join_code.clear();
            continue;
        }
        // (a new joining, or the game has gone quiet, or its call is made again from another port: from the start)
        if (wanted != join_code || call != join_call) join_code = wanted, join_call = call, join_asked = join_told = {}, join_since = now, join_fails = 0;
        if (!have_url) {
            game_net::JoinFailed(join_code, 9);
            continue;
        }
        if (!have) {  // where is the host's game?
            soon = true;
            if (now - join_asked < std::chrono::seconds(2)) continue;
            // This PC's own address does NOT go along: the host's game must not hear of this one before this
            // PC's router is open for its call (net.cpp, "who sends first matters"). The address servers have a
            // second and a half to say what the address is all the same (they answer in a twentieth of one):
            // asking them first means that this PC's router has given their ports out before the first knock
            // goes to the host. A router that counts its ports up then gives the knock the next one, the one
            // the host's game tries after the one it is told.
            if (!Plain(game_net::OutsideAddress()) && now - join_since < std::chrono::milliseconds(1500) && game_net::OutsideKind() != 3) continue;
            join_asked = now;
            int status = Ask("/join", "{\"code\":\"" + join_code + "\"}", answer);
            std::string host = Field(answer, "host"), lan = Field(answer, "lan");
            if (status == 200 && Plain(host)) {
                LOGR("meet: the meeting point knows the code %s%s", join_code.c_str(),
                     lan.empty() ? "" : " (the host comes from this PC's own public address: its address on its own network is tried too)");
                join_since = now;
                join_told = {};
                game_net::JoinCandidates(join_code, host, Plain(lan) ? lan : "");
            } else if (status == 404) {
                game_net::JoinFailed(join_code, 8);
            } else {
                LOGR("meet: no answer about the code %s (status %d), try %d", join_code.c_str(), status, join_fails + 1);
                if (++join_fails >= 3) game_net::JoinFailed(join_code, 9);
            }
            continue;
        }
        // This PC's own address for the host again every three seconds (the host's game is told for as long as
        // this one calls, and an address of either that changes is followed); if the address servers had not
        // said it yet, as soon as they have. Every second while the host's game, joined a moment ago, is not
        // heard: one of the two addresses has changed, and the sooner the new one is known the shorter the gap.
        // (the first time: as soon as this PC's opening packets have gone out, a third of a second after the
        // host's address was known)
        if (join_told == Clock::time_point{}) {
            soon = true;
            if (!game_net::JoinMayTell(join_code)) continue;
        } else if (now - join_told < (lost_host ? std::chrono::seconds(1) : std::chrono::seconds(3))) continue;
        std::string mine = game_net::OutsideAddress();
        if (!Plain(mine)) {
            if (now - join_since < std::chrono::seconds(3)) continue;
            mine.clear();
        }
        join_told = now;
        int status = Ask("/join", "{\"code\":\"" + join_code + "\"" + (mine.empty() ? "" : ",\"addr\":\"" + mine + "\"") + "}", answer);
        std::string host = Field(answer, "host"), lan = Field(answer, "lan");
        if (status == 200 && !mine.empty()) game_net::JoinTold(join_code);
        LOGI("meet: this PC's address %s for the host of the code %s (status %d)", mine.empty() ? "is not known and is not left" : "is left", join_code.c_str(), status);
        if (status == 200 && Plain(host)) game_net::JoinCandidates(join_code, host, Plain(lan) ? lan : "");
        else if (status == 404) game_net::JoinFailed(join_code, 8);
    }
}

}  // namespace

bool Available() { return !Url().empty(); }

int HostState() {
    std::lock_guard l(g_lock);
    return g_host_state;
}
std::string HostCode() {
    // (only the menu's Invite code row asks: the player is looking at his code, most likely to tell it to a friend)
    g_code_seen = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
    std::lock_guard l(g_lock);
    return g_code;
}
std::string Note() {
    std::lock_guard l(g_lock);
    return g_note;
}

// "wolf4271", " WOLF-4271 " and the like as WOLF-4271; "" when it is not a code
std::string Tidy(const std::string& typed) {
    std::string letters, digits;
    for (char c : typed) {
        if (std::isalpha(static_cast<unsigned char>(c)) && digits.empty()) letters += char(std::toupper(static_cast<unsigned char>(c)));
        else if (std::isdigit(static_cast<unsigned char>(c))) digits += c;
        else if (c != '-' && c != ' ' && c != '\t' && c != '\r' && c != '\n') return "";
    }
    return letters.size() == 4 && digits.size() == 4 ? letters + "-" + digits : "";
}

// The game closes (net.cpp's last words): a code it holds is given up. Quickly, and not at all when the thread is in
// the middle of a question that does not come back (no network): closing the game must not hang.
void LastWords(const std::string& joined_code) {
    std::string code, secret;
    {
        std::lock_guard l(g_lock);
        code = g_code, secret = g_secret;
    }
    if ((code.empty() && joined_code.empty()) || secret.empty() || Url().empty()) return;
    if (!g_asking.try_lock_for(std::chrono::milliseconds(600))) return;
    std::string answer;
    int status = 200;
    if (!code.empty()) {
        status = Post("/stop", "{\"code\":\"" + code + "\",\"secret\":\"" + secret + "\"}", answer, true);
        LOGR("meet: the game closes, the invite code %s is given up (status %d)", code.c_str(), status);
    }
    // (a meeting point that did not answer the first is not asked a second time: the game is closing)
    if (!joined_code.empty() && status != 0) {
        status = Post("/join", "{\"code\":\"" + joined_code + "\",\"addr\":\"" + std::string(kNobody) + "0\"}", answer, true);
        LOGR("meet: the game closes, this PC's address is taken back from the host of the code %s (status %d)", joined_code.c_str(), status);
    }
    g_asking.unlock();
}

// GameInfo::init (through net.cpp)
void Init() {
    static std::atomic<bool> started{false};
    if (started.exchange(true)) return;
    std::thread(Run).detach();
}
}  // namespace game_meet
