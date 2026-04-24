#include "security.h"
#include <openssl/evp.h>
#include <openssl/cmac.h>
#include <openssl/err.h>
#include <openssl/core_names.h>
#include <openssl/params.h>
#include <cstring>
#include <stdexcept>
#include <sstream>


static void throw_openssl_error(const char* context)
{
    char buf[256];
    ERR_error_string_n(ERR_get_error(), buf, sizeof(buf));
    std::ostringstream oss;
    oss << context << ": " << buf;
    throw std::runtime_error(oss.str());
}

/**
 *  Bits [127:96]  COUNT          (32 бит, big-endian)
 *  Bits [95:91]   BEARER         (5 бит)
 *  Bit  [90]      DIRECTION      (1 бит)
 *  Bits [89:64]   0              (26 нулей)
 *  Bits [63:0]    0              (64 нуля — начальное значение счётчика)
 */
static void build_eea2_counter_block(const SecurityParams& p, uint8_t iv[16])
{
    memset(iv, 0, 16);

    // Биты [127:96]: COUNT (big-endian)
    iv[0] = static_cast<uint8_t>((p.count >> 24) & 0xFF);
    iv[1] = static_cast<uint8_t>((p.count >> 16) & 0xFF);
    iv[2] = static_cast<uint8_t>((p.count >>  8) & 0xFF);
    iv[3] = static_cast<uint8_t>( p.count        & 0xFF);

    // Биты [95:91]: BEARER (5 бит, выровнены по старшим битам байта 4)
    // BEARER занимает биты 7..3 байта 4
    iv[4] = static_cast<uint8_t>((p.bearer & 0x1F) << 3);

    // Бит [90]: DIRECTION (бит 2 байта 4)
    iv[4] |= static_cast<uint8_t>((p.direction & 0x01) << 2);

    // Биты [89:64] и биты [63:0]: нули (уже заполнены memset)
}

/**
 *  M[0..31]            = COUNT   (32 бита, big-endian)
 *  M[32..36]           = BEARER  (5 бит)
 *  M[37]               = DIRECTION (1 бит)
 *  M[38..63]           = 0       (26 нулей)
 *  M[64..64+BLENGTH-1] = MESSAGE
 *
 * Mlen = BLENGTH + 64 (в битах)
 */
static std::vector<uint8_t> build_eia2_message(const SecurityParams& p,
                                                const uint8_t*        message,
                                                size_t                msg_len)
{
    // Заголовок: 64 бита = 8 байт
    std::vector<uint8_t> M(8 + msg_len, 0);

    // COUNT (4 байта, big-endian)
    M[0] = static_cast<uint8_t>((p.count >> 24) & 0xFF);
    M[1] = static_cast<uint8_t>((p.count >> 16) & 0xFF);
    M[2] = static_cast<uint8_t>((p.count >>  8) & 0xFF);
    M[3] = static_cast<uint8_t>( p.count        & 0xFF);

    // BEARER[4:0] в битах [39:35] → байт 4, биты 7..3
    M[4] = static_cast<uint8_t>((p.bearer & 0x1F) << 3);

    // DIRECTION в бите [37] → бит 2 байта 4
    M[4] |= static_cast<uint8_t>((p.direction & 0x01) << 2);

    // Биты [38..63] = 0 (байты 4 (младшие биты) и 5..7 уже нулевые)

    // MESSAGE
    if (msg_len > 0 && message != nullptr) {
        memcpy(M.data() + 8, message, msg_len);
    }

    return M;
}

// EEA2 — AES-128-CTR шифрование/дешифрование

void EEA2(const SecurityParams& params,
          const uint8_t*        input,
          uint8_t*              output,
          size_t                length)
{
    if (length == 0) return;

    uint8_t iv[16];
    build_eea2_counter_block(params, iv);

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) throw_openssl_error("EEA2: EVP_CIPHER_CTX_new");

    // Инициализация AES-128-CTR; encrypt и decrypt — одна операция в CTR
    if (EVP_EncryptInit_ex(ctx, EVP_aes_128_ctr(), nullptr,
                           params.key, iv) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        throw_openssl_error("EEA2: EVP_EncryptInit_ex");
    }

    // Отключить padding (CTR — потоковый режим, padding не нужен)
    EVP_CIPHER_CTX_set_padding(ctx, 0);

    int out_len = 0;
    if (EVP_EncryptUpdate(ctx, output, &out_len,
                          input, static_cast<int>(length)) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        throw_openssl_error("EEA2: EVP_EncryptUpdate");
    }

    int final_len = 0;
    if (EVP_EncryptFinal_ex(ctx, output + out_len, &final_len) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        throw_openssl_error("EEA2: EVP_EncryptFinal_ex");
    }

    EVP_CIPHER_CTX_free(ctx);
}

std::vector<uint8_t> EEA2(const SecurityParams&        params,
                           const std::vector<uint8_t>&  input)
{
    std::vector<uint8_t> output(input.size());
    EEA2(params, input.data(), output.data(), input.size());
    return output;
}

std::string EEA2(const SecurityParams& params, const std::string& input)
{
    std::string output(input.size(), '\0');
    EEA2(params,
         reinterpret_cast<const uint8_t*>(input.data()),
         reinterpret_cast<uint8_t*>(&output[0]),
         input.size());
    return output;
}

// EIA2 — AES-128-CMAC вычисление MAC-I

void EIA2(const SecurityParams& params,
          const uint8_t*        message,
          size_t                msg_len,
          uint8_t               mac_out[4])
{
    std::vector<uint8_t> M = build_eia2_message(params, message, msg_len);

    EVP_MAC* mac = EVP_MAC_fetch(nullptr, "CMAC", nullptr);
    if (!mac) throw_openssl_error("EIA2: EVP_MAC_fetch(CMAC)");

    EVP_MAC_CTX* ctx = EVP_MAC_CTX_new(mac);
    if (!ctx) {
        EVP_MAC_free(mac);
        throw_openssl_error("EIA2: EVP_MAC_CTX_new");
    }

    // Параметры: алгоритм CBC (CMAC работает на базе CBC)
    char cipher_name[] = "AES-128-CBC";
    OSSL_PARAM mac_params[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_CIPHER, cipher_name, 0),
        OSSL_PARAM_construct_end()
    };

    if (EVP_MAC_init(ctx, params.key, 16, mac_params) != 1) {
        EVP_MAC_CTX_free(ctx);
        EVP_MAC_free(mac);
        throw_openssl_error("EIA2: EVP_MAC_init");
    }

    if (EVP_MAC_update(ctx, M.data(), M.size()) != 1) {
        EVP_MAC_CTX_free(ctx);
        EVP_MAC_free(mac);
        throw_openssl_error("EIA2: EVP_MAC_update");
    }

    uint8_t full_mac[16];
    size_t  mac_len = sizeof(full_mac);
    if (EVP_MAC_final(ctx, full_mac, &mac_len, sizeof(full_mac)) != 1) {
        EVP_MAC_CTX_free(ctx);
        EVP_MAC_free(mac);
        throw_openssl_error("EIA2: EVP_MAC_final");
    }

    EVP_MAC_CTX_free(ctx);
    EVP_MAC_free(mac);

    // MAC-I = первые 32 бита (4 байта) CMAC-результата (согласно TS 33.401)
    memcpy(mac_out, full_mac, 4);
}

uint32_t EIA2(const SecurityParams&        params,
              const std::vector<uint8_t>&  message)
{
    uint8_t mac[4];
    EIA2(params, message.data(), message.size(), mac);
    return (static_cast<uint32_t>(mac[0]) << 24)
         | (static_cast<uint32_t>(mac[1]) << 16)
         | (static_cast<uint32_t>(mac[2]) <<  8)
         |  static_cast<uint32_t>(mac[3]);
}

uint32_t EIA2(const SecurityParams& params, const std::string& message)
{
    uint8_t mac[4];
    EIA2(params,
         reinterpret_cast<const uint8_t*>(message.data()),
         message.size(),
         mac);
    return (static_cast<uint32_t>(mac[0]) << 24)
         | (static_cast<uint32_t>(mac[1]) << 16)
         | (static_cast<uint32_t>(mac[2]) <<  8)
         |  static_cast<uint32_t>(mac[3]);
}


SecurityContext::SecurityContext()
{
    memset(up_enc_key_,  0, 16);
    memset(rrc_enc_key_, 0, 16);
    memset(rrc_int_key_, 0, 16);
}

void SecurityContext::setUPencKey(const uint8_t key[16])  { memcpy(up_enc_key_,  key, 16); }
void SecurityContext::setRRCencKey(const uint8_t key[16]) { memcpy(rrc_enc_key_, key, 16); }
void SecurityContext::setRRCintKey(const uint8_t key[16]) { memcpy(rrc_int_key_, key, 16); }

std::vector<uint8_t> SecurityContext::encrypt(Plane plane,
                                               uint32_t count,
                                               uint8_t bearer,
                                               uint8_t dir,
                                               const std::vector<uint8_t>& data)
{
    SecurityParams p{};
    memcpy(p.key, (plane == Plane::UP) ? up_enc_key_ : rrc_enc_key_, 16);
    p.count     = count;
    p.bearer    = bearer & 0x1F;
    p.direction = dir & 0x01;
    return EEA2(p, data);
}

std::vector<uint8_t> SecurityContext::decrypt(Plane plane,
                                               uint32_t count,
                                               uint8_t bearer,
                                               uint8_t dir,
                                               const std::vector<uint8_t>& data)
{
    // CTR симметричен — decrypt == encrypt
    return encrypt(plane, count, bearer, dir, data);
}

uint32_t SecurityContext::computeMAC(uint32_t count,
                                      uint8_t bearer,
                                      uint8_t dir,
                                      const std::vector<uint8_t>& message)
{
    SecurityParams p{};
    memcpy(p.key, rrc_int_key_, 16);
    p.count     = count;
    p.bearer    = bearer & 0x1F;
    p.direction = dir & 0x01;
    return EIA2(p, message);
}

bool SecurityContext::verifyMAC(uint32_t count,
                                 uint8_t bearer,
                                 uint8_t dir,
                                 const std::vector<uint8_t>& message,
                                 uint32_t received_mac)
{
    return computeMAC(count, bearer, dir, message) == received_mac;
}