#include "ContentMode/ContentModeFFXIV.h"
#include "loguru.hpp"

using namespace PhalanxTray;

ContentModeFFXIV::ContentModeFFXIV(serial::Serial* serialConnPtr) : 
    ContentModeBase(EContentModeId::FinalFantasyXIV, "Final Fantasy XIV", true, serialConnPtr)
{
    // Poll the UDP queue at ~20 Hz. The old value (1 ms) woke the update thread
    // 1000 times a second for an empty OnTick.
    updateFrequency = 50;
}

void ContentModeFFXIV::OnActivate()
{
    LOG_F(INFO, "Enabled Content Mode: Final Fantasy XIV");
    currentDisplayText = "ff";
}

void ContentModeFFXIV::OnDeactivate()
{
}

void ContentModeFFXIV::OnTick()
{
}

void ContentModeFFXIV::OnDataReceived(const std::vector<std::string>& data)
{
    if (!data.empty())
        currentDisplayText = data[0];
}
