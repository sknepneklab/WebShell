#pragma once

#include <random>

namespace AS
{

  /*! Class handles random numbers in the system */
  class RNG
  {
  public:
    
    //! Constructor (initialize random number generator)
    RNG(unsigned int seed) : _generator(seed), _uniform_distribution(0.0,1.0), _normal_distribution(0.0,1.0) { }
    
    //! Destructor
    ~RNG() { }
    
    //! Return random number between 0 and 1
    double drnd()
    {
        return _uniform_distribution(_generator);
    }
    
    //! Return random integer between 0 and N
    int lrnd(int N)
    {
        return static_cast<int>(N*drnd());
    }
    
    //! Return a Gaussian distributed number with a given standard deviation
    double gauss_rng()
    {
        return _normal_distribution(_generator);
    }

    //! Return a Gaussian random number from a normal distribution with a given mean and standard deviation
    double normal(double avg, double std)
    {
        return avg + std * gauss_rng();
    }

  private:
    
    std::mt19937_64 _generator;  //!< Mersenne Twister engine 
    std::uniform_real_distribution<double> _uniform_distribution;  // Uniform random numbers
    std::normal_distribution<double> _normal_distribution; // Gaussian distribution zero mean, unit variance
    
  };

}