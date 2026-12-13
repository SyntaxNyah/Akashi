#include "lua_host_plugin.h"

#include "akashi/script_functions.h"
#include "akashi/server_script_functions.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>

#include <unordered_map>
#include <vector>

extern "C"
{
#include "lua/lauxlib.h"
#include "lua/lua.h"
#include "lua/lualib.h"
}

static Q_LOGGING_CATEGORY(luaHost, "akashi.scripting")

    // A Lua function the server can call later. It belongs to its plugin.
    struct LuaHandler
{
    lua_State *state = nullptr;
    int function_ref = LUA_NOREF;
};

// One running plugin: each has an interpreter of its own.
class LuaPlugin
{
  public:
    explicit LuaPlugin(akashi::PluginContext &f_context);
    ~LuaPlugin() { lua_close(m_state); }

    LuaPlugin(const LuaPlugin &) = delete;
    LuaPlugin &operator=(const LuaPlugin &) = delete;

    AkashiPlugin *handle() const { return m_handle; }
    bool run(const QString &f_path);
    LuaHandler *addHandler(lua_State *L, int f_index);

  private:
    AkashiPlugin *m_handle;
    lua_State *m_state;
    std::vector<std::unique_ptr<LuaHandler>> m_handlers;
};

// --- What the generated functions use ---

// The plugin whose script is calling.
static LuaPlugin *pluginOf(lua_State *L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "akashi.plugin");
    auto l_plugin = static_cast<LuaPlugin *>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return l_plugin;
}

static LuaHandler *keepHandler(lua_State *L, int f_index)
{
    return pluginOf(L)->addHandler(L, f_index);
}

static AkashiCommandContext *checkContext(lua_State *L)
{
    luaL_argcheck(L, lua_islightuserdata(L, 1), 1, "command context expected");
    return static_cast<AkashiCommandContext *>(lua_touserdata(L, 1));
}

// A function argument of the running call, for handlers that are done when
// the call is.
struct LuaArgument
{
    lua_State *state;
    int index;
};

// A list of strings, as C arrays. Something else than a table is an empty
// list.
class LuaTexts
{
  public:
    LuaTexts(lua_State *L, int f_index)
    {
        const int l_count = lua_istable(L, f_index) ? int(lua_rawlen(L, f_index)) : 0;
        for (int i = 1; i <= l_count; i++) {
            lua_rawgeti(L, f_index, i);
            size_t l_length = 0;
            const char *l_text = lua_tolstring(L, -1, &l_length);
            m_storage.push_back(QByteArray(l_text ? l_text : "", qsizetype(l_length)));
            lua_pop(L, 1);
        }
        for (const QByteArray &l_text : m_storage) {
            m_texts.push_back(l_text.constData());
            m_lengths.push_back(size_t(l_text.size()));
        }
    }

    int count() const { return int(m_texts.size()); }
    const char *const *texts() const { return m_texts.data(); }
    const size_t *lengths() const { return m_lengths.data(); }

  private:
    std::vector<QByteArray> m_storage;
    std::vector<const char *> m_texts;
    std::vector<size_t> m_lengths;
};

// A table with string keys, as C arrays.
class LuaFields
{
  public:
    LuaFields(lua_State *L, int f_index)
    {
        lua_pushnil(L);
        while (lua_next(L, f_index) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                m_key_storage.push_back(QByteArray(lua_tostring(L, -2)));
                m_value_storage.push_back(QByteArray(luaL_tolstring(L, -1, nullptr)));
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        for (size_t i = 0; i < m_key_storage.size(); i++) {
            m_keys.push_back(m_key_storage[i].constData());
            m_values.push_back(m_value_storage[i].constData());
        }
    }

    int count() const { return int(m_keys.size()); }
    const char *const *keys() const { return m_keys.data(); }
    const char *const *values() const { return m_values.data(); }

  private:
    std::vector<QByteArray> m_key_storage;
    std::vector<QByteArray> m_value_storage;
    std::vector<const char *> m_keys;
    std::vector<const char *> m_values;
};

// --- The server calling into a script ---

// Calls the function under its arguments on the stack. When it fails, the
// error goes to the log and the results are missing.
static bool callLua(lua_State *L, int f_argument_count, int f_result_count, const char *f_what)
{
    if (lua_pcall(L, f_argument_count, f_result_count, 0) == LUA_OK) {
        return true;
    }
    const char *l_error = lua_tostring(L, -1);
    qCWarning(luaHost).noquote() << "Error in a Lua" << f_what << "-" << (l_error ? l_error : "unknown");
    lua_pop(L, 1);
    return false;
}

static void pushFields(lua_State *L, int f_count, const char *const *f_keys, const char *const *f_values)
{
    lua_createtable(L, 0, f_count);
    for (int i = 0; i < f_count; i++) {
        lua_pushstring(L, f_values[i]);
        lua_setfield(L, -2, f_keys[i]);
    }
}

// Puts the handler's function on its stack.
static lua_State *pushHandler(void *f_data)
{
    const auto l_handler = static_cast<LuaHandler *>(f_data);
    lua_rawgeti(l_handler->state, LUA_REGISTRYINDEX, l_handler->function_ref);
    return l_handler->state;
}

static bool isFalse(lua_State *L)
{
    return lua_isboolean(L, -1) && !lua_toboolean(L, -1);
}

static void handleCommand(void *f_data, AkashiCommandContext *f_context, int f_argument_count, const char *const *f_arguments)
{
    lua_State *L = pushHandler(f_data);
    lua_pushlightuserdata(L, f_context);
    lua_createtable(L, f_argument_count, 0);
    for (int i = 0; i < f_argument_count; i++) {
        lua_pushstring(L, f_arguments[i]);
        lua_rawseti(L, -2, i + 1);
    }
    callLua(L, 2, 0, "command");
}

// A returned string is the new text, false drops the message.
static int handleFilter(void *f_data, const char *f_text, size_t f_text_length, AkashiFilterResult *f_result)
{
    lua_State *L = pushHandler(f_data);
    lua_pushlstring(L, f_text, f_text_length);
    if (!callLua(L, 1, 1, "text filter")) {
        return 1;
    }
    const bool l_keep = !isFalse(L);
    if (lua_isstring(L, -1)) {
        size_t l_length = 0;
        const char *l_text = lua_tolstring(L, -1, &l_length);
        akashi_filter_set_text(f_result, l_text, l_length);
    }
    lua_pop(L, 1);
    return l_keep;
}

// A "before" action refuses by returning the reason, or false.
static void handleRule(void *f_data, int f_client_identity_id, int f_area_id, int f_floor_id,
                       int f_value_count, const char *const *f_value_keys, const char *const *f_values,
                       int f_argument_count, const char *const *f_argument_keys, const char *const *f_arguments,
                       AkashiRuleResult *f_result)
{
    lua_State *L = pushHandler(f_data);
    lua_createtable(L, 0, 5);
    lua_pushinteger(L, f_client_identity_id);
    lua_setfield(L, -2, "client_identity_id");
    lua_pushinteger(L, f_area_id);
    lua_setfield(L, -2, "area_id");
    lua_pushinteger(L, f_floor_id);
    lua_setfield(L, -2, "floor_id");
    pushFields(L, f_value_count, f_value_keys, f_values);
    lua_setfield(L, -2, "payload");
    pushFields(L, f_argument_count, f_argument_keys, f_arguments);
    lua_setfield(L, -2, "args");
    if (!callLua(L, 1, 1, "rule action")) {
        return;
    }
    if (lua_isstring(L, -1)) {
        size_t l_length = 0;
        const char *l_reason = lua_tolstring(L, -1, &l_length);
        akashi_rule_refuse(f_result, l_reason, l_length);
    }
    else if (isFalse(L)) {
        akashi_rule_refuse(f_result, "", 0);
    }
    lua_pop(L, 1);
}

static void handleEvent(void *f_data, int f_count, const char *const *f_keys, const char *const *f_values)
{
    lua_State *L = pushHandler(f_data);
    pushFields(L, f_count, f_keys, f_values);
    callLua(L, 1, 0, "event handler");
}

static void handleTask(void *f_data)
{
    callLua(pushHandler(f_data), 0, 0, "task");
}

// A returned table holds the new fields, false drops the packet.
static int handlePacket(void *f_data, const char *f_header, size_t f_header_length,
                        int f_field_count, const char *const *f_fields, const size_t *f_field_lengths,
                        AkashiPacketResult *f_result)
{
    lua_State *L = pushHandler(f_data);
    lua_pushlstring(L, f_header, f_header_length);
    lua_createtable(L, f_field_count, 0);
    for (int i = 0; i < f_field_count; i++) {
        lua_pushlstring(L, f_fields[i], f_field_lengths[i]);
        lua_rawseti(L, -2, i + 1);
    }
    if (!callLua(L, 2, 1, "packet handler")) {
        return 1;
    }
    const bool l_keep = !isFalse(L);
    if (lua_istable(L, -1)) {
        const LuaTexts l_fields(L, lua_gettop(L));
        akashi_packet_set_fields(f_result, l_fields.count(), l_fields.texts(), l_fields.lengths());
    }
    lua_pop(L, 1);
    return l_keep;
}

static void handleRow(void *f_data, int f_count, const char *const *f_columns, const char *const *f_values)
{
    const auto l_function = static_cast<LuaArgument *>(f_data);
    lua_pushvalue(l_function->state, l_function->index);
    pushFields(l_function->state, f_count, f_columns, f_values);
    callLua(l_function->state, 1, 0, "row handler");
}

static int handleMigration(void *f_data)
{
    const auto l_function = static_cast<LuaArgument *>(f_data);
    lua_State *L = l_function->state;
    lua_pushvalue(L, l_function->index);
    if (!callLua(L, 0, 1, "migration")) {
        return 0;
    }
    const int l_done = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return l_done;
}

#include "lua_functions.inc"

LuaPlugin::LuaPlugin(akashi::PluginContext &f_context) :
    m_handle(akashi::scriptHandle(f_context)),
    m_state(luaL_newstate())
{
    luaL_openlibs(m_state);
    lua_pushlightuserdata(m_state, this);
    lua_setfield(m_state, LUA_REGISTRYINDEX, "akashi.plugin");
    luaL_newlib(m_state, s_functions);
    lua_setglobal(m_state, "akashi");
}

bool LuaPlugin::run(const QString &f_path)
{
    if (luaL_dofile(m_state, QFile::encodeName(f_path).constData()) == LUA_OK) {
        return true;
    }
    qCWarning(luaHost).noquote() << "Error in" << f_path << "-" << lua_tostring(m_state, -1);
    return false;
}

LuaHandler *LuaPlugin::addHandler(lua_State *L, int f_index)
{
    lua_pushvalue(L, f_index);
    const int l_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    // Always the main state: a coroutine that adds a handler can be gone by
    // the time the server calls it.
    m_handlers.push_back(std::make_unique<LuaHandler>(LuaHandler{m_state, l_ref}));
    return m_handlers.back().get();
}

class LuaScriptHost : public akashi::ScriptHost
{
  public:
    QString runtime() const override { return QStringLiteral("lua"); }

    QList<akashi::PluginInfo> findPlugins(const QString &f_plugin_dir) override
    {
        return akashi::findScriptPlugins(f_plugin_dir, runtime(), QStringLiteral("*.lua"));
    }

    bool startPlugin(akashi::PluginContext &f_context, const QString &f_entry_path) override
    {
        auto l_plugin = std::make_unique<LuaPlugin>(f_context);
        LuaPlugin *l_running = l_plugin.get();
        m_plugins[f_context.pluginId()] = std::move(l_plugin);
        return l_running->run(f_entry_path);
    }

    void stopPlugin(const QString &f_plugin_id) override { m_plugins.erase(f_plugin_id); }

  private:
    std::unordered_map<QString, std::unique_ptr<LuaPlugin>> m_plugins;
};

std::unique_ptr<akashi::ScriptHost> LuaHostPlugin::createScriptHost(akashi::PluginContext &f_context)
{
    f_context.setAbout(QStringLiteral("Runs the server's .lua plugins. Embeds " LUA_RELEASE " by PUC-Rio (MIT license)."));
    return std::make_unique<LuaScriptHost>();
}
