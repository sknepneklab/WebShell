#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace AS
{
    /** Area-weighted least-squares projection onto a prescribed species amount.
     * Minimizes sum_i A_i (c_i - trial_i)^2 with sum_i A_i c_i = amount.
     * For nonnegative input species, an active set additionally imposes c_i >= 0.
     * Signed fields use only the equality constraint. No upper bound is imposed:
     * shrinking a surface patch can require concentrations above the old maximum.
     */
    inline std::vector<double> conservative_scalar_projection(const std::vector<double> &areas,
                                                              const std::vector<double> &trial, long double amount,
                                                              bool nonnegative)
    {
        if (areas.size() != trial.size() || areas.empty() || !std::isfinite(amount) || (nonnegative && amount < 0.0L))
            throw std::invalid_argument("Scalar remap: invalid projection data");
        for (std::size_t i = 0; i < areas.size(); ++i)
            if (!std::isfinite(areas[i]) || areas[i] <= 0.0 || !std::isfinite(trial[i]))
                throw std::invalid_argument("Scalar remap: areas must be positive and values finite");

        std::vector<double> result(trial.size(), 0.0);
        if (nonnegative && amount == 0.0L)
            return result;
        std::vector<bool> free(trial.size(), true);
        for (std::size_t pass = 0; pass <= trial.size(); ++pass)
        {
            long double area = 0.0L, provisional = 0.0L;
            for (std::size_t i = 0; i < trial.size(); ++i)
                if (free[i])
                {
                    area += areas[i];
                    provisional += static_cast<long double>(areas[i]) * trial[i];
                }
            if (area <= 0.0L)
                throw std::runtime_error("Scalar remap: no admissible degrees of freedom");
            const long double shift = (amount - provisional) / area;
            bool removed = false;
            for (std::size_t i = 0; i < trial.size(); ++i)
                if (free[i])
                {
                    const long double value = static_cast<long double>(trial[i]) + shift;
                    if (nonnegative && value < 0.0L)
                    {
                        free[i] = false;
                        result[i] = 0.0;
                        removed = true;
                    }
                    else
                    {
                        result[i] = static_cast<double>(value);
                        if (!std::isfinite(result[i]))
                            throw std::runtime_error("Scalar remap: concentration overflow");
                    }
                }
            if (!removed)
            {
                // Absorb final conversion roundoff into the largest amount.
                // This is O(epsilon) and does not replace the constrained solve.
                std::size_t anchor = 0;
                for (std::size_t i = 1; i < result.size(); ++i)
                    if (std::abs(static_cast<long double>(areas[i]) * result[i]) >
                        std::abs(static_cast<long double>(areas[anchor]) * result[anchor]))
                        anchor = i;
                long double measured = 0.0L;
                for (std::size_t i = 0; i < result.size(); ++i)
                    measured += static_cast<long double>(areas[i]) * result[i];
                const double corrected =
                    static_cast<double>(static_cast<long double>(result[anchor]) + (amount - measured) / areas[anchor]);
                if (!std::isfinite(corrected) || (nonnegative && corrected < 0.0))
                    throw std::runtime_error("Scalar remap: invalid roundoff correction");
                result[anchor] = corrected;
                return result;
            }
        }
        throw std::runtime_error("Scalar remap: active set did not converge");
    }
} // namespace AS
