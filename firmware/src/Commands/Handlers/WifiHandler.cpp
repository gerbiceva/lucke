#include "WifiHandler.h"
#include "API/Wire.h"
#include "Commands/ApiReply.h"

namespace Commands
{
    WifiHandler::WifiHandler(API& api, Mode mode)
        : m_api(api), m_mode(mode)
    {}

    Interface::Reply WifiHandler::handle(const JsonDocument& req, const Interface::Context& ctx)
    {
        if (m_mode != Mode::Get)
        {
            auto ssid = optString(req, "ssid");
            if (!ssid) return std::unexpected(ssid.error());
            if (!*ssid) return missing("ssid");
            if (auto ok = requireConfirm(req); !ok) return std::unexpected(ok.error());

            // Applied after a delay, so the reply still gets out on the old link.
            std::expected<void, ApiError> result;
            if (m_mode == Mode::Set)
            {
                auto password = optString(req, "password");
                auto priority = optInt(req, "priority");
                if (!password) return std::unexpected(password.error());
                if (!priority) return std::unexpected(priority.error());
                result = m_api.setWifi(std::move(**ssid), std::move(*password), *priority, ctx.from);
            }
            else
            {
                result = m_api.removeWifi(**ssid, ctx.from);
            }
            if (!result) return fail(result.error());
        }

        Interface::Success reply;
        Wire::wifi(reply.data.to<JsonObject>(), m_api.wifi(), m_api.settings().networks);
        return reply;
    }
}
