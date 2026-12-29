/* What CMake's generate_export_header makes for the Aether X6100 Control
 * library when built as a shared library, as on the radio. */
#pragma once
#define AETHER_X6100CTRL_API __attribute__((visibility("default")))
#define AETHER_X6100CTRL_NO_EXPORT __attribute__((visibility("hidden")))
