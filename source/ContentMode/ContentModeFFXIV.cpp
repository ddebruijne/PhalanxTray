#include "ContentMode/ContentModeFFXIV.h"
#include "DisplayText.h"
#include "savedata.h"
#include "loguru.hpp"

#include <ctime>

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
    // The clock sub-mode is app-driven, so refresh it here; other content is
    // pushed by the sender and only changes on new data.
    if (showingClock)
    {
        SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();
        std::time_t t = std::time(0);
        std::tm* now = std::localtime(&t);
        currentDisplayText = FormatClock(*sav, *now);

        // The clock only changes once a second, so there is no need to wake 20x.
        updateFrequency = 1000;
        return;
    }

    updateFrequency = 50;
}

// The first parameter of SENDDATA is the sub-mode, the rest is content:
//   Time                     show the clock, per this app's time settings
//   Wildcard|<text>          display <text> (the sender decides what to send)
void ContentModeFFXIV::OnDataReceived(const std::vector<std::string>& data)
{
    if (data.empty())
        return;

    SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();

    if (data[0] == "Time")
    {
        showingClock = true;
        std::time_t t = std::time(0);
        std::tm* now = std::localtime(&t);
        currentDisplayText = FormatClock(*sav, *now);
        return;
    }

    showingClock = false;

    if (data[0] == "Wildcard")
    {
        if (data.size() < 2)
            return;

        // The sender forwards raw content (player HP, a target name, a cast
        // timer); fitting it to the display is this app's job, since it knows
        // the attached model. Numeric content is right-aligned so the digits sit
        // under the display's tubes; names are left as they are.
        const std::string prepared = FitToDisplay(PrepareDisplayText(data[1]), sav->model);
        currentDisplayText = RightAlignNumeric(prepared, sav->model);
        return;
    }

    LOG_F(WARNING, "Unknown FFXIV sub-mode '%s'", data[0].c_str());
}
