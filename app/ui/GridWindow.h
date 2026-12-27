#pragma once

#include "CapsState.h"
#include "config/Preferences.h"

#include <QPoint>
#include <QRect>
#include <QString>
#include <QVector>
#include <QWindow>

#include <memory>
#include <optional>

class QBackingStore;
class QKeyEvent;
class QPainter;
class QScreen;

struct OverlayCell {
    QRect rect;
    QString label;
    QRectF schematic = {};
    int band = -1;
    bool highlighted = true;
    std::optional<QPoint> anchor = std::nullopt;
};

class GridWindow final : public QWindow
{
    Q_OBJECT
public:
    enum class Appearance { Free, Keyboard, Classic, HomeGrid, HomePoint, Hints };
    GridWindow();
    ~GridWindow() override;

    void setAppearance(const pp::Preferences &options) { options_ = options; }
    void present(QScreen *output, bool trackCaps);
    void setFrame(QRect region, QVector<OverlayCell> cells, std::optional<QPoint> target,
                  int depth, QString modeText, Appearance appearance, QVector<OverlayCell> bands, bool practice = false);
    void dismiss();
    void stopTrackingCaps();
    void trackCaps();
    bool engaged() const;
    std::optional<bool> capsLock() const;
    std::optional<GridKeyMapping> gridKeyMapping() const { return m_capsState.gridKeyMapping(); }
    const QVector<OverlayCell> &displayedCells() const { return m_cells; }

signals:
    // QKeyEvent belongs to Qt. Connect synchronously and do not retain the pointer.
    void keyInput(QKeyEvent *);
    void focusLost();
    void capsLockChanged();
    void gridKeyMappingChanged();
    void firstFramePresented();

protected:
    bool event(QEvent *event) override;
    void exposeEvent(QExposeEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;

private:
    void loseFocus();
    void render();
    void paint(QPainter &painter) const;

    std::unique_ptr<QBackingStore> m_backing;
    pp::Preferences options_;
    CapsState m_capsState;
    QRect m_region;
    QPoint m_origin;
    QVector<OverlayCell> m_cells;
    QVector<OverlayCell> m_bands;
    std::optional<QPoint> m_target;
    QString m_mode;
    bool m_engaged = false;
    bool m_hadFocus = false;
    bool m_painted = false;
    bool m_practice = false;
    bool m_trackCaps = false;
    int m_depth = 0;
    Appearance m_appearance = Appearance::Free;
};
