#pragma once

#include "../../MiscHelpers/Common/Settings.h"
#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QCoreApplication>
#include <QEvent>
#include <QMenu>
#include <QMargins>
#include <QScrollBar>
#include <QTableView>
#include <QToolButton>

extern CSettings* theConf;

// Opt in per log view. Storage, batching and retention belong to the caller.
class CLogAutoScroll : public QObject
{
public:
	// Button avoidance applies to table views with entry widgets in column 0.
	CLogAutoScroll(QAbstractItemView* pView, QMenu* pMenu, bool bEnabled, const QIcon& Icon, bool bAvoidRowButtons = false)
		: QObject(pView), m_pView(pView), m_bActive(true), m_bAvoidRowButtons(bAvoidRowButtons),
		m_bCompact(theConf->GetBool("Options/CompactAutoScrollButton", true))
	{
		// Keep Trace's existing translation context for the shared controls.
		m_pAction = new QAction(QCoreApplication::translate("CTraceView", "Auto Scroll"), this);
		m_pAction->setCheckable(true);
		m_pAction->setChecked(bEnabled);
		if (pMenu)
			pMenu->insertAction(pMenu->actions().value(0), m_pAction);

		m_pResume = new QToolButton(pView->viewport());
		m_pResume->setIcon(Icon);
		m_pResume->setText(QCoreApplication::translate("CTraceView", "Resume Auto Scroll"));
		m_pResume->setAccessibleName(m_pResume->text());
		m_pResume->setToolTip(QCoreApplication::translate("CTraceView", "Auto scrolling is paused. Click to resume."));
		m_pResume->setToolButtonStyle(m_bCompact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
		m_pResume->setFocusPolicy(Qt::TabFocus);
		m_pResume->adjustSize();
		m_pResume->hide();
		m_pResume->installEventFilter(this);
		pView->viewport()->installEventFilter(this);

		connect(m_pAction, &QAction::toggled, this, [this](bool bEnabled) {
			Follow(bEnabled);
		});
		connect(m_pResume, &QToolButton::clicked, this, [this]() {
			Follow(true);
		});
		connect(pView->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
			UpdateIndicator();
		});
		connect(pView->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int) {
			UpdateIndicator();
		});
		UpdateIndicator();
	}

	QAction* GetAction() const { return m_pAction; }

	// Snapshot before inserting, trimming or expanding rows changes the range.
	bool ShouldFollow() const
	{
		return m_bActive && m_pAction->isChecked() && IsAtBottom()
			&& !m_pView->verticalScrollBar()->isSliderDown();
	}

	void Follow(bool bFollow)
	{
		if (bFollow && m_bActive && m_pAction->isChecked()
			&& !m_pView->verticalScrollBar()->isSliderDown())
			m_pView->scrollToBottom();
		UpdateIndicator();
	}

	void SetActive(bool bActive)
	{
		m_bActive = bActive;
		UpdateIndicator();
	}

protected:
	bool eventFilter(QObject* pSource, QEvent* pEvent) override
	{
		const QEvent::Type Type = pEvent->type();
		if (m_bCompact && pSource == m_pResume && (Type == QEvent::Enter || Type == QEvent::Leave
			|| Type == QEvent::FocusIn || Type == QEvent::FocusOut)) {
			const bool bExpanded = Type == QEvent::Enter || Type == QEvent::FocusIn
				|| (Type == QEvent::Leave && m_pResume->hasFocus())
				|| (Type == QEvent::FocusOut && m_pResume->underMouse());
			m_pResume->setToolButtonStyle(bExpanded ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
			m_pResume->adjustSize();
			UpdateIndicator();
		}
		if (pSource == m_pView->viewport()
			&& (pEvent->type() == QEvent::Resize || pEvent->type() == QEvent::Show))
			UpdateIndicator();
		return QObject::eventFilter(pSource, pEvent);
	}

private:
	bool IsAtBottom() const
	{
		QScrollBar* pScrollBar = m_pView->verticalScrollBar();
		return pScrollBar->value() == pScrollBar->maximum();
	}

	QMargins GetHorizontalMargins() const
	{
		QMargins Margins(8, 0, 8, 0);
		QTableView* pTable = qobject_cast<QTableView*>(m_pView);
		if (!pTable || !pTable->model())
			return Margins;
		QWidget* pViewport = pTable->viewport();
		const int iFirstRow = pTable->rowAt(0);
		if (iFirstRow < 0)
			return Margins;
		int iLastRow = pTable->rowAt(pViewport->height() - 1);
		if (iLastRow < 0)
			iLastRow = pTable->model()->rowCount(pTable->rootIndex()) - 1;
		for (int iRow = iFirstRow; iRow <= iLastRow; ++iRow) {
			QWidget* pEntry = pTable->indexWidget(pTable->model()->index(iRow, 0, pTable->rootIndex()));
			if (!pEntry)
				continue;
			foreach(QToolButton* pButton, pEntry->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly)) {
				if (!pButton->isVisibleTo(pViewport))
					continue;
				const int iLeft = pButton->mapTo(pEntry, QPoint(0, 0)).x();
				if (pEntry->layoutDirection() == Qt::RightToLeft)
					Margins.setLeft(qMax(Margins.left(), iLeft + pButton->width() + 8));
				else
					Margins.setRight(qMax(Margins.right(), pEntry->width() - iLeft + 8));
			}
		}
		return Margins;
	}

	void UpdateIndicator()
	{
		if (m_bActive && m_pAction->isChecked() && !IsAtBottom()) {
			QWidget* pViewport = m_pView->viewport();
			const int iMargin = 8;
			int iRightMargin = iMargin;
			if (m_bAvoidRowButtons) {
				const QMargins Margins = GetHorizontalMargins();
				iRightMargin = qMax(iMargin, Margins.right());
				m_pResume->setMaximumWidth(qMax(0, pViewport->width() - qMax(iMargin, Margins.left()) - iRightMargin));
				m_pResume->adjustSize();
			}
			m_pResume->move(qMax(0, pViewport->width() - m_pResume->width() - iRightMargin),
				qMax(0, pViewport->height() - m_pResume->height() - iMargin));
			m_pResume->show();
			m_pResume->raise();
		} else {
			m_pResume->hide();
			m_pResume->setToolButtonStyle(m_bCompact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
			m_pResume->adjustSize();
		}
	}

	QAbstractItemView* m_pView;
	QAction* m_pAction;
	QToolButton* m_pResume;
	bool m_bActive;
	bool m_bAvoidRowButtons;
	const bool m_bCompact;
};
