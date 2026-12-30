# NBA games

The upcoming NBA games on your Tessera screen, at your own local time. A game that is on shows its score, quarter and clock.

- The next game stands as a scoreboard: both logos, with the tip-off or the score in large digits between them.
- On a taller tile the games after it follow under it, on a wide one beside it, up to a week ahead. The first three have
  their logos too: a tile holds eight pictures at most.
- A small screen without the memory for pictures (the CYD, for example) shows the teams' letters on badges instead.
- Teams read away @ home. Finished games drop off.
- Under **Teams** in the inspector, pick up to eight teams to see only their games. Leave it empty for every game.

No account and no key.
- Each game says on which channels it is in the US, the national one first (NBC, ABC, ESPN, NBA TV, Prime Video), then local
  ones and League Pass, as many as fit. A game far ahead may not have a channel yet.

## Tap a game

A tap opens the game's details; on a list, those of the game under your finger.

- Both teams with their record, and the tip-off or the score.
- Once it started: the points of each quarter. It follows the game about once a minute while it is open.
- The best of each team in points, rebounds and assists: over the season before the game, in this game once it is on.
- The arena, and the channels in the US.

A small screen leaves out what it has no room for, the players first.

## Set up

1. In Tessera, open **Plugins**, choose **Add with a link** and paste `https://github.com/sergeamenuvor/tessera-nba-games`.
2. Add **NBA games** to your screen and let the screen build.
3. In **Layout**, place the tile **Upcoming games**. From 2 x 2 up it shows the most.
4. If you like, pick your teams under **Teams**.

## Good to know

- The games come from an ESPN address that is public but not documented. If ESPN changes it, the tile says "No schedule
  right now" until the plugin is adapted.
- Scores refresh about once a minute while a game is on; the schedule every 15 minutes to an hour.
- The logos belong to their teams and are not part of this plugin; those in `preview/` are drawn samples.
- Not made by or connected to the NBA or ESPN.

## Privacy

The Tessera app in Home Assistant, not the screen, asks `site.api.espn.com` for the games of a date, or one game you tap, and
`a.espncdn.com` for the logos shown. ESPN sees your home's internet address, that date and those logos. If you follow a few teams, the logos hint at which.
