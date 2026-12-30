# Changelog

## 1.1.1

- Built with the plugin SDK headers of POEFixer 438. Nothing changes in what the plugin does.

## 1.1.0

- Much less work for summoners with the default settings, and none while both displays are off.
- The numbers follow the skill bar when a panel hides it or the game switches between mouse and controller.
- The tip of the minion option says whose number a totem skill shows.
- A settings file that cannot be read is no longer overwritten.

## 1.0.9

- Path of Exile 2 patch 1.0.1: the average damage numbers are read from the new game version again. The patch renumbered some of the game's stats, so a skill the game shows with average damage instead of DPS could show another number.

## 1.0.8

- Path of Exile 2 1.0: the skill numbers are read from the new game version again (the game renumbered its stats; before this the plugin would show another stat as a skill's DPS).
- The skill bar's slots find their skills at once instead of after a few seconds of searching.

## 1.0.7

- Built with the current plugin SDK headers (desktop 396: the Well of Souls offers; desktop 395: merchant tab listings and item granted skills). Nothing changes in what the plugin does.

## 1.0.6

- Built with the current plugin SDK: a controller that is not XInput reports no port (-1) even when ready.

## 1.0.5

- Follows the program language (ten languages).

## 1.0.4

- Works with the separate menu window (POEFixer 366): the host hands the plugin the right drawing context for its settings tab and for its overlay.
- With the menu in a separate window, the skill list can still be dragged and the slot outlines still show while this tab is open.
- The DPS list panel now has the POEFixer gear menu (POEFixer 366): lock it, take it out of the game onto any screen, reset its position or close it; its place is remembered separately in and out of the game.
- The "Reset position" button in the settings tab is gone: the panel's gear menu has Reset position.

## 1.0.3

- Rebuilt with the updated plugin SDK headers (POEFixer 365 adds optional calls for UI control names, stash objects and tabs, wider entity scans and the host automation flag). No change in what the plugin does.

## 1.0.2

- The "?" next to a section title now sits in its own gap instead of on the section's line.
- Diagnostics now looks the same as in the other POEFixer plugins.
- The bottom of the settings tab names the plugin's original author, as in the other plugins maintained by POEFixer.

## 1.0.1

- First POEFixer release of Skill DPS.
- Much lighter on frame time: the skill bar is found once and remembered instead of being searched four times a second, and "Include minions" no longer reads every item on the ground.
- Works at 1440p and 4K: icon and label sizes now follow the game's resolution.
- If a game update moves where a bar slot keeps its skill, the plugin finds it again by itself and never shows a wrong number meanwhile.
- New look for the numbers: adjustable size, background, position and colours, with a dark outline for readability; drawn under the POEFixer menu.
- The DPS list is a movable panel (drag it while the settings tab is open) with size and opacity settings and compact numbers (12.3k, 4.56M).
- Redesigned settings tab; diagnostics moved into one collapsed card.

## 1.0.0

- Original release by Ömer Faruk Arpa.
