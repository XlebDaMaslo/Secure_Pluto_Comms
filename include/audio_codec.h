#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <stdexcept>
#include <opus/opus.h>

// Для сжатия речевого потока
class VoiceCodec {
public:
    // Инициализация кодека с заданной частотой дискретизации (8-48 кГц)
    explicit VoiceCodec(int sample_rate = 8000);
    ~VoiceCodec();

    // Преобразование PCM-отсчетов (16-бит) в сжатый бинарный поток (формат Opus)
    std::string encode(const std::vector<int16_t>& pcm_samples);

    // Восстановление PCM-данных из бинарного потока; опционально использование FEC для восстановления ошибок
    std::vector<int16_t> decode(const std::string& encoded_data, int frame_size_samples, bool use_fec = false);

private:
    OpusEncoder* encoder_; // Указатель на объект кодировщика
    OpusDecoder* decoder_; // Указатель на объект декодера
    int sample_rate_;
    int channels_;         // Количество аудиоканалов
};