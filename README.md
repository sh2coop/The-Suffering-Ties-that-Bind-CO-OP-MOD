# The Suffering: Ties That Bind - PC port with co-op (split screen and online)

## [⬇ Download the PC port builder + co-op mod (you need your own Xbox ISO)](https://github.com/sh2coop/The-Suffering-Ties-that-Bind-CO-OP-MOD/archive/refs/heads/main.zip)

The green **Code** button, then "Download ZIP", gives the same thing.

**This is not the game.** It is the tool that turns your own Xbox disc image of *The Suffering: Ties That Bind* into a
PC version with the co-op mod, on your PC. No game data is in here, and every player needs his own Xbox image.

An unofficial native PC port of the original Xbox version of *The Suffering: Ties That Bind*, with co-op for two
players: split screen on one PC, or online, each player on his own PC. It is made with the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool:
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
- The two players walk through each other, so nobody blocks a doorway. Creatures, people and the level still block both.
- Stuck or left behind? Either player holds A+B+X+Y for five seconds and is beside the other one. (If Player 1 jumps
  ahead to Player 2 past a place where a scene should begin, he walks back to it to set it off.)
- On the truck ride (chapter 10) Player 1 has the truck's gun and Player 2 rides in the cab: his half looks out
  from the passenger's seat, and his right stick turns it between the driver and the side window.
- Either player can pause; the pause menu says who did, and that player uses it. The other player's START does
  nothing in it. A pause menu Player 2 has left up (he walked away, or his connection dropped) is Player 1's
  after he holds START for two seconds.
- The game's own difficulty: enemies are as tough as with one player, and the players cannot hurt each other.
- In co-op Player 1 has 25% more health and takes 15% less damage. Player 2 has the game's own health.

## Co-op (online)

Two players over the internet, each on his own PC with his own screen. One PC hosts: the game runs there, with the
host's save. The friend's PC shows his own view, full screen, and sends his controller. The two games connect
directly to each other: there is nothing to install, no port to forward on a router, and no virtual network
(Hamachi, Radmin, ZeroTier, Tailscale) is needed.

- Both players need the game on their own PC, built from their own disc image, and the same version of it
  (`Update` in the game's folder brings it up to date).
- **To host:** set **Co-op** to **Online** (main menu, or pause, then **Co-op**). The page shows an **Invite code**
  such as `WOLF-4271`; A copies it. Tell your friend the code and just play: he comes in as Player 2 as soon as a
  level is in play.
- **To join:** set **Co-op** to **Online**, go to **Join**, press A, enter the code (a keyboard types it, Ctrl+V
  pastes it) and press A again. Joining takes two or three seconds, or up to about twenty when the host has been
  playing alone for more than half an hour.
- The first time, Windows Firewall asks whether the game may use the network: click **Allow**, on both PCs.
- The friend sets his own resolution, window mode and frame rate in his own **Options** before he joins: while he
  is in a friend's game his own game's menus are out of reach, and his pause menu is the host's game's.
- The friend plays as Player 2 with everything from split screen above: his own health, rage and ammunition, his
  own creature form, the teleport, the pickups. Player 1 opens doors, sets off scenes and saves. He sees the
  host's scenes, loading screens and pause menu. His look, look speed, character and volume are his own PC's
  Player 2 settings; he changes them in his own pause menu (**Co-op**), and his PC remembers them.
- To leave a friend's game, hold BACK (keyboard: Backspace) for two seconds. A friend who closed his game comes
  back with the same code.
- If the connection drops, the two games look for each other again by themselves. A line that only stalls
  carries on where it was. When a router or a provider changes an address or a port in the middle of a game, the
  friend's game calls the host's again by itself and he is back as Player 2 after two or three seconds. While
  nothing reaches the host from him, his character stands still; after ten seconds the host's game goes on
  alone, and his own game joins again by itself as soon as it can. After 45 seconds without the host his game
  says that the connection was lost.
- The invite code is new each time the game starts to host: when it is started, and after you have been in a
  friend's game. Only a game that shows the code is let in.
- Each player picks his own resolution and frame rate. The friend's picture is sent as video, as large as his
  window and as many pictures a second as his own **Frame rate** setting asks for (60, 120, his monitor's rate),
  while both PCs and the line keep up; sixty a second otherwise. The host's own setting can stay lower: his game
  draws as many frames as the friend needs (with *VSync* on, no more than the host's monitor shows). At
  1280 x 720 or 1920 x 1080 and sixty a second the host needs about 10 megabits a second of upload for it, up to
  16 in busy moments, and the friend as much download. On a line that loses pictures the game makes the picture
  softer by itself rather than let it stutter.
- **If joining does not work:** a few pairs of internet connections cannot reach each other directly: one of the
  two is behind a router or provider that picks another port at random for every destination, and the other one's
  router lets in only the port it has called itself, as many do; or two homes share one address of the same
  provider; or a network lets no UDP through, as some schools, offices and phone hotspots do. The game says so after
  half a minute; nothing is relayed through a server. A VPN on either PC is a common cause: switch it off and try
  again.
- On one home network (two PCs on the same router) the code works too; **Address** joins by the other PC's
  address without a code.

The game asks a small meeting point on the internet for the invite code, and the friend's game looks the code up
there to find the host; public address servers (Google's and Cloudflare's) tell each game its own internet
address. Only the two addresses and the code pass through them; the game itself goes straight from PC to PC.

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
