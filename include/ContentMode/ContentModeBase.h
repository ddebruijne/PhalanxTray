#ifndef CONTENTMODEBASE_H
#define CONTENTMODEBASE_H

#include "../defines.h"
#include "serial/serial.h"

namespace PhalanxTray 
{
    class ContentModeBase
    {
    protected:
        serial::Serial* serialConn;

    public:
        const EContentModeId contentModeId;
        const std::string contentModeName;
        const bool usesKeepalive;

        int updateFrequency; // in ms
        int64_t lastKeepaliveTimestamp;
        std::string currentDisplayText;

    protected:
        ContentModeBase(EContentModeId contentModeId, std::string contentModeName, bool usesKeepAlive, serial::Serial* serialConnPtr);

    public:
        // Modes are held in shared_ptr<ContentModeBase>, so the destructor must
        // be virtual for the derived mode to be destroyed correctly.
        virtual ~ContentModeBase() = default;

        virtual void OnActivate() = 0;
        virtual void OnDeactivate() = 0;
        virtual void OnTick() = 0;
        virtual void OnDataReceived(const std::vector<std::string>& /*data*/) {};
    };
}

#endif //CONTENTMODEBASE_H