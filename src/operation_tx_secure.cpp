#include "operation_tx_secure.h"
#include "operation_tx.h"
#include "operation_rx.h"
#include "secure_message.h"

#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <iostream>


static std::string bytes_to_hex(const std::vector<uint8_t>& data)
{
    std::ostringstream oss;
    for (uint8_t b : data) {
        oss << std::uppercase << std::hex
            << std::setfill('0') << std::setw(2)
            << static_cast<int>(b);
    }
    return oss.str();
}

static std::vector<uint8_t> hex_to_bytes(const std::string& hex)
{
    if (hex.size() % 2 != 0) {
        throw std::invalid_argument("hex_to_bytes: нечётная длина строки");
    }
    std::vector<uint8_t> result;
    result.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2) {
        std::string byte_str = hex.substr(i, 2);
        result.push_back(static_cast<uint8_t>(std::stoul(byte_str, nullptr, 16)));
    }
    return result;
}

void operation_TX_secure(MyRadio&              my_SDR,
                          SecurityContext&      sec_ctx,
                          const std::string&    plaintext,
                          uint32_t              count,
                          uint8_t               bearer,
                          uint8_t               dir)
{
    // 1. EIA2 + EEA2: создать защищённый PDU
    std::vector<uint8_t> pdu = protect_message(
        sec_ctx, plaintext, count, bearer, dir);

    // 2. Кодировать PDU в hex-строку (передаётся как payload)
    std::string hex_payload = bytes_to_hex(pdu);

    // 3. Передать через SDR
    operation_TX(my_SDR, hex_payload, false, false);
}


std::string operation_RX_secure(MyRadio&              my_SDR,
                                 SecurityContext& sec_ctx,
                                 uint32_t              count,
                                 uint8_t               bearer,
                                 uint8_t               dir,
                                 bool&                 mac_valid)
{
    mac_valid = false;

    std::string hex_payload = operation_RX(my_SDR, false);
    if (hex_payload.empty()) {
        return "";
    }

    // hex → PDU байты
    std::vector<uint8_t> pdu;
    try {
        std::string clean_hex;
        for (char c : hex_payload) {
            if (std::isxdigit(static_cast<unsigned char>(c))) {
                clean_hex += static_cast<char>(std::toupper(c));
            }
        }
        if (clean_hex.size() % 2 != 0) {
            clean_hex.pop_back(); // Обрезать до чётного числа символов
        }
        pdu = hex_to_bytes(clean_hex);
    } catch (const std::exception& e) {
        std::cerr << "[RX_secure] Ошибка декодирования hex: " << e.what() << std::endl;
        return "";
    }

    try {
        return unprotect_message(sec_ctx, pdu, count, bearer, dir, mac_valid);
    } catch (const std::exception& e) {
        std::cerr << "[RX_secure] Ошибка unprotect: " << e.what() << std::endl;
        return "";
    }
}