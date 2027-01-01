/* Copyright (c) 2019-2026 hors<horsicq@gmail.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#include "searchstringswidget.h"
#include "stringsfindbar.h"

#include <limits>

#include "ui_searchstringswidget.h"

namespace {
// Save uses the table's display roles. Keep the value and numeric size intact
// and put the record limit in this view's Info column and tooltip.
class StringsResultModel final : public XModel_MSRecord {
public:
    using XModel_MSRecord::XModel_MSRecord;

    QVariant data(const QModelIndex &index, int nRole = Qt::DisplayRole) const override
    {
        if ((index.column() == COLUMN_INFO) && ((nRole == Qt::DisplayRole) || (nRole == Qt::ToolTipRole))) {
            const quint32 nSize = XModel_MSRecord::data(index, Qt::UserRole + USERROLE_SIZE).toUInt();
            const quint32 nMaxBytes = (std::numeric_limits<quint16>::max)();

            if (nSize >= nMaxBytes - 3) {
                const quint32 nType = XModel_MSRecord::data(index, Qt::UserRole + USERROLE_STRING1).toUInt();
                const bool bCutPair = (nType == XBinary::VT_U) && (nSize == nMaxBytes - 3) &&
                                      (XModel_MSRecord::data(index, Qt::UserRole + USERROLE_STRING2).toUInt() == XBinary::MS_RECORD::UTF16LE_PREFIX);
                if (bCutPair || ((nType == XBinary::VT_A) && (nSize == nMaxBytes)) || ((nType == XBinary::VT_U) && (nSize == nMaxBytes - 1))) {
                    const QString sType = XModel_MSRecord::data(index, Qt::DisplayRole).toString();

                    const quint32 nLimit = (nType == XBinary::VT_U) ? nMaxBytes - 1 : nMaxBytes;
                    return SearchStringsWidget::tr("Limit of %1 bytes reached. %2 text may be truncated.").arg(nLimit).arg(sType);
                }
            }
        }

        return XModel_MSRecord::data(index, nRole);
    }
};
}  // namespace

SearchStringsWidget::SearchStringsWidget(QWidget *pParent) : XShortcutsWidget(pParent), ui(new Ui::SearchStringsWidget)
{
    ui->setupUi(this);
    connect(ui->checkBoxUnicode, &QCheckBox::toggled, ui->checkBoxFullUnicode, &QWidget::setEnabled);

    m_pFindBar = new StringsFindBar(ui->tableViewResult, XModel_MSRecord::COLUMN_VALUE, this);
    ui->verticalLayout_5->insertWidget(1, m_pFindBar);
    ui->toolButtonFind->setToolTip(tr("Find in strings (%1)").arg(QKeySequence(QKeySequence::Find).toString(QKeySequence::NativeText)));
    connect(ui->toolButtonFind, &QToolButton::clicked, m_pFindBar, &StringsFindBar::openFind);

    addShortcut(X_ID_TABLE_FOLLOWIN_HEX, this, SLOT(_hex()));
    addShortcut(X_ID_TABLE_FOLLOWIN_DISASM, this, SLOT(_disasm()));
    addShortcut(X_ID_TABLE_DEMANGLE, this, SLOT(_demangle()));
    addShortcut(X_ID_TABLE_EDIT_STRING, this, SLOT(_editString()));

    XOptions::adjustToolButton(ui->toolButtonSave, XOptions::ICONTYPE_SAVE);
    XOptions::adjustToolButton(ui->toolButtonSearch, XOptions::ICONTYPE_SEARCH);

    ui->toolButtonSave->setToolTip(tr("Save"));
    ui->toolButtonSearch->setToolTip(tr("Search"));
    ui->comboBoxType->setToolTip(tr("Type"));
    ui->comboBoxMapMode->setToolTip(tr("Mode"));
    ui->checkBoxAnsi->setToolTip(QString("ANSI"));
    // ui->checkBoxUTF8->setToolTip(tr("UTF-8"));
    ui->checkBoxUnicode->setToolTip(QString("Unicode"));
    ui->checkBoxNullTerminated->setToolTip(tr("Null-terminated"));
    ui->checkBoxLinks->setToolTip(tr("Links"));
    ui->lineEditMask->setToolTip(tr("Mask"));
    ui->checkBoxRegExp->setToolTip(tr("Regular expression"));
    ui->spinBoxMinLength->setToolTip(tr("Min length"));
    ui->tableViewResult->setToolTip(tr("Result"));

    m_pDevice = nullptr;

    m_options.nBaseAddress = 0;
    m_bInit = false;
    m_options = {};

    ui->progressBarFilter->setValue(0);
    ui->progressBarFilter->setFormat("");

    ui->checkBoxNullTerminated->setEnabled(false);

    ui->lineEditMask->setEnabled(false);

    ui->checkBoxAnsi->setChecked(true);
    // ui->checkBoxUTF8->setChecked(false);
    ui->checkBoxUnicode->setChecked(true);
    ui->checkBoxNullTerminated->setChecked(false);

    ui->spinBoxMinLength->setMinimum(2);
    ui->spinBoxMinLength->setValue(5);

    // #if (QT_VERSION_MAJOR < 6) || defined(QT_CORE5COMPAT_LIB)
    //     ui->comboBoxANSICodec->addItem("");

    //     QList<QString> listCodePages = XOptions::getCodePages(false);

    //     qint32 nNumberOfRecords = listCodePages.count();

    //     for (qint32 i = 0; i < nNumberOfRecords; i++) {
    //         ui->comboBoxANSICodec->addItem(listCodePages.at(i));
    //     }
    // #endif

    // ui->tableViewResult->installEventFilter(this);

    setReadonly(true);
}

SearchStringsWidget::~SearchStringsWidget()
{
    delete ui;
}

void SearchStringsWidget::setData(QIODevice *pDevice, XBinary::FT fileType, OPTIONS options, bool bAuto)
{
    this->m_pDevice = pDevice;

    XBinary::FT _fileType = XFormats::setFileTypeComboBox(fileType, m_pDevice, ui->comboBoxType);
    XFormats::getMapModesList(_fileType, ui->comboBoxMapMode);

    ui->checkBoxAnsi->setChecked(options.bAnsi);
    // ui->checkBoxUTF8->setChecked(options.bUTF8);
    ui->checkBoxUnicode->setChecked(options.bUnicode);
    ui->checkBoxNullTerminated->setChecked(options.bNullTerminated);
    ui->checkBoxLinks->setChecked(options.bLinks);

    if (options.nMinLenght > 0) {
        ui->spinBoxMinLength->setValue(options.nMinLenght);
    }

    ui->lineEditMask->setText(options.sMask);

    m_bInit = false;

    // ui->tableViewResult->setModel(nullptr);

    m_options = options;

    if (m_options.nBaseAddress == -1) {
        m_options.nBaseAddress = 0;
    }

    if (bAuto) {
        search();
    }
}

QIODevice *SearchStringsWidget::getDevice()
{
    return m_pDevice;
}

void SearchStringsWidget::reload()
{
    search();
}

bool SearchStringsWidget::getInitStatus()
{
    return m_bInit;
}

void SearchStringsWidget::adjustView()
{
    getGlobalOptions()->adjustWidget(this, XOptions::ID_VIEW_FONT_CONTROLS);
    getGlobalOptions()->adjustTableView(ui->tableViewResult, XOptions::ID_VIEW_FONT_TABLEVIEWS);
    ui->tableViewResult->adjust();
}

void SearchStringsWidget::reloadData(bool bSaveSelection)
{
    Q_UNUSED(bSaveSelection)
    search();
}

void SearchStringsWidget::on_toolButtonSave_clicked()
{
    XShortcutsWidget::saveTableModel(ui->tableViewResult->getProxyModel(), XBinary::getResultFileName(m_pDevice, QString("%1.txt").arg(tr("Strings"))));
}

void SearchStringsWidget::on_toolButtonSearch_clicked()
{
    search();
}

void SearchStringsWidget::on_tableViewResult_customContextMenuRequested(const QPoint &pos)
{
    QMenu contextMenu(this);

    QList<XShortcuts::MENUITEM> listMenuItems;

    getShortcuts()->_addMenuItem_CopyRow(&listMenuItems, ui->tableViewResult);

    if (m_options.bMenu_Hex) {
        getShortcuts()->_addMenuItem(&listMenuItems, X_ID_TABLE_FOLLOWIN_HEX, this, SLOT(_hex()), XShortcuts::GROUPID_FOLLOWIN);
    }

    if (m_options.bMenu_Disasm) {
        getShortcuts()->_addMenuItem(&listMenuItems, X_ID_TABLE_FOLLOWIN_DISASM, this, SLOT(_disasm()), XShortcuts::GROUPID_FOLLOWIN);
    }

    if (m_options.bMenu_Demangle) {
        getShortcuts()->_addMenuItem(&listMenuItems, X_ID_TABLE_DEMANGLE, this, SLOT(_demangle()), XShortcuts::GROUPID_NONE);
    }

    if (!isReadonly()) {
        getShortcuts()->_addMenuItem(&listMenuItems, X_ID_TABLE_EDIT_STRING, this, SLOT(_editString()), XShortcuts::GROUPID_EDIT);
    }

    getShortcuts()->adjustContextMenu(&contextMenu, &listMenuItems);

    contextMenu.exec(ui->tableViewResult->viewport()->mapToGlobal(pos));
}

void SearchStringsWidget::_hex()
{
    if (m_options.bMenu_Hex) {
        qint32 nRow = ui->tableViewResult->currentIndex().row();

        if ((nRow != -1) && (m_listRecords.count())) {
            QModelIndex index = ui->tableViewResult->currentIndex().sibling(nRow, XModel_MSRecord::COLUMN_NUMBER);

            if (!index.isValid()) {
                return;
            }

            qint64 nOffset = ui->tableViewResult->model()->data(index, Qt::UserRole + XModel_MSRecord::USERROLE_OFFSET).toLongLong();
            qint64 nSize = ui->tableViewResult->model()->data(index, Qt::UserRole + XModel_MSRecord::USERROLE_SIZE).toLongLong();

            XIODevice *pSubDevice = dynamic_cast<XIODevice *>(m_pDevice);

            if (pSubDevice) {
                nOffset += pSubDevice->getInitLocation();
            }

            emit followLocation(nOffset, XBinary::LT_OFFSET, nSize, XOptions::WIDGETTYPE_HEX);
        }
    }
}

void SearchStringsWidget::_disasm()
{
    if (m_options.bMenu_Disasm) {
        qint32 nRow = ui->tableViewResult->currentIndex().row();

        if ((nRow != -1) && (m_listRecords.count())) {
            QModelIndex index = ui->tableViewResult->currentIndex().sibling(nRow, XModel_MSRecord::COLUMN_NUMBER);

            if (!index.isValid()) {
                return;
            }

            qint64 nOffset = ui->tableViewResult->model()->data(index, Qt::UserRole + XModel_MSRecord::USERROLE_OFFSET).toLongLong();

            emit followLocation(nOffset, XBinary::LT_OFFSET, 0, XOptions::WIDGETTYPE_DISASM);
        }
    }
}

void SearchStringsWidget::_demangle()
{
    if (m_options.bMenu_Disasm) {
        qint32 nRow = ui->tableViewResult->currentIndex().row();

        if ((nRow != -1) && (m_listRecords.count())) {
            QModelIndex index = ui->tableViewResult->currentIndex().sibling(nRow, XModel_MSRecord::COLUMN_VALUE);

            if (!index.isValid()) {
                return;
            }

            QString sString = ui->tableViewResult->model()->data(index).toString();

            emit showDemangle(sString);
        }
    }
}

void SearchStringsWidget::_editString()
{
    if (!isReadonly()) {
        qint32 nRow = ui->tableViewResult->currentIndex().row();

        if ((nRow != -1) && (m_listRecords.count())) {
            QModelIndex currentIndex = ui->tableViewResult->currentIndex();
            QModelIndex indexNumber = currentIndex.sibling(nRow, XModel_MSRecord::COLUMN_NUMBER);
            // QModelIndex indexOffset = ui->tableViewResult->selectionModel()->selectedIndexes().at(MultiSearch::COLUMN_STRING_OFFSET);
            QModelIndex indexSize = currentIndex.sibling(nRow, XModel_MSRecord::COLUMN_SIZE);
            QModelIndex indexType = currentIndex.sibling(nRow, XModel_MSRecord::COLUMN_INFO);
            QModelIndex indexValue = currentIndex.sibling(nRow, XModel_MSRecord::COLUMN_VALUE);

            if (!indexNumber.isValid() || !indexSize.isValid() || !indexType.isValid() || !indexValue.isValid()) {
                return;
            }

            DialogEditString::DATA_STRUCT dataStruct = {};

            dataStruct.nOffset = ui->tableViewResult->model()->data(indexNumber, Qt::UserRole + XModel_MSRecord::USERROLE_OFFSET).toLongLong();
            dataStruct.nSize = ui->tableViewResult->model()->data(indexNumber, Qt::UserRole + XModel_MSRecord::USERROLE_SIZE).toLongLong();
            dataStruct.nMaxSize = dataStruct.nSize;
            dataStruct.valueType = (XBinary::VT)(ui->tableViewResult->model()->data(indexNumber, Qt::UserRole + XModel_MSRecord::USERROLE_STRING1).toLongLong());
            dataStruct.bIsNullTerminated = false;

            const qint64 nTerminatorSize = (dataStruct.valueType == XBinary::VT_U) ? 2 : 1;
            if (m_pDevice && (dataStruct.nOffset >= 0) && (dataStruct.nSize >= 0) && (dataStruct.nOffset <= m_pDevice->size()) &&
                (dataStruct.nSize <= m_pDevice->size() - dataStruct.nOffset) && (nTerminatorSize <= m_pDevice->size() - dataStruct.nOffset - dataStruct.nSize)) {
                const QByteArray baTerminator = XBinary::read_array(m_pDevice, dataStruct.nOffset + dataStruct.nSize, nTerminatorSize);
                if (baTerminator == QByteArray(nTerminatorSize, '\0')) {
                    dataStruct.bIsNullTerminated = true;
                    dataStruct.nMaxSize += nTerminatorSize;
                }
            }

            dataStruct.sString = ui->tableViewResult->model()->data(indexValue).toString();
            const qint32 nRecordIndex = ui->tableViewResult->model()->data(indexNumber, Qt::UserRole + XModel_MSRecord::USERROLE_ORIGINDEX).toInt();

            if ((nRecordIndex < 0) || (nRecordIndex >= m_listRecords.size())) {
                return;
            }

            DialogEditString dialogEditString(this, m_pDevice, &dataStruct);
            dialogEditString.setGlobal(getShortcuts(), getGlobalOptions());

            if (dialogEditString.exec() == QDialog::Accepted)  // TODO use status
            {
                bool bSuccess = false;
                bool bRestoredAfterFailure = false;
                bool bDeviceMayHaveChanged = false;
                const QByteArray baEncoded = XBinary::getStringData(dataStruct.valueType, dataStruct.sString, dataStruct.bIsNullTerminated);
                QByteArray baOriginal;
                XSortFilterProxyModel *pProxyModel = ui->tableViewResult->getProxyModel();
                XModel_MSRecord *pMSModel = pProxyModel ? dynamic_cast<XModel_MSRecord *>(pProxyModel->sourceModel()) : nullptr;

                if ((dataStruct.nOffset >= 0) && (baEncoded.size() <= m_pDevice->size() - dataStruct.nOffset)) {
                    baOriginal = XBinary::read_array(m_pDevice, dataStruct.nOffset, baEncoded.size());
                }

                if ((dataStruct.nSize >= 0) && (dataStruct.nSize <= (std::numeric_limits<quint16>::max)()) && pMSModel && (baOriginal.size() == baEncoded.size()) &&
                    XBinary::saveBackup(XBinary::getBackupDevice(getDevice()))) {
                    const qint64 nWritten = XBinary::write_array(m_pDevice, dataStruct.nOffset, baEncoded);
                    if (nWritten == baEncoded.size()) {
                        bSuccess = pMSModel->updateStringRecord(nRecordIndex, dataStruct.nSize, dataStruct.valueType, dataStruct.sString);
                        if (bSuccess) {
                            pProxyModel->invalidate();
                            ui->tableViewResult->viewport()->update();
                        } else {
                            bDeviceMayHaveChanged = true;
                            pMSModel->invalidateStringRecord(nRecordIndex);
                        }
                    } else if (nWritten > 0) {
                        bRestoredAfterFailure = (XBinary::write_array(m_pDevice, dataStruct.nOffset, baOriginal) == baOriginal.size());
                        if (!bRestoredAfterFailure) {
                            bDeviceMayHaveChanged = true;
                            pMSModel->invalidateStringRecord(nRecordIndex);
                            pProxyModel->invalidate();
                            ui->tableViewResult->viewport()->update();
                        }
                    }
                }

                if (bSuccess) {
                    emit dataChanged(dataStruct.nOffset, baEncoded.size());
                } else {
                    if (bDeviceMayHaveChanged) {
                        emit dataChanged(dataStruct.nOffset, baEncoded.size());
                    }
                    QMessageBox::critical(
                        XOptions::getMainWidget(this), tr("Error"),
                        (bDeviceMayHaveChanged ? tr("Cannot save file and could not fully restore the original bytes.")
                                               : (bRestoredAfterFailure ? tr("Cannot save file; the original bytes were restored.") : tr("Cannot save file"))) +
                            QString(": %1").arg(XBinary::getBackupFileName(XBinary::getBackupDevice(getDevice()))));
                }
            }
        }
    }
}

void SearchStringsWidget::search()
{
    if (m_pDevice) {
        m_options.bAnsi = ui->checkBoxAnsi->isChecked();
        // g_options.bUTF8 = ui->checkBoxUTF8->isChecked();
        m_options.bUnicode = ui->checkBoxUnicode->isChecked();
        m_options.bNullTerminated = ui->checkBoxNullTerminated->isChecked();
        // g_options.sANSICodec = ui->comboBoxANSICodec->currentText();
        m_options.nMinLenght = ui->spinBoxMinLength->value();
        m_options.bLinks = ui->checkBoxLinks->isChecked();
        m_options.sMask = ui->lineEditMask->text().trimmed();

        if (m_options.bAnsi || m_options.bUnicode) {
            XBinary::FT fileType = (XBinary::FT)(ui->comboBoxType->currentData().toInt());
            XBinary::MAPMODE mapMode = (XBinary::MAPMODE)(ui->comboBoxMapMode->currentData().toInt());

            MultiSearch::OPTIONS options = {};

            options.bAnsi = m_options.bAnsi;
            // options.bUTF8 = g_options.bUTF8;
            options.bUnicode = m_options.bUnicode;
            options.bFullUnicode = ui->checkBoxFullUnicode->isChecked();
            options.bNullTerminated = m_options.bNullTerminated;
            // options.sANSICodec = g_options.sANSICodec;
            options.bLinks = m_options.bLinks;
            options.bMenu_Hex = m_options.bMenu_Hex;
            options.nMinLenght = m_options.nMinLenght;
            options.sMask = m_options.sMask;

            if (fileType == XBinary::FT_REGION) {
                options.memoryMap = XBinary(m_pDevice, true, m_options.nBaseAddress).getMemoryMap();
            } else {
                options.memoryMap = XFormats::getMemoryMap(fileType, mapMode, m_pDevice);
            }

            QWidget *pParent = XOptions::getMainWidget(this);

            ui->tableViewResult->clear();

            ui->progressBarFilter->setValue(0);
            ui->progressBarFilter->setFormat(tr("Searching") + QString("..."));

            MultiSearch multiSearch;
            XDialogProcess dsp(pParent, &multiSearch);
            dsp.setGlobal(getShortcuts(), getGlobalOptions());
            multiSearch.setSearchData(m_pDevice, &m_listRecords, options, MultiSearch::TYPE_STRINGS, dsp.getPdStruct());
            dsp.start();
            dsp.showDialogDelay();

            // DialogMultiSearchProcess dmp(pParent);
            // dmp.setGlobal(getShortcuts(), getGlobalOptions());
            // dmp.processModel(&listRecords, &g_pModel, options, MultiSearch::TYPE_STRINGS);
            // dmp.showDialogDelay();

            XModel_MSRecord *pModel = new StringsResultModel(m_pDevice, options.memoryMap, &m_listRecords, XBinary::VT_STRING, this);

            ui->tableViewResult->setCustomModel(pModel, true);
            m_pFindBar->bindModel();

            connect(ui->tableViewResult->selectionModel(), SIGNAL(selectionChanged(QItemSelection, QItemSelection)), this,
                    SLOT(on_tableViewSelection(QItemSelection, QItemSelection)));

            connect(ui->tableViewResult->getProxyModel(), SIGNAL(layoutChanged()), this, SLOT(onFilterUpdated()), Qt::UniqueConnection);

            ui->progressBarFilter->setValue(100);
            ui->progressBarFilter->setFormat((QString("%1 ") + tr("strings found")).arg(m_listRecords.count()));
        }

        m_bInit = true;
    }
}

void SearchStringsWidget::on_checkBoxAnsi_stateChanged(int nArg)
{
    Q_UNUSED(nArg)

    adjust();
}

// void SearchStringsWidget::on_checkBoxUTF8_stateChanged(int nArg)
// {
//     Q_UNUSED(nArg)

//     adjust();
// }

void SearchStringsWidget::on_checkBoxUnicode_stateChanged(int nArg)
{
    Q_UNUSED(nArg)

    adjust();
}

void SearchStringsWidget::adjust()
{
    bool bIsANSI = ui->checkBoxAnsi->isChecked();
    // bool bIsUTF8 = ui->checkBoxUTF8->isChecked();
    bool bIsUnicode = ui->checkBoxUnicode->isChecked();

    // ui->comboBoxANSICodec->setEnabled(bIsANSI);

    ui->checkBoxNullTerminated->setEnabled(bIsANSI | bIsUnicode);
}

void SearchStringsWidget::on_tableViewSelection(const QItemSelection &itemSelected, const QItemSelection &itemDeselected)
{
    Q_UNUSED(itemSelected)
    Q_UNUSED(itemDeselected)

    viewSelection();
}

void SearchStringsWidget::on_tableViewResult_clicked(const QModelIndex &index)
{
    Q_UNUSED(index)

    viewSelection();
}

void SearchStringsWidget::viewSelection()
{
    QItemSelectionModel *pSelectionModel = ui->tableViewResult->selectionModel();

    if (pSelectionModel) {
        QModelIndexList listIndexes = pSelectionModel->selectedIndexes();

        if (listIndexes.count()) {
            QModelIndex indexNumber = listIndexes.at(0).sibling(listIndexes.at(0).row(), XModel_MSRecord::COLUMN_NUMBER);

            if (!indexNumber.isValid()) {
                return;
            }

            XADDR nVirtualAddress = ui->tableViewResult->model()->data(indexNumber, Qt::UserRole + XModel_MSRecord::USERROLE_ADDRESS).toULongLong();
            qint64 nOffset = ui->tableViewResult->model()->data(indexNumber, Qt::UserRole + XModel_MSRecord::USERROLE_OFFSET).toULongLong();
            qint64 nSize = ui->tableViewResult->model()->data(indexNumber, Qt::UserRole + XModel_MSRecord::USERROLE_SIZE).toLongLong();

            if (nOffset != -1) {
                emit currentLocationChanged(nOffset, XBinary::LT_OFFSET, nSize);
            } else if (nVirtualAddress != (XADDR)-1) {
                emit currentLocationChanged(nVirtualAddress, XBinary::LT_ADDRESS, nSize);
            }
        }
    }
}

void SearchStringsWidget::on_comboBoxType_currentIndexChanged(int nIndex)
{
    Q_UNUSED(nIndex)

    XBinary::FT fileType = (XBinary::FT)(ui->comboBoxType->currentData().toInt());
    XFormats::getMapModesList(fileType, ui->comboBoxMapMode);
}

void SearchStringsWidget::on_lineEditMask_textChanged(const QString &sText)
{
    ui->toolButtonSearch->setEnabled(XBinary::isRegExpValid(sText.trimmed()));
}

void SearchStringsWidget::on_checkBoxRegExp_stateChanged(int nArg)
{
    Q_UNUSED(nArg)

    ui->lineEditMask->setEnabled(ui->checkBoxRegExp->isChecked());
}

void SearchStringsWidget::sortByColumn(qint32 nColumn, Qt::SortOrder order)
{
    QElapsedTimer timer;
    timer.start();

    XSortFilterProxyModel *pProxyModel = ui->tableViewResult->getProxyModel();

    if (pProxyModel) {
        ui->progressBarFilter->setFormat(tr("Sorting") + QString("..."));
        QApplication::setOverrideCursor(Qt::WaitCursor);

        XModel_MSRecord *pMSModel = dynamic_cast<XModel_MSRecord *>(pProxyModel->sourceModel());
        if (pMSModel && !pMSModel->isValueCacheValid() && (nColumn == XModel_MSRecord::COLUMN_VALUE)) {
            pMSModel->buildValueCache();
        }

        pProxyModel->sort(nColumn, order);

        ui->tableViewResult->viewport()->update();

        QApplication::restoreOverrideCursor();
    } else {
        ui->tableViewResult->sortByColumn(nColumn, order);
    }

    qint64 nElapsed = timer.elapsed();

    qint32 nTotal = m_listRecords.count();
    ui->progressBarFilter->setValue(100);
    ui->progressBarFilter->setFormat((QString("%1 ") + tr("strings found") + QString(" (%2 ") + tr("msec") + QString(")")).arg(nTotal).arg(nElapsed));

#ifdef QT_DEBUG
    qDebug("SearchStringsWidget::sortByColumn(%d) elapsed: %lld ms, rows: %d", nColumn, nElapsed, nTotal);
#endif
}

void SearchStringsWidget::setFilterForColumn(qint32 nColumn, bool bEnabled)
{
    ui->tableViewResult->setFilterEnabled(nColumn, bEnabled);
}

void SearchStringsWidget::setColumnFilterString(qint32 nColumn, const QString &sFilter)
{
    QElapsedTimer timer;
    timer.start();

    QApplication::setOverrideCursor(Qt::WaitCursor);
    ui->tableViewResult->setUpdatesEnabled(false);

    XSortFilterProxyModel *pProxyModel = ui->tableViewResult->getProxyModel();
    if (pProxyModel) {
        XModel_MSRecord *pMSModel = dynamic_cast<XModel_MSRecord *>(pProxyModel->sourceModel());
        if (pMSModel && !pMSModel->isValueCacheValid()) {
            pMSModel->buildValueCache();
        }
    }

    ui->tableViewResult->setColumnFilterString(nColumn, sFilter);

    ui->tableViewResult->setUpdatesEnabled(true);
    QApplication::restoreOverrideCursor();

    qint64 nElapsed = timer.elapsed();

    // Use model's visible row count to avoid triggering expensive proxy mapping rebuild
    qint32 nFiltered = 0;
    if (pProxyModel) {
        XModel_MSRecord *pMSModel2 = dynamic_cast<XModel_MSRecord *>(pProxyModel->sourceModel());
        if (pMSModel2) {
            nFiltered = pMSModel2->getVisibleRowCount();
        } else {
            nFiltered = pProxyModel->rowCount();
        }
    }
    qint32 nTotal = m_listRecords.count();

    ui->progressBarFilter->setValue(100);
    ui->progressBarFilter->setFormat((QString("%1 / %2 ") + tr("strings") + QString(" (%3 ") + tr("msec") + QString(")")).arg(nFiltered).arg(nTotal).arg(nElapsed));

#ifdef QT_DEBUG
    qDebug("SearchStringsWidget::setColumnFilterString(%d, \"%s\") elapsed: %lld ms, %d / %d", nColumn, sFilter.toUtf8().constData(), nElapsed, nFiltered, nTotal);
#endif
}

void SearchStringsWidget::onFilterUpdated()
{
    XSortFilterProxyModel *pProxyModel = ui->tableViewResult->getProxyModel();

    if (pProxyModel) {
        qint32 nFiltered = pProxyModel->rowCount();
        qint32 nTotal = m_listRecords.count();

        if (nFiltered == nTotal) {
            ui->progressBarFilter->setValue(100);
            ui->progressBarFilter->setFormat((QString("%1 ") + tr("strings found")).arg(nTotal));
        } else {
            qint32 nPercent = (nTotal > 0) ? ((nFiltered * 100) / nTotal) : 0;
            ui->progressBarFilter->setValue(nPercent);
            ui->progressBarFilter->setFormat((QString("%1 / %2 ") + tr("strings")).arg(nFiltered).arg(nTotal));
        }
    }
}
