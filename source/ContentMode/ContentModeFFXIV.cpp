#include "ContentMode/ContentModeFFXIV.h"
#include "DisplayText.h"
#include "savedata.h"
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
    if (data.empty())
        return;

    // The sender plugin forwards raw content (player HP, a target name, a cast
    // timer); fitting it to the display is this app's job, since it knows the
    // attached model. Numeric content is right-aligned so the digits sit under
    // the display's tubes; names are left as they are.
    SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();
    const std::string prepared = FitToDisplay(PrepareDisplayText(data[0]), sav->model);
    currentDisplayText = RightAlignNumeric(prepared, sav->model);
}
