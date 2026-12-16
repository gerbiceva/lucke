#pragma once
#include "Commands/Command.h"
#include "API/API.h"

namespace Commands
{
    // "get_wifi", "set_wifi" and "remove_wifi".
    class WifiHandler : public Interface::CommandHandler
    {
    public:
        enum class Mode { Get, Set, Remove };

        WifiHandler(API& api, Mode mode);
        Interface::Reply handle(const JsonDocument& req, const Interface::Context& ctx) override;

    private:
        API& m_api;
        Mode m_mode;
    };
}
