#pragma once
// #include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "Core/Config/EngineConfig.h"
#include "Interfaces/Serializable.h"


namespace Net
{
struct WifiInfo
{
    bool connected = false;
    std::string ip;
    int rssi = 0;
    // The network joined; empty while not connected.
    std::string ssid;

    void toJson(JsonObject& obj)
    {
        obj["ssid"] = ssid;
        obj["rssi"] = rssi;
        obj["local_ip"] = ip;
        obj["connected"] = connected;
    }
};

// Station mode over a list of networks sorted by priority (highest first,
// see Config::sortByPriority). Joins the best one in range, falls back down
// the list when a join times out, and moves back up when a better one
// shows up. poll() drives all of it after connect().
class Wifi : public Interface::Serializable
{
public:
    // Starts joining, trying the list in order without a scan first.
    void connect(std::vector<Config::WifiNetwork> networks);
    // Swaps the list. Keeps the link if the network in use is still listed
    // with the same password (then looks for a better one on the next
    // poll); otherwise starts over from the top.
    void setNetworks(std::vector<Config::WifiNetwork> networks);
    void disconnect();

    [[nodiscard]] bool isConnected() const;
    [[nodiscard]] std::string localIP() const;
    [[nodiscard]] int rssi() const;
    [[nodiscard]] WifiInfo info() const;

    void toJson(JsonObject& doc) override;

    // Moves to a better-ranked network if one is in range; while
    // disconnected, joins the best in range. Returns the SSIDs seen, for
    // the reply.
    std::vector<std::string> rescan();
    // Moves to the next network when a join times out, rescans once all
    // have failed, and while on a lower-priority network rescans every
    // WIFI_UPGRADE_SCAN_MS. Call every second or so (wifi_monitor).
    void poll();

private:
    // Indices into m_networks of the listed networks that are in range,
    // in list (priority) order. Blocks for ~1-2 s. Call with m_mutex held.
    std::vector<size_t> scanKnown();
    // m_networks.size() if not listed.
    size_t indexOf(const std::string& ssid) const;
    // True if network i has a higher priority than the one in use.
    bool ranksAbove(size_t i, size_t current) const;
    // Queues every listed network, top first, and joins the first.
    void restart();
    // Joins the next queued candidate. Call with m_mutex held.
    void tryNext();

    std::string m_ssid;
    std::string m_password;

    std::mutex m_mutex;
    std::vector<Config::WifiNetwork> m_networks;
    // Fallbacks, tried in order if a join fails.
    std::vector<size_t> m_candidates;
    size_t m_next = 0;
    // millis() of the last WiFi.begin().
    uint32_t m_attemptStart = 0;
    uint32_t m_lastUpgradeScan = 0;
    bool m_wasConnected = false;
};
}
