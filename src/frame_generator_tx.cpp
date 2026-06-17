#include "frame_generator_tx.h"
#include "symbol_conversion.h"
#include "barker_generator.h"
#include <algorithm>
#include <cstring>
#include <cstdint>

// Определение структуры бинарного кадра со строгим выравниванием в 1 байт (аналогично RX)
#pragma pack(push, 1)
struct BinaryFrame {
    uint8_t id;          // Идентификатор (порядковый номер) кадра
    uint8_t payload[80]; // Буфер полезной нагрузки (1-й байт — длина, далее — сами данные)
};
#pragma pack(pop)

// Генерация комплексных символьных кадров для передачи в радиоэфир
TxFrameResult frame_generator_TX(int data_length,
                                  const std::string& text_message,
                                  const std::string& header_type,
                                  const std::string& modulation_type,
                                  bool info) {
    std::string mod_type = modulation_type;
    CVec header = barker_generator(header_type, mod_type);
    int message_length = static_cast<int>(text_message.size());
    
    // Максимальный размер полезных данных в одном кадре (первый байт зарезервирован под реальную длину фрагмента)
    int max_chunk_size = 79;
    
    // Расчет количества кадров, необходимых для передачи всего сообщения
    int number_of_data_frames = (message_length + (max_chunk_size - 1)) / max_chunk_size;
    if (number_of_data_frames == 0) {
        number_of_data_frames = 1;
    }

    CVec symbol_frames;
    // Расчет длины кадра в символах: размер преамбулы + 4 символа на каждый байт кадра BinaryFrame (размер 81 байт)
    int single_frame_length = static_cast<int>(header.size()) + sizeof(BinaryFrame) * 4;

    // Цикл сборки бинарных фреймов и их физической модуляции
    for (int i = 0; i < number_of_data_frames; ++i) {
        BinaryFrame frame;
        frame.id = static_cast<uint8_t>(i);
        std::memset(frame.payload, 0, sizeof(frame.payload));

        int offset = i * max_chunk_size;
        int chunk_len = (offset < message_length) ? std::min(max_chunk_size, message_length - offset) : 0;
        
        // Сохранение реальной длины полезных данных текущего фрагмента в первый байт поля payload
        frame.payload[0] = static_cast<uint8_t>(chunk_len);

        // Копирование фрагмента сообщения со смещением на 1 байт от начала payload
        if (chunk_len > 0) {
            std::memcpy(frame.payload + 1, text_message.data() + offset, chunk_len);
        }

        // Преобразование структуры кадра в сырой бинарный поток байт
        std::string raw_bytes(reinterpret_cast<const char*>(&frame), sizeof(BinaryFrame));

        // Преобразование байт кадра в PAM-символы (4 символа на 1 байт)
        std::vector<int> pam = letters_to_pam(raw_bytes);
        CVec data_symbols;
        
        // Маппинг PAM-последовательности в точки комплексного созвездия (QAM / PAM)
        if (mod_type == "4QAM") {
            data_symbols = pam_to_qam(pam);
        } else if (mod_type == "QAM4_2") {
            data_symbols = pam_to_qam4_2(pam);
        } else {
            data_symbols.resize(pam.size());
            for (size_t j = 0; j < pam.size(); ++j) {
                data_symbols[j] = Complex(static_cast<double>(pam[j]), 0.0);
            }
        }

        // Сборка физического фрейма: запись преамбулы Баркера, затем добавление информационных символов
        symbol_frames.insert(symbol_frames.end(), header.begin(), header.end());
        symbol_frames.insert(symbol_frames.end(), data_symbols.begin(), data_symbols.end());
    }

    return {symbol_frames, single_frame_length, header, sizeof(BinaryFrame)};
}