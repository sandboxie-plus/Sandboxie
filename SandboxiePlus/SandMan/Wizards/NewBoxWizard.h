#pragma once

#include <QWizard>
#include "../../QBoxBase/SbieStatus.h"

QT_BEGIN_NAMESPACE
class QCheckBox;
class QLabel;
class QLineEdit;
class QRadioButton;
QT_END_NAMESPACE

//#define USE_COMBO

class CControlHelp;

class CNewBoxWizard : public QWizard
{
    Q_OBJECT

public:
    enum { Page_Type, Page_Files, Page_Isolation, Page_Advanced, Page_Summary, Page_Wine, Page_Components };

    CNewBoxWizard(bool bAlowTemp, QWidget *parent = nullptr);

    static QString CreateNewBox(bool bAlowTemp, QWidget* pParent = NULL);

    QString GetDefaultLocation();

    bool IsAdvanced() const { return m_bAdvanced; }
    bool IsInstant() const { return false; } // not for a Wine box: its pages are shown for every box

private slots:
    void showHelp();

protected:
    friend class CBoxTypePage;
    friend class CSummaryPage;

    SB_STATUS TryToCreateBox();
    void keyPressEvent(QKeyEvent* event) override;
    CControlHelp* m_pHelp;
    QAction* m_pSharedTemplateHelp;

    bool m_bAdvanced;
};


//////////////////////////////////////////////////////////////////////////////////////////
// CBoxTypePage
// 

//#define USE_COMBO

class CBoxTypePage : public QWizardPage
{
    Q_OBJECT

    Q_PROPERTY(int currentType READ currentType WRITE setCurrentType NOTIFY typeChanged USER true)

public:
    CBoxTypePage(bool bAlowTemp, CControlHelp* help, QWidget *parent = nullptr);

    void initializePage() override;

    int nextId() const override;
    bool isComplete() const override;
    bool validatePage() override;

    void setCurrentType(int type);
    int currentType();

signals:
    void typeChanged();

private slots:
    void OnBoxTypChanged();
    void OnBoxNameChanged(const QString& name);
    void OnGuidNameToggled(bool checked);
    void OnAdvanced();

private:
#ifdef USE_COMBO
    QComboBox*      m_pBoxType;
    QLabel*         m_pInfoLabel;
#endif
    QLineEdit*      m_pBoxName;
    QLineEdit*      m_pAlias;
    QCheckBox*      m_pUseGuidName;
    QString         m_ManualName;
    QButtonGroup*   m_TypeGroup;
    QCheckBox*      m_pAdvanced;

    bool m_bInstant;
};


//////////////////////////////////////////////////////////////////////////////////////////
// CFilesPage
// 

class CFilesPage : public QWizardPage
{
    Q_OBJECT

public:
    CFilesPage(CControlHelp* help, QWidget *parent = nullptr);

    int nextId() const override;
    void initializePage() override;
    bool validatePage() override;

private:
    QComboBox* m_pBoxLocation;
};


//////////////////////////////////////////////////////////////////////////////////////////
// CIsolationPage
// 

class CIsolationPage : public QWizardPage
{
    Q_OBJECT

public:
    CIsolationPage(CControlHelp* help, QWidget *parent = nullptr);

    int nextId() const override;
    void initializePage() override;
    bool validatePage() override;
    void OnDropAdminChanged(int state);

private slots:
    void OnBlockNetworkChanged(int index);

private:
    QCheckBox* m_pShareAccess;
    QCheckBox* m_pMSIServer;
    QCheckBox* m_pDropAdmin;
    QCheckBox* m_pBoxToken;
    QCheckBox* m_pPromptAccess;
};


//////////////////////////////////////////////////////////////////////////////////////////
// CAdvancedPage
// 

class CAdvancedPage : public QWizardPage
{
    Q_OBJECT

public:
    CAdvancedPage(CControlHelp* help, QAction* guide, QWidget *parent = nullptr);

    int nextId() const override;
    void initializePage() override;
    bool validatePage() override;

private slots:
    void OnSharedTemplateIndexChanged(int index);

private:
    QComboBox* m_pSharedTemplate;
    QComboBox* m_pSharedTemplateIndex;
};


//////////////////////////////////////////////////////////////////////////////////////////
// CSummaryPage
// 

class CSummaryPage : public QWizardPage
{
    Q_OBJECT

public:
    CSummaryPage(QWidget *parent = nullptr);

    int nextId() const override;
    void initializePage() override;
    bool validatePage() override;

private:
    QTextEdit* m_pSummary;
    QCheckBox* m_pSetDefault;
    QCheckBox* m_pSetInstant;
};


