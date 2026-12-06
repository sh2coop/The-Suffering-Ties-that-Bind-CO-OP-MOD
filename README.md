# The Suffering: Ties That Bind - PC port with split-screen co-op

## [⬇ Download the PC port builder + co-op mod (you need your own Xbox ISO)](https://github.com/sh2coop/The-Suffering-Ties-that-Bind-CO-OP-MOD/archive/refs/heads/main.zip)

The green **Code** button, then "Download ZIP", gives the same thing.

**This is not the game.** It is the tool that turns your own Xbox disc image of *The Suffering: Ties That Bind* into a
PC version with the co-op mod, on your PC. No game data is in here, and every player needs his own Xbox image.

An unofficial native PC port of the original Xbox version of *The Suffering: Ties That Bind*, with split-screen
co-op for two players on one PC. It is made with the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool:
the game's own code is translated for the PC, on your PC, from your own copy of the game.

> [!NOTE]
> This project contains no game data. You need your own Xbox disc image of the game (USA / Europe release).

This is a test build. Things will be rough in places.

## Playing

1. Download the builder with the link at the top of this page and unpack the zip anywhere.
2. Put your Xbox disc image (the `.iso` file) into the folder `drop xbox iso here`.
3. Double-click `Build Recomp`. It builds the game for your PC, which takes a few minutes and happens once.
   When it says it is ready, press Enter.
4. From then on, double-click `The Suffering 2` to play.

### Which disc image

The original Xbox release, *Suffering, The - Ties That Bind (USA, Europe) (En,Fr)*. Check yours with its SHA-1
(in PowerShell: `Get-FileHash "my game.iso" -Algorithm SHA1`):

| Image | Size | SHA-1 |
|---|---|---|
| Whole-disc image (the Redump image; number as Redump lists it) | the whole disc | `32B3FCE4294F15D50176D061FE693EC3CA8AAAB3` |
| The same disc as an XISO made with extract-xiso | 5,371,592,704 bytes | `3FFF73827BB23316912214EF534086B83522E061` |

The XISO's SHA-256 is `3E5371ABBFB38C9742EF63AE5BA7BDA77DD4351CFA329D9A131B18220D06E6F5`; the whole-disc image's MD5 is
`585F104065FEF14B5279B23087CC6873`. Both kinds work. An XISO made with another tool or version can have another
number and still be the right game: what counts is the game program inside it, `default.xbe` (3,739,648 bytes),
SHA-1 `59313A712CBC6E5983C5B085EC772C15CE1FEFDA`. The PlayStation 2 and PC releases cannot be used, and `Build Recomp`
says so when the image is not an Xbox disc image.

`Update` fetches the newest version when there is one. Every update is signed, and one that is not signed by this
project's release key is thrown away.

If something goes wrong, zip the `Logs` folder and send it. For every time the game was started it has a log file,
and for the three newest starts also a packed record of every frame (`..._detail.log.gz`) and a folder of small
pictures of the game's window, one every three seconds (`..._pictures`): about 60 to 100 MB for an hour of play.
Press **F9** when something looks wrong on the screen: the game saves a full picture and what it was doing at that
moment. Only the game's own window is ever pictured, and the keyboard is not recorded. The crash reports are in the
same folder.

## Co-op (split screen)

Two players on one PC, their views side by side. The controller that is used on the title screen and the main
menu is Player 1's, the other one is Player 2's.

- Turn it on with **Co-op** on the main menu, or in a game: pause, then **Co-op**. The same page has each player's
  own look: *Player 1 look* and *Player 2 look* (Normal or Inverted) and *Player 2 look speed*. In Player 2's own
  pause menu, **Co-op** opens his settings.
- The picture fills the whole screen in split screen, whatever *Picture shape* is set to, so both players get the
  full width of a wide monitor.
- Player 1 opens doors, uses things, picks up story items, sets off scenes and saves. Player 2 fights alongside,
  picks up ammunition, guns and melee weapons (whatever one player picks up of those, the other gets too), has
  his own health, rage meter and ammunition on his half of the screen, and comes back beside Player 1 after
  scenes and level changes. Health bottles are Player 1's to pick up, and heal both.
- Each player changes into the creature with his own button. The creature's coloured picture and the coloured
  light it gives off are on his half of the screen only; the other player sees the creature glow, and the street
  round it in its own light. Guns never run out of ammunition, for both.
- A creature that jumps on one player holds that player alone: he shakes it off with his own controller while
  the other fights on.
- Player 2 stuck or left behind? He holds A+B+X+Y for five seconds and is beside Player 1.
- On the truck ride (chapter 10) Player 1 has the truck's gun and Player 2 rides in the cab: his half looks out
  from the passenger's seat, and his right stick turns it between the driver and the side window.
- Either player can pause; the pause menu says who did, and that player uses it.
- The game's own difficulty: enemies are as tough as with one player, and the players cannot hurt each other.

### Experimental AI: the computer as Player 2

Nobody there for the second controller? *Options, Gameplay Settings, Experimental AI* lets the computer play
Player 2. It is on whenever that row is not Off, whatever the Co-op row says.

- **Split screen**: the two views side by side, as with a person. Whoever picks up the second controller plays
  Player 2 himself; ten seconds after it was last touched the computer plays again.
- **Full screen**: Player 1 has the whole picture, as when he plays alone, and the partner plays along beside him
  with an orange arrow over his head. (A second controller is left alone in this mode.)
- The partner goes where Player 1 went: he jumps, drops, crouches and climbs ladders and ledges where Player 1
  did, and goes through a door Player 1 opened. He fights what attacks either player with the weapon he has in
  hand (with empty hands he stays out of the fight, at Player 1's side), and is put beside Player 1 when he is
  left behind or cannot get on.
- It is experimental. He does not change into the creature, does not throw anything and does not choose his
  weapons, and he only knows the ground Player 1 has walked.

There is no online play: it was tried and taken out again, split screen is the co-op of this port.

## HD textures and HD sound (optional)

`Build Recomp` asks about both. Each is made on your PC from your own game image, in the background while the game
builds and while you play; nothing is downloaded and no game data comes with this folder.

- **HD textures**: the game's textures, HUD and menus upscaled by an AI upscaler (Real-ESRGAN's network, built into
  the program, on the graphics card). About 2.4 GB. *Options, Display and Co-op, HD textures*.
- **HD sound**: most voices and many effects were recorded at 22 kHz or less, so their top end is missing and the
  console's way of playing them adds a faint mirror hiss above it. HD sound makes clean copies of those sounds
  (resampled with a long filter, the missing octave of treble made back from the octave below it) and reads every
  sound more smoothly. About a minute and 0.6 GB. *Options, Display and Co-op, Sound settings, HD sound*.

## Also in this port

- 60 or 120 frames a second at the game's correct speed, widescreen and ultrawide, a resolution list, window modes
  and VSync in the game's own Options menu.
- Xbox, PlayStation and Switch controllers, and the keyboard: arrows = d-pad, Enter = START, Backspace = BACK,
  Space or J = A, K = B, U = X, I = Y, O = white, P = black, W A S D = move, Q and E = triggers, numpad 8 2 4 6 = look.

## Building from source

The source is in the `source` folder. Visual Studio 2022 with "Desktop development with C++", "C++ Clang tools for
Windows" and "C++ CMake tools for Windows". Put the disc's files (with `default.xbe`) or the image in `source\assets`,
then run `source\build.bat`. `source\tools\package.ps1` makes the folder you see on this page.

## Credits and license

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) by TGP482 (MIT), the recompiler and runtime in `sdk`.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp), [Zydis](https://github.com/zyantific/zydis),
  [toml++](https://github.com/marzer/tomlplusplus), [Dear ImGui](https://github.com/ocornut/imgui) and
  [SDL](https://github.com/libsdl-org/SDL); see `source\sdk\THIRD_PARTY.txt`.
- *The Suffering: Ties That Bind* is the property of its owners. This project is not affiliated with them.

The port's own code (`source\src`, `source\tools`, `source\config`) is under the GNU General Public License v3
(`LICENSE`). The `source\sdk` folder keeps its own MIT license. The programs in `Game Files\compiler` are LLVM's
(`LLVM-LICENSE.txt` beside them).
