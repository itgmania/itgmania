# Network Permissions

Open **Network Permissions** from the operator menu to manage the hosts that
themes, modules, and charts can contact. Unknown hosts are blocked without
interrupting play.

Create and confirm a six-digit operator PIN on the first visit. Later visits
require that PIN. Use the menu buttons to move around the keypad, **Start** to
select a key, and **Select** to erase the last digit. Choose **Done** to submit.
Keyboard digits also work unless mapped to game buttons. **Back** or Escape
closes the screen.

Select a host and press **Start** to choose an action:

- **Allow this session** allows access until the game exits and removes any
  saved approval for that entry.
- **Always allow** saves the entry in `HttpAllowHosts` in `Preferences.ini`.
- **Revoke** removes the entry's approval. Existing connections continue, and
  other matching wildcard approvals still apply.

These actions also work on existing wildcard entries such as
`*.groovestats.com`. After allowing a host, return to the requesting screen or
module and retry; blocked requests are not retried automatically.

The list includes saved approvals, session approvals, and up to 64 blocked or
revoked entries. **Clear blocked-host list** clears only that session's blocked
history. It does not change permissions, and another denied request can add a
host again. Themes can also register declared hosts for review without
making a request. These remain listed for the session when blocked history is cleared.

Approvals apply to all Lua code using `NETWORK`, including charts.
`HttpEnabled=0` blocks connections regardless of host approvals.

The PIN is saved in `Save/Secrets/OperatorPin.ini`. Only the engine's PIN screen
can validate or change it. `Save/Secrets/` is registered as a restricted directory,
so Lua cannot read or write the PIN file or its temporary save file.
Use **Change operator PIN** to choose a new PIN. To repeat setup, exit the game
and delete `Save/Secrets/OperatorPin.ini`.

Themes with custom operator menus can add a row targeting
`ScreenOptionsNetworkPermissions`. The engine always requires authentication
for that screen. Themes control the PIN screen's appearance through
`ScreenOperatorPin` metrics and actors; entered digits stay in C++.

To require the same PIN for another screen, set its metric:

```ini
[ScreenOptionsService]
RequireOperatorPin=true
```

You'll be asked for the PIN each time you open that screen, including when it
opens on top of another screen. Press Back to cancel.

To put a PIN on just one operator-menu category, add `RequireOperatorPin=true`
to the screen it opens. You'll need the PIN however you get to that screen.
Other screens won't ask for a PIN unless you enable this setting; it defaults
to `false`.
