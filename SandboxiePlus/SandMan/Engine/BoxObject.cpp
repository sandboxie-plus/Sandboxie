#include "stdafx.h"
#include "BoxObject.h"
#include "../SandMan.h"
#include "../Views/SbieView.h"
#include "../Windows/SettingsWindow.h"
#include "../QSbieAPI/SbieUtils.h"
#ifdef PRODUCT_WINEBOXIE
#include "../Wizards/WineBoxPages.h"
#include "WineReg.h"
#endif


quint32 CBoxObject::StartTask(const QString& Command, const QVariantMap& Options) 
{
    SB_RESULT(quint32) result = theGUI->RunStart(getName(), Command, Options["elevalted"].toBool() ? CBoxAPI::eStartElevated : CBoxAPI::eStartDefault, Options["directory"].toString());
    return result.IsError() ? -1 : result.GetValue();
}

QVariantList CBoxObject::ListTasks() 
{
    QVariantList List;
    foreach(const CBoxedProcessPtr& pProcess, m_pIni.objectCast<CSandBox>()->GetProcessList())
        List.append(TaskInfo(pProcess));
    return List;
}

bool CBoxObject::StopTask(quint32 pid)
{
    CBoxedProcessPtr pProcess = m_pIni.objectCast<CSandBox>()->GetProcessList().value(pid);
    if (!pProcess)
        return false;
    SB_STATUS Status = pProcess->Terminate();
    return !Status.IsError();
}

bool CBoxObject::Terminate()
{
    SB_STATUS Status = m_pIni.objectCast<CSandBox>()->TerminateAll();
#ifndef _WIN32
    // A shadow has the prefix of the box it stands for, and a program of a prefix is one
    // box's to whoever counts them: what runs there is ended under either name.
    if (m_pIni->GetBool("IsShadow", false)) {
        QString Root = m_pIni.objectCast<CSandBox>()->GetFileRoot();
        foreach(const CSandBoxPtr& pOther, theAPI->GetAllBoxes()) {
            if (pOther->GetName() != getName() && pOther->GetFileRoot() == Root)
                pOther->TerminateAll();
        }
    }
#endif
    return !Status.IsError();
}

QVariantMap CBoxObject::TaskInfo(quint32 pid) 
{
    return TaskInfo(m_pIni.objectCast<CSandBox>()->GetProcessList().value(pid));
}

QVariantMap CBoxObject::TaskInfo(const CBoxedProcessPtr& pProcess)
{
    QVariantMap Info;
    Info["pid"] = pProcess->GetProcessId();
    Info["parentId"] = pProcess->GetParendPID();
    Info["name"] = pProcess->GetProcessName();
    Info["commandline"] = pProcess->GetCommandLine();
    Info["fileName"] = pProcess->GetFileName();
    Info["timeStamp"] = pProcess->GetTimeStamp();
    Info["flags"] = pProcess->GetProcessFlags();
    Info["type"] = pProcess->GetImageType();
    if (pProcess->IsTerminated()) {
        Info["isRunning"] = false;
        Info["returnCode"] = pProcess->GetReturnCode();
    } else
        Info["isRunning"] = true;
    return Info;
}

bool CBoxObject::DeleteContent()
{
    SB_STATUS Status = theGUI->DeleteBoxContent(m_pIni.objectCast<CSandBox>(), CSandMan::eCleanUp
#ifndef _WIN32
        , false // the prefix is not taken back to a snapshot unasked
#endif
        );
    return !Status.IsError();
}

bool CBoxObject::RemoveSandbox() 
{
    SB_STATUS Status = theGUI->DeleteBoxContent(m_pIni.objectCast<CSandBox>(), CSandMan::eForDelete);
    if (Status.GetMsgCode() == SB_Canceled)
        return false;
    Status = m_pIni.objectCast<CSandBox>()->RemoveBox();
    return !Status.IsError();
}

bool CBoxObject::MakeShortcut(const QString& Target, const QVariantMap& Options)
{
    QString Location = Options["location"].toString();
    QStandardPaths::StandardLocation location = (QStandardPaths::StandardLocation)-1;
    if (Location.compare("desktop", Qt::CaseInsensitive) == 0)
        location = QStandardPaths::DesktopLocation;
    else if (Location.compare("startmenu", Qt::CaseInsensitive) == 0)
        location = QStandardPaths::ApplicationsLocation;
    else if (Location.compare("documents", Qt::CaseInsensitive) == 0)
        location = QStandardPaths::DocumentsLocation;
    QString Name = Options["name"].toString();
    if (location != -1) {
        QString Path = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation).replace("/", "\\");
        if (Target == "default_browser")
            Path += "\\" + CSettingsWindow::tr("Sandboxed Web Browser") + ".lnk";
        else if (!Name.isEmpty())
            Path += "\\" + Name + ".lnk";
        else
            return false;
        QString StartExe = theAPI->GetSbiePath() + "\\SandMan.exe";
        return CSbieUtils::CreateShortcut(StartExe, Path, "", getName(), Target);
    }
    return CSbieView::CreateShortcutEx(Target, getName(), Name, Options["iconPath"].toString(), Options["iconIndex"].toInt(), Options["workDir"].toString());
}

///////////////////////////////////////////////////////////////////////////////
// A box for Wine

#ifdef _WIN32
QVariantMap CBoxObject::GetWineInfo() { return QVariantMap(); }
QVariantMap CBoxObject::GetLog(const QVariantMap& Options) { return QVariantMap(); }
QVariant CBoxObject::GetRegValue(const QString& Key, const QString& Name) { return QVariant(); }
QVariantMap CBoxObject::ListRegKey(const QString& Key) { return QVariantMap(); }
QVariantList CBoxObject::ListComponents() { return QVariantList(); }
#elif defined(PRODUCT_WINEBOXIE)
QVariantMap CBoxObject::GetWineInfo()
{
    QVariantMap Info;
    QString Name = getName();
    CWineAPI::SWineRunner Runner = theAPI->GetBoxRunner(Name);
    Info["wine"] = Runner.Name;
    Info["path"] = Runner.Path;
    Info["program"] = Runner.Wine;
    Info["version"] = Runner.Wine.isEmpty() ? QString() : theAPI->GetRunnerVersion(Runner);
    switch (Runner.Kind) {
    case CWineAPI::eKindWow64:  Info["kind"] = "wow64"; break;
    case CWineAPI::eKindBoth:   Info["kind"] = "both"; break;
    case CWineAPI::eKind64Only: Info["kind"] = "64"; break;
    case CWineAPI::eKind32Only: Info["kind"] = "32"; break;
    default:                    Info["kind"] = ""; break;
    }
    Info["proton"] = Runner.bProton;
    QString Root = m_pIni.objectCast<CSandBox>()->GetFileRoot();
    Info["prefix"] = Root;
    bool bLayered = CWineAPI::IsLayeredPrefix(Root);
    Info["snapshots"] = bLayered;
    Info["made"] = bLayered || CWineAPI::IsPrefix(Root);
    // (of a prefix made of snapshots: told by the uppermost layer that says it - the box is not brought up for the look)
    QString Arch;
    if (bLayered) {
        QStringList Layers = CWineAPI::GetPrefixLayers(Root);
        Arch = CWineAPI::GetPrefixArch(Root + "/current");
        for (int i = Layers.count() - 1; i >= 0 && Arch.isEmpty(); i--)
            Arch = CWineAPI::GetPrefixArch(Layers[i]);
    }
    else if (Info["made"].toBool())
        Arch = CWineAPI::GetPrefixArch(Root);
    Info["arch"] = Arch;
    CWineAPI::SBoxPolicy Policy = theAPI->GetBoxPolicy(Name);
    Info["isolated"] = Policy.Level != CWineAPI::eOpenBox;
    Info["dataProtection"] = Policy.DataProtection;
    Info["blockNetwork"] = Policy.BlockNetwork;
    Info["filterNetwork"] = Policy.FilterNetwork;
    return Info;
}

QVariantMap CBoxObject::GetLog(const QVariantMap& Options)
{
    QVariantMap Log;
    QFile File(theAPI->GetBoxLogFile(getName()));
    qint64 Size = File.size();
    qint64 From = Options["from"].toLongLong();
    if (From < 0 || From > Size) // it started over meanwhile
        From = 0;
    // the end of it where it is long: that is where the trouble is told
    const qint64 Most = 2 * 1024 * 1024;
    if (Size - From > Most)
        From = Size - Most;
    Log["size"] = Size;
    if (File.open(QFile::ReadOnly) && File.seek(From))
        Log["text"] = QString::fromUtf8(File.read(Most));
    else
        Log["text"] = QString();
    return Log;
}

// "HKCU\\Software\\Wine": the file that holds it, read as it is on disk
static bool ReadBoxKeys(const QString& BoxName, const QString& Key, CWineReg::TKeys* pKeys)
{
    QString Root = Key.section('\\', 0, 0).toUpper();
    if (Root == "HKEY_CURRENT_USER") Root = "HKCU";
    if (Root == "HKEY_LOCAL_MACHINE") Root = "HKLM";
    if (Root != "HKCU" && Root != "HKLM")
        return false;
    QString Path = Root + (Key.contains('\\') ? "\\" + Key.section('\\', 1) : QString());
    return CWineReg::ReadFile(theAPI->GetPrefixView(BoxName) + (Root == "HKCU" ? "/user.reg" : "/system.reg"), Root, pKeys, QStringList(Path));
}

static QString FindKey(const CWineReg::TKeys& Keys, const QString& Key)
{
    QString Root = Key.section('\\', 0, 0).toUpper();
    if (Root == "HKEY_CURRENT_USER") Root = "HKCU";
    if (Root == "HKEY_LOCAL_MACHINE") Root = "HKLM";
    QString Path = Root + (Key.contains('\\') ? "\\" + Key.section('\\', 1) : QString());
    for (auto I = Keys.begin(); I != Keys.end(); ++I) {
        if (I.key().compare(Path, Qt::CaseInsensitive) == 0)
            return I.key();
    }
    return QString();
}

QVariant CBoxObject::GetRegValue(const QString& Key, const QString& Name)
{
    CWineReg::TKeys Keys;
    if (!ReadBoxKeys(getName(), Key, &Keys))
        return QVariant();
    QString Found = FindKey(Keys, Key);
    if (Found.isEmpty())
        return QVariant();
    const QMap<QString, QString>& Values = Keys[Found];
    for (auto I = Values.begin(); I != Values.end(); ++I) {
        if (I.key().compare(Name, Qt::CaseInsensitive) == 0)
            return I.value(); // with its kind in front: "sz:...", "dword:..."
    }
    return QVariant();
}

QVariantMap CBoxObject::ListRegKey(const QString& Key)
{
    QVariantMap Out;
    CWineReg::TKeys Keys;
    if (!ReadBoxKeys(getName(), Key, &Keys))
        return Out;
    QString Found = FindKey(Keys, Key);
    QVariantMap Values;
    if (!Found.isEmpty()) {
        const QMap<QString, QString>& Has = Keys[Found];
        for (auto I = Has.begin(); I != Has.end(); ++I)
            Values[I.key()] = I.value();
    }
    QStringList Sub;
    for (auto I = Keys.begin(); I != Keys.end(); ++I) {
        if (Found.isEmpty() || I.key().length() <= Found.length() || !I.key().startsWith(Found + "\\", Qt::CaseInsensitive))
            continue;
        QString Name = I.key().mid(Found.length() + 1).section('\\', 0, 0);
        if (!Sub.contains(Name, Qt::CaseInsensitive))
            Sub.append(Name);
    }
    Out["exists"] = !Found.isEmpty();
    Out["values"] = Values;
    Out["keys"] = Sub;
    return Out;
}

QVariantList CBoxObject::ListComponents()
{
    QVariantList List;
    QString Name = getName();
    QStringList Chosen = m_pIni->GetTextList("Template", false);
    QMap<QString, int> State; // by the template: 1 done, 2 pending, 3 failed - the worst of its steps
    foreach(const CWineAPI::SSetupStep& Step, theAPI->GetBoxSetup(Name)) {
        int Is = Step.State == CWineAPI::SSetupStep::eDone ? 1 : Step.State == CWineAPI::SSetupStep::eFailed ? 3 : 2;
        if (Is > State.value(Step.Template))
            State[Step.Template] = Is;
    }
    foreach(const SWineComponent& Component, GetWineComponents()) {
        QVariantMap Entry;
        Entry["id"] = Component.Name;
        Entry["title"] = Component.Title;
        Entry["group"] = Component.Group;
        Entry["note"] = Component.Note;
        Entry["arch"] = Component.Arch;
        Entry["available"] = Component.bAvailable;
        Entry["chosen"] = Chosen.contains(Component.Name, Qt::CaseInsensitive);
        static const char* Names[] = { "", "done", "pending", "failed" };
        Entry["state"] = Names[State.value(Component.Name)];
        List.append(Entry);
    }
    return List;
}
#endif

#ifdef SBIE_HAS_DIAG_EVENTS
QVariantList CBoxObject::GetDiagLog()
{
    QVariantList Log;
    auto pBoxEx = m_pIni.objectCast<CSandBoxPlus>();
    foreach(const auto & pEntry, pBoxEx->GetDiagEvents()) {
        QVariantMap Entry;
        Entry["processName"] = pEntry.ProcessName;
        Entry["eventId"] = pEntry.EventId;
        if (pEntry.EventData.size() == 3 && pEntry.EventData[2].isEmpty())
            Entry["eventData"] = QStringList(pEntry.EventData[1]);
        else
            Entry["eventData"] = QStringList(pEntry.EventData.mid(1));
        Log.append(Entry);
    }
    return Log;
}
#endif

void CSBoxObject::Start(const QString& Command, bool bElevale)
{
    m_pIni.objectCast<CSandBox>()->RunStart(Command.isEmpty() ? "run_dialog" : Command, bElevale);
}

void CSBoxObject::ApplyChanges(bool bApply)
{
    CWizardEngine* pEngine = qobject_cast<CWizardEngine*>(parent());
    pEngine->SetApplyShadow(m_OriginalName, bApply);
}