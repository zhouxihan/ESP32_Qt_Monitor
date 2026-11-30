#include <QApplication>
#include "mainwindow.h"

int main(int argc, char *argv[]) {
    QApplication a(argc, argv);

    a.setStyleSheet(R"(
        QWidget { background:#1b1e24; color:#e5e7ea; font-family:"Microsoft YaHei"; }
        QFrame#Card { background:#23272f; border:1px solid #2e333c; border-radius:12px; }
        QLabel#CardTitle { color:#9aa3af; font-size:12px; }
        QLabel#KpiValue { color:#ffffff; font-size:26px; font-weight:bold; }
        QLabel#KpiUnit { color:#8b93a0; font-size:11px; }
        QPushButton { background:#2f3540; border:1px solid #3a4049; border-radius:8px;
                      padding:8px 14px; }
        QPushButton:hover { background:#39404c; }
        QPushButton:pressed { background:#454d5a; }
        QPlainTextEdit { background:#171a1f; border:1px solid #2e333c; border-radius:8px; }
        QListWidget { background:#20242b; border:none; }
        QListWidget::item { padding:10px 14px; border-radius:8px; }
        QListWidget::item:selected { background:#2f3540; color:#4fc3f7; }
    )");

    MainWindow w;
    w.show();
    return a.exec();
}