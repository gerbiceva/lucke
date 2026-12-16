#include "EngineConfig.h"
#include "Utils/JsonUtils.h"
#include <algorithm>
#include <functional>

using namespace Config;

void Config::sortByPriority(std::vector<WifiNetwork>& networks)
{
    std::ranges::stable_sort(networks, std::greater{}, &WifiNetwork::priority);
}

void Engine::toJson(JsonObject& obj)
{
    obj["version"] = version;
    obj["serial_report_task"] = serial_report_task;
    obj["wireless_report_task"] = wireless_report_task;
    obj["wifi_animation"] = wifi_animation;
    JsonArray list = obj["networks"].to<JsonArray>();
    for (const WifiNetwork& net : networks)
    {
        JsonObject item = list.add<JsonObject>();
        item["ssid"] = net.ssid.c_str();
        item["password"] = net.password.c_str();
        item["priority"] = net.priority;
    }
}

void Engine::fromJson(JsonVariantConst obj)
{
    Utils::Json::updateElement<bool>(obj, "serial_report_task", serial_report_task);
    Utils::Json::updateElement<bool>(obj, "wireless_report_task", wireless_report_task);
    Utils::Json::updateElement<bool>(obj, "wifi_animation", wifi_animation);

    if (JsonArrayConst list = obj["networks"]; !list.isNull())
    {
        networks.clear();
        for (JsonVariantConst item : list)
        {
            const char* ssid = item["ssid"];
            if (!ssid || networks.size() >= MAX_WIFI_NETWORKS) continue;
            networks.push_back({ssid, Utils::Json::getElement<const char*>(item, "password", ""),
                                Utils::Json::getElement<uint8_t>(item, "priority", 0)});
        }
        sortByPriority(networks);
    }
    // Records saved before the list held a single network.
    else if (const char* ssid = obj["ssid"])
    {
        networks = {{ssid, Utils::Json::getElement<const char*>(obj, "password", "")}};
    }
}

JsonDocument Engine::toJsonDoc()
{
    JsonDocument doc;
    JsonObject obj = doc.to<JsonObject>();
    toJson(obj);  // reuse the logic
    return doc;
}

std::string Engine::toString()
{
    std::string ret;
    serializeJson(toJsonDoc(), ret);
    return ret;
}