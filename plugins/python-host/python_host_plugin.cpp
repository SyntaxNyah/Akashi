// The stable ABI keeps one built plugin working across Python 3.x versions.
#define Py_LIMITED_API 0x030A0000
// Python before 3.13 wants this for lengths in PyArg_ParseTuple.
#define PY_SSIZE_T_CLEAN

// Python.h must come first, and a debug build must not demand the debug
// python library that plain installations do not ship.
#ifdef _DEBUG
#undef _DEBUG
#include <Python.h>
#define _DEBUG
#else
#include <Python.h>
#endif

#include "akashi/script_functions.h"
#include "akashi/server_script_functions.h"
#include "python_host_plugin.h"

#include <QByteArray>
#include <QFile>
#include <QLoggingCategory>

#include <unordered_map>
#include <vector>

static Q_LOGGING_CATEGORY(pythonHost, "akashi.scripting")

    class PythonPlugin;

// A Python callable the server can call later. It belongs to its plugin.
struct PythonHandler
{
    PyObject *callable = nullptr;
    PythonPlugin *plugin = nullptr;
};

// One running plugin: all of them share the interpreter, each with its own
// global names.
class PythonPlugin
{
  public:
    explicit PythonPlugin(akashi::PluginContext &f_context);
    ~PythonPlugin();

    PythonPlugin(const PythonPlugin &) = delete;
    PythonPlugin &operator=(const PythonPlugin &) = delete;

    AkashiPlugin *handle() const { return m_handle; }
    bool run(const QString &f_path);
    PythonHandler *addHandler(PyObject *f_callable);

  private:
    AkashiPlugin *m_handle;
    PyObject *m_globals;
    std::vector<std::unique_ptr<PythonHandler>> m_handlers;
};

// The plugin whose code runs right now. The interpreter is shared, so this
// is how a call into the server finds out who makes it.
static PythonPlugin *s_active_plugin = nullptr;

class ActivePlugin
{
  public:
    explicit ActivePlugin(PythonPlugin *f_plugin) :
        m_previous(s_active_plugin)
    {
        s_active_plugin = f_plugin;
    }
    ~ActivePlugin() { s_active_plugin = m_previous; }

    ActivePlugin(const ActivePlugin &) = delete;
    ActivePlugin &operator=(const ActivePlugin &) = delete;

  private:
    PythonPlugin *m_previous;
};

// --- What the generated functions use ---

// Null, with a Python error set, when no plugin is running.
static AkashiPlugin *activePlugin()
{
    if (!s_active_plugin) {
        PyErr_SetString(PyExc_RuntimeError, "only a running akashi plugin can call this");
        return nullptr;
    }
    return s_active_plugin->handle();
}

static PythonHandler *keepHandler(PyObject *f_callable)
{
    return s_active_plugin->addHandler(f_callable);
}

static bool checkCallable(PyObject *f_object)
{
    if (PyCallable_Check(f_object)) {
        return true;
    }
    PyErr_SetString(PyExc_TypeError, "the handler must be callable");
    return false;
}

static const char *s_context_name = "akashi.context";

static AkashiCommandContext *contextOf(PyObject *f_capsule)
{
    return static_cast<AkashiCommandContext *>(PyCapsule_GetPointer(f_capsule, s_context_name));
}

// A str, or the text of any other object. Empty with a Python error set when
// there is none.
static QByteArray textOf(PyObject *f_object)
{
    PyObject *l_text = PyObject_Str(f_object);
    if (!l_text) {
        return {};
    }
    Py_ssize_t l_length = 0;
    const char *l_utf8 = PyUnicode_AsUTF8AndSize(l_text, &l_length);
    const QByteArray l_result(l_utf8 ? l_utf8 : "", l_length);
    Py_DECREF(l_text);
    return l_result;
}

// A sequence of strings, as C arrays. Check PyErr_Occurred() after creating
// one.
class PythonTexts
{
  public:
    explicit PythonTexts(PyObject *f_sequence)
    {
        if (!f_sequence || f_sequence == Py_None) {
            return;
        }
        const Py_ssize_t l_count = PySequence_Size(f_sequence);
        for (Py_ssize_t i = 0; i < l_count; i++) {
            PyObject *l_item = PySequence_GetItem(f_sequence, i);
            if (!l_item) {
                return;
            }
            m_storage.push_back(textOf(l_item));
            Py_DECREF(l_item);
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

// A dict, as C arrays. Check PyErr_Occurred() after creating one.
class PythonFields
{
  public:
    explicit PythonFields(PyObject *f_dict)
    {
        PyObject *l_key = nullptr;
        PyObject *l_value = nullptr;
        Py_ssize_t l_position = 0;
        while (PyDict_Next(f_dict, &l_position, &l_key, &l_value)) {
            m_key_storage.push_back(textOf(l_key));
            m_value_storage.push_back(textOf(l_value));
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

static PyObject *makeText(const char *f_text, size_t f_length)
{
    return PyUnicode_DecodeUTF8(f_text, Py_ssize_t(f_length), "replace");
}

static PyObject *makeText(const char *f_text)
{
    return makeText(f_text, qstrlen(f_text));
}

static PyObject *makeDict(int f_count, const char *const *f_keys, const char *const *f_values)
{
    PyObject *l_dict = PyDict_New();
    for (int i = 0; i < f_count; i++) {
        PyObject *l_value = makeText(f_values[i]);
        PyDict_SetItemString(l_dict, f_keys[i], l_value);
        Py_DECREF(l_value);
    }
    return l_dict;
}

// Calls it with up to two arguments, which this takes over. Null when it
// failed; the error is in the server's output then.
static PyObject *call(PyObject *f_callable, PyObject *f_first = nullptr, PyObject *f_second = nullptr)
{
    PyObject *l_result = PyObject_CallFunctionObjArgs(f_callable, f_first, f_second, nullptr);
    if (!l_result) {
        PyErr_Print();
    }
    Py_XDECREF(f_first);
    Py_XDECREF(f_second);
    return l_result;
}

static PyObject *callHandler(void *f_data, PyObject *f_first = nullptr, PyObject *f_second = nullptr)
{
    const auto l_handler = static_cast<PythonHandler *>(f_data);
    const ActivePlugin l_active(l_handler->plugin);
    return call(l_handler->callable, f_first, f_second);
}

static void handleCommand(void *f_data, AkashiCommandContext *f_context, int f_argument_count, const char *const *f_arguments)
{
    PyObject *l_arguments = PyList_New(f_argument_count);
    for (int i = 0; i < f_argument_count; i++) {
        PyList_SetItem(l_arguments, i, makeText(f_arguments[i]));
    }
    PyObject *l_capsule = PyCapsule_New(f_context, s_context_name, nullptr);
    Py_INCREF(l_capsule);
    Py_XDECREF(callHandler(f_data, l_capsule, l_arguments));
    // A script that kept the context gets an error instead of a dangling
    // pointer.
    PyCapsule_SetName(l_capsule, "akashi.context of a finished command");
    Py_DECREF(l_capsule);
}

// A returned str is the new text, False drops the message.
static int handleFilter(void *f_data, const char *f_text, size_t f_text_length, AkashiFilterResult *f_result)
{
    PyObject *l_result = callHandler(f_data, makeText(f_text, f_text_length));
    if (!l_result) {
        return 1;
    }
    if (PyUnicode_Check(l_result)) {
        const QByteArray l_text = textOf(l_result);
        akashi_filter_set_text(f_result, l_text.constData(), size_t(l_text.size()));
    }
    const int l_keep = l_result != Py_False;
    Py_DECREF(l_result);
    return l_keep;
}

// A "before" action refuses by returning the reason, or False.
static void handleRule(void *f_data, int f_client_identity_id, int f_area_id, int f_floor_id,
                       int f_value_count, const char *const *f_value_keys, const char *const *f_values,
                       int f_argument_count, const char *const *f_argument_keys, const char *const *f_arguments,
                       AkashiRuleResult *f_result)
{
    PyObject *l_info = PyDict_New();
    const auto l_add = [l_info](const char *f_key, PyObject *f_value) {
        PyDict_SetItemString(l_info, f_key, f_value);
        Py_DECREF(f_value);
    };
    l_add("client_identity_id", PyLong_FromLong(f_client_identity_id));
    l_add("area_id", PyLong_FromLong(f_area_id));
    l_add("floor_id", PyLong_FromLong(f_floor_id));
    l_add("payload", makeDict(f_value_count, f_value_keys, f_values));
    l_add("args", makeDict(f_argument_count, f_argument_keys, f_arguments));

    PyObject *l_result = callHandler(f_data, l_info);
    if (!l_result) {
        return;
    }
    if (PyUnicode_Check(l_result)) {
        const QByteArray l_reason = textOf(l_result);
        akashi_rule_refuse(f_result, l_reason.constData(), size_t(l_reason.size()));
    }
    else if (l_result == Py_False) {
        akashi_rule_refuse(f_result, "", 0);
    }
    Py_DECREF(l_result);
}

static void handleEvent(void *f_data, int f_count, const char *const *f_keys, const char *const *f_values)
{
    Py_XDECREF(callHandler(f_data, makeDict(f_count, f_keys, f_values)));
}

static void handleTask(void *f_data)
{
    Py_XDECREF(callHandler(f_data));
}

// A returned list holds the new fields, False drops the packet.
static int handlePacket(void *f_data, const char *f_header, size_t f_header_length,
                        int f_field_count, const char *const *f_fields, const size_t *f_field_lengths,
                        AkashiPacketResult *f_result)
{
    PyObject *l_fields = PyList_New(f_field_count);
    for (int i = 0; i < f_field_count; i++) {
        PyList_SetItem(l_fields, i, makeText(f_fields[i], f_field_lengths[i]));
    }
    PyObject *l_result = callHandler(f_data, makeText(f_header, f_header_length), l_fields);
    if (!l_result) {
        return 1;
    }
    if (PyList_Check(l_result)) {
        const PythonTexts l_new_fields(l_result);
        if (PyErr_Occurred()) {
            PyErr_Print();
        }
        else {
            akashi_packet_set_fields(f_result, l_new_fields.count(), l_new_fields.texts(), l_new_fields.lengths());
        }
    }
    const int l_keep = l_result != Py_False;
    Py_DECREF(l_result);
    return l_keep;
}

// These two run during a call of the plugin, which is still the active one.

static void handleRow(void *f_data, int f_count, const char *const *f_columns, const char *const *f_values)
{
    Py_XDECREF(call(static_cast<PyObject *>(f_data), makeDict(f_count, f_columns, f_values)));
}

static int handleMigration(void *f_data)
{
    PyObject *l_result = call(static_cast<PyObject *>(f_data));
    const int l_done = l_result && PyObject_IsTrue(l_result) == 1;
    Py_XDECREF(l_result);
    return l_done;
}

#include "python_functions.inc"

PythonPlugin::PythonPlugin(akashi::PluginContext &f_context) :
    m_handle(akashi::scriptHandle(f_context)),
    m_globals(PyDict_New())
{
    PyDict_SetItemString(m_globals, "__builtins__", PyEval_GetBuiltins());
    PyObject *l_name = makeText(f_context.pluginId().toUtf8().constData());
    PyDict_SetItemString(m_globals, "__name__", l_name);
    Py_DECREF(l_name);
}

PythonPlugin::~PythonPlugin()
{
    // Dropping the last reference can run the script's own cleanup code.
    const ActivePlugin l_active(nullptr);
    for (const auto &l_handler : m_handlers) {
        Py_DECREF(l_handler->callable);
    }
    Py_DECREF(m_globals);
}

bool PythonPlugin::run(const QString &f_path)
{
    QFile l_file(f_path);
    if (!l_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCWarning(pythonHost).noquote() << "Could not open" << f_path;
        return false;
    }
    const QByteArray l_source = l_file.readAll();

    // The stable ABI has no PyRun_String, so this goes through Python's own
    // compile() and exec().
    const ActivePlugin l_active(this);
    PyObject *l_builtins = PyEval_GetBuiltins();
    PyObject *l_result = nullptr;
    PyObject *l_code = PyObject_CallFunction(PyDict_GetItemString(l_builtins, "compile"), "sss", l_source.constData(),
                                             f_path.toUtf8().constData(), "exec");
    if (l_code) {
        l_result = PyObject_CallFunction(PyDict_GetItemString(l_builtins, "exec"), "OO", l_code, m_globals);
        Py_DECREF(l_code);
    }
    if (!l_result) {
        PyErr_Print();
        qCWarning(pythonHost).noquote() << "Error in" << f_path;
        return false;
    }
    Py_DECREF(l_result);
    return true;
}

PythonHandler *PythonPlugin::addHandler(PyObject *f_callable)
{
    Py_INCREF(f_callable);
    m_handlers.push_back(std::make_unique<PythonHandler>(PythonHandler{f_callable, this}));
    return m_handlers.back().get();
}

static PyModuleDef s_module = {
    PyModuleDef_HEAD_INIT, "akashi", "What a plugin can do on the server.", -1,
    s_functions, nullptr, nullptr, nullptr, nullptr};

// Puts the akashi module where "import akashi" finds it. Not through
// PyImport_AppendInittab: Python keeps that table after it shuts down, and
// the entry would point into this library once it is unloaded.
static bool addModule()
{
    PyObject *l_module = PyModule_Create(&s_module);
    if (!l_module) {
        return false;
    }
    const bool l_added = PyDict_SetItemString(PyImport_GetModuleDict(), "akashi", l_module) == 0;
    Py_DECREF(l_module);
    return l_added;
}

class PythonScriptHost : public akashi::ScriptHost
{
  public:
    ~PythonScriptHost() override
    {
        m_plugins.clear();
        Py_FinalizeEx();
    }

    QString runtime() const override { return QStringLiteral("python"); }

    QList<akashi::PluginInfo> findPlugins(const QString &f_plugin_dir) override
    {
        return akashi::findScriptPlugins(f_plugin_dir, runtime(), QStringLiteral("*.py"));
    }

    bool startPlugin(akashi::PluginContext &f_context, const QString &f_entry_path) override
    {
        auto l_plugin = std::make_unique<PythonPlugin>(f_context);
        PythonPlugin *l_running = l_plugin.get();
        m_plugins[f_context.pluginId()] = std::move(l_plugin);
        return l_running->run(f_entry_path);
    }

    void stopPlugin(const QString &f_plugin_id) override { m_plugins.erase(f_plugin_id); }

  private:
    std::unordered_map<QString, std::unique_ptr<PythonPlugin>> m_plugins;
};

std::unique_ptr<akashi::ScriptHost> PythonHostPlugin::createScriptHost(akashi::PluginContext &f_context)
{
    Py_Initialize();
    if (!addModule()) {
        PyErr_Print();
        qCWarning(pythonHost) << "Could not create the akashi module for Python";
        Py_FinalizeEx();
        return nullptr;
    }
    f_context.setAbout(QStringLiteral("Runs the server's .py plugins on Python %1 by the Python Software Foundation (PSF license).")
                           .arg(QString::fromUtf8(Py_GetVersion()).section(QLatin1Char(' '), 0, 0)));
    return std::make_unique<PythonScriptHost>();
}
