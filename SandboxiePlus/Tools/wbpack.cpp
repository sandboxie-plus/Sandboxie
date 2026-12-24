// wbpack <archive.7z> <folder>
//
// Packs a folder into a 7z archive with the same 7-Zip the program itself
// uses (our 7z.so): the build makes troubleshooting.7z with it, so that no
// 7-Zip has to be installed where Wineboxie is built. Not shipped.

#include <QCoreApplication>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <cstdio>

#include "Archive/Archive.h"

int main(int argc, char* argv[])
{
	QCoreApplication App(argc, argv);
	QStringList Args = App.arguments();
	if (Args.count() != 3) {
		fprintf(stderr, "usage: wbpack <archive.7z> <folder>\n");
		return 2;
	}
	QString Target = Args[1], Folder = QDir(Args[2]).absolutePath();
	if (!QFileInfo(Folder).isDir()) {
		fprintf(stderr, "wbpack: %s is not a folder\n", qPrintable(Folder));
		return 2;
	}

	// always made anew: what is not in the folder any more is not in the archive
	// (the kind of archive is told by the name's end: the unfinished one keeps it)
	QString Part = QFileInfo(Target).absolutePath() + "/." + QFileInfo(Target).completeBaseName() + ".part." + QFileInfo(Target).suffix();
	QFile::remove(Part);
	CArchive Archive(Part);

	QStringList Names;
	QDirIterator It(Folder, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (It.hasNext())
		Names.append(QDir(Folder).relativeFilePath(It.next()));
	Names.sort(); // the same archive from the same files
	if (Names.isEmpty()) {
		fprintf(stderr, "wbpack: nothing in %s\n", qPrintable(Folder));
		return 1;
	}

	QMap<int, QIODevice*> Files;
	foreach(const QString& Name, Names) {
		int Index = Archive.AddFile(Name);
		if (Index == -1) {
			fprintf(stderr, "wbpack: %s could not be added\n", qPrintable(Name));
			return 1;
		}
		Files.insert(Index, new QFile(Folder + "/" + Name));
	}

	SCompressParams Params;
	Params.iLevel = 5;
	Params.bSolid = true;
	Params.b7z = true;
	if (!Archive.Update(&Files, true, &Params)) {
		fprintf(stderr, "wbpack: %s could not be written (is 7z.so there? WB_7Z_SO names it)\n", qPrintable(Part));
		QFile::remove(Part);
		return 1;
	}
	Archive.Close();
	QFile::remove(Target);
	if (!QFile::rename(Part, Target)) {
		fprintf(stderr, "wbpack: %s could not be put in place\n", qPrintable(Target));
		return 1;
	}
	return 0;
}
