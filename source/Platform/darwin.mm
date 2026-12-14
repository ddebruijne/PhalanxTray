#include "platform.h"
#include <Cocoa/Cocoa.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <cstdint>
#include <filesystem>
#include <string>

using namespace PhalanxTray;

namespace
{
	NSString* AutostartPlistPath()
	{
		NSArray* paths = NSSearchPathForDirectoriesInDomains(NSLibraryDirectory, NSUserDomainMask, YES);
		NSString* dir = [NSString stringWithFormat:@"%@/LaunchAgents", [paths firstObject]];
		return [dir stringByAppendingPathComponent:@"io.github.ddebruijne.PhalanxTray.plist"];
	}
}

std::filesystem::path Platform::GetSavePath()
{
	NSString* homeDir = NSHomeDirectory();
	std::filesystem::path result = std::string([homeDir UTF8String]);
	result /= "Library/Preferences/PhalanxTray.sav";
	return result;
}

std::filesystem::path Platform::GetLogPath()
{
	NSString* homeDir = NSHomeDirectory();
	std::filesystem::path result = std::string([homeDir UTF8String]);
	result /= "Library/Logs/PhalanxTray.log";
	return result;
}

std::string Platform::GetTrayIcon()
{
	// macOS looks the icon up in the bundle by resource name (without .png).
	return "icon.png";
}

bool Platform::IsAutostartEnabled()
{
	return [[NSFileManager defaultManager] fileExistsAtPath:AutostartPlistPath()];
}

void Platform::SetAutostart(bool enabled)
{
	NSString* path = AutostartPlistPath();

	if (!enabled)
	{
		[[NSFileManager defaultManager] removeItemAtPath:path error:nil];
		return;
	}

	NSString* dir = [path stringByDeletingLastPathComponent];
	[[NSFileManager defaultManager] createDirectoryAtPath:dir
	                          withIntermediateDirectories:YES
	                                           attributes:nil
	                                                error:nil];

	// launchd reads ~/Library/LaunchAgents at login, so writing the plist is
	// enough for the next login.
	NSDictionary* plist = @{
		@"Label": @"io.github.ddebruijne.PhalanxTray",
		@"ProgramArguments": @[ [[NSBundle mainBundle] executablePath] ],
		@"RunAtLoad": @YES,
	};
	[plist writeToFile:path atomically:YES];
}

int Platform::GetCpuUsagePercent()
{
	// Measured as a delta against the previous call.
	static uint64_t prevIdle = 0;
	static uint64_t prevTotal = 0;
	static bool havePrev = false;

	host_cpu_load_info_data_t info;
	mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
	if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO,
	                    reinterpret_cast<host_info_t>(&info), &count) != KERN_SUCCESS)
		return -1;

	uint64_t total = 0;
	for (int i = 0; i < CPU_STATE_MAX; i++)
		total += info.cpu_ticks[i];
	const uint64_t idle = info.cpu_ticks[CPU_STATE_IDLE];

	if (!havePrev || total <= prevTotal)
	{
		prevIdle = idle;
		prevTotal = total;
		havePrev = true;
		return 0;
	}

	const uint64_t dTotal = total - prevTotal;
	const uint64_t dIdle = idle - prevIdle;
	prevIdle = idle;
	prevTotal = total;

	const int usage = static_cast<int>(100 * (dTotal - dIdle) / dTotal);
	return usage < 0 ? 0 : (usage > 100 ? 100 : usage);
}
