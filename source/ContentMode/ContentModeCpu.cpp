#include "ContentMode/ContentModeCpu.h"
#include "platform.h"
#include "loguru.hpp"

#include <string>

using namespace PhalanxTray;

ContentModeCpu::ContentModeCpu(serial::Serial* serialConnPtr) :
    ContentModeBase(EContentModeId::Cpu, "CPU", false, serialConnPtr, "bar")
{
    // Sample once a second; the firmware tweens between values, so a jump looks
    // like a sweep rather than a snap.
    updateFrequency = 1000;
}

void ContentModeCpu::OnActivate()
{
    LOG_F(INFO, "Enabled Content Mode: CPU");
    currentDisplayText = std::to_string(percent);
}

void ContentModeCpu::OnDeactivate()
{
}

void ContentModeCpu::OnTick()
{
    const int usage = Platform::GetCpuUsagePercent();
    if (usage >= 0)
        percent = usage;

    currentDisplayText = std::to_string(percent);
}
