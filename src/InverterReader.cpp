#include "InverterReader.h"
#include <iostream>
#include <chrono>
#include <thread>
#include <cmath>

InverterReader::InverterReader(const Config& config, InverterData& data)
    : m_config(config),
      m_data(data),
      m_running(false),
      m_static_info_fetched(false),
      m_day_start_energy_kwh(0.0f),
      m_last_day_of_year(-1) {
    m_data.custom_name = config.custom_name;
    m_data.pv_power_watt = config.pv_power_watt;
}

InverterReader::~InverterReader() {
    stop();
}

uint64_t InverterReader::getCurrentTimeMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

void InverterReader::start() {
    if (!m_running) {
        m_running = true;
        m_thread = std::thread(&InverterReader::runLoop, this);
    }
}

void InverterReader::stop() {
    if (m_running) {
        m_running = false;
        if (m_thread.joinable()) {
            m_thread.join();
        }
    }
}

bool InverterReader::fetchStaticInfo(ABBAurora& inverter) {
    std::string sn, pn;
    ABBAurora::FirmwareRelease fw;

    if (inverter.ReadSerialNumber(sn) && !sn.empty()) {
        m_data.serial_number = sn;
    }
    if (inverter.ReadPartNumber(pn) && !pn.empty()) {
        m_data.part_number = pn;
    }
    if (inverter.ReadFirmwareRelease(fw) && !fw.Release.empty()) {
        m_data.firmware = fw.Release;
    }

    std::cout << "[InverterReader] Connected to PowerOne Inverter!" << std::endl;
    std::cout << "  - Serial Number: " << m_data.serial_number << std::endl;
    std::cout << "  - Part Number:   " << m_data.part_number << std::endl;
    std::cout << "  - Firmware:      " << m_data.firmware << std::endl;

    return true;
}

void InverterReader::runLoop() {
    std::cout << "[InverterReader] Thread started. Device: " << m_config.serial_device 
              << " RS485 Address: " << m_config.rs485_address << std::endl;

    std::unique_ptr<ABBAurora> inverter(new ABBAurora(static_cast<unsigned char>(m_config.rs485_address)));
    bool connected = false;

    while (m_running) {
        if (!connected) {
            std::cout << "[InverterReader] Opening serial port " << m_config.serial_device << "..." << std::endl;
            if (inverter->Setup(m_config.serial_device)) {
                connected = true;
                std::cout << "[InverterReader] Serial port opened successfully." << std::endl;
            } else {
                std::cerr << "[InverterReader] Serial setup error: " << inverter->GetErrorMessage() << std::endl;
                m_data.setOffline();
                std::this_thread::sleep_for(std::chrono::seconds(5));
                continue;
            }
        }

        // Try reading state
        ABBAurora::State state;
        if (!inverter->ReadState(state)) {
            std::lock_guard<std::mutex> lock(m_data.mtx);
            m_data.consecutive_errors++;
            m_data.last_error = inverter->GetErrorMessage();

            if (m_data.consecutive_errors >= 3) {
                if (m_data.online || !m_data.night_mode) {
                    std::cout << "[InverterReader] Inverter unreachable (Night/Offline Mode active). Errs: " 
                              << m_data.consecutive_errors << std::endl;
                }
                m_data.online = false;
                m_data.night_mode = true;
                m_data.grid_power = 0.0f;
                m_data.grid_current = 0.0f;
                m_data.dc_power_p1 = 0.0f;
                m_data.dc_power_p2 = 0.0f;
                m_data.dc_current_p1 = 0.0f;
                m_data.dc_current_p2 = 0.0f;
                m_data.global_state = "Offline / Night";
                m_data.inverter_state = "Standby";
                m_data.fronius_status_code = 0;
            }

            // Sleep longer when inverter is offline (night mode) to avoid port spamming
            int sleep_sec = (m_data.night_mode) ? 10 : m_config.poll_interval_sec;
            for (int i = 0; i < sleep_sec * 10 && m_running; i++) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            continue;
        }

        // We got a response from the inverter!
        if (!m_static_info_fetched) {
            m_static_info_fetched = fetchStaticInfo(*inverter);
        }

        // Poll dynamic values
        float grid_p = 0.0f, grid_v = 0.0f, grid_i = 0.0f, freq = 0.0f;
        float total_e = 0.0f, day_e = 0.0f;
        float dc_v1 = 0.0f, dc_i1 = 0.0f, dc_p1 = 0.0f;
        float dc_v2 = 0.0f, dc_i2 = 0.0f, dc_p2 = 0.0f;
        float temp = 0.0f;

        // Cumulative total energy
        if (inverter->ReadCumulatedEnergy(total_e, CumulatedEnergyEnum::LIFETIME_TOTAL)) {
            // total_e is in kWh
        }

        // Daily energy directly from inverter
        if (inverter->ReadCumulatedEnergy(day_e, CumulatedEnergyEnum::CURRENT_DAY)) {
            // day_e is in kWh
        }

        // Measure Grid Values
        inverter->ReadDspValue(grid_p, DspValueEnum::GRID_POWER);
        inverter->ReadDspValue(grid_v, DspValueEnum::GRID_VOLTAGE);
        bool ok_i = inverter->ReadDspValue(grid_i, DspValueEnum::GRID_CURRENT);
        inverter->ReadDspValue(freq, DspValueEnum::FREQUENCY);

        // Measure DC Input Strings
        inverter->ReadDspValue(dc_v1, DspValueEnum::V_IN_1);
        inverter->ReadDspValue(dc_i1, DspValueEnum::I_IN_1);
        inverter->ReadDspValue(dc_p1, DspValueEnum::POWER_IN_1);
        inverter->ReadDspValue(dc_v2, DspValueEnum::V_IN_2);
        inverter->ReadDspValue(dc_i2, DspValueEnum::I_IN_2);
        inverter->ReadDspValue(dc_p2, DspValueEnum::POWER_IN_2);

        // Temperature
        inverter->ReadDspValue(temp, DspValueEnum::TEMPERATURE_INVERTER);

        // Plausibility & Sanity Checks for AC Grid Values:
        // When not producing power, current must be 0.
        // When producing power, current should match I = P / U (cos phi ~ 1.0)
        if (grid_p <= 0.0f) {
            grid_p = 0.0f;
            grid_i = 0.0f;
        } else if (grid_v > 100.0f) {
            float calculated_i = grid_p / grid_v;
            // If raw DSP sensor reading failed, is 0, or deviates abnormally from P/U:
            if (!ok_i || grid_i <= 0.05f || std::abs(grid_i - calculated_i) > (calculated_i * 0.3f + 0.5f)) {
                grid_i = calculated_i;
            }
        }

        // Plausibility for DC String 1 & 2:
        if (dc_p1 <= 0.0f) {
            dc_p1 = 0.0f;
            dc_i1 = 0.0f;
        } else if (dc_v1 > 50.0f && dc_i1 <= 0.01f) {
            dc_i1 = dc_p1 / dc_v1;
        }

        if (dc_p2 <= 0.0f) {
            dc_p2 = 0.0f;
            dc_i2 = 0.0f;
        } else if (dc_v2 > 50.0f && dc_i2 <= 0.01f) {
            dc_i2 = dc_p2 / dc_v2;
        }

        // Update shared thread-safe data
        {
            std::lock_guard<std::mutex> lock(m_data.mtx);
            m_data.online = true;
            m_data.night_mode = false;
            m_data.consecutive_errors = 0;
            m_data.last_error = "";
            m_data.last_success_timestamp = getCurrentTimeMs();

            m_data.global_state = state.GlobalState;
            m_data.inverter_state = state.InverterState;
            m_data.alarm_state = state.AlarmState;

            if (state.GlobalState == "Run" || state.InverterState == "Run") {
                m_data.fronius_status_code = 7; // Fronius status 7 = Producing/Running
            } else {
                m_data.fronius_status_code = 0; // Standby/Startup
            }

            m_data.grid_power = grid_p;
            m_data.grid_voltage = grid_v;
            m_data.grid_current = grid_i;
            m_data.grid_frequency = freq;

            if (total_e > 0.0f) {
                m_data.total_energy_kwh = total_e;
            }
            m_data.day_energy_wh = day_e * 1000.0f; // Convert kWh to Wh for Fronius API

            m_data.dc_voltage_p1 = dc_v1;
            m_data.dc_current_p1 = dc_i1;
            m_data.dc_power_p1 = dc_p1;
            m_data.dc_voltage_p2 = dc_v2;
            m_data.dc_current_p2 = dc_i2;
            m_data.dc_power_p2 = dc_p2;

            m_data.inverter_temp = temp;
        }

        for (int i = 0; i < m_config.poll_interval_sec * 10 && m_running; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    std::cout << "[InverterReader] Thread stopped." << std::endl;
}
