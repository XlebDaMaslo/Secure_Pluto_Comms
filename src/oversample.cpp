#include "oversample.h"

// Повышение частоты дискретизации (апсемплинг) методом вставки M-1 нулей между исходными отсчетами
DVec oversample(const DVec& my_array, int M) {
    int N = static_cast<int>(my_array.size());
    
    // Создание результирующего массива размера N * M, предварительно заполненного нулями
    DVec oversampled_array(N * M, 0.0);
    
    // Копирование исходных отсчетов на каждую M-ю позицию нового буфера
    for (int i = 0; i < N; ++i) {
        oversampled_array[i * M] = my_array[i];
    }
    
    return oversampled_array;
}