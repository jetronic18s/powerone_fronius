#ifndef INVERTER_READER_H
#define INVERTER_READER_H

#include "Config.h"
#include "InverterData.h"
#include <ABBAurora.h>
#include <thread>
#include <atomic>
#include <memory>

class InverterReader {
public:
    InverterReader(const Config& config, InverterData& data);
    ~InverterReader();

    void start();
    void stop();

private:
    void runLoop();
    bool fetchStaticInfo(ABBAurora& inverter);
    bool pollDynamicValues(ABBAurora& inverter);
    uint64_t getCurrentTimeMs();

    const Config& m_config;
    InverterData& m_data;
    std::thread m_thread;
    std::atomic<bool> m_running;
    bool m_static_info_fetched;
    float m_day_start_energy_kwh;
    int m_last_day_of_year;
};

#endif // INVERTER_READER_H
