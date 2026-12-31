// SPDX-License-Identifier: MIT
#include "../stringsfindbar.h"

#include <QCheckBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTableView>
#include <QTest>
#include <QVBoxLayout>

class LargeModel : public QAbstractTableModel {
public:
    int rowCount(const QModelIndex & = QModelIndex()) const override { return 1000000; }
    int columnCount(const QModelIndex & = QModelIndex()) const override { return 1; }
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (role != Qt::DisplayRole) {
            return {};
        }
        ++reads;
        if (reads == 1) {
            QTimer::singleShot(0, this, [this]() { readsAtYield = reads; });
        }
        return index.row() == rowCount() - 1 ? QStringLiteral("last") : QStringLiteral("other");
    }

    mutable int reads = 0;
    mutable int readsAtYield = 0;
};

class FindTest : public QObject {
    Q_OBJECT

private slots:
    void largeModelAndCancellation()
    {
        QWidget window;
        LargeModel source;
        QTableView table(&window);
        table.setModel(&source);
        StringsFindBar bar(&table, 0, &window);
        bar.bindModel();
        bar.openFind();
        QLineEdit *query = bar.findChild<QLineEdit *>();
        QLabel *status = bar.findChild<QLabel *>();
        query->setText("last");
        QTest::keyClick(query, Qt::Key_Return);
        QTRY_COMPARE(status->text(), QString("1 / 1"));
        QVERIFY(source.readsAtYield > 0);
        QVERIFY(source.readsAtYield < source.rowCount());
        QCOMPARE(table.currentIndex().row(), source.rowCount() - 1);

        source.reads = 0;
        source.readsAtYield = 0;
        query->setText("other");
        QTRY_VERIFY(source.readsAtYield > 0);
        query->clear();
        const int stoppedAt = source.reads;
        QTest::qWait(100);
        QCOMPARE(source.reads, stoppedAt);
        QVERIFY(status->text().isEmpty());
    }

    void searchVisibleRows()
    {
        QDialog window;
        QVBoxLayout layout(&window);
        QStandardItemModel source(5, 2);
        const QStringList values = {"first", "Needle", "middle", "needle two", "end"};
        for (int i = 0; i < values.size(); ++i) {
            source.setData(source.index(i, 0), "needle");
            source.setData(source.index(i, 1), values.at(i));
        }
        QSortFilterProxyModel proxy;
        proxy.setSourceModel(&source);
        proxy.setFilterKeyColumn(1);
        QTableView table;
        table.setModel(&proxy);
        StringsFindBar bar(&table, 1, &window);
        bar.bindModel();
        QPushButton close("Close");
        close.setDefault(true);
        connect(&close, &QPushButton::clicked, &window, &QDialog::accept);
        layout.addWidget(&bar);
        layout.addWidget(&table);
        layout.addWidget(&close);
        window.show();
        table.setFocus();
        QTRY_VERIFY(table.hasFocus());
        QTest::keySequence(&table, QKeySequence::Find);
        QLineEdit *query = bar.findChild<QLineEdit *>();
        QLabel *status = bar.findChild<QLabel *>();
        QTRY_VERIFY(query->hasFocus());
        query->setText("needle");
        QTRY_COMPARE(status->text(), QString("1 / 2"));
        QCOMPARE(table.currentIndex(), proxy.index(1, 1));
        QCOMPARE(proxy.rowCount(), 5);
        QTest::keyClick(query, Qt::Key_Return);
        QCOMPARE(table.currentIndex().row(), 3);
        QTest::keyClick(query, Qt::Key_Return);
        QCOMPARE(table.currentIndex().row(), 1);
        QTest::keyClick(query, Qt::Key_Enter, Qt::ShiftModifier);
        QCOMPARE(table.currentIndex().row(), 3);
        QVERIFY(window.isVisible());

        bar.findChild<QCheckBox *>()->setChecked(true);
        QTRY_COMPARE(status->text(), QString("1 / 1"));
        QCOMPARE(table.currentIndex().row(), 3);
        bar.findChild<QCheckBox *>()->setChecked(false);
        proxy.sort(1, Qt::DescendingOrder);
        QTRY_COMPARE(status->text(), QString("1 / 2"));
        QCOMPARE(table.currentIndex().data().toString(), QString("needle two"));
        QTest::keySequence(query, QKeySequence::FindNext);
        QCOMPARE(table.currentIndex().data().toString(), QString("Needle"));
        QTest::keySequence(query, QKeySequence::FindPrevious);
        QCOMPARE(table.currentIndex().data().toString(), QString("needle two"));
        proxy.setFilterFixedString("two");
        QTRY_COMPARE(status->text(), QString("1 / 1"));
        QCOMPARE(proxy.rowCount(), 1);
        query->setText("absent");
        QTRY_COMPARE(status->text(), QString("No matches"));
        QCOMPARE(proxy.rowCount(), 1);
        proxy.setFilterFixedString("");
        source.setData(source.index(2, 1), "absent");
        QTRY_COMPARE(status->text(), QString("1 / 1"));
        QCOMPARE(proxy.mapToSource(table.currentIndex()), source.index(2, 1));
        query->clear();
        QVERIFY(status->text().isEmpty());
        QTest::keyClick(query, Qt::Key_Escape);
        QVERIFY(bar.isHidden());
        QVERIFY(window.isVisible());
        QVERIFY(table.hasFocus());
    }

    void reloadAndUnicode()
    {
        QWidget window;
        QTableView table(&window);
        QStandardItemModel source;
        QSortFilterProxyModel proxy;
        proxy.setSourceModel(&source);
        table.setModel(&proxy);
        StringsFindBar bar(&table, 0, &window);
        bar.bindModel();
        bar.openFind();
        QLineEdit *query = bar.findChild<QLineEdit *>();
        QLabel *status = bar.findChild<QLabel *>();
        query->setText(QStringLiteral("\u0422\u0435\u0441\u0442"));
        QTRY_COMPARE(status->text(), QString("No matches"));
        source.appendRow(new QStandardItem(QString(16000, 'a') + QStringLiteral("\U0001F600\u0442\u0435\u0441\u0442")));
        QTRY_COMPARE(status->text(), QString("1 / 1"));
        QCOMPARE(table.currentIndex().row(), 0);
        source.clear();
        QTRY_COMPARE(status->text(), QString("No matches"));
        source.appendRow(new QStandardItem("replacement"));
        query->setText("rep");
        query->setText("missing");
        QTRY_COMPARE(status->text(), QString("No matches"));
    }
};

QTEST_MAIN(FindTest)
#include "test_stringsfindbar.moc"
