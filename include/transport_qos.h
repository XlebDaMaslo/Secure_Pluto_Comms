#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <stdexcept>

// Типы пакетов
enum class PacketType : char {
    VOICE = 'V',
    TEXT = 'T'
};

// Структура разобранного пакета
struct TransportPacket {
    PacketType type;
    uint16_t seq_num;
    std::string payload;
};

// Класс Транспортного уровня с поддержкой QoS
class TransportQoS {
public:
    TransportQoS();

    // Создает бинарную строку (Транспортный кадр) для передачи
    std::string build_packet(PacketType type, const std::string& payload);

    // Разбирает принятую строку в структуру
    TransportPacket parse_packet(const std::string& raw_data);

    // QoS: Проверяет, были ли потеряны пакеты (основываясь на seq_num)
    // Возвращает количество потерянных пакетов перед текущим.
    int check_packet_loss(uint16_t received_seq);

private:
    uint16_t tx_seq_num_;    // Текущий номер для отправки
    uint16_t rx_last_seq_;   // Последний успешно принятый номер
    bool first_packet_rx_;   // Флаг первого принятого пакета (для синхронизации)
};