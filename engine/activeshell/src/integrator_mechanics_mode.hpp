#pragma once

namespace AS
{

    class MechanicsModeProvider
    {
    public:
        enum class Mode
        {
            Explicit,
            Implicit
        };

        virtual ~MechanicsModeProvider() = default;
        virtual Mode mechanics_mode() const = 0;
    };

} // namespace AS