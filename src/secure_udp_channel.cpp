#include "secure_udp_channel.h"
#include "security.h"
#include <cstring>
#include <iostream>

SecureUdpChannel::SecureUdpChannel(SecurityContext ctx,
                                   uint16_t local_port,
                                   const std::string& remote_ip,
                                   uint16_t remote_port,
                                   uint8_t bearer, uint8_t direction)
    : ctx_(std::move(ctx))
    , local_port_(local_port)
    , remote_ip_(remote_ip)
    , remote_port_(remote_port)
    , bearer_(bearer)
    , direction_(direction)
    , rx_sock_(local_port)
    , sender_(remote_ip, remote_port)
{}

// EIA2 → EEA2
std::pair<PacketHeader, std::vector<uint8_t>>
SecureUdpChannel::do_encrypt(const std::string& pt, uint32_t count, TrafficType type)
{
    std::lock_guard<std::mutex> lk(ctx_mu_);
    const auto* pb = reinterpret_cast<const uint8_t*>(pt.data());
    size_t plen = pt.size();

    // 1. T = EIA2(P, COUNT, BEARER, DIR)  → 4 байта MAC-I
    uint32_t mac_i = ctx_.computeMAC(count, bearer_, direction_, std::vector<uint8_t>(pb, pb + plen));
    std::vector<uint8_t> mac(4);
    mac[0] = (mac_i >> 24) & 0xFF;
    mac[1] = (mac_i >> 16) & 0xFF;
    mac[2] = (mac_i >>  8) & 0xFF;
    mac[3] = (mac_i      ) & 0xFF;

    // 2. P || T
    std::vector<uint8_t> ptblock(plen + mac.size());
    std::copy(pb, pb + plen, ptblock.begin());
    std::copy(mac.begin(), mac.end(), ptblock.begin() + plen);

    // 3. C = EEA2(P || T)
    std::vector<uint8_t> ct = ctx_.encrypt(SecurityContext::Plane::UP, count, bearer_, direction_, ptblock);

    // 4. Заголовок
    PacketHeader hdr{};
    hdr.magic     = PACKET_MAGIC;
    hdr.count     = count;
    hdr.length    = static_cast<uint16_t>(ct.size());
    hdr.bearer    = bearer_;
    hdr.direction = direction_;
    hdr.qos_class = static_cast<uint8_t>(TrafficClassifier::trafficToQos(type));

    return {hdr, ct};
}

bool SecureUdpChannel::send(const std::string& pt, uint32_t count)
{
    PacketHeader tmp{}; tmp.bearer = bearer_;
    tmp.length = static_cast<uint16_t>(pt.size());
    std::vector<uint8_t> dummy;
    TrafficType type = sender_.classify(tmp, dummy);
    return send(pt, type, count);
}

bool SecureUdpChannel::send(const std::string& pt, TrafficType type, uint32_t count)
{
    if (count == 0) count = tx_count_.fetch_add(1);
    try {
        auto [hdr, ct] = do_encrypt(pt, count, type);
        return sender_.sendImmediate(hdr, ct);
    } catch (const std::exception& e) {
        std::cerr << "[SecureUdpChannel::send] " << e.what() << "\n";
        return false;
    }
}

RecvResult SecureUdpChannel::recv(int timeout_ms)
{
    RecvResult res{false, false, "", 0, TrafficType::Background};

    PacketHeader hdr; std::vector<uint8_t> payload;
    if (!rx_sock_.recv(timeout_ms, hdr, payload)) return res;

    res.count = hdr.count;

    // 1. Расшифровать C → P || T
    std::vector<uint8_t> ptblock;
    {
        std::lock_guard<std::mutex> lk(ctx_mu_);
        try {
            ptblock = ctx_.decrypt(SecurityContext::Plane::UP, hdr.count, hdr.bearer, hdr.direction, payload);
        } catch (const std::exception& e) {
            std::cerr << "[SecureUdpChannel::recv] decrypt: " << e.what() << "\n";
            return res;
        }
    }

    // 2. Разделить P и T (последние 4 байта = MAC-I)
    constexpr size_t MAC_LEN = 4;
    if (ptblock.size() < MAC_LEN) return res;

    size_t plen = ptblock.size() - MAC_LEN;
    std::vector<uint8_t> plain(ptblock.begin(), ptblock.begin() + plen);
    std::vector<uint8_t> recv_mac(ptblock.end() - MAC_LEN, ptblock.end());

    // 3. Верифицировать T' = EIA2(P) == T
    bool ok;
    {
        std::lock_guard<std::mutex> lk(ctx_mu_);
        uint32_t recv_mac_u32 = ((uint32_t)recv_mac[0] << 24)
                              | ((uint32_t)recv_mac[1] << 16)
                              | ((uint32_t)recv_mac[2] <<  8)
                                | ((uint32_t)recv_mac[3]);
        ok = ctx_.verifyMAC(hdr.count, hdr.bearer, hdr.direction, plain, recv_mac_u32);
    }

    res.mac_valid = ok;
    if (!ok) {
        std::cerr << "[SecureUdpChannel::recv] EIA2 FAIL (COUNT=" << hdr.count << ") — DROP\n";
        return res;
    }

    res.ok      = true;
    res.message = std::string(plain.begin(), plain.end());
    res.traffic_type = static_cast<TrafficType>(
        hdr.qos_class <= 4 ? hdr.qos_class : 4);

    if (on_recv_) on_recv_(res);
    return res;
}

void SecureUdpChannel::updateSecurityContext(SecurityContext ctx)
{
    std::lock_guard<std::mutex> lk(ctx_mu_);
    ctx_ = std::move(ctx);
    tx_count_.store(1);
    std::cout << "[SecureUdpChannel] Keys updated, COUNT reset\n";
}