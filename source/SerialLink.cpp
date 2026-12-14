#include "SerialLink.h"
#include "serial/serial.h"
#include "loguru.hpp"

#include <atomic>

using namespace PhalanxTray;

namespace
{
	// Set by any failed write or probe, read and cleared by the main thread.
	std::atomic<bool> g_serialLost{false};
}

bool PhalanxTray::WriteSerial(serial::Serial* port, const std::string& data)
{
	if (port == nullptr || !port->isOpen())
		return false;

	try
	{
		port->write(data);
		return true;
	}
	catch (const std::exception& e)
	{
		LOG_F(ERROR, "Serial write failed: %s", e.what());
		g_serialLost = true;
		return false;
	}
}

bool PhalanxTray::ProbeSerial(serial::Serial* port)
{
	if (port == nullptr || !port->isOpen())
		return false;

	try
	{
		// available() issues an ioctl that fails once the device is gone, unlike
		// isOpen(), which only reflects that we once opened the port.
		port->available();
		return true;
	}
	catch (const std::exception& e)
	{
		LOG_F(WARNING, "Serial port stopped responding: %s", e.what());
		g_serialLost = true;
		return false;
	}
}

bool PhalanxTray::ConsumeSerialLost()
{
	return g_serialLost.exchange(false);
}

void PhalanxTray::FlagSerialLost()
{
	g_serialLost = true;
}
