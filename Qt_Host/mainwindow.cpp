#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QListWidget>
#include <QStackedWidget>
#include <QMetaObject>
#include <QDateTime>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);

    buildUi();

    // ===== 启动 MQTT 工作线程 =====
    m_mqttThread = new QThread(this);
    m_mqttWorker = new MqttWorker();
    m_mqttWorker->moveToThread(m_mqttThread);

    connect(m_mqttWorker, &MqttWorker::messageReceived,
            this, &MainWindow::onTelemetryReceived, Qt::QueuedConnection);
    connect(m_mqttWorker, &MqttWorker::connected,
            this, &MainWindow::onMqttConnected, Qt::QueuedConnection);
    connect(m_mqttWorker, &MqttWorker::disconnected,
            this, &MainWindow::onMqttDisconnected, Qt::QueuedConnection);
    connect(m_mqttWorker, &MqttWorker::logMessage,
            this, &MainWindow::onMqttLog, Qt::QueuedConnection);

    m_mqttThread->start();

    // 连接 Broker（本机 Mosquitto 用 127.0.0.1，公共测试用 broker.emqx.io）
    QMetaObject::invokeMethod(m_mqttWorker, "connectToBroker", Qt::QueuedConnection,
                              Q_ARG(QString, "broker.emqx.io"),
                              Q_ARG(quint16, 1883));

    appendLog("INFO", "MQTT 线程已启动，正在连接 Broker...");
}

MainWindow::~MainWindow() {
    if (m_mqttThread) {
        QMetaObject::invokeMethod(m_mqttWorker, "disconnectFromBroker", Qt::QueuedConnection);
        m_mqttThread->quit();
        m_mqttThread->wait(3000);
        m_mqttThread->deleteLater();
    }
    delete ui;
}

// ================= 界面构建 =================

void MainWindow::buildUi() {
    setWindowTitle("ESP32-S3 环境监测中心");
    resize(1120, 720);

    auto *root = new QHBoxLayout();
    root->setContentsMargins(14, 14, 14, 14);
    root->setSpacing(14);

    auto *nav = new QListWidget(this);
    nav->addItems({"概览", "设备信息", "日志"});
    nav->setFixedWidth(150);
    root->addWidget(nav);

    auto *stack = new QStackedWidget(this);
    root->addWidget(stack, 1);

    // ---------- 概览页 ----------
    auto *page = new QWidget;
    auto *grid = new QGridLayout(page);
    grid->setSpacing(12);

    struct Kpi { CardWidget *card; QLabel *value; Sparkline *spark; };

    // 修复点1：Lambda 表达式修正为 [&](...)
    auto makeKpi = [&](const QString &title, const QColor &c) {
        auto *card = new CardWidget(title, page);
        auto *row = new QHBoxLayout;
        auto *val = new QLabel("--", card);
        val->setObjectName("KpiValue");
        auto *unit = new QLabel(title.contains("温度") ? "℃" :
                                    title.contains("湿度") ? "%" :
                                    title.contains("信号") ? "dBm" : "KB", card);
        unit->setObjectName("KpiUnit");
        row->addWidget(val);
        row->addWidget(unit);
        row->addStretch();
        auto *spark = new Sparkline(card);
        spark->setColor(c);
        card->body()->addLayout(row);
        card->body()->addWidget(spark);
        return Kpi{card, val, spark};
    };

    Kpi kTemp = makeKpi("芯片温度", QColor(0xff, 0x8a, 0x65));
    Kpi kHumi = makeKpi("湿度",     QColor(0x4f, 0xc3, 0xf7));
    Kpi kRssi = makeKpi("信号强度", QColor(0x38, 0xb9, 0x6e));
    Kpi kHeap = makeKpi("空闲堆",   QColor(0xba, 0x68, 0xc8));

    kTempVal = kTemp.value;  kTempSpark = kTemp.spark;
    kHumiVal = kHumi.value;  kHumiSpark = kHumi.spark;
    kRssiVal = kRssi.value;  kRssiSpark = kRssi.spark;
    kHeapVal = kHeap.value;  kHeapSpark = kHeap.spark;

    grid->addWidget(kTemp.card, 0, 0);
    grid->addWidget(kHumi.card, 0, 1);
    grid->addWidget(kRssi.card, 0, 2);
    grid->addWidget(kHeap.card, 0, 3);

    // 健康栏
    auto *health = new CardWidget("设备健康", page);
    auto *hb = new QHBoxLayout;
    gHeap = new Gauge(health);  gHeap->setRange(0, 320);  gHeap->setUnit("KB 空闲堆");
    gRssi = new Gauge(health);  gRssi->setRange(-100, 0); gRssi->setUnit("dBm RSSI");
    m_upTime = new QLabel("运行时长 --", health);
    m_status = new QLabel("● 未连接", health);
    m_status->setStyleSheet("color:#f87171;");
    hb->addWidget(gHeap);
    hb->addWidget(gRssi);
    hb->addStretch();
    hb->addWidget(m_status);
    hb->addWidget(m_upTime);
    health->body()->addLayout(hb);
    grid->addWidget(health, 1, 0, 1, 4);

    // ---------- 设备信息页 ----------
    auto *devPage = new QWidget;
    auto *devLayout = new QVBoxLayout(devPage);
    auto *devCard = new CardWidget("设备详情", devPage);
    auto *form = new QFormLayout;
    m_devIp = new QLabel("--"); m_devMac = new QLabel("--");
    m_devChip = new QLabel("--"); m_devSdk = new QLabel("--");
    m_devFlash = new QLabel("--"); m_devReset = new QLabel("--");
    m_devDrops = new QLabel("--"); m_devUptime = new QLabel("--");
    form->addRow("IP 地址", m_devIp);
    form->addRow("MAC 地址", m_devMac);
    form->addRow("芯片型号", m_devChip);
    form->addRow("SDK 版本", m_devSdk);
    form->addRow("Flash / 固件", m_devFlash);
    form->addRow("复位原因", m_devReset);
    form->addRow("断线次数", m_devDrops);
    form->addRow("运行时长", m_devUptime);
    devCard->body()->addLayout(form);
    devLayout->addWidget(devCard);
    devLayout->addStretch();

    // ---------- 日志页 ----------
    auto *logPage = new QWidget;
    auto *logLayout = new QVBoxLayout(logPage);
    m_logBox = new QPlainTextEdit(logPage);
    m_logBox->setReadOnly(true);
    logLayout->addWidget(m_logBox);

    stack->addWidget(page);
    stack->addWidget(devPage);
    stack->addWidget(logPage);

    connect(nav, &QListWidget::currentRowChanged,
            stack, &QStackedWidget::setCurrentIndex);

    setCentralWidget(new QWidget);
    centralWidget()->setLayout(root);
}

// ================= 数据刷新 =================

void MainWindow::onTelemetryReceived(const QByteArray &payload, const QString &topic) {
    Q_UNUSED(topic);

    Telemetry t = parseTelemetry(payload);
    if (!t.valid) {
        appendLog("ERROR", "JSON 解析失败，已忽略");
        return;
    }

    // 修复点2：Lambda 表达式修正为 [&](...)
    auto setKpi = [&](QLabel *label, Sparkline *spark, const QVariant &v, double scale = 1.0) {
        if (!v.isValid()) {
            label->setText("N/A");
            label->setEnabled(false);
            return;
        }
        label->setEnabled(true);
        label->setText(QString::number(v.toDouble() * scale, 'f', 1));
        spark->push(v.toDouble());
    };

    setKpi(kTempVal, kTempSpark, t.temp);
    setKpi(kHumiVal, kHumiSpark, t.humi);
    setKpi(kRssiVal, kRssiSpark, t.rssi);
    setKpi(kHeapVal, kHeapSpark, t.heap, 1.0 / 1024.0);

    gHeap->setValue(t.heap / 1024.0);
    gRssi->setValue(t.rssi);
    m_upTime->setText(QString("运行时长 %1h%2m")
                          .arg(t.uptimeS / 3600).arg((t.uptimeS % 3600) / 60));

    fillDeviceInfo(t);

    appendLog("INFO", QString("数据更新 温度=%1 湿度=%2 RSSI=%3 堆=%4KB")
                          .arg(t.temp.toString()).arg(t.humi.toString())
                          .arg(t.rssi).arg(t.heap / 1024));
}

void MainWindow::fillDeviceInfo(const Telemetry &t) {
    m_devIp->setText(t.ip.isEmpty() ? "--" : t.ip);
    m_devMac->setText(t.mac.isEmpty() ? "--" : t.mac);
    m_devChip->setText(t.chip.isEmpty() ? "--" : t.chip);
    m_devSdk->setText(t.sdk.isEmpty() ? "--" : t.sdk);
    m_devFlash->setText(QString("%1 MB / %2 KB")
                            .arg(t.flashMB).arg(t.sketchKB));
    m_devReset->setText(QString::number(t.resetReason));
    m_devDrops->setText(QString::number(t.drops));
    m_devUptime->setText(QString("%1h %2m %3s")
                             .arg(t.uptimeS / 3600)
                             .arg((t.uptimeS % 3600) / 60)
                             .arg(t.uptimeS % 60));
}

// ================= MQTT 状态 =================

void MainWindow::onMqttConnected() {
    m_status->setText("● 已连接");
    m_status->setStyleSheet("color:#38b96e;");
    appendLog("INFO", "MQTT 已连接，等待数据...");
}

void MainWindow::onMqttDisconnected() {
    m_status->setText("● 已断开");
    m_status->setStyleSheet("color:#f87171;");
    appendLog("WARN", "MQTT 连接断开");
}

void MainWindow::onMqttLog(const QString &text) {
    appendLog("MQTT", text);
}

// ================= 工具 =================

void MainWindow::appendLog(const QString &level, const QString &msg) {
    if (!m_logBox) return;
    const QString time = QDateTime::currentDateTime().toString("hh:mm:ss");
    m_logBox->appendPlainText(QString("[%1] [%2] %3").arg(time, level, msg));
}