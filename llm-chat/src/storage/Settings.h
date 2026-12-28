/*
 * Settings.h — Ajustes en RAM + guardado explicito en NVS.
 * Solo se usan desde loopTask (UI y consola serie): sin cerrojos.
 */
#ifndef STORAGE_SETTINGS_H
#define STORAGE_SETTINGS_H

#include "SettingsData.h"

namespace settings {

enum class LoadResult : uint8_t { OK, FIRST_BOOT, RESET_BAD_DATA };

LoadResult          begin();
const SettingsData& get();
void                set(const SettingsData& s);   /* sanea; marca pendiente de guardar */
bool                dirty();
bool                save();                       /* escribe solo si hay cambios */
void                resetDefaults();
const char*         loadResultName(LoadResult r);

}  // namespace settings

#endif  // STORAGE_SETTINGS_H
