#include "platform.h"
#include <Cocoa/Cocoa.h>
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
