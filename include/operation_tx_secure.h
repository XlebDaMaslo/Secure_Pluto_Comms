#pragma once

#include "my_radio.h"
#include "security.h"
#include <string>

void operation_TX_secure(MyRadio&               my_SDR,
                          SecurityContext&      sec_ctx,
                          const std::string&    plaintext,
                          uint32_t              count,
                          uint8_t               bearer = 1,
                          uint8_t               dir    = 0);

std::string operation_RX_secure(MyRadio&              my_SDR,
                                 SecurityContext&       sec_ctx,
                                 uint32_t              count,
                                 uint8_t               bearer,
                                 uint8_t               dir,
                                 bool&                 mac_valid);