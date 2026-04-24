#pragma once

#include <cstdint>
#include <vector>
#include <string>
#include <stdexcept>

struct SecurityParams {
    uint8_t  key[16];       ///< 128-bit ключ (KUPenc для данных, KRRCenc для RRC)
    uint32_t count;         ///< 32-bit счётчик кадров (COUNT-C / COUNT-I)
    uint8_t  bearer;        ///< 5-bit идентификатор bearer (0..31)
    uint8_t  direction;     ///< 0 = uplink, 1 = downlink
};

void EEA2(const SecurityParams& params,
          const uint8_t*        input,
          uint8_t*              output,
          size_t                length);

std::vector<uint8_t> EEA2(const SecurityParams&         params,
                           const std::vector<uint8_t>&  input);

std::string EEA2(const SecurityParams& params, const std::string& input);


void EIA2(const SecurityParams& params,
          const uint8_t*        message,
          size_t                msg_len,
          uint8_t               mac_out[4]);

uint32_t EIA2(const SecurityParams&        params,
              const std::vector<uint8_t>&  message);

uint32_t EIA2(const SecurityParams& params, const std::string& message);

class SecurityContext {
public:
    enum class Plane { UP, RRC_SRB1, RRC_SRB2 };

    SecurityContext();

    void setUPencKey(const uint8_t key[16]);
    void setRRCencKey(const uint8_t key[16]);
    void setRRCintKey(const uint8_t key[16]);

    /**
     * plane    Плоскость (UP или RRC)
     * count    COUNT для данного PDU
     * bearer   Идентификатор bearer
     * dir      Направление (0=UL, 1=DL)
     * data     Данные
     */
    std::vector<uint8_t> encrypt(Plane plane,
                                  uint32_t count,
                                  uint8_t bearer,
                                  uint8_t dir,
                                  const std::vector<uint8_t>& data);

    std::vector<uint8_t> decrypt(Plane plane,
                                  uint32_t count,
                                  uint8_t bearer,
                                  uint8_t dir,
                                  const std::vector<uint8_t>& data);

    uint32_t computeMAC(uint32_t count,
                         uint8_t bearer,
                         uint8_t dir,
                         const std::vector<uint8_t>& message);

    bool verifyMAC(uint32_t count,
                   uint8_t bearer,
                   uint8_t dir,
                   const std::vector<uint8_t>& message,
                   uint32_t received_mac);

private:
    uint8_t up_enc_key_[16];
    uint8_t rrc_enc_key_[16];
    uint8_t rrc_int_key_[16];
};
