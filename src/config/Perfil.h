/*
 * Perfil.h — Que se compila: con o sin el modelo de lenguaje (Jarvis).
 *
 *   CON_LLM=1  (por defecto)  voz + reglas + Jarvis, el LLM int8 en la placa
 *   CON_LLM=0                 voz + reglas, sin LLM (lo que era la v3)
 *
 * Se elige al compilar: tools/compilar.ps1 -Perfil voz|llm, que pasa
 * -DCON_LLM=0/1. Es puro (sin Arduino) para que los tests del PC lo vean.
 */
#ifndef CONFIG_PERFIL_H
#define CONFIG_PERFIL_H

#ifndef CON_LLM
#define CON_LLM 1
#endif

#if CON_LLM
#define PERFIL_NOMBRE "Jarvis"
#else
#define PERFIL_NOMBRE "Asistente"
#endif

#endif  // CONFIG_PERFIL_H
