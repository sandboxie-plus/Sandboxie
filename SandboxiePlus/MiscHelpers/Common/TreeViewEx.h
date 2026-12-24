#pragma once

#include <QStyledItemDelegate>

__inline size_t qHash( const QVariant & var )
{
    if ( !var.isValid() )
        return -1;

    switch ( var.typeId() )
    {
        case QMetaType::Int:        return qHash( var.toInt() );
        case QMetaType::UInt:       return qHash( var.toUInt() );
        case QMetaType::Bool:       return qHash( var.toUInt() );
        case QMetaType::Double:     return qHash( var.toUInt() );
        case QMetaType::LongLong:   return qHash( var.toLongLong() );
        case QMetaType::ULongLong:  return qHash( var.toULongLong() );
        case QMetaType::QString:    return qHash( var.toString() );
        case QMetaType::QChar:      return qHash( var.toChar() );
        case QMetaType::QStringList:return qHash( var.toString() );
        case QMetaType::QByteArray: return qHash( var.toByteArray() );
        default:                    break;
    }

    // fall back: try string conversion
    QString str = var.toString();
    if (!str.isEmpty())
        return qHash(str);

    return 0;
}

#include "../guihelpers_global.h"

class GUIHELPERS_EXPORT QAbstractItemModelEx : public QAbstractItemModel
{
    Q_OBJECT

public:
	QAbstractItemModelEx(QObject *parent = 0) : QAbstractItemModel(parent) {}
	virtual ~QAbstractItemModelEx() {}

	bool IsColumnEnabled(int column)
	{
		return !m_ColumnsOff.contains(column);
	}

	void SetColumnEnabled(int column, bool set)
	{
		if (!set)
			m_ColumnsOff.insert(column);
		else
			m_ColumnsOff.remove(column);
	}

protected:

	QSet<int>				m_ColumnsOff;
};

class GUIHELPERS_EXPORT QTreeViewEx : public QTreeView
{
	Q_OBJECT
public:
	QTreeViewEx(QWidget* parent = 0) : QTreeView(parent)
	{
		setUniformRowHeights(true);

		m_ColumnReset = 1;

		header()->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(header(), SIGNAL(customContextMenuRequested(const QPoint&)), this, SLOT(OnMenuRequested(const QPoint&)));

		m_pMenu = new QMenu(this);

		m_SelectionPending = false;
	}

	void SetEmptyDoubleClick(bool bSet) { m_bEmptyDoubleClick = bSet; }

	virtual void setSelectionModel(QItemSelectionModel* selectionModel)
	{
		disconnect(this, SLOT(OnCurrentChanged(QModelIndex, QModelIndex)));
		disconnect(this, SLOT(OnSelectionChanged(QItemSelection, QItemSelection)));

		if (selectionModel) {
			connect(selectionModel, SIGNAL(currentChanged(QModelIndex, QModelIndex)), this, SLOT(OnCurrentChanged(QModelIndex, QModelIndex)));
			connect(selectionModel, SIGNAL(selectionChanged(QItemSelection, QItemSelection)), SLOT(OnSelectionChanged(QItemSelection, QItemSelection)));
		}

		QTreeView::setSelectionModel(selectionModel);
	}

	void setColumnReset(int iMode)
	{
		m_ColumnReset = iMode;
	}

	void setColumnFixed(int column, bool fixed)
	{
		if (fixed)
			m_FixedColumns.insert(column);
		else
			m_FixedColumns.remove(column);
	}

	bool isColumnFixed(int column) const
	{
		return m_FixedColumns.contains(column);
	}

	QModelIndexList selectedRows() const
	{
		int Column = 0;
		QAbstractItemModel* pModel = model();
		for (int i = 0; i < pModel->columnCount(); i++)
		{
			if (!isColumnHidden(i))
			{
				Column = i;
				break;
			}
		}

		QModelIndexList IndexList;
		foreach(const QModelIndex & Index, selectedIndexes())
		{
			if (Index.column() == Column)
				IndexList.append(Index);
		}
		return IndexList;
	}

	template<class T>
	void StartUpdatingWidgets(T& OldMap, T& Map)
	{
		for (typename T::iterator I = Map.begin(); I != Map.end();)
		{
			if (I.value().first == NULL)
				I = Map.erase(I);
			else
			{
				OldMap.insert(I.key(), I.value());
				I++;
			}
		}
	}

	template<class T>
	void EndUpdatingWidgets(T& OldMap, T& Map)
	{
		for (typename T::iterator I = OldMap.begin(); I != OldMap.end(); I++)
		{
			Map.remove(I.key());
			if (I.value().second.isValid())
				setIndexWidget(I.value().second, NULL);
		}
	}

	bool restoreState(const QByteArray& state)
	{
		bool bRet = header()->restoreState(state);

		SyncColumnsWithModel();

		return bRet;
	}

	QByteArray saveState() const
	{
		return header()->saveState();
	}

	QAbstractItemModelEx* modelEx() const
	{
		QAbstractItemModelEx* pModel = qobject_cast<QAbstractItemModelEx*>(model());
		if (!pModel)
		{
			QSortFilterProxyModel* pProxyModel = qobject_cast<QSortFilterProxyModel*>(model());
			if (pProxyModel)
				pModel = qobject_cast<QAbstractItemModelEx*>(pProxyModel->sourceModel());
		}
		return pModel;
	}

	void SetColumnHidden(int column, bool hide, bool fixed = false)
	{
		if (!fixed && isColumnFixed(column))
			return; // can not change fixed columns

		setColumnHidden(column, hide);

		if (QAbstractItemModelEx* pModel = modelEx())
			pModel->SetColumnEnabled(column, !hide);

		if (fixed)
			setColumnFixed(column, true);

		emit ColumnChanged(column, !hide);
	}

	static QString m_ResetColumns;

signals:
	void ColumnChanged(int column, bool visible);
	void ResetColumns();

	void SelectionChanged(const QModelIndexList& Selection);

public slots:
	void SyncColumnsWithModel()
	{
		if (QAbstractItemModelEx* pModel = modelEx())
		{
			for (int i = 0; i < pModel->columnCount(); i++)
				pModel->SetColumnEnabled(i, !isColumnHidden(i));
		}
	}

	void OnResetColumns()
	{
		QAbstractItemModel* pModel = model();
		for (int i = 0; i < pModel->columnCount(); i++) {
			SetColumnHidden(i, false);
			QTreeView::resizeColumnToContents(i);
		}
	}

private slots:
	void OnMenuRequested(const QPoint& point)
	{
		QAbstractItemModel* pModel = model();

		if (m_pMenu->actions().isEmpty())
		{
			for (int i = 0; i < pModel->columnCount(); i++)
			{
				QString Label = pModel->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
				if (Label.isEmpty() || m_FixedColumns.contains(i))
					continue;
				QAction* pAction = new QAction(Label, m_pMenu);
				pAction->setCheckable(true);
				pAction->setChecked(!isColumnHidden(i));
				connect(pAction, SIGNAL(triggered()), this, SLOT(OnMenu()));
				m_pMenu->addAction(pAction);
				m_Columns[pAction] = i;
			}

			if (m_ColumnReset)
			{
				m_pMenu->addSeparator();
				QAction* pAction = m_pMenu->addAction(m_ResetColumns);
				if (m_ColumnReset == 1)
					connect(pAction, SIGNAL(triggered()), this, SLOT(OnResetColumns()));
				else
					connect(pAction, SIGNAL(triggered()), this, SIGNAL(ResetColumns()));
			}
		}

		for (QMap<QAction*, int>::iterator I = m_Columns.begin(); I != m_Columns.end(); I++)
			I.key()->setChecked(!isColumnHidden(I.value()));

		m_pMenu->popup(QCursor::pos());
	}

	void OnMenu()
	{
		QAction* pAction = (QAction*)sender();
		int Column = m_Columns.value(pAction, -1);
		SetColumnHidden(Column, !pAction->isChecked());
	}

	void EmitSelectionChanged() { emit SelectionChanged(selectedRows()); m_SelectionPending = false; }

	void OnCurrentChanged(const QModelIndex& current, const QModelIndex& previous) { ScheduleSelectionChanged(); }
	void OnSelectionChanged(const QItemSelection& selected, const QItemSelection& deselected) { if (!selected.isEmpty()) ScheduleSelectionChanged(); }

protected:

	//
	// A double click beside the rows. Qt reports none; Sandboxie's box list
	// wants one, with an invalid index, to open its "new box" dialog. Off
	// unless asked for, so a view that takes every double click for a row
	// keeps being right.
	//
	void mouseDoubleClickEvent(QMouseEvent* event) override
	{
		if (m_bEmptyDoubleClick && !indexAt(event->pos()).isValid()) {
			emit doubleClicked(QModelIndex());
			return;
		}

		QTreeView::mouseDoubleClickEvent(event);
	}

	void ScheduleSelectionChanged()
	{
		if (!m_SelectionPending) {
			m_SelectionPending = true;
			QTimer::singleShot(100, this, SLOT(EmitSelectionChanged()));
		}
	}

	QMenu*				m_pMenu;
	QMap<QAction*, int>	m_Columns;
	QSet<int>			m_FixedColumns;
	int					m_ColumnReset;
	bool				m_SelectionPending;
	bool				m_bEmptyDoubleClick = false;
};

class GUIHELPERS_EXPORT QStyledItemDelegateMaxH : public QStyledItemDelegate
{
    Q_OBJECT
public:
    QStyledItemDelegateMaxH(int MaxHeight, QObject *parent = 0)
        : QStyledItemDelegate(parent) {m_MaxHeight = MaxHeight;}
	
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
	{
		QSize size = QStyledItemDelegate::sizeHint(option, index);
		size.setHeight(m_MaxHeight);
		return size;
	}

	int m_MaxHeight;
};

class GUIHELPERS_EXPORT CStyledGridItemDelegate : public QStyledItemDelegateMaxH
{
public:
	explicit CStyledGridItemDelegate(int MaxHeight, QObject * parent = 0) : CStyledGridItemDelegate(MaxHeight, false, parent) { }
	explicit CStyledGridItemDelegate(int MaxHeight, QColor Color, QObject * parent = 0) : CStyledGridItemDelegate(MaxHeight, Color, false, parent) { }
	explicit CStyledGridItemDelegate(int MaxHeight, bool Tree, QObject * parent = 0) : CStyledGridItemDelegate(MaxHeight, QColor(Qt::darkGray), false, parent) { }
	explicit CStyledGridItemDelegate(int MaxHeight, QColor Color, bool Tree, QObject * parent = 0) : QStyledItemDelegateMaxH(MaxHeight, parent) { 
		m_Color = Color;  
		m_Tree = Tree; 
		m_Grid = true;
	}
 
	void paint(QPainter * painter, const QStyleOptionViewItem & option, const QModelIndex & index ) const
    {
		QStyledItemDelegate::paint(painter, option, index);

		if (m_Grid)
		{
			painter->save();
			painter->setPen(m_Color);
			//painter->drawRect(option.rect);
			//painter->drawLine(option.rect.left(), option.rect.top(), option.rect.right(), option.rect.top());
			painter->drawLine(option.rect.right(), option.rect.top(), option.rect.right(), option.rect.bottom());
			painter->drawLine(option.rect.left() + (m_Tree && index.column() == 0 ? 24 : 0), option.rect.bottom(), option.rect.right(), option.rect.bottom());
			painter->restore();
		}
    }

	bool m_Grid;
	bool m_Tree;
	QColor m_Color;
};