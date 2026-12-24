#pragma once

#include <QString>
#include <QPixmap>

class QApplication;
class QTranslator;

//
// One program, several names. The same sources build Sandboxie-Plus for
// Windows and Wineboxie; a Sandboxie for programs of Linux is to follow. The
// texts in the sources - and in every translation made of them - say
// "Sandboxie" and "sandbox". What a build is called and what it calls a box
// is kept here, in one table, and put into the texts where they are shown:
// no text in the sources is written twice, no translation is touched, and
// nothing asks which build it is in but this file.
//
// Which entry of the table a build is follows from the product (../version.h);
// Sandboxie-Plus is the first, where nothing is replaced.
//
struct SBrand
{
	const char*	Name;			// what the program is called: "Sandboxie-Plus", "Wineboxie"
	const char*	PlusName;		// the name its own settings file goes by: "Sandboxie-Plus", "Wineboxie-GUI"
	bool		bReplace;		// the texts are the sources': nothing is replaced (the original)
	const char*	Box;			// what "Sandbox" is called in English: "Box"
	const char*	Website;		// where its pages are
	const char*	UpdateSoftware;	// what it is called when it asks for updates ("software=")
};

const SBrand&	Brand();

// A text as this build shows it: the program's name in the place of
// Sandboxie's, and - in English, and in a language that has a list of its
// words (translations/brand_<language>.txt) - the build's word for a sandbox.
QString			BrandText(const QString& Text, bool bTranslated = false);

// Puts the brand between the texts and the screen: a translator that asks the
// loaded translations and then replaces, and a watch on window titles (which
// are often set as they are, not as texts to translate).
void			BrandInstall(QApplication* pApp);

// A loaded translation is asked through the brand's translator, not by Qt
// itself: what it answers is in Sandboxie's words too.
void			BrandAddTranslation(QTranslator* pTranslator);
void			BrandRemoveTranslation(QTranslator* pTranslator);

// The language shown, and the folder its files are in: the list of the
// brand's words in that language is read from there.
void			BrandSetLanguage(const QString& Language, const QString& TranslationsDir);

// The picture at the side of a wizard, with this build's name on it.
QPixmap			BrandSideLogo(bool bDark);

// Keeps the picture at the side of a wizard as high as the wizard is: where
// fonts are larger than the picture was drawn for, a wizard is higher than its
// picture, and a gap shows under it. The picture is continued downwards in
// the colours of its lowest line. Called once, when the wizard is made.
void			BrandFitSideLogo(class QWizard* pWizard);

// The program's own picture, as a resource: the window icon, the logo of the
// wizards, the icon of its entry for the desktop.
QString			BrandAppIcon();

// A picture of the program's own window (":/Assets/<name>.png"): this
// build's where it has one ("<name>-Wine.png").
QString			BrandAsset(const QString& Name);
