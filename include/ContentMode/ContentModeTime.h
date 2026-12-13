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

        // A notification is paged across the tubes once, then the clock resumes.
        std::vector<std::string> notificationPages;
        size_t notificationPageIndex = 0;
        int64_t notificationPageShownAt = 0;

        void UpdateNotificationOverlay();

    public:
        ContentModeTime(serial::Serial* serialConnPtr);
        void OnActivate() override;
        void OnDeactivate() override;
        void OnTick() override;
    };
}

#endif //CONTENTMODETIME_H