#include "transport_qos.h"
#include <cstring>

// Инициализация счетчиков последовательности пакетов для отправителя и приемника
TransportQoS::TransportQoS() 
    : tx_seq_num_(0), rx_last_seq_(0), first_packet_rx_(true) {}

// Создание бинарного кадра: Тип (1 байт) + Номер последовательности (2 байта) + Полезная нагрузка
std::string TransportQoS::build_packet(PacketType type, const std::string& payload) {
    std::string packet;
    packet.reserve(1 + sizeof(uint16_t) + payload.size());

    // Запись типа пакета (V для голоса, T для текста)
    packet.push_back(static_cast<char>(type));

    // Запись порядкового номера пакета (Little-Endian)
    uint16_t current_seq = tx_seq_num_++;
    packet.push_back(static_cast<char>(current_seq & 0xFF));
    packet.push_back(static_cast<char>((current_seq >> 8) & 0xFF));

    // Добавление данных
    packet.append(payload);

    return packet;
}

// Десериализация (разбор) принятого бинарного пакета в структуру TransportPacket
TransportPacket TransportQoS::parse_packet(const std::string& raw_data) {
    if (raw_data.size() < 3) {
        throw std::runtime_error("Packet too short to be a valid Transport Frame");
    }

    TransportPacket pkt;
    
    // Определение типа на основе первого байта
    char t = raw_data[0];
    if (t == 'V') pkt.type = PacketType::VOICE;
    else if (t == 'T') pkt.type = PacketType::TEXT;
    else throw std::runtime_error("Unknown Packet Type");

    // Чтение SeqNum из 2-го и 3-го байтов
    uint8_t low = static_cast<uint8_t>(raw_data[1]);
    uint8_t high = static_cast<uint8_t>(raw_data[2]);
    pkt.seq_num = static_cast<uint16_t>(low | (high << 8));

    // Извлечение данных из остатка пакета
    pkt.payload = raw_data.substr(3);

    return pkt;
}

// Детекция потерь пакетов на основе анализа разрыва в номерах последовательности
int TransportQoS::check_packet_loss(uint16_t received_seq) {
    // Инициализация при первом полученном пакете
    if (first_packet_rx_) {
        rx_last_seq_ = received_seq;
        first_packet_rx_ = false;
        return 0; 
    }

    // Ожидаемый номер пакета с учетом переполнения 16-битного счетчика
    int expected_seq = (rx_last_seq_ + 1) & 0xFFFF;
    int lost_packets = 0;

    // Вычисление количества пропущенных пакетов, если номер не совпал с ожидаемым
    if (received_seq != expected_seq) {
        lost_packets = (received_seq - expected_seq) & 0xFFFF;
        
        // Если пропуск слишком велик (>100), считаем это ресинхронизацией, а не потерей
        if (lost_packets > 100) { 
            lost_packets = 0; 
        }
    }

    rx_last_seq_ = received_seq;
    return lost_packets;
}