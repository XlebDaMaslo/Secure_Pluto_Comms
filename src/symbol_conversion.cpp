#include "symbol_conversion.h"
#include <algorithm>
#include <cstdint>

// Преобразование текстовой строки в последовательность 4-уровневых PAM-символов (2 бита на символ)
std::vector<int> letters_to_pam(const std::string& text) {
    std::vector<int> symbols_PAM;
    symbols_PAM.reserve(text.size() * 4);

    for (char c : text) {
        uint8_t byte = static_cast<uint8_t>(c);
        // Разбиение байта на 4 пары бит
        for (int shift = 6; shift >= 0; shift -= 2) {
            int bit_val = (byte >> shift) & 0x03;
            // Линейный маппинг 2-битного значения в уровни [-3, -1, 1, 3]
            int pam_val = 2 * bit_val - 3;
            symbols_PAM.push_back(pam_val);
        }
    }
    return symbols_PAM;
}

// Восстановление строки из последовательности 4-уровневых PAM-символов
std::string pam_to_letters(const std::vector<int>& symbols_PAM) {
    std::string text;
    int num_symbols = static_cast<int>(symbols_PAM.size());
    int num_bytes = num_symbols / 4;
    text.reserve(num_bytes);

    for (int i = 0; i < num_bytes; ++i) {
        uint8_t byte = 0;
        for (int j = 0; j < 4; ++j) {
            int pam_val = symbols_PAM[i * 4 + j];
            // Обратное преобразование PAM-уровня в 2 бита
            int bit_val = (pam_val + 3) / 2;
            if (bit_val < 0) bit_val = 0;
            if (bit_val > 3) bit_val = 3;

            byte |= (static_cast<uint8_t>(bit_val) << (6 - 2 * j));
        }
        text.push_back(static_cast<char>(byte));
    }
    return text;
}

// Отображение 4-уровневого PAM на диагональные точки созвездия QAM4_2 (I=Q)
CVec pam_to_qam4_2(const std::vector<int>& symbols_PAM) {
    CVec result(symbols_PAM.size());
    for (size_t i = 0; i < symbols_PAM.size(); ++i) {
        switch (symbols_PAM[i]) {
            case -3: result[i] = Complex(-3.0, -3.0); break;
            case -1: result[i] = Complex(-1.0, -1.0); break;
            case 1:  result[i] = Complex(1.0, 1.0);   break;
            default: result[i] = Complex(3.0, 3.0);   break;
        }
    }
    return result;
}

// Обратное отображение из созвездия QAM4_2 в PAM-уровни
std::vector<int> qam4_2_to_pam(const CVec& symbols_QAM4_2) {
    std::vector<int> result(symbols_QAM4_2.size());
    for (size_t i = 0; i < symbols_QAM4_2.size(); ++i) {
        Complex s = symbols_QAM4_2[i];
        if (s.real() == -3.0 && s.imag() == -3.0)      result[i] = -3;
        else if (s.real() == -1.0 && s.imag() == -1.0)  result[i] = -1;
        else if (s.real() == 1.0 && s.imag() == 1.0)    result[i] = 1;
        else                                              result[i] = 3;
    }
    return result;
}

// Отображение 4-уровневого PAM на созвездие QAM (преобразование в квадратуры I и Q)
CVec pam_to_qam(const std::vector<int>& symbols_PAM) {
    CVec result(symbols_PAM.size());
    for (size_t i = 0; i < symbols_PAM.size(); ++i) {
        switch (symbols_PAM[i]) {
            case -3: result[i] = Complex(-1.0, -1.0); break;
            case -1: result[i] = Complex(-1.0, 1.0);  break;
            case 1:  result[i] = Complex(1.0, -1.0);  break;
            default: result[i] = Complex(1.0, 1.0);   break;
        }
    }
    return result;
}

// Обратное отображение из созвездия QAM в PAM-уровни
std::vector<int> qam_to_pam(const CVec& symbols_QAM) {
    std::vector<int> result(symbols_QAM.size());
    for (size_t i = 0; i < symbols_QAM.size(); ++i) {
        Complex s = symbols_QAM[i];
        if (s.real() == -1.0 && s.imag() == -1.0)      result[i] = -3;
        else if (s.real() == -1.0 && s.imag() == 1.0)   result[i] = -1;
        else if (s.real() == 1.0 && s.imag() == -1.0)   result[i] = 1;
        else                                              result[i] = 3;
    }
    return result;
}