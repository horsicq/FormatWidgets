// SPDX-License-Identifier: MIT
// Author: horsicq <horsicq@gmail.com>
#ifndef STRINGSFINDBAR_H
#define STRINGSFINDBAR_H

#include <QTimer>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QShortcut;
class QTableView;
class QToolButton;

class StringsFindBar final : public QWidget {
    Q_OBJECT

public:
    StringsFindBar(QTableView *pTable, int nColumn, QWidget *pParent);
    void openFind();
    void bindModel();

protected:
    bool eventFilter(QObject *pObject, QEvent *pEvent) override;

private:
    void closeFind();
    void restart();
    void searchBatch();
    void navigate(bool bPrevious);
    void selectRow(int nRow);
    void updateStatus();

    QTableView *m_pTable;
    int m_nColumn;
    QLineEdit *m_pQuery;
    QCheckBox *m_pMatchCase;
    QLabel *m_pStatus;
    QToolButton *m_pPrevious;
    QToolButton *m_pNext;
    QShortcut *m_pEscape;
    QTimer m_timer;
    QVector<int> m_rows;
    int m_nRow = 0;
    int m_nPendingStep = 0;
};

#endif
