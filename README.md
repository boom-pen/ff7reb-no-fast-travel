# No Fast Travel Menu

A small UE4SS mod for FINAL FANTASY VII REBIRTH (PC) that takes fast travel out of the map. The map behaves as it does
when the story itself forbids fast travel: Chocobo Stops and other destinations are no longer offered as fast travel
targets, the "Fast Travel" button prompt does not appear, and pressing one does not open the walk / chocobo / buggy /
Tiny Bronco choice.

Cutscenes and travel between regions are not affected: they do not go through the map. Your save is never changed.

Use it instead of a pak mod that removes fast travel, such as `NoFastTravel_P` or `NoFastTravelStorySafe_P`, not with
one.

## Install

You need a working [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) install for the game. Copy the `NoFastTravelMenu`
folder into:

```
FINAL FANTASY VII REBIRTH/End/Binaries/Win64/ue4ss/Mods/
```

and start the game. The folder's `enabled.txt` is enough; it does not need a line in `mods.txt` as well (with both,
UE4SS starts it twice, which is harmless: the log then says it was already done).

If it does not work, look at `NoFastTravelMenu.log` in the mod's folder. It says whether the change was made. If there
is no log, UE4SS did not load the mod.

## Uninstall

Delete the `NoFastTravelMenu` folder. Nothing else needs undoing.

## How it works

The game has a story flag, `stfWorldMap_FastTravel_Prohibition2`, that forbids fast travel during parts of the story.
Three places in the map read it: where the discovered icons are marked as fast travel destinations, where pressing an
icon opens the travel choice, and where pointing at an icon shows the "Fast Travel" prompt. The mod finds them in memory
and makes the first two read the flag as set (the call that reads it becomes `mov al, 1`). The prompt always gets no
travel choices (`mov dl, 0`), as it does when the flag is set. The flag itself is never set, and other code that reads
it is left alone.

The mod finds the flag through the game's own code, which registers it by name, so it needs no addresses. If it does
not find exactly the three expected places, for example after a game update, it changes nothing. The game's files are
never modified. Details are in the comments in `src/main.cpp`.

Made for the Steam version 1.005.

## Build

Needs `clang`, `lld` and `llvm`. No Windows SDK or UE4SS source is needed.

```
./build.sh
```

The result is `dist/NoFastTravelMenu/`.
