#include "audio_codec.h"

// Конструктор инициализирует базовые параметры кодека (частоту дискретизации и моно-режим)
VoiceCodec::VoiceCodec(int sample_rate) 
    : sample_rate_(sample_rate), channels_(1), encoder_(nullptr), decoder_(nullptr) 
{
    int err;

    // Создание кодировщика Opus с оптимизацией под передачу речи
    encoder_ = opus_encoder_create(sample_rate_, channels_, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK || !encoder_) {
        throw std::runtime_error("Failed to create Opus encoder: " + std::string(opus_strerror(err)));
    }

    // Ограничение битрейта до 12 кбит/с для сужения занимаемой полосы частот в радиоканале
    opus_encoder_ctl(encoder_, OPUS_SET_BITRATE(12000));
    
    // Включение упреждающего восстановления ошибок (FEC) для устойчивости к потерям пакетов
    opus_encoder_ctl(encoder_, OPUS_SET_INBAND_FEC(1));
    
    // Настройка кодировщика на ожидаемый уровень потерь в 10% для адаптации плотности FEC
    opus_encoder_ctl(encoder_, OPUS_SET_PACKET_LOSS_PERC(10));

    // Создание декодера Opus с теми же параметрами частоты дискретизации и канальности
    decoder_ = opus_decoder_create(sample_rate_, channels_, &err);
    if (err != OPUS_OK || !decoder_) {
        opus_encoder_destroy(encoder_);
        throw std::runtime_error("Failed to create Opus decoder: " + std::string(opus_strerror(err)));
    }
}

// Деструктор освобождает ресурсы, выделенные под структуры Opus
VoiceCodec::~VoiceCodec() {
    if (encoder_) opus_encoder_destroy(encoder_);
    if (decoder_) opus_decoder_destroy(decoder_);
}

// Сжатие входного массива PCM-отсчетов (16-бит) в бинарный кадр Opus
std::string VoiceCodec::encode(const std::vector<int16_t>& pcm_samples) {
    // Выделение буфера фиксированного размера (512 байт достаточно для одного сжатого кадра речи)
    std::vector<uint8_t> out_buffer(512);

    // Кодирование отсчетов. Функция возвращает фактический размер сжатых данных в байтах
    int encoded_bytes = opus_encode(
        encoder_, 
        pcm_samples.data(), 
        pcm_samples.size(), // Количество входящих отсчетов (например, 160 отсчетов для 20 мс при 8 кГц)
        out_buffer.data(), 
        out_buffer.size()
    );

    if (encoded_bytes < 0) {
        throw std::runtime_error("Opus encode failed: " + std::string(opus_strerror(encoded_bytes)));
    }

    // Возврат только фактически заполненной части буфера в виде строки
    return std::string(out_buffer.begin(), out_buffer.begin() + encoded_bytes);
}

// Декодирование сжатых данных Opus обратно в PCM-отсчеты
std::vector<int16_t> VoiceCodec::decode(const std::string& encoded_data, int frame_size_samples, bool use_fec) {
    // Резервирование памяти под ожидаемое количество PCM-отсчетов на выходе
    std::vector<int16_t> pcm_out(frame_size_samples * channels_);

    // Если данные отсутствуют (пустая строка), передаются нулевые указатели для запуска PLC (восстановления потерь)
    const uint8_t* data_ptr = encoded_data.empty() ? nullptr : reinterpret_cast<const uint8_t*>(encoded_data.data());
    int data_len = encoded_data.empty() ? 0 : encoded_data.size();

    // Запрос FEC (восстановления из избыточности текущего пакета) возможен только при наличии физического пакета
    int fec_flag = (use_fec && data_ptr != nullptr) ? 1 : 0;

    // Вызов декодера. Заполняет pcm_out и возвращает количество успешно декодированных отсчетов
    int decoded_samples = opus_decode(
        decoder_, 
        data_ptr, 
        data_len, 
        pcm_out.data(), 
        frame_size_samples, 
        fec_flag
    );

    if (decoded_samples < 0) {
        throw std::runtime_error("Opus decode failed: " + std::string(opus_strerror(decoded_samples)));
    }

    // Подгонка размера результирующего вектора под реальное количество декодированных отсчетов
    pcm_out.resize(decoded_samples * channels_);
    return pcm_out;
}