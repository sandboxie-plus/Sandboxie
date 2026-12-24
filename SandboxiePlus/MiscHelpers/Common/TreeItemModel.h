#pragma once
#include "TreeViewEx.h"

#include "Common.h"

#include "../guihelpers_global.h"


class GUIHELPERS_EXPORT CTreeItemModel : public QAbstractItemModelEx
{
    Q_OBJECT

public:
    CTreeItemModel(QObject *parent = 0);
	virtual ~CTreeItemModel();

	void			SetTree(bool bTree)				{ m_bTree = bTree; }
	bool			IsTree() const					{ return m_bTree; }
	void			SetUseIcons(bool bUseIcons)		{ m_bUseIcons = bUseIcons; }
	static void		SetDarkMode(bool bDark)			{ m_DarkMode = bDark;}
	static bool		GetDarkMode()					{ return m_DarkMode;}

	//void			CountItems();
	QModelIndex		FindIndex(const QVariant& ID);
	void			RemoveIndex(const QModelIndex &index);
	int				Count() const					{ return m_Map.count(); }

	QVariant		GetItemID(const QModelIndex& index) const;

	virtual	QVariant Data(const QModelIndex &index, int role, int section) const;

	// derived functions
    virtual QVariant		data(const QModelIndex &index, int role) const;
	virtual bool			setData(const QModelIndex &index, const QVariant &value, int role);
    virtual Qt::ItemFlags	flags(const QModelIndex &index) const;
    virtual QModelIndex		index(int row, int column, const QModelIndex &parent = QModelIndex()) const;
    virtual QModelIndex		parent(const QModelIndex &index) const;
    virtual int				rowCount(const QModelIndex &parent = QModelIndex()) const;
	virtual int				columnCount(const QModelIndex &parent = QModelIndex()) const = 0;
	virtual QVariant		headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const = 0;

public slots:
	virtual void			Clear();

signals:
	void			CheckChanged(const QModelIndex &index, bool State);
	void			ToolTipCallback(const QVariant& ID, QString& ToolTip) const;
	void			Updated();

protected:
	struct STreeNode
	{
		//
		// Sandboxie's models hand their nodes the model they belong to. Such a
		// node is recorded in the model for as long as it lives, and the
		// model then refuses an index whose node it does not know - a view
		// can still hold one after the node is gone. Nodes made without a
		// model are not recorded and not checked, which is how TaskExplorer
		// uses the class.
		//
		STreeNode(CTreeItemModel* pModel, const QVariant& Id) : STreeNode(Id) {
			Model = pModel;
			if (Model) {
				Model->m_Nodes.insert(this);
				Model->m_bTrackNodes = true;
			}
		}
		STreeNode(const QVariant& Id) {
			ID = Id;
			Parent = NULL;
			Row = 0;
			ChildrenChanged = false;
			//AllChildren = 0;

			Virtual = false;

			IsBold = false;
			IsGray = false;
			IsItalic = false;

			Model = NULL;
		}
		virtual ~STreeNode(){
			if (Model)
				Model->m_Nodes.remove(this);
		}

		QVariant			ID;

		STreeNode*			Parent;
		int					Row;
		QList<QVariant>		Path;
		QList<STreeNode*>	Children;
		bool				ChildrenChanged;
		//int				AllChildren;
		//QMap<QVariant, int>	Aux;
		bool				Virtual;

		QVariant			Icon;
		bool				IsBold;
		bool				IsGray;
		bool				IsItalic;
		struct SValue
		{
			QVariant Raw;
			QVariant SortKey;
			QVariant Formatted;
			QVariant ToolTip;
			QVariant Color;
		};
		QVector<SValue>		Values;
		CTreeItemModel*		Model;
	};

	// True for every node while nodes are not recorded, see STreeNode.
	bool				IsKnownNode(STreeNode* pNode) const { return !m_bTrackNodes || m_Nodes.contains(pNode); }
	QSet<STreeNode*>	m_Nodes;
	bool				m_bTrackNodes = false;

	virtual QVariant	NodeData(STreeNode* pNode, int role, int section) const;

	virtual STreeNode*	MkNode(const QVariant& Id) = 0;
	virtual void		FreeNode(STreeNode* pNode) { 
		foreach(STreeNode* pSubNode, pNode->Children)
			FreeNode(pSubNode);
		delete pNode; 
	}
	virtual STreeNode*	MkVirtualNode(const QVariant& Id, STreeNode* pParent);

	//
	// Whether a branch survives having nothing in it.
	//
	// A virtual node exists to hold things, so one that has ended up empty is
	// normally finished - that is what stops an account branch outliving its
	// last process. Some branches stand for something that is there whether or
	// not it currently has rows: a machine that has gone quiet still has to keep
	// the row you would disconnect it from.
	//
	// Asked of the id rather than tracked as state, so there is nothing to keep
	// in step with the model.
	//
	virtual bool		IsBranchPinned(const QVariant& Id) const { Q_UNUSED(Id); return false; }

	void			Sync(QMap<QList<QVariant>, QList<STreeNode*> >& New, QHash<QVariant, STreeNode*>& Old, QList<QModelIndex>* pNewBranches = NULL);
	void			Purge(STreeNode* pParent, const QModelIndex &parent, QHash<QVariant, STreeNode*>& Old);
	void			Fill(STreeNode* pParent, /*const QModelIndex &parent,*/ const QList<QVariant>& Paths, int PathsIndex, const QList<STreeNode*>& New, QList<QModelIndex>* pNewBranches);
	QModelIndex		Find(STreeNode* pParent, STreeNode* pNode) const;
	//int				CountItems(STreeNode* pRoot);

	virtual QVariant GetDefaultIcon() const { return QVariant(); }

	STreeNode*							m_Root;
	QHash<QVariant, STreeNode*>			m_Map;
	bool								m_bTree;
	bool								m_bUseIcons;

	static bool							m_DarkMode;
};

class GUIHELPERS_EXPORT CSimpleTreeModel : public CTreeItemModel
{
	Q_OBJECT

public:
	CSimpleTreeModel(QObject *parent = 0);
	virtual ~CSimpleTreeModel();
	
	void					Sync(const QMap<QVariant, QVariantMap>& List);

	void					AddColumn(const QString& Name, const QString& Key) { m_ColumnKeys.append(qMakePair(Name, Key)); }

	virtual int				columnCount(const QModelIndex &parent = QModelIndex()) const;
    virtual QVariant		headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const;

protected:
	virtual STreeNode*		MkNode(const QVariant& Id) { return new STreeNode(/*this,*/ Id); }
	virtual void			FreeNode(STreeNode* pNode) { delete pNode; }

	QList<QVariant>			MakePath(const QVariantMap& Cur, const QMap<QVariant, QVariantMap>& List);
	bool					TestPath(const QList<QVariant>& Path, const QVariantMap& Cur, const QMap<QVariant, QVariantMap>& List, int Index = 0);

	QList<QPair<QString, QString>> m_ColumnKeys;
};