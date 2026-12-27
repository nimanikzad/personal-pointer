#include "Controller.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QTextStream>
#include <QTimer>

#include <algorithm>

class LiveOverlayTest final : public QLabel
{
public:
    LiveOverlayTest() : QLabel(QStringLiteral("Personal Pointer · controlled input target")), controller_(false)
    {
        setAlignment(Qt::AlignCenter);
        button_.setAccessibleName(QStringLiteral("Controlled send button"));
        button_.setFocusPolicy(Qt::NoFocus);
        button_.setMouseTracking(true);
        button_.setStyleSheet(QStringLiteral("QPushButton { border: 0; border-radius: 4px; background: #1d7568; color: white; }"));
        button_.installEventFilter(this);
        connect(&button_, &QPushButton::clicked, this, [this] {
            if (phase_ == AwaitingFreeClick) {
                QTextStream(stdout) << "Free Mode: " << stateRate_ << " Hz, " << freeDistance_
                                    << " px in " << freeElapsed_ << " ms, stopped within the adjacent button."
                                    << Qt::endl;
                auto *grid = focusedGrid();
                if (!grid) return finish(9, "Free Mode lost the keyboard overlay.");
                sendKey(*grid, Qt::Key_Escape, 9, {});
                phase_ = AwaitingEscape;
                return;
            }
            if (phase_ != AwaitingClick) return;
            if (!controller_.State().startsWith(QStringLiteral("mode=idle")))
                return finish(8, "The grid did not relinquish input for the click.");
            QTextStream(stdout) << "Live button activated at " << landed_.x() << ',' << landed_.y()
                                << " · " << button_.width() << 'x' << button_.height() << Qt::endl;
            ++hits_;
            if (hits_ == 2) {
                freeStart_ = landed_;
                button_.setFixedSize(16, 12);
                button_.move(mapFromGlobal(landed_) - QPoint(41, 6));
                phase_ = AwaitingFree;
                QTimer::singleShot(80, this, [this] { if (!finished_ && isActiveWindow()) settings_->startFree(); });
            } else {
                positionButton();
                phase_ = AwaitingTarget;
            }
        });
        controller_.ShowSettings();
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *settings = qobject_cast<SettingsWindow *>(widget)) settings_ = settings;
        }
        if (!settings_) {
            finish(2, "Settings window unavailable.");
            return;
        }
        settings_->gridLayoutChanged(pp::GridLayout::HomeRow);
        QTimer::singleShot(300, settings_, [this] { settings_->requestPermission(); });
        connect(&poll_, &QTimer::timeout, this, [this] { tick(); });
        poll_.start(25);
        QTimer::singleShot(45000, this, [this] { finish(3, "Live overlay consent/input test timed out."); });
    }

private:
    enum Phase { AwaitingPermission, AwaitingTarget, AwaitingGrid, AwaitingClick,
                 AwaitingFree, MovingFree, AwaitingFreeClick, AwaitingEscape };

    void finish(int code, const char *message)
    {
        if (finished_) return;
        finished_ = true;
        poll_.stop();
        QTextStream(stdout) << message << Qt::endl;
        hide();
        QTimer::singleShot(0, qApp, [code] { qApp->exit(code); });
    }

    static void sendKey(GridWindow &window, int key, quint32 scan, const QString &text)
    {
        QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier, scan, 0, 0, text);
        QKeyEvent up(QEvent::KeyRelease, key, Qt::NoModifier, scan, 0, 0, text);
        QApplication::sendEvent(&window, &down);
        QApplication::sendEvent(&window, &up);
    }

    static GridWindow *focusedGrid()
    {
        return qobject_cast<GridWindow *>(QGuiApplication::focusWindow());
    }

    void positionButton()
    {
        button_.setFixedSize(hits_ == 0 ? QSize(16, 16) : QSize(8, 9));
        button_.move(width() - (hits_ == 0 ? 39 : 8), height() - (hits_ == 0 ? 50 : 9));
    }

    void tick()
    {
        const auto state = controller_.State();
        if (phase_ == AwaitingPermission && state.contains(QStringLiteral("pointer=ready"))) {
            settings_->hide();
            showFullScreen();
            phase_ = AwaitingTarget;
        } else if (phase_ == AwaitingTarget && isActiveWindow() && isFullScreen()) {
            settings_->startGrid();
            phase_ = AwaitingGrid;
        } else if (phase_ == AwaitingGrid && isFullScreen() && size() == screen()->geometry().size()) {
            auto *grid = focusedGrid();
            if (!grid) return;
            pp::HomeRowGrid expected;
            expected.reset(screen()->geometry());
            const auto buttonCenter = button_.mapToGlobal(button_.rect().center());
            const auto cells = expected.cells();
            const auto coarse = std::find_if(cells.cbegin(), cells.cend(), [buttonCenter](const pp::Cell &cell) {
                return cell.rect.contains(buttonCenter);
            });
            if (coarse == cells.cend()) return finish(5, "No route to the controlled target.");
            for (const QChar symbol : coarse->label) {
                const auto diagram = expected.choices();
                const auto match = std::find_if(diagram.cbegin(), diagram.cend(), [symbol](const pp::Cell &cell) {
                    return cell.label == symbol;
                });
                if (match == diagram.cend()) return finish(5, "No physical key for the code.");
                expected.type(match->scan);
                sendKey(*grid, symbol.unicode(), match->scan, QString(symbol));
            }
            const auto fine = expected.cells();
            const auto point = std::find_if(fine.cbegin(), fine.cend(), [buttonCenter](const pp::Cell &cell) {
                return cell.rect.contains(buttonCenter);
            });
            if (point == fine.cend()) return finish(5, "No fine cell covers the controlled target.");
            expected.type(point->scan);
            if (!expected.target()) return finish(6, "The point grid did not yield a target.");
            const auto refinement = buttonCenter - expected.target().value();
            expected_ = buttonCenter;
            phase_ = AwaitingClick;
            const auto qtKey = point->label.at(0).unicode();
            QKeyEvent down(QEvent::KeyPress, qtKey, Qt::NoModifier, point->scan, 0, 0);
            QApplication::sendEvent(grid, &down);
            for (int i = 0; i < std::abs(refinement.x()); ++i)
                sendKey(*grid, refinement.x() < 0 ? Qt::Key_Left : Qt::Key_Right, refinement.x() < 0 ? 113 : 114, {});
            for (int i = 0; i < std::abs(refinement.y()); ++i)
                sendKey(*grid, refinement.y() < 0 ? Qt::Key_Up : Qt::Key_Down, refinement.y() < 0 ? 111 : 116, {});
            QKeyEvent up(QEvent::KeyRelease, qtKey, Qt::NoModifier, point->scan, 0, 0);
            QApplication::sendEvent(grid, &up);
        } else if (phase_ == AwaitingFree && state.startsWith(QStringLiteral("mode=free"))) {
            if (auto *grid = focusedGrid()) {
                stateRate_ = screen()->refreshRate();
                phase_ = MovingFree;
                movement_.start();
                QKeyEvent press(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier, 113, 0, 0);
                QApplication::sendEvent(grid, &press);
                QTimer::singleShot(220, this, [this] {
                    if (phase_ == MovingFree) finish(9, "Free mode did not reach the adjacent target.");
                });
            }
        } else if (phase_ == AwaitingEscape && state.startsWith(QStringLiteral("mode=idle")) && isActiveWindow()) {
            finish(0, "PASS: grid selection, free movement and Escape on the live output.");
        }
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        positionButton();
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == &button_ && event->type() == QEvent::MouseMove && phase_ == MovingFree) {
            const auto point = static_cast<QMouseEvent *>(event)->globalPosition().toPoint();
            const auto center = button_.mapToGlobal(button_.rect().center());
            if (std::abs(point.x() - center.x()) <= 3 && point.y() == freeStart_.y()) {
                auto *grid = focusedGrid();
                if (!grid) { finish(9, "Free Mode lost the keyboard overlay."); return true; }
                QKeyEvent release(QEvent::KeyRelease, Qt::Key_Left, Qt::NoModifier, 113, 0, 0);
                QApplication::sendEvent(grid, &release);
                freeDistance_ = freeStart_.x() - point.x();
                freeElapsed_ = movement_.elapsed();
                if (freeElapsed_ < 25 || freeElapsed_ > 200) {
                    finish(9, "Measured motion differs from the expected range.");
                    return true;
                }
                phase_ = AwaitingFreeClick;
                QTimer::singleShot(35, this, [this] {
                    if (auto *active = focusedGrid(); active && phase_ == AwaitingFreeClick)
                        sendKey(*active, Qt::Key_Space, 65, {});
                });
            }
        }
        if (object == &button_ && event->type() == QEvent::MouseButtonPress && phase_ == AwaitingClick) {
            landed_ = static_cast<QMouseEvent *>(event)->globalPosition().toPoint();
            if ((landed_ - expected_).manhattanLength() > 2)
                finish(7, "Integrated click hit an unexpected coordinate.");
        }
        return QLabel::eventFilter(object, event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (phase_ == AwaitingClick && event->button() == Qt::LeftButton)
            finish(7, "Integrated click landed outside the controlled button.");
        QLabel::mousePressEvent(event);
    }

private:
    Controller controller_;
    QPushButton button_{QStringLiteral("↑"), this};
    SettingsWindow *settings_ = nullptr;
    QTimer poll_;
    QPoint expected_;
    QPoint landed_;
    QPoint freeStart_;
    QElapsedTimer movement_;
    qint64 freeElapsed_ = 0;
    int freeDistance_ = 0;
    double stateRate_ = 0;
    int hits_ = 0;
    Phase phase_ = AwaitingPermission;
    bool finished_ = false;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Personal Pointer Integration Test"));
    app.setOrganizationName(QStringLiteral("local.nima"));
    app.setQuitOnLastWindowClosed(false);
    LiveOverlayTest test;
    return app.exec();
}
