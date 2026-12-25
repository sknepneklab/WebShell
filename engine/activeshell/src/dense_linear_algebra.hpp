#pragma once

#include "mat.hpp"
#include <cstddef>
#include <initializer_list>
#include <vector>

namespace AS
{
    // Runtime-sized mathematical vector; construction fixes its dimension.
    // STL storage stays private so algebra operates on a distinct vector type.
    class DenseVector
    {
    public:
        DenseVector() = default;
        explicit DenseVector(std::size_t size) : _data(size, 0.0) {}
        DenseVector(std::initializer_list<double> values) : _data(values) {}

        template <std::size_t N>
        explicit DenseVector(const Vec<N> &vector)
            : _data(vector.data.begin(), vector.data.end()) {}

        std::size_t size() const { return _data.size(); }
        bool empty() const { return _data.empty(); }
        double &operator[](std::size_t i) { return _data[i]; }
        double operator[](std::size_t i) const { return _data[i]; }
        bool operator==(const DenseVector &) const = default;

        DenseVector &operator+=(const DenseVector &other);

        DenseVector &operator-=(const DenseVector &other);

        DenseVector operator-() const;

    private:
        std::vector<double> _data;
    };

    DenseVector operator+(DenseVector x, const DenseVector &y);

    DenseVector operator-(DenseVector x, const DenseVector &y);

    // Small runtime-sized matrices for local calculations. Row-major storage;
    // dimensions are checked by algebra operations, element indices by callers.
    // Geometry continues to use the fixed-size Vec and Mat types.
    class DenseMatrix
    {
    public:
        DenseMatrix() = default;
        DenseMatrix(std::size_t rows, std::size_t cols)
            : _rows(rows), _cols(cols), _data(rows * cols, 0.0) {}

        template <std::size_t M, std::size_t N>
        explicit DenseMatrix(const Mat<M, N> &matrix) : DenseMatrix(M, N)
        {
            for (std::size_t i = 0; i < M; ++i)
                for (std::size_t j = 0; j < N; ++j)
                    (*this)(i, j) = matrix(i, j);
        }

        DenseMatrix &operator+=(const DenseMatrix &other);

        std::size_t rows() const { return _rows; }
        std::size_t cols() const { return _cols; }
        double &operator()(std::size_t row, std::size_t col) { return _data[row * _cols + col]; }
        double operator()(std::size_t row, std::size_t col) const { return _data[row * _cols + col]; }

    private:
        std::size_t _rows = 0, _cols = 0;
        std::vector<double> _data;
    };

    DenseMatrix transpose(const DenseMatrix &A);

    DenseMatrix operator*(const DenseMatrix &A, const DenseMatrix &B);

    DenseVector operator*(const DenseMatrix &A, const DenseVector &x);

    // Bridge fixed-size face algebra to runtime-sized patch algebra.
    template <std::size_t M, std::size_t N>
    inline DenseMatrix operator*(const DenseMatrix &A, const Mat<M, N> &B)
    {
        return A * DenseMatrix(B);
    }

    template <std::size_t N>
    inline DenseVector operator*(const DenseMatrix &A, const Vec<N> &x)
    {
        return A * DenseVector(x);
    }

    double dot(const DenseVector &x, const DenseVector &y);

    double max_abs(const DenseVector &x);

    // Gather columns in the supplied order; useful for eliminating fixed unknowns.
    DenseMatrix select_columns(const DenseMatrix &A, const std::vector<std::size_t> &columns);

    // Solve A x = b for a symmetric positive-definite matrix assembled by our
    // callers. Scale by the diagonal, use Cholesky, and check the residual.
    // The caller supplies a symmetric matrix; check dimensions and positive
    // definiteness here, then verify the solution against the original equations.
    DenseVector solve_scaled_spd_system(
        const DenseMatrix &A, const DenseVector &b);
}
