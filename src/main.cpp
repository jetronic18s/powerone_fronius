#include "Config.h"
#include "InverterData.h"
#include "InverterReader.h"
#include "FroniusApiServer.h"
#include "SunSpecServer.h"
#include <iostream>
#include <csignal>
#include <thread>
#include <chrono>
#include <getopt.h>

static std::atomic<bool> g_shutdown(false);

static void signalHandler(int signal) {
    if (g_shutdown) {
        std::cout << "\n[Main] Force exiting..." << std::endl;
        std::exit(0);
    }
    std::cout << "\n[Main] Signal " << signal << " received. Shutting down gracefully..." << std::endl;
    g_shutdown = true;
}

int main(int argc, char* argv[]) {
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    std::string config_file = "powerone_fronius.conf";

    const struct option longOpts[] = {
        { "help", no_argument, nullptr, 'h' },
        { "config", required_argument, nullptr, 'c' },
        { nullptr, 0, nullptr, 0 }
    };

    int opt = 0;
    int longIndex = 0;
    while ((opt = getopt_long(argc, argv, "hc:", longOpts, &longIndex)) != -1) {
        switch (opt) {
            case 'h':
                std::cout << "PowerOne to Fronius Solar API Emulator v1.0\n"
                          << "Usage: " << argv[0] << " [-c config_file]\n\n"
                          << "Options:\n"
                          << "  -h, --help           Show this help message\n"
                          << "  -c, --config FILE    Specify configuration file path (default: powerone_fronius.conf)\n";
                return 0;
            case 'c':
                config_file = optarg;
                break;
            default:
                break;
        }
    }

    std::cout << "========================================================\n"
              << "  PowerOne Aurora -> Fronius Solar API & SunSpec Emulator v1.0\n"
              << "  Integrates PowerOne RS485 into Victron Energy Venus OS\n"
              << "========================================================\n" << std::endl;

    Config config;
    config.loadFromFile(config_file);

    std::cout << "[Main] Config loaded:\n"
              << "  - Serial Device:   " << config.serial_device << "\n"
              << "  - RS485 Address:   " << config.rs485_address << "\n"
              << "  - Fronius Device ID:" << config.device_id << "\n"
              << "  - Fronius API:     " << (config.enable_fronius_api ? ("Enabled (Port " + std::to_string(config.http_port) + ")") : "Disabled") << "\n"
              << "  - SunSpec Modbus:  " << (config.enable_sunspec ? ("Enabled (Port " + std::to_string(config.sunspec_port) + ")") : "Disabled") << "\n"
              << "  - Phase Count:     " << config.phase_count << "P\n"
              << "  - Poll Interval:   " << config.poll_interval_sec << "s\n"
              << "  - Inverter Name:   " << config.custom_name << "\n"
              << "  - Rated Power:     " << config.pv_power_watt << "W\n" << std::endl;

    InverterData data;
    InverterReader reader(config, data);
    std::unique_ptr<FroniusApiServer> server;
    std::unique_ptr<SunSpecServer> sunspec;

    reader.start();
    if (config.enable_fronius_api) {
        server.reset(new FroniusApiServer(config, data));
        server->start();
    }
    if (config.enable_sunspec) {
        sunspec.reset(new SunSpecServer(config, data));
        sunspec->start();
    }

    std::cout << "[Main] System running. Press Ctrl+C to stop." << std::endl;

    while (!g_shutdown) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    std::cout << "[Main] Stopping servers and reader..." << std::endl;
    if (sunspec) sunspec->stop();
    if (server) server->stop();
    reader.stop();

    std::cout << "[Main] PowerOne to Fronius Emulator exited cleanly." << std::endl;
    return 0;
}
