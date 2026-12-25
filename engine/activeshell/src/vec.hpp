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

using std::size_t;
using std::string;
using std::enable_if_t;
using std::initializer_list;
using std::array;
using std::sqrt;
using std::ostringstream;
using std::fixed;
using std::setprecision;
using std::ostream;

namespace AS
{

// ==================== VECTOR ====================

template <size_t N>
class Vec
{
    static_assert(N == 2 || N == 3, "Vec only supports N = 2 or N = 3.");

public:
    array<double, N> data;

    // Default constructor: zero vector
    constexpr Vec() : data{} {}

    // Direct element constructor (use only for N=2 or N=3)
    template <typename... Args,
              typename = enable_if_t<sizeof...(Args) == N>>
    constexpr Vec(Args... args) : data{{static_cast<double>(args)...}} {}

    // From std::array
    constexpr Vec(const array<double, N>& arr) : data{arr} {}

    // Initializer-list constructor
    constexpr Vec(initializer_list<double> vals) : data{} 
    {
        size_t i = 0;
        for (double v : vals) 
        {
            if (i < N) 
                data[i++] = v;
            else    
                break;
        }
    }

    // Copy/move constructors and assignment defaulted

    // Operator overloads
    constexpr Vec operator+(const Vec &rhs) const
    {
        Vec result;
        for (size_t i = 0; i < N; ++i)
            result.data[i] = data[i] + rhs.data[i];
        return result;
    }

    constexpr Vec operator-(const Vec &rhs) const
    {
        Vec result;
        for (size_t i = 0; i < N; ++i)
            result.data[i] = data[i] - rhs.data[i];
        return result;
    }

    constexpr Vec& operator+=(const Vec &rhs)
    {
        for (size_t i = 0; i < N; ++i)
            data[i] += rhs.data[i];
        return *this;
    }

    constexpr Vec& operator-=(const Vec &rhs)
    {
        for (size_t i = 0; i < N; ++i)
            data[i] -= rhs.data[i];
        return *this;
    }

    constexpr Vec operator-() const
    {
        Vec result;
        for (size_t i = 0; i < N; ++i)
            result.data[i] = -data[i];
        return result;
    }

    constexpr Vec operator*(double s) const
    {
        Vec result;
        for (size_t i = 0; i < N; ++i)
            result.data[i] = data[i] * s;
        return result;
    }

    constexpr Vec& operator*=(double s)
    {
        for (size_t i = 0; i < N; ++i)
            data[i] *= s;
        return *this;
    }

    constexpr Vec operator/(double s) const
    {
        Vec result;
        double inv = 1.0 / s;
        for (size_t i = 0; i < N; ++i)
            result.data[i] = data[i] * inv;
        return result;
    }

    // Indexing
    constexpr double operator[](size_t i) const { return data[i]; }
    constexpr double& operator[](size_t i)      { return data[i]; }

    // Length and squared length
    double len() const
    {
        double sum = 0.0;
        for (auto v : data) sum += v * v;
        return std::sqrt(sum);
    }
    double len2() const
    {
        double sum = 0.0;
        for (auto v : data) sum += v * v;
        return sum;
    }

    // Normalized version
    Vec normalized() const
    {
        double l = len();
        if (l > 0.0)
        {
            Vec result;
            for (size_t i = 0; i < N; ++i)
                result.data[i] = data[i] / l;
            return result;
        }
        return Vec{}; // zero vector if norm is zero
    }

    // Nomalised version 
    Vec unit() const
    {
        return normalized();
    }

    // Dot product
    constexpr double dot(const Vec& rhs) const
    {
        double s = 0.0;
        for (size_t i = 0; i < N; ++i)
            s += data[i] * rhs.data[i];
        return s;
    }

    // 3D Cross product (vector)
    template <std::size_t NN = N>
    constexpr std::enable_if_t<NN == 3, Vec>
    cross(const Vec& rhs) const
    {
        return Vec(
            data[1]*rhs.data[2] - data[2]*rhs.data[1],
            data[2]*rhs.data[0] - data[0]*rhs.data[2],
            data[0]*rhs.data[1] - data[1]*rhs.data[0]);
    }

    // 2D Cross product (returns scalar, like determinant)
    template <std::size_t NN = N>
    constexpr std::enable_if_t<NN == 2, double>
    cross(const Vec& rhs) const
    {
        return data[0]*rhs.data[1] - data[1]*rhs.data[0];
    }

    // is_zero
    constexpr bool is_zero() const
    {
        for (std::size_t i = 0; i < N; ++i)
            if (data[i] != 0.0) return false;
        return true;
    }

    // as_array
    constexpr std::array<double, N> as_array() const { return data; }

    // toString
    string toString() const
    {
        ostringstream os;
        os << '(' << fixed << setprecision(2);
        for (size_t i = 0; i < N; ++i)
        {
            os << data[i];
            if (i + 1 != N) os << ", ";
        }
        os << ')';
        return os.str();
    }
};

// Scalar multiplication (scalar * Vec)
template <size_t N>
constexpr Vec<N> operator*(double s, const Vec<N> &v)
{
    return v * s;
}

// Dot product (free function)
template <size_t N>
constexpr double dot(const Vec<N>& a, const Vec<N>& b)
{
    return a.dot(b);
}

// ostream
template <size_t N>
inline ostream& operator<<(ostream& os, const Vec<N>& v)
{
    os << '(';
    for (size_t i = 0; i < N; ++i)
    {
        os << v[i];
        if (i + 1 != N) os << ", ";
    }
    os << ')';
    return os;
}



} // namespace AS
