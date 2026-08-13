#ifndef FRONIUS_API_SERVER_H
#define FRONIUS_API_SERVER_H

#include "Config.h"
#include "InverterData.h"
#include <httplib.h>
#include <thread>
#include <atomic>
#include <string>

class FroniusApiServer {
public:
    FroniusApiServer(const Config& config, const InverterData& data);
    ~FroniusApiServer();

    void start();
    void stop();

private:
    void setupRoutes();
    std::string getIsoTimestamp();
    
    const Config& m_config;
    const InverterData& m_data;
    httplib::Server m_server;
    std::thread m_thread;
    std::atomic<bool> m_running;
};

#endif // FRONIUS_API_SERVER_H
