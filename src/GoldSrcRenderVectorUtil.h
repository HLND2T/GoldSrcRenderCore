#pragma once

#include "GoldSrcRenderBaseTypes.h"
#include "GoldSrcRenderMatrixUtil.h"

#include <cmath>
#include <cstdint>

namespace GoldSrcRender
{
inline Vector3 Difference(const Vector3& a, const Vector3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline float Dot(const Vector3& a, const Vector3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vector3 Cross(const Vector3& a, const Vector3& b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float Length(const Vector3& v)
{
    return std::sqrt(Dot(v, v));
}

//A bone matrix times (v, w): a position with w 1, a direction with w 0.
inline Vector3 Transform(const Matrix4& matrix, const Vector3& v, double w)
{
    const auto Row = [&](std::uint32_t row) {
        double sum = w * MatrixElement(matrix, row, MDLMatrixTranslationColumn);
        sum += double(MatrixElement(matrix, row, 0)) * v.x;
        sum += double(MatrixElement(matrix, row, 1)) * v.y;
        sum += double(MatrixElement(matrix, row, 2)) * v.z;
        return static_cast<float>(sum);
    };
    return {Row(0), Row(1), Row(2)};
}
} // namespace GoldSrcRender
