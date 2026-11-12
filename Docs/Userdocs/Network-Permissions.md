# Network Permissions

Open **Network Permissions** from the operator menu to manage which hosts
themes, modules, and charts can contact.

On the first visit, create a six-digit operator PIN and enter it again to
confirm. Later visits require the PIN. Use a keyboard, or move around the
numeric keypad with the menu buttons and press Start to select a key.
Select erases the last digit. The keypad's Back button, the mapped Back
button, and Escape close the screen. Keyboard mappings take precedence over
direct digit entry; Enter selects a key when mapped to Start.
After six digits, the keypad selects **Done**; press Start to submit.
Authentication ends when leaving the screen.

Unknown hosts are blocked without interrupting play. The screen lists up to
64 blocked hostnames from this game session, along with existing approvals.
Each host has its current status beside its name. Select a host with the
menu buttons and press Start to open its action menu:

- **Allow this session** permits connections until the game exits.
- **Always allow** adds the exact hostname to `HttpAllowHosts` in Preferences.ini.
- **Revoke** removes the selected permanent or session approval. Connections
  already in progress are not cancelled. Other matching wildcard approvals
  still apply.

Approval does not retry a blocked request. Return to the module or screen
that made it and retry. **Clear blocked-host list** clears the review list;
it does not change permissions. Hostnames are not saved between game sessions.

`HttpEnabled=0` blocks all connections, including approved hosts. The screen
cannot override this setting. Existing redirect behavior is unchanged.
Approvals apply to all Lua code using `NETWORK`, including charts.

Use **Change operator PIN** while authenticated to choose a new PIN. Failed
login attempts have an increasing delay, up to 32 seconds. The PIN is stored
as a salted PBKDF2-SHA256 hash, not as plain text, and is not exposed through
Lua preferences. If the PIN is lost, exit the game and clear `OperatorPinHash`
in Preferences.ini to repeat setup. Protect access to the game's files.

Themes with a custom operator menu can add a gamecommand row targeting
`ScreenNetworkPermission`. Its native actors are positioned and styled by
the screen's metrics. PIN verification and host changes remain in the engine.
After authentication, `ScreenOptionsNetworkPermissions` displays the host
list using normal options rows and opens a context menu for host actions.
The PIN underlay receives `PinEntry` without receiving the PIN. Keys use
`GainFocus` and `LoseFocus` commands.
