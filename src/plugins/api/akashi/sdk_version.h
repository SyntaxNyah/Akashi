#pragma once

// The version of the plugin SDK: everything under akashi/. Raise it whenever
// a change there means that plugins built before no longer fit. The server
// reads the number from a plugin's file before it loads any of its code, and
// refuses a plugin built for another one.
#define AKASHI_SDK_VERSION "3"
