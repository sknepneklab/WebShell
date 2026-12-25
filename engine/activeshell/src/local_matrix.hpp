#pragma once

#include <array>
#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <iostream>
#include <iomanip>
#include "vec.hpp"
#include "mat.hpp"

namespace AS
{

    using iVec9 = std::array<int, 9>;
    using dVec9 = std::array<double, 9>;
    using Matrix9x9 = std::array<std::array<double, 9>, 9>;

    struct LocalMatrix
    {
        iVec9 rows;
        iVec9 cols;
        Matrix9x9 K;

        void assign_rows(std::initializer_list<int> row_indices)
        {
            assign_rows(list_to_iVec9(row_indices));
        }

        void assign_rows(const iVec9 &row_indices)
        {
            for (int i = 0; i < 9; ++i)
                rows[i] = row_indices[i];
        }

        void assign_cols(std::initializer_list<int> col_indices)
        {
            assign_cols(list_to_iVec9(col_indices));
        }

        void assign_cols(const iVec9 &col_indices)
        {
            for (int i = 0; i < 9; ++i)
                cols[i] = col_indices[i];
        }

        void write_col(const int local_col, std::initializer_list<double> vec)
        {
            write_col(local_col, list_to_dVec9(vec));
        }

        void write_col(const int local_col, const dVec9 &vec)
        {
            for (int i = 0; i < 9; ++i)
                K[i][local_col] = vec[i];
        }

        void assign_matrix(std::initializer_list<std::initializer_list<double>> values)
        {
            K = list_to_Matrix9x9(values);
        }

        void print_matrix(std::ostream &os = std::cout) const
        {
            os << std::fixed << std::setprecision(6);
            for (int i = 0; i < 9; ++i)
            {
                for (int j = 0; j < 9; ++j)
                    os << std::setw(12) << K[i][j];
                os << '\n';
            }
        }

        void print_symmetry_check(std::ostream &os = std::cout) const
        {
            os << std::fixed << std::setprecision(6);
            for (int i = 0; i < 9; ++i)
            {
                for (int j = 0; j < 9; ++j)
                {
                    double diff = K[i][j] - K[j][i];
                    os << std::setw(12) << diff;
                }
                os << '\n';
            }
        }
        bool is_zero(double tol = 0.0) const
        {
            for (int i = 0; i < 9; ++i)
                for (int j = 0; j < 9; ++j)
                    if (std::abs(K[i][j]) > tol)
                        return false;
            return true;
        }

    private:
        static iVec9 list_to_iVec9(std::initializer_list<int> values)
        {
            if (values.size() != 9)
                throw std::invalid_argument("LocalMatrix requires exactly 9 entries.");
            iVec9 out{};
            std::size_t i = 0;
            for (int v : values)
                out[i++] = v;
            return out;
        }

        static dVec9 list_to_dVec9(std::initializer_list<double> values)
        {
            if (values.size() != 9)
                throw std::invalid_argument("LocalMatrix requires exactly 9 entries.");
            dVec9 out{};
            std::size_t i = 0;
            for (double v : values)
                out[i++] = v;
            return out;
        }

        static Matrix9x9 list_to_Matrix9x9(std::initializer_list<std::initializer_list<double>> values)
        {
            if (values.size() != 9)
                throw std::invalid_argument("LocalMatrix requires a 9x9 matrix.");
            Matrix9x9 out{};
            std::size_t i = 0;
            for (const auto &row : values)
            {
                if (row.size() != 9)
                    throw std::invalid_argument("LocalMatrix requires a 9x9 matrix.");
                std::size_t j = 0;
                for (double v : row)
                    out[i][j++] = v;
                ++i;
            }
            return out;
        }
    };
}
