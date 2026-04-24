#include "udp_transport.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <poll.h>
#include <cstring>
#include <cerrno>
#include <sstream>
#include <utility>

static void throw_err(const char* ctx)
{
    std::ostringstream o; o << ctx << ": " << strerror(errno);
    throw std::runtime_error(o.str());
}


UdpSocket::UdpSocket(uint16_t bind_port, QosClass qos)
    : fd_(-1), current_tos_(0), bind_port_(bind_port)
{
    create_sock();
    setQos(qos);
    if (bind_port_ != 0) do_bind(bind_port_);
}

UdpSocket::~UdpSocket() { if (fd_ >= 0) { ::close(fd_); fd_ = -1; } }

UdpSocket::UdpSocket(UdpSocket&& o) noexcept
    : fd_(o.fd_), current_tos_(o.current_tos_), bind_port_(o.bind_port_)
{ o.fd_ = -1; }

UdpSocket& UdpSocket::operator=(UdpSocket&& o) noexcept {
    if (this != &o) { if (fd_ >= 0) ::close(fd_); fd_ = o.fd_; o.fd_ = -1; }
    return *this;
}

void UdpSocket::create_sock()
{
    fd_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd_ < 0) throw_err("socket()");
    int reuse = 1;
    ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#ifdef SO_REUSEPORT
    ::setsockopt(fd_, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse));
#endif
}

void UdpSocket::do_bind(uint16_t port)
{
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = INADDR_ANY;
    if (::bind(fd_, (sockaddr*)&a, sizeof(a)) < 0) throw_err("bind()");
}

void UdpSocket::setQos(QosClass qos)
{
    uint8_t tos = qos_to_tos(qos);
    // Не требует root — применяется для исходящих UDP-пакетов
    if (::setsockopt(fd_, IPPROTO_IP, IP_TOS, &tos, sizeof(tos)) == 0)
        current_tos_ = tos;
    // Ошибку не бросаем: QoS опционален, продолжаем работу без него
}

void UdpSocket::send(const std::string& ip, uint16_t port,
                     const PacketHeader& hdr,
                     const uint8_t* payload, size_t plen)
{
    if (plen > MAX_PAYLOAD) throw std::runtime_error("payload too large");
    std::vector<uint8_t> dg(sizeof(PacketHeader) + plen);
    memcpy(dg.data(), &hdr, sizeof(PacketHeader));
    if (plen && payload) memcpy(dg.data() + sizeof(PacketHeader), payload, plen);

    sockaddr_in dst{}; dst.sin_family = AF_INET; dst.sin_port = htons(port);
    if (::inet_pton(AF_INET, ip.c_str(), &dst.sin_addr) != 1)
        throw std::runtime_error("invalid IP: " + ip);
    if (::sendto(fd_, dg.data(), dg.size(), 0, (sockaddr*)&dst, sizeof(dst)) < 0)
        throw_err("sendto()");
}

bool UdpSocket::recv(int timeout_ms, PacketHeader& hdr_out, std::vector<uint8_t>& pout)
{
    if (timeout_ms != 0) {
        pollfd pf{fd_, POLLIN, 0};
        int r = ::poll(&pf, 1, timeout_ms);
        if (r < 0) throw_err("poll()");
        if (r == 0) return false;
    }
    static thread_local std::vector<uint8_t> buf(65535);
    sockaddr_in src{}; socklen_t slen = sizeof(src);
    ssize_t n = ::recvfrom(fd_, buf.data(), buf.size(), 0, (sockaddr*)&src, &slen);
    if (n < 0) throw_err("recvfrom()");
    if (n < (ssize_t)sizeof(PacketHeader)) return false;
    memcpy(&hdr_out, buf.data(), sizeof(PacketHeader));
    if (hdr_out.magic != PACKET_MAGIC) return false;
    size_t plen = hdr_out.length;
    if ((size_t)n < sizeof(PacketHeader) + plen) return false;
    pout.assign(buf.begin() + sizeof(PacketHeader),
                buf.begin() + sizeof(PacketHeader) + plen);
    return true;
}

bool UdpSocket::dataAvailable() const
{
    pollfd pf{fd_, POLLIN, 0};
    return ::poll(&pf, 1, 0) > 0;
}

const char* qos_class_name(QosClass q) {
    switch (q) {
        case QosClass::BestEffort: return "BestEffort(DSCP 0)";
        case QosClass::AF11:       return "AF11(DSCP 10)";
        case QosClass::AF21:       return "AF21(DSCP 18)";
        case QosClass::AF31:       return "AF31(DSCP 26)";
        case QosClass::EF:         return "EF(DSCP 46)";
        case QosClass::CS6:        return "CS6(DSCP 48)";
        case QosClass::CS7:        return "CS7(DSCP 56)";
        default:                   return "Unknown";
    }
}