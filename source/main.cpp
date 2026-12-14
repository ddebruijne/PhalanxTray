#include "tray.hpp"
#include "serial/serial.h"
#include "asio.hpp"
#include "loguru.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "savedata.h"
#include "platform.h"
#include "NotificationWatcher.h"
#include "SerialLink.h"
#include "ContentMode/ContentModeTime.h"
#include "ContentMode/ContentModeFFXIV.h"
#include "ContentMode/ContentModePercent.h"

using namespace Tray;
using namespace PhalanxTray;

TrayIcon tr = { Platform::GetTrayIcon(), "icon.ico", "Phalanx Tray App" };
TrayMenu status = { "Disconnected", false };
TrayMenu comPorts = { "Serial Port", true, false, false, nullptr };
TrayMenu model;
TrayMenu settingsMenu;
TrayMenu contentModeMenu = { "Content mode", true, false, false, nullptr };

serial::Serial serialConn;
serial::Timeout timeout(std::numeric_limits<uint32_t>::max(), 1000, 0, 1000, 0);
std::string lastKnownDisplayText = "";

// How often to check that a live link is still there, and how long to wait
// between reconnect attempts while the clock is unplugged.
constexpr int64_t SerialProbeMs = 2000;
constexpr int64_t ReconnectRetryMs = 2000;

std::thread tickThread;
std::atomic<bool> ticking = false;

// The user has chosen a port and the app should be connected to it. The main
// loop keeps that true: when the link drops (the clock was unplugged) it drops
// the stale handle and reopens the same port, so plugging the clock back in
// brings the display back without touching the menu.
std::atomic<bool> g_serialWanted = false;
int64_t g_nextReconnectAttempt = 0;	// main thread only

// A replug powers the clock up, and its firmware blocks in setup() while it
// connects to WiFi, so the [MODE] command sent right after opening the port can
// be dropped. The firmware answers [OK]<mode> once it is in that mode, so the
// update thread keeps asking until it does. These are touched only on the update
// thread, except for the initial set in attemptConnect.
std::atomic<bool> g_serialModePending = false;
std::string g_serialResponse;
int64_t g_serialModeResendAt = 0;
int g_serialModeResends = 0;
constexpr int64_t SerialModeResendMs = 750;
constexpr int SerialModeMaxResends = 60;	// ~45s, then stop pestering the clock

// The tray menu and the content-mode registry are shared between the update
// thread and the GTK/tray thread, so guard the registry with a mutex. The tray
// itself is only ever touched on the main thread: the update thread raises
// g_trayDirty and the main loop rebuilds the menu.
std::mutex g_stateMutex;
std::atomic<bool> g_trayDirty = false;
std::atomic<EContentModeId> g_pendingSwitch = EContentModeId::Unknown;

// Set from a termination signal (system shutdown, Ctrl+C). The main loop notices
// it and runs the normal disconnect, so the firmware is told to leave serial
// mode instead of being left waiting for text that will never come.
volatile std::sig_atomic_t g_shutdownRequested = 0;

extern "C" void handleTerminationSignal(int)
{
	g_shutdownRequested = 1;
}

std::shared_ptr<ContentModeBase> currentContentMode = nullptr;
std::unordered_map<EContentModeId, std::shared_ptr<ContentModeBase>> contentModes;

asio::io_context io_context;
asio::ip::udp::endpoint udpReceiver(asio::ip::address_v4::any(), 11001);
std::unique_ptr<asio::ip::udp::socket> udpSocket;

void buildContentModeMenu();

// Ask the firmware for a device mode and wait for its ack. The command is sent
// here, and the firmware answers [OK]<mode> specifically, so an [OK] produced by
// another command (the [TRANS] the outgoing mode sends on deactivate) can never
// be mistaken for this request's ack.
void RequestFirmwareMode(const std::string& mode)
{
	WriteSerial(&serialConn, "[MODE]" + mode + "\n");

	g_serialResponse.clear();
	g_serialModeResends = 1;
	g_serialModeResendAt = GetSystemTimeMillis() + SerialModeResendMs;
	g_serialModePending = true;
}

std::string CurrentFirmwareMode()
{
	std::lock_guard<std::mutex> lock(g_stateMutex);
	return currentContentMode ? currentContentMode->firmwareMode : std::string("serial");
}

// The system monitors (CPU/RAM/GPU) differ only in their sampler.
std::shared_ptr<ContentModeBase> MakePercentMode(EContentModeId contentModeId, serial::Serial* serialConnPtr)
{
	switch (contentModeId)
	{
		case EContentModeId::Cpu:
			return std::make_shared<ContentModePercent>(contentModeId, "CPU", serialConnPtr,
				[]{ return Platform::GetCpuUsagePercent(); });

		case EContentModeId::Ram:
			return std::make_shared<ContentModePercent>(contentModeId, "RAM", serialConnPtr,
				[]{ return Platform::GetRamUsagePercent(); });

		case EContentModeId::Gpu:
			return std::make_shared<ContentModePercent>(contentModeId, "GPU", serialConnPtr,
				[]{ return Platform::GetGpuUsagePercent(SaveHandler::GetInstance().GetCurrentSaveData()->gpuIndex); });

		default:
			return nullptr;
	}
}

void createContentMode(EContentModeId contentModeId)
{
	std::lock_guard<std::mutex> lock(g_stateMutex);

	// check if content mode already exists & block
	if (contentModes.find(contentModeId) != contentModes.end())
		return;

	std::shared_ptr<ContentModeBase> newContentMode;
	switch(contentModeId) 
	{
		case EContentModeId::Time:
			newContentMode = std::make_shared<ContentModeTime>(&serialConn);
			break;
		case EContentModeId::FinalFantasyXIV:
			newContentMode = std::make_shared<ContentModeFFXIV>(&serialConn);
			break;
		case EContentModeId::Cpu:
		case EContentModeId::Ram:
		case EContentModeId::Gpu:
			newContentMode = MakePercentMode(contentModeId, &serialConn);
			if (newContentMode == nullptr)
				return;
			break;
		default:
			LOG_F(ERROR, "Could not create content mode %d", static_cast<int>(contentModeId));
			return;		// never insert a null content mode
	}

	if (currentContentMode != nullptr && serialConn.isOpen())
		currentContentMode->OnDeactivate();

	contentModes.insert({contentModeId, newContentMode});
	currentContentMode = newContentMode;

	if (serialConn.isOpen())
		currentContentMode->OnActivate();

	if (serialConn.isOpen())
		RequestFirmwareMode(newContentMode->firmwareMode);

	g_trayDirty = true;
}

void killContentMode(EContentModeId contentModeId)
{
	// The built-in clock is the fallback content mode and is never torn down.
	if (contentModeId == EContentModeId::Time)
		return;

	std::lock_guard<std::mutex> lock(g_stateMutex);

	auto it = contentModes.find(contentModeId);
	if (it == contentModes.end())
		return;

	if (currentContentMode == it->second)
	{
		if (serialConn.isOpen())
			currentContentMode->OnDeactivate();

		auto timeIt = contentModes.find(EContentModeId::Time);
		currentContentMode = (timeIt != contentModes.end()) ? timeIt->second : nullptr;

		if (currentContentMode != nullptr && serialConn.isOpen())
			currentContentMode->OnActivate();

		if (serialConn.isOpen())
			RequestFirmwareMode(currentContentMode->firmwareMode);
	}

	contentModes.erase(it);
	g_trayDirty = true;
}

void switchContentMode(EContentModeId contentModeId)
{
	std::lock_guard<std::mutex> lock(g_stateMutex);

	auto it = contentModes.find(contentModeId);
	if (it == contentModes.end() || it->second == currentContentMode)
		return;

	if (currentContentMode != nullptr && serialConn.isOpen())
		currentContentMode->OnDeactivate();

	currentContentMode = it->second;

	if (serialConn.isOpen())
		currentContentMode->OnActivate();

	if (serialConn.isOpen())
		RequestFirmwareMode(currentContentMode->firmwareMode);

	g_trayDirty = true;
}

void updateKeepalive(EContentModeId contentModeId, int64_t now)
{
	bool found = false;
	{
		std::lock_guard<std::mutex> lock(g_stateMutex);
		auto it = contentModes.find(contentModeId);
		if (it != contentModes.end())
		{
			it->second->lastKeepaliveTimestamp = now;
			found = true;
		}
	}

	if (!found)
		createContentMode(contentModeId);	// TODO don't bring to foreground.
}

void deliverData(EContentModeId contentModeId, const std::vector<std::string>& data)
{
	std::lock_guard<std::mutex> lock(g_stateMutex);
	auto it = contentModes.find(contentModeId);
	if (it != contentModes.end() && it->second != nullptr)
		it->second->OnDataReceived(data);
}

// Tell a sender what the attached display can do, so it can decide what content
// to send (e.g. a name vs. a number). Format: CAPS|ContentModeId|Tubes|Text,
// where Text is 1 when the display can show letters. Sent in reply to HELLO and
// KEEPALIVE, so a sender that starts before the port is open still gets the
// current values once it opens.
void sendCapabilities(EContentModeId contentModeId, const asio::ip::udp::endpoint& sender)
{
	if (udpSocket == nullptr)
		return;

	const EModel model = SaveHandler::GetInstance().GetCurrentSaveData()->model;
	const bool supportsText = true;	// all current models render ASCII text
	const std::string reply = "CAPS|" + std::to_string(static_cast<int>(contentModeId))
		+ "|" + std::to_string(TubeCount(model))
		+ "|" + (supportsText ? "1" : "0");

	try
	{
		udpSocket->send_to(asio::buffer(reply), sender);
	}
	catch (const std::exception& e)
	{
		LOG_F(WARNING, "Failed to send capabilities: %s", e.what());
	}
}

void handlePacket(const std::string& packet, const asio::ip::udp::endpoint& sender, int64_t now)
{
	std::vector<std::string> commandArray = SplitString(packet);
	if (commandArray.empty())
		return;

	auto commandIt = commandMap.find(commandArray[0]);
	if (commandIt == commandMap.end())
	{
		LOG_F(WARNING, "Unable to determine command");
		return;
	}
	ECommand command = commandIt->second;
	commandArray.erase(commandArray.begin());

	if (commandArray.empty())
	{
		LOG_F(WARNING, "Malformed packet: missing content mode id");
		return;
	}

	auto contentModeIt = contentModeMap.find(commandArray[0]);
	if (contentModeIt == contentModeMap.end())
	{
		LOG_F(WARNING, "Unknown content mode id '%s'", commandArray[0].c_str());
		return;
	}
	EContentModeId contentModeId = contentModeIt->second;
	commandArray.erase(commandArray.begin());

	switch (command)
	{
		case ECommand::Hello:
			createContentMode(contentModeId);
			sendCapabilities(contentModeId, sender);
			break;
		case ECommand::Keepalive:
			updateKeepalive(contentModeId, now);
			sendCapabilities(contentModeId, sender);
			break;
		case ECommand::SendData:
			deliverData(contentModeId, commandArray);
			break;
		case ECommand::Goodbye:
			killContentMode(contentModeId);
			break;
	}
}

void onTick()
{
	const int64_t systemTimeMillis = GetSystemTimeMillis();

	// Apply a content-mode switch requested from the tray menu.
	const EContentModeId requestedSwitch = g_pendingSwitch.exchange(EContentModeId::Unknown);
	if (requestedSwitch != EContentModeId::Unknown)
		switchContentMode(requestedSwitch);

	// Handle incoming commands
	if (udpSocket != nullptr)
	{
		static std::array<char, 65536> buffer;
		while (udpSocket->available())
		{
			asio::ip::udp::endpoint sender;
			const std::size_t bytes_transferred = udpSocket->receive_from(asio::buffer(buffer), sender);
			handlePacket(std::string(buffer.data(), bytes_transferred), sender, systemTimeMillis);
		}
	}

	// Check if any keepalives expired
	EContentModeId toRemove = EContentModeId::Unknown;
	{
		std::lock_guard<std::mutex> lock(g_stateMutex);
		for (auto& pair : contentModes)
		{
			if(!pair.second->usesKeepalive)
				continue;

			if ((systemTimeMillis - pair.second->lastKeepaliveTimestamp) > 10000)
			{
				toRemove = pair.first;
				break;
			}
		}
	}

	if(toRemove != EContentModeId::Unknown)
		killContentMode(toRemove);

	// Update the current content mode.
	int updateFrequency = 2000;
	std::shared_ptr<ContentModeBase> mode;
	{
		std::lock_guard<std::mutex> lock(g_stateMutex);
		mode = currentContentMode;
	}

	if (mode != nullptr)
	{
		mode->OnTick();
		if(lastKnownDisplayText != mode->currentDisplayText)
		{
			// A write can fail if the clock was unplugged. WriteSerial flags the
			// link as lost instead of throwing, and the main loop reconnects.
			if (WriteSerial(&serialConn, mode->currentDisplayText + "\n"))
				lastKnownDisplayText = mode->currentDisplayText;
		}

		updateFrequency = mode->updateFrequency;
	}
	
	std::this_thread::sleep_for(std::chrono::milliseconds(updateFrequency));
}

// The tray status is owned by the main thread. Only touch it here, and only
// refresh the menu when the text actually changes, so the reconnect loop does
// not repaint the tray every couple of seconds.
void SetStatus(const std::string& text)
{
	if (status.text == text)
		return;

	status.text = text;
	g_trayDirty = true;
}

void stopUpdateThread()
{
	ticking = false;
	if (tickThread.joinable())
		tickThread.join();
}

// close() can throw (the device may be gone); a failure to close must not take
// the app down.
void SafeClose()
{
	if (!serialConn.isOpen())
		return;

	try
	{
		serialConn.close();
	}
	catch (const std::exception& e)
	{
		LOG_F(ERROR, "Closing the serial port failed: %s", e.what());
	}
}

bool attemptConnect()
{
	SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();
	if (strlen(sav->serialport) == 0)
		return false;

	if (serialConn.isOpen())
		return true;

	stopUpdateThread();	// no worker should outlive the handle it writes to

	serialConn.setPort(std::string(sav->serialport));
	serialConn.setBaudrate(115200);
	serialConn.setTimeout(timeout);

	try
	{
		serialConn.open();
	}
	catch (const std::exception& e)
	{
		LOG_F(ERROR, "Opening %s failed: %s", sav->serialport, e.what());
	}

	if (!serialConn.isOpen())
	{
		SetStatus(std::string("Waiting for ") + sav->serialport);
		return false;
	}

	SetStatus(std::string("Connected to ") + sav->serialport);

	// Ask for the active content mode's firmware mode. The clock may still be
	// booting, so the update thread keeps asking until the firmware answers.
	RequestFirmwareMode(CurrentFirmwareMode());

	{
		std::lock_guard<std::mutex> lock(g_stateMutex);
		if (currentContentMode != nullptr)
			currentContentMode->OnActivate();
	}

	// Force the first tick after (re)connecting to write, even when the text
	// matches what was on screen before the drop.
	lastKnownDisplayText.clear();

	ticking = true;
	tickThread = std::thread([](){
		loguru::set_thread_name("Update Thread");
		int64_t nextProbe = GetSystemTimeMillis() + SerialProbeMs;
		while(ticking)
		{
			// Nothing may escape this thread: an exception out of the thread
			// function aborts the whole process. Treat any failure as a lost
			// link so the main thread tears down and reconnects.
			try
			{
				onTick();
			}
			catch (const std::exception& e)
			{
				LOG_F(ERROR, "Update tick failed: %s", e.what());
				FlagSerialLost();
			}
			catch (...)
			{
				LOG_F(ERROR, "Update tick failed");
				FlagSerialLost();
			}

			// The clock powers up on a replug and its firmware blocks while it
			// connects to WiFi, so the [MODE]serial sent at connect can be
			// dropped. Keep asking until the firmware answers [OK]; entering
			// serial mode clears the display, so redraw once it is confirmed.
			if (g_serialModePending)
			{
				g_serialResponse += ReadSerialAvailable(&serialConn);

				// The firmware answers [OK]<mode>. A plain [OK], e.g. from the
				// [TRANS] the outgoing mode sends, must not count as the ack.
				const std::string expected = "[OK]" + CurrentFirmwareMode();
				if (g_serialResponse.find(expected) != std::string::npos)
				{
					g_serialModePending = false;
					g_serialResponse.clear();
					lastKnownDisplayText.clear();
					LOG_F(INFO, "Clock acknowledged the firmware mode");
				}
				else
				{
					if (g_serialResponse.size() > 8192)
						g_serialResponse.erase(0, g_serialResponse.size() - 8192);

					const int64_t now = GetSystemTimeMillis();
					if (g_serialModeResends >= SerialModeMaxResends)
						g_serialModePending = false;	// give up; keep operating
					else if (now >= g_serialModeResendAt)
					{
						WriteSerial(&serialConn, "[MODE]" + CurrentFirmwareMode() + "\n");
						g_serialModeResends++;
						g_serialModeResendAt = now + SerialModeResendMs;
					}
				}
			}

			// A cheap liveness probe. Unlike isOpen() (which only says we once
			// opened the port) this fails once the device is unplugged, so a
			// drop is noticed even when the clock has nothing new to draw. The
			// flag is picked up by serviceSerial() on the main thread.
			const int64_t now = GetSystemTimeMillis();
			if (now >= nextProbe)
			{
				ProbeSerial(&serialConn);
				nextProbe = now + SerialProbeMs;
			}
		}
	});

	return true;
}

void attemptDisconnect()
{
	stopUpdateThread();
	g_serialModePending = false;

	if (!serialConn.isOpen())
		return;

	{
		std::lock_guard<std::mutex> lock(g_stateMutex);
		if (currentContentMode != nullptr)
			currentContentMode->OnDeactivate();
	}

	// Best effort: the device may already be gone, so neither the write nor the
	// close is allowed to throw.
	WriteSerial(&serialConn, "[MODE]normal\n");
	SafeClose();
	SetStatus("Disconnected");
}

// Runs on the main thread, once per tray-loop pass. When a write or probe has
// failed it drops the stale handle; when a port is wanted but not open it
// retries, so an unplug/replug recovers on its own.
void serviceSerial()
{
	if (ConsumeSerialLost() && serialConn.isOpen())
	{
		LOG_F(WARNING, "Serial link lost; dropping the port and reconnecting");
		stopUpdateThread();
		g_serialModePending = false;
		{
			std::lock_guard<std::mutex> lock(g_stateMutex);
			if (currentContentMode != nullptr)
				currentContentMode->OnDeactivate();
		}
		SafeClose();
		g_nextReconnectAttempt = 0;	// retry immediately
	}

	if (!g_serialWanted || serialConn.isOpen())
		return;

	const int64_t now = GetSystemTimeMillis();
	if (now < g_nextReconnectAttempt)
		return;

	if (!attemptConnect())
		g_nextReconnectAttempt = now + ReconnectRetryMs;
}

// On Linux the kernel exposes /dev/ttyS0..31 whether or not hardware is behind
// them, and the serial fork reports those with a hardware id of "n/a". Hide
// them unless one is the port already in use, so a working selection is never
// stranded.
static bool ShouldListPort(const serial::PortInfo& device, const char* selectedPort)
{
#if defined(__linux__)
	const bool hasHardwareId = !device.hardware_id.empty() && device.hardware_id != "n/a";
	return hasHardwareId || strcmp(selectedPort, device.port.c_str()) == 0;
#else
	(void)device;
	(void)selectedPort;
	return true;
#endif
}

// Label like "/dev/ttyUSB0 (USB Serial)". The description is trimmed, and
// dropped when it just repeats the port name (ttyS0 reports "ttyS0").
static std::string FormatPortLabel(const serial::PortInfo& device)
{
	std::string description = device.description;

	const auto notSpace = [](char c) { return !std::isspace(static_cast<unsigned char>(c)); };
	description.erase(description.begin(), std::find_if(description.begin(), description.end(), notSpace));
	description.erase(std::find_if(description.rbegin(), description.rend(), notSpace).base(), description.end());

	const std::string name = device.port.substr(device.port.find_last_of('/') + 1);
	if (description.empty() || description == name)
		return device.port;

	return device.port + " (" + description + ")";
}

void buildComPortMenu()
{
	for (TrayMenu* t : comPorts.subMenu)
		delete t;

	comPorts.subMenu.clear();

	SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();
	std::vector<serial::PortInfo> devices_found = serial::list_ports();
	for (serial::PortInfo device : devices_found) 
	{
		if (!ShouldListPort(device, sav->serialport))
			continue;

		comPorts.subMenu.push_back(new TrayMenu { FormatPortLabel(device), true, strcmp(sav->serialport, device.port.c_str()) == 0, true, [=](TrayMenu* tm){ 
			for (TrayMenu* t : comPorts.subMenu)
				t->isChecked = false;

			attemptDisconnect();

			tm->isChecked = true;
			snprintf(sav->serialport, sizeof(sav->serialport), "%s", device.port.c_str());
			SaveHandler::GetInstance().SaveCurrentData();

			g_serialWanted = true;
			attemptConnect();
			buildComPortMenu();
			trayMaker.Update();
		} });
	}

	if (comPorts.subMenu.empty())
		comPorts.subMenu.push_back(new TrayMenu { "No serial ports found", false });
}

void buildModelMenu()
{
	SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();

	model = { "Model", true, false, false, nullptr, { 
		new TrayMenu { "Phalanx", true, sav->model == EModel::Phalanx, true, [=](TrayMenu* tm){
			for (TrayMenu* t : model.subMenu)
				t->isChecked = false;
			
			tm->isChecked = true;
			sav->model = EModel::Phalanx;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
		new TrayMenu { "Ameise", true, sav->model == EModel::Ameise, true, [=](TrayMenu* tm){
			for (TrayMenu* t : model.subMenu)
				t->isChecked = false;
			
			tm->isChecked = true;
			sav->model = EModel::Ameise;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
		new TrayMenu { "Noctiluca", true, sav->model == EModel::Noctiluca, true, [=](TrayMenu* tm){
			for (TrayMenu* t : model.subMenu)
				t->isChecked = false;
			
			tm->isChecked = true;
			sav->model = EModel::Noctiluca;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
	}};
}

void buildSettingsMenu()
{
	SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();

	TrayMenu* notificationContent = new TrayMenu { "Notification content", true, false, false, nullptr };
	notificationContent->subMenu = {
		new TrayMenu { "Summary and body", true, sav->notificationSettings.content == ENotificationContent::SummaryAndBody, true, [=](TrayMenu* tm){
			for (TrayMenu* t : notificationContent->subMenu)
				t->isChecked = false;

			tm->isChecked = true;
			sav->notificationSettings.content = ENotificationContent::SummaryAndBody;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
		new TrayMenu { "Summary only", true, sav->notificationSettings.content == ENotificationContent::SummaryOnly, true, [=](TrayMenu* tm){
			for (TrayMenu* t : notificationContent->subMenu)
				t->isChecked = false;

			tm->isChecked = true;
			sav->notificationSettings.content = ENotificationContent::SummaryOnly;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
		new TrayMenu { "App name and summary", true, sav->notificationSettings.content == ENotificationContent::AppAndSummary, true, [=](TrayMenu* tm){
			for (TrayMenu* t : notificationContent->subMenu)
				t->isChecked = false;

			tm->isChecked = true;
			sav->notificationSettings.content = ENotificationContent::AppAndSummary;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
	};

	settingsMenu = { "Settings", true, false, false, nullptr, {
		new TrayMenu { "Show Seconds", true, sav->timeSettings.showSeconds, true, [=](TrayMenu* tm){
			sav->timeSettings.showSeconds = !sav->timeSettings.showSeconds;
			
			tm->isChecked = sav->timeSettings.showSeconds;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
		new TrayMenu { "Show day/month at half minute", true, sav->timeSettings.showDate, true, [=](TrayMenu* tm){
			sav->timeSettings.showDate = !sav->timeSettings.showDate;
			
			tm->isChecked = sav->timeSettings.showDate;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
		new TrayMenu { "Show notifications", true, sav->notificationSettings.showNotifications, true, [=](TrayMenu* tm){
			sav->notificationSettings.showNotifications = !sav->notificationSettings.showNotifications;

			tm->isChecked = sav->notificationSettings.showNotifications;
			SaveHandler::GetInstance().SaveCurrentData();
			trayMaker.Update();
		}},
		notificationContent,
		new TrayMenu { "Start on login", true, Platform::IsAutostartEnabled(), true, [](TrayMenu* tm){
			Platform::SetAutostart(!Platform::IsAutostartEnabled());

			tm->isChecked = Platform::IsAutostartEnabled();
			trayMaker.Update();
		}},
	}};

	// GPU picker, only when there is more than one to choose from.
	const int gpuCount = Platform::GetGpuCount();
	if (gpuCount > 1)
	{
		TrayMenu* gpu = new TrayMenu { "GPU", true, false, false, nullptr };
		for (int i = 0; i < gpuCount; i++)
		{
			std::string label = "GPU " + std::to_string(i);
			const std::string name = Platform::GetGpuName(i);
			if (!name.empty())
				label += " (" + name + ")";

			gpu->subMenu.push_back(new TrayMenu { label, true, sav->gpuIndex == i, true, [=](TrayMenu* tm){
				for (TrayMenu* t : gpu->subMenu)
					t->isChecked = false;

				tm->isChecked = true;
				sav->gpuIndex = i;
				SaveHandler::GetInstance().SaveCurrentData();
				trayMaker.Update();
			} });
		}

		settingsMenu.subMenu.push_back(gpu);
	}
}

void buildContentModeMenu()
{
	for (TrayMenu* t : contentModeMenu.subMenu)
		delete t;

	contentModeMenu.subMenu.clear();

	std::lock_guard<std::mutex> lock(g_stateMutex);
	for (auto& pair : contentModes)
	{
		if (pair.second == nullptr)
			continue;

		EContentModeId contentModeId = pair.second->contentModeId; // redefine for copy
		contentModeMenu.subMenu.push_back(new TrayMenu { pair.second->contentModeName, true, pair.second == currentContentMode, true, [=](TrayMenu*){ 
			if(!serialConn.isOpen())
				return;

			g_pendingSwitch = contentModeId;
		} });
	}
}

int main(int argc, char *argv[])
{
	loguru::init(argc, argv);
	loguru::add_file(Platform::GetLogPath().u8string().c_str(), loguru::Truncate, loguru::Verbosity_MAX);

	// On a system shutdown the process gets SIGTERM with no chance to run the
	// tray Exit path. Catch it so the clock is told to leave serial mode.
	std::signal(SIGTERM, handleTerminationSignal);
	std::signal(SIGINT, handleTerminationSignal);

	// Watch the session bus for desktop notifications (Linux only). The clock
	// shows them if the user has them enabled.
	if (NotificationWatcher::GetInstance().Start())
		LOG_F(INFO, "Watching desktop notifications");
	else
		LOG_F(INFO, "Desktop notifications are not available");

	// Bind the UDP socket here so a busy port is reported instead of aborting
	// during static initialization.
	try
	{
		udpSocket = std::make_unique<asio::ip::udp::socket>(io_context, udpReceiver);
	}
	catch (const std::exception& e)
	{
		LOG_F(ERROR, "Failed to bind UDP port 11001: %s", e.what());
	}

	SaveHandler::GetInstance().CreateAndLoadSave();
	SaveData* sav = SaveHandler::GetInstance().GetCurrentSaveData();

	currentContentMode = std::make_shared<ContentModeTime>(&serialConn);
	contentModes.insert({EContentModeId::Time, currentContentMode});

	// The system monitors are self-contained (no sender), so create them up
	// front and make them selectable from the Content mode menu. GPU only when
	// the platform offers a reading.
	contentModes.insert({EContentModeId::Cpu, MakePercentMode(EContentModeId::Cpu, &serialConn)});
	contentModes.insert({EContentModeId::Ram, MakePercentMode(EContentModeId::Ram, &serialConn)});
	if (Platform::GetGpuCount() > 0)
		contentModes.insert({EContentModeId::Gpu, MakePercentMode(EContentModeId::Gpu, &serialConn)});

	buildComPortMenu();
	buildModelMenu();
	buildSettingsMenu();
	buildContentModeMenu();

	tr.menu.push_back(&status);
	tr.menu.push_back(new TrayMenu { "-" });
	tr.menu.push_back(&comPorts);
	tr.menu.push_back(&model);
	tr.menu.push_back(&settingsMenu);
	tr.menu.push_back(&contentModeMenu);
	tr.menu.push_back(new TrayMenu { "Exit", true, false, false, [&](TrayMenu*){ 
		trayMaker.Exit();
	} });

	if (trayMaker.Initialize(&tr))
	{
		g_serialWanted = strlen(sav->serialport) > 0;
		if (g_serialWanted)
			attemptConnect();

		trayMaker.Update();

		// Non-blocking loop so the update thread can request a menu refresh
		// without touching GTK off the main thread.
		while(trayMaker.Loop(false) && !g_shutdownRequested)
		{
			// Keep the serial link alive: reconnect after an unplug, and reflect
			// the current state in the tray. Guard the pass so a failure here
			// cannot take the tray down either.
			try
			{
				serviceSerial();

				if (g_trayDirty.exchange(false))
				{
					buildContentModeMenu();
					trayMaker.Update();
				}
			}
			catch (const std::exception& e)
			{
				LOG_F(ERROR, "Main loop error: %s", e.what());
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}

		attemptDisconnect();
	}
	else
		LOG_F(ERROR, "Failed tray initialization");

	NotificationWatcher::GetInstance().Stop();

	return 0;
}
