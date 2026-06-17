#include "frame_generator_rx.h"
#include "barker_generator.h"
#include "symbol_conversion.h"
#include <algorithm>
#include <unordered_map>
#include <cstring>
#include <cstdint>

// Определение структуры бинарного кадра со строгим выравниванием в 1 байт
#pragma pack(push, 1)
struct BinaryFrame {
    uint8_t id;          // Идентификатор (порядковый номер) кадра
    uint8_t payload[80]; // Полезная нагрузка (1-й байт — длина данных, далее — сами данные)
};
#pragma pack(pop)

// Восстановление исходного сообщения из квантованных символов на основе пиков корреляции
std::string frame_generator_RX(const CVec& quantized_symbols,
                                const CVec& correlation_indices,
                                const CVec& correlation_values,
                                int single_frame_length,
                                const std::string& header,
                                const std::string& modulation_type) {
    CVec header_vec = barker_generator(header, modulation_type);
    int header_len = static_cast<int>(header_vec.size());
    int frame_len = single_frame_length;
    std::string mod_type = modulation_type;

    // Ассоциативный массив для хранения фрагментов сообщения, отсортированных по ID кадра
    std::unordered_map<int, std::string> decoded_payloads;
    int max_frame_idx = -1;

    int len_of_index_array = static_cast<int>(correlation_indices.size());

    // Цикл разбора данных по каждому обнаруженному пику корреляции (началу кадра)
    for (int idx = 0; idx < len_of_index_array; ++idx) {
        int index_real = static_cast<int>(correlation_indices[idx].real());
        int index_imag = static_cast<int>(correlation_indices[idx].imag());
        
        // Определение полярности (фазового сдвига на 180 градусов) по знаку пика корреляции
        double value_real = (correlation_values[idx].real() >= 0) ? 1.0 : -1.0;
        double value_imag = (correlation_values[idx].imag() >= 0) ? 1.0 : -1.0;
        if (correlation_values[idx].real() == 0.0) value_real = 0.0;
        if (correlation_values[idx].imag() == 0.0) value_imag = 0.0;

        // Поиск начального индекса данных кадра (сразу за преамбулой Баркера)
        int starting_index_real = index_real + 1;
        int starting_index_imag = index_imag + 1;
        int end_index_real, end_index_imag;

        // Определение конечного индекса кадра
        if (idx != len_of_index_array - 1) {
            int next_index_real = static_cast<int>(correlation_indices[idx + 1].real());
            int next_index_imag = static_cast<int>(correlation_indices[idx + 1].imag());
            end_index_real = next_index_real - header_len + 1;
            end_index_imag = next_index_imag - header_len + 1;
        } else {
            end_index_real = starting_index_real + frame_len - header_len;
            end_index_imag = starting_index_imag + frame_len - header_len;
        }

        // Защита от выхода за границы массива квантованных символов
        int qs_len = static_cast<int>(quantized_symbols.size());
        if (end_index_real > qs_len) end_index_real = qs_len;
        if (end_index_imag > qs_len) end_index_imag = qs_len;
        if (starting_index_real >= qs_len || starting_index_imag >= qs_len) continue;

        int sym_count_real = end_index_real - starting_index_real;
        int sym_count_imag = end_index_imag - starting_index_imag;
        int sym_count = std::min(sym_count_real, sym_count_imag);
        if (sym_count <= 0) continue;

        // Выделение символов текущего кадра и устранение фазовой неопределенности
        CVec symbols(sym_count);
        for (int i = 0; i < sym_count; ++i) {
            double sr = quantized_symbols[starting_index_real + i].real() * value_real;
            double si = quantized_symbols[starting_index_imag + i].imag() * value_imag;
            symbols[i] = Complex(sr, si);
        }

        // Демодуляция комплексных QAM/PAM символов в поток байт
        std::string raw_bytes;
        if (mod_type == "4QAM") {
            raw_bytes = pam_to_letters(qam_to_pam(symbols));
        } else if (mod_type == "QAM4_2") {
            raw_bytes = pam_to_letters(qam4_2_to_pam(symbols));
        } else {
            std::vector<int> pam(sym_count);
            for (int i = 0; i < sym_count; ++i) {
                pam[i] = static_cast<int>(symbols[i].real());
            }
            raw_bytes = pam_to_letters(pam);
        }

        // Интерпретация потока байт как структуры кадра BinaryFrame
        if (raw_bytes.size() >= sizeof(BinaryFrame)) {
            const BinaryFrame* frame = reinterpret_cast<const BinaryFrame*>(raw_bytes.data());
            int frame_idx = frame->id;

            // Чтение реального размера полезной нагрузки из первого байта payload
            int payload_len = static_cast<int>(frame->payload[0]);

            // Защита от переполнения буфера при сильном искажении преамбулы/заголовка
            if (payload_len <= 79) {
                // Извлечение данных (со смещением на 1 байт от начала payload)
                std::string payload(reinterpret_cast<const char*>(frame->payload + 1), payload_len);
                decoded_payloads[frame_idx] = payload;
                if (frame_idx > max_frame_idx) {
                    max_frame_idx = frame_idx;
                }
            }
        }
    }

    // Последовательная сборка сообщения из декодированных фрагментов в правильном порядке
    std::string full_msg;
    for (int i = 0; i <= max_frame_idx; ++i) {
        auto it = decoded_payloads.find(i);
        if (it != decoded_payloads.end()) {
            full_msg += it->second;
        }
    }

    return full_msg;
}