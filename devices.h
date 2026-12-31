// ============================================================================
//  devices.h - Modelo generico de dispositivos (tipo + capacidades + GPIO)
// ----------------------------------------------------------------------------
//  No hay una clase por dispositivo. Un dispositivo es un registro con:
//    - tipo      : que hardware hay detras (define como se usan los pines)
//    - caps      : que puede hacer (mascara de bits)
//    - pins[]    : GPIO segun el tipo (ver PIN_ROLES en devices.cpp)
//    - estado    : on, brillo, color, posicion, velocidad, direccion
//  El motor de comandos solo mira 'caps', nunca el tipo, asi que un dispositivo
//  nuevo participa en los comandos de voz en cuanto se crea.
// ============================================================================
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "config.h"

enum DevType : uint8_t {
  DT_LED = 0, DT_BULB, DT_RGB, DT_STRIP, DT_MOTOR, DT_CURTAIN, DT_CUSTOM, DT__N
};

// Capacidades (bits). Un dispositivo puede tener varias.
enum Cap : uint8_t {
  CAP_POWER      = 1 << 0,
  CAP_BRIGHTNESS = 1 << 1,
  CAP_COLOR      = 1 << 2,
  CAP_SPEED      = 1 << 3,
  CAP_DIRECTION  = 1 << 4,
  CAP_POSITION   = 1 << 5
};

struct Device {
  uint8_t  id;                          // 1..255, estable (no cambia al borrar otros)
  char     name[DEVICE_NAME_LEN];
  DevType  type;
  uint8_t  caps;
  int8_t   pins[MAX_PINS_PER_DEV];      // -1 = sin usar
  bool     invert;                      // salida activa en bajo (relés)
  bool     restore;                     // v5: al volver la luz, el ultimo estado (si no, apagado)
  // --- estado ---
  bool     on;
  uint8_t  brightness;                  // 0-100
  uint8_t  r, g, b;
  uint8_t  position;                    // 0-100 (cortina)
  uint8_t  speed;                       // 0-100 (motor)
  bool     dir;                         // motor: false=adelante
  // --- interno ---
  int8_t   ledc[MAX_PINS_PER_DEV];      // canal LEDC por pin (-1 = digital)
  uint32_t curtainStopAt;               // ms en que hay que parar el motor de cortina
};

// Descripcion de cada tipo: nombre, pines que necesita y con que rol,
// capacidades permitidas y capacidades por defecto.
struct DevTypeInfo {
  const char *key;                      // "led", "bulb", ...
  const char *label;
  uint8_t     nPins;
  const char *pinRoles[MAX_PINS_PER_DEV];
  uint8_t     capsAllowed;
  uint8_t     capsDefault;
  bool        pwmPins[MAX_PINS_PER_DEV]; // que pines necesitan PWM (si hay brillo/velocidad)
};
extern const DevTypeInfo DEV_TYPES[DT__N];

// ---- Registro -----------------------------------------------------------------
namespace Devices {
  // seguro = modo seguro (A3): todo arranca apagado aunque tenga "restore".
  void   begin(bool seguro = false);                // LittleFS + carga + aplica estados
  void   loop();                                    // guardado diferido, cortinas
  uint8_t count();
  Device *get(uint8_t idx);                         // por indice 0..count-1
  Device *byId(uint8_t id);

  // Alta/edicion desde JSON (valida todo). Devuelve id o 0 y deja el motivo en err.
  uint8_t create(JsonObjectConst j, String &err);
  bool    update(uint8_t id, JsonObjectConst j, String &err);
  bool    remove(uint8_t id);

  // Cambios de estado (desde la web o desde el motor de comandos).
  bool setPower(Device &d, bool on);
  bool setBrightness(Device &d, int pct);
  bool setColor(Device &d, uint8_t r, uint8_t g, uint8_t b);
  bool setPosition(Device &d, int pct);
  bool setSpeed(Device &d, int pct);
  bool setDirection(Device &d, bool dir);
  bool stop(Device &d);                             // cortina / motor

  // v5: un solo aviso de "cambio el estado" (lo usa Net para MQTT). Antes
  // cuatro sitios publicaban a mano, y las rutinas siempre con nivel 100.
  using Observador = void (*)(const Device &d);
  void onChange(Observador o);
  int  level(const Device &d);                     // brillo, posicion o velocidad; -1 si no tiene

  // Serializacion para la API.
  void toJson(const Device &d, JsonObject o);
  void gpioToJson(JsonArray a);                     // tabla de pines con ocupacion
  int  pwmChannelsUsed();
  int  pwmNeeded(DevType t, uint8_t caps);          // canales que pediria un equipo asi
  int  names(const char **out, int max);            // nombres de todos, para validar uno nuevo

  // Utilidades usadas por el motor de comandos.
  const char *typeKey(DevType t);
  const char *capsToString(uint8_t caps, char *buf, size_t n);
  void markDirty();                                 // fuerza guardado diferido
}
