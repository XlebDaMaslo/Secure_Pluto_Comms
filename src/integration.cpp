#include "my_radio.h"
#include "security.h"
#include "operation_tx_secure.h"

#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <atomic>

// в реальной системе — вычисляются из KeNB через KDF

static void setup_security_keys(SecurityContext& ctx)
{
    // KUPenc — ключ шифрования User Plane (EEA2)
    const uint8_t KUPenc[16] = {
        0xD3, 0xC5, 0xD5, 0x92, 0x32, 0x7F, 0xB1, 0x1C,
        0x40, 0x35, 0xC6, 0x68, 0x0A, 0xF8, 0xC6, 0xD1
    };

    // KRRCenc — ключ шифрования RRC (EEA2)
    const uint8_t KRRCenc[16] = {
        0x2B, 0xD6, 0x45, 0x9F, 0x82, 0xC5, 0xB3, 0x00,
        0x95, 0x2C, 0x49, 0x10, 0x48, 0x81, 0xFF, 0x48
    };

    // KRRCint — ключ целостности RRC (EIA2)
    const uint8_t KRRCint[16] = {
        0xC7, 0x36, 0x51, 0xE1, 0xB1, 0x4B, 0x5D, 0x51,
        0xDA, 0x51, 0x7C, 0x25, 0xEE, 0xE7, 0xBC, 0x37
    };

    ctx.setUPencKey(KUPenc);
    ctx.setRRCencKey(KRRCenc);
    ctx.setRRCintKey(KRRCint);
}


class FrameCounter {
public:
    FrameCounter() : count_(0) {}
    uint32_t next()  { return count_++; }
    uint32_t current() const { return count_; }
    void set(uint32_t v) { count_ = v; }
private:
    uint32_t count_;
};

void chat_secure(MyRadio& mySDR)
{
    // Инициализация безопасности
    SecurityContext sec_ctx;
    setup_security_keys(sec_ctx);

    // независимые счётчики
    FrameCounter tx_counter;
    FrameCounter rx_counter;

    constexpr uint8_t BEARER_ID = 1;
    constexpr uint8_t DIR_UL    = 0;  // uplink
    constexpr uint8_t DIR_DL    = 1;  // downlink

    std::queue<std::string> input_queue;
    std::mutex queue_mutex;
    std::condition_variable queue_cv;
    std::atomic<bool> exit_flag(false);

    // TX
    std::thread tx_thread([&]() {
        while (!exit_flag.load()) {
            std::string user_input;
            {
                std::unique_lock<std::mutex> lock(queue_mutex);
                queue_cv.wait_for(lock, std::chrono::seconds(1),
                    [&] { return !input_queue.empty() || exit_flag.load(); });

                if (exit_flag.load()) break;
                if (input_queue.empty()) continue;
                user_input = input_queue.front();
                input_queue.pop();
            }

            if (user_input == "q") { exit_flag = true; break; }
            if (user_input.empty()) continue;

            try {
                uint32_t count = tx_counter.next();
                operation_TX_secure(mySDR, sec_ctx, user_input,
                                    count, BEARER_ID, DIR_UL);
                std::cout << "[TX] COUNT=" << count
                          << " | EEA2+EIA2 applied | "
                          << user_input.size() << " bytes\n";
            } catch (const std::exception& e) {
                std::cerr << "[TX ERROR] " << e.what() << "\n";
            }
        }
    });

    // RX
    std::thread rx_thread([&]() {
        while (!exit_flag.load()) {
            try {
                uint32_t count = rx_counter.next();
                bool mac_valid = false;
                std::string msg = operation_RX_secure(
                    mySDR, sec_ctx, count, BEARER_ID, DIR_DL, mac_valid);

                if (!msg.empty()) {
                    if (mac_valid) {
                        std::cout << "[RX ✓ MAC] COUNT=" << count
                                  << " | user: " << msg << "\n";
                    } else {
                        std::cerr << "[RX ✗ MAC] COUNT=" << count
                                  << " | INTEGRITY FAILURE! msg: " << msg << "\n";
                    }
                }
            } catch (...) {
                // Пропустить ошибки приёма
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    });

    std::cout << "[Secure Chat] EEA2+EIA2 активны. Введите сообщение (q — выход):\n";
    try {
        while (true) {
            std::string user_input;
            if (!std::getline(std::cin, user_input)) break;
            {
                std::lock_guard<std::mutex> lock(queue_mutex);
                input_queue.push(user_input);
            }
            queue_cv.notify_one();
            if (user_input == "q") break;
        }
    } catch (...) {}

    exit_flag = true;
    queue_cv.notify_all();

    if (tx_thread.joinable()) tx_thread.join();
    if (rx_thread.joinable()) rx_thread.join();
}