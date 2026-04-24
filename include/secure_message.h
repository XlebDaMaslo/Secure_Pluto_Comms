#pragma once
#include "security.h"
#include <vector>
#include <string>
#include <cstdint>

/**
 * EIA2 для вычисления MAC-I, затем EEA2 для шифрования.
 * 4 байта MAC-I + зашифрованные данные.
 *
 * ctx      SecurityContext с установленными ключами
 * plain    Открытый текст (сообщение)
 * count    COUNT для данного PDU
 * bearer   Идентификатор bearer
 * dir      Направление (0=UL, 1=DL)
 */
std::vector<uint8_t> protect_message(SecurityContext&    ctx,
                                      const std::string&  plain,
                                      uint32_t            count,
                                      uint8_t             bearer = 1,
                                      uint8_t             dir    = 0);

/**
 * Сначала расшифровка EEA2, затем проверка MAC-I (EIA2).
 *
 * ctx         SecurityContext с установленными ключами
 * pdu         Защищённый PDU (MAC-I || ciphertext)
 * count       COUNT для данного PDU (должен совпадать с TX)
 * bearer      Идентификатор bearer
 * dir         Направление
 * mac_valid   Выходной флаг: true если MAC прошёл проверку
 */
std::string unprotect_message(SecurityContext&           ctx,
                               const std::vector<uint8_t>& pdu,
                               uint32_t                   count,
                               uint8_t                    bearer,
                               uint8_t                    dir,
                               bool&                      mac_valid);
