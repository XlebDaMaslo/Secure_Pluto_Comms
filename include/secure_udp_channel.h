#pragma once
#include "security.h"
#include "udp_transport.h"
#include "qos_classifier.h"
#include <string>
#include <vector>
#include <atomic>
#include <mutex>
#include <functional>


constexpr uint8_t BEARER_CONTROL = 0;
constexpr uint8_t BEARER_DATA    = 2;
constexpr uint8_t DIR_UL = 0;
constexpr uint8_t DIR_DL = 1;

struct RecvResult {
    bool        ok;          ///< true = принят и верифицирован
    bool        mac_valid;   ///< true = EIA2 MAC-I совпал
    std::string message;     ///< Расшифрованное сообщение
    uint32_t    count;       ///< COUNT из заголовка
    TrafficType traffic_type;///< Классифицированный тип трафика
};

class SecureUdpChannel {
public:
    /**
     * ctx         SecurityContext с ключами (setUPencKey + setRRCintKey)
     * local_port  Порт для приёма (0 = только TX)
     * remote_ip   IP адрес получателя
     * remote_port Порт получателя
     * bearer      BEARER ID
     * direction   DIR_UL / DIR_DL
     */
    SecureUdpChannel(SecurityContext   ctx,
                     uint16_t          local_port,
                     const std::string& remote_ip,
                     uint16_t          remote_port,
                     uint8_t           bearer    = BEARER_DATA,
                     uint8_t           direction = DIR_UL);

    /// Зашифровать + подписать + отправить. count=0 → автоинкремент.
    bool send(const std::string& plaintext, uint32_t count = 0);

    /// Версия с явным типом трафика (переопределяет QoS-классификатор).
    bool send(const std::string& plaintext, TrafficType type, uint32_t count = 0);

    /// Принять, расшифровать, верифицировать EIA2.
    RecvResult recv(int timeout_ms = 1000);

    /// Callback при успешном приёме.
    void onReceive(std::function<void(const RecvResult&)> cb) { on_recv_ = std::move(cb); }

    /// Добавить пользовательское QoS-правило классификации.
    void addQosRule(ClassificationRule rule) { sender_.addRule(std::move(rule)); }

    /// Счётчик пакетов TX.
    uint32_t currentCount() const { return tx_count_.load(); }
    void     setCount(uint32_t c)  { tx_count_.store(c); }

    /// Обновить ключи (при COUNT → 2^32).
    void updateSecurityContext(SecurityContext ctx);

    void printStats() const { sender_.printStats(); }

private:
    SecurityContext  ctx_;
    uint16_t         local_port_;
    std::string      remote_ip_;
    uint16_t         remote_port_;
    uint8_t          bearer_, direction_;
    std::atomic<uint32_t> tx_count_{1};
    UdpSocket  rx_sock_;
    QosSender  sender_;
    mutable std::mutex ctx_mu_;
    std::function<void(const RecvResult&)> on_recv_;

    std::pair<PacketHeader, std::vector<uint8_t>>
    do_encrypt(const std::string& pt, uint32_t count, TrafficType type);
};