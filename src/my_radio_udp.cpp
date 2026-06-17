#include "my_radio.h"
#include <iostream>
#include <stdexcept>
#include <cstring>
#include <string>
#include <unordered_map>
#include <mutex>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <fcntl.h>

struct UdpSocketInfo {
    int sock_fd = -1;
    struct sockaddr_in remote_addr{};
};

std::mutex g_udp_mutex;
std::unordered_map<const MyRadio*, UdpSocketInfo> g_udp_map;

MyRadio::MyRadio(const std::string& uri, const std::string& user_name,
                 int tx_length, bool ongoing_transmission)
    : uri_("ip:" + uri)
    , user_name_(user_name)
    , tx_length_(tx_length)
    , ongoing_transmission_(ongoing_transmission)
    , rx_buffer_size_(1 << 16)
    , tx_cyclic_buffer_(false)
    , ctx_(nullptr), phy_dev_(nullptr), tx_dev_(nullptr), rx_dev_(nullptr)
    , tx_chan_i_(nullptr), tx_chan_q_(nullptr), rx_chan_i_(nullptr), rx_chan_q_(nullptr)
    , tx_buf_(nullptr), rx_buf_(nullptr)
{
    std::string ip = uri;
    int remote_port = 5000;
    int local_port = 5000;

    // Извлечение порта, если он указан в URI (например, 127.0.0.1:5001)
    size_t colon_pos = uri.find(':');
    if (colon_pos != std::string::npos) {
        ip = uri.substr(0, colon_pos);
        try {
            remote_port = std::stoi(uri.substr(colon_pos + 1));
        } catch (...) {
            remote_port = 5000;
        }

        // Если это запуск на одной локальной машине (127.0.0.1 / localhost)
        if (ip == "127.0.0.1" || ip == "localhost") {
            if (remote_port == 5001) {
                local_port = 5000;
            } else if (remote_port == 5000) {
                local_port = 5001;
            } else {
                local_port = remote_port + 1;
            }
        } else {
            local_port = remote_port;
        }
    }

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        throw std::runtime_error("Failed to create UDP socket for mock");
    }

    // Настройка неблокирующего сокета для предотвращения зависания потока RX
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in local_addr{};
    local_addr.sin_family = AF_INET;
    local_addr.sin_port = htons(local_port);
    local_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(fd, (struct sockaddr*)&local_addr, sizeof(local_addr)) < 0) {
        close(fd);
        throw std::runtime_error("Failed to bind UDP socket on port " + std::to_string(local_port));
    }

    UdpSocketInfo info;
    info.sock_fd = fd;
    info.remote_addr.sin_family = AF_INET;
    info.remote_addr.sin_port = htons(remote_port);
    inet_pton(AF_INET, ip.c_str(), &info.remote_addr.sin_addr);

    std::lock_guard<std::mutex> lock(g_udp_mutex);
    g_udp_map[this] = info;

    std::cout << "[UDP Mock] Initialized. Remote target: " << ip << ":" << remote_port 
              << " | Local listen: " << local_port << std::endl;
}

MyRadio::~MyRadio() {
    std::lock_guard<std::mutex> lock(g_udp_mutex);
    auto it = g_udp_map.find(this);
    if (it != g_udp_map.end()) {
        if (it->second.sock_fd >= 0) {
            close(it->second.sock_fd);
        }
        g_udp_map.erase(it);
    }
}

// Заглушки для компиляции методов исходного класса MyRadio
void MyRadio::setup_channels() {}
void MyRadio::wr_ch_lli(iio_channel*, const char*, long long) {}
void MyRadio::wr_ch_str(iio_channel*, const char*, const char*) {}
long long MyRadio::rd_ch_lli(iio_channel*, const char*) const { return 0; }
std::string MyRadio::rd_ch_str(iio_channel*, const char*) const { return ""; }

long long MyRadio::rx_lo() const { return 900000000LL; }
long long MyRadio::tx_lo() const { return 1000000000LL; }
long long MyRadio::sample_rate() const { return 2000000LL; }
long long MyRadio::rx_rf_bandwidth() const { return 2000000LL; }
long long MyRadio::tx_rf_bandwidth() const { return 2000000LL; }
double MyRadio::tx_hardwaregain_chan0() const { return 0.0; }
double MyRadio::rx_hardwaregain_chan0() const { return 0.0; }
std::string MyRadio::gain_control_mode_chan0() const { return "slow_attack"; }
int MyRadio::loopback() const { return 0; }

void MyRadio::set_rx_lo(long long) {}
void MyRadio::set_tx_lo(long long) {}
void MyRadio::set_sample_rate(long long) {}
void MyRadio::set_rx_rf_bandwidth(long long) {}
void MyRadio::set_tx_rf_bandwidth(long long) {}
void MyRadio::set_tx_hardwaregain_chan0(double) {}
void MyRadio::set_rx_hardwaregain_chan0(double) {}
void MyRadio::set_gain_control_mode_chan0(const std::string&) {}
void MyRadio::set_rx_buffer_size(int) {}
void MyRadio::set_loopback(int) {}

void MyRadio::destroy_tx_buffer() {}
void MyRadio::transmit_samples(const std::vector<std::complex<double>>&) {}
void MyRadio::kill_transmission() {}
std::vector<std::complex<double>> MyRadio::receive_samples() { return {}; }
std::string MyRadio::repr() const { return "UDP Mock Radio Object"; }