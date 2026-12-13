#include "ContentMode/ContentModeTime.h"
#include "NotificationWatcher.h"
#include "Transliterate.h"
#include "fmt/format.h"
#include "savedata.h"
#include "loguru.hpp"

using namespace PhalanxTray;

namespace
{
	// The update thread normally wakes once a second for the clock; while a
	// notification is on screen it wakes often enough to step the scroll.
	constexpr int64_t IdleTickMs = 1000;
	constexpr int64_t NotificationTickMs = 100;

	// App-driven scroll (displays that truncate long text): one character per
	// step, with a longer hold on the first and last frame.
	constexpr int64_t ScrollStepMs = 250;
	constexpr int64_t ScrollHoldMs = 1500;

	// The Ameise firmware scrolls long text itself. These mirror the timing in
	// phalanx/src/DisplayIV4.h (ScrollStartDelayMs / ScrollIntervalMs /
	// ScrollEndDelayMs) so the clock returns right after one pass.
	constexpr int64_t FirmwareScrollStartMs = 3000;
	constexpr int64_t FirmwareScrollStepMs = 250;
	constexpr int64_t FirmwareScrollEndMs = 3000;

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

	// GNotification reports a reverse-DNS app id ("com.plexamp.Plexamp"); show
	// just the last component. Plain display names ("Signal") are left alone.
	std::string ShortAppName(const std::string& app)
	{
		if (app.find(' ') != std::string::npos)
			return app;

		const size_t firstDot = app.find('.');
		const size_t lastDot = app.rfind('.');
		if (firstDot == std::string::npos || firstDot == lastDot)
			return app;		// no dot, or a single one: not an app id

		return app.substr(lastDot + 1);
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
			{
				const std::string app = ShortAppName(notification.app);
				if (!app.empty() && !notification.summary.empty())
					text = app + " - " + notification.summary;
				else
					text = !notification.summary.empty() ? notification.summary : app + " - " + notification.body;
				break;
			}

			case ENotificationContent::SummaryAndBody:
			default:
				text = notification.summary;
				if (!notification.body.empty())
					text += (text.empty() ? "" : " - ") + notification.body;
				break;
		}

		// The display is ASCII only, so romanize/fold what it cannot show.
		return Sanitize(ToDisplayAscii(text));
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
    notificationFrames.clear();
    notificationFrameIndex = 0;
    NotificationWatcher::GetInstance().Clear();

    // Make sure the clock fades again if a notification left it off.
    SetNotificationFade(true);
}

void ContentModeTime::OnDeactivate()
{
    SetNotificationFade(true);
    notificationFrames.clear();
    notificationFrameIndex = 0;
}

void ContentModeTime::SetNotificationFade(bool fade)
{
    if (serialConn == nullptr || !serialConn->isOpen())
        return;

    serialConn->write(fade ? "[TRANS]fade\n" : "[TRANS]none\n");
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

    updateFrequency = notificationFrames.empty() ? IdleTickMs : NotificationTickMs;
}

void ContentModeTime::BuildNotificationFrames(const std::string& text, EModel model)
{
    notificationFrames.clear();
    notificationFrameIndex = 0;

    if (text.empty())
        return;

    const size_t width = static_cast<size_t>(TubeCount(model));

    if (ModelScrollsText(model))
    {
        // Hand the firmware the whole text and wait out one scroll pass.
        const size_t steps = text.size() > width ? text.size() - width : 0;
        const int64_t duration = FirmwareScrollStartMs + static_cast<int64_t>(steps) * FirmwareScrollStepMs + FirmwareScrollEndMs;
        notificationFrames.push_back({ text, duration });
        return;
    }

    if (text.size() <= width)
    {
        notificationFrames.push_back({ text, ScrollHoldMs });
        return;
    }

    // Step a window of the display's width across the text, one character at a
    // time.
    for (size_t offset = 0; offset + width <= text.size(); offset++)
    {
        const bool first = (offset == 0);
        const bool last = (offset + width == text.size());
        const int64_t duration = (first || last) ? ScrollHoldMs : ScrollStepMs;
        notificationFrames.push_back({ text.substr(offset, width), duration });
    }
}

void ContentModeTime::UpdateNotificationOverlay()
{
    SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();

    if (!sav->notificationSettings.showNotifications)
    {
        if (!notificationFrames.empty())
            SetNotificationFade(true);

        notificationFrames.clear();
        notificationFrameIndex = 0;
        return;
    }

    const int64_t now = GetSystemTimeMillis();

    if (notificationFrames.empty())
    {
        NotificationWatcher::Notification notification;
        if (!NotificationWatcher::GetInstance().TryConsume(notification))
            return;

        if (now - notification.receivedAt > NotificationStaleMs)
            return;

        BuildNotificationFrames(ComposeNotificationText(notification, sav->notificationSettings.content), sav->model);
        if (notificationFrames.empty())
            return;

        // No fading while the notification is on screen; restore it when the
        // clock comes back.
        SetNotificationFade(false);
        notificationFrameShownAt = now;
    }
    else if (now - notificationFrameShownAt >= notificationFrames[notificationFrameIndex].durationMs)
    {
        notificationFrameShownAt = now;

        if (++notificationFrameIndex >= notificationFrames.size())
        {
            notificationFrames.clear();
            notificationFrameIndex = 0;
            SetNotificationFade(true);
            return;     // the clock text is already in currentDisplayText
        }
    }

    currentDisplayText = notificationFrames[notificationFrameIndex].text;
}
