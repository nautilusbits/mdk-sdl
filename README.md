# MDK in C++

![Version: 2.1.0](https://img.shields.io/badge/version-2.1.0-brightgreen)
[![Release](https://img.shields.io/github/v/release/nautilusbits/mdk-sdl?include_prereleases)](https://github.com/nautilusbits/mdk-sdl/releases)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599c?logo=cplusplus&logoColor=white)
![SDL3](https://img.shields.io/badge/SDL-3-blue)

![Level 3 in the enhanced look with the HD textures mod](docs/media/gameplay.gif)

A port of [MDK](https://en.wikipedia.org/wiki/MDK_(video_game)) (Shiny Entertainment, 1997) to
C++20, drawn by RetroEng on [SDL3](https://libsdl.org/). It's the successor of the Godot port
[mdk-godot](https://github.com/nautilusbits/mdk-godot) and reuses its reverse engineering of the
original game's data files and executable (`MDKD3D.EXE`). Instead of Godot's renderer and physics
it renders and collides like the original: Kurt moves through the arenas' BSP trees with the
original's box sweeps.

Version 2.0.0 is a rewrite of the C# 1.x in C++, file by file, same behaviour: no garbage
collector, a smaller program, faster loading.

> [!IMPORTANT]
> **You need the original game to play.** This port contains no data from MDK: no levels,
> textures, models, sounds, music or videos. It reads them at run time from your own installed
> copy of the original game (available for example on GOG). Without the original game data the
> port won't run.

## Features

- **Stereo 3D (optional)**: side by side (half and full), crossview, row-interlaced, interlaced-reversed, top and
  bottom and reversed top and bottom, with real eye separation and convergence
  ([below](#stereo-3d)).
- **VR viewer (optional)**: a phone in a Cardboard-like viewer, lens corrected, the view turned
  by head tracking (gyroscope); also on the desktop with PC VR / 3D glasses (full side by side).
- **Gamepads**: Xbox, PlayStation, Switch and Bluetooth pads, on the desktop and Android, buttons
  rebindable ([Options](#options)).
- **The whole game**: every level, the fall before it and the stream after it, rides, menus,
  briefings, statistics, saves, the end movies. Plays like the original (its BSP collisions,
  scripts and sound laws, reverse engineered).
- **HD textures (optional)**: Options, Mods, "Make HD textures" upscales the game's textures and HUD 2x
  with the AI upscaler [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN), locally on your GPU,
  from your copy of the game, into a mod (Options, Mods switches it). Nothing upscaled is
  distributed. [Details](#hd-textures).
- **Modding**: replace textures, the HUD and menus' images, fonts and models (glTF) in the
  enhanced look, from mod folders or zips; `--export-assets` writes the originals to start from. [docs/modding.md](docs/modding.md).
- **Enhanced look (optional)**: filtered textures, each level lit from its sky (sun and shadows
  outdoors), dynamic lights of muzzle flashes, explosions and fires, ambient occlusion, glow,
  heat haze, anti-aliasing. The original look stays pixel-exact.
- **Windows, Linux, macOS, Android and Steam Deck** (touch controls on Android, [notes](#android);
  [Steam Deck](#steam-deck)).
- **Photo mode** (pause menu): the level stands still, a free camera flies around it without the
  HUD, photos are saved as PNG ([keys](#options)).
- **Gamepad vibration**: shots, wounds, explosions, landings.
- Quick save and load (F2, F9), a developer console and overlay, cheats.

[Downloads](https://github.com/nautilusbits/mdk-sdl/releases): `mdk-win-x64.zip`, `mdk-linux-x64.tar.gz`,
`mdk-linux-arm64.tar.gz` (Raspberry Pi 5, ARM handhelds), `mdk-osx-arm64.zip`, `mdk-osx-x64.zip`,
`mdk-android.apk`. They need the original game's data (GOG, Steam or CD; [below](#running)).

## Stereo 3D

Contributed by [agrofubris](https://github.com/agrofubris) ([#2](https://github.com/nautilusbits/mdk-sdl/pull/2)).

A stereo renderer draws each frame twice, once through each eye's camera, and composites for the
display. The eyes are parallel; their images meet at the **convergence** distance (0 parallax
there), nearer things come out of the screen and the sky stays at infinity (its panorama uses the
eye's own frustum, so it keeps the full eye separation's disparity).

- **Modes**
  - `sbs` — half side by side: the left eye in the left half, squeezed (3D TVs stretch it back).
  - `sbsfull` — full side by side: each half with its own aspect, seen as it is (phone VR
    viewers, PC 3D glasses).
  - `crossview` — full side by side with the halves exchanged, for crossed free viewing.
  - `int` — row-interlaced: even rows the left eye (row-interleaved/passive 3D displays and
    shutter glasses).
  - `intr` — row-interlaced the other way: even rows the right eye (displays whose rows start
    with the other eye).
  - `tab` — top and bottom (over-under): the left eye in the top half.
  - `tabr` — top and bottom with the halves exchanged: the right eye in the top half.
  - `vr` — a phone in a VR viewer (Cardboard-like): full side by side, each half bent against the
    lens, the HUD and the menus kept to the middle, no touch controls (play with a gamepad).
- **Options, 3D Stereo** (main menu and pause menu): Mode, Separation (the eyes' distance apart,
  in the game's units) and Convergence (the distance their images meet at; at the most, `far`:
  parallel rays, meeting at infinity). Left/Right change them and, held, keep stepping; the
  settings apply at once and are saved (`settings.cfg`: `stereo`, `stereo_separation`,
  `stereo_convergence`). Head tracking (`head_tracking`): the phone's gyroscope turns the view
  as the mouse does.
- **Console**: `stereo off|sbs|sbsfull|crossview|int|intr|tab|tabr|vr [separation] [convergence]` (saved).
- **Command line** (tests, not saved): `--stereo=off|sbs|sbsfull|crossview|int|intr|tab|tabr|vr`,
  `--stereo-separation=0.25`, `--stereo-convergence=10`.

Notes: the scene is rasterized twice, so stereo costs more GPU time (fine on a discrete GPU even
with the enhanced look and the HD textures). Row-interlacing is drawn 1:1 with the window: keep
the window at the display's native resolution (and 100% scaling) on a row-interleaved display.
The menus, the HUD and the videos are drawn whole in both eyes (zero parallax), so they stay
readable.

## Screenshots

Original | enhanced | enhanced with the HD textures mod (click for full size).

![Level 3, the canyon](docs/media/level3-canyon.jpg)
![Level 4, the snow](docs/media/level4-snow.jpg)
![Level 7, outdoors](docs/media/level7-outdoor.jpg)
![Level 3, inside](docs/media/level3-interior.jpg)
![Level 6, a corridor](docs/media/level6-interior.jpg)
![Sniper mode's screen at 1:1: the HD textures mod upscales the HUD too](docs/media/level7-sniper-hud.jpg)


## Status

**2.1.0.** The whole game can be played through, as in 1.x (playtested level by level); please
report bugs (with the console's `pos` output). Every level, the fall before it and the stream
after it, the rides, menus, briefings, statistics, saves and the end movies; the enhanced look,
HD textures, mods, stereo 3D and the three levels of the 1996 beta demo
([below](#the-1996-beta-demo)). The [Godot port](https://github.com/nautilusbits/mdk-godot) is no
longer developed.

## Progress

| Area | Done |
| --- | --- |
| Data formats: levels, textures, models, sprites, sounds, fonts, scripts, videos | ██████████ 100% |
| Rendering: arenas, glass, sky, mirrors, Kurt's sprite, effects | ██████████ 100% |
| Enhanced look: filtering, mipmaps, sky light and shadows, point lights, occlusion, glow, HD textures; anti-aliasing | ██████████ 100% |
| Collisions: the original's BSP | ██████████ 100% |
| Kurt: walking, turning, jumping, chute, ledges, slides, camera, damage, death | ██████████ 100% |
| Sound mixer (the original's laws) and music | ██████████ 100% |
| Script VM, aliens, objects, doors, effects, fans | ██████████ 100% |
| Weapons, items, sniper mode | ██████████ 100% |
| HUD (health, inventory, messages, health bar) | ██████████ 100% |
| Menus, saves, level flow | ██████████ 100% |
| The fall and the stream between levels, rides | ██████████ 100% |
| Videos: the menu's FLC and slideshow, the end movies | ██████████ 100% |
| Dev tools: console, F3 FPS line, debug overlay, cheats, quick save/load | ██████████ 100% |
| Mods: textures, 2D images, fonts, models (glTF), export | ██████████ 100% |
| Playtesting and bug fixing (every level played through) | ██████████ 100% |
| Android: APK, data import, touch controls (controls to tune) | █████████░ 95% |
| **Overall** | **about 99%** |

How it's built: [docs/architecture.md](docs/architecture.md). How the original works:
[docs/original-engine.md](docs/original-engine.md) (engine, script VM) and
[docs/formats.md](docs/formats.md) (data files).

## Running

One executable per platform, `mdk-sdl.exe` (Windows) or `mdk-sdl`, with the engine and SDL3 linked in:

| Platform | Needs |
| --- | --- |
| Windows | x64 |
| Linux | x64 or ARM64, glibc 2.34+ (Ubuntu 22.04, Debian 12, Steam Deck) |
| macOS | 13.3+, Apple silicon or Intel |
| Android | 8+ (API 26), 64-bit, Vulkan ([below](#android)) |

Put the program (or its folder) inside the MDK installation folder (for example
`C:\GOG Games\MDK\mdk-sdl`), install MDK in the default GOG or Steam location, or set the
`MDK_DATA_DIR` environment variable, or name the folder in a file `mdk_paths.cfg` next to the
program:

```
[paths]
mdk="C:/GOG Games/MDK"
beta="C:/Games/MDK (1996-08-06) (beta demo)"
```

On Linux and macOS copy the installed game's folder (from
Windows, Wine or the GOG installer); file names match whatever their case. macOS keeps a downloaded
program in quarantine: `xattr -d com.apple.quarantine mdk-sdl`.

### Steam Deck

The Linux build, with the Deck's controls as a gamepad ([Options](#options)); not tested on a
Deck yet. In desktop mode:

1. Extract `mdk-linux-x64.tar.gz` into a folder, e.g. `~/Games/mdk-sdl`.
2. Point it at the game: put the folder inside the MDK installation, or write its path into
   `mdk_paths.cfg` next to `mdk-sdl` (MDK from Steam, installed through Proton:
   `~/.local/share/Steam/steamapps/common/MDK`).
3. Steam, "Add a Non-Steam Game", choose `mdk-sdl`; in its controller settings pick the "Gamepad"
   layout (not "Keyboard and mouse").

Then it starts from game mode too.

```
mdk-sdl.exe
```

- No option: the splash, then the main menu.
- `--level=N`: play level N (3 to 8) at once, without the menu (the game plays them in the order
  7, 6, 3, 4, 8, 5); 961, 963 and 966 are the 1996 demo's.
- `--menu`: the main menu without the splash (`--splash` with it); `--options`, `--controls`,
  `--gamepad`, `--beta-levels` open those pages.
- `--stats=N`: the screens after level N (`--phase=1-4` starts at a page: 1 the Score-O-matic, 2
  the intermission, 3 the briefing, 4 the debriefing; `--counts=shots,hits,sniper,sniper
  hits,kills,enemies,heads`, `--towns=bits`); `--briefing=N` its briefing alone; `--end` the end
  movies.
- `--fall=N`: the fall before level N, then the level (`--profile` prints it every second,
  `--walk=seconds` holds "forward" from `--delay=seconds` of fall).
- `--stream=N`: the stream after level N (`--health=N` Kurt's health; its tube is always the same
  one, for tests).
- `--load=NAME`: load a saved game (a full save prints its hash); `--save=NAME`: save the first
  level when it starts; `--snapshot=NAME`: a full save (as F2) at the screenshot, its hash printed
  (tests).
- `--at=x,y,z[,yaw]`: where Kurt starts (MDK coordinates).
- `--fly`: start with the flying camera, at `--at` if given.
- `--mute`: no sound.
- Once the game runs, its output goes to `mdk.log` in the user folder, not to the terminal it was
  started from; redirect it (`mdk | cat`) to see it as it comes.
- `--enhanced`, `--original`: the enhanced or the original look instead of the settings' (not
  saved).
- `--upscale-textures[=3,7]`: make the enhanced look's HD textures, then quit ([below](#hd-textures)).
- `--export-assets=dir`: write the game's textures, 2D images (PNG) and models (glTF .glb) into
  `dir` for modding, then quit ([docs/modding.md](docs/modding.md)).
- `--mod=a,b`: only these mods (folders or zips of `mods/`, by name) for this run (not saved).
- `--bloodyes`, `--nobloodno`: gore on or off instead of the settings' (not saved; the original's
  `-bloodyes`, `-nobloodno`).
- `--gpu=d3d12|vulkan|metal|auto`: the GPU backend instead of the settings' (not saved).
- Tests: `--screenshot=file.bmp` (after `--wait=seconds` of game time, then quit),
  `--walk=seconds`, `--delay=seconds` (held keys start later), `--jump[=seconds]`, `--jump-delay=seconds`, `--strafe` (walk to the right), `--turbo`, `--fire`, `--give=SW_HBOMB,...` (pickups to start with), `--use`
  (uses the item after 1 second), `--profile` (prints the objects of Kurt's arena every second),
  `--trace` (prints Kurt, the camera and what carries him every frame),
  `--sniper[=zoom[,pitch]]` (sniper mode once Kurt stands), `--zoom=seconds` (zooms in),
  `--sniper-fire` (one sniper round), `--strike[=dive]` (Bones' full-screen strike), `--die` (Kurt
  dies after 1 second), `--event=N` (a `special_event` after 1 second: 1 ends the level). After
  `--delay`: `--teleport=ARENA,x,y,z`, `--kill=TYPE` (kills the first object of that type),
  `--ride=TYPE` (Kurt on that walker), `--bomber[=drop]` (level 7: calls the `XE`, boards it, and
  with `drop` drops a bomb once unlocked), `--beta-teleport=N` (the 1996 demo's teleport N),
  `--roll=left|right` (holds a roll of the demo's levels). `--console="pos;god"` opens the
  console and runs those commands, on any first screen (`--menu --console="map 6"`). With
  `--screenshot` but without `--level`, the screen shown after `--wait` seconds (menu,
  statistics...) is saved. `--soak[=seed]`: random but seeded keys on every screen (menu keys
  too when it starts in the menus), 0.1 s a frame; in a level Kurt is healed and problems print
  as `Soak problem` (`--tour`: every arena in turn during `--wait`, doors shut before each teleport).
  `--press=QuickSave@1,Menu.Accept@1.5`: presses game keys, or menu keys after `Menu.`, once at
  those times. `--frames=dir,count[,every]`: after `--wait`, saves every Nth frame of a level or
  of the fall (4: 15 a second) as `frame000.bmp`..., then quits (the animation above). `--fps=N`:
  test frames a second instead of 60; above 60 they are drawn between the steps (240: 4 a step). For videos:
  `--size=2560x1440` sets the hidden frame's size (1280x960 by default), `--record-audio=file.wav`
  saves the sound from the start (with `--mute`, in step with the frames).

Settings (the options below, the mods' switches) and saved games
are kept next to the executable (`settings.cfg`, `saves/*.sav`; `MDK_USER_DIR` overrides the
folder). If that folder can't be written (Program Files, a protected Steam or GOG folder), they go to
`%APPDATA%\mdk-sdl` (Linux `~/.local/share/mdk-sdl`), mods too. The first run copies them from where older builds kept them (`%LOCALAPPDATA%/mdk-sdl`). `LASTGAME` (written when Kurt dies) is deleted at start, as in the original.

### Options

From the main menu or the pause menu; a page per kind, each change applied and saved at once
(`settings.cfg`), Esc goes up a page.

- **Display**: display mode (windowed, fullscreen on the desktop, exclusive fullscreen in a mode of
  the display's own), resolution (window sizes that fit the display; the display's modes, each
  at its highest refresh rate), render scale (50-200 % of the window's size: faster or
  supersampled; the HUD too), VSync (on; off: may tear; adaptive: SDL_GPU's mailbox, no tearing,
  the newest frame shown; falls back to what the display supports), frame limit (60, 120, 144 a
  second with VSync off or adaptive) and GPU backend (Auto, Direct3D 12 or Vulkan on Windows,
  Vulkan on Linux, Metal on macOS; after a restart; a backend that fails falls back to Auto).
  Gamma (0.5-2: above 1 brighter, the HUD and menus too). Android has render scale, VSync,
  frame limit and gamma (always fullscreen, Vulkan).
- **Graphics**: the original or the enhanced look, anti-aliasing, gore; Enhanced effects: shadows,
  dynamic lights (shots, explosions, fires), relief of HD textures, ambient occlusion, heat haze
  (on Android relief, occlusion and haze start off).
  "Compress mod textures" (from the next level load: about a quarter of the graphics memory they take
  otherwise) and "Clear texture cache".
- **3D Stereo**: the stereo layout, the eyes' separation and convergence ([above](#stereo-3d)).
- **Audio**: master, music and effects volumes, the music filter.
- **Keyboard & mouse**: mouse sensitivity and inversion, key bindings.
- **Gamepad**: look sensitivity and inversion, vibration (off, 25-100 %), button bindings (Start stays pause; a key cancels).
- **Touch** (a touch screen only): the touch controls: Auto (hidden while a gamepad, keyboard or mouse plays; a
  touch brings them back), Off or On; look sensitivity; their opacity; "Edit touch layout": drag a control to
  move it, its corner handle or - / + to resize it (overlaps show red, Done keeps them), Reset,
  Done or Cancel (asking first when something changed); the tools move away from a dragged control.
- **Game**: difficulty.
- **Mods**: the mods found, ticked when on, "Make HD textures" (desktop), "Import from folder" (Android).
  A mod found for the first time switches to the enhanced look, the only one that shows it.

Gamepads (Xbox, PlayStation, Switch, Android Bluetooth pads), by default: left stick walks, right
stick looks, RT fires, LT toggles sniper mode, A jumps, B runs (turbo), L3 always runs, X uses the item, Y / RB /
d-pad right the next item, LB / d-pad left the previous one, d-pad up and down zoom, Start
pauses. In the menus: d-pad or left stick, A accepts, B or Start goes back.

At start the log (and the console) names the build, the GPU and its backend, the display and the
frame (sizes, formats, MSAA, present mode; again when they change) and the look; the console's
`debug 1` shows them too:

```
GPU: NVIDIA GeForce RTX 3060 (Vulkan via SDL_GPU), driver 616.56.0.0
Look: Enhanced, mods: hd-textures
Display: 3440x1440 @ 144 Hz, window 1280x960 (windowed), render target 1280x960, swapchain B8G8R8A8_UNORM (8 bits per channel, SDR), depth D32_FLOAT, MSAA 4x, present mode VSYNC
```

Controls: W/S or Up/Down to run, A/D to strafe, the mouse or Left/Right to turn, Space to jump
(hold it while falling to open the chute; running into a ledge while falling grabs it), Shift for turbo (Caps Lock keeps it on while locked; another "always run" key toggles it), Ctrl or the left mouse button to fire,
Enter or E to use the item, Tab, [ ] or the mouse wheel to select it (or 1-5), the right mouse button for sniper mode
(the mouse wheel or PageUp/PageDown zoom, Tab or [ ] select the ammo), F1 for the flying camera (E/Q to go up and
down), F2 for a quick save (the original's full save: the name is asked, the level's number
offered), F9 for a quick load (this session's last F2 save, else the newest save; "Nothing to
load" if none), F3 for the FPS line, the key left of 1 for the console, F12 for a screenshot, Esc for the pause menu (resume, quick save, quick load (greyed out with no save), options, photo mode, main menu, quit; it names the quick keys). Saving
and loading show "Game saved", "Game loaded" or "Can't save now" (sniper mode, rides) on the HUD;
outside a level the quick keys do nothing. The bindings
can be changed in Options, Controls (to any key, mouse button or wheel direction). In the menus: the arrows or the mouse, Enter or a click, Esc
back; the mouse cursor is the original's arrow. Typing `TOOSCARYFORME` in a level turns gore on or
off for the session, `SEETHEWHOLEGAME` the main menu's debug keys (3-8 start that level, F the fall before LEVEL8,
S the stream after LEVEL7, D the statistics with random counts).

Photo mode: the walking keys and the mouse (or the sticks) fly, E and Q (RB and LB) rise and sink, the wheel
or the zoom keys zoom, "fire" or F12 saves a PNG into the user folder's `photos`, "sniper mode" hides Kurt (his
pictures only show his back), Esc (B) returns to the game. The fall between levels has no photo mode.

### HD textures

The enhanced look can draw the textures upscaled 2x by an AI upscaler, made once on your computer
from your copy of the game: Options, Mods, "Make HD textures" (a progress page; leaving it cancels), or
`mdk-sdl --upscale-textures` (all levels; `=3,7` only those; `--hd-model=general|anime`,
`--hd-scale=2|4`). They are a mod, `mods/hd-textures/` ([docs/modding.md](docs/modding.md)):
Options, Mods, "HD textures (Real-ESRGAN)" switches them, from the next level on (enhanced look
only; the original look is unchanged). Other mods override them.

- Downloaded once into `tools/realesrgan/` next to the program: the portable
  [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) release v0.2.5.0
  (`realesrgan-ncnn-vulkan-20220424-<windows|ubuntu|macos>.zip`, about 45 MB, from GitHub;
  through WinHTTP on Windows, libcurl on Linux and macOS), its SHA-256 checked. If the release moves, set its archive and checksum in `settings.cfg`:
  `upscaler_url=` (https, file URL or local path) and `upscaler_sha256=`; empty means the
  default. The game asks before it runs another one; on the command line `--custom-upscaler` allows it.
  A new checksum installs it again. Real-ESRGAN and its models: BSD 3-Clause
  (Xintao Wang); the ncnn-Vulkan executable: MIT; ncnn: BSD 3-Clause (Tencent).
- Needs a Vulkan GPU (integrated ones work, slower). There is no CPU fallback: it would take hours.
- Made: `mods/hd-textures/textures/LEVELn/<NAME>@<key>.png` (2D images in `images/`), `mod.txt`
  and `manifest.txt` next to the program. Each image is the texture as an arena's palette shows
  it, its key a hash of that (size, indices, colours): a changed or other game file never gets a
  stale image. Run again, it keeps what is still current and makes the rest. An older build's
  `textures-hd/` is moved into the mod at start or when they're made.
- Upscaled: arenas, corridors, the objects' models (each texture once per distinct palette),
  Kurt's sprite in the levels (407 frames, shared by all levels: 50 s, 27 MB on disk), and the 2D
  images: the HUD, sniper mode's screen, the bomber's sight, the falls' HUD, the main menu's and
  the loading screens' pictures (drawn at the window's resolution). Kept original: the fonts
  (upscaled, they blur; a mod can replace them), the sky, effects' sprites, the statistics, the
  fall's and the stream's 3D views; a texture a sniper round marks with a bullet hole goes back to
  the original.
- Cut-outs keep hard edges: the upscaler gets the colour only (clear texels filled with their
  neighbours' colour, the frame wrapped around by 8 texels so tiling textures stay seamless); the
  alpha is the original's, upscaled bilinear and cut at half cover. Kurt's frames keep that alpha
  soft: the shader cuts their outline at half cover as smoothly as the original's.
- Cost (default: x4plus, 2x): all six levels in about 4 minutes on an RTX 3060 (the anime
  model: seconds), 243 MB on disk; a level's upscaled textures take 4 times the GPU memory
  (LEVEL3: 40 MB to 160 MB; 195 MB with Kurt, sprites and effects); 4x would be 16 times (about
  640 MB for LEVEL3), too much for smaller GPUs. Loading a level takes about a second longer.
- x4plus sharpens edges, cracks and painted shapes, but smooths fine grain away (lava, noisy
  floors); animevideov3 keeps more grain, with more ringing. Judge for yourself.
- Nothing from the game is in this repository or its releases: the images stay on your computer.
- Not made on Android (the upscaler is desktop-only): make them on a PC and copy `mods`
  into the phone's MDK folder ([below](#android)).

### Console and debug overlay

On every screen (menus, briefing, statistics, videos, loading, the fall, the stream, a level),
F3 (or the console's `fps`, or Options > Game > Show FPS) shows one line at the top right, of the
last second's frames: `60 FPS  16.7 ms  120 draws  4500 triangles  80.0 MB GPU` (the GPU's textures
and meshes).

The console's `debug` shows the debug overlay in its place, each level adding to the one before:

- `debug 1`: a table, made 4 times a second, its values in fixed columns: frames, the time of the
  game's and RetroEng's zones (`ms`: averaged, `x`: runs in the last frame, so 0 between two ticks; `*`: on another thread; "GPU wait" is part of Render: with vsync it includes
  waiting for the display), memory, draws and triangles by pass (HUD: the overlay too), the display, then the screen's own
  lines: a menu's name; the fall's time, Kurt's height, health and pickups; the stream's segment, speed
  and health; in a level the arenas, the objects, the enemies alive and killed, Kurt's position, yaw,
  state and health.
- `debug 2`: and graphs of the frame rate, the worst frame, the GPU wait, draws and triangles.
- `debug 3`: and labels at the 8 nearest enemies ahead (triangles, draws, health, distance in the game's units, movement, animation and its frame),
  with lines where they look (blue) and go (red), also through walls. No labels in stereo.

The key left of 1 (`` ` ``, `;` on a Slovak keyboard) opens the console: the game's
output above a command line (Tab completes a command or its argument, Up/Down the history, PageUp/PageDown
scroll, Esc closes). The screen runs on, without the keys. Outside a level `tp`, `pos`, `give`,
`health`, `kill` and `save` answer "Not in a level"; `god`, `noclip` and `onehit` hold from the next level;
`map` starts a level from the menus.

| Command | |
| --- | --- |
| `map <level> [arena]` | play a level, from a floor of that arena |
| `teleport`, `tp <x y z \| arena [x y z]>` | move Kurt (`tp HMO_4`, `tp 1 2 3`, `tp HMO_4,1,2,3`) |
| `pos` | where Kurt is, as `--level`, `--at`, `--teleport` and `--console` options |
| `noclip`, `god` | fly through everything (Space up, Q down); no damage |
| `onehit` | Enemies die in one hit (guns, sniper rounds, blasts, items, air strike); puzzle objects (LEVEL8's forklift and XEARTH), scenery and shatterable walls take normal damage |
| `give all`, `give <SW_...>` | pickups (`give SW_HBOMB`) |
| `health <n>`, `kill` | Kurt's health; kill the enemies of his arena |
| `save <slot>`, `load <slot>` | a full save (as F2), a saved game |
| `effects [shadows off\|sun\|all]`, `effects [lights\|relief\|occlusion\|haze on\|off]` | the enhanced look's effects (saved; the relief switched on reloads the level) |
| `difficulty [easy\|normal\|hard]`, `look [original\|enhanced]`, `aa [off\|2x\|4x]` | settings (saved; the look reloads the level) |
| `timescale [x]` | game time faster or slower (above 0, to 10) |
| `mods` | the mods (on/off, priority); in a level, the images and models they replaced |
| `vsync [on\|off\|adaptive]`, `fpslimit [off\|60\|120\|144]`, `scale [auto\|50\|100\|150\|200]`, `gamma [x]`, `volume [master\|music\|effects] [0-100]` | settings (saved); alone: the value now |
| `quality [full\|mobile]` | the enhanced look's shadows and occlusion (this session) |
| `style [normal\|ascii\|engraving] [source\|green\|amber]` | the scene as text or as an engraving, by RetroEng; a colour for `ascii`; this session only |
| `screenshot [file.bmp]` | closes the console and saves the picture |
| `stats`, `version` | the last second's frames, draws and memory; the build and the GPU |
| `bind <key> ["command; command"]`, `unbind <key>`, `unbindall`, `bindlist` | keys and mouse buttons that run commands in a level (saved): `bind f5 "god; noclip"`, `bind "left mouse" pos`; the key's game action stays |
| `debug [0\|1\|2\|3\|on\|off]` | the debug overlay (above): 1 (`on`) the table, 2 and graphs, 3 and labels at the enemies; alone: off, or the last one shown |
| `view [normal, flat, wireframe, unlit]` | RetroEng's debug views of the scene, also together (`view normal wireframe` or `view normal\|wireframe`: edges over the lit scene); this session only |
| `renderer`, `render [normal\|ascii\|engraving] [colour]`, `renderer view [...]` | `style` and `view` in one, as in SkyNET (`renderer view flat\|wireframe`); alone: both now |
| `fps [on\|off]`, `help [command]`, `echo <text>`, `clear`, `quit` (`exit`) | the FPS line (saved), the commands or one of them, print, clear the log, quit |

### The 1996 beta demo

`MDKDEMO.EXE` of 6 August 1996, a non-interactive DOS demo, has three levels in earlier versions of
the game's formats: the city (961), `HMO_1` (963) and `OLYM_1` (966). The port plays them (see the
Godot port's [docs/beta96.md](https://github.com/nautilusbits/mdk-godot/blob/main/docs/beta96.md)). It
isn't part of the port: you need your own unpacked copy, besides the retail game (menus, fonts and
sprites come from it). Tell the port where it is (the folder with `TRAVERSE` and `MDKDEMO.EXE`):
`beta` in `mdk_paths.cfg` (above), the `MDK_BETA_DIR` environment variable, or a folder `BETA96` or
`MDK (1996-08-06) (beta demo)` in or next to the game's folder or the program's. The main menu then
has a "Beta Levels" page; `--level=961` starts one at once (no briefing, fall or stream). They show
the demo's Kurt and health display; Kurt dies as in the retail game, and no "Continue" is saved.
Their own keys: Z and C roll left and right, T or Alt with a digit takes the demo's teleports (the
city needs T + 4 to reach the top of `ARENA_4`); the sniper key puts the helmet on first.

### Android

`mdk-android.apk` (a release's) runs on 64-bit Android 8+ phones (API 26) with a Vulkan
1.0+ GPU (arm64; x64 for emulators); depth clamping and clip distances, which some (Mali-G52)
lack, aren't needed. Install it by allowing installs from unknown sources. The game files
aren't in it: copy your MDK folder (the one with `TRAVERSE`, `MISC`, `FALL3D`, `STREAM`) to the
phone, e.g. into `MDK` on the internal storage. On first start the app asks for All files
access: allowed, you pick that folder (Android's folder picker) and the game plays from it in
place, its settings, saves, mods and `mdk.log` there; if the folder goes or the access is
switched off, the app says so and asks again. Declined (or a store build, `-PstoreBuild=true`),
it copies the folder's game files (about 170 MB) into its own folder,
`Android/data/io.github.nemo22.mdk/files/mdk`, once (`Download` itself can't be picked, a folder
in it can); settings and saves live next to it, in `files`. An app that copied before keeps its
copy; Options, Mods, "Import from folder" can switch it to the folder in place (settings and
saves copied there, from the next start).

Mods and HD textures: make them on a PC ([above](#hd-textures)), copy the `mods` folder (next to
`mdk-sdl.exe`) into the phone's MDK folder; played in place, they're there; copied, Options,
Mods, "Import from folder" and pick it again: new or changed files are copied, `mods` too (an
older `textures-hd` becomes the HD textures mod).
Options, Mods then switches them (enhanced look).

Touch controls in play: the left part of the screen is a stick where the finger lands (walk,
strafe; far pushes run), dragging elsewhere looks around, buttons on the right fire, jump, use
the item, pick the next item, toggle sniper mode and zoom (+ / -), and pause (top right); dragging
the fire button aims while it fires; all of them, and the stick's zone, can be moved and resized. Menus
take taps; Android's back button is Esc. A keyboard works as on the desktop.

Not yet: typing save names (no on-screen keyboard), the console. Tested on the
Android emulator and one phone.

A release APK is signed with the release key when it's set ([Building](#android-apk)); updating
over an APK signed with another key needs the old one uninstalled first (that deletes its copy of
the game files and the saves, not a folder played in place; the first start asks again).

## Building

The game is drawn by RetroEng, a private engine: **the game builds only with its SDK**
(`MDK_RETROENG_SDK`, unpacked; SDL3 is inside). Without it `./build.sh` builds the core and formats
layers and their tests.

CMake 3.22+ and Ninja, a C++20 compiler (`RETROENG_ZIG`: the zig the SDK's toolchain uses), and the
shader tools: `dxc` (DXIL, SPIR-V) and, for macOS, `spirv-cross` (MSL), CMake's `DXC` and
`SPIRV_CROSS`:

| Platform | Compiler | GPU API | Shaders |
| --- | --- | --- | --- |
| `win-x64` | the SDK's zig toolchain | Direct3D 12, Vulkan | DXIL, SPIR-V |
| `linux-x64` | the SDK's zig toolchain (glibc 2.28 baseline) | Vulkan | SPIR-V |
| `osx-arm64`, `osx-x64` | Apple's clang (`MDK_NATIVE=1`), untested | Metal | MSL, SPIR-V |

The tools' folders are set in `build.sh`; `CMAKE`, `NINJA` and `MDK_CMAKE_ARGS` (`-DDXC=...`)
override them. Without the SDK the toolchains in `cmake/toolchains/` are used (`MINGW`, `ZIG`).

```
export MDK_RETROENG_SDK=<unpacked SDK of the platform>
./build.sh linux-x64 [targets...]    # output in build/<platform>
build/linux-x64/mdk-sdl --level=3
tools/publish.sh linux-x64            # its release archive into build/publish/
```

Targets: `mdk` (the game, `mdk-sdl`), the layers `mdk_core`, `mdk_formats`, `mdk_engine`,
`mdk_game`, and the tests `mdk_core_tests`, `mdk_formats_tests`, `mdk_game_tests`.
`BUILD_TYPE=Debug` and `MDK_BUILD_DIR` change the configuration and the folder. Release builds
are stripped. `tools/publish.sh` packs the program, RetroEng's licence and notices, and `icon.png`
beside it on Linux and macOS, and copies the release APK built in `android/` as `mdk-android.apk` (never a bench or
debug one; `ANDROID_HOME` for its check).

The shaders (`shaders/retroeng/*.hlsl`) and the icon (`assets/icon.png`) are embedded in the program;
`assets/icon.ico` is the Windows executable's (`src/app/mdk.rc`).

### Android APK

The Gradle project in `android/` (AGP 8.13, JDK 17, Android SDK platform 36, NDK 27.0.12077973,
CMake 3.22.1) builds the root `CMakeLists.txt` into `libmain.so` (the game, RetroEng and
SDL) for one ABI, that of the SDK, with SDL's Java activity from the SDK's jar:

```
cd android
./gradlew assembleStandardRelease -PretroengSdk=<unpacked android-arm64 SDK>
                                     # app/build/outputs/apk/standard/release/
```

The release APK is signed when `ANDROID_KEYSTORE_FILE` (the keystore's path),
`ANDROID_KEYSTORE_PASS` and `ANDROID_KEY_ALIAS` (default `mdk`) are set, unsigned otherwise;
`assembleStandardDebug` gives one signed with the debug key. `-PstoreBuild=true`: the store build
(the `store` flavour, no All files access). `-Pabi=x86_64` with that ABI's SDK: for the
emulator. `-PcmakeVersion=`: another CMake of the Android SDK.

## Tests

Unit tests (doctest): `mdk_core_tests`, `mdk_formats_tests`, `mdk_game_tests` (sources in
`tests/core`, `tests/formats`, `tests/game`, `tests/shared`). Those that read the game's files are
skipped without them:

```
./build.sh linux-x64 mdk mdk_core_tests mdk_formats_tests mdk_game_tests
build/linux-x64/mdk_core_tests
build/linux-x64/mdk_formats_tests
MDK_DATA_DIR=/path/to/MDK build/linux-x64/mdk_game_tests
```

Integration scripts, `tests/*_test.sh`, run the game hidden (`MDK=build/linux-x64/mdk-sdl` by
default) and need the game data:

```
sh tests/screenshot_test.sh
sh tests/kurt_test.sh
sh tests/soak_test.sh short
...
```

`tests/soak_test.sh` (about 3 minutes with `short`) plays every level, arena, fall, stream and
menu with random keys and reports crashes, hangs and `Soak problem` lines.
`MDK_REFERENCE=<another build's mdk-sdl> sh tests/enhanced_test.sh` also checks that the original
look is that build's, pixel for pixel; `MDK_HD_DIR=<a user folder with mods/hd-textures/>` that HD
textures change the enhanced look and not the original. The upscaler itself isn't run by the tests
(it needs the game's files and a GPU). `tests/beta_test.sh` and the demo's unit test are skipped
without the 1996 demo. `tests/alloc_test.sh` plays levels hidden with `--perf[=warmup seconds]`
(each frame waits for the GPU; the frames' average times by section are printed at the end).
`tools/check_headers.sh` compiles headers alone (missing includes); `tools/imgdiff.py` compares
two screenshots.

## Layout

Each layer uses only the one below it ([docs/architecture.md](docs/architecture.md)):

- `src/core`: the standard library's gaps: text, files, zip, SHA-256, threads, and the C# 1.x's
  semantics the game relies on (rounding, saturating casts, `Random`, dictionary order).
- `src/formats`: MDK's file formats (`scripts/`: the script decoder and opcode table).
- `src/engine`: RetroEng and SDL3 behind a small API: `render/` (`RetroRenderer.cpp`), `audio/`,
  `platform/` (window, input, touch, HTTP), `diagnostics/`,
  `upscale/` (Real-ESRGAN).
- `src/game`: the game: levels, collisions, Kurt, the camera, the sound mixer's laws, scripts,
  the game's flow (`flow/`: screens, settings, saves, the command line), its menus (`menu/`), the
  stream (`stream/`), the fall (`fall/`), `hud/`, `mods/`, `hd_textures/`, `dev_tools/`.
- `src/app`: the desktop program (`Program.cpp`, the Windows resources).
- `src/android`: the Android head (`libmain.so`: SDL_main, the JNI bridge); `android/`: its Gradle
  project and Java (setup activity, SDL's activity, the game files' import, its dialogs).
- `shaders/retroeng/`: the game's own HLSL shaders (sky, mirrors, the far band), compiled to DXIL,
  SPIR-V and MSL at build time; the rest are the engine's.
- `tests/`: unit tests (`core/`, `formats/`, `game/`, `shared/`) and the integration scripts.
- `tools/`: the publish script, test helpers.
- `cmake/`: toolchains, compiler wrappers, the embedding script.
- `third_party/`: astcenc, doctest, libdeflate, miniz, nlohmann/json.
- `docs/`: the architecture and roadmap, the formats, the original engine, modding. More about
  MDK itself (formats, engine, scripts, BSP) is in the
  [Godot port's docs](https://github.com/nautilusbits/mdk-godot/tree/main/docs).

## Legal

This is an unofficial fan project, not affiliated with Shiny Entertainment or the current rights
holders of MDK. MDK and its data are the property of their respective owners.

This repository contains only original code, documentation and tools. It doesn't include or
distribute any data from the game. To run the port you need a legally obtained copy of the
original MDK, whose installed data files the port loads.

## Contributors

- [agrofubris](https://github.com/agrofubris): stereo 3D.
- [Raelgun](https://github.com/Raelgun): bug fixes.

## Licence

Copyright © 2026 Marek Draškaba.

Released under the **MIT License**: see [LICENSE](LICENSE) for the full text. Versions published
before this change stay under the GNU General Public License, version 3.

The licence covers **this port's own code**. It says nothing about the
original game's data, which belongs to its rights holders and is not
distributed here.
