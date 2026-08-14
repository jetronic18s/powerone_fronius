#include "SunSpecServer.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <algorithm>
#include <cmath>

SunSpecServer::SunSpecServer(const Config& config, const InverterData& data)
    : m_config(config), m_data(data), m_running(false), m_server_fd(-1) {}

SunSpecServer::~SunSpecServer() {
    stop();
}

static void encodeString(std::vector<uint16_t>& table, const std::string& str, size_t num_words) {
    size_t num_bytes = num_words * 2;
    std::string padded = str;
    if (padded.length() < num_bytes) {
        padded.resize(num_bytes, '\0');
    }
    for (size_t i = 0; i < num_words; i++) {
        uint16_t word = (static_cast<uint8_t>(padded[i * 2]) << 8) | static_cast<uint8_t>(padded[i * 2 + 1]);
        table.push_back(word);
    }
}

std::vector<uint16_t> SunSpecServer::buildRegisterTable() {
    std::vector<uint16_t> table;
    table.reserve(130);

    float pac, uac, iac, fac, total_kwh, udc, idc, pdc, temp;
    std::string serial, name, fw;
    bool online;

    {
        std::lock_guard<std::mutex> lock(m_data.mtx);
        pac = m_data.grid_power;
        uac = m_data.grid_voltage;
        iac = m_data.grid_current;
        fac = m_data.grid_frequency;
        total_kwh = m_data.total_energy_kwh;
        udc = (m_data.dc_voltage_p1 > 0.0f) ? m_data.dc_voltage_p1 : m_data.dc_voltage_p2;
        idc = (m_data.dc_current_p1 > 0.0f) ? m_data.dc_current_p1 : m_data.dc_current_p2;
        pdc = (m_data.dc_power_p1 > 0.0f) ? m_data.dc_power_p1 : m_data.dc_power_p2;
        temp = m_data.inverter_temp;
        serial = m_data.serial_number;
        name = m_data.custom_name;
        fw = m_data.firmware;
        online = m_data.online;
    }

    if (pac <= 0.0f) {
        iac = 0.0f;
    } else if (uac > 100.0f && iac <= 0.01f) {
        iac = pac / uac;
    }

    // 0..1: SunSpec Header "SunS"
    table.push_back(0x5375); // 'S' 'u'
    table.push_back(0x6e53); // 'n' 'S'

    // 2..3: Model 1 Header
    table.push_back(1);  // Model ID = 1 (Common)
    table.push_back(66); // Length = 66 words

    // Model 1 Contents
    encodeString(table, "Fronius", 16);             // Manufacturer (16 words = 32 bytes)
    encodeString(table, name, 16);                  // Model (16 words = 32 bytes)
    encodeString(table, "", 8);                     // Options (8 words = 16 bytes)
    encodeString(table, fw, 8);                     // Version (8 words = 16 bytes)
    encodeString(table, serial, 16);                // Serial Number (16 words = 32 bytes)
    table.push_back(static_cast<uint16_t>(m_config.device_id)); // Device Address (1 word)
    table.push_back(0);                             // Pad word (total = 66 words body)

    // 70: Model 101 (Single Phase) or Model 103 (Three Phase) Header
    uint16_t model_id = (m_config.phase_count == 3) ? 103 : 101;
    table.push_back(model_id);
    table.push_back(50);  // Length = 50 words

    // Model Contents
    uint16_t i_val = static_cast<uint16_t>(std::round(iac * 100.0f));
    table.push_back(i_val); // A (Total AC Current)
    table.push_back(i_val); // AphA
    table.push_back(0);     // AphB
    table.push_back(0);     // AphC
    table.push_back(static_cast<uint16_t>(-2)); // A_SF = -2 (x10^-2)

    uint16_t v_val = static_cast<uint16_t>(std::round(uac * 10.0f));
    table.push_back(v_val); // PhVphA
    table.push_back(0);     // PhVphB
    table.push_back(0);     // PhVphC
    table.push_back(v_val); // PPVphAB
    table.push_back(0);     // PPVphBC
    table.push_back(0);     // PPVphCA
    table.push_back(static_cast<uint16_t>(-1)); // V_SF = -1 (x10^-1)

    int16_t w_val = static_cast<int16_t>(std::round(pac));
    table.push_back(static_cast<uint16_t>(w_val)); // W (AC Power)
    table.push_back(0); // W_SF = 0

    uint16_t hz_val = static_cast<uint16_t>(std::round(fac * 100.0f));
    table.push_back(hz_val); // Hz
    table.push_back(static_cast<uint16_t>(-2)); // Hz_SF = -2

    table.push_back(static_cast<uint16_t>(std::abs(w_val))); // VA
    table.push_back(0); // VA_SF
    table.push_back(0); // VAr
    table.push_back(0); // VAr_SF
    table.push_back(100); // PF (1.00)
    table.push_back(static_cast<uint16_t>(-2)); // PF_SF = -2

    uint32_t total_wh = static_cast<uint32_t>(std::round(total_kwh * 1000.0f));
    table.push_back(static_cast<uint16_t>((total_wh >> 16) & 0xFFFF)); // WH High
    table.push_back(static_cast<uint16_t>(total_wh & 0xFFFF));         // WH Low
    table.push_back(0); // WH_SF = 0

    uint16_t dci_val = static_cast<uint16_t>(std::round(idc * 100.0f));
    table.push_back(dci_val); // DCA
    table.push_back(static_cast<uint16_t>(-2)); // DCA_SF = -2

    uint16_t dcv_val = static_cast<uint16_t>(std::round(udc * 10.0f));
    table.push_back(dcv_val); // DCV
    table.push_back(static_cast<uint16_t>(-1)); // DCV_SF = -1

    int16_t dcw_val = static_cast<int16_t>(std::round(pdc));
    table.push_back(static_cast<uint16_t>(dcw_val)); // DCW
    table.push_back(0); // DCW_SF = 0

    uint16_t tmp_val = static_cast<uint16_t>(std::round(temp * 10.0f));
    table.push_back(tmp_val); // TmpCab
    table.push_back(0); // TmpCbk
    table.push_back(0); // TmpSnk
    table.push_back(0); // TmpTrns
    table.push_back(0); // TmpOt
    table.push_back(static_cast<uint16_t>(-1)); // Tmp_SF = -1

    // Status: 4 = MPPT/Producing, 8 = Standby, 1 = Off
    uint16_t status = online ? 4 : 8;
    table.push_back(status); // St
    table.push_back(0);      // StVnd

    table.push_back(0); table.push_back(0); // Evt1
    table.push_back(0); table.push_back(0); // Evt2
    table.push_back(0); table.push_back(0); // EvtVnd1
    table.push_back(0); table.push_back(0); // EvtVnd2
    table.push_back(0); table.push_back(0); // EvtVnd3

    // End Block
    table.push_back(65535); // 0xFFFF
    table.push_back(0);     // Length 0

    return table;
}

void SunSpecServer::handleClient(int client_fd) {
    uint8_t buffer[256];
    while (m_running) {
        ssize_t bytes_read = read(client_fd, buffer, sizeof(buffer));
        if (bytes_read <= 0) break;

        // Modbus TCP header is 7 bytes: TransactionID(2), ProtocolID(2), Length(2), UnitID(1)
        if (bytes_read < 12) continue;

        uint16_t trans_id = (buffer[0] << 8) | buffer[1];
        uint16_t proto_id = (buffer[2] << 8) | buffer[3];
        uint8_t unit_id   = buffer[6];
        uint8_t func_code = buffer[7];

        if (proto_id != 0) continue; // Modbus protocol must be 0

        // We handle FC 0x03 (Read Holding Registers) & FC 0x04 (Read Input Registers)
        if (func_code == 0x03 || func_code == 0x04) {
            uint16_t start_addr = (buffer[8] << 8) | buffer[9];
            uint16_t reg_count  = (buffer[10] << 8) | buffer[11];

            // Normalize starting address (Victron probes 40000, 50000, and 0)
            uint16_t norm_addr = start_addr;
            if (norm_addr >= 50000) {
                norm_addr -= 50000;
            } else if (norm_addr >= 40000) {
                norm_addr -= 40000;
            }
            if (norm_addr == 1) {
                norm_addr = 0; // 1-based SunS base address adjustment
            }

            std::vector<uint16_t> reg_table = buildRegisterTable();

            uint8_t resp[512];
            resp[0] = (trans_id >> 8) & 0xFF;
            resp[1] = trans_id & 0xFF;
            resp[2] = 0;
            resp[3] = 0; // Proto ID = 0

            if (norm_addr < reg_table.size()) {
                uint16_t available = reg_table.size() - norm_addr;
                uint16_t count_to_send = std::min(reg_count, available);

                uint8_t byte_count = count_to_send * 2;
                uint16_t modbus_len = 1 + 1 + 1 + byte_count; // UnitID + FC + ByteCount + Data

                resp[4] = (modbus_len >> 8) & 0xFF;
                resp[5] = modbus_len & 0xFF;
                resp[6] = unit_id;
                resp[7] = func_code;
                resp[8] = byte_count;

                for (size_t i = 0; i < count_to_send; i++) {
                    uint16_t reg_val = reg_table[norm_addr + i];
                    resp[9 + i * 2]     = (reg_val >> 8) & 0xFF;
                    resp[9 + i * 2 + 1] = reg_val & 0xFF;
                }

                (void)write(client_fd, resp, 9 + byte_count);
            } else {
                // Modbus Exception 0x02: Illegal Data Address
                uint16_t modbus_len = 3;
                resp[4] = 0; resp[5] = modbus_len;
                resp[6] = unit_id;
                resp[7] = func_code | 0x80;
                resp[8] = 0x02; // Exception code
                (void)write(client_fd, resp, 9);
            }
        }
    }
    close(client_fd);
}

void SunSpecServer::runServer() {
    m_server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (m_server_fd < 0) {
        std::cerr << "[SunSpecServer] Failed to create socket." << std::endl;
        return;
    }

    int opt = 1;
    setsockopt(m_server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(m_config.sunspec_port);

    if (bind(m_server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        std::cerr << "[SunSpecServer] Failed to bind to Modbus TCP Port " << m_config.sunspec_port 
                  << " (Port 502 requires root/sudo)." << std::endl;
        close(m_server_fd);
        m_server_fd = -1;
        return;
    }

    if (listen(m_server_fd, 5) < 0) {
        std::cerr << "[SunSpecServer] Failed to listen on socket." << std::endl;
        close(m_server_fd);
        m_server_fd = -1;
        return;
    }

    std::cout << "[SunSpecServer] SunSpec Modbus TCP Server running on Port " << m_config.sunspec_port << "..." << std::endl;

    while (m_running) {
        sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(m_server_fd, (struct sockaddr*)&client_addr, &client_len);
        if (client_fd >= 0) {
            std::thread(&SunSpecServer::handleClient, this, client_fd).detach();
        }
    }
}

void SunSpecServer::start() {
    if (!m_running) {
        m_running = true;
        m_thread = std::thread(&SunSpecServer::runServer, this);
    }
}

void SunSpecServer::stop() {
    if (m_running) {
        m_running = false;
        if (m_server_fd >= 0) {
            ::shutdown(m_server_fd, SHUT_RDWR);
            ::close(m_server_fd);
            m_server_fd = -1;
        }
        if (m_thread.joinable()) {
            m_thread.join();
        }
        std::cout << "[SunSpecServer] Stopped." << std::endl;
    }
}
