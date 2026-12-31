// SPDX-License-Identifier: MIT
// Author: horsicq <horsicq@gmail.com>
#include "stringsfindbar.h"

#include <algorithm>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QShortcut>
#include <QStyle>
#include <QTableView>
#include <QToolButton>

StringsFindBar::StringsFindBar(QTableView *pTable, int nColumn, QWidget *pParent) : QWidget(pParent), m_pTable(pTable), m_nColumn(nColumn)
{
    QHBoxLayout *pLayout = new QHBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);
    m_pQuery = new QLineEdit(this);
    m_pQuery->setPlaceholderText(tr("Find in strings"));
    m_pQuery->setClearButtonEnabled(true);
    m_pQuery->installEventFilter(this);
    m_pMatchCase = new QCheckBox(tr("Match case"), this);
    m_pStatus = new QLabel(this);
    m_pPrevious = new QToolButton(this);
    m_pNext = new QToolButton(this);
    QToolButton *pClose = new QToolButton(this);
    m_pPrevious->setArrowType(Qt::UpArrow);
    m_pNext->setArrowType(Qt::DownArrow);
    m_pPrevious->setToolTip(tr("Previous match (Shift+Enter)"));
    m_pNext->setToolTip(tr("Next match (Enter)"));
    pClose->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    pClose->setToolTip(tr("Close find bar (Esc)"));
    for (QToolButton *pButton : {m_pPrevious, m_pNext, pClose}) {
        pButton->setAccessibleName(pButton->toolTip());
    }
    pLayout->addWidget(m_pQuery, 1);
    pLayout->addWidget(m_pStatus);
    pLayout->addWidget(m_pPrevious);
    pLayout->addWidget(m_pNext);
    pLayout->addWidget(m_pMatchCase);
    pLayout->addWidget(pClose);

    // Keep shortcuts local to the Strings pane, including its table and header.
    auto shortcut = [pParent](const QKeySequence &keys) {
        QShortcut *pShortcut = new QShortcut(keys, pParent);
        pShortcut->setContext(Qt::WidgetWithChildrenShortcut);
        return pShortcut;
    };
    connect(shortcut(QKeySequence::Find), &QShortcut::activated, this, &StringsFindBar::openFind);
    connect(shortcut(QKeySequence::FindNext), &QShortcut::activated, this, [this]() { navigate(false); });
    connect(shortcut(QKeySequence::FindPrevious), &QShortcut::activated, this, [this]() { navigate(true); });
    m_pEscape = shortcut(QKeySequence(Qt::Key_Escape));
    m_pEscape->setEnabled(false);
    connect(m_pEscape, &QShortcut::activated, this, &StringsFindBar::closeFind);
    connect(pClose, &QToolButton::clicked, this, &StringsFindBar::closeFind);
    connect(m_pPrevious, &QToolButton::clicked, this, [this]() { navigate(true); });
    connect(m_pNext, &QToolButton::clicked, this, [this]() { navigate(false); });
    connect(m_pQuery, &QLineEdit::textChanged, this, &StringsFindBar::restart);
    connect(m_pMatchCase, &QCheckBox::toggled, this, &StringsFindBar::restart);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &StringsFindBar::searchBatch);
    hide();
}

void StringsFindBar::bindModel()
{
    QAbstractItemModel *pModel = m_pTable->model();
    // XTableView can reuse its proxy, but replaces the selection model on reload.
    connect(pModel, &QAbstractItemModel::modelReset, this, &StringsFindBar::restart, Qt::UniqueConnection);
    connect(pModel, &QAbstractItemModel::layoutChanged, this, &StringsFindBar::restart, Qt::UniqueConnection);
    connect(pModel, &QAbstractItemModel::rowsInserted, this, &StringsFindBar::restart, Qt::UniqueConnection);
    connect(pModel, &QAbstractItemModel::rowsRemoved, this, &StringsFindBar::restart, Qt::UniqueConnection);
    connect(pModel, &QAbstractItemModel::dataChanged, this, &StringsFindBar::restart, Qt::UniqueConnection);
    connect(m_pTable->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &StringsFindBar::updateStatus, Qt::UniqueConnection);
    restart();
}

void StringsFindBar::openFind()
{
    if (isHidden()) {
        show();
        m_pEscape->setEnabled(true);
        restart();
    }
    m_pQuery->setFocus();
    m_pQuery->selectAll();
}

void StringsFindBar::closeFind()
{
    hide();
    m_pEscape->setEnabled(false);
    m_timer.stop();
    m_rows = QVector<int>();
    m_pTable->setFocus();
}

bool StringsFindBar::eventFilter(QObject *pObject, QEvent *pEvent)
{
    if ((pObject == m_pQuery) && (pEvent->type() == QEvent::KeyPress)) {
        QKeyEvent *pKey = static_cast<QKeyEvent *>(pEvent);
        if ((pKey->key() == Qt::Key_Return) || (pKey->key() == Qt::Key_Enter)) {
            navigate(pKey->modifiers().testFlag(Qt::ShiftModifier));
            return true;  // Do not trigger the enclosing dialog's default button.
        }
    }
    return QWidget::eventFilter(pObject, pEvent);
}

void StringsFindBar::restart()
{
    m_timer.stop();
    m_rows.clear();
    m_nRow = 0;
    m_nPendingStep = 0;
    if (!isHidden() && !m_pQuery->text().isEmpty() && m_pTable->model()) {
        m_timer.start(80);
    }
    updateStatus();
}

void StringsFindBar::searchBatch()
{
    QAbstractItemModel *pModel = m_pTable->model();
    if (!pModel || isHidden()) {
        return;
    }

    // Only the GUI thread may read the live proxy. Yield regularly even for
    // queries with no hits, and store just row numbers in current view order.
    const QString sText = m_pQuery->text();
    const Qt::CaseSensitivity cs = m_pMatchCase->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const int nCount = pModel->rowCount();
    QElapsedTimer elapsed;
    elapsed.start();
    const bool bFirst = m_rows.isEmpty();
    while (m_nRow < nCount) {
        const QModelIndex index = pModel->index(m_nRow, m_nColumn);
        if (index.data().toString().contains(sText, cs)) {
            m_rows.append(m_nRow);
        }
        ++m_nRow;
        if (elapsed.elapsed() >= 6) {
            break;
        }
    }

    if (m_nRow < nCount) {
        m_timer.start(0);
    }
    if (bFirst && !m_rows.isEmpty() && !m_nPendingStep) {
        selectRow(m_rows.first());
    }
    if (m_nPendingStep) {
        navigate(m_nPendingStep < 0);
    }
    updateStatus();
}

void StringsFindBar::navigate(bool bPrevious)
{
    if (isHidden() || m_pQuery->text().isEmpty()) {
        openFind();
        return;
    }

    const int nCurrent = m_pTable->currentIndex().row();
    auto it = bPrevious ? std::lower_bound(m_rows.cbegin(), m_rows.cend(), nCurrent)
                        : std::upper_bound(m_rows.cbegin(), m_rows.cend(), nCurrent);
    // A previous match beyond the scanned prefix or a wrap may still change.
    if (m_timer.isActive() && (bPrevious ? ((it == m_rows.cbegin()) || (nCurrent > m_nRow)) : (it == m_rows.cend()))) {
        m_nPendingStep = bPrevious ? -1 : 1;
        return;
    }
    m_nPendingStep = 0;
    if (!m_rows.isEmpty()) {
        if (bPrevious) {
            it = (it == m_rows.cbegin() ? m_rows.cend() : it) - 1;
        } else if (it == m_rows.cend()) {
            it = m_rows.cbegin();
        }
        selectRow(*it);
    }
}

void StringsFindBar::selectRow(int nRow)
{
    const QModelIndex index = m_pTable->model()->index(nRow, m_nColumn);
    m_pTable->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    m_pTable->scrollTo(index, QAbstractItemView::PositionAtCenter);
}

void StringsFindBar::updateStatus()
{
    const bool bSearching = m_timer.isActive();
    const bool bCanFind = !m_rows.isEmpty() || bSearching;
    m_pPrevious->setEnabled(bCanFind);
    m_pNext->setEnabled(bCanFind);
    if (isHidden() || m_pQuery->text().isEmpty()) {
        m_pStatus->clear();
    } else if (bSearching) {
        m_pStatus->setText(tr("Searching..."));
    } else if (m_rows.isEmpty()) {
        m_pStatus->setText(tr("No matches"));
    } else {
        const int nCurrent = m_pTable->currentIndex().row();
        const auto it = std::lower_bound(m_rows.cbegin(), m_rows.cend(), nCurrent);
        const int nPosition = ((it != m_rows.cend()) && (*it == nCurrent)) ? int(it - m_rows.cbegin()) + 1 : 0;
        m_pStatus->setText(tr("%1 / %2").arg(nPosition).arg(m_rows.size()));
    }
}
