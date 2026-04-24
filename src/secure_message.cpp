#include "secure_message.h"
#include <cstring>
#include <stdexcept>

std::vector<uint8_t> protect_message(SecurityContext&    ctx,
                                      const std::string&  plain,
                                      uint32_t            count,
                                      uint8_t             bearer,
                                      uint8_t             dir)
{
    std::vector<uint8_t> plainbytes(plain.begin(), plain.end());

    // 1. EIA2: MAC-I от открытого текста
    uint32_t mac_i = ctx.computeMAC(count, bearer, dir, plainbytes);

    // 2. EEA2: зашифровать payload
    std::vector<uint8_t> ciphertext = ctx.encrypt(
        SecurityContext::Plane::UP, count, bearer, dir, plainbytes);

    // 3. Упаковать PDU: MAC-I(4 байта, big-endian) || ciphertext
    std::vector<uint8_t> pdu;
    pdu.reserve(4 + ciphertext.size());
    pdu.push_back(static_cast<uint8_t>((mac_i >> 24) & 0xFF));
    pdu.push_back(static_cast<uint8_t>((mac_i >> 16) & 0xFF));
    pdu.push_back(static_cast<uint8_t>((mac_i >>  8) & 0xFF));
    pdu.push_back(static_cast<uint8_t>( mac_i        & 0xFF));
    pdu.insert(pdu.end(), ciphertext.begin(), ciphertext.end());

    return pdu;
}

std::string unprotect_message(SecurityContext&            ctx,
                               const std::vector<uint8_t>& pdu,
                               uint32_t                    count,
                               uint8_t                     bearer,
                               uint8_t                     dir,
                               bool&                       mac_valid)
{
    mac_valid = false;

    if (pdu.size() < 4) {
        throw std::runtime_error("unprotect_message: PDU слишком короткий");
    }

    // Извлечь MAC-I из первых 4 байт
    uint32_t received_mac = (static_cast<uint32_t>(pdu[0]) << 24)
                           | (static_cast<uint32_t>(pdu[1]) << 16)
                           | (static_cast<uint32_t>(pdu[2]) <<  8)
                           |  static_cast<uint32_t>(pdu[3]);

    // Извлечь ciphertext
    std::vector<uint8_t> ciphertext(pdu.begin() + 4, pdu.end());

    // 1. EEA2: расшифровать
    std::vector<uint8_t> plainbytes = ctx.decrypt(
        SecurityContext::Plane::UP, count, bearer, dir, ciphertext);

    // 2. EIA2: проверить MAC-I от расшифрованного текста
    mac_valid = ctx.verifyMAC(count, bearer, dir, plainbytes, received_mac);

    return std::string(plainbytes.begin(), plainbytes.end());
}