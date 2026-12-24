#include "stdafx.h"
#include "BoxTransfer.h"
#include "SandMan.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/OtherFunctions.h"
#include "../MiscHelpers/Archive/Archive.h"
#include "Windows/CompressDialog.h"
#include "Windows/BoxImageWindow.h"
#include "Windows/ExtractDialog.h"
#include "../MiscHelpers/Common/Finder.h"
#include "Helpers/WinAdmin.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QFileDialog>
#include <QMessageBox>
#include <QBuffer>
#include <QSignalBlocker>
#include <QTemporaryFile>
#include <QtConcurrent>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/xattr.h>
#include <sys/sysmacros.h>
#include <fcntl.h>
#include <unistd.h>
#include <limits.h>
#endif

static QMap<QString, QString> ReadArchiveBoxAliases(const QString& path,
	const QString& password, const QStringList& boxNames);


///////////////////////////////////////////////////////////////////////////////
// QFileXProgress helper for archive operations with progress reporting
//
class QFileXProgress : public QFile {
public:
	QFileXProgress(const QString& path, const CSbieProgressPtr& pProgress, CArchive* pArchive) : QFile(path)
	{
		m_pProgress = pProgress;
		m_pArchive = pArchive;
	}

	bool open(OpenMode flags) override
	{
		if (m_pProgress->IsCanceled())
			return false;
		m_pProgress->ShowMessage(Split2(fileName(), "/", true).second);
		m_pProgress->SetProgress((int)(m_pArchive->GetProgress() * 100.0));
		return QFile::open(flags);
	}

	qint64 size() const override
	{
		qint64 Size = QFile::size();
		if (QFileInfo(fileName()).isShortcut())
		{
			QFile File(fileName());
			if (File.open(QFile::ReadOnly))
				Size = File.size();
			File.close();
		}
		return Size;
	}

protected:
	CSbieProgressPtr m_pProgress;
	CArchive* m_pArchive;
};


///////////////////////////////////////////////////////////////////////////////
// CBoxTransferDialog
//

CBoxTransferDialog::CBoxTransferDialog(EMode mode, QWidget* parent)
	: QDialog(parent), m_Mode(mode)
{
	if (mode == eExport)
		setWindowTitle(tr("Export Sandboxes"));
	else
		setWindowTitle(tr("Import Sandboxes"));
	setMinimumSize(500, 400);

	QVBoxLayout* pLayout = new QVBoxLayout(this);

	m_pBoxTree = new QTreeWidget(this);
	if (mode == eExport) {
		m_pBoxTree->setHeaderLabels(QStringList() << tr("Box Name") << tr("Status"));
		m_pBoxTree->setColumnCount(2);
	} else {
		m_pBoxTree->setHeaderLabels(QStringList() << tr("Archive Box Name") << tr("Import As") << tr("Source") << tr("Conflict"));
		m_pBoxTree->setColumnCount(4);
	}
	m_pBoxTree->header()->setStretchLastSection(true);
	m_pBoxTree->setRootIsDecorated(false);
	connect(m_pBoxTree, &QTreeWidget::itemChanged, this, &CBoxTransferDialog::OnItemChanged);
	pLayout->addWidget(m_pBoxTree);

	pLayout->addWidget(new CFinder(this, this, 0));

	m_pGlobalConfig = new QCheckBox(mode == eExport ? tr("Export Global Configuration") : tr("Import Global Configuration"), this);
	pLayout->addWidget(m_pGlobalConfig);

	m_pReadAliases = nullptr;
	if (mode == eImport) {
		m_pReadAliases = new QCheckBox(tr("Show sandbox aliases (reads archive configuration)"), this);
		m_pReadAliases->setToolTip(tr("Disabled by default because reading aliases requires opening and extracting configuration from every selected archive."));
		connect(m_pReadAliases, &QCheckBox::toggled, this, &CBoxTransferDialog::OnReadAliases);
		pLayout->addWidget(m_pReadAliases);
	}

	m_pSeparateFiles = nullptr;
	if (mode == eExport) {
		m_pSeparateFiles = new QCheckBox(tr("Export each box to its own file"), this);
		pLayout->addWidget(m_pSeparateFiles);
	}

	//
	// let the user say where the imported boxes are created, the same way the
	// new box wizard does.  without this they always end up under the global
	// FileRootPath of the importing machine, see issue #5657
	//

	m_pBoxLocation = nullptr;
	if (mode == eImport) {
		QHBoxLayout* pLocationRow = new QHBoxLayout();
		pLocationRow->addWidget(new QLabel(tr("Create sandboxes in:"), this));

		m_pBoxLocation = new QComboBox(this);
		m_pBoxLocation->setEditable(true);
		m_pBoxLocation->setToolTip(tr("Where the imported sandboxes are created. Keep %SANDBOX% in the path so that each box gets its own folder.").replace("%SANDBOX%", BOX_NAME_VAR));

		QString Location = theAPI->GetGlobalSettings()->GetText("FileRootPath", theAPI->GetStdBoxLocations().first());
		m_pBoxLocation->addItem(Location);
		QStringList StdLocations = theAPI->GetStdBoxLocations();
		foreach(const QString& StdLocation, StdLocations) {
			if (StdLocation != Location)
				m_pBoxLocation->addItem(StdLocation);
		}
		pLocationRow->addWidget(m_pBoxLocation, 1);

		QPushButton* pBrowseLocation = new QPushButton(tr("Browse..."), this);
		connect(pBrowseLocation, &QPushButton::clicked, this, &CBoxTransferDialog::OnBrowseLocation);
		pLocationRow->addWidget(pBrowseLocation);

		pLayout->addLayout(pLocationRow);
	}

	QHBoxLayout* pButtonRow = new QHBoxLayout();
	m_pSelectAll = new QPushButton(tr("Select All"), this);
	connect(m_pSelectAll, &QPushButton::clicked, this, &CBoxTransferDialog::OnSelectAll);
	pButtonRow->addWidget(m_pSelectAll);

	m_pSelectNone = new QPushButton(tr("Select None"), this);
	connect(m_pSelectNone, &QPushButton::clicked, this, &CBoxTransferDialog::OnSelectNone);
	pButtonRow->addWidget(m_pSelectNone);
	pButtonRow->addStretch();
	pLayout->addLayout(pButtonRow);

	QDialogButtonBox* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
	connect(pButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	pLayout->addWidget(pButtons);
}

QString CBoxTransferDialog::GetImportLocation() const
{
	if (!m_pBoxLocation)
		return QString();

	QString Location = m_pBoxLocation->currentText().trimmed();

	//
	// the first entry is the configured default, for which no per box
	// FileRootPath is needed
	//

	if (Location.isEmpty() || Location == m_pBoxLocation->itemText(0))
		return QString();

	//
	// several boxes can be imported at once, so each one needs its own folder
	// below the selected location
	//

	if (!Location.contains(QRegularExpression(BOX_NAME_VAR_RE, QRegularExpression::CaseInsensitiveOption))) {
		while (Location.endsWith(QDir::separator()))
			Location.chop(1);
		Location += QDir::separator() + QString(BOX_NAME_VAR);
	}

	return Location;
}

void CBoxTransferDialog::OnBrowseLocation()
{
	QString Location = QFileDialog::getExistingDirectory(this, tr("Select the folder to create the sandboxes in"));
	if (Location.isEmpty())
		return;

	Location = QDir::toNativeSeparators(Location);
	while (Location.endsWith(QDir::separator()))
		Location.chop(1);

	m_pBoxLocation->setCurrentText(Location + QDir::separator() + BOX_NAME_VAR);
}

void CBoxTransferDialog::accept()
{
	if (m_pBoxLocation) {

		QString Location = m_pBoxLocation->currentText().trimmed();
		if (!Location.isEmpty() && Location != m_pBoxLocation->itemText(0)) {

			if (Location.left(2) == "\\\\") {
				QMessageBox::critical(this, "Sandboxie-Plus", tr("A sandbox cannot be located on a network share, please select a local folder."));
				return;
			}

			QString Folder = Location;
			Folder.remove(QRegularExpression("[\\\\/]?" BOX_NAME_VAR_RE "[\\\\/]?$", QRegularExpression::CaseInsensitiveOption));
			int offset = Folder.left(4) == "\\??\\" ? 4 : 0;
			if (Folder.length() < offset + 4) {
				QMessageBox::critical(this, "Sandboxie-Plus", tr("A sandbox cannot be located at the root of a partition, please select a folder."));
				return;
			}
		}
	}

	QDialog::accept();
}

void CBoxTransferDialog::PopulateExportList(const QList<CSandBoxPtr>& SandBoxes)
{
	QMap<QString, CSandBoxPtr> Boxes = theAPI->GetAllBoxes();
	for (auto I = Boxes.begin(); I != Boxes.end(); ++I) {
		auto pBoxEx = I.value().objectCast<CSandBoxPlus>();
		if (!pBoxEx) continue;

		bool inUse = theAPI->HasProcesses(pBoxEx->GetName());

		QTreeWidgetItem* pItem = new QTreeWidgetItem();
		pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);
		pItem->setCheckState(0, Qt::Unchecked);
		pItem->setIcon(0, theGUI->GetBoxIcon(pBoxEx->GetType(), inUse));
		pItem->setText(0, pBoxEx->GetDisplayName(CSandBoxPlus::eDisplayCompact));

		QStringList Status;
		if (inUse)
			Status.append(tr("Running"));
		if (pBoxEx->UseImageFile())
			Status.append(tr("Encrypted"));
		if (!pBoxEx->IsInitialized())
			Status.append(tr("Empty"));
		pItem->setText(1, Status.join(", "));
		pItem->setData(0, Qt::UserRole, pBoxEx->GetName());

		if(!SandBoxes.isEmpty() && SandBoxes.contains(I.value()))
			pItem->setCheckState(0, Qt::Checked);

		m_pBoxTree->addTopLevelItem(pItem);
	}
	m_pBoxTree->resizeColumnToContents(0);
}

void CBoxTransferDialog::LoadArchiveContents(const QStringList& boxNames, bool hasGlobalConfig)
{
	m_pGlobalConfig->setEnabled(hasGlobalConfig);
	if (hasGlobalConfig)
		m_pGlobalConfig->setChecked(true);
	else
		m_pGlobalConfig->setChecked(false);

	for (const QString& name : boxNames) {
		QTreeWidgetItem* pItem = new QTreeWidgetItem();
		pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable);
		pItem->setCheckState(0, Qt::Checked);
		pItem->setText(0, name);
		pItem->setText(1, name); // default "Import As" = same name
		pItem->setData(0, Qt::UserRole, name); // original archive name

		// Try to set icon if a box with this name already exists
		CSandBoxPtr pExisting = theAPI->GetBoxByName(name);
		if (!pExisting.isNull()) {
			auto pBoxEx = pExisting.objectCast<CSandBoxPlus>();
			if (pBoxEx)
				pItem->setIcon(0, theGUI->GetBoxIcon(pBoxEx->GetType(), false));
		}

		m_pBoxTree->addTopLevelItem(pItem);
	}
	m_pBoxTree->resizeColumnToContents(0);

	UpdateConflictIndicators();
}

void CBoxTransferDialog::LoadMultiArchiveContents(const QList<SImportBoxInfo>& boxes, bool hasGlobalConfig)
{
	m_pGlobalConfig->setEnabled(hasGlobalConfig);
	if (hasGlobalConfig)
		m_pGlobalConfig->setChecked(true);
	else
		m_pGlobalConfig->setChecked(false);

	for (const SImportBoxInfo& box : boxes) {
		QTreeWidgetItem* pItem = new QTreeWidgetItem();
		pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable);
		pItem->setCheckState(0, Qt::Checked);
		pItem->setText(0, box.ArchiveName);
		pItem->setText(1, box.ArchiveName); // default "Import As" = same name
		pItem->setData(0, Qt::UserRole, box.ArchiveName); // original archive name
		pItem->setData(0, Qt::UserRole + 1, box.SourceFile); // source file path
		pItem->setData(0, Qt::UserRole + 2, box.Password); // password for this archive
		pItem->setData(0, Qt::UserRole + 3, box.ImageSize); // image size for conflict detection

		// Show source file name (not full path)
		QString sourceFileName = Split2(box.SourceFile, "/", true).second;
		if (sourceFileName.isEmpty())
			sourceFileName = Split2(box.SourceFile, "\\", true).second;
		pItem->setText(2, sourceFileName);

		// Try to set icon if a box with this name already exists
		CSandBoxPtr pExisting = theAPI->GetBoxByName(box.ArchiveName);
		if (!pExisting.isNull()) {
			auto pBoxEx = pExisting.objectCast<CSandBoxPlus>();
			if (pBoxEx)
				pItem->setIcon(0, theGUI->GetBoxIcon(pBoxEx->GetType(), false));
		}

		m_pBoxTree->addTopLevelItem(pItem);
	}
	m_pBoxTree->resizeColumnToContents(0);
	m_pBoxTree->resizeColumnToContents(2);

	UpdateConflictIndicators();
}

void CBoxTransferDialog::UpdateConflictIndicators()
{
	if (m_Mode != eImport) return;

	// First pass: collect all import names that are checked to detect duplicates
	QMap<QString, int> importNameCounts;
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = m_pBoxTree->topLevelItem(i);
		if (pItem->checkState(0) == Qt::Checked) {
			QString importName = pItem->text(1);
			importNameCounts[importName]++;
		}
	}

	// Second pass: set conflict indicators
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = m_pBoxTree->topLevelItem(i);
		QString importName = pItem->text(1);

		QStringList conflicts;

		// Check if box already exists on the system
		CSandBoxPtr pExisting = theAPI->GetBoxByName(importName);
		if (!pExisting.isNull())
			conflicts.append(tr("Exists!"));

		// Check if there are duplicate import names among checked items
		if (pItem->checkState(0) == Qt::Checked && importNameCounts.value(importName) > 1)
			conflicts.append(tr("Duplicate!"));

		pItem->setText(3, conflicts.join(" "));
	}
}

bool CBoxTransferDialog::ExportGlobalConfig() const
{
	return m_pGlobalConfig->isChecked();
}

bool CBoxTransferDialog::ExportSeparateFiles() const
{
	return m_pSeparateFiles && m_pSeparateFiles->isChecked();
}

QStringList CBoxTransferDialog::GetSelectedBoxes() const
{
	QStringList boxes;
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = m_pBoxTree->topLevelItem(i);
		if (pItem->checkState(0) == Qt::Checked)
			boxes.append(pItem->data(0, Qt::UserRole).toString());
	}
	return boxes;
}

QMap<QString, QString> CBoxTransferDialog::GetBoxNameMapping() const
{
	QMap<QString, QString> mapping;
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = m_pBoxTree->topLevelItem(i);
		if (pItem->checkState(0) == Qt::Checked) {
			QString originalName = pItem->data(0, Qt::UserRole).toString();
			QString importName = pItem->text(1);
			mapping.insert(originalName, importName);
		}
	}
	return mapping;
}

QList<CBoxTransferDialog::SImportEntry> CBoxTransferDialog::GetImportEntries() const
{
	QList<SImportEntry> entries;
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = m_pBoxTree->topLevelItem(i);
		if (pItem->checkState(0) == Qt::Checked) {
			SImportEntry entry;
			entry.ArchiveName = pItem->data(0, Qt::UserRole).toString();
			entry.ImportName = pItem->text(1);
			entry.SourceFile = pItem->data(0, Qt::UserRole + 1).toString();
			entry.Password = pItem->data(0, Qt::UserRole + 2).toString();
			entry.ImageSize = pItem->data(0, Qt::UserRole + 3).toULongLong();
			entries.append(entry);
		}
	}
	return entries;
}

void CBoxTransferDialog::OnSelectAll()
{
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++)
		m_pBoxTree->topLevelItem(i)->setCheckState(0, Qt::Checked);
	UpdateConflictIndicators();
}

void CBoxTransferDialog::OnSelectNone()
{
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++)
		m_pBoxTree->topLevelItem(i)->setCheckState(0, Qt::Unchecked);
	UpdateConflictIndicators();
}

void CBoxTransferDialog::OnItemChanged(QTreeWidgetItem* item, int column)
{
	if (m_Mode == eImport && (column == 0 || column == 1))
		UpdateConflictIndicators();
}

void CBoxTransferDialog::OnReadAliases(bool checked)
{
	QMap<QString, QStringList> archiveBoxNames;
	QMap<QString, QString> archivePasswords;
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = m_pBoxTree->topLevelItem(i);
		QString sourceFile = pItem->data(0, Qt::UserRole + 1).toString();
		if (sourceFile.isEmpty())
			continue;
		archiveBoxNames[sourceFile].append(pItem->data(0, Qt::UserRole).toString());
		archivePasswords.insert(sourceFile, pItem->data(0, Qt::UserRole + 2).toString());
	}

	if (checked) {
		QApplication::setOverrideCursor(Qt::WaitCursor);
		for (auto it = archiveBoxNames.constBegin(); it != archiveBoxNames.constEnd(); ++it) {
			if (!m_ArchiveAliases.contains(it.key()))
				m_ArchiveAliases.insert(it.key(), ReadArchiveBoxAliases(it.key(), archivePasswords.value(it.key()), it.value()));
			QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
		}
		QApplication::restoreOverrideCursor();
	}

	{
		QSignalBlocker blocker(m_pBoxTree);
		for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++) {
			QTreeWidgetItem* pItem = m_pBoxTree->topLevelItem(i);
			QString boxName = pItem->data(0, Qt::UserRole).toString();
			QString sourceFile = pItem->data(0, Qt::UserRole + 1).toString();
			QString alias = checked ? m_ArchiveAliases.value(sourceFile).value(boxName) : QString();
			pItem->setText(0, alias.isEmpty() ? boxName : alias);
			pItem->setToolTip(0, alias.isEmpty() ? QString() : tr("Sandbox name: %1").arg(boxName));
		}
	}
	m_pBoxTree->resizeColumnToContents(0);
}

void CBoxTransferDialog::SetFilter(const QRegularExpression& Exp, int iOptions, int Column)
{
	for (int i = 0; i < m_pBoxTree->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = m_pBoxTree->topLevelItem(i);
		if (!Exp.isValid() || Exp.pattern().isEmpty())
			pItem->setHidden(false);
		else
			pItem->setHidden(!Exp.match(pItem->text(0)).hasMatch());
	}
}


#ifdef PRODUCT_WINEBOXIE
///////////////////////////////////////////////////////////////////////////////
// A box's folder as it is on Linux
//
// An archive holds files with their content. A box's folder has more: links
// (the drives of a prefix, the user's folders in it), folders that are empty,
// who may run a file, and - in a box with layers - the marks an overlay
// leaves for what was deleted (a device without numbers in the place of a
// file, an attribute on a folder that hides what is below it). All of that is
// written into one list beside the box's files, "<box>.manifest", and put
// back from it after the files were extracted. Links are not followed: one
// that points out of the box is kept as the link it is.
//
// One line each, tabs between the parts, names with percent signs for what a
// line cannot hold:
//   dir       <mode>    <path>
//   opaque    -         <path>
//   mode      <mode>    <path>      a file
//   link      <target>  <path>
//   whiteout  -         <path>
//

static QString ManifestWord(const QString& Text)
{
	return QString::fromLatin1(Text.toUtf8().toPercentEncoding("/ ()[]{}!$&'+,;=@~^"));
}

static QString ManifestText(const QString& Word)
{
	return QString::fromUtf8(QByteArray::fromPercentEncoding(Word.toLatin1()));
}

struct SBoxFile
{
	QString Rel;
	quint32 Mode;
	quint64 Time;	// last written, as an archive keeps it: 100 ns since 1601
};

static quint64 ArchiveTime(const struct timespec& Time)
{
	return ((quint64)Time.tv_sec + 11644473600ULL) * 10000000ULL + (quint64)Time.tv_nsec / 100;
}

// A file's time put back from what the archive says of it.
static void SetArchiveTime(const QString& Path, quint64 Time)
{
	if (Time < 11644473600ULL * 10000000ULL)
		return; // none kept
	struct timespec Times[2];
	Times[0].tv_sec = 0; Times[0].tv_nsec = UTIME_OMIT;
	Times[1].tv_sec = (time_t)(Time / 10000000ULL - 11644473600ULL);
	Times[1].tv_nsec = (long)(Time % 10000000ULL) * 100;
	utimensat(AT_FDCWD, QFile::encodeName(Path).constData(), Times, AT_SYMLINK_NOFOLLOW);
}

// What of a box's folder goes into an archive. Not the overlay's own working
// folder (it cannot be read and is made anew), nothing that is not a file, a
// folder, a link or a deletion mark, and no file that cannot be read.
// Wine's own files in a prefix: the copies of its DLLs and programs, which carry its mark
// (winebuild's builtin_signature at 0x40), where the update of a prefix (wineboot -u)
// puts them back. Mono's and Gecko's are kept: one missing makes Wine fetch them again.
// Rel is inside the box's folder; its prefix is the folder itself, or a layer of it
// (current/, snapshots/snapshot-*/).
static bool IsWineOwnFile(const QString& Full, const QString& Rel, qint64 Size)
{
	QString InPrefix = Rel;
	if (InPrefix.startsWith("current/"))
		InPrefix = InPrefix.mid(8);
	else if (InPrefix.startsWith("snapshots/snapshot-"))
		InPrefix = InPrefix.section('/', 2);
	if (InPrefix == ".update-timestamp")
		return true;	// without it Wine sees the prefix as out of date, and makes its files again
	QString Lower = InPrefix.toLower();
	if (!Lower.startsWith("drive_c/windows/") || Size < 0x50 || Lower.contains("/mono/") || Lower.contains("/gecko/"))
		return false;
	static const QStringList Dirs = { "drive_c/windows/system32/", "drive_c/windows/syswow64/", "drive_c/windows/winsxs/",
		"drive_c/windows/command/", "drive_c/windows/twain_32/", "drive_c/windows/twain_64/" };
	bool bPlace = Lower.count('/') == 2;	// directly in the windows folder: explorer.exe and the like
	foreach(const QString& Dir, Dirs) bPlace = bPlace || Lower.startsWith(Dir);
	if (!bPlace)
		return false;
	QFile File(Full);
	if (!File.open(QIODevice::ReadOnly))
		return false;
	QByteArray Head = File.read(0x50);
	return Head.size() == 0x50 && Head.startsWith("MZ") && Head.mid(0x40, 16) == "Wine builtin DLL";
}

static void CollectBoxFolder(const QString& Root, const QString& Rel, QList<SBoxFile>& Files, QStringList& Manifest, QStringList& Skipped, const CSbieProgressPtr& pProgress, bool bOmitWine = false, qint64* pOmitted = NULL)
{
	QDir Dir(Rel.isEmpty() ? Root : Root + "/" + Rel);
	foreach(const QString& Name, Dir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name))
	{
		if (pProgress->IsCanceled())
			return;
		QString RelPath = Rel.isEmpty() ? Name : Rel + "/" + Name;
		if (RelPath == ".wineboxie/work" || RelPath == ".wineboxie/held")
			continue;
		QByteArray Full = QFile::encodeName(Root + "/" + RelPath);
		struct stat St;
		if (lstat(Full.constData(), &St) != 0)
			continue;
		if (S_ISLNK(St.st_mode)) {
			char Target[PATH_MAX];
			ssize_t Len = readlink(Full.constData(), Target, sizeof(Target) - 1);
			if (Len > 0)
				Manifest.append("link\t" + ManifestWord(QFile::decodeName(QByteArray(Target, (int)Len))) + "\t" + ManifestWord(RelPath));
		}
		else if (S_ISDIR(St.st_mode)) {
			// its mode, and behind an @ when it was last changed: a folder has no entry of its own in the archive to keep that
			Manifest.append("dir\t" + QString::number(St.st_mode & 07777, 8) + "@" + QString::number((qint64)St.st_mtim.tv_sec) + "\t" + ManifestWord(RelPath));
			char Value[8];
			if (lgetxattr(Full.constData(), "user.overlay.opaque", Value, sizeof(Value)) > 0 && Value[0] == 'y')
				Manifest.append("opaque\t-\t" + ManifestWord(RelPath));
			if (access(Full.constData(), R_OK | X_OK) == 0)
				CollectBoxFolder(Root, RelPath, Files, Manifest, Skipped, pProgress, bOmitWine, pOmitted);
			else
				Skipped.append(RelPath);
		}
		else if (S_ISREG(St.st_mode)) {
			if (access(Full.constData(), R_OK) != 0) {
				Skipped.append(RelPath);
				continue;
			}
			if (bOmitWine && IsWineOwnFile(QFile::decodeName(Full), RelPath, St.st_size)) {
				if (pOmitted) *pOmitted += St.st_size;
				continue;
			}
			Files.append(SBoxFile{ RelPath, (quint32)St.st_mode, ArchiveTime(St.st_mtim) });
			// every one: what a file gets when it is extracted depends on who extracts it
			Manifest.append("mode\t" + QString::number(St.st_mode & 07777, 8) + "\t" + ManifestWord(RelPath));
		}
		else if (S_ISCHR(St.st_mode) && St.st_rdev == 0)
			Manifest.append("whiteout\t-\t" + ManifestWord(RelPath));
	}
}

// A path of a manifest inside the box's folder, or nothing: it names no place
// outside of it, and nothing on the way to it is a link (one made by an
// earlier line would lead out).
static QString ManifestTarget(const QString& Root, const QString& Rel)
{
	if (Rel.isEmpty() || Rel.startsWith("/"))
		return QString();
	QString Path = Root;
	QStringList Parts = Rel.split("/");
	for (int i = 0; i < Parts.size(); i++) {
		if (Parts[i].isEmpty() || Parts[i] == "." || Parts[i] == "..")
			return QString();
		if (i > 0) {
			struct stat St;
			if (lstat(QFile::encodeName(Path).constData(), &St) != 0 || !S_ISDIR(St.st_mode))
				return QString();
		}
		Path += "/" + Parts[i];
	}
	return Path;
}

// What the manifest says of a box, done to the folder its files were extracted to.
// Returns what could not be done.
static QStringList ApplyBoxManifest(const QString& Root, const QString& Text)
{
	QStringList Failed;
	// the folders first, then what is in them
	for (int Pass = 0; Pass < 2; Pass++)
	foreach(const QString& Line, Text.split('\n', Qt::SkipEmptyParts))
	{
		QStringList Parts = Line.split('\t');
		if (Parts.size() != 3)
			continue;
		QString Kind = Parts[0], Rel = ManifestText(Parts[2]);
		if ((Kind == "dir") != (Pass == 0))
			continue;
		QString Path = ManifestTarget(Root, Rel);
		if (Path.isEmpty()) {
			if (Kind != "dir") Failed.append(Rel);
			continue;
		}
		QByteArray Full = QFile::encodeName(Path);
		struct stat St;
		bool bThere = lstat(Full.constData(), &St) == 0;
		bool bOk = true;
		if (Kind == "dir") {
			// with what its owner needs to fill it; the mode it had comes last
			if (!bThere) bOk = mkdir(Full.constData(), 0700) == 0;
			else bOk = S_ISDIR(St.st_mode);
		}
		else if (Kind == "mode") {
			bOk = bThere && S_ISREG(St.st_mode) && chmod(Full.constData(), Parts[1].toUInt(nullptr, 8) & 0777) == 0;
		}
		else if (Kind == "link") {
			if (bThere && !S_ISDIR(St.st_mode)) unlink(Full.constData());
			bOk = symlink(QFile::encodeName(ManifestText(Parts[1])).constData(), Full.constData()) == 0;
		}
		else if (Kind == "whiteout") {
			if (bThere && !S_ISDIR(St.st_mode)) unlink(Full.constData());
			bOk = mknod(Full.constData(), S_IFCHR | 0000, makedev(0, 0)) == 0;
		}
		else if (Kind == "opaque") {
			bOk = bThere && S_ISDIR(St.st_mode) && lsetxattr(Full.constData(), "user.overlay.opaque", "y", 1, 0) == 0;
		}
		if (!bOk)
			Failed.append(Rel);
	}
	// the folders' own modes, the deepest first, when all is in them
	{
		struct SDir { QString Rel; quint32 Mode; qint64 Time; };
		QList<SDir> Dirs;
		foreach(const QString& Line, Text.split('\n', Qt::SkipEmptyParts)) {
			QStringList Parts = Line.split('\t');
			if (Parts.size() == 3 && Parts[0] == "dir")
				Dirs.append(SDir{ ManifestText(Parts[2]), Parts[1].section('@', 0, 0).toUInt(nullptr, 8) & 0777, Parts[1].contains('@') ? Parts[1].section('@', 1).toLongLong() : 0 });
		}
		for (int i = Dirs.size() - 1; i >= 0; i--) {
			QString Path = ManifestTarget(Root, Dirs[i].Rel);
			struct stat St;
			if (!Path.isEmpty() && lstat(QFile::encodeName(Path).constData(), &St) == 0 && S_ISDIR(St.st_mode))
			{
				chmod(QFile::encodeName(Path).constData(), Dirs[i].Mode | 0700);
				// the time last: nothing is put into the folder after this
				if (Dirs[i].Time > 0) {
					struct timespec Times[2];
					Times[0].tv_sec = 0; Times[0].tv_nsec = UTIME_OMIT;
					Times[1].tv_sec = (time_t)Dirs[i].Time; Times[1].tv_nsec = 0;
					utimensat(AT_FDCWD, QFile::encodeName(Path).constData(), Times, AT_SYMLINK_NOFOLLOW);
				}
			}
		}
	}
	return Failed;
}
#endif

///////////////////////////////////////////////////////////////////////////////
// Export
//

static void ExportMultiBoxesAsync(const CSbieProgressPtr& pProgress, const QString& exportPath,
	const QStringList& boxNames, const QMap<QString, QString>& boxRoots, const QMap<QString, QString>& boxConfigs,
	bool exportGlobalConfig, const QString& globalConfig, const QVariantMap& params,
	const QStringList& boxesToUnmount)
{
	CArchive Archive(exportPath);

	QMap<int, QIODevice*> Files;
	QMap<int, quint32> Attributes;
	QStringList AllSkipped; // what could not be read and is not in the archive
	qint64 AllOmitted = 0;	// Wine's own files left out, which Wine puts back

	// Global config
	if (exportGlobalConfig && !globalConfig.isEmpty()) {
		QTemporaryFile* pTempFile = new QTemporaryFile();
		pTempFile->open();
		pTempFile->write(globalConfig.toUtf8());
		pTempFile->close();

		int ArcIndex = Archive.AddFile("GlobalConfig.ini");
		if (ArcIndex != -1)
			Files.insert(ArcIndex, pTempFile);
		else
			delete pTempFile;
	}

	// Per-box files
	for (const QString& boxName : boxNames) {
		if (pProgress->IsCanceled()) break;

		QString rootPath = boxRoots.value(boxName);
		QString configSection = boxConfigs.value(boxName);

		// Write box config as BoxName.ini with [BoxName] section header
		QTemporaryFile* pConfigFile = new QTemporaryFile();
		pConfigFile->open();
		pConfigFile->write(("[" + boxName + "]\n").toUtf8());
		pConfigFile->write(configSection.toUtf8());
		pConfigFile->close();

		int ConfigIndex = Archive.AddFile(boxName + ".ini");
		if (ConfigIndex != -1)
			Files.insert(ConfigIndex, pConfigFile);
		else
			delete pConfigFile;

#ifndef _WIN32
		// The box's folder with its links, modes and deletion marks, see above.
		QList<SBoxFile> BoxFiles;
		QStringList Manifest, Skipped;
		qint64 Omitted = 0;
		CollectBoxFolder(rootPath, QString(), BoxFiles, Manifest, Skipped, pProgress, params.value("omit_wine").toBool(), &Omitted);
		AllOmitted += Omitted;
		foreach(const SBoxFile& BoxFile, BoxFiles) {
			int ArcIndex = Archive.AddFile(boxName + "/" + BoxFile.Rel);
			if (ArcIndex != -1) {
				Files.insert(ArcIndex, new QFileXProgress(rootPath + "/" + BoxFile.Rel, pProgress, &Archive));
				// 7-Zip's own way to keep a mode: other tools put it back too
				Attributes.insert(ArcIndex, 0x8000 | 0x20 | ((BoxFile.Mode & 0xFFFF) << 16));
				Archive.FileProperty(ArcIndex, "MTime", (qulonglong)BoxFile.Time);
			}
		}
		foreach(const QString& Rel, Skipped)
			AllSkipped.append(boxName + "/" + Rel);
		QTemporaryFile* pManifestFile = new QTemporaryFile();
		pManifestFile->open();
		pManifestFile->write((Manifest.join("\n") + "\n").toUtf8());
		pManifestFile->close();
		int ManifestIndex = Archive.AddFile(boxName + ".manifest");
		if (ManifestIndex != -1)
			Files.insert(ManifestIndex, pManifestFile);
		else
			delete pManifestFile;
#else
		// Add all box files
		QStringList FileList = ListDir(rootPath + "\\");
		for (const QString& File : FileList) {
			if (pProgress->IsCanceled()) break;

			StrPair RootName = Split2(File, "\\", true);
			if (RootName.second.isEmpty()) {
				RootName.second = RootName.first;
				RootName.first = "";
			}
			int ArcIndex = Archive.AddFile(boxName + "/" + RootName.second);
			if (ArcIndex != -1) {
				QString FileName = (RootName.first.isEmpty() ? rootPath + "\\" : RootName.first) + RootName.second;
				Files.insert(ArcIndex, new QFileXProgress(FileName, pProgress, &Archive));
				Attributes.insert(ArcIndex, GetFileAttributesW(QString(FileName).replace("/", "\\").toStdWString().c_str()));
			}
		}
#endif
	}

	if (params.contains("password"))
		Archive.SetPassword(params["password"].toString());

	SArcInfo Info = GetArcInfo(exportPath);

	SCompressParams CompressParams;
	CompressParams.iLevel = params["level"].toInt();
	CompressParams.bSolid = params["solid"].toBool();
	CompressParams.b7z = Info.ArchiveExt != "zip";

	SB_STATUS Status = SB_OK;
	if (!pProgress->IsCanceled()) {
		if (!Archive.Update(&Files, true, &CompressParams, &Attributes))
			Status = SB_ERR((ESbieMsgCodes)SBX_7zCreateFailed);
	}

	// What was written, and why it is small where Wine's files were left out
	if (!Status.IsError() && !pProgress->IsCanceled()) {
		QString Text = CBoxTransferDialog::tr("Exported to %1 (%2).").arg(exportPath).arg(FormatSize(QFileInfo(exportPath).size()));
		if (AllOmitted > 0)
			Text += " " + CBoxTransferDialog::tr("%1 of Wine's own files were left out: Wine puts them back at the first start after the import.").arg(FormatSize(AllOmitted));
		QMetaObject::invokeMethod(theGUI, [Text]() { theGUI->OnLogMessage(Text); }, Qt::QueuedConnection);
	}

	// An archive that is not all of a box is said to be one.
	if (!AllSkipped.isEmpty() && !Status.IsError() && !pProgress->IsCanceled()) {
		QMetaObject::invokeMethod(theGUI, [AllSkipped, exportPath]() {
			QString List = QStringList(AllSkipped.mid(0, 15)).join("\n");
			if (AllSkipped.size() > 15)
				List += "\n" + CBoxTransferDialog::tr("... and %1 more").arg(AllSkipped.size() - 15);
			QMessageBox::warning(theGUI, "Sandboxie-Plus", CBoxTransferDialog::tr("%1 was written, but these could not be read and are not in it:\n\n%2").arg(exportPath).arg(List));
		}, Qt::QueuedConnection);
	}

#ifdef _WIN32 // box images: Windows only
	// Unmount boxes that we mounted for this export
	if (!boxesToUnmount.isEmpty()) {
		QMetaObject::invokeMethod(theGUI, [boxesToUnmount]() {
			for (const QString& boxName : boxesToUnmount) {
				CSandBoxPtr pBox = theAPI->GetBoxByName(boxName);
				if (pBox) {
					auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
					if (pBoxEx)
						pBoxEx->ImBoxUnmount();
				}
			}
		}, Qt::QueuedConnection);
	}
#endif

	pProgress->Finish(Status);
}

void ExportMultiBoxes(QWidget* parent, const QList<CSandBoxPtr>& SandBoxes)
{
	if (!CArchive::IsInit()) {
		QMessageBox::critical(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("7-Zip library is not available."));
		return;
	}

	QStringList selectedBoxes;
	bool exportGlobalConfig = false;
	bool exportSeparateFiles = false;
	bool mustEncrypt = false;

	// For single box, skip selection dialog
	if (SandBoxes.size() == 1) {
		auto pBoxEx = SandBoxes.first().objectCast<CSandBoxPlus>();
		if (!pBoxEx) return;

		if (theAPI->HasProcesses(pBoxEx->GetName())) {
			QMessageBox::warning(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("Cannot export: Sandbox has running processes."));
			return;
		}

		selectedBoxes.append(pBoxEx->GetName());
		mustEncrypt = pBoxEx->UseImageFile();
	}
	else {
		// 1. Show selection dialog for multiple boxes
		CBoxTransferDialog dlg(CBoxTransferDialog::eExport, parent);
		dlg.PopulateExportList(SandBoxes);
		if (theGUI->SafeExec(&dlg) != QDialog::Accepted)
			return;

		selectedBoxes = dlg.GetSelectedBoxes();
		exportGlobalConfig = dlg.ExportGlobalConfig();
		exportSeparateFiles = dlg.ExportSeparateFiles();

		if (selectedBoxes.isEmpty() && !exportGlobalConfig) {
			QMessageBox::information(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("Nothing selected for export."));
			return;
		}

		if (exportSeparateFiles && selectedBoxes.isEmpty()) {
			QMessageBox::information(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("No boxes selected for separate file export."));
			return;
		}

		// Check if any selected box requires encryption
		for (const QString& boxName : selectedBoxes) {
			CSandBoxPtr pBox = theAPI->GetBoxByName(boxName);
			if (pBox) {
				auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
				if (pBoxEx && pBoxEx->UseImageFile()) {
					mustEncrypt = true;
					break;
				}
			}
		}
	}

	// 2. Compression options
	CCompressDialog compDlg(parent);
	if (mustEncrypt)
		compDlg.SetMustEncrypt();
	if (theGUI->SafeExec(&compDlg) != QDialog::Accepted)
		return;

	// 3. Password if encryption selected
	QString Password;
	if (compDlg.UseEncryption()) {
		CBoxImageWindow pwWnd(CBoxImageWindow::eExport, parent);
		if (theGUI->SafeExec(&pwWnd) != QDialog::Accepted)
			return;
		Password = pwWnd.GetPassword();
	}

	// 4. Pre-collect data on main thread
	QStringList validBoxes;
	QMap<QString, QString> boxRoots;
	QMap<QString, QString> boxConfigs;
	QStringList boxesToUnmount; // Track boxes we mount so we can unmount them after export

	for (const QString& boxName : selectedBoxes) {
		CSandBoxPtr pBox = theAPI->GetBoxByName(boxName);
		if (!pBox) continue;
		QString boxDisplayName = CSandMan::GetBoxDisplayName(pBox);

		// Check running processes (skip for single box - already checked above)
		if (SandBoxes.size() > 1 && theAPI->HasProcesses(boxName)) {
			int ret = QMessageBox::warning(parent, "Sandboxie-Plus",
				CBoxTransferDialog::tr("Sandbox '%1' has running processes. Skip it?").arg(boxDisplayName),
				QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
			if (ret == QMessageBox::Cancel) return;
			if (ret == QMessageBox::Yes) continue;
		}

		auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
		if (!pBoxEx) continue;

#ifdef _WIN32 // box images: Windows only
		// Handle encrypted boxes - ensure they are mounted before export
		if (pBoxEx->UseImageFile()) {
			bool wasAlreadyMounted = !pBoxEx->GetMountRoot().isEmpty();
			bool needsMount = !wasAlreadyMounted;
			bool needsRemount = wasAlreadyMounted && !IsElevated();

			if (needsMount || needsRemount) {
				// Need to prompt for password to mount or remount
				CBoxImageWindow window(CBoxImageWindow::eMount, parent);
				window.setWindowTitle(CBoxTransferDialog::tr("Mount '%1' for Export").arg(boxDisplayName));
				if (theGUI->SafeExec(&window) != QDialog::Accepted) {
					int ret = QMessageBox::warning(parent, "Sandboxie-Plus",
						CBoxTransferDialog::tr("Encrypted sandbox '%1' is not mounted. Skip it?").arg(boxDisplayName),
						QMessageBox::Yes | QMessageBox::Cancel);
					if (ret == QMessageBox::Cancel) return;
					continue; // Skip this box
				}

				// Unmount first if already mounted (remount case)
				if (needsRemount) {
					SB_STATUS Status = pBoxEx->ImBoxUnmount();
					if (Status.IsError()) {
						QMessageBox::warning(parent, "Sandboxie-Plus",
							CBoxTransferDialog::tr("Failed to unmount '%1' for remounting.").arg(boxDisplayName));
						continue;
					}
				}

				// Mount with appropriate protection level
				// iProtect=2 means don't require admin privileges (admin_only=0)
				SB_STATUS Status = pBoxEx->ImBoxMount(window.GetPassword(), IsElevated() ? 1 : 2, true);
				if (Status.IsError()) {
					QMessageBox::warning(parent, "Sandboxie-Plus",
						CBoxTransferDialog::tr("Failed to mount encrypted sandbox '%1'.").arg(boxDisplayName));
					continue;
				}

				// Only unmount after export if the box wasn't mounted before we started
				if (needsMount)
					boxesToUnmount.append(boxName);
			}
		}
#endif

		if (!pBoxEx->IsInitialized()) {
			// Empty box - still export the config but warn
		}

		boxRoots.insert(boxName, pBoxEx->GetFileRoot());
		boxConfigs.insert(boxName, pBoxEx->SbieIniGetEx(boxName, ""));
		validBoxes.append(boxName);
	}

	QString globalConfig;
	if (exportGlobalConfig)
		globalConfig = theAPI->SbieIniGetEx("GlobalSettings", "");

	// 5. File/folder dialog and export
	QVariantMap vParams;
	if (!Password.isEmpty())
		vParams["password"] = Password;
	vParams["level"] = compDlg.GetLevel();
	vParams["solid"] = compDlg.MakeSolid();
	vParams["omit_wine"] = compDlg.OmitWineFiles();

	if (exportSeparateFiles) {
		// Folder picker for separate files export
		QString FolderPath = QFileDialog::getExistingDirectory(parent, CBoxTransferDialog::tr("Select Export Folder"));
		if (FolderPath.isEmpty())
			return;

		// Export each box to its own file
		for (const QString& boxName : validBoxes) {
			QString boxPath = FolderPath + "/" + boxName + ".7z";

			QStringList singleBox;
			singleBox.append(boxName);

			QMap<QString, QString> singleBoxRoots;
			singleBoxRoots.insert(boxName, boxRoots.value(boxName));

			QMap<QString, QString> singleBoxConfigs;
			singleBoxConfigs.insert(boxName, boxConfigs.value(boxName));

			// Only include this box in unmount list if we mounted it
			QStringList singleBoxUnmount;
			if (boxesToUnmount.contains(boxName))
				singleBoxUnmount.append(boxName);

			CSbieProgressPtr pProgress = CSbieProgressPtr(new CSbieProgress());
			QtConcurrent::run(ExportMultiBoxesAsync, pProgress, boxPath, singleBox, singleBoxRoots, singleBoxConfigs, false, QString(), vParams, singleBoxUnmount);
			theGUI->AddAsyncOp(pProgress, false, CBoxTransferDialog::tr("Exporting: %1").arg(boxPath));
		}

		// Export global config separately if requested
		if (exportGlobalConfig && !globalConfig.isEmpty()) {
			QString globalPath = FolderPath + "/GlobalConfig.7z";
			QStringList emptyBoxes;

			CSbieProgressPtr pProgress = CSbieProgressPtr(new CSbieProgress());
			QtConcurrent::run(ExportMultiBoxesAsync, pProgress, globalPath, emptyBoxes, QMap<QString, QString>(), QMap<QString, QString>(), true, globalConfig, vParams, QStringList());
			theGUI->AddAsyncOp(pProgress, false, CBoxTransferDialog::tr("Exporting: %1").arg(globalPath));
		}
	} else {
		// Single archive export
		QString defaultName = (validBoxes.size() == 1) ? validBoxes.first() : "SandboxExport";
		QString Path = QFileDialog::getSaveFileName(parent, CBoxTransferDialog::tr("Export Sandbox"),
			defaultName + compDlg.GetFormat(),
			CBoxTransferDialog::tr("7-Zip Archive (*.7z);;Zip Archive (*.zip)"));
		if (Path.isEmpty())
			return;

		CSbieProgressPtr pProgress = CSbieProgressPtr(new CSbieProgress());
		QtConcurrent::run(ExportMultiBoxesAsync, pProgress, Path, validBoxes, boxRoots, boxConfigs, exportGlobalConfig, globalConfig, vParams, boxesToUnmount);
		theGUI->AddAsyncOp(pProgress, false, CBoxTransferDialog::tr("Exporting: %1").arg(Path));
	}
}


///////////////////////////////////////////////////////////////////////////////
// Import
//

// Helper function to extract section content from INI data
// Returns the content of the specified section without the [section] header
// If no section header is found, returns the entire content (for old format compatibility)
static QString ExtractIniSection(const QString& iniContent, const QString& sectionName)
{
	QString content = iniContent;

	// Look for the section header [sectionName]
	QRegularExpression sectionRegex("^\\s*\\[" + QRegularExpression::escape(sectionName) + "\\]\\s*$",
		QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
	QRegularExpressionMatch match = sectionRegex.match(content);

	if (!match.hasMatch()) {
		// No section header found - check if content starts with any section header
		QRegularExpression anySectionRegex("^\\s*\\[.*\\]\\s*$", QRegularExpression::MultilineOption);
		if (!anySectionRegex.match(content).hasMatch()) {
			// No section headers at all - return content as-is (old format)
			return content;
		}
		// Has section headers but not the one we want - return empty
		return QString();
	}

	// Found the section - extract content after it until next section or end
	int sectionStart = match.capturedEnd();

	// Find the next section header (if any)
	QRegularExpression nextSectionRegex("^\\s*\\[.*\\]\\s*$", QRegularExpression::MultilineOption);
	QRegularExpressionMatch nextMatch = nextSectionRegex.match(content, sectionStart);

	int sectionEnd = nextMatch.hasMatch() ? nextMatch.capturedStart() : content.length();

	QString sectionContent = content.mid(sectionStart, sectionEnd - sectionStart).trimmed();

	// Add trailing newline if content is not empty
	if (!sectionContent.isEmpty() && !sectionContent.endsWith('\n'))
		sectionContent += '\n';

	return sectionContent;
}

//
// the archived box configuration replaces the whole ini section of the target
// box, which would also drop the FileRootPath the files are being restored to.
// this returns the unexpanded root pattern that must be written back, or an
// empty string when the box can keep inheriting its root.
//
// the pattern is read before any box image is mounted, so a temporary mount
// path never ends up in the configuration.
//

static QString GetImportRootSetting(const CSandBoxPtr& pBox, bool importGlobalConfig)
{
	// a root the box has itself (custom import location, existing box) is always kept
	QString root = pBox->GetText("FileRootPath");
	if (!root.isEmpty())
		return root;

	// an inherited root only needs pinning when the imported global settings may
	// move it away from where the files are extracted to
	if (!importGlobalConfig)
		return QString();

	root = pBox->GetText("FileRootPath", QString(), true, true, true);
	if (!root.isEmpty())
		return root;
	root = pBox->GetText("BoxRootFolder", QString(), true, true, true);
	if (!root.isEmpty())
		return root + "\\Sandbox\\%SANDBOX%";
	return theAPI->GetStdBoxLocations().first();
}

static QString PrepareImportedBoxConfig(const QString& rawContent, const QString& archiveName, const QString& rootSetting)
{
	// handles both the old format (no section header) and the new one ([BoxName] header)
	QString configContent = ExtractIniSection(rawContent, archiveName);

	// the archived root belongs to the source machine, the box location is decided here
	configContent.remove(QRegularExpression("^[\\t ]*FileRootPath[\\t ]*=[^\\r\\n]*(?:\\r?\\n|$)",
		QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption));

	if (!configContent.trimmed().isEmpty() && !rootSetting.isEmpty())
		configContent.prepend("FileRootPath=" + rootSetting + "\n");
	return configContent;
}

static void ImportMultiBoxesAsync(const CSbieProgressPtr& pProgress, const QString& importPath, const QString& password,
	const QMap<QString, QString>& boxNameMapping, const QMap<QString, QString>& boxRoots,
	const QMap<QString, QString>& boxRootSettings,
	bool importGlobalConfig, const QStringList& boxesToUnmount)
{
	CArchive Archive(importPath);

	if (!password.isEmpty())
		Archive.SetPassword(password);

	if (Archive.Open() != ERR_7Z_OK) {
		pProgress->Finish(SB_ERR((ESbieMsgCodes)SBX_7zOpenFailed));
		return;
	}

	QMap<int, QIODevice*> Files;

	// Collect config data to apply after extraction
	struct SConfigEntry {
		int ArcIndex;
		QString ArchiveBoxName;  // Original box name in archive (for section extraction)
		QString TargetBoxName;   // Target box name for import
		QString TempPath;
	};
	QList<SConfigEntry> configEntries;
	QMap<QString, QString> manifestPaths; // target box -> the extracted manifest (Linux)
	QMap<int, QString> extractedPaths;    // what went into a box's folder, to give it its time back (Linux)
	int globalConfigIndex = -1;
	QString globalConfigTempPath;

	// First pass: detect if this is a single-box archive (has root-level BoxConfig.ini)
	bool isSingleBoxArchive = false;
	for (int i = 0; i < Archive.FileCount(); i++) {
		int ArcIndex = Archive.FindByIndex(i);
		QString FilePath = Archive.FileProperty(ArcIndex, "Path").toString();
		FilePath.replace("\\", "/");
		if (FilePath == "BoxConfig.ini") {
			isSingleBoxArchive = true;
			break;
		}
	}

	// For single-box archives, get the target box name from the mapping
	QString singleBoxArchiveName;
	QString singleBoxTargetName;
	QString singleBoxRoot;
	if (isSingleBoxArchive && boxNameMapping.size() == 1) {
		singleBoxArchiveName = boxNameMapping.firstKey();
		singleBoxTargetName = boxNameMapping.first();
		singleBoxRoot = boxRoots.value(singleBoxTargetName);
	}

	for (int i = 0; i < Archive.FileCount(); i++) {
		int ArcIndex = Archive.FindByIndex(i);
		if (Archive.FileProperty(ArcIndex, "IsDir").toBool())
			continue;

		QString FilePath = Archive.FileProperty(ArcIndex, "Path").toString();
		FilePath.replace("\\", "/");

		// Check for root-level GlobalConfig.ini
		if (FilePath == "GlobalConfig.ini" && importGlobalConfig) {
			QString TempPath = QDir::tempPath() + "/SbiePlus_GlobalConfig_" + QString::number(QCoreApplication::applicationPid()) + ".ini";
			globalConfigIndex = ArcIndex;
			globalConfigTempPath = TempPath;
			Files.insert(ArcIndex, new QFileXProgress(TempPath, pProgress, &Archive));
			continue;
		}

		if (isSingleBoxArchive && !singleBoxRoot.isEmpty()) {
			// Single-box archive: files are at root level
			if (FilePath == "BoxConfig.ini") {
				// Extract config to temp, apply later (old format - no section header)
				QString TempPath = QDir::tempPath() + "/SbiePlus_BoxConfig_" + singleBoxTargetName + "_" + QString::number(QCoreApplication::applicationPid()) + ".ini";
				SConfigEntry entry;
				entry.ArcIndex = ArcIndex;
				entry.ArchiveBoxName = singleBoxArchiveName;
				entry.TargetBoxName = singleBoxTargetName;
				entry.TempPath = TempPath;
				configEntries.append(entry);
				Files.insert(ArcIndex, new QFileXProgress(TempPath, pProgress, &Archive));
			} else {
				// Regular file - extract to box root
				QString TargetPath = CArchive::PrepareExtraction(FilePath, singleBoxRoot + "/");
				if (TargetPath.isEmpty()) // entry tried to escape the box root
					continue;
				extractedPaths.insert(ArcIndex, TargetPath);
				Files.insert(ArcIndex, new QFileXProgress(TargetPath, pProgress, &Archive));
			}
		} else {
			// Multi-box archive: check for new format (BoxName.ini) or old format (BoxName/...)
			int sep = FilePath.indexOf('/');

			// Check for new format: BoxName.ini at root level
			if (sep <= 0 && FilePath.endsWith(".ini", Qt::CaseInsensitive)) {
				QString archiveBoxName = FilePath.left(FilePath.length() - 4); // Remove .ini
				if (!boxNameMapping.contains(archiveBoxName))
					continue;

				QString newBoxName = boxNameMapping.value(archiveBoxName);
				QString TempPath = QDir::tempPath() + "/SbiePlus_BoxConfig_" + newBoxName + "_" + QString::number(QCoreApplication::applicationPid()) + ".ini";
				SConfigEntry entry;
				entry.ArcIndex = ArcIndex;
				entry.ArchiveBoxName = archiveBoxName;
				entry.TargetBoxName = newBoxName;
				entry.TempPath = TempPath;
				configEntries.append(entry);
				Files.insert(ArcIndex, new QFileXProgress(TempPath, pProgress, &Archive));
				continue;
			}

#ifndef _WIN32
			// the list of what an archive cannot hold, see ApplyBoxManifest
			if (sep <= 0 && FilePath.endsWith(".manifest")) {
				QString archiveBoxName = FilePath.left(FilePath.length() - 9);
				if (!boxNameMapping.contains(archiveBoxName))
					continue;
				QString newBoxName = boxNameMapping.value(archiveBoxName);
				QString TempPath = QDir::tempPath() + "/SbiePlus_BoxManifest_" + newBoxName + "_" + QString::number(QCoreApplication::applicationPid()) + ".txt";
				manifestPaths.insert(newBoxName, TempPath);
				Files.insert(ArcIndex, new QFileXProgress(TempPath, pProgress, &Archive));
				continue;
			}
#endif

			if (sep <= 0) continue;

			QString archiveBoxName = FilePath.left(sep);
			QString relPath = FilePath.mid(sep + 1);

			if (!boxNameMapping.contains(archiveBoxName))
				continue;

			QString newBoxName = boxNameMapping.value(archiveBoxName);
			QString boxRoot = boxRoots.value(newBoxName);
			if (boxRoot.isEmpty()) continue;

			if (relPath == "BoxConfig.ini") {
				// Old format: Extract config to temp, apply later
				QString TempPath = QDir::tempPath() + "/SbiePlus_BoxConfig_" + newBoxName + "_" + QString::number(QCoreApplication::applicationPid()) + ".ini";
				SConfigEntry entry;
				entry.ArcIndex = ArcIndex;
				entry.ArchiveBoxName = archiveBoxName;
				entry.TargetBoxName = newBoxName;
				entry.TempPath = TempPath;
				configEntries.append(entry);
				Files.insert(ArcIndex, new QFileXProgress(TempPath, pProgress, &Archive));
			} else {
				// Regular file - extract to box root
				QString TargetPath = CArchive::PrepareExtraction(relPath, boxRoot + "/");
				if (TargetPath.isEmpty()) // entry tried to escape the box root
					continue;
				extractedPaths.insert(ArcIndex, TargetPath);
				Files.insert(ArcIndex, new QFileXProgress(TargetPath, pProgress, &Archive));
			}
		}
	}

	SB_STATUS Status = SB_OK;
	if (!Archive.Extract(&Files))
		Status = SB_ERR((ESbieMsgCodes)SBX_7zExtractFailed);

#ifdef PRODUCT_WINEBOXIE
	if (!Status.IsError()) {
		for (auto I = extractedPaths.constBegin(); I != extractedPaths.constEnd(); ++I)
			SetArchiveTime(I.value(), Archive.FileProperty(I.key(), "MTime").toULongLong());
	}
	for (auto I = manifestPaths.constBegin(); I != manifestPaths.constEnd(); ++I) {
		QFile File(I.value());
		if (!Status.IsError() && !pProgress->IsCanceled() && File.open(QFile::ReadOnly)) {
			QStringList Failed = ApplyBoxManifest(boxRoots.value(I.key()), QString::fromUtf8(File.readAll()));
			File.close();
			if (!Failed.isEmpty()) {
				qDebug() << "import of" << I.key() << ": could not be put back:" << Failed;
				Status = SB_ERR((ESbieMsgCodes)SBX_7zExtractFailed);
			}
		}
		File.remove();
	}
	// A prefix of another account made this user's: its Windows profile, the registry, the links
	QMap<QString, QString> OldHomes;	// target box -> the home folder it came from, where that was another
	if (!Status.IsError() && !pProgress->IsCanceled()) {
		for (const QString& newBoxName : boxNameMapping.values()) {
			QString OldHome;
			QStringList Notes = CWineAPI::AdaptPrefixToUser(boxRoots.value(newBoxName), &OldHome);
			if (!OldHome.isEmpty())
				OldHomes.insert(newBoxName, OldHome);
			if (!Notes.isEmpty()) {
				QString Text = CBoxTransferDialog::tr("Box %1 was made yours: %2").arg(newBoxName).arg(Notes.join(" "));
				QMetaObject::invokeMethod(theGUI, [Text]() { theGUI->OnLogMessage(Text); }, Qt::QueuedConnection);
			}
		}
	}
#endif

	if (!Status.IsError() && !pProgress->IsCanceled()) {

		// Apply global config
		if (globalConfigIndex != -1 && !globalConfigTempPath.isEmpty()) {
			QFile File(globalConfigTempPath);
			if (File.open(QFile::ReadOnly)) {
				QMetaObject::invokeMethod(theAPI, "SbieIniSetSection", Qt::BlockingQueuedConnection,
					Q_ARG(QString, QString("GlobalSettings")),
					Q_ARG(QString, QString::fromUtf8(File.readAll()))
				);
				File.close();
			}
			File.remove();
		}

		// Apply box configs
		for (const SConfigEntry& entry : configEntries) {
			QFile File(entry.TempPath);
			if (File.open(QFile::ReadOnly)) {
				QString rawContent = QString::fromUtf8(File.readAll());
				File.close();

				QString configContent = PrepareImportedBoxConfig(rawContent, entry.ArchiveBoxName,
					boxRootSettings.value(entry.TargetBoxName));
#ifndef _WIN32
				// what the box's settings say of the old home folder: its programs, folders it is given
				QString OldHome = OldHomes.value(entry.TargetBoxName);
				if (!OldHome.isEmpty()) {
					configContent.replace(QRegularExpression("(^|[=|\"\\s,])" + QRegularExpression::escape(OldHome) + "(?=/|$|[\"\\s,|])", QRegularExpression::MultilineOption),
						"\\1" + QDir::homePath());
				}
#endif

				QMetaObject::invokeMethod(theAPI, "SbieIniSetSection", Qt::BlockingQueuedConnection,
					Q_ARG(QString, entry.TargetBoxName),
					Q_ARG(QString, configContent)
				);
			}
			File.remove();
		}

		// Update imported boxes on main thread
		for (const QString& newBoxName : boxNameMapping.values()) {
			QMetaObject::invokeMethod(theGUI, [newBoxName]() {
				CSandBoxPtr pBox = theAPI->GetBoxByName(newBoxName);
				if (pBox) {
					auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
					if (pBoxEx) {
						pBoxEx->UpdateSize();
						if (theConf->GetBool("Options/ScanStartMenu", true))
							pBoxEx->ScanStartMenu();
					}
				}
			}, Qt::QueuedConnection);
		}
	} else {
		// Clean up temp files on error
		if (!globalConfigTempPath.isEmpty())
			QFile::remove(globalConfigTempPath);
		for (const SConfigEntry& entry : configEntries)
			QFile::remove(entry.TempPath);
	}

#ifdef _WIN32 // box images: Windows only
	// Unmount boxes that we mounted for this import
	if (!boxesToUnmount.isEmpty()) {
		QMetaObject::invokeMethod(theGUI, [boxesToUnmount]() {
			for (const QString& boxName : boxesToUnmount) {
				CSandBoxPtr pBox = theAPI->GetBoxByName(boxName);
				if (pBox) {
					auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
					if (pBoxEx)
						pBoxEx->ImBoxUnmount();
				}
			}
		}, Qt::QueuedConnection);
	}
#endif

	pProgress->Finish(Status);
}

// Helper structure for scanning archive contents
struct SArchiveInfo {
	QString Path;
	QString Password;
	quint64 ImageSize = 0;
	QStringList BoxNames;
	bool HasGlobalConfig = false;
	bool IsSingleBox = false;
};

static QString ReadArchivedBoxAlias(const QByteArray& configData, const QString& boxName)
{
	QString config = ExtractIniSection(QString::fromUtf8(configData), boxName);
	QRegularExpression aliasExp("^\\s*BoxAlias\\s*=\\s*(.*)$",
		QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
	QRegularExpressionMatch match = aliasExp.match(config);
	return match.hasMatch() ? match.captured(1).trimmed() : QString();
}

static QMap<QString, QString> ReadArchiveBoxAliases(const QString& path,
	const QString& password, const QStringList& boxNames)
{
	QMap<QString, QString> aliases;
	CArchive Archive(path);
	if (!password.isEmpty())
		Archive.SetPassword(password);
	if (Archive.Open() != ERR_7Z_OK)
		return aliases;

	QMap<int, QString> boxConfigIndexes;
	for (int i = 0; i < Archive.FileCount(); i++) {
		int ArcIndex = Archive.FindByIndex(i);
		QString filePath = Archive.FileProperty(ArcIndex, "Path").toString();
		filePath.replace("\\", "/");

		if (filePath.compare("BoxConfig.ini", Qt::CaseInsensitive) == 0) {
			if (boxNames.count() == 1)
				boxConfigIndexes.insert(ArcIndex, boxNames.first());
			continue;
		}

		int separator = filePath.indexOf('/');
		if (separator > 0) {
			if (filePath.mid(separator + 1).compare("BoxConfig.ini", Qt::CaseInsensitive) == 0)
				boxConfigIndexes.insert(ArcIndex, filePath.left(separator));
		}
		else if (filePath.endsWith(".ini", Qt::CaseInsensitive)
			&& filePath.compare("GlobalConfig.ini", Qt::CaseInsensitive) != 0) {
			boxConfigIndexes.insert(ArcIndex, filePath.left(filePath.length() - 4));
		}
	}

	QMap<int, QIODevice*> configFiles;
	QMap<int, QBuffer*> configBuffers;
	for (auto it = boxConfigIndexes.constBegin(); it != boxConfigIndexes.constEnd(); ++it) {
		QBuffer* pBuffer = new QBuffer();
		configFiles.insert(it.key(), pBuffer);
		configBuffers.insert(it.key(), pBuffer);
	}
	if (!configFiles.isEmpty() && Archive.Extract(&configFiles, false)) {
		for (auto it = boxConfigIndexes.constBegin(); it != boxConfigIndexes.constEnd(); ++it) {
			QString alias = ReadArchivedBoxAlias(configBuffers.value(it.key())->data(), it.value());
			if (!alias.isEmpty())
				aliases.insert(it.value(), alias);
		}
	}
	qDeleteAll(configBuffers);
	Archive.Close();
	return aliases;
}

static bool ScanArchive(QWidget* parent, const QString& path, SArchiveInfo& info)
{
	info.Path = path;
	info.Password.clear();
	info.BoxNames.clear();
	info.HasGlobalConfig = false;
	info.IsSingleBox = false;

	CArchive Archive(path);
	int Ret = Archive.Open();

	if (Ret == ERR_7Z_PASSWORD_REQUIRED) {
		for (;;) {
			CBoxImageWindow window(CBoxImageWindow::eImport, parent);
			window.setWindowTitle(CBoxTransferDialog::tr("Password for %1").arg(Split2(path, "/", true).second));
			if (theGUI->SafeExec(&window) != QDialog::Accepted)
				return false;
			Archive.SetPassword(window.GetPassword());
			Ret = Archive.Open();
			if (Ret != ERR_7Z_OK) {
				QMessageBox::critical(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("Failed to open archive, wrong password?"));
				continue;
			}
			info.Password = window.GetPassword();
			info.ImageSize = window.GetImageSize();
			break;
		}
	}

	if (Ret != ERR_7Z_OK) {
		QMessageBox::critical(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("Failed to open archive (%1): %2").arg(path).arg(Ret));
		return false;
	}

	QSet<QString> boxNamesSet;
	bool hasSingleBoxConfig = false;

	for (int i = 0; i < Archive.FileCount(); i++) {
		int ArcIndex = Archive.FindByIndex(i);
		QString FilePath = Archive.FileProperty(ArcIndex, "Path").toString();
		FilePath.replace("\\", "/");

		if (FilePath == "GlobalConfig.ini") {
			info.HasGlobalConfig = true;
			continue;
		}

		if (FilePath == "BoxConfig.ini") {
			hasSingleBoxConfig = true;
			continue;
		}

		int sep = FilePath.indexOf('/');
		if (sep > 0) {
			// Old format: BoxName/... - extract box name from folder
			QString boxName = FilePath.left(sep);
			boxNamesSet.insert(boxName);
		} else if (FilePath.endsWith(".ini", Qt::CaseInsensitive) && FilePath != "GlobalConfig.ini") {
			// New format: BoxName.ini at root level - extract box name from filename
			QString boxName = FilePath.left(FilePath.length() - 4);
			boxNamesSet.insert(boxName);
		}
	}

	if (hasSingleBoxConfig) {
		// Single-box archive (legacy format): derive box name from archive file name
		info.IsSingleBox = true;
		StrPair PathName = Split2(path, "/", true);
		if (PathName.second.isEmpty())
			PathName = Split2(path, "\\", true);
		StrPair NameEx = Split2(PathName.second, ".", true);
		info.BoxNames.append(NameEx.first);
	} else {
		info.BoxNames = boxNamesSet.values();
		info.BoxNames.sort(Qt::CaseInsensitive);
	}

	Archive.Close();

	return true;
}

QStringList ImportMultiBoxes(QWidget* parent)
{
	if (!CArchive::IsInit()) {
		QMessageBox::critical(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("7-Zip library is not available."));
		return QStringList();
	}

	// 1. Pick archives (multiple selection)
	QStringList Paths = QFileDialog::getOpenFileNames(parent, CBoxTransferDialog::tr("Select Archives"),
		"", CBoxTransferDialog::tr("7-Zip Archive (*.7z);;Zip Archive (*.zip);;All Archives (*.7z *.zip)"));
	if (Paths.isEmpty())
		return QStringList();

	// 2. Scan all archives and collect box info
	QList<SArchiveInfo> archiveInfos;
	QList<CBoxTransferDialog::SImportBoxInfo> allBoxes;
	bool hasAnyGlobalConfig = false;
	QString globalConfigSourceFile;
	QString globalConfigPassword;

	for (const QString& path : Paths) {
		SArchiveInfo info;
		if (!ScanArchive(parent, path, info))
			continue; // User cancelled password or archive failed to open

		archiveInfos.append(info);

		// Track global config (only use from first archive that has it)
		if (info.HasGlobalConfig && !hasAnyGlobalConfig) {
			hasAnyGlobalConfig = true;
			globalConfigSourceFile = info.Path;
			globalConfigPassword = info.Password;
		}

		// Add boxes to the list
		for (const QString& boxName : info.BoxNames) {
			CBoxTransferDialog::SImportBoxInfo boxInfo;
			boxInfo.ArchiveName = boxName;
			boxInfo.SourceFile = info.Path;
			boxInfo.Password = info.Password;
			boxInfo.ImageSize = info.ImageSize;
			allBoxes.append(boxInfo);
		}
	}

	if (allBoxes.isEmpty() && !hasAnyGlobalConfig) {
		QMessageBox::information(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("The selected archives do not contain any sandbox data."));
		return QStringList();
	}

	// 3. Show selection dialog with all boxes from all files
	CBoxTransferDialog dlg(CBoxTransferDialog::eImport, parent);
	dlg.LoadMultiArchiveContents(allBoxes, hasAnyGlobalConfig);
	if (theGUI->SafeExec(&dlg) != QDialog::Accepted)
		return QStringList();

	QList<CBoxTransferDialog::SImportEntry> importEntries = dlg.GetImportEntries();
	bool importGlobalConfig = dlg.ExportGlobalConfig();
	QString importLocation = dlg.GetImportLocation();

	if (importEntries.isEmpty() && !importGlobalConfig) {
		QMessageBox::information(parent, "Sandboxie-Plus", CBoxTransferDialog::tr("Nothing selected for import."));
		return QStringList();
	}

	// 4. Check for duplicate import names
	QMap<QString, int> importNameCounts;
	for (const auto& entry : importEntries)
		importNameCounts[entry.ImportName]++;

	for (auto it = importNameCounts.constBegin(); it != importNameCounts.constEnd(); ++it) {
		if (it.value() > 1) {
			QMessageBox::warning(parent, "Sandboxie-Plus",
				CBoxTransferDialog::tr("Cannot import multiple boxes with the same name '%1'. Please rename them first.").arg(it.key()));
			return QStringList();
		}
	}

	// 5. Create boxes on main thread
	QMap<QString, QString> boxRoots;
	QMap<QString, QString> boxRootSettings; // FileRootPath to write back after the archived config was applied
	QList<SB_STATUS> Results;
	QList<CBoxTransferDialog::SImportEntry> validEntries;
	QStringList boxesToUnmount; // Track boxes we mount so we can unmount them after import

	for (const auto& entry : importEntries) {
		// Check if box already exists
		CSandBoxPtr pExisting = theAPI->GetBoxByName(entry.ImportName);
		if (!pExisting.isNull()) {
			int ret = QMessageBox::warning(parent, "Sandboxie-Plus",
				CBoxTransferDialog::tr("Sandbox '%1' already exists. Its configuration will be overwritten. Continue?").arg(entry.ImportName),
				QMessageBox::Yes | QMessageBox::No);
			if (ret != QMessageBox::Yes)
				continue;
			boxRoots.insert(entry.ImportName, pExisting->GetFileRoot());
			boxRootSettings.insert(entry.ImportName, GetImportRootSetting(pExisting, importGlobalConfig));
			validEntries.append(entry);
			continue;
		}

		SB_STATUS Status = theAPI->CreateBox(entry.ImportName);
		if (Status.IsError()) {
			Results.append(Status);
			continue;
		}

		CSandBoxPtr pBox = theAPI->GetBoxByName(entry.ImportName);
		if (pBox) {
			auto pBoxEx = pBox.objectCast<CSandBoxPlus>();

			//
			// move the new box to the selected location before its root is
			// read below, and before a box image is created inside it.  an
			// already existing box keeps the location it has.
			//

			if (!importLocation.isEmpty())
				pBox->SetFileRoot(importLocation);

			// capture the root pattern now, before a box image gets mounted
			boxRootSettings.insert(entry.ImportName, GetImportRootSetting(pBox, importGlobalConfig));

#ifdef _WIN32 // box images: Windows only
			if (!entry.Password.isEmpty())
			{
				Status = pBoxEx->ImBoxCreate(entry.ImageSize / 1024, entry.Password);
				if (Status.IsError()) {
					Results.append(Status);
					continue;
				}
				Status = pBoxEx->ImBoxMount(entry.Password, IsElevated() ? 1 : 2, true);
				if (!Status.IsError())
					boxesToUnmount.append(entry.ImportName);
			}
#endif

			boxRoots.insert(entry.ImportName, pBox->GetFileRoot());
		}
		validEntries.append(entry);
	}

	if (!Results.isEmpty())
		theGUI->CheckResults(Results, parent);

	if (validEntries.isEmpty() && !importGlobalConfig)
		return QStringList();

	// 6. Group entries by source file and launch async imports
	QMap<QString, QList<CBoxTransferDialog::SImportEntry>> entriesByFile;
	for (const auto& entry : validEntries)
		entriesByFile[entry.SourceFile].append(entry);

	QStringList importedNames;
	for (auto it = entriesByFile.constBegin(); it != entriesByFile.constEnd(); ++it) {
		QString sourceFile = it.key();
		const QList<CBoxTransferDialog::SImportEntry>& entries = it.value();

		// Build mapping for this file
		QMap<QString, QString> boxNameMapping;
		QStringList fileBoxesToUnmount;
		QString password;
		for (const auto& entry : entries) {
			boxNameMapping.insert(entry.ArchiveName, entry.ImportName);
			password = entry.Password; // Same password for all entries from same file
			importedNames.append(entry.ImportName);
			// Only include boxes that we mounted
			if (boxesToUnmount.contains(entry.ImportName))
				fileBoxesToUnmount.append(entry.ImportName);
		}

		// Check if this file contains global config and should import it
		bool importGlobalForThisFile = importGlobalConfig && (sourceFile == globalConfigSourceFile);

		CSbieProgressPtr pProgress = CSbieProgressPtr(new CSbieProgress());
		QtConcurrent::run(ImportMultiBoxesAsync, pProgress, sourceFile, password, boxNameMapping, boxRoots, boxRootSettings, importGlobalForThisFile, fileBoxesToUnmount);
		theGUI->AddAsyncOp(pProgress, false, CBoxTransferDialog::tr("Importing: %1").arg(sourceFile));
	}

	// Handle global config from a file with no boxes selected
	if (importGlobalConfig && !entriesByFile.contains(globalConfigSourceFile)) {
		QMap<QString, QString> emptyMapping;
		CSbieProgressPtr pProgress = CSbieProgressPtr(new CSbieProgress());
		QtConcurrent::run(ImportMultiBoxesAsync, pProgress, globalConfigSourceFile, globalConfigPassword, emptyMapping, QMap<QString, QString>(), QMap<QString, QString>(), true, QStringList());
		theGUI->AddAsyncOp(pProgress, false, CBoxTransferDialog::tr("Importing: %1").arg(globalConfigSourceFile));
	}

	return importedNames;
}
