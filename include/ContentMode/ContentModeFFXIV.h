#ifndef CONTENTMODEFFXIV_H
#define CONTENTMODEFFXIV_H

#include "ContentModeBase.h"

namespace PhalanxTray
{
    class ContentModeFFXIV : public ContentModeBase
    {
    private:
        // While the clock sub-mode is active the app draws the time itself, so
        // it keeps ticking even when no new data arrives.
        bool showingClock = false;

    public:
        ContentModeFFXIV(serial::Serial* serialConnPtr);
        void OnActivate() override;
        void OnDeactivate() override;
        void OnTick() override;
        void OnDataReceived(const std::vector<std::string>& data) override;
    };
}

#endif //CONTENTMODEFFXIV_H