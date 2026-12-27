#include "../app/config/ProfileStore.h"
#include "../app/policy/Selection.h"

#include <QFile>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

#include <limits>

using namespace pp;

namespace {

void verifyPartition(const QRect &parent, const QVector<Cell> &cells)
{
    QCOMPARE(cells.size(), 35);
    qint64 coveredArea = 0;
    QSet<quint32> uniqueScans;
    for (qsizetype i = 0; i < cells.size(); ++i) {
        const Cell &cell = cells.at(i);
        QVERIFY(cell.rect.isValid());
        QVERIFY(parent.contains(cell.rect));
        coveredArea += qint64(cell.rect.width()) * cell.rect.height();
        uniqueScans.insert(cell.scan);
        for (qsizetype j = i + 1; j < cells.size(); ++j)
            QVERIFY(!cell.rect.intersects(cells.at(j).rect));
    }
    QCOMPARE(uniqueScans.size(), 35);
    QCOMPARE(coveredArea, qint64(parent.width()) * parent.height());
}

} // namespace

class CoreTest : public QObject {
    Q_OBJECT

private slots:
    void markedKeyboard();
    void partitionGeometry();
    void descendAndUndo();
    void stopsAtLeaf();
    void remapping();
    void profileStore();
};

void CoreTest::markedKeyboard()
{
    const QRect display(0, 0, 3840, 1080);
    const auto cells = partition(display);
    const QStringList expectedLabels{
        "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]",
        "A", "S", "D", "F", "G", "H", "J", "K", "L", ";", "'", "\\",
        "ISO", "Z", "X", "C", "V", "B", "N", "M", ",", ".", "/",
    };
    const QList<quint32> expectedScans{
        24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35,
        38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 51,
        94, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61,
    };
    QCOMPARE(cells.size(), expectedLabels.size());
    for (qsizetype i = 0; i < cells.size(); ++i) {
        QCOMPARE(cells.at(i).label, expectedLabels.at(i));
        QCOMPARE(cells.at(i).scan, expectedScans.at(i));
    }

    // Exact integer placement on the real ultrawide display.
    QCOMPARE(cells[0].rect, QRect(0, 0, 384, 360));
    QCOMPARE(cells[4].rect.right(), 1919);
    QCOMPARE(cells[5].rect.left(), 1920);
    QCOMPARE(cells[16].rect.right(), 1919);
    QCOMPARE(cells[17].rect.left(), 1920);
    QCOMPARE(cells[29].rect.right(), 1919);
    QCOMPARE(cells[30].rect.left(), 1920);
    QCOMPARE(cells[34].rect.bottomRight(), QPoint(3839, 1079));
}

void CoreTest::partitionGeometry()
{
    verifyPartition(QRect(0, 0, 3840, 1080), partition(QRect(0, 0, 3840, 1080)));
    const QRect offset(-1920, -5, 3841, 1081);
    const auto outer = partition(offset);
    verifyPartition(offset, outer);
    for (const Cell &cell : outer) {
        const auto nested = partition(cell.rect);
        verifyPartition(cell.rect, nested);
        for (const Cell &child : nested)
            verifyPartition(child.rect, partition(child.rect));
    }
    const QRect minimal(3, 6, 13, 3);
    verifyPartition(minimal, partition(minimal));
    QVERIFY(partition(QRect(0, 0, 12, 1080)).isEmpty());
    QVERIFY(partition(QRect(0, 0, 3840, 2)).isEmpty());
}

void CoreTest::descendAndUndo()
{
    Selection selection;
    const QRect display(0, 0, 3840, 1080);
    selection.reset(display);
    QCOMPARE(selection.bounds(), display);
    QVERIFY(!selection.target());
    QVERIFY(!selection.back());
    QVERIFY(!selection.select(0));
    QVERIFY(!selection.nudge(QPoint(1, 0)));

    QVERIFY(selection.select(24)); // Q
    QCOMPARE(selection.depth(), 1);
    QCOMPARE(selection.region(), QRect(0, 0, 384, 360));
    QCOMPARE(selection.target().value(), QPoint(192, 180));
    QVERIFY(selection.nudge(QPoint(8, -1)));
    QCOMPARE(selection.target().value(), QPoint(200, 179));

    QVERIFY(selection.select(29)); // Y inside Q
    QCOMPARE(selection.depth(), 2);
    QCOMPARE(selection.region(), QRect(192, 0, 27, 120));
    QCOMPARE(selection.target().value(), QPoint(205, 60));
    QVERIFY(selection.select(61)); // / inside Y
    QCOMPARE(selection.depth(), 3);
    QCOMPARE(selection.target().value(), QPoint(217, 100));
    QVERIFY(selection.nudge(QPoint(std::numeric_limits<int>::max(), std::numeric_limits<int>::min())));
    QCOMPARE(selection.target().value(), selection.region().topRight());
    QVERIFY(!selection.nudge(QPoint(8, -8)));

    QVERIFY(selection.back());
    QCOMPARE(selection.target().value(), QPoint(205, 60));
    QVERIFY(selection.back());
    QCOMPARE(selection.target().value(), QPoint(200, 179));
    QVERIFY(selection.back());
    QCOMPARE(selection.region(), display);
    QVERIFY(!selection.target());

    selection.clear();
    QCOMPARE(selection.cells().size(), 0);
    QVERIFY(!selection.select(24));
}

void CoreTest::stopsAtLeaf()
{
    Selection selection;
    selection.reset(QRect(2, 6, 13, 3));
    QVERIFY(selection.select(94)); // ISO
    QCOMPARE(selection.target().value(), QPoint(2, 8));
    QVERIFY(selection.cells().isEmpty());
    QVERIFY(!selection.select(24));
    QCOMPARE(selection.depth(), 1);
    QVERIFY(selection.back());
    QCOMPARE(selection.cells().size(), 35);
}

void CoreTest::remapping()
{
    Selection selection;
    selection.reset(QRect(0, 0, 3840, 1080));
    auto profile = KeyProfile::defaults();
    profile.scans[0] = 99;
    QVERIFY(selection.setKeyProfile(profile));
    QVERIFY(!selection.select(24));
    QVERIFY(selection.select(99));
    QCOMPARE(selection.target().value(), QPoint(192, 180));

    profile.scans[0] = profile.scans[1];
    QVERIFY(!selection.setKeyProfile(profile));
    QCOMPARE(selection.depth(), 1);
    QVERIFY(selection.back());
    QVERIFY(selection.select(99));

    auto reserved = KeyProfile::defaults();
    for (const quint32 invalid : {0u, 9u, 36u, 66u, 111u, 776u}) {
        reserved.scans[0] = invalid;
        QVERIFY(!selection.setKeyProfile(reserved));
        QCOMPARE(selection.depth(), 1);
    }
}

void CoreTest::profileStore()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    const QString path = temporary.filePath(QStringLiteral("cfg/profile.json"));
    const ProfileStore store(path);
    QVERIFY(store.load().error.isEmpty());
    QVERIFY(store.load().profile == KeyProfile::defaults());

    auto profile = KeyProfile::defaults();
    profile.scans[0] = 99;
    QString error;
    QVERIFY2(store.save(profile, &error), qPrintable(error));
    QVERIFY(store.load().error.isEmpty());
    QVERIFY(store.load().profile == profile);

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const QByteArray broken("{\"schemaVersion\":1,\"physicalScancodes\":[12]}");
    QCOMPARE(file.write(broken), broken.size());
    file.close();
    QVERIFY(!store.load().error.isEmpty());
    QVERIFY(store.load().profile == KeyProfile::defaults());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), broken);
    file.close();
    profile.scans[0] = 0;
    QVERIFY(!store.save(profile, &error));
    QVERIFY(!error.isEmpty());
}

QTEST_GUILESS_MAIN(CoreTest)
#include "tst_core.moc"
