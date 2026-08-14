#ifndef CONFIG_H
#define CONFIG_H

#include <string>
#include <map>

class Config {
public:
    Config();
    bool loadFromFile(const std::string& filename);

    std::string serial_device;
    int rs485_address;
    int device_id;
    int http_port;
    int sunspec_port;
    bool enable_fronius_api;
    bool enable_sunspec;
    int phase_count;
    int poll_interval_sec;
    std::string custom_name;
    int pv_power_watt;

    std::string getString(const std::string& key, const std::string& default_val) const;
    int getInt(const std::string& key, int default_val) const;
    bool getBool(const std::string& key, bool default_val) const;

private:
    std::map<std::string, std::string> m_values;
    static std::string trim(const std::string& str);
};

#endif // CONFIG_H
