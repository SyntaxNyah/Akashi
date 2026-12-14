// AI-generated: written by Claude.
// Written by src/scripts/generate.py; change the list of functions instead.
// Part of lua_host_plugin.cpp, which has the helpers used here.

// clang-format off

static int lua_register_command(lua_State *L)
{
    size_t l_name_length = 0;
    const char *l_name = luaL_checklstring(L, 1, &l_name_length);
    size_t l_usage_length = 0;
    const char *l_usage = luaL_checklstring(L, 2, &l_usage_length);
    size_t l_description_length = 0;
    const char *l_description = luaL_checklstring(L, 3, &l_description_length);
    luaL_checktype(L, 4, LUA_TFUNCTION);
    size_t l_permission_length = 0;
    const char *l_permission = luaL_optlstring(L, 5, "", &l_permission_length);
    const int l_min_args = int(luaL_optinteger(L, 6, 0));
    LuaHandler *l_handler = keepHandler(L, 4);
    if (!akashi_register_command(pluginOf(L)->handle(), l_name, l_name_length, l_usage, l_usage_length, l_description, l_description_length, handleCommand, l_handler, l_permission, l_permission_length, l_min_args)) {
        return luaL_error(L, "%s", "register_command: the name is taken or invalid, or \"commands\" is missing from the plugin's \"uses\" list");
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_log(lua_State *L)
{
    size_t l_text_length = 0;
    const char *l_text = luaL_checklstring(L, 1, &l_text_length);
    akashi_log(pluginOf(L)->handle(), l_text, l_text_length);
    return 0;
}

static int lua_config_declare(lua_State *L)
{
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 1, &l_key_length);
    size_t l_type_length = 0;
    const char *l_type = luaL_checklstring(L, 2, &l_type_length);
    size_t l_default_value_length = 0;
    const char *l_default_value = luaL_optlstring(L, 3, "", &l_default_value_length);
    size_t l_description_length = 0;
    const char *l_description = luaL_optlstring(L, 4, "", &l_description_length);
    lua_pushboolean(L, akashi_config_declare(pluginOf(L)->handle(), l_key, l_key_length, l_type, l_type_length, l_default_value, l_default_value_length, l_description, l_description_length));
    return 1;
}

static int lua_config_get(lua_State *L)
{
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 1, &l_key_length);
    size_t l_fallback_length = 0;
    const char *l_fallback = luaL_optlstring(L, 2, "", &l_fallback_length);
    size_t l_length = 0;
    const char *l_value = akashi_config_get(pluginOf(L)->handle(), l_key, l_key_length, l_fallback, l_fallback_length, &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_config_set(lua_State *L)
{
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 1, &l_key_length);
    size_t l_value_length = 0;
    const char *l_value = luaL_checklstring(L, 2, &l_value_length);
    lua_pushboolean(L, akashi_config_set(pluginOf(L)->handle(), l_key, l_key_length, l_value, l_value_length));
    return 1;
}

static int lua_fs_read(lua_State *L)
{
    size_t l_path_length = 0;
    const char *l_path = luaL_checklstring(L, 1, &l_path_length);
    size_t l_length = 0;
    const char *l_value = akashi_fs_read(pluginOf(L)->handle(), l_path, l_path_length, &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_fs_write(lua_State *L)
{
    size_t l_path_length = 0;
    const char *l_path = luaL_checklstring(L, 1, &l_path_length);
    size_t l_data_length = 0;
    const char *l_data = luaL_checklstring(L, 2, &l_data_length);
    lua_pushboolean(L, akashi_fs_write(pluginOf(L)->handle(), l_path, l_path_length, l_data, l_data_length));
    return 1;
}

static int lua_fs_exists(lua_State *L)
{
    size_t l_path_length = 0;
    const char *l_path = luaL_checklstring(L, 1, &l_path_length);
    lua_pushboolean(L, akashi_fs_exists(pluginOf(L)->handle(), l_path, l_path_length));
    return 1;
}

static int lua_register_text_filter(lua_State *L)
{
    size_t l_id_length = 0;
    const char *l_id = luaL_checklstring(L, 1, &l_id_length);
    const int l_order = int(luaL_checkinteger(L, 2));
    luaL_checktype(L, 3, LUA_TBOOLEAN);
    const int l_always_active = lua_toboolean(L, 3);
    luaL_checktype(L, 4, LUA_TFUNCTION);
    LuaHandler *l_handler = keepHandler(L, 4);
    if (!akashi_register_text_filter(pluginOf(L)->handle(), l_id, l_id_length, l_order, l_always_active, handleFilter, l_handler)) {
        return luaL_error(L, "%s", "register_text_filter: the id is taken or invalid, or \"text-filters\" is missing from the plugin's \"uses\" list");
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_register_rule(lua_State *L)
{
    size_t l_name_length = 0;
    const char *l_name = luaL_checklstring(L, 1, &l_name_length);
    size_t l_step_length = 0;
    const char *l_step = luaL_checklstring(L, 2, &l_step_length);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    LuaHandler *l_handler = keepHandler(L, 3);
    if (!akashi_register_rule(pluginOf(L)->handle(), l_name, l_name_length, l_step, l_step_length, handleAction, l_handler)) {
        return luaL_error(L, "%s", "register_rule: the name is taken or invalid, or the step is none of \"change\", \"check\" and \"done\", or \"rules\" is missing from the plugin's \"uses\" list");
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_register_console_action(lua_State *L)
{
    size_t l_title_length = 0;
    const char *l_title = luaL_checklstring(L, 1, &l_title_length);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    LuaHandler *l_handler = keepHandler(L, 2);
    lua_pushboolean(L, akashi_register_console_action(pluginOf(L)->handle(), l_title, l_title_length, handleTask, l_handler));
    return 1;
}

static int lua_register_permission(lua_State *L)
{
    size_t l_id_length = 0;
    const char *l_id = luaL_checklstring(L, 1, &l_id_length);
    size_t l_display_name_length = 0;
    const char *l_display_name = luaL_checklstring(L, 2, &l_display_name_length);
    size_t l_category_length = 0;
    const char *l_category = luaL_checklstring(L, 3, &l_category_length);
    lua_pushboolean(L, akashi_register_permission(pluginOf(L)->handle(), l_id, l_id_length, l_display_name, l_display_name_length, l_category, l_category_length));
    return 1;
}

static int lua_register_outbound_interceptor(lua_State *L)
{
    size_t l_header_length = 0;
    const char *l_header = luaL_optlstring(L, 1, "", &l_header_length);
    const int l_order = int(luaL_checkinteger(L, 2));
    luaL_checktype(L, 3, LUA_TFUNCTION);
    LuaHandler *l_handler = keepHandler(L, 3);
    lua_pushboolean(L, akashi_register_outbound_interceptor(pluginOf(L)->handle(), l_header, l_header_length, l_order, handlePacket, l_handler));
    return 1;
}

static int lua_register_action_hook(lua_State *L)
{
    size_t l_action_length = 0;
    const char *l_action = luaL_checklstring(L, 1, &l_action_length);
    size_t l_step_length = 0;
    const char *l_step = luaL_checklstring(L, 2, &l_step_length);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    const int l_order = int(luaL_optinteger(L, 4, 0));
    LuaHandler *l_handler = keepHandler(L, 3);
    if (!akashi_register_action_hook(pluginOf(L)->handle(), l_action, l_action_length, l_step, l_step_length, handleAction, l_handler, l_order)) {
        return luaL_error(L, "%s", "register_action_hook: there is no such action, or the step is none of \"change\", \"check\" and \"done\", or \"actions\" is missing from the plugin's \"uses\" list");
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_perform_action(lua_State *L)
{
    size_t l_action_length = 0;
    const char *l_action = luaL_checklstring(L, 1, &l_action_length);
    const int l_area_id = int(luaL_checkinteger(L, 2));
    luaL_checktype(L, 3, LUA_TTABLE);
    const LuaFields l_values(L, 3);
    size_t l_length = 0;
    const char *l_value = akashi_perform_action(pluginOf(L)->handle(), l_action, l_action_length, l_area_id, l_values.count(), l_values.keys(), l_values.values(), &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_perform_action_for(lua_State *L)
{
    const int l_client_identity_id = int(luaL_checkinteger(L, 1));
    size_t l_action_length = 0;
    const char *l_action = luaL_checklstring(L, 2, &l_action_length);
    luaL_checktype(L, 3, LUA_TTABLE);
    const LuaFields l_values(L, 3);
    size_t l_length = 0;
    const char *l_value = akashi_perform_action_for(pluginOf(L)->handle(), l_client_identity_id, l_action, l_action_length, l_values.count(), l_values.keys(), l_values.values(), &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_subscribe_event(lua_State *L)
{
    size_t l_name_length = 0;
    const char *l_name = luaL_checklstring(L, 1, &l_name_length);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    LuaHandler *l_handler = keepHandler(L, 2);
    lua_pushboolean(L, akashi_subscribe_event(pluginOf(L)->handle(), l_name, l_name_length, handleEvent, l_handler));
    return 1;
}

static int lua_publish_event(lua_State *L)
{
    size_t l_name_length = 0;
    const char *l_name = luaL_checklstring(L, 1, &l_name_length);
    luaL_checktype(L, 2, LUA_TTABLE);
    const int l_area_id = int(luaL_optinteger(L, 3, -1));
    const LuaFields l_values(L, 2);
    lua_pushboolean(L, akashi_publish_event(pluginOf(L)->handle(), l_name, l_name_length, l_values.count(), l_values.keys(), l_values.values(), l_area_id));
    return 1;
}

static int lua_grant(lua_State *L)
{
    size_t l_permission_length = 0;
    const char *l_permission = luaL_checklstring(L, 1, &l_permission_length);
    size_t l_audience_length = 0;
    const char *l_audience = luaL_checklstring(L, 2, &l_audience_length);
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 3, &l_key_length);
    lua_pushboolean(L, akashi_grant(pluginOf(L)->handle(), l_permission, l_permission_length, l_audience, l_audience_length, l_key, l_key_length));
    return 1;
}

static int lua_revoke(lua_State *L)
{
    size_t l_permission_length = 0;
    const char *l_permission = luaL_checklstring(L, 1, &l_permission_length);
    size_t l_audience_length = 0;
    const char *l_audience = luaL_checklstring(L, 2, &l_audience_length);
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 3, &l_key_length);
    lua_pushboolean(L, akashi_revoke(pluginOf(L)->handle(), l_permission, l_permission_length, l_audience, l_audience_length, l_key, l_key_length));
    return 1;
}

static int lua_console_print(lua_State *L)
{
    size_t l_text_length = 0;
    const char *l_text = luaL_checklstring(L, 1, &l_text_length);
    akashi_console_print(pluginOf(L)->handle(), l_text, l_text_length);
    return 0;
}

static int lua_sql_exec(lua_State *L)
{
    size_t l_sql_length = 0;
    const char *l_sql = luaL_checklstring(L, 1, &l_sql_length);
    const LuaTexts l_params(L, 2);
    lua_pushinteger(L, akashi_sql_exec(pluginOf(L)->handle(), l_sql, l_sql_length, l_params.count(), l_params.texts(), l_params.lengths()));
    return 1;
}

static int lua_sql_query(lua_State *L)
{
    size_t l_sql_length = 0;
    const char *l_sql = luaL_checklstring(L, 1, &l_sql_length);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    LuaArgument l_row_handler{L, 2};
    const LuaTexts l_params(L, 3);
    lua_pushinteger(L, akashi_sql_query(pluginOf(L)->handle(), l_sql, l_sql_length, handleRow, &l_row_handler, l_params.count(), l_params.texts(), l_params.lengths()));
    return 1;
}

static int lua_sql_migrate(lua_State *L)
{
    const int l_version = int(luaL_checkinteger(L, 1));
    luaL_checktype(L, 2, LUA_TFUNCTION);
    LuaArgument l_handler{L, 2};
    lua_pushboolean(L, akashi_sql_migrate(pluginOf(L)->handle(), l_version, handleMigration, &l_handler));
    return 1;
}

static int lua_sql_read(lua_State *L)
{
    size_t l_source_length = 0;
    const char *l_source = luaL_checklstring(L, 1, &l_source_length);
    size_t l_sql_length = 0;
    const char *l_sql = luaL_checklstring(L, 2, &l_sql_length);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    LuaArgument l_row_handler{L, 3};
    const LuaTexts l_params(L, 4);
    lua_pushinteger(L, akashi_sql_read(pluginOf(L)->handle(), l_source, l_source_length, l_sql, l_sql_length, handleRow, &l_row_handler, l_params.count(), l_params.texts(), l_params.lengths()));
    return 1;
}

static int lua_schedule_repeating(lua_State *L)
{
    size_t l_job_id_length = 0;
    const char *l_job_id = luaL_checklstring(L, 1, &l_job_id_length);
    size_t l_day_length = 0;
    const char *l_day = luaL_checklstring(L, 2, &l_day_length);
    size_t l_time_length = 0;
    const char *l_time = luaL_checklstring(L, 3, &l_time_length);
    luaL_checktype(L, 4, LUA_TFUNCTION);
    LuaHandler *l_handler = keepHandler(L, 4);
    lua_pushboolean(L, akashi_schedule_repeating(pluginOf(L)->handle(), l_job_id, l_job_id_length, l_day, l_day_length, l_time, l_time_length, handleTask, l_handler));
    return 1;
}

static int lua_schedule_once(lua_State *L)
{
    size_t l_job_id_length = 0;
    const char *l_job_id = luaL_checklstring(L, 1, &l_job_id_length);
    size_t l_when_length = 0;
    const char *l_when = luaL_checklstring(L, 2, &l_when_length);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    LuaHandler *l_handler = keepHandler(L, 3);
    lua_pushboolean(L, akashi_schedule_once(pluginOf(L)->handle(), l_job_id, l_job_id_length, l_when, l_when_length, handleTask, l_handler));
    return 1;
}

static int lua_schedule_cancel(lua_State *L)
{
    size_t l_job_id_length = 0;
    const char *l_job_id = luaL_checklstring(L, 1, &l_job_id_length);
    akashi_schedule_cancel(pluginOf(L)->handle(), l_job_id, l_job_id_length);
    return 0;
}

static int lua_schedule_next_run(lua_State *L)
{
    size_t l_job_id_length = 0;
    const char *l_job_id = luaL_checklstring(L, 1, &l_job_id_length);
    size_t l_length = 0;
    const char *l_value = akashi_schedule_next_run(pluginOf(L)->handle(), l_job_id, l_job_id_length, &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_area_get(lua_State *L)
{
    const int l_area_id = int(luaL_checkinteger(L, 1));
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 2, &l_key_length);
    size_t l_length = 0;
    const char *l_value = akashi_area_get(pluginOf(L)->handle(), l_area_id, l_key, l_key_length, &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_area_set(lua_State *L)
{
    const int l_area_id = int(luaL_checkinteger(L, 1));
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 2, &l_key_length);
    size_t l_value_length = 0;
    const char *l_value = luaL_checklstring(L, 3, &l_value_length);
    lua_pushboolean(L, akashi_area_set(pluginOf(L)->handle(), l_area_id, l_key, l_key_length, l_value, l_value_length));
    return 1;
}

static int lua_floor_get(lua_State *L)
{
    const int l_floor_id = int(luaL_checkinteger(L, 1));
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 2, &l_key_length);
    size_t l_length = 0;
    const char *l_value = akashi_floor_get(pluginOf(L)->handle(), l_floor_id, l_key, l_key_length, &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_world_area_count(lua_State *L)
{
    lua_pushinteger(L, akashi_world_area_count(pluginOf(L)->handle()));
    return 1;
}

static int lua_world_floor_count(lua_State *L)
{
    lua_pushinteger(L, akashi_world_floor_count(pluginOf(L)->handle()));
    return 1;
}

static int lua_discord_begin(lua_State *L)
{
    akashi_discord_begin(pluginOf(L)->handle());
    return 0;
}

static int lua_discord_set(lua_State *L)
{
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 1, &l_key_length);
    size_t l_value_length = 0;
    const char *l_value = luaL_checklstring(L, 2, &l_value_length);
    akashi_discord_set(pluginOf(L)->handle(), l_key, l_key_length, l_value, l_value_length);
    return 0;
}

static int lua_discord_embed_begin(lua_State *L)
{
    akashi_discord_embed_begin(pluginOf(L)->handle());
    return 0;
}

static int lua_discord_embed_set(lua_State *L)
{
    size_t l_key_length = 0;
    const char *l_key = luaL_checklstring(L, 1, &l_key_length);
    size_t l_value_length = 0;
    const char *l_value = luaL_checklstring(L, 2, &l_value_length);
    akashi_discord_embed_set(pluginOf(L)->handle(), l_key, l_key_length, l_value, l_value_length);
    return 0;
}

static int lua_discord_embed_footer(lua_State *L)
{
    size_t l_text_length = 0;
    const char *l_text = luaL_checklstring(L, 1, &l_text_length);
    size_t l_icon_url_length = 0;
    const char *l_icon_url = luaL_optlstring(L, 2, "", &l_icon_url_length);
    akashi_discord_embed_footer(pluginOf(L)->handle(), l_text, l_text_length, l_icon_url, l_icon_url_length);
    return 0;
}

static int lua_discord_embed_author(lua_State *L)
{
    size_t l_name_length = 0;
    const char *l_name = luaL_checklstring(L, 1, &l_name_length);
    size_t l_url_length = 0;
    const char *l_url = luaL_optlstring(L, 2, "", &l_url_length);
    size_t l_icon_url_length = 0;
    const char *l_icon_url = luaL_optlstring(L, 3, "", &l_icon_url_length);
    akashi_discord_embed_author(pluginOf(L)->handle(), l_name, l_name_length, l_url, l_url_length, l_icon_url, l_icon_url_length);
    return 0;
}

static int lua_discord_embed_field(lua_State *L)
{
    size_t l_name_length = 0;
    const char *l_name = luaL_checklstring(L, 1, &l_name_length);
    size_t l_value_length = 0;
    const char *l_value = luaL_checklstring(L, 2, &l_value_length);
    const int l_is_inline = lua_toboolean(L, 3);
    akashi_discord_embed_field(pluginOf(L)->handle(), l_name, l_name_length, l_value, l_value_length, l_is_inline);
    return 0;
}

static int lua_discord_embed_end(lua_State *L)
{
    akashi_discord_embed_end(pluginOf(L)->handle());
    return 0;
}

static int lua_discord_post(lua_State *L)
{
    size_t l_url_length = 0;
    const char *l_url = luaL_checklstring(L, 1, &l_url_length);
    lua_pushboolean(L, akashi_discord_post(pluginOf(L)->handle(), l_url, l_url_length));
    return 1;
}

static int lua_reply(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    size_t l_text_length = 0;
    const char *l_text = luaL_checklstring(L, 2, &l_text_length);
    akashi_reply(l_context, l_text, l_text_length);
    return 0;
}

static int lua_can_perform(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    size_t l_permission_length = 0;
    const char *l_permission = luaL_checklstring(L, 2, &l_permission_length);
    lua_pushboolean(L, akashi_can_perform(l_context, l_permission, l_permission_length));
    return 1;
}

static int lua_reply_to_area(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    size_t l_text_length = 0;
    const char *l_text = luaL_checklstring(L, 2, &l_text_length);
    akashi_reply_to_area(l_context, l_text, l_text_length);
    return 0;
}

static int lua_client_identity_id(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    lua_pushinteger(L, akashi_client_identity_id(l_context));
    return 1;
}

static int lua_area_id(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    lua_pushinteger(L, akashi_area_id(l_context));
    return 1;
}

static int lua_player_name(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    size_t l_length = 0;
    const char *l_value = akashi_player_name(l_context, &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_character(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    size_t l_length = 0;
    const char *l_value = akashi_character(l_context, &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_area_name(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    size_t l_length = 0;
    const char *l_value = akashi_area_name(l_context, &l_length);
    lua_pushlstring(L, l_value, l_length);
    return 1;
}

static int lua_is_authenticated(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    lua_pushboolean(L, akashi_is_authenticated(l_context));
    return 1;
}

static int lua_target_id(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    const int l_argument = int(luaL_checkinteger(L, 2)) - 1; // Lua counts from 1
    lua_pushinteger(L, akashi_target_id(l_context, l_argument));
    return 1;
}

static int lua_target_reply(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    const int l_argument = int(luaL_checkinteger(L, 2)) - 1; // Lua counts from 1
    size_t l_text_length = 0;
    const char *l_text = luaL_checklstring(L, 3, &l_text_length);
    lua_pushboolean(L, akashi_target_reply(l_context, l_argument, l_text, l_text_length));
    return 1;
}

static int lua_target_has_sanction(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    const int l_argument = int(luaL_checkinteger(L, 2)) - 1; // Lua counts from 1
    size_t l_sanction_id_length = 0;
    const char *l_sanction_id = luaL_checklstring(L, 3, &l_sanction_id_length);
    lua_pushboolean(L, akashi_target_has_sanction(l_context, l_argument, l_sanction_id, l_sanction_id_length));
    return 1;
}

static int lua_target_set_sanction(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    const int l_argument = int(luaL_checkinteger(L, 2)) - 1; // Lua counts from 1
    size_t l_sanction_id_length = 0;
    const char *l_sanction_id = luaL_checklstring(L, 3, &l_sanction_id_length);
    luaL_checktype(L, 4, LUA_TBOOLEAN);
    const int l_active = lua_toboolean(L, 4);
    lua_pushboolean(L, akashi_target_set_sanction(l_context, l_argument, l_sanction_id, l_sanction_id_length, l_active));
    return 1;
}

static int lua_target_change_area(lua_State *L)
{
    AkashiCommandContext *l_context = checkContext(L);
    const int l_argument = int(luaL_checkinteger(L, 2)) - 1; // Lua counts from 1
    const int l_area_id = int(luaL_checkinteger(L, 3));
    lua_pushboolean(L, akashi_target_change_area(l_context, l_argument, l_area_id));
    return 1;
}

static const luaL_Reg s_functions[] = {
    {"register_command", lua_register_command},
    {"log", lua_log},
    {"config_declare", lua_config_declare},
    {"config_get", lua_config_get},
    {"config_set", lua_config_set},
    {"fs_read", lua_fs_read},
    {"fs_write", lua_fs_write},
    {"fs_exists", lua_fs_exists},
    {"register_text_filter", lua_register_text_filter},
    {"register_rule", lua_register_rule},
    {"register_console_action", lua_register_console_action},
    {"register_permission", lua_register_permission},
    {"register_outbound_interceptor", lua_register_outbound_interceptor},
    {"register_action_hook", lua_register_action_hook},
    {"perform_action", lua_perform_action},
    {"perform_action_for", lua_perform_action_for},
    {"subscribe_event", lua_subscribe_event},
    {"publish_event", lua_publish_event},
    {"grant", lua_grant},
    {"revoke", lua_revoke},
    {"console_print", lua_console_print},
    {"sql_exec", lua_sql_exec},
    {"sql_query", lua_sql_query},
    {"sql_migrate", lua_sql_migrate},
    {"sql_read", lua_sql_read},
    {"schedule_repeating", lua_schedule_repeating},
    {"schedule_once", lua_schedule_once},
    {"schedule_cancel", lua_schedule_cancel},
    {"schedule_next_run", lua_schedule_next_run},
    {"area_get", lua_area_get},
    {"area_set", lua_area_set},
    {"floor_get", lua_floor_get},
    {"world_area_count", lua_world_area_count},
    {"world_floor_count", lua_world_floor_count},
    {"discord_begin", lua_discord_begin},
    {"discord_set", lua_discord_set},
    {"discord_embed_begin", lua_discord_embed_begin},
    {"discord_embed_set", lua_discord_embed_set},
    {"discord_embed_footer", lua_discord_embed_footer},
    {"discord_embed_author", lua_discord_embed_author},
    {"discord_embed_field", lua_discord_embed_field},
    {"discord_embed_end", lua_discord_embed_end},
    {"discord_post", lua_discord_post},
    {"reply", lua_reply},
    {"can_perform", lua_can_perform},
    {"reply_to_area", lua_reply_to_area},
    {"client_identity_id", lua_client_identity_id},
    {"area_id", lua_area_id},
    {"player_name", lua_player_name},
    {"character", lua_character},
    {"area_name", lua_area_name},
    {"is_authenticated", lua_is_authenticated},
    {"target_id", lua_target_id},
    {"target_reply", lua_target_reply},
    {"target_has_sanction", lua_target_has_sanction},
    {"target_set_sanction", lua_target_set_sanction},
    {"target_change_area", lua_target_change_area},
    {nullptr, nullptr},
};
