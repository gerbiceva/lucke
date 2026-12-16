#include "Wifi.h"
#include "Utils/Logger.h"

#include <algorithm>
#include <WiFi.h>
#include <esp_wifi.h>

namespace
{
    constexpr Utils::Log s_log{"WIFI"};
}

namespace Net
{
    void Wifi::connect(std::vector<Config::WifiNetwork> networks)
    {
        std::scoped_lock lock(m_mutex);
        m_networks = std::move(networks);

        // The list lives in our settings; don't also write every join to
        // the driver's own copy in flash.
        WiFi.persistent(false);
        WiFi.setScanMethod(WIFI_FAST_SCAN);
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false);
        restart();
    }

    void Wifi::setNetworks(std::vector<Config::WifiNetwork> networks)
    {
        std::scoped_lock lock(m_mutex);
        bool keep = isConnected() && std::ranges::any_of(networks, [this](const Config::WifiNetwork& net) {
            return net.ssid == m_ssid && net.password == m_password;
        });
        m_networks = std::move(networks);
        m_candidates.clear();
        m_next = 0;

        if (keep)
        {
            s_log.info("network list changed, staying on '%s'", m_ssid.c_str());
            // A better one may have been added: look on the next poll.
            m_lastUpgradeScan = millis() - WIFI_UPGRADE_SCAN_MS;
            return;
        }
        s_log.info("network list changed, reconnecting");
        restart();
    }

    void Wifi::disconnect()
    {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
    }

    bool Wifi::isConnected() const
    {
        return WiFi.status() == WL_CONNECTED;
    }

    std::string Wifi::localIP() const
    {
        return std::string(WiFi.localIP().toString().c_str());
    }

    int Wifi::rssi() const
    {
        return WiFi.RSSI();
    }

    WifiInfo Wifi::info() const
    {
        // From the driver, not m_ssid: a scan holds m_mutex for over a second.
        return {isConnected(), localIP(), rssi(), WiFi.SSID().c_str()};
    }

    void Wifi::toJson(JsonObject& doc)
    {
        info().toJson(doc);
    }

    std::vector<std::string> Wifi::rescan()
    {
        std::scoped_lock lock(m_mutex);
        std::vector<size_t> inRange = scanKnown();

        std::vector<std::string> seen;
        for (size_t i : inRange)
        {
            seen.push_back(m_networks[i].ssid);
        }

        if (!isConnected())
        {
            if (inRange.empty())
            {
                // None in sight, or only hidden ones: try them all.
                restart();
                return seen;
            }
            m_candidates = std::move(inRange);
            m_next = 0;
            tryNext();
        }
        else if (!inRange.empty() && ranksAbove(inRange.front(), indexOf(m_ssid)))
        {
            s_log.info("'%s' in range, switching from '%s'", m_networks[inRange.front()].ssid.c_str(),
                       m_ssid.c_str());
            m_candidates = std::move(inRange);
            m_next = 0;
            tryNext();
        }
        return seen;
    }

    void Wifi::poll()
    {
        {
            std::scoped_lock lock(m_mutex);
            if (m_networks.empty()) return;
            uint32_t now = millis();

            if (isConnected())
            {
                if (!m_wasConnected)
                {
                    // Just joined: no point looking for a better one yet.
                    m_wasConnected = true;
                    m_lastUpgradeScan = now;
                }
                // Already on a top-priority network.
                if (!ranksAbove(0, indexOf(m_ssid))) return;
                if (now - m_lastUpgradeScan < WIFI_UPGRADE_SCAN_MS) return;
                m_lastUpgradeScan = now;
            }
            else
            {
                if (m_wasConnected)
                {
                    // Link lost. The driver retries the same network on its
                    // own; if that fails within the timeout, rescan.
                    m_wasConnected = false;
                    m_attemptStart = now;
                    m_candidates.clear();
                    m_next = 0;
                    return;
                }
                if (now - m_attemptStart < WIFI_JOIN_TIMEOUT_MS) return;
                if (m_next < m_candidates.size())
                {
                    s_log.warn("'%s' didn't connect, trying the next network", m_ssid.c_str());
                    tryNext();
                    return;
                }
                // Every candidate failed.
            }
        }
        rescan();
    }

    std::vector<size_t> Wifi::scanKnown()
    {
        // While joining, the driver rejects a scan; drop the attempt first.
        // While connected it scans between beacons and keeps the link.
        if (!isConnected()) WiFi.disconnect();

        int found = WiFi.scanNetworks(/*async*/ false, /*show_hidden*/ false,
                                      /*passive*/ false, /*max_ms_per_chan*/ 120);
        std::vector<size_t> inRange;
        for (size_t i = 0; i < m_networks.size(); ++i)
        {
            for (int j = 0; j < found; ++j)
            {
                if (WiFi.SSID(j) == m_networks[i].ssid.c_str())
                {
                    inRange.push_back(i);
                    break;
                }
            }
        }
        WiFi.scanDelete();
        s_log.info("scan: %d APs, %zu of %zu known in range",
                   std::max(found, 0), inRange.size(), m_networks.size());
        return inRange;
    }

    size_t Wifi::indexOf(const std::string& ssid) const
    {
        auto it = std::ranges::find(m_networks, ssid, &Config::WifiNetwork::ssid);
        return static_cast<size_t>(it - m_networks.begin());
    }

    bool Wifi::ranksAbove(size_t i, size_t current) const
    {
        return current >= m_networks.size() || m_networks[i].priority > m_networks[current].priority;
    }

    void Wifi::restart()
    {
        m_candidates.clear();
        for (size_t i = 0; i < m_networks.size(); ++i)
        {
            m_candidates.push_back(i);
        }
        m_next = 0;
        tryNext();
    }

    void Wifi::tryNext()
    {
        // Also when there's nothing to try, so poll() doesn't rescan every tick.
        m_attemptStart = millis();
        // A switch drops the old link on purpose: keep the queue, don't
        // treat it as a loss.
        m_wasConnected = false;
        if (m_next >= m_candidates.size()) return;

        const Config::WifiNetwork& net = m_networks[m_candidates[m_next++]];
        m_ssid = net.ssid;
        m_password = net.password;
        s_log.info("connecting to '%s'", m_ssid.c_str());
        // Drops the current link first, if any.
        WiFi.begin(m_ssid.c_str(), m_password.c_str());
    }
}
