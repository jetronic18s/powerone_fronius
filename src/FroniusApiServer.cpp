#include "FroniusApiServer.h"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <ctime>

FroniusApiServer::FroniusApiServer(const Config& config, const InverterData& data)
    : m_config(config), m_data(data), m_running(false) {
    std::cout << "[FroniusApiServer] Initializing routes..." << std::endl;
    setupRoutes();
    std::cout << "[FroniusApiServer] Routes initialized successfully." << std::endl;
}

FroniusApiServer::~FroniusApiServer() {
    stop();
}

std::string FroniusApiServer::getIsoTimestamp() {
    std::time_t now = std::time(nullptr);
    std::tm tm_buf;
    localtime_r(&now, &tm_buf);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S%z", &tm_buf);
    std::string ts(buf);
    // Format timezone +0200 into +02:00
    if (ts.length() >= 24 && (ts[ts.length()-5] == '+' || ts[ts.length()-5] == '-')) {
        ts.insert(ts.length()-2, ":");
    }
    return ts;
}

void FroniusApiServer::setupRoutes() {
    int dt = (m_config.phase_count == 3) ? 123 : 102;

    // 1. GetActiveDeviceInfo
    m_server.Get("/solar_api/v1/GetActiveDeviceInfo.cgi", [this, dt](const httplib::Request& req, httplib::Response& res) {
        std::string deviceClass = req.get_param_value("DeviceClass");
        if (deviceClass.empty()) deviceClass = "System";

        std::string serial, name;
        int pv_power;
        {
            std::lock_guard<std::mutex> lock(m_data.mtx);
            serial = m_data.serial_number.empty() ? "123456" : m_data.serial_number;
            name = m_data.custom_name;
            pv_power = m_data.pv_power_watt;
        }

        std::ostringstream json;
        json << "{\n"
             << "  \"Head\": {\n"
             << "    \"RequestArguments\": {\n"
             << "      \"DeviceClass\": \"" << deviceClass << "\"\n"
             << "    },\n"
             << "    \"Status\": {\n"
             << "      \"Code\": 0,\n"
             << "      \"Reason\": \"\",\n"
             << "      \"UserMessage\": \"\"\n"
             << "    },\n"
             << "    \"Timestamp\": \"" << getIsoTimestamp() << "\"\n"
             << "  },\n"
             << "  \"Body\": {\n"
             << "    \"Data\": {\n";

        if (deviceClass == "Inverter") {
            // dbus-fronius processDeviceInfo directly iterates on Body/Data keys (device IDs)
            json << "      \"" << m_config.device_id << "\": {\n"
                 << "        \"CustomName\": \"" << name << "\",\n"
                 << "        \"DT\": " << dt << ",\n"
                 << "        \"PVPower\": " << pv_power << ",\n"
                 << "        \"SA\": " << m_config.device_id << ",\n"
                 << "        \"Serial\": \"" << serial << "\"\n"
                 << "      }\n";
        } else {
            // System or other classes
            json << "      \"Inverter\": {\n"
                 << "        \"" << m_config.device_id << "\": {\n"
                 << "          \"CustomName\": \"" << name << "\",\n"
                 << "          \"DT\": " << dt << ",\n"
                 << "          \"PVPower\": " << pv_power << ",\n"
                 << "          \"SA\": " << m_config.device_id << ",\n"
                 << "          \"Serial\": \"" << serial << "\"\n"
                 << "        }\n"
                 << "      }\n";
        }

        json << "    }\n"
             << "  }\n"
             << "}\n";

        res.set_content(json.str(), "application/json");
    });

    // 2. GetInverterInfo (Used by Victron dbus-fronius to discover inverter list)
    m_server.Get("/solar_api/v1/GetInverterInfo.cgi", [this, dt](const httplib::Request&, httplib::Response& res) {
        std::string serial, name;
        int pv_power;
        {
            std::lock_guard<std::mutex> lock(m_data.mtx);
            serial = m_data.serial_number.empty() ? "123456" : m_data.serial_number;
            name = m_data.custom_name;
            pv_power = m_data.pv_power_watt;
        }

        std::ostringstream json;
        json << "{\n"
             << "  \"Head\": {\n"
             << "    \"RequestArguments\": {},\n"
             << "    \"Status\": {\n"
             << "      \"Code\": 0,\n"
             << "      \"Reason\": \"\",\n"
             << "      \"UserMessage\": \"\"\n"
             << "    },\n"
             << "    \"Timestamp\": \"" << getIsoTimestamp() << "\"\n"
             << "  },\n"
             << "  \"Body\": {\n"
             << "    \"Data\": {\n"
             << "      \"" << m_config.device_id << "\": {\n"
             << "        \"CustomName\": \"" << name << "\",\n"
             << "        \"DT\": " << dt << ",\n"
             << "        \"PVPower\": " << pv_power << ",\n"
             << "        \"Show\": 1,\n"
             << "        \"UniqueID\": \"" << serial << "\"\n"
             << "      }\n"
             << "    }\n"
             << "  }\n"
             << "}\n";

        res.set_content(json.str(), "application/json");
    });

    // 3. GetLoggerInfo
    m_server.Get("/solar_api/v1/GetLoggerInfo.cgi", [this](const httplib::Request&, httplib::Response& res) {
        std::string serial;
        {
            std::lock_guard<std::mutex> lock(m_data.mtx);
            serial = m_data.serial_number.empty() ? "123456" : m_data.serial_number;
        }

        std::ostringstream json;
        json << "{\n"
             << "  \"Head\": {\n"
             << "    \"RequestArguments\": {},\n"
             << "    \"Status\": {\n"
             << "      \"Code\": 0,\n"
             << "      \"Reason\": \"\",\n"
             << "      \"UserMessage\": \"\"\n"
             << "    },\n"
             << "    \"Timestamp\": \"" << getIsoTimestamp() << "\"\n"
             << "  },\n"
             << "  \"Body\": {\n"
             << "    \"LoggerInfo\": {\n"
             << "      \"CO2Factor\": 0.53,\n"
             << "      \"CashFactor\": 0.3914,\n"
             << "      \"HardwareVersion\": \"1.0\",\n"
             << "      \"HWID\": \"" << serial << "\",\n"
             << "      \"LoggerID\": \"" << serial << "\",\n"
             << "      \"PlatformID\": \"se\",\n"
             << "      \"ProductType\": \"Fronius Solar API\",\n"
             << "      \"SoftwareVersion\": \"3.18.1-1\"\n"
             << "    }\n"
             << "  }\n"
             << "}\n";

        res.set_content(json.str(), "application/json");
    });

    // 4. GetInverterRealtimeData
    m_server.Get("/solar_api/v1/GetInverterRealtimeData.cgi", [this](const httplib::Request& req, httplib::Response& res) {
        std::string scope = req.get_param_value("Scope");
        std::string deviceId = req.get_param_value("DeviceId");
        std::string dataCollection = req.get_param_value("DataCollection");

        if (scope.empty()) scope = "System";

        float pac = 0.0f, uac = 0.0f, iac = 0.0f, fac = 0.0f;
        float total_e_wh = 0.0f, day_e_wh = 0.0f;
        float udc = 0.0f, idc = 0.0f;
        int status_code = 0;
        bool online = false;

        {
            std::lock_guard<std::mutex> lock(m_data.mtx);
            pac = m_data.grid_power;
            uac = m_data.grid_voltage;
            iac = m_data.grid_current;
            fac = m_data.grid_frequency;
            total_e_wh = m_data.total_energy_kwh * 1000.0f;
            day_e_wh = m_data.day_energy_wh;
            udc = (m_data.dc_voltage_p1 > 0.0f) ? m_data.dc_voltage_p1 : m_data.dc_voltage_p2;
            idc = (m_data.dc_current_p1 > 0.0f) ? m_data.dc_current_p1 : m_data.dc_current_p2;
            status_code = m_data.fronius_status_code;
            online = m_data.online;
        }

        if (pac <= 0.0f) {
            iac = 0.0f;
        } else if (uac > 100.0f && iac <= 0.01f) {
            iac = pac / uac;
        }

        std::ostringstream json;
        json << std::fixed << std::setprecision(2);

        if (dataCollection == "3PInverterData") {
            json << "{\n"
                 << "  \"Head\": {\n"
                 << "    \"RequestArguments\": {\n"
                 << "      \"DataCollection\": \"3PInverterData\",\n"
                 << "      \"DeviceId\": \"" << (deviceId.empty() ? std::to_string(m_config.device_id) : deviceId) << "\",\n"
                 << "      \"Scope\": \"Device\"\n"
                 << "    },\n"
                 << "    \"Status\": {\n"
                 << "      \"Code\": 0,\n"
                 << "      \"Reason\": \"\",\n"
                 << "      \"UserMessage\": \"\"\n"
                 << "    },\n"
                 << "    \"Timestamp\": \"" << getIsoTimestamp() << "\"\n"
                 << "  },\n"
                 << "  \"Body\": {\n"
                 << "    \"Data\": {\n"
                 << "      \"IAC_L1\": { \"Value\": " << iac << ", \"Unit\": \"A\" },\n"
                 << "      \"IAC_L2\": { \"Value\": 0.0, \"Unit\": \"A\" },\n"
                 << "      \"IAC_L3\": { \"Value\": 0.0, \"Unit\": \"A\" },\n"
                 << "      \"UAC_L1\": { \"Value\": " << uac << ", \"Unit\": \"V\" },\n"
                 << "      \"UAC_L2\": { \"Value\": 0.0, \"Unit\": \"V\" },\n"
                 << "      \"UAC_L3\": { \"Value\": 0.0, \"Unit\": \"V\" }\n"
                 << "    }\n"
                 << "  }\n"
                 << "}\n";
        } else if (scope == "System" && dataCollection != "CommonInverterData") {
            json << "{\n"
                 << "  \"Head\": {\n"
                 << "    \"RequestArguments\": {\n"
                 << "      \"Scope\": \"System\"\n"
                 << "    },\n"
                 << "    \"Status\": {\n"
                 << "      \"Code\": 0,\n"
                 << "      \"Reason\": \"\",\n"
                 << "      \"UserMessage\": \"\"\n"
                 << "    },\n"
                 << "    \"Timestamp\": \"" << getIsoTimestamp() << "\"\n"
                 << "  },\n"
                 << "  \"Body\": {\n"
                 << "    \"Data\": {\n"
                 << "      \"PAC\": { \"Value\": " << pac << ", \"Unit\": \"W\" },\n"
                 << "      \"TOTAL_ENERGY\": { \"Value\": " << total_e_wh << ", \"Unit\": \"Wh\" },\n"
                 << "      \"DAY_ENERGY\": { \"Value\": " << day_e_wh << ", \"Unit\": \"Wh\" },\n"
                 << "      \"YEAR_ENERGY\": { \"Value\": " << day_e_wh << ", \"Unit\": \"Wh\" }\n"
                 << "    }\n"
                 << "  }\n"
                 << "}\n";
        } else {
            // Scope=Device or CommonInverterData
            json << "{\n"
                 << "  \"Head\": {\n"
                 << "    \"RequestArguments\": {\n"
                 << "      \"DataCollection\": \"CommonInverterData\",\n"
                 << "      \"DeviceId\": \"" << (deviceId.empty() ? std::to_string(m_config.device_id) : deviceId) << "\",\n"
                 << "      \"Scope\": \"Device\"\n"
                 << "    },\n"
                 << "    \"Status\": {\n"
                 << "      \"Code\": 0,\n"
                 << "      \"Reason\": \"\",\n"
                 << "      \"UserMessage\": \"\"\n"
                 << "    },\n"
                 << "    \"Timestamp\": \"" << getIsoTimestamp() << "\"\n"
                 << "  },\n"
                 << "  \"Body\": {\n"
                 << "    \"Data\": {\n"
                 << "      \"DAY_ENERGY\": { \"Value\": " << day_e_wh << ", \"Unit\": \"Wh\" },\n"
                 << "      \"DeviceStatus\": {\n"
                 << "        \"ErrorCode\": 0,\n"
                 << "        \"LEDColor\": " << (online ? 2 : 0) << ",\n"
                 << "        \"LEDState\": 0,\n"
                 << "        \"MgmtStudioCode\": 0,\n"
                 << "        \"StateToReset\": false,\n"
                 << "        \"StatusCode\": " << status_code << "\n"
                 << "      },\n"
                 << "      \"FAC\": { \"Value\": " << fac << ", \"Unit\": \"Hz\" },\n"
                 << "      \"IAC\": { \"Value\": " << iac << ", \"Unit\": \"A\" },\n"
                 << "      \"IDC\": { \"Value\": " << idc << ", \"Unit\": \"A\" },\n"
                 << "      \"PAC\": { \"Value\": " << pac << ", \"Unit\": \"W\" },\n"
                 << "      \"TOTAL_ENERGY\": { \"Value\": " << total_e_wh << ", \"Unit\": \"Wh\" },\n"
                 << "      \"UAC\": { \"Value\": " << uac << ", \"Unit\": \"V\" },\n"
                 << "      \"UDC\": { \"Value\": " << udc << ", \"Unit\": \"V\" },\n"
                 << "      \"YEAR_ENERGY\": { \"Value\": " << day_e_wh << ", \"Unit\": \"Wh\" }\n"
                 << "    }\n"
                 << "  }\n"
                 << "}\n";
        }

        res.set_content(json.str(), "application/json");
    });

    // 5. HTML Dashboard at /
    m_server.Get("/", [this](const httplib::Request&, httplib::Response& res) {
        std::string name, serial, part, fw, global_st, inv_st, err;
        float pac, uac, iac, fac, total_kwh, day_wh, temp, v1, i1, p1, v2, i2, p2;
        bool online, night;
        int status_code;

        {
            std::lock_guard<std::mutex> lock(m_data.mtx);
            name = m_data.custom_name;
            serial = m_data.serial_number;
            part = m_data.part_number;
            fw = m_data.firmware;
            global_st = m_data.global_state;
            inv_st = m_data.inverter_state;
            err = m_data.last_error;
            pac = m_data.grid_power;
            uac = m_data.grid_voltage;
            iac = m_data.grid_current;
            fac = m_data.grid_frequency;
            total_kwh = m_data.total_energy_kwh;
            day_wh = m_data.day_energy_wh;
            temp = m_data.inverter_temp;
            v1 = m_data.dc_voltage_p1;
            i1 = m_data.dc_current_p1;
            p1 = m_data.dc_power_p1;
            v2 = m_data.dc_voltage_p2;
            i2 = m_data.dc_current_p2;
            p2 = m_data.dc_power_p2;
            online = m_data.online;
            night = m_data.night_mode;
            status_code = m_data.fronius_status_code;
        }

        std::ostringstream html;
        html << "<!DOCTYPE html>\n<html><head><meta charset='utf-8'><title>" << name << " - Fronius Emulator</title>\n"
             << "<style>\n"
             << "body { font-family: 'Segoe UI', Arial, sans-serif; background: #0f172a; color: #f8fafc; margin: 0; padding: 20px; }\n"
             << ".container { max-width: 900px; margin: 0 auto; }\n"
             << ".card { background: #1e293b; border-radius: 12px; padding: 24px; margin-bottom: 20px; box-shadow: 0 4px 15px rgba(0,0,0,0.3); }\n"
             << "h1 { color: #38bdf8; margin-top: 0; display: flex; align-items: center; justify-content: space-between; }\n"
             << ".badge { font-size: 0.5em; padding: 4px 12px; border-radius: 20px; font-weight: bold; }\n"
             << ".online { background: #10b981; color: #fff; }\n"
             << ".night { background: #64748b; color: #fff; }\n"
             << ".grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(200px, 1fr)); gap: 16px; }\n"
             << ".metric { background: #0f172a; padding: 16px; border-radius: 8px; border-left: 4px solid #38bdf8; }\n"
             << ".label { font-size: 0.85em; color: #94a3b8; text-transform: uppercase; letter-spacing: 0.05em; }\n"
             << ".value { font-size: 1.8em; font-weight: bold; margin-top: 6px; color: #f1f5f9; }\n"
             << ".sub { font-size: 0.45em; color: #64748b; font-weight: normal; margin-left: 4px; }\n"
             << ".unit { font-size: 0.5em; color: #38bdf8; }\n"
             << "a { color: #38bdf8; text-decoration: none; }\n"
             << "a:hover { text-decoration: underline; }\n"
             << "</style></head><body>\n"
             << "<div class='container'>\n"
             << "  <div class='card'>\n"
             << "    <h1>" << name << " <span class='badge " << (online ? "online" : "night") << "'>"
             << (online ? "ONLINE" : (night ? "NACHTMODUS / STANDBY" : "OFFLINE")) << "</span></h1>\n"
             << "    <p style='color:#94a3b8;'>Fronius Solar API v1 Emulator for Victron Energy Venus OS</p>\n"
             << "    <div class='grid'>\n"
             << "      <div class='metric'><div class='label'>AC Power</div><div class='value'>" << std::fixed << std::setprecision(1) << pac << " <span class='unit'>W</span></div></div>\n"
             << "      <div class='metric'><div class='label'>Total Yield</div><div class='value'>" << std::fixed << std::setprecision(2) << total_kwh << " <span class='unit'>kWh</span></div></div>\n"
             << "      <div class='metric'><div class='label'>Daily Yield</div><div class='value'>" << std::fixed << std::setprecision(2) << (day_wh/1000.0f) << " <span class='unit'>kWh</span></div></div>\n"
             << "      <div class='metric'><div class='label'>AC Voltage</div><div class='value'>" << std::fixed << std::setprecision(1) << uac << " <span class='unit'>V</span></div></div>\n"
             << "      <div class='metric'><div class='label'>AC Current</div><div class='value'>" << std::fixed << std::setprecision(2) << iac << " <span class='unit'>A</span></div></div>\n"
             << "      <div class='metric'><div class='label'>Frequency</div><div class='value'>" << std::fixed << std::setprecision(2) << fac << " <span class='unit'>Hz</span></div></div>\n"
             << "      <div class='metric'><div class='label'>DC String 1</div><div class='value'>" << std::fixed << std::setprecision(0) << p1 << " <span class='unit'>W</span><span class='sub'>" << std::setprecision(1) << v1 << "V / " << std::setprecision(2) << i1 << "A</span></div></div>\n"
             << "      <div class='metric'><div class='label'>DC String 2</div><div class='value'>" << std::fixed << std::setprecision(0) << p2 << " <span class='unit'>W</span><span class='sub'>" << std::setprecision(1) << v2 << "V / " << std::setprecision(2) << i2 << "A</span></div></div>\n"
             << "      <div class='metric'><div class='label'>Inverter Temp</div><div class='value'>" << std::fixed << std::setprecision(1) << temp << " <span class='unit'>°C</span></div></div>\n"
             << "    </div>\n"
             << "  </div>\n"
             << "  <div class='card'>\n"
             << "    <h3>System & API Endpoints</h3>\n"
             << "    <p><b>Serial Number:</b> " << serial << " | <b>Part Number:</b> " << part << " | <b>Firmware:</b> " << fw << "</p>\n"
             << "    <p><b>Global State:</b> " << global_st << " | <b>Inverter State:</b> " << inv_st << " | <b>StatusCode:</b> " << status_code << "</p>\n"
             << "    <hr style='border: 0; border-top: 1px solid #334155;'>\n"
             << "    <p><b>Fronius API Endpoints (called by Victron Venus OS):</b></p>\n"
             << "    <ul>\n"
             << "      <li><a href='/solar_api/v1/GetActiveDeviceInfo.cgi?DeviceClass=System' target='_blank'>/solar_api/v1/GetActiveDeviceInfo.cgi?DeviceClass=System</a></li>\n"
             << "      <li><a href='/solar_api/v1/GetLoggerInfo.cgi' target='_blank'>/solar_api/v1/GetLoggerInfo.cgi</a></li>\n"
             << "      <li><a href='/solar_api/v1/GetInverterRealtimeData.cgi?Scope=Device&DeviceId=1&DataCollection=CommonInverterData' target='_blank'>/solar_api/v1/GetInverterRealtimeData.cgi (CommonInverterData)</a></li>\n"
             << "      <li><a href='/solar_api/v1/GetInverterRealtimeData.cgi?Scope=System' target='_blank'>/solar_api/v1/GetInverterRealtimeData.cgi (System)</a></li>\n"
             << "    </ul>\n"
             << "  </div>\n"
             << "</div></body></html>\n";

        res.set_content(html.str(), "text/html");
    });
}

void FroniusApiServer::start() {
    if (!m_running) {
        m_running = true;
        m_thread = std::thread([this]() {
            std::cout << "[FroniusApiServer] Starting HTTP Server on port " << m_config.http_port << "..." << std::endl;
            if (!m_server.listen("0.0.0.0", m_config.http_port)) {
                std::cerr << "[FroniusApiServer] Failed to bind to port " << m_config.http_port << std::endl;
            }
        });
    }
}

void FroniusApiServer::stop() {
    if (m_running) {
        m_running = false;
        m_server.stop();
        if (m_thread.joinable()) {
            m_thread.join();
        }
        std::cout << "[FroniusApiServer] HTTP Server stopped." << std::endl;
    }
}
