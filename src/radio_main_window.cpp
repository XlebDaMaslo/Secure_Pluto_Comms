#include "radio_main_window.h"

#include <QDateTime>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

// Конструктор инициализирует контроллер, строит UI и связывает сигналы контроллера с методами окна
RadioMainWindow::RadioMainWindow(QWidget* parent) : QMainWindow(parent) {
    controller_ = new RadioGuiController(this);
    buildUi();

    // Связывание сигналов обновления состояния контроллера с методами GUI
    connect(controller_, &RadioGuiController::connectedChanged, this, &RadioMainWindow::onConnectedChanged);
    connect(controller_, &RadioGuiController::textChatChanged, this, &RadioMainWindow::onTextChatChanged);
    connect(controller_, &RadioGuiController::voiceChanged, this, &RadioMainWindow::onVoiceChanged);
    connect(controller_, &RadioGuiController::chatMessage, this, &RadioMainWindow::appendChatMessage);
    connect(controller_, &RadioGuiController::statusMessage, this, &RadioMainWindow::appendStatus);
    connect(controller_, &RadioGuiController::errorMessage, this, &RadioMainWindow::appendError);
    connect(controller_, &RadioGuiController::localMicLevelChanged, mic_level_, &QProgressBar::setValue);
    connect(controller_, &RadioGuiController::remoteVoiceLevelChanged, peer_level_, &QProgressBar::setValue);

    // Логика нажатия кнопок: переключение режимов работы
    connect(connect_button_, &QPushButton::clicked, this, [this] {
        if (controller_->isConnected()) {
            controller_->disconnectRadio();
        } else {
            controller_->connectRadio(uri_edit_->text(), name_edit_->text(), key_edit_->text());
        }
    });

    connect(text_button_, &QPushButton::clicked, this, [this] {
        if (controller_->isTextChatActive()) controller_->stopTextChat();
        else controller_->startTextChat();
    });

    connect(voice_button_, &QPushButton::clicked, this, [this] {
        if (controller_->isVoiceActive()) controller_->stopVoice();
        else controller_->startVoice();
    });

    connect(send_button_, &QPushButton::clicked, this, &RadioMainWindow::sendCurrentText);
    connect(message_edit_, &QLineEdit::returnPressed, this, &RadioMainWindow::sendCurrentText);

    updateButtons();
}

// Создание и компоновка элементов управления интерфейса
void RadioMainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);

    // Блок ввода параметров подключения
    auto* connection_box = new QGroupBox("Подключение", central);
    auto* form = new QFormLayout(connection_box);

    uri_edit_ = new QLineEdit("192.168.2.1", connection_box);
    name_edit_ = new QLineEdit("Имя", connection_box);
    key_edit_ = new QLineEdit(connection_box);

    form->addRow("Адрес SDR:", uri_edit_);
    form->addRow("Имя:", name_edit_);
    form->addRow("AES ключ:", key_edit_);

    connect_button_ = new QPushButton("Подключить SDR", connection_box);
    form->addRow(connect_button_);
    root->addWidget(connection_box);

    // Блок переключения режимов (Чат/Голос)
    auto* controls = new QHBoxLayout();
    text_button_ = new QPushButton("Начать текстовый чат", central);
    voice_button_ = new QPushButton("Начать голосовой", central);
    controls->addWidget(text_button_);
    controls->addWidget(voice_button_);
    root->addLayout(controls);

    // Индикаторы уровня сигнала (микрофон / удаленный собеседник)
    auto* meters = new QGridLayout();
    mic_level_ = new QProgressBar(central);
    mic_level_->setRange(0, 100);
    peer_level_ = new QProgressBar(central);
    peer_level_->setRange(0, 100);
    meters->addWidget(new QLabel("Громкость микрофона:"), 0, 0);
    meters->addWidget(mic_level_, 0, 1);
    meters->addWidget(new QLabel("Громкость собеседника:"), 1, 0);
    meters->addWidget(peer_level_, 1, 1);
    root->addLayout(meters);

    // Окно лога сообщений и поле ввода текста
    chat_view_ = new QPlainTextEdit(central);
    chat_view_->setReadOnly(true);
    chat_view_->setMinimumHeight(260);
    root->addWidget(chat_view_, 1);

    auto* send_row = new QHBoxLayout();
    message_edit_ = new QLineEdit(central);
    send_button_ = new QPushButton("Отправить", central);
    send_row->addWidget(message_edit_, 1);
    send_row->addWidget(send_button_);
    root->addLayout(send_row);

    status_label_ = new QLabel("Готово", central);
    root->addWidget(status_label_);

    setCentralWidget(central);
    resize(760, 620);
    setWindowTitle("ADALM-PLUTO secure chat GUI");
}

// Обновление доступности и текстовых меток кнопок в зависимости от статуса соединения
void RadioMainWindow::updateButtons() {
    const bool connected = controller_->isConnected();
    const bool text = controller_->isTextChatActive();
    const bool voice = controller_->isVoiceActive();

    connect_button_->setText(connected ? "Отключить SDR" : "Подключить SDR");
    text_button_->setEnabled(connected);
    voice_button_->setEnabled(connected);

    text_button_->setText(text ? "Закончить текстовый чат" : "Начать текстовый чат");
    voice_button_->setText(voice ? "Закончить голосовой" : "Начать голосовой");

    message_edit_->setEnabled(connected && text);
    send_button_->setEnabled(connected && text);

    uri_edit_->setEnabled(!connected);
    name_edit_->setEnabled(!connected);
    key_edit_->setEnabled(!connected);
}

// Слоты обработки сигналов от контроллера
void RadioMainWindow::onConnectedChanged(bool) { updateButtons(); }
void RadioMainWindow::onTextChatChanged(bool) { updateButtons(); }
void RadioMainWindow::onVoiceChanged(bool) { updateButtons(); }

// Добавление записей в лог чата
void RadioMainWindow::appendChatMessage(const QString& author, const QString& text) {
    const QString time = QDateTime::currentDateTime().toString("HH:mm:ss");
    chat_view_->appendPlainText(QString("[%1] %2: %3").arg(time, author, text));
}

void RadioMainWindow::appendStatus(const QString& text) {
    status_label_->setText(text);
    const QString time = QDateTime::currentDateTime().toString("HH:mm:ss");
    chat_view_->appendPlainText(QString("[%1] [INFO] %2").arg(time, text));
}

void RadioMainWindow::appendError(const QString& text) {
    status_label_->setText(text);
    const QString time = QDateTime::currentDateTime().toString("HH:mm:ss");
    chat_view_->appendPlainText(QString("[%1] [ERROR] %2").arg(time, text));
}

// Отправка введенного текста через контроллер
void RadioMainWindow::sendCurrentText() {
    const QString text = message_edit_->text();
    if (text.trimmed().isEmpty()) return;
    controller_->sendTextMessage(text);
    message_edit_->clear();
}