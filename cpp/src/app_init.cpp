// app_init.cpp — Shared startup. See app_init.h.
#include "app_init.h"

namespace aow {

bool initApp(const std::string& datapackDir, const std::string& modsDir, AppInit& out,
             Logger& log) {
    log.info("datapack: " + datapackDir + "  mods: " + modsDir);
    out.pack = loadDataPack(datapackDir, out.report, log);
    if (!out.report.ok()) {
        log.error("data pack validation FAILED — aborting");
        return false;
    }
    out.mods.scan(modsDir, log);
    out.modsApplied = out.mods.apply(out.pack, log);
    log.info("mods: " + std::to_string(out.modsApplied) + " applied, " +
             std::to_string(out.mods.disabled().size()) + " disabled");
    for (const auto& d : out.mods.disabled()) log.error("disabled mod: " + d);
    log.info("effective leader names (en):");
    for (const auto& leader : out.pack.leaders) {
        log.info("  slot " + std::to_string(leader.slot) + ": " + leader.name);
    }
    return true;
}

}  // namespace aow
