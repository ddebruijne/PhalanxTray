#include "ContentMode/ContentModePercent.h"
#include "loguru.hpp"

#include <string>
#include <utility>

using namespace PhalanxTray;

ContentModePercent::ContentModePercent(EContentModeId contentModeId, std::string contentModeName, serial::Serial* serialConnPtr, Sampler sampler) :
    ContentModeBase(contentModeId, contentModeName, false, serialConnPtr, "bar"),
    sampler(std::move(sampler))
{
    // The firmware tweens between values, so the app only sends on change; a
    // short tick keeps a new sample from waiting.
    updateFrequency = 1000;
}

void ContentModePercent::OnActivate()
{
    LOG_F(INFO, "Enabled Content Mode: %s", contentModeName.c_str());
    currentDisplayText = std::to_string(percent);
}

void ContentModePercent::OnDeactivate()
{
}

void ContentModePercent::OnTick()
{
    const int value = sampler ? sampler() : -1;
    if (value >= 0)
        percent = value;

    currentDisplayText = std::to_string(percent);
}
