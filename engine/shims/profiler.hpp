#pragma once
// Stands in for the header of ActiveShells: nothing is timed.
namespace AS
{
    class Profiler
    {
    public:
        struct ScopedTimer
        {
            template <class Name>
            explicit ScopedTimer(const Name &) {}
        };
    };
}
