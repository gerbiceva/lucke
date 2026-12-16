#pragma once
#include "Interfaces/Serializable.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <ArduinoJson.h>

inline constexpr std::string_view ENGINE_VERSION = "1.2.0";
// The command API clients speak (docs/api.md). Bump only for a breaking
// change (a removed or renamed field/command, or a changed meaning); additions
// don't count.
inline constexpr int PROTOCOL_VERSION = 3;
// Bounds the stored settings record.
inline constexpr size_t MAX_WIFI_NETWORKS = 8;
// A join that hasn't connected by then moves on to the next network.
inline constexpr uint32_t WIFI_JOIN_TIMEOUT_MS = 10000;
// While on a lower-priority network, how often to scan for a better one.
// Each scan stalls traffic for ~1.5 s.
inline constexpr uint32_t WIFI_UPGRADE_SCAN_MS = 60000;

inline constexpr uint16_t COMMAND_PORT = 8888;
inline constexpr uint16_t HEARTBEAT_PORT = 12343;
inline constexpr uint16_t REPORT_PORT = 12344;
inline constexpr uint16_t OTA_PORT = 3232;
// Must match --auth in the *_ota env in platformio.ini.
inline constexpr std::string_view OTA_PASSWORD = "lucke-ota";

namespace Config
{
    struct WifiNetwork
    {
        std::string ssid;
        std::string password;
        // Higher is joined first; equal ones keep their list order.
        uint8_t priority = 0;

        bool operator==(const WifiNetwork&) const = default;
    };

    // Highest priority first; equal ones keep their order.
    void sortByPriority(std::vector<WifiNetwork>& networks);

    struct Engine : public Interface::Serializable
    {
        static constexpr std::string_view version = ENGINE_VERSION;

        bool serial_report_task = false;
        bool wireless_report_task = false;
        bool wifi_animation = false;

        // Sorted by priority, highest first: the first one in range is joined.
        // Defaults, used while none are stored (first boot, factory reset).
        std::vector<WifiNetwork> networks{
            {"Ledique", "dasenebipovezau", 100},
            {"lasportiva5", "GregorJeCar!56", 50},
        };

        // uint32_t serial_print_interval = 10000;
        // uint32_t wireless_print_interval = 10000;

        void toJson(JsonObject &obj) override;
        JsonDocument toJsonDoc() override;
        // Overwrites the fields present in obj; missing fields keep their value.
        void fromJson(JsonVariantConst obj);
        std::string toString();
    };

}