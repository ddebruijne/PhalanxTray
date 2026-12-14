#ifndef CONTENTMODEPERCENT_H
#define CONTENTMODEPERCENT_H

#include "ContentModeBase.h"
#include <functional>

namespace PhalanxTray
{
    // Shows a 0..100 percentage from a sampler (CPU, RAM, GPU, ...), refreshed on
    // a timer and forwarded to the firmware's bar mode: a progress bar on the
    // alphanumeric board, a right-aligned number on the 7-segment boards.
    class ContentModePercent : public ContentModeBase
    {
    public:
        using Sampler = std::function<int()>;

    private:
        Sampler sampler;
        int percent = 0;

    public:
        ContentModePercent(EContentModeId contentModeId, std::string contentModeName, serial::Serial* serialConnPtr, Sampler sampler);
        void OnActivate() override;
        void OnDeactivate() override;
        void OnTick() override;
    };
}

#endif //CONTENTMODEPERCENT_H
