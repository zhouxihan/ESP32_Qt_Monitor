#pragma once

#include <QMainWindow>
#include <QLabel>
#include <QThread>
#include <QPlainTextEdit>

#include "telemetry.h"
#include "widgets.h"
#include "mqttworker.h"

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onTelemetryReceived(const QByteArray &payload, const QString &topic);
    void onMqttConnected();
    void onMqttDisconnected();
    void onMqttLog(const QString &text);

private:
    void buildUi();
    void appendLog(const QString &level, const QString &msg);
    void fillDeviceInfo(const Telemetry &t);

    Ui::MainWindow *ui = nullptr;

    QThread    *m_mqttThread = nullptr;
    MqttWorker *m_mqttWorker = nullptr;

    // KPI 卡
    QLabel *kTempVal = nullptr;  Sparkline *kTempSpark = nullptr;
    QLabel *kHumiVal = nullptr;  Sparkline *kHumiSpark = nullptr;
    QLabel *kRssiVal = nullptr;  Sparkline *kRssiSpark = nullptr;
    QLabel *kHeapVal = nullptr;  Sparkline *kHeapSpark = nullptr;

    // 健康栏
    Gauge *gHeap = nullptr;
    Gauge *gRssi = nullptr;
    QLabel *m_upTime = nullptr;
    QLabel *m_status = nullptr;

    // 设备信息页
    QLabel *m_devIp = nullptr, *m_devMac = nullptr, *m_devChip = nullptr;
    QLabel *m_devSdk = nullptr, *m_devFlash = nullptr, *m_devReset = nullptr;
    QLabel *m_devDrops = nullptr, *m_devUptime = nullptr;

    QPlainTextEdit *m_logBox = nullptr;
};