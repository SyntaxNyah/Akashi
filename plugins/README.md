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

`uses` can hold `all-databases`, `commands`, `console`, `discord`,
`internals`, `log`, `moderation`, `network`, `packets`, `permissions`,
`players`, `rules`, `scheduler`, `text-filters` and `world`.
`server_plugin_context.h` and `plugin_context.h` show what belongs to each. Its own settings, files and
database are always open to a plugin.

These limits keep a plugin to what its author and the server owner agreed
on. They do not stop a hostile native plugin, which runs in the same
process as the server.

## Commands

A native plugin describes what its command takes, and the server does the
rest: it checks what was typed, tells the player what is wrong with it, and
writes the usage line and the help.

```cpp
akashi::CommandSpec l_spec;
l_spec.name = "poke";
l_spec.description = "Pokes a player.";
l_spec.arguments = {akashi::Argument::of("player", "target"),
                    akashi::Argument::number("times").between(1, 10).defaultsTo(1)};
f_context.addCommand(l_spec, [](akashi::CommandContext &f_command) {
    f_command.player("target")->reply("You were poked " + f_command.text("times") + " times.");
});
```

Besides `number` there are `text`, `rest` (everything that is left of the
line), `yesNo`, `choice` and `duration`. The server adds the types `player`
and `until`, a time like `1d12h`, `friday` or `01.01.2028 18:00`. All of it is
in `akashi/argument.h`.

When a plugin does not start, only the plugins that need it stay off with
it.

## The server's internals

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
