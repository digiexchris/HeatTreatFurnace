#include "Control/OutputGate.hpp"

namespace HeatTreatFurnace::Control
{
    OutputGate::OutputGate(IFurnaceIo& anIo)
        : myIo(anIo)
    {
    }

    void OutputGate::Apply(const PowerRequest& aRequest, bool anIsAllowed)
    {
        myIo.SetK2Hold(anIsAllowed);

        if (!anIsAllowed)
        {
            PrivWrite(PowerRequest{});
        }
        else if (aRequest.closeK1 != myOutputs.closeK1)
        {
            // Switch the SSR off first, and move K1 only once it has been off for a cycle
            const bool canMove = myOutputs.ssr.mode == SsrMode::Off;
            PowerRequest next;
            next.closeK1 = canMove ? aRequest.closeK1 : myOutputs.closeK1;
            PrivWrite(next);
        }
        else
        {
            PrivWrite(aRequest);
        }
    }

    PowerRequest OutputGate::GetOutputs() const
    {
        return myOutputs;
    }

    void OutputGate::PrivWrite(const PowerRequest& aRequest)
    {
        myIo.SetSsr(aRequest.ssr);
        myIo.SetK1(aRequest.closeK1);
        myOutputs = aRequest;
    }
}
