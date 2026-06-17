#include "radio_main_window.h"

#include <QApplication>

// Точка входа для графического приложения (GUI)
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    RadioMainWindow window;
    window.show();
    return app.exec();
}
