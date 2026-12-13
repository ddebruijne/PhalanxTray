#include "NotificationWatcher.h"
#include "defines.h"
#include "loguru.hpp"

#include <cstring>
#include <mutex>
#include <utility>

#if defined(__linux__) && defined(PHALANXTRAY_HAVE_DBUS)
	#define PHALANXTRAY_DBUS 1
	#include <dbus/dbus.h>
	#include <atomic>
	#include <thread>
#endif

using namespace PhalanxTray;

namespace PhalanxTray
{
#if defined(PHALANXTRAY_DBUS)

	struct NotificationWatcher::Impl
	{
		DBusConnection* conn = nullptr;
		std::thread thread;
		std::atomic<bool> running{false};

		std::mutex mutex;
		NotificationWatcher::Notification pending;
		bool hasPending = false;

		std::string lastSignature;
		int64_t lastSignatureAt = 0;
	};

	namespace
	{
		// GNOME forwards the same notification to more than one recipient (and a
		// sandboxed app's notification goes through the portal as well), so
		// identical notifications that arrive back to back are collapsed.
		constexpr int64_t DedupeWindowMs = 2000;

		void StoreNotification(NotificationWatcher::Impl* impl, NotificationWatcher::Notification notification)
		{
			if (notification.summary.empty() && notification.body.empty())
				return;

			const std::string signature = notification.app + '\x1f' + notification.summary + '\x1f' + notification.body;

			std::lock_guard<std::mutex> lock(impl->mutex);
			if (signature == impl->lastSignature && (notification.receivedAt - impl->lastSignatureAt) < DedupeWindowMs)
				return;

			impl->lastSignature = signature;
			impl->lastSignatureAt = notification.receivedAt;
			impl->pending = std::move(notification);
			impl->hasPending = true;
		}

		// org.freedesktop.Notifications.Notify (libnotify), signature susssasa{sv}i.
		// The strings we want are app_name (0), summary (3) and body (4).
		void HandleNotify(NotificationWatcher::Impl* impl, DBusMessage* message)
		{
			NotificationWatcher::Notification notification;
			notification.receivedAt = GetSystemTimeMillis();

			DBusMessageIter args;
			if (dbus_message_iter_init(message, &args))
			{
				int index = 0;
				do
				{
					if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING)
					{
						const char* value = "";
						dbus_message_iter_get_basic(&args, &value);

						switch (index)
						{
							case 0: notification.app = value; break;
							case 3: notification.summary = value; break;
							case 4: notification.body = value; break;
							default: break;
						}
					}
					index++;
				} while (dbus_message_iter_next(&args));
			}

			StoreNotification(impl, std::move(notification));
		}

		// org.gtk.Notifications.AddNotification (GNotification), signature
		// ssa{sv}: app_id, id, then a dict with "title" and "body". This is how
		// apps using GNotification deliver notifications, and how the
		// notification portal relays a sandboxed app's (e.g. a Flatpak Electron
		// app like Plexamp) to GNOME Shell.
		void HandleGNotification(NotificationWatcher::Impl* impl, DBusMessage* message)
		{
			NotificationWatcher::Notification notification;
			notification.receivedAt = GetSystemTimeMillis();

			DBusMessageIter args;
			if (!dbus_message_iter_init(message, &args))
				return;

			if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING)
			{
				const char* app = "";
				dbus_message_iter_get_basic(&args, &app);
				notification.app = app;
			}

			if (!dbus_message_iter_next(&args))     // id, unused
				return;

			if (!dbus_message_iter_next(&args) || dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_ARRAY)
				return;

			DBusMessageIter dict;
			dbus_message_iter_recurse(&args, &dict);
			while (dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_DICT_ENTRY)
			{
				DBusMessageIter entry;
				dbus_message_iter_recurse(&dict, &entry);

				const char* key = nullptr;
				if (dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_STRING)
					dbus_message_iter_get_basic(&entry, &key);

				if (key != nullptr && dbus_message_iter_next(&entry) &&
					dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_VARIANT)
				{
					DBusMessageIter variant;
					dbus_message_iter_recurse(&entry, &variant);

					if (dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_STRING)
					{
						const char* value = "";
						dbus_message_iter_get_basic(&variant, &value);

						if (std::strcmp(key, "title") == 0)
							notification.summary = value;
						else if (std::strcmp(key, "body") == 0)
							notification.body = value;
					}
				}

				dbus_message_iter_next(&dict);
			}

			StoreNotification(impl, std::move(notification));
		}

		void WatchLoop(NotificationWatcher::Impl* impl)
		{
			loguru::set_thread_name("Notify Thread");

			while (impl->running)
			{
				dbus_connection_read_write(impl->conn, 100);

				DBusMessage* message;
				while ((message = dbus_connection_pop_message(impl->conn)) != nullptr)
				{
					if (dbus_message_is_method_call(message, "org.freedesktop.Notifications", "Notify"))
						HandleNotify(impl, message);
					else if (dbus_message_is_method_call(message, "org.gtk.Notifications", "AddNotification"))
						HandleGNotification(impl, message);

					dbus_message_unref(message);
				}
			}
		}
	}

	bool NotificationWatcher::Start()
	{
		if (impl != nullptr)
			return impl->running;

		impl = std::make_unique<Impl>();

		DBusError error;
		dbus_error_init(&error);

		DBusConnection* conn = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
		if (conn == nullptr)
		{
			LOG_F(WARNING, "Notifications: cannot reach the session bus (%s)", error.message ? error.message : "unknown error");
			dbus_error_free(&error);
			impl.reset();
			return false;
		}
		dbus_connection_set_exit_on_disconnect(conn, FALSE);

		// Ask the bus to deliver notification calls to us. This turns the
		// connection into a monitor, which is why it is a private connection.
		DBusMessage* request = dbus_message_new_method_call(
			"org.freedesktop.DBus", "/org/freedesktop/DBus",
			"org.freedesktop.DBus.Monitoring", "BecomeMonitor");

		DBusMessageIter args;
		DBusMessageIter rules;
		dbus_message_iter_init_append(request, &args);
		dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "s", &rules);

		const char* ruleList[] =
		{
			"interface='org.freedesktop.Notifications',member='Notify'",
			"interface='org.gtk.Notifications',member='AddNotification'",
		};
		for (const char* rule : ruleList)
			dbus_message_iter_append_basic(&rules, DBUS_TYPE_STRING, &rule);

		dbus_message_iter_close_container(&args, &rules);
		dbus_uint32_t flags = 0;
		dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &flags);

		DBusMessage* reply = dbus_connection_send_with_reply_and_block(conn, request, 5000, &error);
		dbus_message_unref(request);

		if (reply == nullptr)
		{
			LOG_F(WARNING, "Notifications: the session bus refused monitoring (%s)", error.message ? error.message : "unknown error");
			dbus_error_free(&error);
			dbus_connection_close(conn);
			dbus_connection_unref(conn);
			impl.reset();
			return false;
		}
		dbus_message_unref(reply);

		impl->conn = conn;
		impl->running = true;
		impl->thread = std::thread(WatchLoop, impl.get());
		return true;
	}

	void NotificationWatcher::Stop()
	{
		if (impl == nullptr)
			return;

		impl->running = false;
		if (impl->thread.joinable())
			impl->thread.join();

		if (impl->conn != nullptr)
		{
			dbus_connection_close(impl->conn);
			dbus_connection_unref(impl->conn);
			impl->conn = nullptr;
		}

		impl.reset();
	}

	bool NotificationWatcher::IsRunning() const
	{
		return impl != nullptr && impl->running;
	}

	bool NotificationWatcher::TryConsume(Notification& out)
	{
		if (impl == nullptr)
			return false;

		std::lock_guard<std::mutex> lock(impl->mutex);
		if (!impl->hasPending)
			return false;

		out = std::move(impl->pending);
		impl->pending = Notification{};
		impl->hasPending = false;
		return true;
	}

	void NotificationWatcher::Clear()
	{
		if (impl == nullptr)
			return;

		std::lock_guard<std::mutex> lock(impl->mutex);
		impl->pending = Notification{};
		impl->hasPending = false;
	}

#else

	struct NotificationWatcher::Impl {};

	bool NotificationWatcher::Start() { return false; }
	void NotificationWatcher::Stop() {}
	bool NotificationWatcher::IsRunning() const { return false; }
	bool NotificationWatcher::TryConsume(Notification&) { return false; }
	void NotificationWatcher::Clear() {}

#endif

	NotificationWatcher& NotificationWatcher::GetInstance()
	{
		static NotificationWatcher instance;
		return instance;
	}

	NotificationWatcher::~NotificationWatcher()
	{
		Stop();
	}
}
