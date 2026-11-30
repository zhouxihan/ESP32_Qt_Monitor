#pragma once
#include <QWidget>
#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>
#include <QPainter>
#include <QVector>

// 1. 卡片容器
class CardWidget : public QFrame {
    Q_OBJECT
public:
    explicit CardWidget(const QString &title, QWidget *parent = nullptr) : QFrame(parent) {
        setObjectName("Card");
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(16, 14, 16, 14);
        auto *t = new QLabel(title, this);
        t->setObjectName("CardTitle");
        lay->addWidget(t);
        m_body = new QVBoxLayout();
        lay->addLayout(m_body);
    }
    QVBoxLayout *body() const { return m_body; }
private:
    QVBoxLayout *m_body = nullptr;
};

// 2. 迷你折线（Sparkline）
class Sparkline : public QWidget {
    Q_OBJECT
public:
    explicit Sparkline(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumHeight(46);
    }
    void push(double v) {
        m_data.append(v);
        while (m_data.size() > 60) m_data.removeFirst();
        update();
    }
    void setColor(const QColor &c) { m_color = c; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        if (m_data.size() < 2) return;
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        double mn = *std::min_element(m_data.begin(), m_data.end());
        double mx = *std::max_element(m_data.begin(), m_data.end());
        if (qFuzzyCompare(mx, mn)) mx = mn + 1.0;
        const int n = m_data.size();
        auto pt = [&](int i) {
            double x = i * (width() - 2.0) / (n - 1);
            double y = height() - 3 - (m_data[i] - mn) / (mx - mn) * (height() - 6);
            return QPointF(x + 1, y);
        };
        // 渐变填充
        QPolygonF poly; poly << pt(0) << QPointF(width() - 1, height() - 1) << pt(n - 1);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, QColor(m_color.red(), m_color.green(), m_color.blue(), 70));
        g.setColorAt(1, QColor(m_color.red(), m_color.green(), m_color.blue(), 0));
        p.setPen(Qt::NoPen); p.setBrush(g); p.drawPolygon(poly);
        // 折线
        p.setPen(QPen(m_color, 1.8));
        for (int i = 1; i < n; ++i) p.drawLine(pt(i - 1), pt(i));
    }
private:
    QVector<double> m_data;
    QColor m_color{0x4f, 0xc3, 0xf7};
};

// 3. 环形仪表
class Gauge : public QWidget {
    Q_OBJECT
public:
    explicit Gauge(QWidget *parent = nullptr) : QWidget(parent) { setMinimumSize(120, 120); }
    void setRange(double lo, double hi) { m_lo = lo; m_hi = hi; }
    void setValue(double v) { m_value = v; update(); }
    void setUnit(const QString &u) { m_unit = u; }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        QRectF r(6, 6, width() - 12, height() - 12);
        p.setPen(QPen(QColor(0x3a, 0x3f, 0x4a), 8, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(r, 225 * 16, -270 * 16); // 底环
        double ratio = (m_value - m_lo) / (m_hi - m_lo);
        ratio = qBound(0.0, ratio, 1.0);
        p.setPen(QPen(QColor(0x38, 0xb9, 0x6e), 8, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(r, 225 * 16, int(-270 * 16 * ratio)); // 数值弧
        p.setPen(QColor(0xe5, 0xe7, 0xea));
        QFont f = p.font(); f.setPointSize(15); f.setBold(true); p.setFont(f);
        p.drawText(r, Qt::AlignCenter, QString::number(m_value, 'f', 1));
        QFont f2 = p.font(); f2.setPointSize(8); f2.setBold(false); p.setFont(f2);
        p.drawText(QRectF(r.left(), r.bottom() - 18, r.width(), 16), Qt::AlignCenter, m_unit);
    }
private:
    double m_lo = 0, m_hi = 100, m_value = 0;
    QString m_unit;
};