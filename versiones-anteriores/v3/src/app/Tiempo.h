/*
 * Tiempo.h — Comparar instantes de millis() sin que falle al desbordar.
 *
 * millis() es de 32 bits y vuelve a 0 a los 49,7 dias. "ahora < instante"
 * falla justo ahi (un plazo armado antes del desborde no vence nunca, o
 * vence de golpe). La resta sin signo convertida a con signo es correcta
 * mientras el plazo sea < 24,8 dias.
 */
#ifndef APP_TIEMPO_H
#define APP_TIEMPO_H

#include <stdint.h>

inline bool vencido(uint32_t ahora, uint32_t instante) { return (int32_t)(ahora - instante) >= 0; }

#endif  // APP_TIEMPO_H
