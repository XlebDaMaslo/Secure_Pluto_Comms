#ifndef CRYPTO_UTILS_H
#define CRYPTO_UTILS_H

#include <string>
#include <vector>
#include <cstdint>
#include <atomic>
#include <openssl/evp.h> 

/**
 * Класс для симметричного шифрования данных по алгоритму AES-GCM.
 * Обеспечивает конфиденциальность и проверку целостности (AEAD) передаваемой информации.
 */
class AesGcm128 {
public:
    // Инициализация ключом в HEX-формате (AES-128/192/256)
    explicit AesGcm128(const std::string& key_hex);

    // Шифрование/дешифрование сырых бинарных данных
    std::string encrypt(const std::string& plaintext);
    std::string decrypt(const std::string& ciphertext_raw);

    // Вспомогательные методы: преобразование зашифрованных данных в Base64 для передачи
    std::string encrypt_to_base64(const std::string& plaintext);
    std::string decrypt_from_base64(const std::string& base64_data);

    // Генератор безопасного случайного ключа в HEX-формате
    static std::string generate_key_hex();

private:
    std::vector<uint8_t> key_;              // Симметричный ключ шифрования
    std::vector<uint8_t> salt_;             // Случайная соль (4 байта) для уникальности IV
    std::atomic<uint64_t> iv_counter_;      // Счетчик пакетов (8 байт) для предотвращения атак повторного воспроизведения (Replay attack)

    // Утилиты кодирования и преобразования данных
    static std::string base64_encode(const std::vector<uint8_t>& data);
    static std::vector<uint8_t> base64_decode(const std::string& encoded_string);
    static std::vector<uint8_t> hex_to_bytes(const std::string& hex);
    
    // Внутренний метод выбора EVP-шифра в зависимости от длины ключа
    const EVP_CIPHER* get_evp_cipher() const;
};

#endif // CRYPTO_UTILS_H