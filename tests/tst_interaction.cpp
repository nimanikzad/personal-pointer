#include "policy/Interaction.h"
#include "policy/ClassicGrid.h"
#include "policy/HomeRowGrid.h"
#include "policy/HintKeys.h"

#include <QCryptographicHash>
#include <QTest>

#include <algorithm>
#include <cmath>

class InteractionTest : public QObject
{
    Q_OBJECT

private slots:
    void homeRowGridMatchesApprovedCodesAndCoversOutput()
    {
        using Result = pp::HomeRowGrid::Result;
        const QRect output(-3817, 39, 3841, 1081);
        pp::HomeRowGrid grid;
        grid.reset(output);
        const auto cells = grid.cells();
        QCOMPARE(cells.size(), 1035);
        QStringList labels;
        const auto pixels = [](QRect r) { return qint64(r.width()) * r.height(); };
        qint64 covered = 0;
        for (qsizetype index = 0; index < cells.size(); ++index) {
            const auto &cell = cells[index];
            labels << cell.label;
            QVERIFY(output.contains(cell.rect));
            covered += pixels(cell.rect);
            for (qsizetype earlier = 0; earlier < index; ++earlier) QVERIFY(!cell.rect.intersects(cells[earlier].rect));
        }
        QCOMPARE(covered, pixels(output));
        // SHA-256 of the row-major D codes in the approved CSV, joined with '|'.
        QCOMPARE(QCryptographicHash::hash(labels.join(u'|').toLatin1(), QCryptographicHash::Sha256).toHex(),
                 QByteArrayLiteral("feeed24a20f98b6274d77453db6061e11d54f56b8184574efd98698d60130c70"));
        QCOMPARE(grid.type(41), Result::Filtered); // F band
        QCOMPARE(grid.cells().size(), 184);
        QCOMPARE(grid.type(42), Result::Filtered); // G row
        QCOMPARE(grid.cells().size(), 8);
        QVERIFY(!grid.target());
        QCOMPARE(grid.type(46), Result::Located); // L slot
        QCOMPARE(grid.prefix(), QStringLiteral("FGL"));
        QCOMPARE(grid.region(), cells[11*45 + 22].rect);
        QCOMPARE(grid.target(), std::optional{grid.region().center()});
        const auto fine = grid.cells();
        QCOMPARE(fine.size(), 9);
        QString fineLabels;
        covered = 0;
        for (qsizetype index = 0; index < fine.size(); ++index) {
            const auto &cell = fine[index];
            fineLabels += cell.label;
            QVERIFY(grid.region().contains(cell.rect));
            QCOMPARE(grid.type(cell.scan), Result::Confirm);
            QCOMPARE(grid.target(), std::optional{cell.rect.center()});
            covered += pixels(cell.rect);
            for (qsizetype earlier = 0; earlier < index; ++earlier) QVERIFY(!cell.rect.intersects(fine[earlier].rect));
        }
        QCOMPARE(covered, pixels(grid.region()));
        QCOMPARE(fineLabels, QStringLiteral("UIOJKLM,."));
        QCOMPARE(grid.type(pp::HomeRowGrid::isoScan), Result::Ignored);
        QVERIFY(grid.back());
        QCOMPARE(grid.prefix(), QStringLiteral("FG"));
        QVERIFY(!grid.target());
    }

    void everyAddressHasNineMatchingPhysicalAndNumericChoices()
    {
        using Grid = pp::HomeRowGrid;
        const std::array<quint32, 9> letters { 30, 31, 32, 44, 45, 46, 58, 59, 60 };
        const std::array<quint32, 9> pad { 79, 80, 81, 83, 84, 85, 87, 88, 89 };
        const std::array<quint32, 9> top { 16, 17, 18, 13, 14, 15, 10, 11, 12 };
        for (const QRect bounds : { QRect(0, 0, 3840, 1080), QRect(-3755, -61, 3072, 864), QRect(9, 15, 1919, 1079) }) {
            Grid grid;
            grid.reset(bounds);
            const auto all = grid.cells();
            for (const auto &address : all) {
                grid.reset(bounds);
                for (const auto letter : address.label) {
                    const auto options = grid.choices();
                    const auto pressed = std::find_if(
                        options.cbegin(), options.cend(), [&](const auto &c) { return c.label == letter; });
                    QVERIFY(pressed != options.cend());
                    QVERIFY(grid.type(pressed->scan) != Grid::Result::Ignored);
                }
                QCOMPARE(grid.region(), address.rect);
                QCOMPARE(grid.target().value(), address.rect.center());
                const auto cells = grid.cells();
                QCOMPARE(cells.size(), 9);
                QCOMPARE(cells[4].rect.center(), address.rect.center());
                int area = 0;
                for (int i = 0; i < 9; ++i) {
                    const auto &cell = cells.at(i);
                    QCOMPARE(cell.scan, letters.at(i));
                    QCOMPARE(Grid::pointDigit(i), pp::hintDigit(pad.at(i)).value());
                    QVERIFY(address.rect.contains(cell.rect));
                    for (int j = 0; j < i; ++j)
                        QVERIFY(!cell.rect.intersects(cells.at(j).rect));
                    area += cell.rect.width() * cell.rect.height();
                    for (auto scan : { letters.at(i), pad.at(i), top.at(i) }) {
                        QCOMPARE(grid.type(scan), Grid::Result::Confirm);
                        QCOMPARE(grid.target().value(), cell.rect.center());
                    }
                }
                QCOMPARE(area, address.rect.width() * address.rect.height());
                for (auto scan : { 19u, 90u, 94u, 24u })
                    QCOMPARE(grid.type(scan), Grid::Result::Ignored);
            }
        }
    }

    void userSpeedStaysBounded()
    {
        pp::FreeMotion motion;
        motion.setDirections(pp::Right, pp::FreeMotion::Clock::now());
        QCOMPARE(motion.step(.01, false, 600), QPointF(6, 0));
        QCOMPARE(motion.step(.01, true, 600), QPointF(.95, 0));
        QCOMPARE(motion.step(.01, false, -1), QPointF(1.6, 0));
        QCOMPARE(motion.step(.01, false, 99999), QPointF(9, 0));
        QVERIFY(motion.step(qQNaN(), false).isNull());
    }

    void freeMotionIsConstantAndDoubleTapIsDeliberate()
    {
        using namespace std::chrono_literals;
        pp::FreeMotion motion;
        const pp::FreeMotion::Clock::time_point start{};
        constexpr double tick = 1.0 / 144;
        motion.setDirections(pp::Right, start);
        QCOMPARE(motion.step(tick, false), QPointF(420 * tick, 0));
        QCOMPARE(motion.step(tick, true), QPointF(95 * tick, 0));
        QCOMPARE(motion.step(1.0, false), QPointF(420 * .021, 0));
        motion.setDirections(pp::Right, start + 10ms); // The other key for the same direction.
        QCOMPARE(motion.step(tick, false), QPointF(420 * tick, 0));
        motion.setDirections(0, start + 100ms);
        QCOMPARE(motion.step(tick, false), QPointF());
        motion.setDirections(pp::Right, start + 340ms);
        QCOMPARE(motion.step(tick, false), QPointF(840 * tick, 0));
        QCOMPARE(motion.step(tick, false, 425, 60, false), QPointF(425 * tick, 0));
        QCOMPARE(motion.step(tick, true, 425, 60), QPointF(60 * tick, 0));
        QCOMPARE(motion.step(tick, true, 425, 500), QPointF(150 * tick, 0));
        motion.setDirections(0, start + 380ms);
        motion.setDirections(pp::Right, start + 460ms);
        QCOMPARE(motion.step(tick, false), QPointF(420 * tick, 0));
        motion.setDirections(0, start + 680ms); // Previous hold was too long.
        motion.setDirections(pp::Right, start + 700ms);
        QCOMPARE(motion.step(tick, false), QPointF(420 * tick, 0));
        motion.setDirections(pp::Right | pp::Down, start + 720ms);
        const auto diagonal = motion.step(tick, false);
        QVERIFY(std::abs(std::hypot(diagonal.x(), diagonal.y()) - 420 * tick) < 1e-9);
        motion.setDirections(pp::Right | pp::Left, start + 725ms);
        QVERIFY(!motion.moving());
        motion.setDirections(pp::Right, start + 740ms);
        QCOMPARE(motion.step(tick, false), QPointF(420 * tick, 0));
        motion.setDirections(0, start + 800ms);
        motion.setDirections(pp::Up, start + 1100ms);
        QCOMPARE(motion.step(tick, false), QPointF(0, -420 * tick));
    }

    void hintsAcceptTwoDigitsAndPageWithoutRenumbering()
    {
        pp::HintKeys hints;
        hints.reset(107);
        QCOMPARE(hints.pageCount(), 2);
        QCOMPARE(hints.visibleCount(), 100);
        QVERIFY(!hints.digit(9));
        QVERIFY(hints.highlighted(92));
        QVERIFY(!hints.highlighted(82));
        QCOMPARE(hints.digit(9), std::optional{99});
        QVERIFY(hints.page(1));
        QCOMPARE(hints.visibleCount(), 7);
        QVERIFY(!hints.digit(1));
        QVERIFY(!hints.prefix());
        QVERIFY(!hints.digit(0));
        QCOMPARE(hints.digit(6), std::optional{106});
        QVERIFY(!hints.digit(0));
        hints.back();
        QVERIFY(!hints.prefix());
        QVERIFY(!hints.page(1));
        QVERIFY(hints.page(-1));
        QVERIFY(!hints.digit(0));
        QCOMPARE(hints.digit(0), std::optional{0});
        const QVector<quint32> pad{90, 87, 88, 89, 83, 84, 85, 79, 80, 81};
        for (int i = 0; i < 10; ++i) {
            QCOMPARE(pp::hintDigit(pad[i]), std::optional{i});
            QCOMPARE(pp::hintDigit(i ? quint32(9 + i) : 19u), std::optional{i});
        }
        QVERIFY(!pp::hintDigit(111)); // Dedicated arrow, not the keypad.
    }

    void modifierNeedsAShortReleaseAndTheKdeShortcut()
    {
        using namespace std::chrono_literals;
        const pp::ModifierTap::Clock::time_point start{};
        pp::ModifierTap tap;
        QVERIFY(!tap.stateChanged(false, start));
        QVERIFY(!tap.stateChanged(true, start + 40ms));
        QVERIFY(!tap.stateChanged(false, start + 140ms));
        QVERIFY(tap.shortcut(start + 145ms));
        QVERIFY(!tap.shortcut(start + 146ms));
        QVERIFY(!tap.stateChanged(true, start + 400ms));
        QVERIFY(!tap.shortcut(start + 480ms));
        QVERIFY(tap.stateChanged(false, start + 482ms));
        QVERIFY(!tap.stateChanged(true, start + 600ms));
        QVERIFY(!tap.stateChanged(false, start + 985ms));
        QVERIFY(!tap.shortcut(start + 990ms));
        QVERIFY(!tap.stateChanged(true, start + 1010ms));
        QVERIFY(!tap.stateChanged(false, start + 1110ms)); // No shortcut for Ctrl+C.
        QVERIFY(!tap.shortcut(start + 1400ms)); // Stale messages can't activate a new session.
        // A genuine tap can arrive in one Wayland dispatch.
        QVERIFY(!tap.stateChanged(true, start + 1500ms));
        QVERIFY(!tap.stateChanged(false, start + 1500ms));
        QVERIFY(tap.shortcut(start + 1500ms));
        QVERIFY(!tap.stateChanged(true, start + 1550ms));
        QVERIFY(!tap.shortcut(start + 1550ms));
        QVERIFY(tap.stateChanged(false, start + 1550ms));
    }

    void gridMatchesKeyboardDiagramAndSeparateDashKeys()
    {
        pp::ClassicGrid state;
        state.reset(QRect(0, 0, 1424, 323));
        const auto cells = state.cells();
        QCOMPARE(cells.size(), 45);
        QCOMPARE(pp::ClassicGrid::keyboardDiagram().size(), cells.size());
        QString labels;
        for (const auto &cell : cells) labels += cell.label;
        QCOMPARE(labels, QStringLiteral("1234567890-+qwertyuiop[asdfghjkl;‘zxcvbnm,.-/"));
        QCOMPARE(cells[5].rect, QRect(594, 0, 118, 85));
        QCOMPARE(cells[16].rect, QRect(475, 85, 178, 79));
        QCOMPARE(cells[17].rect, QRect(653, 85, 178, 79));
        QCOMPARE(cells[27].rect, QRect(475, 164, 178, 79));
        QCOMPARE(cells[39].rect, QRect(653, 243, 178, 80));
        QCOMPARE(cells[11].scan, 21u);
        QCOMPARE(cells[22].scan, 34u);
        QCOMPARE(state.type(20), pp::ClassicGrid::Result::Narrowed);
        QCOMPARE(state.region(), cells[10].rect);
        QVERIFY(state.back());
        QCOMPARE(state.type(94), pp::ClassicGrid::Result::Narrowed);
        QCOMPARE(state.region(), cells[43].rect);

        state.reset(QRect(0, 0, 3840, 1080));
        QCOMPARE(state.type(20), pp::ClassicGrid::Result::Narrowed);
        QCOMPARE(state.type(20), pp::ClassicGrid::Result::Narrowed);
        const auto fineCells = state.cells();
        QCOMPARE(fineCells.size(), 12);
        const auto &diagram = pp::ClassicGrid::pointDiagram();
        QCOMPARE(diagram.size(), fineCells.size());
        const QList<quint32> expectedScans{27, 28, 29, 30, 41, 42, 43, 44, 55, 56, 57, 58};
        QString fineLabels;
        qint64 fineArea = 0;
        for (qsizetype index = 0; index < fineCells.size(); ++index) {
            const auto &cell = fineCells[index];
            fineLabels += cell.label;
            fineArea += qint64(cell.rect.width()) * cell.rect.height();
            QVERIFY(state.region().contains(cell.rect));
            QCOMPARE(cell.scan, expectedScans[index]);
            QCOMPARE(diagram[index].scan, cell.scan);
            QCOMPARE(diagram[index].label, cell.label);
            QCOMPARE(diagram[index].rect, QRect(int(index % 4), int(index / 4), 1, 1));
            QCOMPARE(diagram[index].schematic, QRectF(qreal(index % 4) / 4, qreal(index / 4) / 3, 0.25, 1.0 / 3));
            QCOMPARE(state.type(cell.scan), pp::ClassicGrid::Result::Confirm);
            QCOMPARE(state.target().value(), cell.rect.center());
        }
        QCOMPARE(fineLabels, QStringLiteral("RTYUFGHJVBNM"));
        QCOMPARE(fineArea, qint64(state.region().width()) * state.region().height());
        const auto confirmedTarget = state.target();
        for (const auto scan : {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u, 18u, 19u,
                                24u, 79u, 80u, 81u, 83u, 84u, 85u, 87u, 88u, 89u,
                                90u, 111u, 113u, 114u, 116u}) {
            QCOMPARE(state.type(scan), pp::ClassicGrid::Result::Ignored);
            QCOMPARE(state.target(), confirmedTarget);
        }
    }

    void fineGridCoversOddAndClippedRegions()
    {
        using Result = pp::ClassicGrid::Result;
        pp::ClassicGrid state;
        state.reset(QRect(-321, 7, 321, 37));
        QCOMPARE(state.type(29), Result::Narrowed);
        QCOMPARE(state.type(29), Result::Narrowed);
        QCOMPARE(state.region().size(), QSize(5, 2));
        const auto cells = state.cells();
        QCOMPARE(cells.size(), 4);
        QString labels;
        int covered = 0;
        for (qsizetype index = 0; index < cells.size(); ++index) {
            const auto &cell = cells[index];
            labels += cell.label;
            covered += cell.rect.width() * cell.rect.height();
            QVERIFY(state.region().contains(cell.rect));
            if (index > 0) QCOMPARE(cell.rect.left(), cells[index - 1].rect.right() + 1);
            QCOMPARE(state.type(cell.scan), Result::Confirm);
            QCOMPARE(state.target().value(), cell.rect.center());
        }
        QCOMPARE(labels, QStringLiteral("FGHJ"));
        QCOMPARE(covered, 10);
        QCOMPARE(cells.first().rect.left(), state.region().left());
        QCOMPARE(cells.last().rect.right(), state.region().right());
        QCOMPARE(cells.first().rect.width(), cells.last().rect.width());
        QVERIFY(qAbs(cells[1].rect.width() - cells[2].rect.width()) <= 1);
        QCOMPARE(state.type(27), Result::Ignored); // Clipped R has no pixels.
        QCOMPARE(state.type(58), Result::Ignored); // Clipped M has no pixels.

        state.reset(QRect(-100, 0, 100, 4));
        QCOMPARE(state.type(21), Result::Narrowed);
        QCOMPARE(state.type(61), Result::Narrowed);
        QCOMPARE(state.region().size(), QSize(1, 1));
        QCOMPARE(state.cells().size(), 1);
        QCOMPARE(state.cells().first().label, QStringLiteral("G"));
        QCOMPARE(state.type(42), Result::Confirm);
        QCOMPARE(state.target().value(), state.region().topLeft());
    }

    void classicGridCoversAnOddSizedAndOffsetOutput()
    {
        const QRect bounds(-3841, 87, 3841, 1081);
        pp::ClassicGrid state;
        state.reset(bounds);
        const auto cells = state.cells();
        QCOMPARE(cells.size(), 45);
        qint64 area = 0;
        QSet<quint32> codes;
        for (qsizetype index = 0; index < cells.size(); ++index) {
            const auto &cell = cells[index];
            QVERIFY(bounds.contains(cell.rect));
            QVERIFY(!codes.contains(cell.scan));
            codes.insert(cell.scan);
            area += qint64(cell.rect.width()) * cell.rect.height();
            for (qsizetype previous = 0; previous < index; ++previous)
                QVERIFY(!cell.rect.intersects(cells[previous].rect));
        }
        QCOMPARE(area, qint64(bounds.width()) * bounds.height());
    }

    void schematicCoversUltrawideAcrossThreeLevels()
    {
        const QRect bounds(0, 0, 3840, 1080);
        using Result = pp::ClassicGrid::Result;
        pp::ClassicGrid grid;
        grid.reset(bounds);
        QHash<int, QSet<int>> stripeCenters;
        for (const auto &firstKey : grid.cells()) {
            auto first = grid;
            QCOMPARE(first.type(firstKey.scan), Result::Narrowed);
            for (const auto &secondKey : first.cells()) {
                auto second = first;
                QCOMPARE(second.type(secondKey.scan), Result::Narrowed);
                for (const auto &thirdKey : second.cells()) {
                    auto third = second;
                    QCOMPARE(third.type(thirdKey.scan), Result::Confirm);
                    const auto target = third.target().value();
                    QCOMPARE(target, thirdKey.rect.center());
                    QVERIFY(bounds.contains(target));
                    for (const auto corner : {thirdKey.rect.topLeft(), thirdKey.rect.bottomRight()}) {
                        const auto delta = corner - third.target().value();
                        if (!delta.isNull()) QVERIFY(third.nudge(delta));
                        QCOMPARE(third.target().value(), corner);
                    }
                    stripeCenters[target.y()].insert(target.x());
                }
            }
        }
        const auto maxGap = [](QList<int> ordered, int limit) {
            std::sort(ordered.begin(), ordered.end());
            int last = -1;
            int largest = 0;
            for (int at : ordered) {
                largest = std::max(largest, at - last);
                last = at;
            }
            return std::max(largest, limit - last);
        };
        // Rows of different widths can have different horizontal click points.
        // Check each stripe on its own, then check the gaps between stripes.
        qsizetype points = 0;
        for (const auto &stripe : stripeCenters) {
            points += stripe.size();
            QVERIFY(maxGap(stripe.values(), bounds.width()) <= 15);
        }
        QCOMPARE(points, 24300);
        QCOMPARE(stripeCenters.size(), 48);
        QVERIFY(maxGap(stripeCenters.keys(), bounds.height()) <= 25);
    }

    void classicConfirmRequiresTwoKeysAndCanZoomOrUndo()
    {
        using Result = pp::ClassicGrid::Result;
        pp::ClassicGrid state;
        state.reset(QRect(0, 0, 3840, 1080));
        QVERIFY(!state.target());
        QCOMPARE(state.type(38), Result::Narrowed);
        QCOMPARE(state.cells().size(), 45);
        QVERIFY(!state.target());
        QCOMPARE(state.type(65), Result::Ignored);
        QCOMPARE(state.type(24), Result::Narrowed);
        QCOMPARE(state.cells().size(), 12);
        QCOMPARE(state.target(), std::optional{state.region().center()});
        QVERIFY(state.nudge(QPoint(-500, 500)));
        QCOMPARE(state.target(), std::optional{state.region().bottomLeft()});
        const auto topLeft = state.cells().first();
        QCOMPARE(state.type(topLeft.scan), Result::Confirm);
        QCOMPARE(state.target(), std::optional{topLeft.rect.center()});
        QVERIFY(state.back());
        QCOMPARE(state.depth(), 1);
        QVERIFY(!state.target());
        QVERIFY(state.back());
        QCOMPARE(state.depth(), 0);
        QVERIFY(!state.back());
    }

    void knownCapsClicksOnEachAcceptedSelection()
    {
        pp::Selection normal;
        pp::Selection automatic;
        normal.reset(QRect(0, 0, 3840, 1080));
        automatic.reset(normal.bounds());
        for (const auto key : {24u, 38u, 52u}) {
            QCOMPARE(pp::chooseCell(normal, key, false), pp::SelectionAction::Move);
            QCOMPARE(pp::chooseCell(automatic, key, true), pp::SelectionAction::Click);
            QCOMPARE(normal.target(), automatic.target());
        }
        QCOMPARE(automatic.depth(), 3);
    }

    void unknownCapsAndInvalidKeyNeverClick()
    {
        pp::Selection state;
        state.reset(QRect(0, 0, 3840, 1080));
        QCOMPARE(pp::chooseCell(state, 24, std::nullopt), pp::SelectionAction::Move);
        QCOMPARE(pp::chooseCell(state, 1, true), pp::SelectionAction::None);
        QCOMPARE(state.depth(), 1);
    }

    void repeatsAndReleaseFollowingCancelDoNotCommit()
    {
        pp::ReleaseGate gate;
        gate.press(36, false);
        QVERIFY(!gate.release(36, true));
        gate.press(36, true);
        QVERIFY(gate.release(36, false));
        QVERIFY(!gate.release(36, false));
        gate.press(36, false);
        gate.clear();
        QVERIFY(!gate.release(36, false));
    }

    void releaseUsesOriginalChord()
    {
        pp::ReleaseGate gate;
        gate.press(36, false, Qt::ControlModifier);
        gate.press(36, true, Qt::NoModifier);
        QCOMPARE(gate.release(36, false), std::optional<Qt::KeyboardModifiers>{Qt::ControlModifier});
        gate.press(36, false, Qt::ShiftModifier);
        QCOMPARE(gate.release(36, false), std::optional<Qt::KeyboardModifiers>{Qt::ShiftModifier});
    }
};

QTEST_APPLESS_MAIN(InteractionTest)
#include "tst_interaction.moc"
