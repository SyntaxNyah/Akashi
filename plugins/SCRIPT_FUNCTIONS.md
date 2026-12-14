<!-- AI-generated: written by Claude. -->
<!-- Written by src/scripts/generate.py; change the list of functions instead. -->

# Script functions

Lua and Python plugins call these as `akashi.<name>`. A parameter in
brackets can be left out. "Needs" is what the plugin has to list under
`uses` in its header; without it the call does nothing and the log says so.

The two languages differ only here: Lua counts command arguments from 1 and
Python from 0, and `fs_read` gives a string in Lua and `bytes` in Python.

## Commands

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `register_command(name, usage, description, handler, [permission], [min_args])` | bool | commands | Adds a chat command. The handler gets the command context and the list of arguments. An error when the name is taken or invalid. |

## Log

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `log(text)` | nothing |  | Writes one line to the program's own output. |

## Settings

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `config_declare(key, type, [default_value], [description])` | bool |  | Declares a setting in the plugin's settings file. The type is string, int, bool or double. |
| `config_get(key, [fallback])` | text |  | Reads a setting as text. The fallback is for a setting that is neither declared nor in the file. |
| `config_set(key, value)` | bool |  | Changes a setting and saves it. |

## Files

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `fs_read(path)` | bytes |  | Reads a file from the plugin's own folder; empty when there is none. |
| `fs_write(path, data)` | bool |  | Writes a file in the plugin's own folder. |
| `fs_exists(path)` | bool |  | Tells whether a file exists in the plugin's own folder. |

## Adding to the server

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `register_text_filter(id, order, always_active, handler)` | bool | text-filters | Adds a filter for IC messages; a lower order runs earlier. The handler returns the new text, false to drop the message, or nothing to keep it. A filter that is not always active runs only for players with the sanction of the same name. An error when the id is taken or invalid. |
| `register_rule(name, step, handler)` | bool | rules | Adds a rule that owners can attach to areas and floors. It joins an action like register_action_hook, but only where it is attached; one for "done" also works for events. The handler gets the settings it was attached with as a second table. An error when the name is taken or invalid, or the step is none of "change", "check" and "done". |
| `register_console_action(title, handler)` | bool | console | Adds a task to the server's console menu. |
| `register_permission(id, display_name, category)` | bool | permissions | Adds a permission the server owner can hand out. |
| `register_outbound_interceptor(header, order, handler)` | bool | packets | Sees packets with this header on their way out, or every packet without one; a lower order runs earlier. The handler gets the header and the list of fields, and returns a new list, false to drop the packet, or nothing to keep it. |

## Actions

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `register_action_hook(action, step, handler, [order])` | bool | actions | Joins a step of an action like "play_music", in every area; a lower order runs earlier. The handler gets a table of who does it and the values of the action. For "change" it returns a table of the values it wants to be different, for "check" the reason to refuse it, or false for a stock one. For "done" it has happened already. An error when there is no such action, or the step is none of "change", "check" and "done". |
| `perform_action(action, area_id, values)` | text | actions | Does something in an area, under the name of the plugin. Values that are left out keep their defaults. Returns why it was refused; empty when it was done. |
| `perform_action_for(client_identity_id, action, values)` | text | actions | Does something as a player, who needs the permission for it and has to keep to the area rules. Returns why it was refused; empty when it was done. |

## Events

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `subscribe_event(name, handler)` | bool | events | Calls the handler with who did it and the event's values whenever the event happens. |
| `publish_event(name, values, [area_id])` | bool | events | Tells everyone who listens to this event that it happened; with an area its rules hear of it too. Values arrive as text. |

## Permissions

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `grant(permission, audience, key)` | bool | permissions | Grants a permission until the plugin stops: to a "person" by IPID, or to a "role" by its id. |
| `revoke(permission, audience, key)` | bool | permissions | Takes back exactly this grant, if this plugin gave it. |

## Console

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `console_print(text)` | nothing | console | Prints to the operator who started the running console task. |

## Database

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `sql_exec(sql, [params])` | int |  | Runs a statement on the plugin's own database and returns how many rows it changed, or -1 when it failed. |
| `sql_query(sql, row_handler, [params])` | int |  | Calls the handler with every row a query on the plugin's own database finds, and returns how many there were, or -1 when it failed. |
| `sql_migrate(version, handler)` | bool |  | Runs the handler when the plugin's database is older than this version. The handler returns true when the database is up to date; otherwise its changes are undone. |
| `sql_read(source, sql, row_handler, [params])` | int | all-databases | Like sql_query, but reads the server's database ("main") or the one of another plugin, by its id. |

## Scheduled jobs

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `schedule_repeating(job_id, day, time, handler)` | bool | scheduler | Runs the handler at a time like "18:30", every day with "daily" or on a weekday by its name. |
| `schedule_once(job_id, when, handler)` | bool | scheduler | Runs the handler one time: after a duration like "1d12h", on a weekday, or at a date like "01.01.2028 18:00". |
| `schedule_cancel(job_id)` | nothing | scheduler | Cancels a job of this plugin. |
| `schedule_next_run(job_id)` | text | scheduler | Tells when a job runs next, as "yyyy-MM-dd hh:mm"; empty when it does not. |

## Areas and floors

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `area_get(area_id, key)` | text | world | Reads an area property such as "name", "status" or "player_count". |
| `area_set(area_id, key, value)` | bool | world | Changes an area property that can be changed. |
| `floor_get(floor_id, key)` | text | world | Reads a floor property; the only one is "name". |
| `world_area_count()` | int | world | The number of areas. |
| `world_floor_count()` | int | world | The number of floors. |

## Discord

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `discord_begin()` | nothing | discord | Starts a message. A plugin works on one message at a time. |
| `discord_set(key, value)` | nothing | discord | Sets the message's content, username, avatar_url or tts. |
| `discord_embed_begin()` | nothing | discord | Starts an embed in the message. |
| `discord_embed_set(key, value)` | nothing | discord | Sets the embed's title, description, url, color, timestamp, image or thumbnail. |
| `discord_embed_footer(text, [icon_url])` | nothing | discord | Sets the embed's footer. |
| `discord_embed_author(name, [url], [icon_url])` | nothing | discord | Sets the embed's author. |
| `discord_embed_field(name, value, [is_inline])` | nothing | discord | Adds a field to the embed. |
| `discord_embed_end()` | nothing | discord | Finishes the embed. |
| `discord_post(url)` | bool | discord | Sends the message to a webhook. |

## Inside a command handler

These take the context the command handler got, and only work until that
handler returns.

| Function | Returns | Needs | |
| --- | --- | --- | --- |
| `reply(context, text)` | nothing |  | Answers whoever ran the command. |
| `can_perform(context, permission)` | bool |  | Whether whoever ran the command has a permission. |
| `reply_to_area(context, text)` | nothing |  | Answers everyone in the area of whoever ran the command. |
| `client_identity_id(context)` | int |  | The number of whoever ran the command. |
| `area_id(context)` | int |  | The area they are in. |
| `player_name(context)` | text |  | Their OOC name. |
| `character(context)` | text |  | Their character. |
| `area_name(context)` | text |  | The name of the area they are in. |
| `is_authenticated(context)` | bool |  | Whether they are logged in as a moderator. |
| `target_id(context, argument)` | int |  | The number of the player the given argument names, or -1 after telling them it names nobody. |
| `target_reply(context, argument, text)` | bool |  | Sends text to the player the argument names. |
| `target_has_sanction(context, argument, sanction_id)` | bool |  | Whether the player the argument names has a sanction. |
| `target_set_sanction(context, argument, sanction_id, active)` | bool |  | Sets or lifts a sanction. For one of the server's own sanctions, whoever ran the command needs the permission its own command asks for. A protected player can only be sanctioned by super. |
| `target_change_area(context, argument, area_id)` | bool |  | Moves the player the argument names to another area. Moving somebody else needs the permissions of /area_kick. |
