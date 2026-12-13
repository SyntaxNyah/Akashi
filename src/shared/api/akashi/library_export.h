#pragma once

/* For everything a library offers. A program that only links the libraries
 * needs nothing. One with plugins packs them into itself: it builds them with
 * AKASHI_EXPORT_LIBRARIES, and its plugins with AKASHI_IMPORT_LIBRARIES, so
 * both use the same copy. Plain C, because script_types.h is. */
#if defined(_WIN32) && defined(AKASHI_EXPORT_LIBRARIES)
#define AKASHI_LIBRARY_EXPORT __declspec(dllexport)
#elif defined(_WIN32) && defined(AKASHI_IMPORT_LIBRARIES)
#define AKASHI_LIBRARY_EXPORT __declspec(dllimport)
#elif !defined(_WIN32) && (defined(AKASHI_EXPORT_LIBRARIES) || defined(AKASHI_IMPORT_LIBRARIES))
#define AKASHI_LIBRARY_EXPORT __attribute__((visibility("default")))
#else
#define AKASHI_LIBRARY_EXPORT
#endif
