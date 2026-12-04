#pragma once
#include "base/types.h"

namespace nx::reflectionProbe
{
    // A single capture owns its target until all six reads are complete.
    // Advance only after successful work, never more than one phase per
    // eligible view. A cancellation resets both face and phase.
    enum class CapturePhase : u8 { Draw, Read, Assemble, Upload, Complete };

    struct CaptureSchedule
    {
        CapturePhase phase=CapturePhase::Draw;
        u32 face=0;
        void reset(){phase=CapturePhase::Draw;face=0;}
        void advance()
        {
            switch(phase)
            {
            case CapturePhase::Draw:phase=CapturePhase::Read;break;
            case CapturePhase::Read:
                if(++face==6)phase=CapturePhase::Assemble;
                else phase=CapturePhase::Draw;
                break;
            case CapturePhase::Assemble:phase=CapturePhase::Upload;break;
            case CapturePhase::Upload:phase=CapturePhase::Complete;break;
            case CapturePhase::Complete:break;
            }
        }
    };
}
