// AI-generated: written by Claude.
// Written by src/scripts/generate.py; change the list of functions instead.
// Part of python_host_plugin.cpp, which has the helpers used here.

// clang-format off

static PyObject *python_register_command(PyObject *, PyObject *f_args)
{
    const char *l_name = nullptr;
    Py_ssize_t l_name_length = 0;
    const char *l_usage = nullptr;
    Py_ssize_t l_usage_length = 0;
    const char *l_description = nullptr;
    Py_ssize_t l_description_length = 0;
    PyObject *l_handler = nullptr;
    const char *l_permission = "";
    Py_ssize_t l_permission_length = 0;
    int l_min_args = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#s#O|s#i:register_command", &l_name, &l_name_length, &l_usage, &l_usage_length, &l_description, &l_description_length, &l_handler, &l_permission, &l_permission_length, &l_min_args)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    if (!akashi_register_command(l_plugin, l_name, size_t(l_name_length), l_usage, size_t(l_usage_length), l_description, size_t(l_description_length), handleCommand, keepHandler(l_handler), l_permission, size_t(l_permission_length), l_min_args)) {
        PyErr_SetString(PyExc_ValueError, "register_command: the name is taken or invalid, or \"commands\" is missing from the plugin's \"uses\" list");
        return nullptr;
    }
    Py_RETURN_TRUE;
}

static PyObject *python_log(PyObject *, PyObject *f_args)
{
    const char *l_text = nullptr;
    Py_ssize_t l_text_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#:log", &l_text, &l_text_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_log(l_plugin, l_text, size_t(l_text_length));
    Py_RETURN_NONE;
}

static PyObject *python_config_declare(PyObject *, PyObject *f_args)
{
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    const char *l_type = nullptr;
    Py_ssize_t l_type_length = 0;
    const char *l_default_value = "";
    Py_ssize_t l_default_value_length = 0;
    const char *l_description = "";
    Py_ssize_t l_description_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#|s#s#:config_declare", &l_key, &l_key_length, &l_type, &l_type_length, &l_default_value, &l_default_value_length, &l_description, &l_description_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_config_declare(l_plugin, l_key, size_t(l_key_length), l_type, size_t(l_type_length), l_default_value, size_t(l_default_value_length), l_description, size_t(l_description_length)));
}

static PyObject *python_config_get(PyObject *, PyObject *f_args)
{
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    const char *l_fallback = "";
    Py_ssize_t l_fallback_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#|s#:config_get", &l_key, &l_key_length, &l_fallback, &l_fallback_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_config_get(l_plugin, l_key, size_t(l_key_length), l_fallback, size_t(l_fallback_length), &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_config_set(PyObject *, PyObject *f_args)
{
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    const char *l_value = nullptr;
    Py_ssize_t l_value_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#:config_set", &l_key, &l_key_length, &l_value, &l_value_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_config_set(l_plugin, l_key, size_t(l_key_length), l_value, size_t(l_value_length)));
}

static PyObject *python_fs_read(PyObject *, PyObject *f_args)
{
    const char *l_path = nullptr;
    Py_ssize_t l_path_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#:fs_read", &l_path, &l_path_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_fs_read(l_plugin, l_path, size_t(l_path_length), &l_length);
    return PyBytes_FromStringAndSize(l_value, Py_ssize_t(l_length));
}

static PyObject *python_fs_write(PyObject *, PyObject *f_args)
{
    const char *l_path = nullptr;
    Py_ssize_t l_path_length = 0;
    const char *l_data = nullptr;
    Py_ssize_t l_data_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#y#:fs_write", &l_path, &l_path_length, &l_data, &l_data_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_fs_write(l_plugin, l_path, size_t(l_path_length), l_data, size_t(l_data_length)));
}

static PyObject *python_fs_exists(PyObject *, PyObject *f_args)
{
    const char *l_path = nullptr;
    Py_ssize_t l_path_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#:fs_exists", &l_path, &l_path_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_fs_exists(l_plugin, l_path, size_t(l_path_length)));
}

static PyObject *python_register_text_filter(PyObject *, PyObject *f_args)
{
    const char *l_id = nullptr;
    Py_ssize_t l_id_length = 0;
    int l_order = 0;
    int l_always_active = 0;
    PyObject *l_handler = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#ipO:register_text_filter", &l_id, &l_id_length, &l_order, &l_always_active, &l_handler)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    if (!akashi_register_text_filter(l_plugin, l_id, size_t(l_id_length), l_order, l_always_active, handleFilter, keepHandler(l_handler))) {
        PyErr_SetString(PyExc_ValueError, "register_text_filter: the id is taken or invalid, or \"text-filters\" is missing from the plugin's \"uses\" list");
        return nullptr;
    }
    Py_RETURN_TRUE;
}

static PyObject *python_register_rule(PyObject *, PyObject *f_args)
{
    const char *l_name = nullptr;
    Py_ssize_t l_name_length = 0;
    const char *l_step = nullptr;
    Py_ssize_t l_step_length = 0;
    PyObject *l_handler = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#s#O:register_rule", &l_name, &l_name_length, &l_step, &l_step_length, &l_handler)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    if (!akashi_register_rule(l_plugin, l_name, size_t(l_name_length), l_step, size_t(l_step_length), handleAction, keepHandler(l_handler))) {
        PyErr_SetString(PyExc_ValueError, "register_rule: the name is taken or invalid, or the step is none of \"change\", \"check\" and \"done\", or \"rules\" is missing from the plugin's \"uses\" list");
        return nullptr;
    }
    Py_RETURN_TRUE;
}

static PyObject *python_register_console_action(PyObject *, PyObject *f_args)
{
    const char *l_title = nullptr;
    Py_ssize_t l_title_length = 0;
    PyObject *l_handler = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#O:register_console_action", &l_title, &l_title_length, &l_handler)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_register_console_action(l_plugin, l_title, size_t(l_title_length), handleTask, keepHandler(l_handler)));
}

static PyObject *python_register_permission(PyObject *, PyObject *f_args)
{
    const char *l_id = nullptr;
    Py_ssize_t l_id_length = 0;
    const char *l_display_name = nullptr;
    Py_ssize_t l_display_name_length = 0;
    const char *l_category = nullptr;
    Py_ssize_t l_category_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#s#:register_permission", &l_id, &l_id_length, &l_display_name, &l_display_name_length, &l_category, &l_category_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_register_permission(l_plugin, l_id, size_t(l_id_length), l_display_name, size_t(l_display_name_length), l_category, size_t(l_category_length)));
}

static PyObject *python_register_outbound_interceptor(PyObject *, PyObject *f_args)
{
    const char *l_header = nullptr;
    Py_ssize_t l_header_length = 0;
    int l_order = 0;
    PyObject *l_handler = nullptr;
    if (!PyArg_ParseTuple(f_args, "z#iO:register_outbound_interceptor", &l_header, &l_header_length, &l_order, &l_handler)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_register_outbound_interceptor(l_plugin, l_header, size_t(l_header_length), l_order, handlePacket, keepHandler(l_handler)));
}

static PyObject *python_register_action_hook(PyObject *, PyObject *f_args)
{
    const char *l_action = nullptr;
    Py_ssize_t l_action_length = 0;
    const char *l_step = nullptr;
    Py_ssize_t l_step_length = 0;
    PyObject *l_handler = nullptr;
    int l_order = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#O|i:register_action_hook", &l_action, &l_action_length, &l_step, &l_step_length, &l_handler, &l_order)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    if (!akashi_register_action_hook(l_plugin, l_action, size_t(l_action_length), l_step, size_t(l_step_length), handleAction, keepHandler(l_handler), l_order)) {
        PyErr_SetString(PyExc_ValueError, "register_action_hook: there is no such action, or the step is none of \"change\", \"check\" and \"done\", or \"actions\" is missing from the plugin's \"uses\" list");
        return nullptr;
    }
    Py_RETURN_TRUE;
}

static PyObject *python_perform_action(PyObject *, PyObject *f_args)
{
    const char *l_action = nullptr;
    Py_ssize_t l_action_length = 0;
    int l_area_id = 0;
    PyObject *l_values_dict = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#iO!:perform_action", &l_action, &l_action_length, &l_area_id, &PyDict_Type, &l_values_dict)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    const PythonFields l_values(l_values_dict);
    if (PyErr_Occurred()) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_perform_action(l_plugin, l_action, size_t(l_action_length), l_area_id, l_values.count(), l_values.keys(), l_values.values(), &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_perform_action_for(PyObject *, PyObject *f_args)
{
    int l_client_identity_id = 0;
    const char *l_action = nullptr;
    Py_ssize_t l_action_length = 0;
    PyObject *l_values_dict = nullptr;
    if (!PyArg_ParseTuple(f_args, "is#O!:perform_action_for", &l_client_identity_id, &l_action, &l_action_length, &PyDict_Type, &l_values_dict)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    const PythonFields l_values(l_values_dict);
    if (PyErr_Occurred()) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_perform_action_for(l_plugin, l_client_identity_id, l_action, size_t(l_action_length), l_values.count(), l_values.keys(), l_values.values(), &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_subscribe_event(PyObject *, PyObject *f_args)
{
    const char *l_name = nullptr;
    Py_ssize_t l_name_length = 0;
    PyObject *l_handler = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#O:subscribe_event", &l_name, &l_name_length, &l_handler)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_subscribe_event(l_plugin, l_name, size_t(l_name_length), handleEvent, keepHandler(l_handler)));
}

static PyObject *python_publish_event(PyObject *, PyObject *f_args)
{
    const char *l_name = nullptr;
    Py_ssize_t l_name_length = 0;
    PyObject *l_values_dict = nullptr;
    int l_area_id = -1;
    if (!PyArg_ParseTuple(f_args, "s#O!|i:publish_event", &l_name, &l_name_length, &PyDict_Type, &l_values_dict, &l_area_id)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    const PythonFields l_values(l_values_dict);
    if (PyErr_Occurred()) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_publish_event(l_plugin, l_name, size_t(l_name_length), l_values.count(), l_values.keys(), l_values.values(), l_area_id));
}

static PyObject *python_grant(PyObject *, PyObject *f_args)
{
    const char *l_permission = nullptr;
    Py_ssize_t l_permission_length = 0;
    const char *l_audience = nullptr;
    Py_ssize_t l_audience_length = 0;
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#s#:grant", &l_permission, &l_permission_length, &l_audience, &l_audience_length, &l_key, &l_key_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_grant(l_plugin, l_permission, size_t(l_permission_length), l_audience, size_t(l_audience_length), l_key, size_t(l_key_length)));
}

static PyObject *python_revoke(PyObject *, PyObject *f_args)
{
    const char *l_permission = nullptr;
    Py_ssize_t l_permission_length = 0;
    const char *l_audience = nullptr;
    Py_ssize_t l_audience_length = 0;
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#s#:revoke", &l_permission, &l_permission_length, &l_audience, &l_audience_length, &l_key, &l_key_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_revoke(l_plugin, l_permission, size_t(l_permission_length), l_audience, size_t(l_audience_length), l_key, size_t(l_key_length)));
}

static PyObject *python_console_print(PyObject *, PyObject *f_args)
{
    const char *l_text = nullptr;
    Py_ssize_t l_text_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#:console_print", &l_text, &l_text_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_console_print(l_plugin, l_text, size_t(l_text_length));
    Py_RETURN_NONE;
}

static PyObject *python_sql_exec(PyObject *, PyObject *f_args)
{
    const char *l_sql = nullptr;
    Py_ssize_t l_sql_length = 0;
    PyObject *l_params_list = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#|O:sql_exec", &l_sql, &l_sql_length, &l_params_list)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    const PythonTexts l_params(l_params_list);
    if (PyErr_Occurred()) {
        return nullptr;
    }
    return PyLong_FromLong(akashi_sql_exec(l_plugin, l_sql, size_t(l_sql_length), l_params.count(), l_params.texts(), l_params.lengths()));
}

static PyObject *python_sql_query(PyObject *, PyObject *f_args)
{
    const char *l_sql = nullptr;
    Py_ssize_t l_sql_length = 0;
    PyObject *l_row_handler = nullptr;
    PyObject *l_params_list = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#O|O:sql_query", &l_sql, &l_sql_length, &l_row_handler, &l_params_list)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_row_handler)) {
        return nullptr;
    }
    const PythonTexts l_params(l_params_list);
    if (PyErr_Occurred()) {
        return nullptr;
    }
    return PyLong_FromLong(akashi_sql_query(l_plugin, l_sql, size_t(l_sql_length), handleRow, l_row_handler, l_params.count(), l_params.texts(), l_params.lengths()));
}

static PyObject *python_sql_migrate(PyObject *, PyObject *f_args)
{
    int l_version = 0;
    PyObject *l_handler = nullptr;
    if (!PyArg_ParseTuple(f_args, "iO:sql_migrate", &l_version, &l_handler)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_sql_migrate(l_plugin, l_version, handleMigration, l_handler));
}

static PyObject *python_sql_read(PyObject *, PyObject *f_args)
{
    const char *l_source = nullptr;
    Py_ssize_t l_source_length = 0;
    const char *l_sql = nullptr;
    Py_ssize_t l_sql_length = 0;
    PyObject *l_row_handler = nullptr;
    PyObject *l_params_list = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#s#O|O:sql_read", &l_source, &l_source_length, &l_sql, &l_sql_length, &l_row_handler, &l_params_list)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_row_handler)) {
        return nullptr;
    }
    const PythonTexts l_params(l_params_list);
    if (PyErr_Occurred()) {
        return nullptr;
    }
    return PyLong_FromLong(akashi_sql_read(l_plugin, l_source, size_t(l_source_length), l_sql, size_t(l_sql_length), handleRow, l_row_handler, l_params.count(), l_params.texts(), l_params.lengths()));
}

static PyObject *python_schedule_repeating(PyObject *, PyObject *f_args)
{
    const char *l_job_id = nullptr;
    Py_ssize_t l_job_id_length = 0;
    const char *l_day = nullptr;
    Py_ssize_t l_day_length = 0;
    const char *l_time = nullptr;
    Py_ssize_t l_time_length = 0;
    PyObject *l_handler = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#s#s#O:schedule_repeating", &l_job_id, &l_job_id_length, &l_day, &l_day_length, &l_time, &l_time_length, &l_handler)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_schedule_repeating(l_plugin, l_job_id, size_t(l_job_id_length), l_day, size_t(l_day_length), l_time, size_t(l_time_length), handleTask, keepHandler(l_handler)));
}

static PyObject *python_schedule_once(PyObject *, PyObject *f_args)
{
    const char *l_job_id = nullptr;
    Py_ssize_t l_job_id_length = 0;
    const char *l_when = nullptr;
    Py_ssize_t l_when_length = 0;
    PyObject *l_handler = nullptr;
    if (!PyArg_ParseTuple(f_args, "s#s#O:schedule_once", &l_job_id, &l_job_id_length, &l_when, &l_when_length, &l_handler)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    if (!checkCallable(l_handler)) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_schedule_once(l_plugin, l_job_id, size_t(l_job_id_length), l_when, size_t(l_when_length), handleTask, keepHandler(l_handler)));
}

static PyObject *python_schedule_cancel(PyObject *, PyObject *f_args)
{
    const char *l_job_id = nullptr;
    Py_ssize_t l_job_id_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#:schedule_cancel", &l_job_id, &l_job_id_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_schedule_cancel(l_plugin, l_job_id, size_t(l_job_id_length));
    Py_RETURN_NONE;
}

static PyObject *python_schedule_next_run(PyObject *, PyObject *f_args)
{
    const char *l_job_id = nullptr;
    Py_ssize_t l_job_id_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#:schedule_next_run", &l_job_id, &l_job_id_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_schedule_next_run(l_plugin, l_job_id, size_t(l_job_id_length), &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_area_get(PyObject *, PyObject *f_args)
{
    int l_area_id = 0;
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    if (!PyArg_ParseTuple(f_args, "is#:area_get", &l_area_id, &l_key, &l_key_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_area_get(l_plugin, l_area_id, l_key, size_t(l_key_length), &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_area_set(PyObject *, PyObject *f_args)
{
    int l_area_id = 0;
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    const char *l_value = nullptr;
    Py_ssize_t l_value_length = 0;
    if (!PyArg_ParseTuple(f_args, "is#s#:area_set", &l_area_id, &l_key, &l_key_length, &l_value, &l_value_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_area_set(l_plugin, l_area_id, l_key, size_t(l_key_length), l_value, size_t(l_value_length)));
}

static PyObject *python_floor_get(PyObject *, PyObject *f_args)
{
    int l_floor_id = 0;
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    if (!PyArg_ParseTuple(f_args, "is#:floor_get", &l_floor_id, &l_key, &l_key_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_floor_get(l_plugin, l_floor_id, l_key, size_t(l_key_length), &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_world_area_count(PyObject *, PyObject *)
{
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyLong_FromLong(akashi_world_area_count(l_plugin));
}

static PyObject *python_world_floor_count(PyObject *, PyObject *)
{
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyLong_FromLong(akashi_world_floor_count(l_plugin));
}

static PyObject *python_discord_begin(PyObject *, PyObject *)
{
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_discord_begin(l_plugin);
    Py_RETURN_NONE;
}

static PyObject *python_discord_set(PyObject *, PyObject *f_args)
{
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    const char *l_value = nullptr;
    Py_ssize_t l_value_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#:discord_set", &l_key, &l_key_length, &l_value, &l_value_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_discord_set(l_plugin, l_key, size_t(l_key_length), l_value, size_t(l_value_length));
    Py_RETURN_NONE;
}

static PyObject *python_discord_embed_begin(PyObject *, PyObject *)
{
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_discord_embed_begin(l_plugin);
    Py_RETURN_NONE;
}

static PyObject *python_discord_embed_set(PyObject *, PyObject *f_args)
{
    const char *l_key = nullptr;
    Py_ssize_t l_key_length = 0;
    const char *l_value = nullptr;
    Py_ssize_t l_value_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#:discord_embed_set", &l_key, &l_key_length, &l_value, &l_value_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_discord_embed_set(l_plugin, l_key, size_t(l_key_length), l_value, size_t(l_value_length));
    Py_RETURN_NONE;
}

static PyObject *python_discord_embed_footer(PyObject *, PyObject *f_args)
{
    const char *l_text = nullptr;
    Py_ssize_t l_text_length = 0;
    const char *l_icon_url = "";
    Py_ssize_t l_icon_url_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#|s#:discord_embed_footer", &l_text, &l_text_length, &l_icon_url, &l_icon_url_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_discord_embed_footer(l_plugin, l_text, size_t(l_text_length), l_icon_url, size_t(l_icon_url_length));
    Py_RETURN_NONE;
}

static PyObject *python_discord_embed_author(PyObject *, PyObject *f_args)
{
    const char *l_name = nullptr;
    Py_ssize_t l_name_length = 0;
    const char *l_url = "";
    Py_ssize_t l_url_length = 0;
    const char *l_icon_url = "";
    Py_ssize_t l_icon_url_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#|s#s#:discord_embed_author", &l_name, &l_name_length, &l_url, &l_url_length, &l_icon_url, &l_icon_url_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_discord_embed_author(l_plugin, l_name, size_t(l_name_length), l_url, size_t(l_url_length), l_icon_url, size_t(l_icon_url_length));
    Py_RETURN_NONE;
}

static PyObject *python_discord_embed_field(PyObject *, PyObject *f_args)
{
    const char *l_name = nullptr;
    Py_ssize_t l_name_length = 0;
    const char *l_value = nullptr;
    Py_ssize_t l_value_length = 0;
    int l_is_inline = 0;
    if (!PyArg_ParseTuple(f_args, "s#s#|p:discord_embed_field", &l_name, &l_name_length, &l_value, &l_value_length, &l_is_inline)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_discord_embed_field(l_plugin, l_name, size_t(l_name_length), l_value, size_t(l_value_length), l_is_inline);
    Py_RETURN_NONE;
}

static PyObject *python_discord_embed_end(PyObject *, PyObject *)
{
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    akashi_discord_embed_end(l_plugin);
    Py_RETURN_NONE;
}

static PyObject *python_discord_post(PyObject *, PyObject *f_args)
{
    const char *l_url = nullptr;
    Py_ssize_t l_url_length = 0;
    if (!PyArg_ParseTuple(f_args, "s#:discord_post", &l_url, &l_url_length)) {
        return nullptr;
    }
    AkashiPlugin *l_plugin = activePlugin();
    if (!l_plugin) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_discord_post(l_plugin, l_url, size_t(l_url_length)));
}

static PyObject *python_reply(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    const char *l_text = nullptr;
    Py_ssize_t l_text_length = 0;
    if (!PyArg_ParseTuple(f_args, "Os#:reply", &l_capsule, &l_text, &l_text_length)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    akashi_reply(l_context, l_text, size_t(l_text_length));
    Py_RETURN_NONE;
}

static PyObject *python_can_perform(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    const char *l_permission = nullptr;
    Py_ssize_t l_permission_length = 0;
    if (!PyArg_ParseTuple(f_args, "Os#:can_perform", &l_capsule, &l_permission, &l_permission_length)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_can_perform(l_context, l_permission, size_t(l_permission_length)));
}

static PyObject *python_reply_to_area(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    const char *l_text = nullptr;
    Py_ssize_t l_text_length = 0;
    if (!PyArg_ParseTuple(f_args, "Os#:reply_to_area", &l_capsule, &l_text, &l_text_length)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    akashi_reply_to_area(l_context, l_text, size_t(l_text_length));
    Py_RETURN_NONE;
}

static PyObject *python_client_identity_id(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    if (!PyArg_ParseTuple(f_args, "O:client_identity_id", &l_capsule)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyLong_FromLong(akashi_client_identity_id(l_context));
}

static PyObject *python_area_id(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    if (!PyArg_ParseTuple(f_args, "O:area_id", &l_capsule)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyLong_FromLong(akashi_area_id(l_context));
}

static PyObject *python_player_name(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    if (!PyArg_ParseTuple(f_args, "O:player_name", &l_capsule)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_player_name(l_context, &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_character(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    if (!PyArg_ParseTuple(f_args, "O:character", &l_capsule)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_character(l_context, &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_area_name(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    if (!PyArg_ParseTuple(f_args, "O:area_name", &l_capsule)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    size_t l_length = 0;
    const char *l_value = akashi_area_name(l_context, &l_length);
    return PyUnicode_DecodeUTF8(l_value, Py_ssize_t(l_length), "replace");
}

static PyObject *python_is_authenticated(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    if (!PyArg_ParseTuple(f_args, "O:is_authenticated", &l_capsule)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_is_authenticated(l_context));
}

static PyObject *python_target_id(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    int l_argument = 0;
    if (!PyArg_ParseTuple(f_args, "Oi:target_id", &l_capsule, &l_argument)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyLong_FromLong(akashi_target_id(l_context, l_argument));
}

static PyObject *python_target_reply(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    int l_argument = 0;
    const char *l_text = nullptr;
    Py_ssize_t l_text_length = 0;
    if (!PyArg_ParseTuple(f_args, "Ois#:target_reply", &l_capsule, &l_argument, &l_text, &l_text_length)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_target_reply(l_context, l_argument, l_text, size_t(l_text_length)));
}

static PyObject *python_target_has_sanction(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    int l_argument = 0;
    const char *l_sanction_id = nullptr;
    Py_ssize_t l_sanction_id_length = 0;
    if (!PyArg_ParseTuple(f_args, "Ois#:target_has_sanction", &l_capsule, &l_argument, &l_sanction_id, &l_sanction_id_length)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_target_has_sanction(l_context, l_argument, l_sanction_id, size_t(l_sanction_id_length)));
}

static PyObject *python_target_set_sanction(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    int l_argument = 0;
    const char *l_sanction_id = nullptr;
    Py_ssize_t l_sanction_id_length = 0;
    int l_active = 0;
    if (!PyArg_ParseTuple(f_args, "Ois#p:target_set_sanction", &l_capsule, &l_argument, &l_sanction_id, &l_sanction_id_length, &l_active)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_target_set_sanction(l_context, l_argument, l_sanction_id, size_t(l_sanction_id_length), l_active));
}

static PyObject *python_target_change_area(PyObject *, PyObject *f_args)
{
    PyObject *l_capsule = nullptr;
    int l_argument = 0;
    int l_area_id = 0;
    if (!PyArg_ParseTuple(f_args, "Oii:target_change_area", &l_capsule, &l_argument, &l_area_id)) {
        return nullptr;
    }
    AkashiCommandContext *l_context = contextOf(l_capsule);
    if (!l_context) {
        return nullptr;
    }
    return PyBool_FromLong(akashi_target_change_area(l_context, l_argument, l_area_id));
}

static PyMethodDef s_functions[] = {
    {"register_command", python_register_command, METH_VARARGS, "register_command(name, usage, description, handler, permission='', min_args=0): Adds a chat command. The handler gets the command context and the list of arguments."},
    {"log", python_log, METH_VARARGS, "log(text): Writes one line to the program's own output."},
    {"config_declare", python_config_declare, METH_VARARGS, "config_declare(key, type, default_value='', description=''): Declares a setting in the plugin's settings file. The type is string, int, bool or double."},
    {"config_get", python_config_get, METH_VARARGS, "config_get(key, fallback=''): Reads a setting as text. The fallback is for a setting that is neither declared nor in the file."},
    {"config_set", python_config_set, METH_VARARGS, "config_set(key, value): Changes a setting and saves it."},
    {"fs_read", python_fs_read, METH_VARARGS, "fs_read(path): Reads a file from the plugin's own folder; empty when there is none."},
    {"fs_write", python_fs_write, METH_VARARGS, "fs_write(path, data): Writes a file in the plugin's own folder."},
    {"fs_exists", python_fs_exists, METH_VARARGS, "fs_exists(path): Tells whether a file exists in the plugin's own folder."},
    {"register_text_filter", python_register_text_filter, METH_VARARGS, "register_text_filter(id, order, always_active, handler): Adds a filter for IC messages; a lower order runs earlier. The handler returns the new text, false to drop the message, or nothing to keep it. A filter that is not always active runs only for players with the sanction of the same name."},
    {"register_rule", python_register_rule, METH_VARARGS, "register_rule(name, step, handler): Adds a rule that owners can attach to areas and floors. It joins an action like register_action_hook, but only where it is attached; one for \"done\" also works for events. The handler gets the settings it was attached with as a second table."},
    {"register_console_action", python_register_console_action, METH_VARARGS, "register_console_action(title, handler): Adds a task to the server's console menu."},
    {"register_permission", python_register_permission, METH_VARARGS, "register_permission(id, display_name, category): Adds a permission the server owner can hand out."},
    {"register_outbound_interceptor", python_register_outbound_interceptor, METH_VARARGS, "register_outbound_interceptor(header, order, handler): Sees packets with this header on their way out, or every packet without one; a lower order runs earlier. The handler gets the header and the list of fields, and returns a new list, false to drop the packet, or nothing to keep it."},
    {"register_action_hook", python_register_action_hook, METH_VARARGS, "register_action_hook(action, step, handler, order=0): Joins a step of an action like \"play_music\", in every area; a lower order runs earlier. The handler gets a table of who does it and the values of the action. For \"change\" it returns a table of the values it wants to be different, for \"check\" the reason to refuse it, or false for a stock one. For \"done\" it has happened already."},
    {"perform_action", python_perform_action, METH_VARARGS, "perform_action(action, area_id, values): Does something in an area, under the name of the plugin. Values that are left out keep their defaults. Returns why it was refused; empty when it was done."},
    {"perform_action_for", python_perform_action_for, METH_VARARGS, "perform_action_for(client_identity_id, action, values): Does something as a player, who needs the permission for it and has to keep to the area rules. Returns why it was refused; empty when it was done."},
    {"subscribe_event", python_subscribe_event, METH_VARARGS, "subscribe_event(name, handler): Calls the handler with who did it and the event's values whenever the event happens."},
    {"publish_event", python_publish_event, METH_VARARGS, "publish_event(name, values, area_id=-1): Tells everyone who listens to this event that it happened; with an area its rules hear of it too. Values arrive as text."},
    {"grant", python_grant, METH_VARARGS, "grant(permission, audience, key): Grants a permission until the plugin stops: to a \"person\" by IPID, or to a \"role\" by its id."},
    {"revoke", python_revoke, METH_VARARGS, "revoke(permission, audience, key): Takes back exactly this grant, if this plugin gave it."},
    {"console_print", python_console_print, METH_VARARGS, "console_print(text): Prints to the operator who started the running console task."},
    {"sql_exec", python_sql_exec, METH_VARARGS, "sql_exec(sql, params=()): Runs a statement on the plugin's own database and returns how many rows it changed, or -1 when it failed."},
    {"sql_query", python_sql_query, METH_VARARGS, "sql_query(sql, row_handler, params=()): Calls the handler with every row a query on the plugin's own database finds, and returns how many there were, or -1 when it failed."},
    {"sql_migrate", python_sql_migrate, METH_VARARGS, "sql_migrate(version, handler): Runs the handler when the plugin's database is older than this version. The handler returns true when the database is up to date; otherwise its changes are undone."},
    {"sql_read", python_sql_read, METH_VARARGS, "sql_read(source, sql, row_handler, params=()): Like sql_query, but reads the server's database (\"main\") or the one of another plugin, by its id."},
    {"schedule_repeating", python_schedule_repeating, METH_VARARGS, "schedule_repeating(job_id, day, time, handler): Runs the handler at a time like \"18:30\", every day with \"daily\" or on a weekday by its name."},
    {"schedule_once", python_schedule_once, METH_VARARGS, "schedule_once(job_id, when, handler): Runs the handler one time: after a duration like \"1d12h\", on a weekday, or at a date like \"01.01.2028 18:00\"."},
    {"schedule_cancel", python_schedule_cancel, METH_VARARGS, "schedule_cancel(job_id): Cancels a job of this plugin."},
    {"schedule_next_run", python_schedule_next_run, METH_VARARGS, "schedule_next_run(job_id): Tells when a job runs next, as \"yyyy-MM-dd hh:mm\"; empty when it does not."},
    {"area_get", python_area_get, METH_VARARGS, "area_get(area_id, key): Reads an area property such as \"name\", \"status\" or \"player_count\"."},
    {"area_set", python_area_set, METH_VARARGS, "area_set(area_id, key, value): Changes an area property that can be changed."},
    {"floor_get", python_floor_get, METH_VARARGS, "floor_get(floor_id, key): Reads a floor property; the only one is \"name\"."},
    {"world_area_count", python_world_area_count, METH_NOARGS, "world_area_count(): The number of areas."},
    {"world_floor_count", python_world_floor_count, METH_NOARGS, "world_floor_count(): The number of floors."},
    {"discord_begin", python_discord_begin, METH_NOARGS, "discord_begin(): Starts a message. A plugin works on one message at a time."},
    {"discord_set", python_discord_set, METH_VARARGS, "discord_set(key, value): Sets the message's content, username, avatar_url or tts."},
    {"discord_embed_begin", python_discord_embed_begin, METH_NOARGS, "discord_embed_begin(): Starts an embed in the message."},
    {"discord_embed_set", python_discord_embed_set, METH_VARARGS, "discord_embed_set(key, value): Sets the embed's title, description, url, color, timestamp, image or thumbnail."},
    {"discord_embed_footer", python_discord_embed_footer, METH_VARARGS, "discord_embed_footer(text, icon_url=''): Sets the embed's footer."},
    {"discord_embed_author", python_discord_embed_author, METH_VARARGS, "discord_embed_author(name, url='', icon_url=''): Sets the embed's author."},
    {"discord_embed_field", python_discord_embed_field, METH_VARARGS, "discord_embed_field(name, value, is_inline=False): Adds a field to the embed."},
    {"discord_embed_end", python_discord_embed_end, METH_NOARGS, "discord_embed_end(): Finishes the embed."},
    {"discord_post", python_discord_post, METH_VARARGS, "discord_post(url): Sends the message to a webhook."},
    {"reply", python_reply, METH_VARARGS, "reply(context, text): Answers whoever ran the command."},
    {"can_perform", python_can_perform, METH_VARARGS, "can_perform(context, permission): Whether whoever ran the command has a permission."},
    {"reply_to_area", python_reply_to_area, METH_VARARGS, "reply_to_area(context, text): Answers everyone in the area of whoever ran the command."},
    {"client_identity_id", python_client_identity_id, METH_VARARGS, "client_identity_id(context): The number of whoever ran the command."},
    {"area_id", python_area_id, METH_VARARGS, "area_id(context): The area they are in."},
    {"player_name", python_player_name, METH_VARARGS, "player_name(context): Their OOC name."},
    {"character", python_character, METH_VARARGS, "character(context): Their character."},
    {"area_name", python_area_name, METH_VARARGS, "area_name(context): The name of the area they are in."},
    {"is_authenticated", python_is_authenticated, METH_VARARGS, "is_authenticated(context): Whether they are logged in as a moderator."},
    {"target_id", python_target_id, METH_VARARGS, "target_id(context, argument): The number of the player the given argument names, or -1 after telling them it names nobody."},
    {"target_reply", python_target_reply, METH_VARARGS, "target_reply(context, argument, text): Sends text to the player the argument names."},
    {"target_has_sanction", python_target_has_sanction, METH_VARARGS, "target_has_sanction(context, argument, sanction_id): Whether the player the argument names has a sanction."},
    {"target_set_sanction", python_target_set_sanction, METH_VARARGS, "target_set_sanction(context, argument, sanction_id, active): Sets or lifts a sanction. For one of the server's own sanctions, whoever ran the command needs the permission its own command asks for. A protected player can only be sanctioned by super."},
    {"target_change_area", python_target_change_area, METH_VARARGS, "target_change_area(context, argument, area_id): Moves the player the argument names to another area. Moving somebody else needs the permissions of /area_kick."},
    {nullptr, nullptr, 0, nullptr},
};
