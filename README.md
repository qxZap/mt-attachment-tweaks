<p align="center">
  <img src=".github/hero.png" alt="Attachment Tweaks" width="100%">
</p>

# Attachment Tweaks (was More Attachments)

Renamed 2026-11-09: the DLL is now `mt_plugin_AttachmentTweaks.dll`, settings `attachment_tweaks.ini`. It works on any attachment, not only More Attachments' parts.

Per-section light control on any attachment.

Each labelled light section on an attachment gets its own Toggle, Mode and Color, stored per vehicle and slot.

- **Placement clipboard**: COPY / PASTE / MIRROR the position, rotation and scale rows in the placement window.
- **100 attachment slots** instead of the game's 20 when you play alone. With anyone else in the session (a server,
  or players joining you) it switches to the game's 20 by itself: the slot enum's network size has to match theirs,
  or the connection drops in the loading screen.
- **Attachment stash** (2026-12-15): a save written without the 100 slots (plugin off, or a game update it refuses)
  takes every attachment past the 20th off its vehicle. The plugin keeps them in
  `SaveGames\AttachmentStash.txt` and, once it runs again, marks them installed on the vehicle in the player's own
  part list (`MTPlayerDataSubsystem`) and puts them back: they are there from the vehicle's next spawn and saved.
  The save folder is copied to `SaveGames_AttachmentTweaks_<date>` first.
- **Full detail at any distance** (2026-12-01): the game picks a mesh's detail level by its size on screen, so a
  scaled-down attachment dropped to its simplest versions within metres, and car-part meshes leave small pieces (lamp
  glass) out of those: small round lights vanished a few steps away. Every attachment's mesh is now held at full
  detail (`SetForcedLodModel`).

- **Attachments on attachments** (2026-12-17): the placement window only accepted a part touching the car itself, so
  one built onto another attachment stayed red. The car's component list it tests against now also holds every
  attachment's components (`MTVehicle.AttachmentPartsComponents` -> child actor); a part in mid-air stays red.
  `[Placement] AttachToAttachments` (default 1), read live.
- **Wider position sliders** (2026-12-17): the three position rows reach `[Placement] RangeMultiplier` (default 3)
  times the game's range.
Settings: `Binaries\Win64\plugins\attachment_tweaks.ini`.

## Install

Needs [Plugin Loader](https://github.com/qxZap/mt-plugin-loader) (`version.dll`) in
`MotorTown\Binaries\Win64\`. Put `mt_plugin_AttachmentTweaks.dll` in `MotorTown\Binaries\Win64\plugins\`.

## Build

`build.bat` (MSVC 2022, x64) writes `out\mt_plugin_AttachmentTweaks.dll`.
