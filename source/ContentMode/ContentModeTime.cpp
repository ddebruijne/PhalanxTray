#include "ContentMode/ContentModeTime.h"
#include "NotificationWatcher.h"
#include "fmt/format.h"
#include "savedata.h"
#include "loguru.hpp"

using namespace PhalanxTray;

namespace
{
	// How long each page of a notification is shown. The last page lingers a
	// little so short notifications are readable.
	constexpr int64_t NotificationPageMs = 1200;
	constexpr int64_t NotificationLastPageMs = 3000;

	// Notifications that arrive while another content mode is active are
	// dropped once they are this old, rather than shown late.
	constexpr int64_t NotificationStaleMs = 5000;

	// Flatten whitespace (notifications often carry newlines) and trim.
	std::string Sanitize(std::string text)
	{
		std::string result;
		result.reserve(text.size());

		bool previousWasSpace = true;	// also trims leading spaces
		for (char c : text)
		{
			if (c == '\n' || c == '\r' || c == '\t')
				c = ' ';

			if (c == ' ')
			{
				if (!previousWasSpace)
					result += ' ';
				previousWasSpace = true;
			}
			else
			{
				result += c;
				previousWasSpace = false;
			}
		}

		while (!result.empty() && result.back() == ' ')
			result.pop_back();

		return result;
	}

	std::string ComposeNotificationText(const NotificationWatcher::Notification& notification, ENotificationContent content)
	{
		std::string text;

		switch (content)
		{
			case ENotificationContent::SummaryOnly:
				text = !notification.summary.empty() ? notification.summary : notification.body;
				break;

			case ENotificationContent::AppAndSummary:
				if (!notification.app.empty() && !notification.summary.empty())
					text = notification.app + " " + notification.summary;
				else
					text = !notification.summary.empty() ? notification.summary : notification.app + " " + notification.body;
				break;

			case ENotificationContent::SummaryAndBody:
			default:
				text = notification.summary;
				if (!notification.body.empty())
					text += (text.empty() ? "" : " ") + notification.body;
				break;
		}

		return Sanitize(text);
	}

	// Split into fixed-width pages, since only the Ameise firmware scrolls long
	// text on its own.
	std::vector<std::string> Paginate(const std::string& text, size_t width)
	{
		if (width == 0)
			width = 1;

		std::vector<std::string> pages;
		for (size_t offset = 0; offset < text.size(); offset += width)
			pages.push_back(text.substr(offset, width));

		return pages;
	}
}

ContentModeTime::ContentModeTime(serial::Serial* serialConnPtr) : 
    ContentModeBase(EContentModeId::Time, "Time", false, serialConnPtr)
{
    currentOffset = 0;
    std::time_t t = std::time(0);   // get current system time
    std::tm* now = std::localtime(&t);
    prevHr = now->tm_hour;
}

void ContentModeTime::OnActivate()
{
    LOG_F(INFO, "Enabled Content Mode: Time");
    std::time_t t = std::time(0);   // get current system time
    std::tm* now = std::localtime(&t);
    prevHr = now->tm_hour;

    // Anything that arrived while another mode was active is stale by now.
    notificationPages.clear();
    notificationPageIndex = 0;
    NotificationWatcher::GetInstance().Clear();
}

void ContentModeTime::OnDeactivate()
{
    notificationPages.clear();
    notificationPageIndex = 0;
}

void ContentModeTime::OnTick()
{
    SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();

    std::time_t t = std::time(0);   // get current system time
    std::tm* now = std::localtime(&t);
    
    if (now->tm_sec >= 28 && now->tm_sec <= 32 && sav->timeSettings.showDate)
    {
        switch (sav->model)
        {
            case EModel::Phalanx:
                currentDisplayText = fmt::format("{:02}  {:02}", now->tm_mday, now->tm_mon+1);
                break;
            case EModel::Ameise:
                currentDisplayText = fmt::format("{:02}   {}", now->tm_mday, monthMap[now->tm_mon]);
                break;
            case EModel::Noctiluca:
                currentDisplayText = fmt::format("{:02}{:02}", now->tm_mday, now->tm_mon+1);
                break;
            default:
                break;
        }
    }
    else
    {
        if (prevHr < now->tm_hour)
        {
            prevHr = now->tm_hour;
            currentOffset++;
        }

        //read from map here as we may live switch.
        auto currentOffsetMap = this->timeOffsetMap;
        if (sav->timeSettings.showSeconds)
            currentOffsetMap = this->timeOffsetMapSeconds;

        if (currentOffset >= currentOffsetMap[sav->model].size())
            currentOffset = 0;

        // display data
        currentDisplayText = fmt::format(currentOffsetMap[sav->model][currentOffset], now->tm_hour, now->tm_min, now->tm_sec);
    }

    // A notification, if one is waiting, takes over the display for one pass.
    UpdateNotificationOverlay();
}

void ContentModeTime::UpdateNotificationOverlay()
{
    SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();

    if (!sav->notificationSettings.showNotifications)
    {
        notificationPages.clear();
        notificationPageIndex = 0;
        return;
    }

    const int64_t now = GetSystemTimeMillis();

    if (notificationPages.empty())
    {
        NotificationWatcher::Notification notification;
        if (!NotificationWatcher::GetInstance().TryConsume(notification))
            return;

        if (now - notification.receivedAt > NotificationStaleMs)
            return;

        const std::string text = ComposeNotificationText(notification, sav->notificationSettings.content);
        if (text.empty())
            return;

        notificationPages = Paginate(text, static_cast<size_t>(TubeCount(sav->model)));
        notificationPageIndex = 0;
        notificationPageShownAt = now;
    }
    else
    {
        const bool lastPage = (notificationPageIndex + 1) >= notificationPages.size();
        const int64_t pageDuration = lastPage ? NotificationLastPageMs : NotificationPageMs;

        if (now - notificationPageShownAt >= pageDuration)
        {
            notificationPageIndex++;
            notificationPageShownAt = now;

            if (notificationPageIndex >= notificationPages.size())
            {
                notificationPages.clear();
                notificationPageIndex = 0;
                return;     // the clock text is already in currentDisplayText
            }
        }
    }

    currentDisplayText = notificationPages[notificationPageIndex];
}
