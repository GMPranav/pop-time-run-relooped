# Weekly Hunt

The original game fetches the settings of the Weekly Hunt (rewards, costs, targets, speeds and the list of level sections) from an online server. The port
has no server: it uses the default values found in the game's data and varies them by itself. The code is `weekly_hunt_params` in
`assets/scripts/overrides/05_popups_weekly.lua`.

## How the hunt changes from week to week

The week is taken from your system date (weeks start on Monday). Each week:

* the level sections come in a different order, which is the same for everyone in that week; the first section is always the same;
* new artefact targets are drawn, using the week number as the random seed.

Nothing else depends on the date.

## Changing the settings yourself

Create a file `weekly_hunt.lua` in the `game/` folder (on Android: the app's `files` folder). It is read every time the hunt is opened and returns a table:

```lua
return {
    Week = 2966,                                   -- play a particular week
    Vary = false,                                  -- keep the default order of the sections
    WeeklyHuntReward = { 2000, 6000, 30, 60, 3 },
    WeeklyHuntPlaylist = { "MPT", "STH", "JMP", "VAI", "WRH" },
}
```

All entries are optional. `Week` and `Vary` control the weekly variation. Any of these names replaces the game's value:

`WeeklyHuntReward`, `WeeklyHuntCurrency`, `WeeklyHuntRangeLow`, `WeeklyHuntRangeHigh`, `WeeklyHuntPlaylist`, `WeeklyHuntPlaylistPool`, `WeeklyHuntCost`,
`WeeklyHuntCostCurrency`, `WeeklyHuntSpawnInterval`, `WeeklyHuntStartSpeed`, `WeeklyHuntMaxSpeed`, `WeeklyHuntSpeedIncreaseFactor`, `WeeklyHuntEasy`,
`WeeklyHuntMedium`, `WeeklyHuntHard`, `WeeklyHuntSuperHard`.

The log shows what was used: `[WEEKLY] week 2966, playlist order of the week, from weekly_hunt.lua: WeeklyHuntReward`. It also tells you the number of the
current week.
