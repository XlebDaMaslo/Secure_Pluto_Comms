#include "my_radio.h"
#include "operation_tx.h"
#include "operation_rx.h"

#include "audio_utils.h"
#include "audio_codec.h"
#include "crypto_utils.h"
#include "transport_qos.h"
#include "jitter_buffer.h"

#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <queue>
#include <atomic>
#include <memory>
#include <csignal>
#include <chrono>

static const long long MHZ = 1000000LL;

static const int SAMPLE_RATE = 8000;         // Частота дискретизации аудио
static const int FRAME_SIZE_SAMPLES = 160;   // Длительность кадра в отсчетах (20 мс при 8 кГц)

std::atomic<bool> exit_flag(false);          // Флаг для завершения работы всех фоновых потоков
std::queue<std::string> text_queue;          // Очередь исходящих текстовых сообщений
std::mutex text_mutex;                       // Мьютекс для защиты доступа к текстовой очереди

// ПОТОК ПЕРЕДАЧИ (TX)
static void tx_thread_func(MyRadio& mySDR, const std::string& aes_key) {
    try {
        AudioDevice audio(SAMPLE_RATE, 1, FRAME_SIZE_SAMPLES);
        audio.start_recording();
        
        VoiceCodec codec(SAMPLE_RATE);
        TransportQoS transport;
        AesGcm128 crypto(aes_key); 

        while (!exit_flag.load()) {
            // Чтение PCM данных с микрофона
            auto pcm_data = audio.read_audio(FRAME_SIZE_SAMPLES);
            
            // Сжатие аудио, упаковка в транспортный пакет QoS и шифрование AES-GCM
            std::string encoded_voice = codec.encode(pcm_data);
            std::string voice_pkt = transport.build_packet(PacketType::VOICE, encoded_voice);
            std::string tx_voice_bin = crypto.encrypt(voice_pkt);

            // Передача сформированного кадра через SDR
            operation_TX(mySDR, tx_voice_bin, false, false);

            // Проверка наличия текстовых сообщений для отправки в эфир
            std::string text_msg;
            {
                std::lock_guard<std::mutex> lock(text_mutex);
                if (!text_queue.empty()) {
                    text_msg = text_queue.front();
                    text_queue.pop();
                }
            }

            if (!text_msg.empty()) {
                std::string formatted_msg = mySDR.user_name() + ": " + text_msg;
                std::string text_pkt = transport.build_packet(PacketType::TEXT, formatted_msg);
                std::string tx_text_bin = crypto.encrypt(text_pkt);
                operation_TX(mySDR, tx_text_bin, false, false);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[TX Error] " << e.what() << std::endl;
        exit_flag.store(true);
    }
}

// ПОТОК ПРИЕМА (RX) - ВЫЧИСЛИТЕЛЬНЫЙ DSP-ПОТОК
static void rx_dsp_thread_func(MyRadio& mySDR, JitterBuffer& jitter_buf, const std::string& aes_key) {
    try {
        TransportQoS transport;
        AesGcm128 crypto(aes_key);
        uint64_t decrypt_failures = 0;
        uint64_t parse_failures = 0;

        uint16_t seq_offset = 0;
        uint16_t last_raw_seq = 0;
        bool first_rx = true;

        while (!exit_flag.load()) {
            // Прием и демодуляция сигналов из SDR
            std::string rx_bin = operation_RX(mySDR, false);
            if (rx_bin.empty()) continue;

            // Расшифрование принятых данных
            std::string rx_raw;
            try {
                rx_raw = crypto.decrypt(rx_bin);
            } catch (const std::exception& e) {
                decrypt_failures++;
                std::cerr << "\r[RX DSP Warning] Decryption failed (Total: " << decrypt_failures 
                          << "): " << e.what() << "\n> " << std::flush;
                continue; 
            } catch (...) {
                decrypt_failures++;
                continue;
            }

            // Разбор заголовков транспортного протокола
            try {
                TransportPacket pkt = transport.parse_packet(rx_raw);
                
                if (pkt.type == PacketType::VOICE) {
                    bool restart_detected = false;

                    if (first_rx) {
                        last_raw_seq = pkt.seq_num;
                        first_rx = false;
                        restart_detected = true;
                    } else {
                        // Вычисление разности номеров пакетов для детекции разрыва связи или перезапуска передатчика
                        int16_t jump = static_cast<int16_t>(pkt.seq_num - last_raw_seq);
                        
                        if (jump < -10 || jump > 50) {
                            std::cout << "\r[RX DSP] Peer restart or sync loss detected. Resetting buffer..." << std::endl;
                            restart_detected = true;
                            seq_offset = (last_raw_seq + seq_offset + 1) - pkt.seq_num;
                        }
                    }

                    // Сброс буфера джиттера при обнаружении рассинхронизации
                    if (restart_detected) {
                        jitter_buf.clear(); 
                    }

                    last_raw_seq = pkt.seq_num;
                    pkt.seq_num += seq_offset; 

                    // Помещение аудиопакета в буфер для сглаживания сетевого джиттера
                    jitter_buf.insert(pkt.seq_num, pkt.payload);
                } else if (pkt.type == PacketType::TEXT) {
                    // Вывод принятого текста на экран
                    std::cout << "\ruser " << pkt.payload << "\n> " << std::flush;
                }
            } catch (const std::exception& e) {
                parse_failures++;
                std::cerr << "\r[RX DSP Warning] Transport parsing failed (Total: " << parse_failures 
                          << "): " << e.what() << "\n> " << std::flush;
            } catch (...) {
                parse_failures++;
                std::cerr << "\r[RX DSP Warning] Transport parsing failed due to an unknown exception (Total: " 
                          << parse_failures << ")\n> " << std::flush;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[RX DSP Critical Error] " << e.what() << std::endl;
        exit_flag.store(true);
    }
}

// ПОТОК ПРИЕМА (RX) - АУДИО-ПОТОК ВОСПРОИЗВЕДЕНИЯ (FEC + PLC)
static void rx_audio_playback_thread_func(JitterBuffer& jitter_buf) {
    try {
        AudioDevice audio(SAMPLE_RATE, 1, FRAME_SIZE_SAMPLES);
        audio.start_playback();
        VoiceCodec codec(SAMPLE_RATE);

        uint16_t expected_seq = 0;
        bool first_packet_played = false;
        int silence_frames_count = 0; 

        while (!exit_flag.load()) {
            uint16_t seq = 0;
            std::string payload;
            
            // Извлечение упорядоченного кадра из буфера джиттера
            bool has_packet = jitter_buf.pop(seq, payload);

            if (has_packet) {
                silence_frames_count = 0; 

                if (first_packet_played) {
                    int16_t diff = static_cast<int16_t>(seq - expected_seq);

                    // Ресинхронизация при больших скачках во времени (более 1 секунды)
                    if (diff < -50 || diff > 50) {
                        std::cout << "\r[Audio Sync] Large gap detected (" << diff << " frames). Resyncing to seq " << seq << "\n> " << std::flush;
                        expected_seq = seq;
                        diff = 0;
                    }

                    // Пакет получен вовремя или с опозданием: стандартное декодирование
                    if (diff <= 0) {
                        auto pcm_data = codec.decode(payload, FRAME_SIZE_SAMPLES, false);
                        audio.write_audio(pcm_data);
                        expected_seq = seq + 1;
                    } 
                    // Потерян 1 кадр: применение технологии упреждающего восстановления (Opus FEC)
                    else if (diff == 1) {
                        auto pcm_lost = codec.decode(payload, FRAME_SIZE_SAMPLES, true);
                        audio.write_audio(pcm_lost);
                        
                        auto pcm_curr = codec.decode(payload, FRAME_SIZE_SAMPLES, false);
                        audio.write_audio(pcm_curr);
                        expected_seq = seq + 1;
                    }
                    // Потеряно от 2 до 5 кадров: генерация шума (PLC) для закрытия пропусков и декодирование FEC
                    else if (diff > 1 && diff <= 5) {
                        for (int i = 0; i < diff - 1; ++i) {
                            auto pcm_plc = codec.decode("", FRAME_SIZE_SAMPLES, false);
                            audio.write_audio(pcm_plc);
                        }
                        auto pcm_lost = codec.decode(payload, FRAME_SIZE_SAMPLES, true);
                        audio.write_audio(pcm_lost);
                        
                        auto pcm_curr = codec.decode(payload, FRAME_SIZE_SAMPLES, false);
                        audio.write_audio(pcm_curr);
                        expected_seq = seq + 1;
                    }
                    // Потеряно более 5 кадров: воспроизведение без компенсации во избежание искажений
                    else {
                        auto pcm_data = codec.decode(payload, FRAME_SIZE_SAMPLES, false);
                        audio.write_audio(pcm_data);
                        expected_seq = seq + 1;
                    }
                } else {
                    auto pcm_data = codec.decode(payload, FRAME_SIZE_SAMPLES, false);
                    audio.write_audio(pcm_data);
                    expected_seq = seq + 1;
                    first_packet_played = true;
                }
            } else {
                // Если буфер пуст, воспроизводится маскирующий тихий кадр (PLC) для непрерывности звукового потока
                if (first_packet_played) {
                    auto pcm_plc = codec.decode("", FRAME_SIZE_SAMPLES, false);
                    audio.write_audio(pcm_plc);
                    expected_seq++;
                    silence_frames_count++;

                    // Сброс синхронизации при длительном отсутствии аудиосигнала (более 2 секунд)
                    if (silence_frames_count > 100) {
                        std::cout << "\r[Audio Sync] Long silence. Dropping sync to wait for new stream.\n> " << std::flush;
                        first_packet_played = false;
                        silence_frames_count = 0;
                    }
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[RX Audio Error] " << e.what() << std::endl;
        exit_flag.store(true);
    }
}

// ПОТОК ВВОДА ПОЛЬЗОВАТЕЛЯ (Чат)
static void chat_input_thread() {
    std::string user_input;
    std::cout << "\nЗАЩИЩЕННЫЙ КАНАЛ СВЯЗИ ОТКРЫТ" << std::endl;
    std::cout << "- Голос передается" << std::endl;
    std::cout << "- Для отправки текста напишите сообщение и нажмите Enter" << std::endl;
    std::cout << "- Для выхода введите 'q'\n" << std::endl;

    while (!exit_flag.load()) {
        std::cout << "> " << std::flush;
        if (!std::getline(std::cin, user_input)) break;

        if (user_input.empty()) continue;

        std::string lower = user_input;
        for (auto& c : lower) c = std::tolower(c);
        if (lower == "q" || lower == "quit") {
            exit_flag.store(true);
            break;
        }

        {
            std::lock_guard<std::mutex> lock(text_mutex);
            text_queue.push(user_input);
        }
    }
}



// Запуск всех параллельных потоков приема/передачи
static void start_radio_system(MyRadio& mySDR, const std::string& aes_key) {
    exit_flag.store(false);

    JitterBuffer jitter_buf(4);

    std::thread tx_thread(tx_thread_func, std::ref(mySDR), aes_key);
    std::thread rx_dsp_thread(rx_dsp_thread_func, std::ref(mySDR), std::ref(jitter_buf), aes_key);
    std::thread rx_audio_thread(rx_audio_playback_thread_func, std::ref(jitter_buf));
    
    chat_input_thread();

    if (tx_thread.joinable()) tx_thread.join();
    if (rx_dsp_thread.joinable()) rx_dsp_thread.join();
    if (rx_audio_thread.joinable()) rx_audio_thread.join();
}



static const long long TX_LO_FREQUENCY = 1000LL * MHZ;
static const long long RX_LO_FREQUENCY = 900LL * MHZ;
static const long long SAMPLING_RATE = 2LL * MHZ; 
static const long long BANDWIDTH = 2LL * MHZ;
static const double TX_GAIN = 0.0;
static const std::string RX_GAIN_TYPE = "slow_attack";
static const int TX_SAMPLE_SIZE = (1 << 16);  
static const int RX_SAMPLE_SIZE = (1 << 16);  

// Создание и конфигурация параметров приемопередатчика SDR
static std::unique_ptr<MyRadio> add_radio_menu() {
    std::string ip, name;
    std::cout << "PlutoSDR IP: ";
    std::getline(std::cin, ip);
    std::cout << "Имя пользователя: ";
    std::getline(std::cin, name);

    auto mySDR = std::make_unique<MyRadio>(ip, name);

    mySDR->set_tx_lo(TX_LO_FREQUENCY);
    mySDR->set_rx_lo(RX_LO_FREQUENCY);
    mySDR->set_sample_rate(SAMPLING_RATE);
    mySDR->set_rx_rf_bandwidth(BANDWIDTH);
    mySDR->set_tx_rf_bandwidth(BANDWIDTH);
    mySDR->set_tx_hardwaregain_chan0(TX_GAIN);
    mySDR->set_gain_control_mode_chan0(RX_GAIN_TYPE);
    mySDR->set_rx_buffer_size(RX_SAMPLE_SIZE);
    mySDR->set_tx_length(TX_SAMPLE_SIZE);

    return mySDR;
}

// Главное меню приложения: обработка выбора пользователя
int main(int argc, char* argv[]) {
    std::cout << "  ADALM-PLUTO Secure Chat" << std::endl;
    std::cout << "   " << std::endl;

    std::unique_ptr<MyRadio> mySDR;

    while (true) {
        std::cout << "\n1. Connect SDR" << std::endl;
        std::cout << "2. Start secure chat" << std::endl;
        std::cout << "3. Quit" << std::endl;

        std::string line;
        std::getline(std::cin, line);
        int choice = 0;
        try { choice = std::stoi(line); } catch (...) { continue; }

        switch (choice) {
            case 1:
                try {
                    mySDR = add_radio_menu();
                    std::cout << "[OK] SDR Connected" << std::endl;
                } catch (const std::exception& e) {
                    std::cerr << "[Error] " << e.what() << std::endl;
                }
                break;
            case 2:
                if (mySDR) {
                    std::string aes_key;
                    std::cout << "Enter AES Hex Key (32, 48, or 64 hex chars. Or press Enter to auto-generate): ";
                    std::getline(std::cin, aes_key);

                    if (aes_key.empty()) {
                        aes_key = AesGcm128::generate_key_hex();
                        std::cout << "[INFO] Generated Key (AES-128): " << aes_key << std::endl;
                    }

                    if (aes_key.length() != 32 && aes_key.length() != 48 && aes_key.length() != 64) {
                        std::cerr << "[Error] Key must be exactly 32, 48, or 64 hex characters." << std::endl;
                        break;
                    }

                    start_radio_system(*mySDR, aes_key);
                } else {
                    std::cerr << "[Error] Connect SDR first (Option 1)." << std::endl;
                }
                break;
            case 3:
                std::cout << "Terminating..." << std::endl;
                return 0;
        }
    }
}