#pragma once

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QVariant>
#include <QString>

// 遥测数据模型：UI 只依赖这个结构体，不关心数据来自 v1 还是 v2 固件
struct Telemetry {
    bool valid = false;

    quint64 ts = 0;

    QVariant temp;      // 无效时保持 invalid，UI 显示 N/A
    QVariant humi;

    int rssi = 0;
    int channel = 0;
    int drops = 0;
    QString ip;
    QString mac;

    quint64 heap = 0;
    quint64 minHeap = 0;
    quint64 uptimeS = 0;
    int flashMB = 0;
    int sketchKB = 0;
    int resetReason = 0;
    QString chip;
    QString sdk;

    int ledR = 0;
    int ledG = 0;
    int ledB = 0;
    int ledBrightness = 0;
    QString ledMode;

    QString dev;        // v1 固件里的 "dev" 字段
};

// ---------- 内部工具：兼容 v1(顶层) 与 v2(嵌套) 两种布局 ----------

// 从嵌套对象 obj 里取 key；取不到则回退到顶层 root 的同名 key
inline QJsonValue pick(const QJsonObject &obj, const QString &key,
                       const QJsonObject &root) {
    if (obj.contains(key) && !obj.value(key).isNull())
        return obj.value(key);
    if (root.contains(key) && !root.value(key).isNull())
        return root.value(key);
    return QJsonValue();
}

// QJsonValue -> QVariant（数字/字符串/布尔），null 或无效返回 invalid QVariant
inline QVariant toVariant(const QJsonValue &v) {
    // 修复点：这里改用 v.isUndefined()
    if (v.isNull() || v.isUndefined()) return QVariant();
    if (v.isDouble()) return QVariant(v.toDouble());
    if (v.isString()) return QVariant(v.toString());
    if (v.isBool())   return QVariant(v.toBool());
    return QVariant();
}

// ---------- 解析入口 ----------

inline Telemetry parseTelemetry(const QByteArray &raw) {
    Telemetry t;

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return t;                       // 解析失败，valid 保持 false

    const QJsonObject o = doc.object();
    t.valid = true;

    // 时间戳：v2 有 ts，v1 没有则留 0
    t.ts = o.value("ts").toVariant().toULongLong();

    // 设备名（v1 顶层字段）
    t.dev = o.value("dev").toString();

    // ===== 环境域：env.temp / env.humi，回退顶层 temp / humi =====
    const QJsonObject env = o.value("env").toObject();
    t.temp = toVariant(pick(env, "temp", o));
    t.humi = toVariant(pick(env, "humi", o));

    // ===== 网络域：net.*，回退顶层 =====
    const QJsonObject net = o.value("net").toObject();
    t.rssi    = pick(net, "rssi", o).toInt();
    t.channel = pick(net, "ch", o).toInt();
    t.drops   = pick(net, "drops", o).toInt();
    t.ip      = pick(net, "ip", o).toString();
    t.mac     = pick(net, "mac", o).toString();

    // ===== 系统域：sys.*，回退顶层 =====
    const QJsonObject sys = o.value("sys").toObject();
    t.heap        = pick(sys, "heap", o).toVariant().toULongLong();
    t.minHeap     = pick(sys, "minHeap", o).toVariant().toULongLong();
    t.uptimeS     = pick(sys, "uptimeS", o).toVariant().toULongLong();
    t.flashMB     = pick(sys, "flashMB", o).toInt();
    t.sketchKB    = pick(sys, "sketchKB", o).toInt();
    t.resetReason = pick(sys, "reset", o).toInt();
    t.chip        = pick(sys, "chip", o).toString();
    t.sdk         = pick(sys, "sdk", o).toString();

    // ===== 执行器域：act.led.* =====
    const QJsonObject act = o.value("act").toObject();
    const QJsonObject led = act.value("led").toObject();
    t.ledR          = pick(led, "r", act).toInt();
    t.ledG          = pick(led, "g", act).toInt();
    t.ledB          = pick(led, "b", act).toInt();
    t.ledBrightness = pick(led, "brightness", act).toInt();
    t.ledMode       = pick(led, "mode", act).toString();

    return t;
}