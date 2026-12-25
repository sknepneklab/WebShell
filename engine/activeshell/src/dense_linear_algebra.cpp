#include "dense_linear_algebra.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace AS
{
    DenseVector &DenseVector::operator+=(const DenseVector &other)
    {
        if (size() != other.size())
            throw std::invalid_argument("Vector addition dimensions do not match");
        for (std::size_t i = 0; i < size(); ++i)
            _data[i] += other[i];
        return *this;
    }

    DenseVector &DenseVector::operator-=(const DenseVector &other)
    {
        if (size() != other.size())
            throw std::invalid_argument("Vector subtraction dimensions do not match");
        for (std::size_t i = 0; i < size(); ++i)
            _data[i] -= other[i];
        return *this;
    }

    DenseVector DenseVector::operator-() const
    {
        DenseVector result(size());
        for (std::size_t i = 0; i < size(); ++i)
            result[i] = -_data[i];
        return result;
    }

    DenseMatrix &DenseMatrix::operator+=(const DenseMatrix &other)
    {
        if (_rows != other._rows || _cols != other._cols)
            throw std::invalid_argument("Matrix addition dimensions do not match");
        for (std::size_t i = 0; i < _data.size(); ++i)
            _data[i] += other._data[i];
        return *this;
    }

    DenseVector operator+(DenseVector x, const DenseVector &y)
    {
        x += y;
        return x;
    }

    DenseVector operator-(DenseVector x, const DenseVector &y)
    {
        x -= y;
        return x;
    }

    DenseMatrix transpose(const DenseMatrix &A)
    {
        DenseMatrix result(A.cols(), A.rows());
        for (std::size_t i = 0; i < A.rows(); ++i)
            for (std::size_t j = 0; j < A.cols(); ++j)
                result(j, i) = A(i, j);
        return result;
    }

    DenseMatrix operator*(const DenseMatrix &A, const DenseMatrix &B)
    {
        if (A.cols() != B.rows())
            throw std::invalid_argument("Matrix product dimensions do not match");
        DenseMatrix result(A.rows(), B.cols());
        for (std::size_t i = 0; i < A.rows(); ++i)
            for (std::size_t j = 0; j < B.cols(); ++j)
                for (std::size_t k = 0; k < A.cols(); ++k)
                    result(i, j) += A(i, k) * B(k, j);
        return result;
    }

    DenseVector operator*(const DenseMatrix &A, const DenseVector &x)
    {
        if (A.cols() != x.size())
            throw std::invalid_argument("Matrix-vector product dimensions do not match");
        DenseVector result(A.rows());
        for (std::size_t i = 0; i < A.rows(); ++i)
            for (std::size_t j = 0; j < A.cols(); ++j)
                result[i] += A(i, j) * x[j];
        return result;
    }

    double dot(const DenseVector &x, const DenseVector &y)
    {
        if (x.size() != y.size())
            throw std::invalid_argument("Dot product dimensions do not match");
        double result = 0.0;
        for (std::size_t i = 0; i < x.size(); ++i)
            result += x[i] * y[i];
        return result;
    }

    double max_abs(const DenseVector &x)
    {
        double result = 0.0;
        for (std::size_t i = 0; i < x.size(); ++i)
            result = std::max(result, std::abs(x[i]));
        return result;
    }

    DenseMatrix select_columns(const DenseMatrix &A, const std::vector<std::size_t> &columns)
    {
        DenseMatrix result(A.rows(), columns.size());
        for (std::size_t j = 0; j < columns.size(); ++j)
        {
            if (columns[j] >= A.cols())
                throw std::out_of_range("Selected matrix column is out of range");
            for (std::size_t i = 0; i < A.rows(); ++i)
                result(i, j) = A(i, columns[j]);
        }
        return result;
    }

    // Diagonal-scaled Cholesky solve (D^{-1} A D^{-1} = L L^T) with long-double residual verification.
    DenseVector solve_scaled_spd_system(
        const DenseMatrix &A, const DenseVector &b)
    {
        const std::size_t n = b.size();
        if (A.rows() != n || A.cols() != n)
            throw std::invalid_argument("SPD solve requires a square matrix matching the rhs");
        if (n == 0)
            return {}; // An empty system has no unknowns.

        DenseVector scale(n);
        for (std::size_t i = 0; i < n; ++i)
        {
            const double diagonal = A(i, i);
            if (!std::isfinite(diagonal) || diagonal <= 0.0)
                throw std::runtime_error("Linear system matrix has an invalid diagonal");
            scale[i] = std::sqrt(diagonal);
        }

        // Factor the scaled matrix as L L^T, building L one row at a time.
        DenseMatrix L(n, n);
        for (std::size_t i = 0; i < n; ++i)
        {
            for (std::size_t j = 0; j <= i; ++j)
            {
                double value = (A(i, j) / scale[i]) / scale[j];
                for (std::size_t k = 0; k < j; ++k)
                    value -= L(i, k) * L(j, k);
                if (i == j)
                {
                    if (!std::isfinite(value) || value <= 0.0)
                        throw std::runtime_error("Cholesky factorisation failed");
                    L(i, j) = std::sqrt(value);
                }
                else
                    L(i, j) = value / L(j, j);
            }
        }

        // Forward substitution: L y = scaled rhs. Store y in x initially.
        DenseVector x(n);
        for (std::size_t i = 0; i < n; ++i)
        {
            x[i] = b[i] / scale[i];
            for (std::size_t j = 0; j < i; ++j)
                x[i] -= L(i, j) * x[j];
            x[i] /= L(i, i);
        }

        // Back substitution: L^T x = y, working from the last row upwards.
        for (std::size_t i = n; i-- > 0;)
        {
            for (std::size_t j = i + 1; j < n; ++j)
                x[i] -= L(j, i) * x[j];
            x[i] /= L(i, i);
        }

        // Undo the scaling to recover the original unknowns.
        DenseVector solution(n);
        for (std::size_t i = 0; i < n; ++i)
            solution[i] = x[i] / scale[i];

        // Check the original equations, not just the scaled
        // factorisation. Accumulate the residual with extra precision.
        for (std::size_t i = 0; i < n; ++i)
        {
            long double residual = -static_cast<long double>(b[i]);
            long double magnitude = std::abs(residual);
            for (std::size_t j = 0; j < n; ++j)
            {
                const long double term = static_cast<long double>(A(i, j)) * solution[j];
                residual += term;
                magnitude += std::abs(term);
            }
            constexpr long double tolerance = 1e-10L;
            if (!std::isfinite(residual) ||
                std::abs(residual) > tolerance * std::max(magnitude, std::numeric_limits<long double>::min()))
                throw std::runtime_error("Linear solve residual is too large");
        }
        return solution;
    }
}
