#ifndef SERIALLINK_H
#define SERIALLINK_H

#include <string>

namespace serial { class Serial; }

namespace PhalanxTray
{
	// Write to the serial port without letting an exception escape. A failed
	// write (the device was unplugged, the port was closed underneath us) is not
	// fatal: it flags the link as lost so the main thread can drop the stale
	// handle and reconnect. Returns false when nothing was written.
	bool WriteSerial(serial::Serial* port, const std::string& data);

	// Ask the port whether it is still usable. This is a cheap, non-blocking
	// ioctl/FIONREAD probe; on a removed USB device it fails, which flags the
	// link as lost and returns false. Running it on a timer catches a
	// disconnect even when the clock has nothing new to draw. Returns false when
	// the port is closed.
	bool ProbeSerial(serial::Serial* port);

	// Read whatever the device has sent, without throwing. Returns "" when
	// nothing is waiting, the port is closed, or the read fails.
	std::string ReadSerialAvailable(serial::Serial* port);

	// True if a write or probe has failed since the last call. Clears the flag.
	bool ConsumeSerialLost();

	// Flag the link as lost without a write, e.g. when an unexpected failure on
	// the update thread should trigger a reconnect.
	void FlagSerialLost();
}

#endif // SERIALLINK_H
