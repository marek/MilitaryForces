<div align="center">

# Military Forces

Vehicle combat in the air, on land and at sea, for up to 256 players.

<img src="docs/media/hero.webp" width="880" alt="A jet flies over a desert battle">

[Download](https://github.com/marek/MilitaryForces/releases) · [Running a server](docs/server.md) · [Settings](docs/settings.md) · [Build](docs/building.md)

</div>

```
A note from the developers

This has been a passion project for a quarter of a century.

A small group of us fell in love with AirQuake, and then with AirQuake 2.
We came together again to build MFQ3, the game now known as Military
Forces. Some of us still keep in touch after all these years, and we
still dream of finishing it.

Thank you everyone for years of fun memories and the
support.

- Marek & Bjoern
```

## About

Play in one of 36 vehicles from three different eras. Or get out on foot and hitch a ride.

<img src="docs/media/battle.webp" width="100%" alt="A patrol boat, a B-17 over a burning building, an A-10 on a runway, a helicopter among missiles">

<img src="docs/media/on-foot.webp" width="100%" alt="A man on foot fires his rifle on a runway">

## What's new in the 25th anniversary edition

### Gameplay

- **Full vehicle combat** in the air, on land and at sea: fighters, bombers, tanks, vehicles, infantry
- **Multiple Gamesets** WW1, WW2 & Modern combat
- **New vehicles:** F-22, YF-23, Su-27, Harrier GR7, Comanche, Mi-24 and Mi-35 Hind, BMP-3 and Fast Attack Vehicle
- **WW2 vehicles** for both teams
- **Stealth** dynamics
- **Soldiers on foot** who can leave a vehicle, fight, and climb into another one.
- **Parachute** when you bail out of a vehicle in the air
- **Vehicle theft.** Take any empty vehicle, including the enemy's. A stolen one keeps its paint, so its old team may not notice until it is too late.
- **Crews.** One player flies or drives while team mates ride along as gunners or passengers.
- **Advanced bots.** Computer players now behave like people: each has its own personality, sets its own goals and decision making.
  - Bots explore the map and learn as they go.
  - Team strategy, organization and defensive / offensive thinking.
  - Adjust their process to their human players
  - Fully support landing to refuel & rearm, supply delivery and passenger pick-up.
  - Take your calls for cover, supplies or a pick-up, and attack or defend when you tell them to.
- **Air defences** around bases
- **Missions and training courses**
- **Mission editor** has been further enhanced.

### Engine

- Rebuilt as one modern C++ program instead of the original collection of separate parts.
- Brought up to date with ioquake3: years of security, stability and performance fixes, plus modern sound, music formats, voice chat, game controllers and in-game downloads.
- Stand-alone: you do not need Quake III Arena to play.
- Runs on Windows, Mac and Linux.
- 64-bit architecture standard. With a dedicated server for hosting games. AVX2 is required (Intel from 2013 on, AMD from 2015 on).

### Graphics

- A modern OpenGL2 renderer. Dropped legacy renderer.
- Proper widescreen support and HUD scaling
- Vehicles, maps and weapons repainted in 4K, with updated models
- New player models
- New pickup items and models
- Real-time lighting and shadows
- New atmospherics and weather: rain, snow, dust and wind
- New shaders, such as heat haze behind engines and reflections on canopies
- New particle effects: explosions, fire, smoke, missile trails, sparks, water spray and rotor dust
- Vehicle tracks on the ground and wakes on the water
- Damaged vehicles wrecks with atmospherics
- Runway and navigation lights

### Sounds

- New engine and vehicle sounds
- Male and female announcers
- Spoken cockpit warnings (English and Russian)
- Speed-of-sound lag for explosions, vehicles and weapons

### UI

- New menus and UI framework
- Clearer loading screens

### Network

- Completely overhauled to carry more players, more vehicles and more detail at once
- Larger client state payload:  Crews, turrets and weapon loads, rotation all tracked/transmitted 
- Improved entity prediction
- Tuned to use significantly less bandwidth on a busy battlefield than vanilla Quake 3

### Physics

- Rigid Body simulations
- Simulated vehicle suspension and ground friction


### Performance

- Collision checks are up to 18x faster on large outdoor maps.

## Credits

Military Forces is built on the Quake III Arena source code released by id Software under the GPL, and on [ioquake3](https://ioquake3.org).
