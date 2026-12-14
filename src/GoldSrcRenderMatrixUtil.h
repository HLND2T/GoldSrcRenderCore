#pragma once

#include "GoldSrcRenderBaseTypes.h"

#include <cstdint>

namespace GoldSrcRender
{
//Bone matrices (see MDLBone): the rows and columns of a Matrix4 and of its rotation part, row-major with the
//translation in the last column.
constexpr std::uint32_t MDLMatrixDimension         = 4;
constexpr std::uint32_t MDLMatrixRotationDimension = 3;
constexpr std::uint32_t MDLMatrixTranslationColumn = 3;

//Element (row, column) of a matrix, to write and to read.
inline float& MatrixElement(Matrix4& matrix, std::uint32_t row, std::uint32_t column)
{
    return matrix.values[row * MDLMatrixDimension + column];
}

inline float MatrixElement(const Matrix4& matrix, std::uint32_t row, std::uint32_t column)
{
    return matrix.values[row * MDLMatrixDimension + column];
}
} // namespace GoldSrcRender
