#include "Config.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <iostream>

Config::Config()
    : serial_device("/dev/ttyUSB0"),
      rs485_address(2),
      device_id(1),
      http_port(80),
      sunspec_port(502),
      enable_fronius_api(true),
      enable_sunspec(false),
      phase_count(1),
      poll_interval_sec(2),
      custom_name("PowerOne Aurora"),
      pv_power_watt(3000) {}

std::string Config::trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

bool Config::loadFromFile(const std::string& filename) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        std::cerr << "[Config] Warning: Could not open config file " << filename << ". Using default settings." << std::endl;
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;

        size_t delim = line.find('=');
        if (delim != std::string::npos) {
            std::string key = trim(line.substr(0, delim));
            std::string val = trim(line.substr(delim + 1));
            if (!key.empty()) {
                m_values[key] = val;
            }
        }
    }

    serial_device = getString("serial_device", serial_device);
    rs485_address = getInt("rs485_address", rs485_address);
    device_id = getInt("device_id", device_id);
    http_port = getInt("http_port", http_port);
    sunspec_port = getInt("sunspec_port", sunspec_port);
    enable_fronius_api = getBool("enable_fronius_api", enable_fronius_api);
    enable_sunspec = getBool("enable_sunspec", enable_sunspec);
    phase_count = getInt("phase_count", phase_count);
    poll_interval_sec = getInt("poll_interval_sec", poll_interval_sec);
    custom_name = getString("custom_name", custom_name);
    pv_power_watt = getInt("pv_power_watt", pv_power_watt);

    return true;
}

std::string Config::getString(const std::string& key, const std::string& default_val) const {
    auto it = m_values.find(key);
    if (it != m_values.end()) {
        return it->second;
    }
    return default_val;
}

int Config::getInt(const std::string& key, int default_val) const {
    auto it = m_values.find(key);
    if (it != m_values.end()) {
        try {
            return std::stoi(it->second);
        } catch (...) {
            return default_val;
        }
    }
    return default_val;
}

bool Config::getBool(const std::string& key, bool default_val) const {
    auto it = m_values.find(key);
    if (it != m_values.end()) {
        std::string val = it->second;
        std::transform(val.begin(), val.end(), val.begin(), ::tolower);
        if (val == "1" || val == "true" || val == "yes" || val == "on") return true;
        if (val == "0" || val == "false" || val == "no" || val == "off") return false;
    }
    return default_val;
}
