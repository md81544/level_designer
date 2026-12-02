# Amaze level file format (JSON), version 2

Levels for amaze are designed with level_designer. This document defines the
file format both programs use.

**This file exists in both repos (amaze and level_designer), as do the code
which reads and writes the format (`levelformat.h` / `levelformat.cpp`) and
its tests (`tests/levelformat_tests.cpp`, `tests/levelformat_test_utils.h`).
The copies must be kept identical:** any change to the format is made to this
document and the code, in both repos, together. (`diff` between the repos
should show no differences in these files.)

## Overview

A level file is a UTF-8 JSON object. For example:

```json
{
  "formatVersion": 2,
  "title": "Rookie Trainer",
  "introduction": "<p>Your first flight.</p><p>Collect the <b>fuel</b>, then head for the exit.</p>",
  "ship": { "x": 706, "y": 904, "rotation": 0 },
  "exit": { "x": 1200, "y": 300 },
  "fuel": [
    { "x": 500, "y": 500 },
    { "x": 650, "y": 820 }
  ],
  "walls": [
    { "points": [[650, 600], [1450, 600], [1450, 1350], [650, 1350]], "closed": true },
    { "points": [[750, 700], [1350, 700]] }
  ],
  "breakables": [
    { "lines": [{ "points": [[1000, 975], [1000, 1050]] }] }
  ],
  "decorations": [
    { "points": [[700, 1300], [1400, 1300]] }
  ],
  "specialObjects": [
    {
      "lines": [
        { "points": [[900, 400], [1000, 400], [1000, 450], [900, 450]], "closed": true }
      ],
      "speedX": 0.3,
      "rangeX": 100,
      "spin": 0.5
    }
  ]
}
```

## Conventions

- **Coordinates** are in arena units. The arena is 2000 × 2000 units, with
  (0, 0) at the top left and y increasing downwards. Coordinates are numbers.
  level_designer only writes integers, but readers must accept any number.
- **Rotations** are in degrees, **anticlockwise as seen on screen**. 0 means
  the item's normal orientation, i.e. the ship pointing up, or text upright.
- **Optional fields** may be left out, and then take the default given below.
  Writers should leave out fields whose value is the default, to keep files
  short.
- **Unknown fields** are ignored by readers. This lets newer files, with fields
  added later, load in older programs.
- **Appearance** (colours, and which text is drawn for the exit and fuel) is
  decided by the game from each item's type, not stored in the file. See
  [Appearance](#appearance-for-reference). Only line thickness can be
  overridden, because a few existing levels use non-standard thicknesses.

## Top level

| Field | Type | Default | Meaning |
|---|---|---|---|
| `formatVersion` | integer | (required) | Always 2 for this version; see [Versions](#versions) |
| `title` | string | `""` | The level's title, shown before it starts (and in the list of levels) |
| `introduction` | string | `""` | Text shown before the level starts, instead of "Get Ready"; see [Introduction](#introduction) |
| `ship` | [Ship](#ship) | at (0, 0), rotation 0 | The ship's starting position |
| `exit` | [Exit](#exit) | none | The exit. A level has at most one. |
| `fuel` | array of [Fuel](#fuel) | `[]` | Fuel to collect |
| `walls` | array of [Polyline](#polyline) | `[]` | Obstructions |
| `softWalls` | array of [Polyline](#polyline) | `[]` | Walls which only damage the ship when hit fast; see [Soft wall](#soft-wall). (Older programs, which don't know about them, ignore them, so a level with them plays without them.) |
| `breakables` | array of [Breakable](#breakable) | `[]` | Walls which ricochets break |
| `decorations` | array of [Polyline](#polyline) | `[]` | Lines which are only drawn: the ship passes over them. (Older programs, which don't know about them, ignore them.) |
| `specialObjects` | array of [Special object](#special-object) | `[]` | Obstructions which can move, spin and/or pull the ship with gravity |

## Introduction

Free-form text, e.g. a paragraph of the story, shown (with the title above
it) in a panel before the level starts, in place of the "Get Ready" message.

It can be plain text, in which line breaks (`\n`) are kept, or HTML, which is
recognised by starting with a tag (e.g. `<p>`). HTML is drawn by Qt, which
supports [a subset of HTML 4](https://doc.qt.io/qt-6/richtext-html-subset.html):
e.g. `<p>`, `<br>`, `<b>`, `<i>`, `<u>` and `<span style="color: #ff0">`.
Text is centred, in the game's own font and colour, unless the HTML says
otherwise (e.g. `<p align="left">`). As JSON strings can't span lines, write
long text on one line, with `\n` or HTML tags for line breaks.

## Ship

| Field | Type | Default | Meaning |
|---|---|---|---|
| `x`, `y` | number | (required) | The ship's centre |
| `rotation` | number | `0` | Degrees anticlockwise; 0 is pointing up |

## Exit

| Field | Type | Default | Meaning |
|---|---|---|---|
| `x`, `y` | number | (required) | The centre of the exit's text |
| `rotation` | number | `0` | Degrees anticlockwise about its centre; 0 is upright |
| `thickness` | number | `6` | Line thickness of the text |

## Fuel

| Field | Type | Default | Meaning |
|---|---|---|---|
| `x`, `y` | number | (required) | The centre of the fuel |
| `thickness` | number | `12` | Line thickness of the fuel's symbol |

## Polyline

A sequence of connected straight lines: each point is joined to the next.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `points` | array of `[x, y]` | (required) | At least two points |
| `closed` | boolean | `false` | If true, the last point is also joined to the first |
| `thickness` | number | depends on use (see [Appearance](#appearance-for-reference)) | Line thickness |

## Soft wall

A wall which, like any other, the ship and ricochets bounce off, but which
doesn't damage the ship when it hits it slower than 3 m/s (as shown on the
velocity readout). That's the speed of the part of the ship which hits the
wall, towards the wall, so a glancing blow can be much faster. Faster impacts
do the same damage as hitting an ordinary wall at that speed. If the ship hits
an ordinary wall (or any other obstruction) at the same time, the impact counts
as hitting that.

## Breakable

A wall which breaks when a ricochet hits it fast enough (see
[Ricochet](#ricochet)); to the ship, it's an ordinary wall. It breaks as a
whole, so it can be made of several separate pieces which break together (e.g.
`level8.lvl` has a breakable made of two separate parallel lines).

| Field | Type | Default | Meaning |
|---|---|---|---|
| `lines` | array of [Polyline](#polyline) | (required) | At least one polyline |

## Special object

An obstruction which can move, spin and/or pull the ship with gravity (so it
may be stationary). Its lines are given at their starting position, in arena
coordinates. It can move in one of three ways:

- Bouncing within a box: `speedX`, `rangeX`, `speedY` and `rangeY`. Each axis
  moves back and forth independently, so unless the two take the same time to
  cover their ranges, it zigzags around the box.
- Following a `path`: back and forth along a line, or a route of several
  lines, or round and round a loop.
- Moving freely, with a [`ricochet`](#ricochet): e.g. a rock, which bounces off
  walls and is pulled by gravity.

An object can only move in one of these ways, so it can't have more than one
of: a `path`, a `ricochet`, or any of `speedX`, `rangeX`, `speedY` or `rangeY`.

Any special object, other than a ricochet, can also be machinery which ejects
ricochets: see [Ejector](#ejector).

| Field | Type | Default | Meaning |
|---|---|---|---|
| `lines` | array of [Polyline](#polyline) | (required) | The object's shape, at least one polyline |
| `speedX` | number | `0` | Horizontal movement per game tick, in arena units (amaze runs at 120 ticks per second) |
| `rangeX` | number | `0` | How far it moves back and forth either side of its starting position, horizontally |
| `speedY` | number | `0` | As `speedX`, vertically |
| `rangeY` | number | `0` | As `rangeX`, vertically |
| `path` | [Path](#path) | none | The path it follows, instead of bouncing within a box |
| `ricochet` | [Ricochet](#ricochet) | none | How it moves freely, instead of bouncing within a box or following a path |
| `ejector` | [Ejector](#ejector) | none | The ricochets it ejects, if it's machinery which does |
| `spin` | number | `0` | Rotation about its centre per game tick, in degrees |
| `gravity` | number | `0` | Strength of the object's pull on the ship, which acts within `gravity` × 25 units of it. 10 to 100 is a good range. |
| `name` | string | none | An identifier, e.g. for debugging |

## Path

A special object starts at the position it's drawn in, and moves (without
turning) through each of the `offsets` in turn. At the last one, it comes back
the same way, and so on; or if `loop` is true, it goes straight from the last
one back to the start, and round again. Each offset is how far the object has
moved from its drawn position at that point of the path, in arena units, e.g.
`[[200, -150]]` moves it back and forth between where it's drawn and 200 units
right and 150 up.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `offsets` | array of [x, y] | (required) | At least one offset |
| `speed` | number | `0` | Distance moved along the path per game tick |
| `loop` | boolean | `false` | Whether to go round and round, rather than back and forth |

## Ricochet

A special object with a ricochet (e.g. a rock), called a ricochet for short,
starts at the position it's drawn in, moving in a straight line, and bounces
off walls without losing any speed, so a ricochet inside a closed wall keeps
bouncing around it for ever. Gravity (of other special objects) pulls it in
the same way as the ship, so it can change its speed as well as its
direction. Its `spin` (if any) doesn't affect how it bounces.

If it hits a breakable, it breaks it and implodes, unless it's going slower
than 0.4 units per tick, when it bounces off it as off a wall. If it hits the
ship, it damages and knocks the ship, more so the faster it's going, and
implodes. It also implodes when its time to live is up. It passes through everything
else, including other special objects.

A ricochet's time to live only starts running once it's moving, so one which
starts stationary (with a `speed` of 0) lasts until something sets it moving
(e.g. gravity, or the ship's capture field), and then for its `timeToLive`.
When the time of a ricochet which started stationary is up, it implodes, then
respawns where it started, stationary again, with the sound of an ejection.
It materialises over a moment, growing and brightening, and can't hit or be
hit until it's fully formed. It waits to respawn while the ship is in the way.
(If it implodes for any other reason, e.g. hitting the ship or a breakable,
it doesn't respawn.)

| Field | Type | Default | Meaning |
|---|---|---|---|
| `angle` | number | `0` | The direction it starts moving in, in degrees anticlockwise; 0 is up (as the ship's rotation) |
| `speed` | number | `0` | Distance moved per game tick, to start with |
| `timeToLive` | number | `0` | Seconds after it starts moving until it disappears (and if it started stationary, respawns); 0 means it never does. If the ship captures it, it then lasts for ever. |

## Ejector

A special object with an ejector is machinery which ejects a ricochet every
`period` seconds, the first one `period` seconds after the level starts. Each
is a small rock, which starts just clear of the object's edge, moving in the
direction given at `speed`, and behaves as any other ricochet (see
[Ricochet](#ricochet)), lasting `timeToLive` seconds. Ricochets an ejector
has just ejected can't hit it, but any other ricochet which hits it destroys
it. The direction is relative to the object, so if it spins, the direction
turns with it. If a wall is in the way, that ricochet isn't ejected.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `angle` | number | `0` | The direction it ejects in, in degrees anticlockwise from up, as drawn |
| `speed` | number | `1` | The ricochets' speed, in distance per game tick |
| `period` | number | `2` | Seconds between ejections; must be more than 0 |
| `timeToLive` | number | `0` | The ricochets' time to live, in seconds; 0 means they last for ever (as do any the ship captures) |

## Appearance (for reference)

This is decided by the game, so isn't part of the format. It's listed here
because level_designer draws items the same way.

| Item | Colour (RGB) | Default thickness |
|---|---|---|
| Walls | 255, 0, 0 | 2 |
| Soft walls | 255, 0, 0, "padded" with a core line along them in 60, 0, 0, 0.45 of the line's thickness (drawn after all the lines, so the cores join up where lines meet) | 2 |
| Breakables | 255, 150, 50 | 6 |
| Decorations | 0, 90, 0 (slightly lighter than amaze's background grid, which is 0, 32, 0); level_designer, whose grid is brighter (0, 100, 0), draws them in 0, 170, 0 | 2 |
| Special objects | 255, 172, 163 | 6 |
| Special objects with a ricochet | 200, 170, 120 | 6 |
| Special objects with an ejector | 160, 165, 175 | 6 |
| Exit (text "EXIT") | 52, 213, 235 | 6 |
| Fuel (text "\*") | 255, 255, 0 | 12 |

## Versions

`formatVersion` is only increased for changes which older programs can't read
correctly, e.g. a field changing meaning. Adding a new optional field doesn't
change it, because older programs will simply ignore the field. A reader given
a file with a higher `formatVersion` than it supports should refuse to load
it, with a message saying so.

| Version | Change |
|---|---|
| 1 | The first JSON version. Special objects were called `movingObjects`. |
| 2 | `movingObjects` renamed `specialObjects`, as they needn't move. Readers still accept version 1 files, reading `movingObjects` from them. |

## Writing files

To keep files readable, and their diffs small, writers should:

- write fields in the order given in this document
- indent with two spaces, putting each point (and each short object, such as
  a fuel item) on one line

Note that Qt's `QJsonDocument::Indented` output puts every number on its own
line, which makes files very long, so writers will need their own formatting
(or to post-process Qt's compact output).

## The old format

Levels used to be in a line-based text format, with `~`-separated fields,
starting with a `!` header line. All levels have been converted, and neither
program reads it any more: given such a file, they say so.

## File names

Level files have the `.lvl` extension (as old format files did).
