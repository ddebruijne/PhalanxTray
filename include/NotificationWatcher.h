#ifndef NOTIFICATIONWATCHER_H
#define NOTIFICATIONWATCHER_H

#include <cstdint>
#include <memory>
#include <string>

namespace PhalanxTray
{
	// Captures desktop notifications from the session bus. Linux only; elsewhere
	// Start() reports failure and nothing is captured.
	//
	// The session bus is watched for org.freedesktop.Notifications.Notify calls
	// (via the D-Bus Monitoring interface). The watcher owns a thread that fills
	// a single-slot inbox; the update thread polls TryConsume().
	class NotificationWatcher
	{
	public:
		struct Notification
		{
			std::string app;
			std::string summary;
			std::string body;
			int64_t receivedAt = 0;
		};

		static NotificationWatcher& GetInstance();

		// Implementation detail, defined in the .cpp.
		struct Impl;

		// Returns false when notifications cannot be observed: not Linux, dbus
		// was not available at build time, or the bus refused monitoring.
		bool Start();
		void Stop();
		bool IsRunning() const;

		// Copies the most recent unread notification and clears it.
		bool TryConsume(Notification& out);

		// Drops any pending notification.
		void Clear();

		~NotificationWatcher();

	private:
		NotificationWatcher() = default;
		NotificationWatcher(const NotificationWatcher&) = delete;
		NotificationWatcher& operator=(const NotificationWatcher&) = delete;

		std::unique_ptr<Impl> impl;
	};
}

#endif // NOTIFICATIONWATCHER_H
