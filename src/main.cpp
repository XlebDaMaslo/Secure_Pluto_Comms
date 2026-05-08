// #include "my_radio.h"
// #include "operation_tx.h"
// #include "operation_rx.h"

// #include <iostream>
// #include <string>
// #include <thread>
// #include <mutex>
// #include <condition_variable>
// #include <queue>
// #include <atomic>
// #include <memory>
// #include <cctype>

// // SDR PARAMETERS
// static const long long MHZ = 1000000LL;
// static const long long TX_LO_FREQUENCY = 900LL * MHZ;
// static const long long RX_LO_FREQUENCY = 1000LL * MHZ;
// static const long long SAMPLING_RATE   = 10LL * MHZ;
// static const long long BANDWIDTH       = 10LL * MHZ;
// static const double TX_GAIN            = 0.0;
// static const std::string RX_GAIN_TYPE  = "slow_attack";
// static const int TX_SAMPLE_SIZE        = (1 << 18);  // 2^18 = 262144
// static const int RX_SAMPLE_SIZE        = (1 << 16);  // 2^16 = 65536


// // Функции потоков передачи и приема

// static void transmit_message(const std::string& message, MyRadio& mySDR) {
//     // В C++ предполагается, что operation_TX принимает: 
//     // (MyRadio&, const std::string&, bool plotGraphs, bool info)
//     operation_TX(mySDR, message, false, false);
// }

// static void input_and_transmit(std::queue<std::string>& input_queue,
//                                std::mutex& queue_mutex,
//                                std::condition_variable& queue_cv,
//                                std::atomic<bool>& exit_flag,
//                                MyRadio& mySDR) {
//     while (!exit_flag.load()) {
//         std::string user_input;
//         {
//             std::unique_lock<std::mutex> lock(queue_mutex);
//             if (queue_cv.wait_for(lock, std::chrono::seconds(1),
//                 [&] { return !input_queue.empty() || exit_flag.load(); })) {
                
//                 if (exit_flag.load()) break;
//                 if (input_queue.empty()) continue;
                
//                 user_input = input_queue.front();
//                 input_queue.pop();
//             } else {
//                 continue; // Таймаут, проверка флаг выхода
//             }
//         }

//         if (user_input.empty()) continue;

//         std::string lower = user_input;
//         for (auto& c : lower) c = std::tolower(c);
//         if (lower == "q") {
//             exit_flag.store(true);
//             break;
//         }

//         try {
//             transmit_message(user_input, mySDR);
//         } catch (const std::exception& e) {
//             std::cerr << "TX Error: " << e.what() << std::endl;
//         }
//     }
// }

// static void print_message(std::atomic<bool>& exit_flag, MyRadio& mySDR) {
//     while (!exit_flag.load()) {
//         try {
//             // operation_RX возвращает std::string. Если ничего не принято - пустую строку
//             std::string received = operation_RX(mySDR, false);
//             if (!received.empty()) {
//                 std::cout << "user: " << received << std::endl;
//             }
//         } catch (...) {
//             // Игнорируем ошибки RX, чтобы поток не упал
//         }
//         std::this_thread::sleep_for(std::chrono::seconds(1));
//     }
// }


// // Меню и логика приложения

// static std::unique_ptr<MyRadio> add_radio_menu() {
//     std::cout << "Adding a radio " << std::endl;
    
//     std::string ip;
//     std::cout << "Enter the ip address: ";
//     std::getline(std::cin, ip);
    
//     std::string name;
//     std::cout << "Enter your username: ";
//     std::getline(std::cin, name);

//     auto mySDR = std::make_unique<MyRadio>(ip, name);

//     // Установка жестко заданных параметров
//     mySDR->set_tx_lo(TX_LO_FREQUENCY);
//     mySDR->set_rx_lo(RX_LO_FREQUENCY);
//     mySDR->set_sample_rate(SAMPLING_RATE);
//     mySDR->set_rx_rf_bandwidth(BANDWIDTH);
//     mySDR->set_tx_rf_bandwidth(BANDWIDTH);
//     mySDR->set_tx_hardwaregain_chan0(TX_GAIN);
//     mySDR->set_gain_control_mode_chan0(RX_GAIN_TYPE);
//     mySDR->set_rx_buffer_size(RX_SAMPLE_SIZE);
//     mySDR->set_tx_length(TX_SAMPLE_SIZE);

//     return mySDR;
// }

// static void show_radio_menu(MyRadio& mySDR) {
//     std::cout << "++++++ Radio Parameters ++++++" << std::endl;
//     std::cout << mySDR.repr() << std::endl;
// }

// static void chat(MyRadio& mySDR) {
//     std::queue<std::string> input_queue;
//     std::mutex queue_mutex;
//     std::condition_variable queue_cv;
//     std::atomic<bool> exit_flag(false);

//     std::thread tx_thread(input_and_transmit,
//                           std::ref(input_queue),
//                           std::ref(queue_mutex),
//                           std::ref(queue_cv),
//                           std::ref(exit_flag),
//                           std::ref(mySDR));

//     std::thread rx_thread(print_message,
//                           std::ref(exit_flag),
//                           std::ref(mySDR));

//     try {
//         while (true) {
//             std::string user_input;
//             if (!std::getline(std::cin, user_input)) {
//                 break;
//             }

//             {
//                 std::lock_guard<std::mutex> lock(queue_mutex);
//                 input_queue.push(user_input);
//             }
//             queue_cv.notify_one();

//             std::string lower = user_input;
//             for (auto& c : lower) c = std::tolower(c);
//             if (lower == "q") {
//                 break;
//             }
//         }
//     } catch (...) {
//         // Эквивалент KeyboardInterrupt
//     }

//     // Сигнал на выход для потоков
//     {
//         std::lock_guard<std::mutex> lock(queue_mutex);
//         input_queue.push("q");
//     }
//     queue_cv.notify_one();
//     exit_flag.store(true);

//     if (tx_thread.joinable()) tx_thread.join();
//     if (rx_thread.joinable()) rx_thread.join();
// }

// static void main_menu() {
//     std::unique_ptr<MyRadio> mySDR;

//     while (true) {
//         std::cout << "*** PlutoChat ***" << std::endl;
//         std::cout << "1. Add a radio" << std::endl;
//         std::cout << "2. Show the radio parameters" << std::endl;
//         std::cout << "3. Chat" << std::endl;
//         std::cout << "4. Quit" << std::endl;

//         std::string line;
//         std::getline(std::cin, line);
        
//         int choice = 0;
//         try {
//             choice = std::stoi(line);
//         } catch (...) {
//             continue;
//         }

//         switch (choice) {
//             case 1:
//                 try {
//                     mySDR = add_radio_menu();
//                 } catch (const std::exception& e) {
//                     std::cerr << "Error adding radio: " << e.what() << std::endl;
//                 }
//                 break;
//             case 2:
//                 if (mySDR) show_radio_menu(*mySDR);
//                 else std::cerr << "No radio added yet." << std::endl;
//                 break;
//             case 3:
//                 if (mySDR) chat(*mySDR);
//                 else std::cerr << "No radio added yet." << std::endl;
//                 break;
//             case 4:
//                 std::cout << "Quitting Program..." << std::endl;
//                 return;
//             default:
//                 break;
//         }
//     }
// }

// int main() {
//     std::cout << "Welcome to PlutoChat!" << std::endl;

//     try {
//         main_menu();
//     } catch (...) {
//         std::cout << "\nApplication terminated by user. Goodbye!" << std::endl;
//     }

//     return 0;
// }


#include <QApplication>
#include <QMainWindow>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextEdit>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QThread>
#include <QMessageBox>

#include "my_radio.h"
#include "operation_tx.h"
#include "operation_rx.h"

#include <memory>
#include <thread>
#include <atomic>
#include <string>

// SDR PARAMETERS
static const long long MHZ = 1000000LL;
static const long long TX_LO_FREQUENCY = 900LL * MHZ;
static const long long RX_LO_FREQUENCY = 1000LL * MHZ;
static const long long SAMPLING_RATE   = 10LL * MHZ;
static const long long BANDWIDTH       = 10LL * MHZ;
static const double TX_GAIN            = 0.0;
static const std::string RX_GAIN_TYPE  = "slow_attack";
static const int TX_SAMPLE_SIZE        = (1 << 18);
static const int RX_SAMPLE_SIZE        = (1 << 16);

// RX Thread
class RxThread : public QThread {
    Q_OBJECT
public:
    MyRadio* mySDR;
    std::atomic<bool> exit_flag{false};

    RxThread(MyRadio* sdr, QObject* parent = nullptr) : QThread(parent), mySDR(sdr) {}

    void run() override {
        while (!exit_flag.load()) {
            try {
                std::string received = operation_RX(*mySDR, false);
                if (!received.empty()) {
                    emit messageReceived(QString::fromStdString(received));
                }
            } catch (...) {
                // ошибки RX
            }
            QThread::msleep(1000);
        }
    }

signals:
    void messageReceived(const QString& msg);
};



class PlutoChatWindow : public QMainWindow {
    Q_OBJECT

public:
    PlutoChatWindow(QWidget *parent = nullptr) : QMainWindow(parent), rxThread(nullptr) {
        setWindowTitle("PlutoSDR Chat");
        resize(500, 600);

        QWidget *centralWidget = new QWidget(this);
        setCentralWidget(centralWidget);
        QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);

        QHBoxLayout *connLayout = new QHBoxLayout();
        ipInput = new QLineEdit("192.168.2.1");
        nameInput = new QLineEdit("usr1");
        connectBtn = new QPushButton("Connect");
        
        connLayout->addWidget(new QLabel("IP:"));
        connLayout->addWidget(ipInput);
        connLayout->addWidget(new QLabel("Name:"));
        connLayout->addWidget(nameInput);
        connLayout->addWidget(connectBtn);
        mainLayout->addLayout(connLayout);

        chatHistory = new QTextEdit();
        chatHistory->setReadOnly(true);
        mainLayout->addWidget(chatHistory);

        QHBoxLayout *msgLayout = new QHBoxLayout();
        messageInput = new QLineEdit();
        messageInput->setEnabled(false); // Выключено до подключения
        sendBtn = new QPushButton("Send");
        sendBtn->setEnabled(false);
        
        msgLayout->addWidget(messageInput);
        msgLayout->addWidget(sendBtn);
        mainLayout->addLayout(msgLayout);

        connect(connectBtn, &QPushButton::clicked, this, &PlutoChatWindow::connectRadio);
        connect(sendBtn, &QPushButton::clicked, this, &PlutoChatWindow::sendMessage);
        connect(messageInput, &QLineEdit::returnPressed, this, &PlutoChatWindow::sendMessage); // Отправка по Enter
    }

    ~PlutoChatWindow() {
        if (rxThread) {
            rxThread->exit_flag.store(true);
            rxThread->wait();
            delete rxThread;
        }
    }

private slots:
    void connectRadio() {
        std::string ip = ipInput->text().toStdString();
        std::string userName = nameInput->text().toStdString();

        try {
            chatHistory->append("<i>Connecting to " + QString::fromStdString(ip) + "...</i>");
            QApplication::processEvents();

            mySDR = std::make_unique<MyRadio>(ip, userName);
            mySDR->set_tx_lo(TX_LO_FREQUENCY);
            mySDR->set_rx_lo(RX_LO_FREQUENCY);
            mySDR->set_sample_rate(SAMPLING_RATE);
            mySDR->set_rx_rf_bandwidth(BANDWIDTH);
            mySDR->set_tx_rf_bandwidth(BANDWIDTH);
            mySDR->set_tx_hardwaregain_chan0(TX_GAIN);
            mySDR->set_gain_control_mode_chan0(RX_GAIN_TYPE);
            mySDR->set_rx_buffer_size(RX_SAMPLE_SIZE);
            mySDR->set_tx_length(TX_SAMPLE_SIZE);

            // RX
            rxThread = new RxThread(mySDR.get(), this);
            connect(rxThread, &RxThread::messageReceived, this, &PlutoChatWindow::appendMessage);
            rxThread->start();

            // Блокировка настройки
            connectBtn->setEnabled(false);
            ipInput->setEnabled(false);
            nameInput->setEnabled(false);
            messageInput->setEnabled(true);
            sendBtn->setEnabled(true);
            messageInput->setFocus();
            
            chatHistory->append("<font color='green'><b>Connected successfully!</b></font><br>");

        } catch (const std::exception& e) {
            QMessageBox::critical(this, "Error", QString("Failed to connect:\n") + e.what());
            chatHistory->append("<font color='red'>Connection failed.</font>");
        }
    }

    void sendMessage() {
        QString text = messageInput->text();
        if (text.trimmed().isEmpty()) return;

        chatHistory->append("<b>You:</b> " + text);
        messageInput->clear();

        std::string msgStr = text.toStdString();
        MyRadio* sdrPtr = mySDR.get();

        std::thread([sdrPtr, msgStr]() {
            try {
                operation_TX(*sdrPtr, msgStr, false, false);
            } catch(const std::exception& e) {
                // ошибка
            }
        }).detach();
    }

    void appendMessage(const QString& msg) {
        // получение сообщений из потока RX
        chatHistory->append("<font color='blue'><b>user:</b></font> " + msg);
    }

private:
    QLineEdit *ipInput;
    QLineEdit *nameInput;
    QPushButton *connectBtn;

    QTextEdit *chatHistory;
    QLineEdit *messageInput;
    QPushButton *sendBtn;

    std::unique_ptr<MyRadio> mySDR;
    RxThread *rxThread;
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    PlutoChatWindow window;
    window.show();
    return app.exec();
}

#include "main.moc"