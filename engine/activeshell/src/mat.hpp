#pragma once

#include <cmath>
#include <cstddef>
#include <string>
#include <ostream>
#include <array>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <initializer_list>
#include <cctype>
#include <type_traits>
#include <vector>
#include <stdexcept>

#include "vec.hpp"

using std::array;
using std::enable_if_t;
using std::fixed;
using std::initializer_list;
using std::ostream;
using std::ostringstream;
using std::setprecision;
using std::size_t;
using std::sqrt;
using std::string;
using std::vector;

namespace AS
{

    // ---- Options ---------------------------------------------------------------

    enum class NumFmt
    {
        Auto,
        Fixed,
        Scientific
    };

    struct MatPrintOptions
    {
        int precision = 6; // digits after decimal (Fixed/Scientific)
        NumFmt format = NumFmt::Auto;
        bool align_columns = true;       // align numbers per column (multiline)
        bool trim_trailing_zeros = true; // 1.230000 -> 1.23
        bool multiline = true;           // pretty with newlines
        int indent = 0;                  // spaces before each row (multiline)
        const char *left_bracket = "[";
        const char *right_bracket = "]";
        const char *row_left_bracket = "[";
        const char *row_right_bracket = "]";
        const char *sep = ", ";    // between elements
        const char *row_sep = ","; // between rows
    };

    // ==================== MATRIX ====================

    template <size_t M, size_t N>
    class Mat
    {
    public:
        static_assert((M == 2 || M == 3) && (N == 2 || N == 3), "Matrix dimensions must be 2x2, 2x3, 3x2, or 3x3.");
        array<array<double, N>, M> data;

        constexpr Mat() : data{} {}

        // From std::vector<double>
        explicit Mat(const std::vector<double> &flat)
        {
            if (flat.size() != M * N)
                throw std::invalid_argument("Matrix: wrong number of elements");
            fill_from_flat(flat.begin(), flat.end());
        }

        // From {1,2,3,4,...}
        Mat(std::initializer_list<double> flat)
        {
            if (flat.size() != M * N)
                throw std::invalid_argument("Matrix: wrong number of elements");
            fill_from_flat(flat.begin(), flat.end());
        }

        // From std::array<double, M*N>
        template <std::size_t MN,
                  typename = std::enable_if_t<MN == M * N>>
        explicit Mat(const std::array<double, MN> &flat)
        {
            fill_from_flat(flat.begin(), flat.end());
        }

        constexpr array<double, N> &operator[](size_t i) { return data[i]; }
        constexpr const array<double, N> &operator[](size_t i) const { return data[i]; }

        double &operator()(std::size_t i, std::size_t j) { return data[i][j]; }
        const double &operator()(std::size_t i, std::size_t j) const { return data[i][j]; }

        // Set a full row or column from a vector
        void set_row(std::size_t i, const Vec<N> &v)
        {
            if (i >= M)
                throw std::out_of_range("Mat::set_row: row index out of range");
            for (std::size_t j = 0; j < N; ++j)
                data[i][j] = v[j];
        }

        void set_col(std::size_t j, const Vec<M> &v)
        {
            if (j >= N)
                throw std::out_of_range("Mat::set_col: column index out of range");
            for (std::size_t i = 0; i < M; ++i)
                data[i][j] = v[i];
        }

        // Vec3 must be indexable as v[0], v[1], v[2]
        template <typename Vec3>
        explicit Mat(const Vec3 &a, const Vec3 &b)
        {
            if constexpr (M == 3 && N == 2)
            { // columns from two Vec3
                data[0][0] = a[0];
                data[0][1] = b[0];
                data[1][0] = a[1];
                data[1][1] = b[1];
                data[2][0] = a[2];
                data[2][1] = b[2];
            }
            else if constexpr (M == 2 && N == 3)
            { // rows from two Vec3
                data[0][0] = a[0];
                data[0][1] = a[1];
                data[0][2] = a[2];
                data[1][0] = b[0];
                data[1][1] = b[1];
                data[1][2] = b[2];
            }
            else
            {
                static_assert((M == 3 && N == 2) || (M == 2 && N == 3),
                              "This constructor is only for Mat<3,2> or Mat<2,3>.");
            }
        }

        // ----- compound assignment -----
        constexpr Mat &operator+=(const Mat &rhs) noexcept
        {
            for (std::size_t i = 0; i < M; ++i)
                for (std::size_t j = 0; j < N; ++j)
                    data[i][j] += rhs.data[i][j];
            return *this;
        }

        constexpr Mat &operator-=(const Mat &rhs) noexcept
        {
            for (std::size_t i = 0; i < M; ++i)
                for (std::size_t j = 0; j < N; ++j)
                    data[i][j] -= rhs.data[i][j];
            return *this;
        }

        // ----- unary operators -----
        constexpr Mat operator+() const noexcept { return *this; }

        constexpr Mat operator-() const noexcept
        {
            Mat out;
            for (std::size_t i = 0; i < M; ++i)
                for (std::size_t j = 0; j < N; ++j)
                    out.data[i][j] = -data[i][j];
            return out;
        }

        // scale in-place
        constexpr Mat &operator*=(double s) noexcept
        {
            for (std::size_t i = 0; i < M; ++i)
                for (std::size_t j = 0; j < N; ++j)
                    data[i][j] *= s;
            return *this;
        }

        // optional: divide in-place
        constexpr Mat &operator/=(double s) noexcept
        {
            double inv = 1.0 / s;
            return (*this *= inv);
        }

    private:
        template <typename It>
        void fill_from_flat(It begin, It end)
        {
            (void)end; // size already checked
            It it = begin;
            for (std::size_t i = 0; i < M; ++i)
                for (std::size_t j = 0; j < N; ++j, ++it)
                    data[i][j] = *it;
        }
    };

    // ----- non-members: + and - built from compound ops -----
    template <std::size_t M, std::size_t N>
    constexpr Mat<M, N> operator+(Mat<M, N> lhs, const Mat<M, N> &rhs) noexcept
    {
        lhs += rhs; // copy-then-accumulate
        return lhs;
    }

    template <std::size_t M, std::size_t N>
    constexpr Mat<M, N> operator-(Mat<M, N> lhs, const Mat<M, N> &rhs) noexcept
    {
        lhs -= rhs;
        return lhs;
    }

    template <typename S, std::size_t M, std::size_t N,
              typename = typename std::enable_if<std::is_arithmetic<S>::value>::type>
    constexpr Mat<M, N> operator*(S s, const Mat<M, N> &A) noexcept
    {
        Mat<M, N> R;
        const double sd = static_cast<double>(s);
        for (std::size_t i = 0; i < M; ++i)
            for (std::size_t j = 0; j < N; ++j)
                R[i][j] = sd * A[i][j];
        return R;
    }

    // ---- Optional: matrix × scalar (RIGHT) ----
    template <typename S, std::size_t M, std::size_t N,
              typename = typename std::enable_if<std::is_arithmetic<S>::value>::type>
    constexpr Mat<M, N> operator*(const Mat<M, N> &A, S s) noexcept
    {
        return s * A; // reuse left version
    }

    // ---- Optional: matrix / scalar ----
    template <typename S, std::size_t M, std::size_t N,
              typename = typename std::enable_if<std::is_arithmetic<S>::value>::type>
    constexpr Mat<M, N> operator/(const Mat<M, N> &A, S s) noexcept
    {
        return A * (1.0 / static_cast<double>(s));
    }

    template <std::size_t M, std::size_t K, std::size_t N>
    constexpr Mat<M, N> matmul(const Mat<M, K> &A, const Mat<K, N> &B)
    {
        Mat<M, N> C;
        for (std::size_t i = 0; i < M; ++i)
        {
            for (std::size_t j = 0; j < N; ++j)
            {
                double s = 0.0;
                for (std::size_t k = 0; k < K; ++k)
                    s += A[i][k] * B[k][j];
                C[i][j] = s;
            }
        }
        return C;
    }

    // Optional operator*
    template <std::size_t M, std::size_t K, std::size_t N>
    constexpr Mat<M, N> operator*(const Mat<M, K> &A, const Mat<K, N> &B)
    {
        return matmul(A, B);
    }

    // Matrix-vector multiplication: Mat<M,N> * Vec<N> => Vec<M>
    template <size_t M, size_t N>
    constexpr Vec<M> operator*(const Mat<M, N> &m, const Vec<N> &v)
    {
        Vec<M> res;
        for (size_t i = 0; i < M; ++i)
        {
            res[i] = 0.0;
            for (size_t j = 0; j < N; ++j)
                res[i] += m[i][j] * v[j];
        }
        return res;
    }

    // Unit matrix: Mat<N,N>
    template <size_t N>
    constexpr Mat<N, N> eye()
    {
        Mat<N, N> m{};
        for (size_t i = 0; i < N; ++i)
            m[i][i] = 1.0;
        return m;
    }

    // Zero matrix: Mat<M,N>
    template <size_t M, size_t N>
    constexpr Mat<M, N> zeros()
    {
        return Mat<M, N>{}; // default constructor zero-initializes
    }

    // Transpose: Mat<M,N> => Mat<N,M>
    template <size_t M, size_t N>
    constexpr Mat<N, M> T(const Mat<M, N> &m)
    {
        Mat<N, M> res;
        for (size_t i = 0; i < M; ++i)
            for (size_t j = 0; j < N; ++j)
                res[j][i] = m[i][j];
        return res;
    }

    // Trace: Mat<N,N> => double
    template <size_t N>
    constexpr double trace(const Mat<N, N> &m)
    {
        double sum = 0.0;
        for (size_t i = 0; i < N; ++i)
            sum += m[i][i];
        return sum;
    }

    // Determinant: Mat<2,2> or Mat<3,3> => double
    template <std::size_t M, std::size_t N>
    constexpr auto det(const Mat<M, N> &a)
        -> std::enable_if_t<M == 2 && N == 2, double>
    {
        return a[0][0] * a[1][1] - a[0][1] * a[1][0];
    }

    template <std::size_t M, std::size_t N>
    constexpr auto det(const Mat<M, N> &a)
        -> std::enable_if_t<M == 3 && N == 3, double>
    {
        return a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) -
               a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
               a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
    }

    // Outer product: Vec<M> ⊗ Vec<N> => Mat<M,N>
    template <size_t M, size_t N>
    constexpr Mat<M, N> outer(const Vec<M> &a, const Vec<N> &b)
    {
        Mat<M, N> m;
        for (size_t i = 0; i < M; ++i)
            for (size_t j = 0; j < N; ++j)
                m[i][j] = a[i] * b[j];
        return m;
    }

    // Skew-symmetric matrix from a vector
    template <size_t N>
    constexpr auto skew(const Vec<N> &v)
        -> enable_if_t<N == 3, Mat<3, 3>>
    {
        Mat<3, 3> m{};
        m[0][0] = 0.0;
        m[0][1] = -v[2];
        m[0][2] = v[1];
        m[1][0] = v[2];
        m[1][1] = 0.0;
        m[1][2] = -v[0];
        m[2][0] = -v[1];
        m[2][1] = v[0];
        m[2][2] = 0.0;
        return m;
    }

    // Inverse: Mat<2,2> => Mat<2,2>
    template <std::size_t M, std::size_t N>
    constexpr auto inverse(const Mat<M, N> &m)
        -> std::enable_if_t<M == 2 && N == 2, Mat<2, 2>>
    {
        double det = AS::det(m);
        if (det == 0.0)
            throw std::runtime_error("Matrix is singular and cannot be inverted.");
        Mat<2, 2> inv;
        inv[0][0] = m[1][1] / det;
        inv[0][1] = -m[0][1] / det;
        inv[1][0] = -m[1][0] / det;
        inv[1][1] = m[0][0] / det;
        return inv;
    }

    // Inverse: Mat<3,3> => Mat<3,3>
    template <std::size_t M, std::size_t N>
    constexpr auto inverse(const Mat<M, N> &a)
        -> std::enable_if_t<M == 3 && N == 3, Mat<3, 3>>
    {
        // Cofactors of the first row
        const double c00 = (a[1][1] * a[2][2] - a[1][2] * a[2][1]);
        const double c01 = -(a[1][0] * a[2][2] - a[1][2] * a[2][0]);
        const double c02 = (a[1][0] * a[2][1] - a[1][1] * a[2][0]);

        // Determinant (expand along row 0): det = a00*c00 + a01*c01 + a02*c02
        const double det = a[0][0] * c00 + a[0][1] * c01 + a[0][2] * c02;
        if (det == 0.0)
            throw std::runtime_error("Matrix is singular and cannot be inverted.");

        // Full cofactor matrix C (with alternating signs applied)
        const double C00 = c00;
        const double C01 = c01;
        const double C02 = c02;

        const double C10 = -(a[0][1] * a[2][2] - a[0][2] * a[2][1]);
        const double C11 = (a[0][0] * a[2][2] - a[0][2] * a[2][0]);
        const double C12 = -(a[0][0] * a[2][1] - a[0][1] * a[2][0]);

        const double C20 = (a[0][1] * a[1][2] - a[0][2] * a[1][1]);
        const double C21 = -(a[0][0] * a[1][2] - a[0][2] * a[1][0]);
        const double C22 = (a[0][0] * a[1][1] - a[0][1] * a[1][0]);

        // inverse(A) = adj(A) / det, where adj(A) = transpose(C)
        Mat<3, 3> inv;
        inv[0][0] = C00 / det;
        inv[0][1] = C10 / det;
        inv[0][2] = C20 / det;
        inv[1][0] = C01 / det;
        inv[1][1] = C11 / det;
        inv[1][2] = C21 / det;
        inv[2][0] = C02 / det;
        inv[2][1] = C12 / det;
        inv[2][2] = C22 / det;

        return inv;
    }

    // Projector matrix
    template <size_t N>
    Mat<N, N> projector(const Vec<N> &a, const Vec<N> &b)
    {
        double denom = a.dot(b);
        if (std::abs(denom) < 1e-14)
        {
            // handle degeneracy: return identity or something safer
            return eye<N>();
        }
        return eye<N>() - (1.0 / denom) * outer(a, b);
    }

    // Tangent projector P_n = I - n̂ n̂^T
    template <size_t N>
    Mat<N, N> tangent_projector(const Vec<N> &n)
    {
        Vec<N> nhat = n.unit();
        return eye<N>() - outer(nhat, nhat);
    }

    // template <std::size_t P, std::size_t Q, std::size_t M, std::size_t N>
    // constexpr Mat<P,Q> embed_2_by_2(const Mat<M,N>& a)
    // {
    //     static_assert(P >= M && Q >= N, "embed: target matrix must be at least as large as source");
    //     Mat<P,Q> out{}; // zero initialised
    //     for (std::size_t i = 0; i < M; ++i)
    //         for (std::size_t j = 0; j < N; ++j)
    //             out[i][j] = a[i][j];
    //     return out;
    // }

    // // Extract top-left Mat<M,N> block from Mat<P,Q>
    // // Requires P >= M and Q >= N
    // template <std::size_t M, std::size_t N, std::size_t P, std::size_t Q>
    // constexpr Mat<M,N> extract_2_by_2(const Mat<P,Q>& a)
    // {
    //     static_assert(P >= M && Q >= N, "extract: source matrix must be at least as large as target");
    //     Mat<M,N> out{};
    //     for (std::size_t i = 0; i < M; ++i)
    //         for (std::size_t j = 0; j < N; ++j)
    //             out[i][j] = a[i][j];
    //     return out;
    // }

    inline constexpr Mat<3, 3> embed_2x2(const Mat<2, 2> &a)
    {
        Mat<3, 3> out{};
        for (std::size_t i = 0; i < 2; ++i)
            for (std::size_t j = 0; j < 2; ++j)
                out[i][j] = a[i][j];
        return out;
    }

    inline constexpr Mat<2, 2> extract_2x2(const Mat<3, 3> &a)
    {
        Mat<2, 2> out{};
        for (std::size_t i = 0; i < 2; ++i)
            for (std::size_t j = 0; j < 2; ++j)
                out[i][j] = a[i][j];
        return out;
    }

    // ---- Helpers ---------------------------------------------------------------

    inline std::string trim_mantissa_zeros(std::string s)
    {
        // Split at exponent if present
        auto pos_e = s.find_first_of("eE");
        std::string mant = (pos_e == std::string::npos) ? s : s.substr(0, pos_e);
        std::string expo = (pos_e == std::string::npos) ? "" : s.substr(pos_e);

        // Trim trailing zeros in mantissa (only if there is a decimal point)
        auto pos_dot = mant.find('.');
        if (pos_dot != std::string::npos)
        {
            // remove trailing zeros
            while (!mant.empty() && mant.back() == '0')
                mant.pop_back();
            // remove trailing lone dot
            if (!mant.empty() && mant.back() == '.')
                mant.pop_back();
            if (mant.empty())
                mant = "0";
        }
        return mant + expo;
    }

    inline std::string format_number(double x, const MatPrintOptions &opt)
    {
        std::ostringstream os;
        os.setf(std::ios::fmtflags(0), std::ios::floatfield);

        switch (opt.format)
        {
        case NumFmt::Fixed:
            os.setf(std::ios::fixed, std::ios::floatfield);
            break;
        case NumFmt::Scientific:
            os.setf(std::ios::scientific, std::ios::floatfield);
            break;
        case NumFmt::Auto: /* leave default */
            break;
        }
        if (opt.format != NumFmt::Auto)
            os << std::setprecision(opt.precision);
        else
            os << std::setprecision(6); // typical default

        os << x;
        auto s = os.str();
        if (opt.trim_trailing_zeros && (opt.format == NumFmt::Fixed || opt.format == NumFmt::Scientific))
            s = trim_mantissa_zeros(s);
        return s;
    }

    // ---- The function ----------------------------------------------------------

    template <std::size_t M, std::size_t N, template <std::size_t, std::size_t> class Mat>
    std::string mat_to_string(const Mat<M, N> &A, MatPrintOptions opt = {})
    {
        // Pre-format all cells
        std::array<std::array<std::string, N>, M> cell{};
        for (std::size_t i = 0; i < M; ++i)
            for (std::size_t j = 0; j < N; ++j)
                cell[i][j] = format_number(A[i][j], opt);

        // Column widths for alignment
        std::array<std::size_t, N> width{};
        if (opt.align_columns && opt.multiline)
        {
            for (std::size_t j = 0; j < N; ++j)
            {
                std::size_t w = 0;
                for (std::size_t i = 0; i < M; ++i)
                    w = std::max<std::size_t>(w, cell[i][j].size());
                width[j] = w;
            }
        }
        else
        {
            width.fill(0);
        }

        std::ostringstream out;
        const std::string indent(opt.indent, ' ');

        if (opt.multiline)
        {
            out << opt.left_bracket << "\n";
            for (std::size_t i = 0; i < M; ++i)
            {
                out << indent << opt.row_left_bracket;
                for (std::size_t j = 0; j < N; ++j)
                {
                    if (j)
                        out << opt.sep;
                    if (width[j])
                        out << std::setw(static_cast<int>(width[j])) << cell[i][j];
                    else
                        out << cell[i][j];
                }
                out << opt.row_right_bracket;
                if (i + 1 < M)
                    out << opt.row_sep << "\n";
            }
            out << "\n"
                << opt.right_bracket;
        }
        else
        {
            out << opt.left_bracket;
            for (std::size_t i = 0; i < M; ++i)
            {
                if (i)
                    out << opt.row_sep;
                out << opt.row_left_bracket;
                for (std::size_t j = 0; j < N; ++j)
                {
                    if (j)
                        out << opt.sep;
                    out << cell[i][j];
                }
                out << opt.row_right_bracket;
            }
            out << opt.right_bracket;
        }
        return out.str();
    }

    // Optional: stream operator using defaults
    template <std::size_t M, std::size_t N, template <std::size_t, std::size_t> class Mat>
    std::ostream &operator<<(std::ostream &os, const Mat<M, N> &A)
    {
        return os << mat_to_string(A);
    }

}
