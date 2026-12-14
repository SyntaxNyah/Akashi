# akashi plugins

Every directory here is a standalone plugin subproject: it builds in-tree
with the server, or out of tree against an installed akashi package via
`find_package(akashi CONFIG)`.

The authoring documentation lives in the wiki. This page covers what a
plugin declares and what the server does with it.

## Kinds of plugins

A native plugin implements one of these. The last three go straight to the
part of the server that uses them.

| Class | What it is for |
| --- | --- |
| `ServerPlugin` | Anything: `start()` gets a `ServerPluginContext` to add commands, filters, events and more |
| `Plugin` | A plugin that only needs commands, settings, files, services and the log. It gets a `PluginContext`, and can be built for any program that uses `src/plugins` |
| `AuthenticatorPlugin` | A way to log in, used when the `auth` option names it |
| `LogWriterPlugin` | A place to keep the log, used when the `logging` option names its mode |
| `ScriptHostPlugin` | A language for script plugins |

Whatever a plugin adds through its context is removed when it stops.
Its library is then unloaded, so a new version can be put in place and
started with `/plugin reload <id>` while the server runs.

## What a plugin declares

In `plugin.json`, or for a script in the header at the top of the file:

| Field | Meaning |
| --- | --- |
| `id` | The name of the plugin. Required for native plugins; a script without one is called after its file |
| `version` | `major.minor.patch` |
| `about` | The line `/about` shows |
| `uses` | The parts of the server it works with, see below. Everything else is refused |
| `needs` | Plugins that have to run first: their id, or something they offer |
| `offers` | Services it shares with other plugins |
| `runtime` | Only for scripts: the language, when the file name does not tell |

`uses` can hold `actions`, `all-databases`, `commands`, `console`, `discord`,
`events`, `internals`, `log`, `moderation`, `network`, `packets`, `permissions`,
`players`, `rules`, `scheduler`, `text-filters` and `world`.
`server_plugin_context.h` and `plugin_context.h` show what belongs to each. Its own settings, files and
database are always open to a plugin.

`database()` gives a plugin its own SQLite database, `data/plugins/<id>.db`.
`akashi/database.h` shows how to use it; Qt's SQL classes are not needed.
Before `migrateDatabase()` changes existing tables the server copies the
database to `data/backups`.

These limits keep a plugin to what its author and the server owner agreed
on. They do not stop a hostile native plugin, which runs in the same
process as the server.

## Settings

`declareSettings()` describes the settings of a plugin, which are stored in
`config/plugins/<id>.json`. `/config plugin/<id>` shows and changes them while
the server runs, and so do clients with a window for settings. `SettingOptions`
says who may do that, and how:

```cpp
f_context.declareSettings({
    akashi::ConfigEntry("sides", 6, "How many sides the dice have.", akashi::atLeast(2),
                        {.permission = akashi::permission::settings_plugins}),
    akashi::ConfigEntry("url", QString(), "Where the rolls are sent.", {}, {.is_secret = true}),
});
```

| Option | Meaning |
| --- | --- |
| `permission` | Who may see and change it. Without one that is only `super` |
| `is_secret` | The value is never shown or logged, only whether there is one |
| `only_in_file` | It can only be changed in the file |
| `needs_restart` | A change counts after a restart, which people are told |
| `title` | What a form calls it. Without one that is made from its key |
| `group` | The heading it stands under in a form |
| `icon` | The picture of that group: `gear`, `person`, `chat`, `dice`, `page`, `lock`, `shield`, `list`, `disk`, `globe`, `picture`, `scales`, `note`, `grid`, `star`, `heart` or `folder`. One setting of a group is enough |
| `kind` | How a form edits a text: `LongText`, `Url`, `Color` or `List`. The rest follows from the default value, and `oneOf()` makes a choice |

Leave `needs_restart` out only if the plugin looks at the value each time it
needs it.

## Commands

A native plugin describes what its command takes, and the server does the
rest: it checks what was typed, tells the player what is wrong with it, and
writes the usage line and the help.

```cpp
akashi::CommandSpec l_spec;
l_spec.name = "poke";
l_spec.description = "Pokes a player.";
l_spec.arguments = {akashi::Argument::of("person", "target"),
                    akashi::Argument::number("times").between(1, 10).defaultsTo(1)};
f_context.addCommand(l_spec, [](akashi::CommandContext &f_command) {
    // Tells the caller itself when this is nobody who is here.
    if (const auto l_target = f_command.player("target")) {
        l_target->reply("You were poked " + f_command.text("times") + " times.");
    }
});
```

Besides `number` there are `text`, `rest` (everything that is left of the
line), `yesNo`, `choice` and `duration`. The server adds the types
`person` (the ID of a player, for moderators also an IPID, a hardware ID or a
number from `/left`) and `until`, a time like `1d12h`, `friday` or `01.01.2028 18:00`. All of it is
in `akashi/argument.h`.

Clients can offer values while somebody types. `suggesting({"1h", "1d"})` names
some, and `from("area")` takes them from a list: `account`, `action`, `area`,
`background`, `character`, `command`, `dice`, `floor`, `floor_file`, `person`,
`plugin`, `position`, `role`, `rule`, `sanction`, `song`, `status` or
`testimony`. Anything else can still be typed, which is the difference to
`choice`.

When a plugin does not start, only the plugins that need it stay off with
it.

## The server's internals

### Actions

An action is one thing that happens in an area. It takes the same steps
whether a player, the jukebox or a plugin starts it. With `actions` in `uses`
a native plugin can join a step or start an action itself:

| Function | What it does |
| --- | --- |
| `addActionChange` | Changes the values before anybody checks them |
| `addActionCheck` | Refuses the action, with a reason for the player |
| `addActionView` | Changes what one client is told, or hides it from them |
| `addActionDone` | Hears of it after everybody was told |
| `perform` | Starts an action, under the plugin's name or another one |
| `performFor` | Starts an action as a player, who needs the permission for it and has to keep to the area rules |

| Action | Values |
| --- | --- |
| `play_music` | `song`, `title` (shown by `/currentmusic` instead of the file), `source` (`list`, `play`, `jukebox` or `plugin`), `effects`, `loops`, `showname` (who plays it) |
| `request_song` | `song`, `source`: a player asks the jukebox |
| `play_ambience` | `song`, `source` (`play`, `background` or `plugin`), `showname` |
| `change_background` | `background` |
| `change_background_side` | `side`, empty unlocks it |
| `add_evidence` | `name`, `description`, `image` |
| `edit_evidence` | `number` (the place in the list of the player, 1 for the first), `name`, `description`, `image` |
| `remove_evidence` | `number` |
| `swap_evidence` | `indexes`: two places in the whole list, 0 for the first |
| `change_evidence_access` | `access`: `ffa`, `cm`, `mod` or `hidden_cm` |
| `change_lock` | `state`: `free`, `spectatable` or `locked` |
| `change_owner` | `owner` (the number of a player), `added`: false takes the CM away |
| `change_status` | `status` |
| `change_document` | `document`, empty clears it |
| `change_invitation` | `player` (the number of a player), `invited`: false takes it back |
| `change_area_setting` | `setting`, `on`. The settings are `background_locked`, `blankposting_allowed`, `force_immediate`, `ignore_background_list`, `iniswap_allowed`, `jukebox_enabled`, `medieval_mode`, `music_allowed`, `send_area_message_on_join`, `shouts_allowed` and `wtce_allowed` |
| `change_area_message` | `message`, empty clears it |
| `change_timer` | `timer` (1 to 4, or 0 for the one of the whole server), `step` (`set`, `start`, `pause` or `hide`), `milliseconds` (only for `set`, which also starts it) |
| `change_testimony` | `state`: `recording`, `add`, `update`, `playback` or `stopped` |
| `remove_statement` | `statement`, 1 for the first after the title |
| `load_testimony` | `name` of a saved testimony |
| `write_notecard` | `text`, empty takes the card away |
| `reveal_notecards` | Filled in by the server: `cards` |
| `change_area` | `area`. Filled in by the server: `from_area`, `from_floor`, `character_taken` (somebody has the character there, so it is lost) |
| `change_character` | `character_id` (the place in the character list, -1 gives it back), `shows_selection` (back to the character list afterwards). Filled in by the server: `character` (the name), `from_character_id` |
| `show_splash` | `splash`, `variant` (which verdict) |
| `change_penalty` | `bar` (1 defence, 2 prosecution), `value` |
| `say_ooc` | `message`, `name`, `to`, `channel`: `area`, `cm` (`/a`), `ownedAreas` (`/s`), `global`, `advert`, `pm` (only to the player `to`), `moderators` (`/m`), `globalModerator` (`/gm`) or `areaModerator` (`/lm`) |
| `say_ic` | `message`, `char_name`, `showname`, `emote`, `preanim`, `side`, `sfx_name`, `objection_mod`, `evidence` (its number in the list of the speaker, 0 for none), `text_color`, `flip`, `pair` (the character id of the partner), `offset` |

```cpp
f_context.addActionCheck("play_music", 0, [](const akashi::ActionInfo &f_info) -> akashi::Refusal {
    if (f_info.values["song"].toString().contains("loud")) {
        return "Not so loud, please.";
    }
    return std::nullopt;
});
```

Pass on what a player typed with the source `play`. Only then the approved
servers and the free play setting of the area count. `samples/play-once` does
this.

`values` is what the action consists of now, `original` what it was before any
plugin or filter changed it. `name` in `say_ooc` is only the name, the server
adds things like `[G]` around it. Whether a player may use a channel is up to
whoever starts the action; it only checks that they are not muted, and that a
CM owns the area.

Who starts `say_ic` for a player only needs the `message`: without a
`char_name` the rest is how the player looks now. When somebody goes through a
testimony, `message` is what they typed, like `>`. A plugin can hide the
statement that this shows from a client, but not change it.

An action is done completely or not at all. If a function of a plugin throws
or gives values that the action cannot have, the area stays as it was, nobody
is told, and the player and the server log get the name of the plugin. This does
not count for `addActionDone`, because by then it has happened. What a function
did by itself, like another action it started while it was asked, stays.

Evidence always reaches the clients as a whole list, so a plugin can keep it
from a client, but not change it there. The server and plugins count all of the
evidence, also what is hidden.

`change_area` and `change_character` only work for a player, so a plugin starts
them with `performFor`. The checks and rules are those of the area that they go
to, and a plugin cannot send them to another one on the way: it refuses, and
starts a new action. Coming from somewhere else, both areas are told.

`join_server` has no values. Only the server starts it, but a plugin can refuse
it: `actor` has the IPID of whoever wants to join. The same goes for
`present_evidence`, which is part of `say_ic` and has the `index`.

Scripts join an action with `register_action_hook` and start one with
`perform_action`. They cannot use the view step.

### Events

An event is something that has happened and that nobody could refuse. With
`events` in `uses`, `addObserver` listens to one. It gets the same `ActionInfo`
as an action: `action` is the name of the event, `actor` who it was about, and
`area_id` where it was, or -1.

| Event | Values |
| --- | --- |
| `entered_area` | `from_area`, -1 when they were in none. This is for everybody who is in an area now: because they joined, moved, or their area was loaded again |
| `left_area` | `to_area`, -1 when they left the server |
| `modcall` | `area_name`, `reason` |
| `kick_issued` | `moderator`, `target_ipid`, `reason` |
| `ban_issued` | `ban_id`, `moderator`, `target_ipid`, `duration`, `reason` |
| `player_disconnected` | `was_joined`, `hwid`. They can no longer reconnect, so what was kept for them can go |
| `config_reloaded` | |

`publishEvent` tells of an event of your own, under any name.

### Area rules

A rule joins an action like a plugin does, but only in the areas or on the
floors where an owner attached it, and with the settings they gave it. With
`rules` in `uses` a plugin adds one with `addCheckRule`, `addChangeRule` or
`addDoneRule`:

```cpp
f_context.addCheckRule("no_word", [](const QVariantMap &f_settings) {
    const QString l_word = f_settings.value("word").toString();
    return [l_word](const akashi::ActionInfo &f_info) -> akashi::Refusal {
        const bool l_has_word = f_info.values["message"].toString().contains(l_word);
        return l_has_word ? akashi::Refusal("Not that word, please.") : std::nullopt;
    };
});
```

Owners attach it with `/addrule say_ic no_word word=banana`, or in
`areas.json`:

```json
"rules": {
    "say_ic": [
        {"rule": "no_word", "word": "banana"}
    ],
    "entered_area": [
        {"rule": "send_message", "message": "Hello!"}
    ]
}
```

A rule of an area replaces the one of the same name on its floor. A setting
like `"when.channel": "area"` limits a rule to actions that have this value.
Checks and changes only count for players, not for the server and plugins.
Rules for `done` also work for events. `/ruletypes` lists the rules, actions and
events there are. A rule stays attached while its plugin is off, and works again
once the plugin is back.


### The rest

With `internals` in `uses`, a native plugin also gets the server's own
headers (`core/`, `world/`, `packets/`, `protocol/`, `shared/`). They can change with any
server build, so CMake warns about it, and the server only loads the plugin
when both were built from the same headers. Set
`AKASHI_NO_INTERNALS_WARNING` to hide the warning.

Without it, a plugin has to be rebuilt only when `AKASHI_SDK_VERSION` in
`sdk_version.h` goes up. Raise it with every change to the headers in
`akashi/` that a built plugin would notice.

## Scripts

Script plugins go to `plugins/lua` and `plugins/python` next to the server.
[SCRIPT_FUNCTIONS.md](SCRIPT_FUNCTIONS.md) lists every function they can
call. Commands act for the player who uses them: a script can only mute
or move somebody when that player could do it themselves.

To add a function, describe it in `src/core/server_script_functions.json`,
run `python src/scripts/generate.py src/core/server_script_functions.json`,
and write it in `src/core/server_script_functions.cpp`. One that would make
sense in any program with plugins goes into `src/scripts/functions.json` and
`src/scripts/script_functions.cpp` instead. The C headers, the Lua and Python
wrappers and the reference page are made from those two lists. Their fields:

| Field | Meaning |
| --- | --- |
| `name` | The name in scripts; in C it is `akashi_<name>` |
| `uses` | What the plugin has to list, left out when it is always allowed |
| `returns` | The type of the result |
| `fails` | Makes a false result an error in the script, with this reason |
| `about` | The description for the reference page |
| `params` | Name, type and, when it can be left out, the `default` of each parameter; `nullable` text may be `nil` or `None` |

## Examples

The bundled plugins are worked examples: `sql-logger` (a log writer),
`discord-integration` (event observers and webhooks), the
`lua-host`/`python-host` pair with their `samples/`, and
`samples/hello-world` (the smallest complete native plugin).
