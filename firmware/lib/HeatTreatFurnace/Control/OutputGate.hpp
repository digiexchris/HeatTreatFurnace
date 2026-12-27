#ifndef HEATTREATFURNACE_CONTROL_OUTPUT_GATE_HPP
#define HEATTREATFURNACE_CONTROL_OUTPUT_GATE_HPP

#include "Control/IFurnaceIo.hpp"

namespace HeatTreatFurnace::Control
{
    /// The only code that sets the outputs. Never moves K1 while the SSR is on, except to trip
    class OutputGate
    {
    public:
        explicit OutputGate(IFurnaceIo& anIo);

        /// Set the outputs for this cycle. If heating isn't allowed, everything opens at once whatever the request
        void Apply(const PowerRequest& aRequest, bool anIsAllowed);

        /// What the outputs were last set to
        [[nodiscard]] PowerRequest GetOutputs() const;

    private:
        void PrivWrite(const PowerRequest& aRequest);

        IFurnaceIo& myIo;
        PowerRequest myOutputs;
    };
}

#endif // HEATTREATFURNACE_CONTROL_OUTPUT_GATE_HPP
