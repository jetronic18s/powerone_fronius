#ifndef INVERTER_DATA_H
#define INVERTER_DATA_H

#include <string>
#include <mutex>
#include <chrono>

struct InverterData {
    mutable std::mutex mtx;

    // Device identification (static)
    std::string serial_number = "773096";
    std::string part_number = "3G96";
    std::string firmware = "C.0.3.3";
    std::string inverter_type = "Aurora 3.0kW";
    std::string custom_name = "PowerOne Aurora";
    int pv_power_watt = 3000;

    // Realtime measurements (dynamic)
    bool online = false;
    bool night_mode = false;
    float grid_power = 0.0f;       // Watts (AC)
    float grid_voltage = 0.0f;     // Volts (AC)
    float grid_current = 0.0f;     // Amperes (AC)
    float grid_frequency = 0.0f;   // Hertz
    float total_energy_kwh = 0.0f; // Cumulative total kWh
    float day_energy_wh = 0.0f;    // Daily Wh
    
    // DC Inputs (Strings)
    float dc_voltage_p1 = 0.0f;
    float dc_current_p1 = 0.0f;
    float dc_power_p1 = 0.0f;
    float dc_voltage_p2 = 0.0f;
    float dc_current_p2 = 0.0f;
    float dc_power_p2 = 0.0f;

    // Diagnostics
    float inverter_temp = 0.0f;
    std::string global_state = "Offline";
    std::string inverter_state = "Offline";
    std::string alarm_state = "No Alarm";
    int fronius_status_code = 0; // 7 = Running, 0 = Offline/Standby
    
    uint64_t last_success_timestamp = 0;
    int consecutive_errors = 0;
    std::string last_error = "";

    void setOffline() {
        std::lock_guard<std::mutex> lock(mtx);
        online = false;
        night_mode = true;
        grid_power = 0.0f;
        grid_current = 0.0f;
        dc_power_p1 = 0.0f;
        dc_power_p2 = 0.0f;
        dc_current_p1 = 0.0f;
        dc_current_p2 = 0.0f;
        global_state = "Night / Offline";
        inverter_state = "Standby";
        fronius_status_code = 0;
    }
};

#endif // INVERTER_DATA_H
