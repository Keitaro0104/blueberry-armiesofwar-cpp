#pragma once

#include <functional>
#include <string>

#include "game_data.h"

// Fase 2b engine tests + full-game headless simulation (game_engine.h).
// `check(ok, name)` is the harness callback, wired to TestResult::check
// in main_headless.cpp. The simulation drives the public engine API
// exactly the way a UI driver would: human policy + runAiTurn.
namespace aow {

void testEngine(const DataPack& pack, Logger& log,
                const std::function<void(bool, const std::string&)>& check);

}  // namespace aow
