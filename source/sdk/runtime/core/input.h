#pragma once
#include <cstdint>

namespace input {

// the console controller's report, analog buttons are 0-255
struct Pad {
    bool connected = false;
    uint16_t buttons = 0;  // dpad up/down/left/right, start, back, left thumb, right thumb
    uint8_t analog[8] = {};  // A B X Y black white left trigger right trigger
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

void Init();  // window thread, before boot; the game code window starts it earlier
uint16_t HeldOnAnyController();  // face buttons as XINPUT_GAMEPAD_A/B/X/Y masks, GameInfo::pad left out
// the controller on that port, then GameInfo::pad
Pad Poll(int port);
// [local change, The Suffering: Ties That Bind] ... without GameInfo::pad: the controller as it is, for a reader of
// the game layer's own (an online game's joined player sends his controller to the host from a thread of its own)
Pad PollRaw(int port);
// [local change, The Suffering: Ties That Bind] while on: a controller that is used (a button, a trigger or a stick
// pushed well over) takes port 0 and the one there takes its place, so whoever uses the menus is the first player;
// but while a controller of this PC is plugged in, one made by Parsec or the like never takes port 0 (padsource.h)
void SetMenusPickFirst(bool on);
// [local change, The Suffering: Ties That Bind] tests: S2_TEST_VPADS made controllers of SDL's own for this run, and
// only those are read (the real ones are in someone's hands)
bool TestPads();
void Rumble(int port, uint16_t left, uint16_t right);

}  // namespace input
