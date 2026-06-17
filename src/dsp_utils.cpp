#include <cmath>
#include <algorithm>
#include <mutex>
#include <unordered_map>

#include "dsp_utils.h"
#include <fftw3.h>

// Глобальные объекты для синхронизации вызовов FFTW и кэширования планов БПФ
static std::mutex g_fftw_mutex;
static std::unordered_map<int, fftw_plan> g_forward_plans;
static std::unordered_map<int, fftw_plan> g_backward_plans;

// Структура для повторного использования буферов памяти внутри потока без переаллокаций
struct ThreadLocalBuffer {
    fftw_complex* in = nullptr;
    fftw_complex* out = nullptr;
    int capacity = 0;

    ~ThreadLocalBuffer() {
        if (in) {
            fftw_free(in);
        }
        if (out) {
            fftw_free(out);
        }
    }

    // Выделение памяти только при запросе размера, превышающего текущую емкость
    void reserve(int N) {
        if (N > capacity) {
            if (in) fftw_free(in);
            if (out) fftw_free(out);

            in = reinterpret_cast<fftw_complex*>(fftw_malloc(sizeof(fftw_complex) * N));
            out = reinterpret_cast<fftw_complex*>(fftw_malloc(sizeof(fftw_complex) * N));
            capacity = N;
        }
    }
};

// Потокобезопасный буфер для исключения взаимных блокировок при вычислениях в TX и RX потоках
static thread_local ThreadLocalBuffer tl_buffer;

// Автоматическое уничтожение всех кэшированных планов FFTW при завершении работы программы
struct FftwPlanDestroyer {
    ~FftwPlanDestroyer() {
        std::lock_guard<std::mutex> lock(g_fftw_mutex);
        for (auto& pair : g_forward_plans) {
            fftw_destroy_plan(pair.second);
        }
        g_forward_plans.clear();
        for (auto& pair : g_backward_plans) {
            fftw_destroy_plan(pair.second);
        }
        g_backward_plans.clear();
    }
};
static FftwPlanDestroyer g_fftw_destroyer;

// Поиск в кэше существующего или создание нового плана БПФ для длины N (операция thread-safe)
static fftw_plan get_fftw_plan(int N, int direction) {
    std::lock_guard<std::mutex> lock(g_fftw_mutex);
    auto& cache = (direction == FFTW_FORWARD) ? g_forward_plans : g_backward_plans;
    
    auto it = cache.find(N);
    if (it != cache.end()) {
        return it->second;
    }

    // Создание временных буферов для фазы планирования
    fftw_complex* dummy_in = reinterpret_cast<fftw_complex*>(fftw_malloc(sizeof(fftw_complex) * N));
    fftw_complex* dummy_out = reinterpret_cast<fftw_complex*>(fftw_malloc(sizeof(fftw_complex) * N));

    // Генерация плана в режиме FFTW_ESTIMATE (без замера скорости, быстрая инициализация)
    fftw_plan plan = fftw_plan_dft_1d(N, dummy_in, dummy_out, direction, FFTW_ESTIMATE);

    fftw_free(dummy_in);
    fftw_free(dummy_out);

    cache[N] = plan;
    return plan;
}

// Прямое быстрое преобразование Фурье (БПФ)
CVec fft(const CVec& x) {
    int N = static_cast<int>(x.size());
    CVec result(N);

    // Подготовка памяти в локальном буфере потока
    tl_buffer.reserve(N);
    fftw_complex* in = tl_buffer.in;
    fftw_complex* out = tl_buffer.out;

    // Копирование комплексных чисел во внутренний формат FFTW
    for (int i = 0; i < N; ++i) {
        in[i][0] = x[i].real();
        in[i][1] = x[i].imag();
    }

    fftw_plan plan = get_fftw_plan(N, FFTW_FORWARD);
    fftw_execute_dft(plan, in, out);

    for (int i = 0; i < N; ++i) {
        result[i] = Complex(out[i][0], out[i][1]);
    }

    return result;
}

// Обратное быстрое преобразование Фурье (ОБПФ)
CVec ifft(const CVec& x) {
    int N = static_cast<int>(x.size());
    CVec result(N);

    tl_buffer.reserve(N);
    fftw_complex* in = tl_buffer.in;
    fftw_complex* out = tl_buffer.out;

    for (int i = 0; i < N; ++i) {
        in[i][0] = x[i].real();
        in[i][1] = x[i].imag();
    }

    fftw_plan plan = get_fftw_plan(N, FFTW_BACKWARD);
    fftw_execute_dft(plan, in, out);

    // Нормализация результатов ОБПФ (деление на N)
    for (int i = 0; i < N; ++i) {
        result[i] = Complex(out[i][0] / N, out[i][1] / N);
    }

    return result;
}

// Округление вверх до ближайшей степени двойки для ускорения БПФ
static int next_power_of_2(int n) {
    int p = 1;
    while (p < n) {
        p <<= 1;
    }
    return p;
}

// Алгоритм быстрого умножения спектров (комплексная свертка через БПФ)
static CVec convolve_fft_internal(const CVec& a, const CVec& b) {
    int na = static_cast<int>(a.size());
    int nb = static_cast<int>(b.size());
    int nc = na + nb - 1;
    
    // Приведение размеров к степени двойки (дополнение нулями)
    int L = next_power_of_2(nc);

    CVec a_pad(L, Complex(0.0, 0.0));
    std::copy(a.begin(), a.end(), a_pad.begin());

    CVec b_pad(L, Complex(0.0, 0.0));
    std::copy(b.begin(), b.end(), b_pad.begin());

    CVec A = fft(a_pad);
    CVec B = fft(b_pad);

    // Поточечное перемножение спектров
    CVec C(L);
    for (int i = 0; i < L; ++i) {
        C[i] = A[i] * B[i];
    }

    CVec c_padded = ifft(C);

    CVec result(nc);
    std::copy(c_padded.begin(), c_padded.begin() + nc, result.begin());
    return result;
}

// Вещественная свертка двух сигналов
DVec convolve(const DVec& a, const DVec& b, ConvMode mode) {
    int na = static_cast<int>(a.size());
    int nb = static_cast<int>(b.size());
    int nc = na + nb - 1;
    DVec result;

    // Выбор оптимального метода вычислений на основе длины массивов:
    // если произведение длин велико, используется БПФ (O(N log N)), иначе — прямой расчет (O(N^2))
    if (na * nb > 4096 && nc > 128) {
        CVec a_c(na);
        for (int i = 0; i < na; ++i) {
            a_c[i] = Complex(a[i], 0.0);
        }

        CVec b_c(nb);
        for (int i = 0; i < nb; ++i) {
            b_c[i] = Complex(b[i], 0.0);
        }

        CVec c_c = convolve_fft_internal(a_c, b_c);

        result.resize(nc);
        for (int i = 0; i < nc; ++i) {
            result[i] = c_c[i].real();
        }
    } else {
        result.assign(nc, 0.0);
        for (int n = 0; n < nc; ++n) {
            double sum = 0.0;
            int k_min = std::max(0, n - nb + 1);
            int k_max = std::min(na - 1, n);
            for (int k = k_min; k <= k_max; ++k) {
                sum += a[k] * b[n - k];
            }
            result[n] = sum;
        }
    }

    // Режим "SAME": усечение результата до длины первого входного вектора по центру
    if (mode == ConvMode::SAME) {
        int start = (nc - na) / 2;
        return DVec(result.begin() + start, result.begin() + start + na);
    }
    return result;
}

// Комплексная свертка двух сигналов (также с выбором метода БПФ / прямой расчет)
CVec convolve_complex(const CVec& a, const CVec& b, ConvMode mode) {
    int na = static_cast<int>(a.size());
    int nb = static_cast<int>(b.size());
    int nc = na + nb - 1;
    CVec result;

    if (na * nb > 4096 && nc > 128) {
        result = convolve_fft_internal(a, b);
    } else {
        result.assign(nc, Complex(0.0, 0.0));
        for (int n = 0; n < nc; ++n) {
            Complex sum(0.0, 0.0);
            int k_min = std::max(0, n - nb + 1);
            int k_max = std::min(na - 1, n);
            for (int k = k_min; k <= k_max; ++k) {
                sum += a[k] * b[n - k];
            }
            result[n] = sum;
        }
    }

    if (mode == ConvMode::SAME) {
        int start = (nc - na) / 2;
        return CVec(result.begin() + start, result.begin() + start + na);
    }
    return result;
}

// Взаимная корреляция двух последовательностей (эквивалентна свертке со вторым развернутым вектором)
DVec correlate(const DVec& a, const DVec& b, ConvMode mode) {
    int nb = static_cast<int>(b.size());
    DVec b_rev(nb);
    for (int i = 0; i < nb; ++i) {
        b_rev[i] = b[nb - 1 - i];
    }
    return convolve(a, b_rev, mode);
}

// Быстрое преобразование вещественного сигнала в комплексный спектр
CVec fft_real(const DVec& x) {
    int N = static_cast<int>(x.size());
    CVec cx(N);
    for (int i = 0; i < N; ++i) {
        cx[i] = Complex(x[i], 0.0);
    }
    return fft(cx);
}

// Циклический сдвиг спектра для переноса нулевой частоты в центр графика (аналог fftshift в MATLAB/NumPy)
CVec fftshift(const CVec& x) {
    int N = static_cast<int>(x.size());
    CVec result(N);
    int half = N / 2;
    for (int i = 0; i < N; ++i) {
        result[i] = x[(i + half) % N];
    }
    return result;
}

// Генерация вектора с линейным шагом на заданном интервале
DVec linspace(double start, double stop, int num, bool endpoint) {
    DVec result(num);
    if (num == 1) {
        result[0] = start;
        return result;
    }
    double step = endpoint ? (stop - start) / (num - 1) : (stop - start) / num;
    for (int i = 0; i < num; ++i) {
        result[i] = start + i * step;
    }
    return result;
}

// Генерация диапазона чисел от start до stop с шагом step
DVec arange(double start, double stop, double step) {
    DVec result;
    for (double v = start; v < stop; v += step) {
        result.push_back(v);
    }
    return result;
}