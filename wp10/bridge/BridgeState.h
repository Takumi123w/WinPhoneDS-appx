#pragma once

#include <string>

// State shared by the two translation units that make up melonds_bridge.dll.
namespace BridgeState
{
    // Base name (no extension, sanitized) of the current game's save file.
    extern std::string SaveName;
}
