#include "my_radio.h"
#include <iio.h>
#include <stdexcept>
#include <sstream>
#include <cstring>
#include <iostream>
#include <cmath>
#include <thread>
#include <chrono>

// Инициализация объекта радиостанции. Поддерживает работу с реальной платой PlutoSDR или эмуляцию.
MyRadio::MyRadio(const std::string& uri, const std::string& user_name,
                 int tx_length, bool ongoing_transmission)
    : uri_("ip:" + uri)
    , user_name_(user_name)
    , tx_length_(tx_length)
    , ongoing_transmission_(ongoing_transmission)
    , rx_buffer_size_(1 << 16)
    , tx_cyclic_buffer_(false)
    , ctx_(nullptr)
    , phy_dev_(nullptr)
    , tx_dev_(nullptr)
    , rx_dev_(nullptr)
    , tx_chan_i_(nullptr)
    , tx_chan_q_(nullptr)
    , rx_chan_i_(nullptr)
    , rx_chan_q_(nullptr)
    , tx_buf_(nullptr)
    , rx_buf_(nullptr)
    , is_dummy_(false)
    // Дефолтные настройки для виртуального (имитационного) режима
    , d_rx_lo_(900000000LL)
    , d_tx_lo_(1000000000LL)
    , d_sample_rate_(2000000LL)
    , d_rx_bw_(2000000LL)
    , d_tx_bw_(2000000LL)
    , d_tx_gain_(0.0)
    , d_rx_gain_(0.0)
    , d_gain_mode_("slow_attack")
    , d_loopback_(0)
{
    // Активация виртуального режима (loopback на одном ПК без SDR железа)
    if (uri == "virtual" || uri == "dummy") {
        is_dummy_ = true;
        std::cout << "[SDR Mode] Инициализирован виртуальный радиоканал (Loopback)." << std::endl;
        return;
    }

    // Создание контекста связи с SDR-устройством по сети через URI
    ctx_ = iio_create_context_from_uri(uri_.c_str());
    if (!ctx_) {
        throw std::runtime_error("Could not create IIO context for URI: " + uri_);
    }

    // Поиск физического приемопередатчика (AD9361) и модулей TX/RX в контексте драйвера
    phy_dev_ = iio_context_find_device(ctx_, "ad9361-phy");
    tx_dev_ = iio_context_find_device(ctx_, "cf-ad9361-dds-core-lpc");
    rx_dev_ = iio_context_find_device(ctx_, "cf-ad9361-lpc");

    if (!phy_dev_ || !tx_dev_ || !rx_dev_) {
        iio_context_destroy(ctx_);
        throw std::runtime_error("Could not find required IIO devices");
    }

    setup_channels();
}

MyRadio::~MyRadio() {
    if (is_dummy_) return;

    // Безопасное завершение фонового потока чтения (чтобы не обращаться к закрываемому IIO контексту)
    if (rx_hw_thread_.joinable()) {
        rx_hw_thread_stop_ = true;
        rx_ring_cv_.notify_all();
        rx_hw_thread_.join();
    }

    // Освобождение буферов и контекста IIO
    if (tx_buf_) {
        iio_buffer_destroy(tx_buf_);
    }
    if (rx_buf_) {
        iio_buffer_destroy(rx_buf_);
    }
    if (ctx_) {
        iio_context_destroy(ctx_);
    }
}

// Настройка и активация квадратурных каналов I и Q для передачи (TX) и приема (RX)
void MyRadio::setup_channels() {
    tx_chan_i_ = iio_device_find_channel(tx_dev_, "voltage0", true);
    tx_chan_q_ = iio_device_find_channel(tx_dev_, "voltage1", true);
    if (tx_chan_i_) iio_channel_enable(tx_chan_i_);
    if (tx_chan_q_) iio_channel_enable(tx_chan_q_);

    rx_chan_i_ = iio_device_find_channel(rx_dev_, "voltage0", false);
    rx_chan_q_ = iio_device_find_channel(rx_dev_, "voltage1", false);
    if (rx_chan_i_) iio_channel_enable(rx_chan_i_);
    if (rx_chan_q_) iio_channel_enable(rx_chan_q_);
}

// Запись целочисленного атрибута в канал IIO
void MyRadio::wr_ch_lli(iio_channel* ch, const char* attr, long long val) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%lld", val);
    int ret = iio_channel_attr_write(ch, attr, buf);
    if (ret < 0) {
        std::cerr << "Warning: failed to write " << attr << " = " << val << std::endl;
    }
}

// Запись строкового атрибута в канал IIO
void MyRadio::wr_ch_str(iio_channel* ch, const char* attr, const char* val) {
    int ret = iio_channel_attr_write(ch, attr, val);
    if (ret < 0) {
        std::cerr << "Warning: failed to write " << attr << " = " << val << std::endl;
    }
}

// Чтение целочисленного атрибута из канала IIO
long long MyRadio::rd_ch_lli(iio_channel* ch, const char* attr) const {
    char buf[64];
    int ret = iio_channel_attr_read(ch, attr, buf, sizeof(buf));
    if (ret < 0) return 0;
    return std::strtoll(buf, nullptr, 10);
}

// Чтение строкового атрибута из канала IIO
std::string MyRadio::rd_ch_str(iio_channel* ch, const char* attr) const {
    char buf[256];
    int ret = iio_channel_attr_read(ch, attr, buf, sizeof(buf));
    if (ret < 0) return "";
    return std::string(buf);
}

// --- Геттеры настроек трансивера ---
long long MyRadio::rx_lo() const {
    if (is_dummy_) return d_rx_lo_;
    iio_channel* ch = iio_device_find_channel(phy_dev_, "altvoltage0", true);
    return rd_ch_lli(ch, "frequency");
}

long long MyRadio::tx_lo() const {
    if (is_dummy_) return d_tx_lo_;
    iio_channel* ch = iio_device_find_channel(phy_dev_, "altvoltage1", true);
    return rd_ch_lli(ch, "frequency");
}

long long MyRadio::sample_rate() const {
    if (is_dummy_) return d_sample_rate_;
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", false);
    return rd_ch_lli(ch, "sampling_frequency");
}

long long MyRadio::rx_rf_bandwidth() const {
    if (is_dummy_) return d_rx_bw_;
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", false);
    return rd_ch_lli(ch, "rf_bandwidth");
}

long long MyRadio::tx_rf_bandwidth() const {
    if (is_dummy_) return d_tx_bw_;
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", true);
    return rd_ch_lli(ch, "rf_bandwidth");
}

double MyRadio::tx_hardwaregain_chan0() const {
    if (is_dummy_) return d_tx_gain_;
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", true);
    char buf[64];
    iio_channel_attr_read(ch, "hardwaregain", buf, sizeof(buf));
    return std::strtod(buf, nullptr);
}

double MyRadio::rx_hardwaregain_chan0() const {
    if (is_dummy_) return d_rx_gain_;
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", false);
    char buf[64];
    iio_channel_attr_read(ch, "hardwaregain", buf, sizeof(buf));
    return std::strtod(buf, nullptr);
}

std::string MyRadio::gain_control_mode_chan0() const {
    if (is_dummy_) return d_gain_mode_;
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", false);
    return rd_ch_str(ch, "gain_control_mode");
}

int MyRadio::loopback() const {
    if (is_dummy_) return d_loopback_;
    char buf[64];
    iio_device_attr_read(phy_dev_, "loopback", buf, sizeof(buf));
    return std::strtol(buf, nullptr, 10);
}

// --- Сеттеры настроек трансивера ---
void MyRadio::set_rx_lo(long long freq) {
    if (is_dummy_) { d_rx_lo_ = freq; return; }
    iio_channel* ch = iio_device_find_channel(phy_dev_, "altvoltage0", true);
    wr_ch_lli(ch, "frequency", freq);
}

void MyRadio::set_tx_lo(long long freq) {
    if (is_dummy_) { d_tx_lo_ = freq; return; }
    iio_channel* ch = iio_device_find_channel(phy_dev_, "altvoltage1", true);
    wr_ch_lli(ch, "frequency", freq);
}

void MyRadio::set_sample_rate(long long rate) {
    if (is_dummy_) { d_sample_rate_ = rate; return; }
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", false);
    wr_ch_lli(ch, "sampling_frequency", rate);
}

void MyRadio::set_rx_rf_bandwidth(long long bw) {
    if (is_dummy_) { d_rx_bw_ = bw; return; }
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", false);
    wr_ch_lli(ch, "rf_bandwidth", bw);
}

void MyRadio::set_tx_rf_bandwidth(long long bw) {
    if (is_dummy_) { d_tx_bw_ = bw; return; }
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", true);
    wr_ch_lli(ch, "rf_bandwidth", bw);
}

void MyRadio::set_tx_hardwaregain_chan0(double gain) {
    if (is_dummy_) { d_tx_gain_ = gain; return; }
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", true);
    char buf[64];
    snprintf(buf, sizeof(buf), "%.6f dB", gain);
    iio_channel_attr_write(ch, "hardwaregain", buf);
}

void MyRadio::set_rx_hardwaregain_chan0(double gain) {
    if (is_dummy_) { d_rx_gain_ = gain; return; }
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", false);
    char buf[64];
    snprintf(buf, sizeof(buf), "%.6f dB", gain);
    iio_channel_attr_write(ch, "hardwaregain", buf);
}

void MyRadio::set_gain_control_mode_chan0(const std::string& mode) {
    if (is_dummy_) { d_gain_mode_ = mode; return; }
    iio_channel* ch = iio_device_find_channel(phy_dev_, "voltage0", false);
    wr_ch_str(ch, "gain_control_mode", mode.c_str());
}

// Изменение длины буфера приемника. Требует перезапуска фонового потока.
void MyRadio::set_rx_buffer_size(int size) {
    rx_buffer_size_ = size;
    if (is_dummy_) return;

    if (rx_hw_thread_.joinable()) {
        rx_hw_thread_stop_ = true;
        rx_ring_cv_.notify_all();
        rx_hw_thread_.join();
    }

    if (rx_buf_) {
        iio_buffer_destroy(rx_buf_);
        rx_buf_ = nullptr;
    }
}

void MyRadio::set_loopback(int mode) {
    if (is_dummy_) { d_loopback_ = mode; return; }
    char buf[64];
    snprintf(buf, sizeof(buf), "%d", mode);
    iio_device_attr_write(phy_dev_, "loopback", buf);
}

void MyRadio::destroy_tx_buffer() {
    if (is_dummy_) {
        ongoing_transmission_ = false;
        return;
    }
    if (tx_buf_) {
        iio_buffer_destroy(tx_buf_);
        tx_buf_ = nullptr;
    }
    ongoing_transmission_ = false;
}

// Запись сформированных комплексных отсчетов в нециклический буфер передатчика
void MyRadio::transmit_samples(const std::vector<std::complex<double>>& samples) {
    // В виртуальном режиме отсчеты переносятся в кольцевую программную очередь
    if (is_dummy_) {
        std::lock_guard<std::mutex> lock(dummy_mutex_);
        while (dummy_queue_.size() > 2) {
            dummy_queue_.pop();
        }
        dummy_queue_.push(samples);
        ongoing_transmission_ = true;
        return;
    }

    int num_samples = static_cast<int>(samples.size());

    // Пересоздание буфера передатчика при несовпадении размеров
    if (!tx_buf_ || tx_length_ != num_samples) {
        if (tx_buf_) {
            iio_buffer_destroy(tx_buf_);
            tx_buf_ = nullptr;
        }

        tx_buf_ = iio_device_create_buffer(tx_dev_, num_samples, false);
        if (!tx_buf_) {
            std::cerr << "Error: Could not create non-cyclic TX buffer" << std::endl;
            return;
        }
        tx_length_ = num_samples;
        tx_cyclic_buffer_ = false;
    }

    // Коэффициент масштабирования вещественных чисел под разрядность ЦАП (12/14 бит)
    const double scale = static_cast<double>(1 << 14);
    char* buf_start = static_cast<char*>(iio_buffer_start(tx_buf_));
    char* buf_end = static_cast<char*>(iio_buffer_end(tx_buf_));

    ptrdiff_t buf_step = iio_buffer_step(tx_buf_);
    char* ptr = buf_start;

    // Конвертация double [-1, 1] в int16_t для ЦАП и побайтовое заполнение буфера IIO
    for (int i = 0; i < num_samples && ptr < buf_end; ++i) {
        int16_t i_val = static_cast<int16_t>(std::round(samples[i].real() * scale));
        int16_t q_val = static_cast<int16_t>(std::round(samples[i].imag() * scale));

        reinterpret_cast<int16_t*>(ptr)[0] = i_val;
        reinterpret_cast<int16_t*>(ptr)[1] = q_val;
        ptr += buf_step;
    }

    // Отправка (выталкивание) заполненного буфера в ЦАП устройства
    iio_buffer_push(tx_buf_);
    ongoing_transmission_ = true;
}

void MyRadio::kill_transmission() {
    destroy_tx_buffer();
}

// Получение отсчетов. При первом вызове запускает высокоприоритетный фоновый поток чтения.
std::vector<std::complex<double>> MyRadio::receive_samples() {
    int num_samples = rx_buffer_size_;
    std::vector<std::complex<double>> result(num_samples, std::complex<double>(0.0, 0.0));

    // Симуляция задержки передачи и считывание из программной петли обратной связи (dummy mode)
    if (is_dummy_) {
        double duration_seconds = static_cast<double>(num_samples) / static_cast<double>(d_sample_rate_);
        int64_t duration_us = static_cast<int64_t>(duration_seconds * 1000000.0);

        if (duration_us > 0) {
            std::this_thread::sleep_for(std::chrono::microseconds(duration_us));
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        std::lock_guard<std::mutex> lock(dummy_mutex_);
        if (!dummy_queue_.empty()) {
            auto transmitted = dummy_queue_.front();
            dummy_queue_.pop();

            const double digital_loop_gain = 8.0;

            size_t size_to_copy = std::min(static_cast<size_t>(num_samples), transmitted.size());
            for (size_t i = 0; i < size_to_copy; ++i) {
                result[i] = transmitted[i] * digital_loop_gain;
            }
        }
        return result;
    }

    // Ленивый (отложенный) старт фонового потока чтения физического буфера АЦП
    if (!rx_hw_thread_.joinable()) {
        rx_ring_capacity_ = rx_buffer_size_ * 10;
        rx_ring_buffer_.resize(rx_ring_capacity_);
        rx_ring_head_ = 0;
        rx_ring_tail_ = 0;
        rx_ring_size_ = 0;

        rx_hw_thread_stop_ = false;
        rx_hw_thread_ = std::thread(&MyRadio::rx_hardware_loop, this);
    }

    // Блокировка и ожидание условной переменной, пока в кольцевом буфере не накопится полная пачка отсчетов
    std::unique_lock<std::mutex> lock(rx_ring_mutex_);
    rx_ring_cv_.wait(lock, [this, num_samples]() {
        return rx_ring_size_ >= static_cast<size_t>(num_samples) || rx_hw_thread_stop_.load();
    });

    if (rx_hw_thread_stop_.load()) {
        return result; 
    }

    // Извлечение затребованной порции отсчетов из кольцевого буфера
    for (int i = 0; i < num_samples; ++i) {
        result[i] = rx_ring_buffer_[rx_ring_tail_];
        rx_ring_tail_ = (rx_ring_tail_ + 1) % rx_ring_capacity_;
    }
    rx_ring_size_ -= num_samples;

    return result;
}

// Высокоприоритетный фоновый рабочий цикл чтения данных из АЦП SDR в ОЗУ
void MyRadio::rx_hardware_loop() {
    int num_samples = rx_buffer_size_;

    if (!rx_buf_) {
        rx_buf_ = iio_device_create_buffer(rx_dev_, num_samples, false);
        if (!rx_buf_) {
            std::cerr << "Error: Could not create RX buffer in background thread" << std::endl;
            return;
        }
    }

    // Нормирующий масштабный коэффициент для приведения int16_t из АЦП к double [-1.0, 1.0]
    const double scale = 1.0 / static_cast<double>(1 << 11);
    std::vector<std::complex<double>> temp_samples(num_samples);

    while (!rx_hw_thread_stop_.load()) {
        // Наполнение аппаратного буфера физическими отсчетами АЦП (блокирующий сетевой вызов драйвера)
        ssize_t nbytes = iio_buffer_refill(rx_buf_);
        if (nbytes < 0) {
            std::cerr << "Error: RX buffer refill failed in background thread" << std::endl;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        char* buf_start = static_cast<char*>(iio_buffer_start(rx_buf_));
        ptrdiff_t buf_step = iio_buffer_step(rx_buf_);
        char* ptr = buf_start;

        // Нормализация и перевод сырых пар байт в комплексные числа
        for (int i = 0; i < num_samples; ++i) {
            int16_t i_val = reinterpret_cast<int16_t*>(ptr)[0];
            int16_t q_val = reinterpret_cast<int16_t*>(ptr)[1];
            temp_samples[i] = std::complex<double>(
                static_cast<double>(i_val) * scale,
                static_cast<double>(q_val) * scale
            );
            ptr += buf_step;
        }

        // Помещение порции данных в общий кольцевой буфер с перезаписью старых при переполнении
        {
            std::lock_guard<std::mutex> lock(rx_ring_mutex_);
            for (int i = 0; i < num_samples; ++i) {
                rx_ring_buffer_[rx_ring_head_] = temp_samples[i];
                rx_ring_head_ = (rx_ring_head_ + 1) % rx_ring_capacity_;
                if (rx_ring_size_ < rx_ring_capacity_) {
                    rx_ring_size_++;
                } else {
                    rx_ring_tail_ = (rx_ring_tail_ + 1) % rx_ring_capacity_;
                }
            }
        }
        rx_ring_cv_.notify_one();
    }
}

// Форматирование системной информации о состоянии SDR трансивера
std::string MyRadio::repr() const {
    std::ostringstream oss;
    oss << "Pluto(uri=\"" << uri_ << "\") object for user \"" << user_name_
        << "\" with following key properties:\n\n";

    oss << "rx_lo:                   " << (rx_lo() / 1000000.0) << "       MHz\n";
    oss << "rx_hardwaregain_chan0    " << rx_hardwaregain_chan0() << "       dB\n";
    oss << "rx_rf_bandwidth:         " << (rx_rf_bandwidth() / 1000000.0) << "       MHz\n";
    oss << "gain_control_mode_chan0: " << gain_control_mode_chan0() << "       AGC Options\n";
    oss << "rx_buffer_size:          " << rx_buffer_size_ << " Samples\n\n";

    oss << "tx_lo:                   " << (tx_lo() / 1000000.0) << "       MHz\n";
    oss << "tx_hardwaregain_chan0:   " << tx_hardwaregain_chan0() << "       dB\n";
    oss << "tx_rf_bandwidth:         " << (tx_rf_bandwidth() / 1000000.0) << "       MHz\n";
    oss << "tx_length                " << tx_length_ << " Samples\n\n";

    oss << "sample_rate:             " << (sample_rate() / 1000000.0) << "       MSPS\n";
    oss << "loopback:                " << loopback() << "\n";

    return oss.str();
}