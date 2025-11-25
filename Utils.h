// Utils.h
#pragma once
#include <cstdlib>

// clampf – ограничава дадена стойност x в интервала [lo, hi].
// Ако x < lo -> връща lo
// Ако x > hi -> връща hi
// Иначе     -> връща x
inline float clampf(float x, float lo, float hi)
{
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

// randf – връща произволно реално число в интервала [lo, hi].
// Използва стандартния rand() и го нормализира в избрания диапазон.
inline float randf(float lo, float hi)
{
    return lo + (hi - lo) * (float(rand()) / float(RAND_MAX));
}
