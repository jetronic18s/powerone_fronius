#ifndef SUNSPEC_SERVER_H
#define SUNSPEC_SERVER_H

#include "Config.h"
#include "InverterData.h"
#include <thread>
#include <atomic>
#include <vector>
#include <cstdint>

class SunSpecServer {
public:
    SunSpecServer(const Config& config, const InverterData& data);
    ~SunSpecServer();

    void start();
    void stop();

private:
    void runServer();
    void handleClient(int client_fd);
    std::vector<uint16_t> buildRegisterTable();

    const Config& m_config;
    const InverterData& m_data;
    std::thread m_thread;
    std::atomic<bool> m_running;
    int m_server_fd;
};

#endif // SUNSPEC_SERVER_H
