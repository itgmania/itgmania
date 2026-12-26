# Keyboard Practice Mode

Choose **Practice Songs/Steps** in the edit/practice menu, then select a song
and chart. This uses `ScreenPractice`, not normal Edit Mode. Themes can rename
or hide that menu entry.

Practice Mode is read-only: note editing, timing editing, recording, chart
metadata editing, and saving are not exposed. Automatic sync is disabled.
Normal Edit Mode keeps its existing controls.

## Controls (Windows / Linux)

| Keys | Action |
| --- | --- |
| Up / Down | Move the cursor by the current snap |
| Page Up / Page Down | Move four beats |
| Left / Right | Change snap resolution |
| Home / End | Jump to the beginning / last note |
| Shift + navigation | Select a range |
| `[` / `]` | Set the range's start / end at the cursor |
| Backspace | Clear the range |
| Space | Place selection markers using the existing editor behavior |
| Enter | Play the range; with no range, play from the cursor |
| Enter / Escape during playback | Stop and return to the selection view |
| `-` / `=` | Decrease / increase music rate by 0.05x (0.25x–2.00x) |
| Shift + `-` / `=` | Decrease / increase playback scroll speed |
| Ctrl + Up / Down | Change zoom in the selection view |
| L | Toggle repeat playback (on by default) |
| Escape in the selection view | Open the practice menu |
| F1 in the selection view | Show keyboard help |

Music-rate, playback-scroll, and repeat controls work both in the selection
view and during playback. Selection markers are changed only in the selection
view. Both left and right Shift are supported. Press keys again for further
adjustments; holding a key does not repeatedly change rate or playback speed.

Playback scroll controls preserve the player's current speed-mod type:

- **X-mod:** 0.25x increments, limited to 0.25x–20x.
- **C-mod:** 25 BPM increments, limited to C25–C2000.
- **M-mod:** 25 BPM increments, limited to M25–M2000.

These change playback options, not chart zoom or music rate. C/M-mods are
useful when practicing slowly while keeping a comfortable reading speed.
The screen displays music rate, playback speed mod, chart zoom, and repeat
status. Changes are stage options, not saved chart edits or profile defaults.
On macOS, the existing chart-zoom shortcut is Option + Up / Down instead of Ctrl.

Playback uses the existing editor lead-in preference and includes the existing
one-second tail after the range. Stopping manually preserves the selected range
and returns to the cursor position from which playback was started.

## Build Windows from a Linux checkout

The `.github/workflows/windows-practice.yml` workflow builds on a Windows x64
runner in your fork. It can be run manually from **Actions → Windows practice
build → Run workflow**, or automatically by pushing a `practice-mode` branch.

For example, after creating your fork and committing your changes locally:

```sh
git remote add fork https://github.com/YOUR_USERNAME/itgmania.git
git push fork HEAD:practice-mode
```

Enable Actions in your fork if GitHub asks. Open the completed workflow run and
download **ITGmania-practice-Windows-x64** from **Artifacts**. Extract the artifact
and the packaged ZIP inside it, and run `Program/ITGmania.exe` from the extracted
game directory. The package uses the project's install rules to include themes
and runtime DLLs; it does not bundle song packs. Copy your own songs into its
`Songs` directory. Test in a separate folder rather than overwriting an existing
installation.

## Windows test checklist

- Open Practice Songs/Steps and select a chart, including one with chart-specific
  timing if available.
- Set a range with `[` and `]`, and also test Shift + navigation and Space.
- Play with Enter; verify the lead-in and repetition use the same selected range.
- Stop using both Enter and Escape, then play the unchanged selection again.
- Change music rate before and during playback; verify that both music and
  judgment timing follow the new rate.
- Change scroll speed using each Shift key; verify music rate and selection-view
  zoom do not change. Check X-, C-, and M-mods.
- Change chart zoom with Ctrl + Up / Down; verify playback speed is unchanged.
- Toggle repeat off and verify playback returns to selection view at range end.
- Check Backspace clears the range and Enter then plays from the cursor.
- Check F1 and the on-screen help show the new controls and current settings.
- Verify number keys, timing-edit shortcuts, recording shortcuts, and Save cannot
  modify a chart in Practice Mode; verify chart metadata editing is absent.
- Open normal Edit Mode and confirm its existing shortcuts still work.
