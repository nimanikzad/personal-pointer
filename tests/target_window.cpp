#include "kde/PointerSession.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSocketNotifier>
#include <QTextStream>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>
#include <QWindow>

#include <array>
#include <cmath>
#include <optional>
#include <unistd.h>

class Target final : public QWidget
{
public:
    explicit Target(bool probe) : probe_(probe)
    {
        setWindowTitle(QStringLiteral("Personal Pointer Test Target"));
        if (!probe_) return;
        connect(&session_, &PointerSession::statusChanged, this, [this](const QString &status) {
            QTextStream(stdout) << "portal: " << status << Qt::endl;
        });
        connect(&session_, &PointerSession::readyChanged, this, [this](bool ready) {
            if (finished_) return;
            if (ready) QTimer::singleShot(150, this, [this] { cycle(); });
            else finish(3, "Real pointer permission was not granted or revoked.");
        });
        QTimer::singleShot(250, this, [this] { session_.request(); });
        QTimer::singleShot(25000, this, [this] { finish(4, "Live consent or test target not ready within 25 seconds."); });
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(19, 27, 39));
        painter.setPen(Qt::white);
        painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("Test target · %1 clicks · %2 scrolls").arg(clicks_).arg(scrolls_));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (probe_ && (!expected_ || event->button() != Qt::LeftButton)) return;
        ++clicks_;
        const QPoint landed = event->globalPosition().toPoint();
        QTextStream(stdout) << "click " << clicks_ << ' ' << landed.x() << ' ' << landed.y() << Qt::endl;
        if (probe_) {
            const auto delta = landed - *expected_;
            const double error = std::hypot(delta.x(), delta.y());
            twiceError_ = std::max(twiceError_, error);
            expected_.reset();
            if (error > 2) { finish(8, "Click landed more than 2 logical pixels from its controlled target."); return; }
            QTimer::singleShot(65, this, [this] { cycle(); });
        }
        update();
    }

    void wheelEvent(QWheelEvent *event) override
    {
        ++scrolls_;
        QTextStream(stdout) << "scroll " << scrolls_ << ' ' << event->angleDelta().x()
                            << ' ' << event->angleDelta().y() << Qt::endl;
        if (probe_ && scrollPending_ && event->angleDelta().y() != 0) {
            QTextStream(stdout) << "PASS: " << clicks_ << " real clicks, max error "
                                << twiceError_ << " logical pixels, one real scroll." << Qt::endl;
            finish(0, "Live pointer probe complete.");
        }
        update();
    }

private:
    void finish(int code, const char *message)
    {
        if (finished_) return;
        finished_ = true;
        expected_.reset();
        QTextStream(stdout) << message << Qt::endl;
        session_.stop();
        hide();
        QTimer::singleShot(0, qApp, [code] { qApp->exit(code); });
    }

    void cycle()
    {
        if (finished_) return;
        if (!session_.ready() || !screen()) { finish(5, "Pointer session is unavailable."); return; }
        if (!isActiveWindow() || !isFullScreen() || !windowHandle() || !windowHandle()->isExposed()) {
            if (clicks_ > 0) { finish(6, "Test window lost focus."); return; }
            QTimer::singleShot(75, this, [this] { cycle(); });
            return;
        }
        const QRect geometry = screen()->geometry();
        if (!geometry.isValid() || size() != geometry.size() || geometry.width() < 100 || geometry.height() < 100) {
            finish(7, "Test window doesn't cover its recorded output."); return;
        }
        const std::array x{geometry.left() + 30, geometry.center().x(), geometry.right() - 30};
        const std::array y{geometry.top() + 30, geometry.center().y(), geometry.bottom() - 30};
        if (clicks_ == 27) {
            scrollPending_ = true;
            if (!session_.perform(PointerSession::Action::ScrollDown, geometry.center(), geometry))
                finish(9, "Unable to send a real scroll.");
            return;
        }
        expected_ = QPoint(x[clicks_ % 3], y[clicks_ % 9 / 3]);
        if (!session_.perform(PointerSession::Action::Left, *expected_, geometry))
            finish(9, "Unable to send a real click.");
    }

    PointerSession session_;
    std::optional<QPoint> expected_;
    double twiceError_ = 0;
    bool probe_ = false;
    bool finished_ = false;
    bool scrollPending_ = false;
    int clicks_ = 0;
    int scrolls_ = 0;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--hints"))) {
        QWidget window;
        window.setWindowTitle(QStringLiteral("Personal Pointer Hint Fixture"));
        window.resize(790, 470);
        QList<QPushButton *> buttons;
        for (int i = 0; i < 112; ++i) {
            auto *button = new QPushButton(QString::number(i), &window);
            button->setGeometry(15 + i % 14 * 54, 15 + i / 14 * 39, 48, 24);
            buttons.append(button);
        }
        QPushButton disabled(QStringLiteral("disabled"), &window);
        disabled.setGeometry(14, 385, 140, 30);
        disabled.setEnabled(false);
        QPushButton cover(QStringLiteral("cover"), &window);
        cover.setGeometry(buttons.first()->geometry());
        cover.hide();
        QSocketNotifier commands(STDIN_FILENO, QSocketNotifier::Read, &window);
        QObject::connect(&commands, &QSocketNotifier::activated, &window, [&] {
            char command = 0;
            if (read(STDIN_FILENO, &command, 1) != 1 || command == 'q') { app.quit(); return; }
            if (command == 'c') { cover.show(); cover.raise(); }
            if (command == 'u') cover.hide();
            if (command == 'm') buttons.first()->move(300, 375);
            QTextStream(stdout) << command << Qt::endl;
        });
        window.show();
        QTimer::singleShot(180, &window, [] { QTextStream(stdout) << "ready" << Qt::endl; });
        return app.exec();
    }
    const bool probe = app.arguments().contains(QStringLiteral("--probe"));
    app.setApplicationName(QStringLiteral("Personal Pointer Test"));
    Target target(probe);
    target.showFullScreen();
    return app.exec();
}
