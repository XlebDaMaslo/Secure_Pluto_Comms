#include "operation_tx.h"
#include "operation_rx.h"
#include "my_radio.h"
#include <iostream>
#include <string>
#include <vector>
#include <mutex>
#include <unordered_map>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <poll.h>

struct UdpSocketInfo {
    int sock_fd = -1;
    struct sockaddr_in remote_addr{};
};

extern std::mutex g_udp_mutex;
extern std::unordered_map<const MyRadio*, UdpSocketInfo> g_udp_map;

void operation_TX(MyRadio& my_SDR, const std::string& msg, bool plotGraphs, bool info) {
    int fd = -1;
    struct sockaddr_in dest_addr{};

    {
        std::lock_guard<std::mutex> lock(g_udp_mutex);
        auto it = g_udp_map.find(&my_SDR);
        if (it != g_udp_map.end()) {
            fd = it->second.sock_fd;
            dest_addr = it->second.remote_addr;
        }
    }

    if (fd < 0) return;

    // Прямая отправка сетевого пакета
    sendto(fd, msg.data(), msg.size(), 0, (struct sockaddr*)&dest_addr, sizeof(dest_addr));
}

std::string operation_RX(MyRadio& my_SDR, bool plot_graphs) {
    int fd = -1;
    {
        std::lock_guard<std::mutex> lock(g_udp_mutex);
        auto it = g_udp_map.find(&my_SDR);
        if (it != g_udp_map.end()) {
            fd = it->second.sock_fd;
        }
    }

    if (fd < 0) return "";

    // Настраиваем структуру ожидания событий чтения
    struct pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN;

    // Ожидаем события появления данных в течение 5 миллисекунд.
    // Если данные поступят раньше, вызов завершится немедленно без задержек.
    int poll_ret = poll(&pfd, 1, 5); 

    if (poll_ret <= 0) {
        // Выход по таймауту (данных нет) или по системной ошибке
        return "";
    }

    // Проверяем, что событие готово именно для чтения
    if (pfd.revents & (POLLIN | POLLERR)) {
        char buffer[4096];
        struct sockaddr_in src_addr{};
        socklen_t addr_len = sizeof(src_addr);

        ssize_t received_bytes = recvfrom(fd, buffer, sizeof(buffer) - 1, 0, (struct sockaddr*)&src_addr, &addr_len);
        if (received_bytes > 0) {
            return std::string(buffer, received_bytes);
        }
    }

    return "";
}