#include "crypto_utils.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/buffer.h>
#include <openssl/err.h>
#include <cstring>
#include <memory>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

constexpr int GCM_IV_SIZE = 12;   // Стандартный размер вектора инициализации для режима GCM
constexpr int GCM_TAG_SIZE = 16;  // Размер тега аутентификации (проверка целостности)

struct EVP_CIPHER_CTX_Deleter {
    void operator()(EVP_CIPHER_CTX* ctx) const { EVP_CIPHER_CTX_free(ctx); }
};
using EVP_CIPHER_CTX_ptr = std::unique_ptr<EVP_CIPHER_CTX, EVP_CIPHER_CTX_Deleter>;

AesGcm128::AesGcm128(const std::string& key_hex) : iv_counter_(0) {
    key_ = hex_to_bytes(key_hex);
    
    // Проверка соответствия длины ключа стандартам AES (128, 192 или 256 бит)
    if (key_.size() != 16 && key_.size() != 24 && key_.size() != 32) {
        throw std::invalid_argument("AES GCM key must be 16, 24, or 32 bytes (32, 48, or 64 hex characters).");
    }

    // Генерация 4 случайных байт соли для формирования уникального IV в рамках сессии
    salt_.resize(4);
    if (RAND_bytes(salt_.data(), 4) != 1) {
        throw std::runtime_error("Failed to generate random salt");
    }
}

// Выбор конкретного алгоритма шифрования на основе длины ключа
const EVP_CIPHER* AesGcm128::get_evp_cipher() const {
    if (key_.size() == 16) {
        return EVP_aes_128_gcm();
    } else if (key_.size() == 24) {
        return EVP_aes_192_gcm();
    } else if (key_.size() == 32) {
        return EVP_aes_256_gcm();
    }
    throw std::runtime_error("Unsupported key size for AES GCM.");
}

// Шифрование в режиме AES-GCM
std::string AesGcm128::encrypt(const std::string& plaintext) {
    EVP_CIPHER_CTX_ptr ctx(EVP_CIPHER_CTX_new());
    if (!ctx) throw std::runtime_error("Could not create EVP context");

    // Формирование 12-байтного IV: 4 байта соли + 8 байт счетчика пакетов
    std::vector<uint8_t> iv(GCM_IV_SIZE);
    std::memcpy(iv.data(), salt_.data(), 4);

    uint64_t current_count = iv_counter_++;
    for (int i = 0; i < 8; ++i) {
        iv[4 + i] = static_cast<uint8_t>((current_count >> (56 - 8 * i)) & 0xFF);
    }

    std::vector<uint8_t> ciphertext(plaintext.size());
    int len = 0, ciphertext_len = 0;

    // Инициализация контекста шифрования
    EVP_EncryptInit_ex(ctx.get(), get_evp_cipher(), nullptr, nullptr, nullptr);
    EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, GCM_IV_SIZE, nullptr);
    EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, key_.data(), iv.data());

    // Шифрование тела сообщения
    if (!plaintext.empty()) {
        EVP_EncryptUpdate(ctx.get(), ciphertext.data(), &len, 
                          reinterpret_cast<const uint8_t*>(plaintext.data()), plaintext.size());
        ciphertext_len = len;
    }

    EVP_EncryptFinal_ex(ctx.get(), ciphertext.data() + len, &len);
    ciphertext_len += len;

    // Извлечение сгенерированного тега аутентификации
    std::vector<uint8_t> tag(GCM_TAG_SIZE);
    EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, GCM_TAG_SIZE, tag.data());

    // Сборка итогового бинарного кадра: IV (12 байт) + TAG (16 байт) + Шифротекст
    std::vector<uint8_t> final_payload;
    final_payload.reserve(iv.size() + tag.size() + ciphertext_len);
    final_payload.insert(final_payload.end(), iv.begin(), iv.end());
    final_payload.insert(final_payload.end(), tag.begin(), tag.end());
    final_payload.insert(final_payload.end(), ciphertext.begin(), ciphertext.begin() + ciphertext_len);

    return std::string(final_payload.begin(), final_payload.end());
}

// Расшифрование и проверка целостности AES-GCM
std::string AesGcm128::decrypt(const std::string& ciphertext_raw) {
    // Минимальный размер пакета должен включать IV и TAG
    if (ciphertext_raw.size() < GCM_IV_SIZE + GCM_TAG_SIZE) {
        throw std::runtime_error("Encrypted payload is too short.");
    }

    // Разбиение входящего потока байт на компоненты
    const uint8_t* payload_ptr = reinterpret_cast<const uint8_t*>(ciphertext_raw.data());
    std::vector<uint8_t> iv(payload_ptr, payload_ptr + GCM_IV_SIZE);
    std::vector<uint8_t> tag(payload_ptr + GCM_IV_SIZE, payload_ptr + GCM_IV_SIZE + GCM_TAG_SIZE);
    std::vector<uint8_t> ciphertext(payload_ptr + GCM_IV_SIZE + GCM_TAG_SIZE, payload_ptr + ciphertext_raw.size());

    EVP_CIPHER_CTX_ptr ctx(EVP_CIPHER_CTX_new());
    if (!ctx) throw std::runtime_error("Could not create EVP context");

    std::vector<uint8_t> plaintext(ciphertext.size());
    int len = 0, plaintext_len = 0;

    // Инициализация контекста дешифрования
    EVP_DecryptInit_ex(ctx.get(), get_evp_cipher(), nullptr, nullptr, nullptr);
    EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, GCM_IV_SIZE, nullptr);
    EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, key_.data(), iv.data());

    // Расшифрование тела сообщения
    if (!ciphertext.empty()) {
        EVP_DecryptUpdate(ctx.get(), plaintext.data(), &len, ciphertext.data(), ciphertext.size());
        plaintext_len = len;
    }

    // Установка ожидаемого тега аутентификации для проверки целостности данных
    EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, GCM_TAG_SIZE, tag.data());

    // Проверка тега и финализация. Возвращает ошибку, если данные изменены или повреждены
    int ret = EVP_DecryptFinal_ex(ctx.get(), plaintext.data() + len, &len);
    
    if (ret > 0) {
        plaintext_len += len;
        return std::string(plaintext.begin(), plaintext.begin() + plaintext_len);
    } else {
        throw std::runtime_error("AES-GCM Authentication failed!");
    }
}

// Обертка для шифрования с выводом в формате Base64
std::string AesGcm128::encrypt_to_base64(const std::string& plaintext) {
    std::string raw = encrypt(plaintext);
    std::vector<uint8_t> vec(raw.begin(), raw.end());
    return base64_encode(vec);
}

// Обертка для дешифрования из формата Base64
std::string AesGcm128::decrypt_from_base64(const std::string& base64_data) {
    std::vector<uint8_t> vec = base64_decode(base64_data);
    std::string raw(vec.begin(), vec.end());
    return decrypt(raw);
}

// Генерация случайного 16-байтного ключа (для AES-128) в формате HEX-строки
std::string AesGcm128::generate_key_hex() {
    std::vector<uint8_t> key(16);
    RAND_bytes(key.data(), 16);
    
    std::ostringstream oss;
    for (int i = 0; i < 16; ++i) {
        oss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(key[i]);
    }
    return oss.str();
}

// Кодирование бинарных данных в строку Base64 через функции OpenSSL
std::string AesGcm128::base64_encode(const std::vector<uint8_t>& data) {
    EVP_ENCODE_CTX* ctx = EVP_ENCODE_CTX_new();
    int len = 4 * ((data.size() + 2) / 3) + 1;
    std::vector<uint8_t> out(len);
    int out_len = 0, final_len = 0;

    EVP_EncodeInit(ctx);
    EVP_EncodeUpdate(ctx, out.data(), &out_len, data.data(), data.size());
    EVP_EncodeFinal(ctx, out.data() + out_len, &final_len);
    EVP_ENCODE_CTX_free(ctx);

    return std::string(out.begin(), out.begin() + out_len + final_len);
}

// Декодирование строки Base64 в бинарные данные через функции OpenSSL
std::vector<uint8_t> AesGcm128::base64_decode(const std::string& encoded_string) {
    EVP_ENCODE_CTX* ctx = EVP_ENCODE_CTX_new();
    int len = 3 * encoded_string.size() / 4;
    std::vector<uint8_t> out(len);
    int out_len = 0, final_len = 0;

    EVP_DecodeInit(ctx);
    EVP_DecodeUpdate(ctx, out.data(), &out_len, 
                     reinterpret_cast<const uint8_t*>(encoded_string.data()), encoded_string.size());
    EVP_DecodeFinal(ctx, out.data() + out_len, &final_len);
    EVP_ENCODE_CTX_free(ctx);

    out.resize(out_len + final_len);
    return out;
}

// Преобразование строки HEX в массив байт
std::vector<uint8_t> AesGcm128::hex_to_bytes(const std::string& hex) {
    std::vector<uint8_t> bytes;
    for (size_t i = 0; i < hex.length(); i += 2) {
        std::string byteString = hex.substr(i, 2);
        uint8_t byte = static_cast<uint8_t>(strtol(byteString.c_str(), nullptr, 16));
        bytes.push_back(byte);
    }
    return bytes;
}