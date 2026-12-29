#pragma once
#include <cmath>
#include <algorithm>

// Curva de saturacion tipo "inflator". curve: -50..+50
inline float inflate (float x, float curve)
{
    const float a = 1.0f + (curve + 50.0f) / 100.0f;
    const float b = -curve / 50.0f;
    const float c = (curve - 50.0f) / 100.0f;
    const float d = 0.0625f - curve / 400.0f + (curve * curve) / 40000.0f;
    const float s = std::min (std::abs (x), 2.0f);
    const float s2 = s * s, s3 = s2 * s;
    const float y = s <= 1.0f ? a * s + b * s2 + c * s3 - d * (s2 - 2.0f * s3 + s2 * s2)
                              : 2.0f * s - s2;
    return std::copysign (y, x);
}
