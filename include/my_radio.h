#ifndef MY_RADIO_H
#define MY_RADIO_H

#include <string>
#include <vector>
#include <complex>
#include <queue>
#include <mutex>
#include <thread>
#include <atomic>
#include <condition_variable>

struct iio_context;
struct iio_device;
struct iio_channel;
struct iio_buffer;

class MyRadio {
public:
    MyRadio(const std::string& uri, const std::string& user_name,
            int tx_length = 65536, bool ongoing_transmission = false);
    ~MyRadio();

    // Геттеры конфигурации
    std::string user_name() const { return user_name_; }
    long long rx_lo() const;
    long long tx_lo() const;
    long long sample_rate() const;
    long long rx_rf_bandwidth() const;
    long long tx_rf_bandwidth() const;
    double tx_hardwaregain_chan0() const;
    double rx_hardwaregain_chan0() const;
    std::string gain_control_mode_chan0() const;
    int loopback() const;

    // Сеттеры конфигурации
    void set_rx_lo(long long freq);
    void set_tx_lo(long long freq);
    void set_sample_rate(long long rate);
    void set_rx_rf_bandwidth(long long bw);
    void set_tx_rf_bandwidth(long long bw);
    void set_tx_hardwaregain_chan0(double gain);
    void set_rx_hardwaregain_chan0(double gain);
    void set_gain_control_mode_chan0(const std::string& mode);
    void set_rx_buffer_size(int size);
    void set_tx_length(int size) { tx_length_ = size; }
    void set_loopback(int mode);

    // Работа с выборками (I/Q образцы)
    void transmit_samples(const std::vector<std::complex<double>>& samples);
    std::vector<std::complex<double>> receive_samples();
    void kill_transmission();
    void destroy_tx_buffer();

    std::string repr() const;

    bool is_dummy() const { return is_dummy_; }

private:
    void setup_channels();
    void wr_ch_lli(iio_channel* ch, const char* attr, long long val);
    void wr_ch_str(iio_channel* ch, const char* attr, const char* val);
    long long rd_ch_lli(iio_channel* ch, const char* attr) const;
    std::string rd_ch_str(iio_channel* ch, const char* attr) const;

    std::string uri_;
    std::string user_name_;
    int tx_length_;
    bool ongoing_transmission_;
    int rx_buffer_size_;
    bool tx_cyclic_buffer_;

    // Указатели IIO (могут оставаться null в режиме симуляции)
    iio_context* ctx_;
    iio_device* phy_dev_;
    iio_device* tx_dev_;
    iio_device* rx_dev_;
    iio_channel* tx_chan_i_;
    iio_channel* tx_chan_q_;
    iio_channel* rx_chan_i_;
    iio_channel* rx_chan_q_;
    iio_buffer* tx_buf_;
    iio_buffer* rx_buf_;

    // Параметры для виртуального режима
    bool is_dummy_;
    std::queue<std::vector<std::complex<double>>> dummy_queue_;
    mutable std::mutex dummy_mutex_;

    // Локальное хранилище параметров при работе без SDR
    long long d_rx_lo_;
    long long d_tx_lo_;
    long long d_sample_rate_;
    long long d_rx_bw_;
    long long d_tx_bw_;
    double d_tx_gain_;
    double d_rx_gain_;
    std::string d_gain_mode_;
    int d_loopback_;

    // Фоновый стриминг приемника (Rx) в кольцевой буфер
    void rx_hardware_loop();
    std::thread rx_hw_thread_;
    std::atomic<bool> rx_hw_thread_stop_{false};
    std::mutex rx_ring_mutex_;
    std::condition_variable rx_ring_cv_;

    std::vector<std::complex<double>> rx_ring_buffer_;
    size_t rx_ring_head_ = 0;
    size_t rx_ring_tail_ = 0;
    size_t rx_ring_size_ = 0;
    size_t rx_ring_capacity_ = 0;
};

#endif // MY_RADIO_H