#ifndef CONTENTMODETIME_H
#define CONTENTMODETIME_H

#include "ContentModeBase.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace PhalanxTray
{
    class ContentModeTime : public ContentModeBase
    {
    private:
        std::unordered_map<EModel, std::vector<std::string>> timeOffsetMap =
        {
            { EModel::Phalanx , {" {:02}{:02} ", "{:02}  {:02}", "{:02}{:02}  ", "  {:02}{:02}"} },
            { EModel::Ameise, {"{:02}{:02}", " {:02}{:02}", " {:02}{:02}", "   {:02}{:02}", "    {:02}{:02}"} },
            { EModel::Noctiluca, {"{:02}{:02}"} },
        };

        std::unordered_map<EModel, std::vector<std::string>> timeOffsetMapSeconds =
        {
            { EModel::Phalanx , {"{:02}{:02}{:02}"} },
            { EModel::Ameise, {"{:02} {:02} {:02}", "{:02}{:02}{:02}  ", "  {:02}{:02}{:02}", "{:02}{:02}  {:02}"} },
            { EModel::Noctiluca, {"{:02}{:02}"} },
        };

        size_t currentOffset;
        uint8_t prevHr;

        // A notification is shown once, then the clock resumes. The Ameise
        // firmware scrolls the text itself; the other displays truncate, so the
        // window is stepped across the text one character at a time.
        struct ScrollFrame
        {
            std::string text;
            int64_t durationMs = 0;
        };

        std::vector<ScrollFrame> notificationFrames;
        size_t notificationFrameIndex = 0;
        int64_t notificationFrameShownAt = 0;

        void UpdateNotificationOverlay();
        void BuildNotificationFrames(const std::string& text, EModel model);
        // Toggle the firmware's fade transition. It is left on for the clock
        // but turned off while a notification is shown, otherwise the app-driven
        // scroll fades on every step and reads as paging.
        void SetNotificationFade(bool fade);

    public:
        ContentModeTime(serial::Serial* serialConnPtr);
        void OnActivate() override;
        void OnDeactivate() override;
        void OnTick() override;
    };
}

#endif //CONTENTMODETIME_H