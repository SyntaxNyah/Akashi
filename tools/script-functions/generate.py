#!/usr/bin/env python3
# AI-generated: written by Claude.
"""Writes everything that follows from functions.json:

  src/include/akashi/script_functions.h   the C functions the server exports
  plugins/lua-host/lua_functions.inc      what Lua scripts call
  plugins/python-host/python_functions.inc what Python scripts call
  plugins/SCRIPT_FUNCTIONS.md             the reference for script authors

The results are committed, so building akashi does not need Python. Run this
after changing functions.json, then write the new function's body in
src/core/script_functions.cpp. With --check it changes nothing and fails when
a file is out of date; a test runs that.
"""

import argparse
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
NOTE = "Written by tools/script-functions/generate.py; change functions.json instead."

# Type of a parameter -> what it looks like in C. {n} is its name.
C_PARAMS = {
    "text": ["const char *f_{n}", "size_t f_{n}_length"],
    "bytes": ["const char *f_{n}", "size_t f_{n}_length"],
    "int": ["int f_{n}"],
    "bool": ["int f_{n}"],
    "argument": ["int f_{n}"],
    "fields": ["int f_{n}_count", "const char *const *f_{n}_keys", "const char *const *f_{n}_values"],
    "texts": ["int f_{n}_count", "const char *const *f_{n}", "const size_t *f_{n}_lengths"],
}
HANDLERS = {
    "command_handler": ("AkashiCommandHandler", "handleCommand"),
    "filter_handler": ("AkashiFilterHandler", "handleFilter"),
    "rule_handler": ("AkashiRuleHandler", "handleRule"),
    "task_handler": ("AkashiTaskHandler", "handleTask"),
    "event_handler": ("AkashiEventHandler", "handleEvent"),
    "packet_handler": ("AkashiPacketHandler", "handlePacket"),
    "row_handler": ("AkashiRowHandler", "handleRow"),
    "migration_handler": ("AkashiMigrationHandler", "handleMigration"),
}
# These run before the function returns, so nothing has to outlive it.
SHORT_HANDLERS = {"row_handler", "migration_handler"}
RETURNS = {"nothing": "void", "bool": "int", "int": "int", "text": "const char *", "bytes": "const char *"}


def functions(spec):
    for group in spec["groups"]:
        for function in group["functions"]:
            yield group.get("context", "plugin"), function


def check_spec(spec):
    seen = set()
    for _, function in functions(spec):
        name = function["name"]
        if name in seen:
            raise SystemExit(f"functions.json: {name} is there twice")
        seen.add(name)
        if function["returns"] not in RETURNS:
            raise SystemExit(f"functions.json: {name} returns the unknown type {function['returns']}")
        optional = False
        for param in function["params"]:
            if param["type"] not in C_PARAMS and param["type"] not in HANDLERS:
                raise SystemExit(f"functions.json: {name} takes the unknown type {param['type']}")
            is_optional = "default" in param or param["type"] == "texts"
            if optional and not is_optional:
                raise SystemExit(f"functions.json: {name} has a required parameter after an optional one")
            optional = is_optional


def failure_text(function):
    text = f"{function['name']}: {function['fails']}"
    if "uses" in function:
        text += f", or \"{function['uses']}\" is missing from the plugin's \"uses\" list"
    return text


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def wrap(text, width, prefix):
    lines, line = [], ""
    for word in text.split():
        if line and len(line) + 1 + len(word) > width:
            lines.append(prefix + line)
            line = word
        else:
            line = f"{line} {word}" if line else word
    return lines + [prefix + line]


# --- the C header ---


def comment(text):
    lines = wrap(text, 72, " * ")
    lines[0] = "/*" + lines[0][2:]
    lines[-1] += " */"
    return lines


def c_header(spec):
    out = [
        "/* AI-generated: written by Claude. */",
        f"/* {NOTE} */",
        "#pragma once",
        "",
        "#include \"akashi/script_types.h\"",
        "",
        "// clang-format off",
        "",
        "#ifdef __cplusplus",
        "extern \"C\" {",
        "#endif",
    ]
    for group in spec["groups"]:
        out += ["", f"/* --- {group['title']} --- */"]
        if "about" in group:
            out += comment(group["about"])
        for function in group["functions"]:
            handle = "AkashiCommandContext *f_context" if group.get("context") == "command" else "AkashiPlugin *f_plugin"
            params = [handle]
            for param in function["params"]:
                if param["type"] in HANDLERS:
                    params += [f"{HANDLERS[param['type']][0]} f_{param['name']}", f"void *f_{param['name']}_data"]
                else:
                    params += [text.format(n=param["name"]) for text in C_PARAMS[param["type"]]]
            if function["returns"] in ("text", "bytes"):
                params.append("size_t *f_out_length")
            about = function["about"]
            if "uses" in function:
                about += f" Needs \"{function['uses']}\"."
            result = RETURNS[function["returns"]]
            space = "" if result.endswith("*") else " "
            out += [""] + comment(about)
            out.append(f"AKASHI_CORE_EXPORT {result}{space}akashi_{function['name']}({', '.join(params)});")
    out += ["", "#ifdef __cplusplus", "}", "#endif", ""]
    return "\n".join(out)


# --- Lua ---


def lua_functions(spec):
    out = ["// AI-generated: written by Claude.", f"// {NOTE}", "// Part of lua_host_plugin.cpp, which has the helpers used here.", "", "// clang-format off"]
    for context, function in functions(spec):
        name = function["name"]
        command = context == "command"
        out += ["", f"static int lua_{name}(lua_State *L)", "{"]
        # Everything that can raise a Lua error comes first: an error jumps
        # out of the function without running any destructor.
        late = []
        args = ["l_context"] if command else ["pluginOf(L)->handle()"]
        if command:
            out.append("    AkashiCommandContext *l_context = checkContext(L);")
        for position, param in enumerate(function["params"], 2 if command else 1):
            n, kind = f"l_{param['name']}", param["type"]
            if kind in ("text", "bytes"):
                out.append(f"    size_t {n}_length = 0;")
                if "default" in param or param.get("nullable"):
                    out.append(f"    const char *{n} = luaL_optlstring(L, {position}, {c_string(param.get('default', ''))}, &{n}_length);")
                else:
                    out.append(f"    const char *{n} = luaL_checklstring(L, {position}, &{n}_length);")
                args += [n, f"{n}_length"]
            elif kind == "int":
                if "default" in param:
                    out.append(f"    const int {n} = int(luaL_optinteger(L, {position}, {param['default']}));")
                else:
                    out.append(f"    const int {n} = int(luaL_checkinteger(L, {position}));")
                args.append(n)
            elif kind == "argument":
                out.append(f"    const int {n} = int(luaL_checkinteger(L, {position})) - 1; // Lua counts from 1")
                args.append(n)
            elif kind == "bool":
                if "default" not in param:
                    out.append(f"    luaL_checktype(L, {position}, LUA_TBOOLEAN);")
                out.append(f"    const int {n} = lua_toboolean(L, {position});")
                args.append(n)
            elif kind == "fields":
                out.append(f"    luaL_checktype(L, {position}, LUA_TTABLE);")
                late.append(f"    const LuaFields {n}(L, {position});")
                args += [f"{n}.count()", f"{n}.keys()", f"{n}.values()"]
            elif kind == "texts":
                late.append(f"    const LuaTexts {n}(L, {position});")
                args += [f"{n}.count()", f"{n}.texts()", f"{n}.lengths()"]
            else:
                out.append(f"    luaL_checktype(L, {position}, LUA_TFUNCTION);")
                if kind in SHORT_HANDLERS:
                    late.append(f"    LuaArgument {n}{{L, {position}}};")
                    args += [HANDLERS[kind][1], f"&{n}"]
                else:
                    late.append(f"    LuaHandler *{n} = keepHandler(L, {position});")
                    args += [HANDLERS[kind][1], n]
        out += late
        returns = function["returns"]
        if returns in ("text", "bytes"):
            out.append("    size_t l_length = 0;")
            args.append("&l_length")
        call = f"akashi_{name}({', '.join(args)})"
        if returns == "nothing":
            out += [f"    {call};", "    return 0;"]
        elif returns == "int":
            out += [f"    lua_pushinteger(L, {call});", "    return 1;"]
        elif returns in ("text", "bytes"):
            out += [f"    const char *l_value = {call};", "    lua_pushlstring(L, l_value, l_length);", "    return 1;"]
        elif "fails" in function:
            out += [f"    if (!{call}) {{", f"        return luaL_error(L, \"%s\", {c_string(failure_text(function))});", "    }", "    lua_pushboolean(L, 1);", "    return 1;"]
        else:
            out += [f"    lua_pushboolean(L, {call});", "    return 1;"]
        out.append("}")
    out += ["", "static const luaL_Reg s_functions[] = {"]
    out += [f"    {{\"{function['name']}\", lua_{function['name']}}}," for _, function in functions(spec)]
    out += ["    {nullptr, nullptr},", "};", ""]
    return "\n".join(out)


# --- Python ---

PY_FORMATS = {"text": "s#", "bytes": "y#", "int": "i", "argument": "i", "bool": "p", "fields": "O!", "texts": "O"}


def python_value(param):
    value = param["default"]
    return repr(value) if not isinstance(value, bool) else str(value)


def python_signature(context, function):
    parts = ["context"] if context == "command" else []
    for param in function["params"]:
        if param["type"] == "texts":
            parts.append(f"{param['name']}=()")
        elif "default" in param:
            parts.append(f"{param['name']}={python_value(param)}")
        else:
            parts.append(param["name"])
    return f"{function['name']}({', '.join(parts)})"


def python_functions(spec):
    out = ["// AI-generated: written by Claude.", f"// {NOTE}", "// Part of python_host_plugin.cpp, which has the helpers used here.", "", "// clang-format off"]
    for context, function in functions(spec):
        name = function["name"]
        command = context == "command"
        has_args = command or function["params"]
        out += ["", f"static PyObject *python_{name}(PyObject *, PyObject *{'f_args' if has_args else ''})", "{"]
        fmt, targets, checks, args, optional = "", [], [], [], False
        if command:
            out.append("    PyObject *l_capsule = nullptr;")
            fmt += "O"
            targets.append("&l_capsule")
            checks += ["    AkashiCommandContext *l_context = contextOf(l_capsule);", "    if (!l_context) {", "        return nullptr;", "    }"]
            args.append("l_context")
        else:
            checks += ["    AkashiPlugin *l_plugin = activePlugin();", "    if (!l_plugin) {", "        return nullptr;", "    }"]
            args.append("l_plugin")
        for param in function["params"]:
            n, kind = f"l_{param['name']}", param["type"]
            if not optional and ("default" in param or kind == "texts"):
                fmt += "|"
                optional = True
            if kind in ("text", "bytes"):
                default = c_string(param["default"]) if "default" in param else "nullptr"
                out += [f"    const char *{n} = {default};", f"    Py_ssize_t {n}_length = 0;"]
                fmt += "z#" if param.get("nullable") else PY_FORMATS[kind]
                targets += [f"&{n}", f"&{n}_length"]
                args += [n, f"size_t({n}_length)"]
            elif kind in ("int", "argument", "bool"):
                out.append(f"    int {n} = {int(param.get('default', 0))};")
                fmt += PY_FORMATS[kind]
                targets.append(f"&{n}")
                args.append(n)
            elif kind == "fields":
                out.append(f"    PyObject *{n}_dict = nullptr;")
                fmt += PY_FORMATS[kind]
                targets += ["&PyDict_Type", f"&{n}_dict"]
                checks += [f"    const PythonFields {n}({n}_dict);", "    if (PyErr_Occurred()) {", "        return nullptr;", "    }"]
                args += [f"{n}.count()", f"{n}.keys()", f"{n}.values()"]
            elif kind == "texts":
                out.append(f"    PyObject *{n}_list = nullptr;")
                fmt += PY_FORMATS[kind]
                targets.append(f"&{n}_list")
                checks += [f"    const PythonTexts {n}({n}_list);", "    if (PyErr_Occurred()) {", "        return nullptr;", "    }"]
                args += [f"{n}.count()", f"{n}.texts()", f"{n}.lengths()"]
            else:
                out.append(f"    PyObject *{n} = nullptr;")
                fmt += "O"
                targets.append(f"&{n}")
                checks += [f"    if (!checkCallable({n})) {{", "        return nullptr;", "    }"]
                data = n if kind in SHORT_HANDLERS else f"keepHandler({n})"
                args += [HANDLERS[kind][1], data]
        if has_args:
            out += [f"    if (!PyArg_ParseTuple(f_args, \"{fmt}:{name}\", {', '.join(targets)})) {{", "        return nullptr;", "    }"]
        out += checks
        returns = function["returns"]
        if returns in ("text", "bytes"):
            out.append("    size_t l_length = 0;")
            args.append("&l_length")
        call = f"akashi_{name}({', '.join(args)})"
        if returns == "nothing":
            out += [f"    {call};", "    Py_RETURN_NONE;"]
        elif returns == "int":
            out.append(f"    return PyLong_FromLong({call});")
        elif returns in ("text", "bytes"):
            make = "PyUnicode_DecodeUTF8" if returns == "text" else "PyBytes_FromStringAndSize"
            extra = ", \"replace\"" if returns == "text" else ""
            out += [f"    const char *l_value = {call};", f"    return {make}(l_value, Py_ssize_t(l_length){extra});"]
        elif "fails" in function:
            out += [f"    if (!{call}) {{", f"        PyErr_SetString(PyExc_ValueError, {c_string(failure_text(function))});", "        return nullptr;", "    }", "    Py_RETURN_TRUE;"]
        else:
            out.append(f"    return PyBool_FromLong({call});")
        out.append("}")
    out += ["", "static PyMethodDef s_functions[] = {"]
    for context, function in functions(spec):
        flags = "METH_VARARGS" if context == "command" or function["params"] else "METH_NOARGS"
        doc = python_signature(context, function) + ": " + function["about"]
        out.append(f"    {{\"{function['name']}\", python_{function['name']}, {flags}, {c_string(doc)}}},")
    out += ["    {nullptr, nullptr, 0, nullptr},", "};", ""]
    return "\n".join(out)


# --- the reference page ---


def reference(spec):
    out = [
        "<!-- AI-generated: written by Claude. -->",
        f"<!-- {NOTE} -->",
        "",
        "# Script functions",
        "",
        "Lua and Python plugins call these as `akashi.<name>`. A parameter in",
        "brackets can be left out. \"Needs\" is what the plugin has to list under",
        "`uses` in its header; without it the call does nothing and the server log",
        "says so.",
        "",
        "The two languages differ only here: Lua counts command arguments from 1 and",
        "Python from 0, and `fs_read` gives a string in Lua and `bytes` in Python.",
    ]
    for group in spec["groups"]:
        out += ["", f"## {group['title']}", ""]
        if "about" in group:
            out += wrap(group["about"], 76, "") + [""]
        out += ["| Function | Returns | Needs | |", "| --- | --- | --- | --- |"]
        for function in group["functions"]:
            names = ["context"] if group.get("context") == "command" else []
            for param in function["params"]:
                names.append(f"[{param['name']}]" if "default" in param or param["type"] == "texts" else param["name"])
            about = function["about"]
            if "fails" in function:
                about += f" An error when {function['fails']}."
            out.append(f"| `{function['name']}({', '.join(names)})` | {function['returns']} | {function.get('uses', '')} | {about} |")
    return "\n".join(out) + "\n"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="only tell whether the files are up to date")
    options = parser.parse_args()

    spec = json.loads((pathlib.Path(__file__).parent / "functions.json").read_text(encoding="utf-8"))
    check_spec(spec)
    results = {
        "src/include/akashi/script_functions.h": c_header(spec),
        "plugins/lua-host/lua_functions.inc": lua_functions(spec),
        "plugins/python-host/python_functions.inc": python_functions(spec),
        "plugins/SCRIPT_FUNCTIONS.md": reference(spec),
    }

    outdated = []
    for name, text in results.items():
        path = ROOT / name
        # Reading as text makes both line endings compare equal.
        if path.exists() and path.read_text(encoding="utf-8") == text:
            continue
        outdated.append(name)
        if not options.check:
            path.write_text(text, encoding="utf-8")
            print("wrote", name)
    if options.check and outdated:
        print("Out of date, run tools/script-functions/generate.py:", *outdated, sep="\n  ")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
