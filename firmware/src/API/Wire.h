#pragma once
#include <string_view>
#include <ArduinoJson.h>
#include "API/API.h"

// The JSON shapes of protocol 2 (docs/api.md) for what the API returns.
// Separate from the stored formats, which keep their own keys so flash
// written by older firmware still loads.
namespace Wire
{
    // The factory MAC from eFuse as 12 hex digits. Unique per chip and
    // survives flash erases, so a client can key devices by it instead of IP.
    std::string_view deviceId();

    // Changes on every boot. Lets a client tell a restarted device from one that
    // kept running (logs `since`, heartbeat).
    std::string_view bootId();

    void fixture(JsonObject obj, const FixtureInfo& info);
    void fixtures(JsonArray arr, const Handler::FixturesInfo& info);
    void inputs(JsonArray arr, const Handler::InputsInfo& info);
    // The three report switches, as in get_settings.
    void settings(JsonObject obj, const Config::Engine& config);
    // The live connection, plus the stored list (no passwords) in priority order.
    void wifi(JsonObject obj, const Net::WifiInfo& info, const std::vector<Config::WifiNetwork>& networks);
    // The describe reply's data. Also the serial report.
    void describe(JsonObject obj, const DeviceInfo& info);
    void logs(JsonObject obj, const LogsInfo& info);
    void crashLog(JsonObject obj, const Services::CrashLogInfo& info);
}
