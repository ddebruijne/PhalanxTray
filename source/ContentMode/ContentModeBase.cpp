#include "ContentMode/ContentModeBase.h"

using namespace PhalanxTray;

ContentModeBase::ContentModeBase(EContentModeId contentModeId, std::string contentModeName, bool usesKeepAlive, serial::Serial* serialConnPtr, std::string firmwareMode) :
    serialConn(serialConnPtr),
    contentModeId(contentModeId),
    contentModeName(contentModeName),
    usesKeepalive(usesKeepAlive),
    firmwareMode(firmwareMode),
    updateFrequency(1000),
    lastKeepaliveTimestamp(GetSystemTimeMillis()),
    currentDisplayText("")
{
}
