#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <stdexcept>

enum class QosClass : uint8_t {
    BestEffort = 0,
    AF11       = 10,
    AF21       = 18,
    AF31       = 26,
    EF         = 46,
    CS6        = 48,
    CS7        = 56,
};

#pragma pack(push, 1)
struct PacketHeader {
    uint32_t magic;       // 0x504C5343 'PLSC'
    uint32_t count;       // COUNT для EEA2/EIA2
    uint16_t length;      // длина payload
    uint8_t  bearer;      // BEARER ID (0..31)
    uint8_t  direction;   // 0=UL, 1=DL
    uint8_t  qos_class;   // QosClass (для логирования RX)
    uint8_t  reserved[3];
};
#pragma pack(pop)
static_assert(sizeof(PacketHeader) == 16, "PacketHeader must be 16 bytes");

constexpr uint32_t PACKET_MAGIC = 0x504C5343u;
constexpr size_t   MAX_PAYLOAD  = 65507 - sizeof(PacketHeader);

inline uint8_t qos_to_tos(QosClass q) { return static_cast<uint8_t>(static_cast<uint8_t>(q) << 2); }
const char* qos_class_name(QosClass q);

class UdpSocket {
public:
    explicit UdpSocket(uint16_t bind_port = 0, QosClass qos = QosClass::BestEffort);
    ~UdpSocket();
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    UdpSocket(UdpSocket&&) noexcept;
    UdpSocket& operator=(UdpSocket&&) noexcept;

    void setQos(QosClass qos);
    uint8_t getTos() const { return current_tos_; }

    void send(const std::string& dest_ip, uint16_t dest_port,
              const PacketHeader& hdr,
              const uint8_t* payload, size_t payload_len);

    bool recv(int timeout_ms, PacketHeader& hdr_out, std::vector<uint8_t>& payload_out);
    bool dataAvailable() const;
    int  fd() const { return fd_; }

private:
    int      fd_;
    uint8_t  current_tos_;
    uint16_t bind_port_;
    void create_sock();
    void do_bind(uint16_t port);
};