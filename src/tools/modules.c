#include "modules.h"

// Runs before InitLogger (the logger needs CELL_SYSMODULE_FS), so a failure here only reaches the TTY
void LoadAllModules() {
    for (size_t i = 0; i < ModuleCount; i++) {
        int err = cellSysmoduleLoadModule(Modules[i]);
        if (err)
            LogLn("Failed to load module 0x%04X: 0x%08X", Modules[i], err);
    }
}

void UnloadAllModules() {
    for (size_t i = 0; i < ModuleCount; i++) {
        int err = cellSysmoduleUnloadModule(Modules[i]);
        if (err)
            LogLn("Failed to unload module 0x%04X: 0x%08X", Modules[i], err);
    }
}
