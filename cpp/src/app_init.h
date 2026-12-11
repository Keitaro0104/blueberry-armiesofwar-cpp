// app_init.h — Shared startup for both front-ends (headless + SDL).
// Loads the data pack, validates it, scans mods/ and applies them, and
// logs everything. The two mains must never drift apart on init.
#pragma once
#include <string>

#include "game_data.h"
#include "mod_loader.h"

namespace aow {

struct AppInit {
    DataPack pack;
    LoadReport report;
    ModLoader mods;
    int modsApplied = 0;
};

// Returns false (with errors in the log) when the data pack is invalid.
bool initApp(const std::string& datapackDir, const std::string& modsDir, AppInit& out,
             Logger& log);

}  // namespace aow
