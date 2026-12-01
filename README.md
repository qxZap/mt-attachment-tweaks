<p align="center">
  <img src=".github/hero.png" alt="Attachment Tweaks" width="100%">
</p>

# Attachment Tweaks (was More Attachments)

Renamed 2026-11-09: the DLL is now `mt_plugin_AttachmentTweaks.dll`, settings `attachment_tweaks.ini`. It works on any attachment, not only More Attachments' parts.

Per-section light control on any attachment.

Each labelled light section on an attachment gets its own Toggle, Mode and Color, stored per vehicle and slot.

- **Placement clipboard**: COPY / PASTE / MIRROR the position, rotation and scale rows in the placement window.
- **100 attachment slots** instead of the game's 20.
- **Full detail at any distance** (2026-12-01): the game picks a mesh's detail level by its size on screen, so a
  scaled-down attachment dropped to its simplest versions within metres, and car-part meshes leave small pieces (lamp
  glass) out of those: small round lights vanished a few steps away. Every attachment's mesh is now held at full
  detail (`SetForcedLodModel`).

Settings: `Binaries\Win64\plugins\attachment_tweaks.ini`.

## Install

Needs [Plugin Loader](https://github.com/qxZap/mt-plugin-loader) (`version.dll`) in
`MotorTown\Binaries\Win64\`. Put `mt_plugin_AttachmentTweaks.dll` in `MotorTown\Binaries\Win64\plugins\`.

## Build

`build.bat` (MSVC 2022, x64) writes `out\mt_plugin_AttachmentTweaks.dll`.
