# LSPDFR: Vita Edition

A standalone police sandbox for the PS Vita: you're a patrol officer in an open city, with GTA 3 style
low-poly graphics and colour grading. Everything here (code, town, models, sounds) is made for this
game; nothing comes from GTA or LSPDFR.

This is the first playable prototype: a town to drive around, traffic, people on the sidewalks,
lights and siren, running plates, traffic stops, pursuits, arrests and callouts from dispatch.
v0.2 adds a day/night cycle (a day lasts 24 minutes, with street lamps, lit windows and headlights
after dark) and weather that changes by itself: clear, cloudy, fog, rain and storms with lightning.
v0.3 adds traffic lights (cars stop at red, keep their distance, honk when stuck and move over for
your siren) and about 30 people nearby who walk, wait at the lights to cross, stop to watch a traffic
stop, run from crashes, and get knocked over if you hit them.

v0.4 adds getting out of the car. On foot you can stop people, have dispatch check their ID, frisk them
and arrest them when there's a reason (a warrant or something illegal). Suspects may run, and you can
chase and tackle them. At a traffic stop you walk up to the driver's door to check their licence, write
a ticket or arrest them. Four new callouts are handled on foot: a shoplifter, a fight, a suspicious
person and a person down. Everyone has a made-up name.

## Play it on your Vita

1. Open **Releases** on the right of this page and download `LSPDFR-Vita.vpk` from the newest one.
2. Copy it to your Vita and install it with VitaShell.
3. Your Vita needs `libshacccg.suprx` in `ur0:data/` (every vitaGL game does). If other 3D homebrew
   like Lights And Sirens Halden 3D already runs, you have it. If not, ShaRKBR33D sets it up.

Every push to `main` builds a new VPK and makes a new release (v0.1, v0.2 ...) when the tests pass.

## Controls

| Button | What it does |
|---|---|
| R / L | gas / brake and reverse |
| Left stick | steer |
| Right stick | look around |
| Circle | emergency lights |
| D-pad up | siren: wail, yelp, off |
| Square | horn; with the lights on, pull over the car ahead |
| Select | run the plate of the car ahead |
| X | give a warning, or arrest a suspect who gave up |
| D-pad down | call for backup |
| D-pad right / left | accept / ignore a callout |
| Triangle | get out of the stopped car, or back in when you're beside it |
| **On foot** | |
| Left stick / R | walk / hold to run |
| X | stop the person in front of you, or let them go; talk to a driver |
| Square | ask dispatch to check their ID (or the driver's licence) |
| Circle | frisk them; at a driver's door, write a ticket |
| D-pad up | arrest (only with a reason: a warrant, something illegal, or a suspect who ran) |
| Start | pause; X there turns the colour grade on and off (the look test), L / R move the clock an hour, D-pad left / right change the weather |

## Sound (ElevenLabs)

The sound effects and the dispatcher's voice were made with ElevenLabs. Put the MP3s in
`sounds/src/` (the list of names is in that folder) and the next build packs them into the game.
Until they're there, the game makes stand-in sounds in code.

## For developers

- `src/` the game (C, OpenGL 1.x through vitaGL), `src/main_vita.c` the Vita entry point
- `tests/headless.c` runs the game on Linux without a window and checks it: `make test`
  (needs `libosmesa6-dev`), screenshots go to `shots/`
- `vita/CMakeLists.txt` the Vita build: `cmake -S vita -B build-vita && cmake --build build-vita`
- `tools/` the icon pictures, the sound converter and a small link fix for the Vita
