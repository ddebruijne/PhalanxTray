#ifndef CONTENTMODECPU_H
#define CONTENTMODECPU_H

#include "ContentModeBase.h"

namespace PhalanxTray
{
    // Shows the machine's total CPU usage across all cores as a percentage. It
    // samples the load itself (no sender) and forwards it to the firmware's bar
    // mode, so the Ameise draws it as a progress bar and the 7-segment boards as
    // a number.
    class ContentModeCpu : public ContentModeBase
    {
    private:
        int percent = 0;

    public:
        ContentModeCpu(serial::Serial* serialConnPtr);
        void OnActivate() override;
        void OnDeactivate() override;
        void OnTick() override;
    };
}

#endif //CONTENTMODECPU_H
