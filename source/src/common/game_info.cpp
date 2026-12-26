#include "app/app.h"
#include "core/input.h"

#include <algorithm>

#include <toml++/toml.hpp>

namespace game_pad {  // keyboard, pad_script.txt, cmd (src/game/pad.cpp)
void Init();
void Hook(int port, input::Pad& pad);
}
namespace game_diag {  // test runs: sound tap, start level (src/game/diag.cpp)
void Init();
void Loaded();
}

namespace game_hdsound {  // HD sound (src/game/hdsound.cpp)
extern uint32_t g_setting;
void Apply();
}
namespace game_skins {  // each player's character (src/game/skins.cpp)
extern uint32_t g_p1_body, g_p2_body;
void Install();
}
namespace game_menuart { void Install(); }  // the main menu's background (src/game/menuart.cpp)
namespace game_menumusic { void Install(); }  // the main menu's music: "calm 02" (src/game/menumusic.cpp)
namespace game_filewatch { void Init(); }  // a test aid: who opens files in play (src/game/filewatch.cpp)
namespace game_watchdog { void Init(); }  // freeze report (src/game/watchdog.cpp)
namespace game_record { void Init(); }    // the session record: clock, load, window, controllers (src/game/record.cpp)
namespace game_detail { void Init(); }    // the detail record: every frame, every object, pictures (src/game/detail.cpp)
namespace game_coop {
void Ui(double fps);  // coop.cpp
void Fonts();         // ... the font of Player 2's ammunition, before the first frame
extern uint32_t g_p2_invert, g_p2_speed;  // Player 2's own look
extern uint32_t g_p2_volume;     // how loud a host's game is on this PC when it has joined one, per cent
extern uint32_t g_mode_setting;  // coop.cpp: 0 off, 1 split screen, 2 online (this PC hosts)
}
namespace game_net {  // an online game: the link between two PCs (src/game/net.cpp)
void Init();
void Fonts();
void Ui();
void Rumble(int port, uint16_t& left, uint16_t& right);
extern uint32_t g_friend_rows;  // the most rows a joined player's picture gets
}
namespace game_menu { extern uint32_t g_invert_pitch; }  // the game's own Invert Pitch Axis, Player 1's, kept between runs (menu.cpp)
namespace game_view { extern uint32_t g_shape_setting; }  // Display Settings: picture shape (src/game/view.cpp)

// after the settings load, before the window and boot
static void GameInit() {
    game_filewatch::Init();
    game_pad::Init();
    game_diag::Init();
    game_net::Init();  // (after the test tooling: both listen to the game's sound)
    game_watchdog::Init();
    game_detail::Init();
    game_record::Init();
    game_hdsound::Apply();
    game_skins::Install();
    game_menuart::Install();
    game_menumusic::Install();  // (after skins: it asks skins for the files that are not its own)
}

// ImGui drawing each frame: co-op's marks, and an online game's few lines
static void GameUi(double fps) {
    game_coop::Ui(fps);
    game_net::Ui();
}

// the game window is up, before boot: the overlay's fonts, which the renderer builds with its first frame
static void GameWindow(void*) {
    game_coop::Fonts();
    game_net::Fonts();
}

// what the settings file holds beyond the options. Player 2's up and down was "the other way up from the game's
// Invert Pitch Axis" until 2026-11-27 (p2_invert_look); since then it is his own, whatever Player 1 has
// (p2_look_inverted). A file of before is read the old way once: what Player 2 had stays what he has.
static void LoadMore(const void* table) {
    const toml::table& t = *static_cast<const toml::table*>(table);
    // (coop = 2 is "Online" since 2026-12-22: this PC hosts. It was the computer partner in builds of 2026-12-06
    // that were never published.)
    if (game_coop::g_mode_setting > 2) game_coop::g_mode_setting = 0;
    game_coop::g_p2_volume = std::min<uint32_t>(game_coop::g_p2_volume, 100);
    if (t.contains("p2_look_inverted") || !t.contains("p2_invert_look")) return;
    bool swapped = t["p2_invert_look"].value_or(int64_t(0)) != 0, game = game_menu::g_invert_pitch != 0;
    game_coop::g_p2_invert = swapped != game ? 1 : 0;
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"The Suffering: Ties That Bind",               // window and splash
    .short_title = L"The Suffering 2",               // message boxes
    .name = L"Suffering2",                      // window classes, crash dumps, handover event
    .log = "suffering2",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe with its folders beside it.",
    .images = {{"default.xbe", "Suffering2"}},  // each recompiled xbe and its exe, for title launches
    .options = {{"picture_shape", nullptr, &game_view::g_shape_setting}, {"coop", nullptr, &game_coop::g_mode_setting},
                {"p2_look_inverted", nullptr, &game_coop::g_p2_invert}, {"p2_look_speed", nullptr, &game_coop::g_p2_speed},
                {"invert_pitch", nullptr, &game_menu::g_invert_pitch}, {"hd_sound", nullptr, &game_hdsound::g_setting},
                {"p1_character", nullptr, &game_skins::g_p1_body}, {"p2_character", nullptr, &game_skins::g_p2_body},
                {"join_volume", nullptr, &game_coop::g_p2_volume}, {"friend_rows", nullptr, &game_net::g_friend_rows}},  // game settings kept in the settings file
    .load = LoadMore,                     // reads more from the settings file's toml::table
    .save = nullptr,                      // writes more into it
    .init = GameInit,                      // after the settings load, before the window and boot
    .loaded = game_diag::Loaded,                    // image in memory, before its entry point runs
    .window = GameWindow,                 // the game window is up
    .message = nullptr,                   // window messages first; true takes one
    .ui = GameUi,                         // ImGui drawing each frame: the arrow above the partner's head, Player 2's ammunition, the menu's smoke
    .pad = game_pad::Hook,                       // changes a polled pad
    .rumble = game_net::Rumble,           // changes a rumble before it is set: an online game's Player 2 has his controller on another PC
};
