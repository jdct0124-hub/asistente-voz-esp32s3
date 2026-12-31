/*
 * Prefs.h — Preferencias en RAM + guardado explicito en NVS (namespace propio).
 * Solo se usan desde loopTask (UI y consola serie): sin cerrojos.
 */
#ifndef STORAGE_PREFS_H
#define STORAGE_PREFS_H

#include "../display/Theme.h"
#include "PrefsData.h"

namespace prefs {

enum class LoadResult : uint8_t { OK, FIRST_BOOT, RESET_BAD_DATA };

LoadResult          begin();
const PrefsData& get();
void                set(const PrefsData& s);   /* sanea; marca pendiente de guardar */
bool                dirty();
bool                save();                       /* escribe solo si hay cambios */
void                resetDefaults();
/* v3.4: tema (modo y color principal), en claves NVS propias: asi el bloque
 * "cfg" no cambia de tamano y las preferencias de antes se conservan. */
const theme::Apariencia& apariencia();
void                setApariencia(const theme::Apariencia& a);   /* sanea; pendiente de guardar */
const char*         loadResultName(LoadResult r);

}  // namespace prefs

#endif  // STORAGE_PREFS_H
