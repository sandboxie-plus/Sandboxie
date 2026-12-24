#include "stdafx.h"
#include "Brand.h"

#include <QApplication>
#include <QTranslator>
#include <QRegularExpression>
#include <QPainter>
#include <QWidget>
#include <QFile>
#include <QEvent>
#include <QTimer>
#include <QLabel>
#include <QWizard>

#ifdef PRODUCT_WINEBOXIE
#define SBIE_BRAND 1
#else
#define SBIE_BRAND 0
#endif

static const SBrand g_Brands[] = {
	// the original: the texts are its own
	{ "Sandboxie-Plus",	"Sandboxie-Plus",	false,	"Sandbox",	"https://sandboxie-plus.com",	"sandboxie-plus" },
	// boxes for programs of Windows, run by Wine
	{ "Wineboxie",		"Wineboxie-GUI",	true,	"Box",		"https://wineboxie.com",		"wineboxie" },
};

const SBrand& Brand()
{
	return g_Brands[SBIE_BRAND];
}

///////////////////////////////////////////////////////////////////////////////
// The words

// A language's list: what the translation calls a sandbox, and what this build
// calls it there. "word*" stands for the word also at the start of a longer
// one (German puts words together: Sandboxinhalt).
struct SBrandWord
{
	QString From;
	QString To;
	bool	bPrefix;
};
static bool g_bEnglish = true;		// the language shown is the sources' own (a translation "to English" is them, corrected)
static QList<SBrandWord> g_Words;	// of the language shown; empty: none is known, the translation's word stays

static QString ReplaceNames(const QString& Text)
{
	// whole words only: "sandboxie-plus.com" and the like stay what they are
	static const QRegularExpression Names("\\b(Sandboxie[- ]Plus|SandboxiePlus|Sandboxie)\\b(?![.-]plus\\.com|\\.com)");
	if (!Text.contains("andboxie"))
		return Text;
	QString Out;
	int Last = 0;
	QRegularExpressionMatchIterator I = Names.globalMatch(Text);
	while (I.hasNext()) {
		QRegularExpressionMatch Match = I.next();
		QString Word = Match.captured(1);
		// the user interface's own settings file keeps its second name
		bool bIni = Word != "Sandboxie" && Text.mid(Match.capturedEnd(1), 4) == ".ini";
		Out += Text.mid(Last, Match.capturedStart(1) - Last) + (bIni ? Brand().PlusName : Brand().Name);
		Last = Match.capturedEnd(1);
	}
	return Out + Text.mid(Last);
}

// The sources' own words, English.
static QString ReplaceEnglish(const QString& Text)
{
	static const QRegularExpression Words("\\b(Sandboxes|sandboxes|Sandboxed|sandboxed|Sandbox|sandbox|Sbie Messages)\\b");
	if (!Text.contains("andbox") && !Text.contains("Sbie "))
		return Text;
	QString Box = Brand().Box, box = Box.toLower();
	QString Out;
	int Last = 0;
	QRegularExpressionMatchIterator I = Words.globalMatch(Text);
	while (I.hasNext()) {
		QRegularExpressionMatch Match = I.next();
		QString Word = Match.captured(1);
		QString New;
		if (Word == "Sandboxes") New = Box + "es";
		else if (Word == "sandboxes") New = box + "es";
		else if (Word == "Sandboxed") New = Box + "ed";
		else if (Word == "sandboxed") New = box + "ed";
		else if (Word == "Sandbox") New = Box;
		else if (Word == "sandbox") New = box;
		else New = "Messages";
		// "a sandbox" stays "a box"; "an" does not occur before it
		Out += Text.mid(Last, Match.capturedStart(1) - Last) + New;
		Last = Match.capturedEnd(1);
	}
	return Out + Text.mid(Last);
}

static QString ReplaceWords(QString Text)
{
	foreach(const SBrandWord& Word, g_Words) {
		if (!Text.contains(Word.From))
			continue;
		// a word of letters that have no gaps between words is replaced wherever it stands
		bool bPlain = Word.bPrefix || Word.From.at(0).unicode() > 0x2E7F;
		if (bPlain && !Word.bPrefix)
			Text.replace(Word.From, Word.To);
		else {
			QRegularExpression Exp("(?<![\\p{L}\\p{N}])" + QRegularExpression::escape(Word.From) + (Word.bPrefix ? QString() : QString("(?![\\p{L}\\p{N}])")), QRegularExpression::UseUnicodePropertiesOption);
			Text.replace(Exp, Word.To);
		}
	}
	return Text;
}

QString BrandText(const QString& Text, bool bTranslated)
{
	if (!Brand().bReplace || Text.isEmpty())
		return Text;
	QString New = ReplaceNames(Text);
	// The word for a sandbox: in a translated text the language's own, where a list of them is
	// there. English words stand in translations too (settings' names, what was left as it was).
	if (bTranslated && !g_Words.isEmpty())
		New = ReplaceWords(New);
	if (!bTranslated || g_bEnglish)
		New = ReplaceEnglish(New);
	return New;
}

void BrandSetLanguage(const QString& Language, const QString& TranslationsDir)
{
	g_Words.clear();
	g_bEnglish = Language.isEmpty() || Language.startsWith("en", Qt::CaseInsensitive);
	if (!Brand().bReplace || Language.isEmpty())
		return;
	// the language as it is named, then without its country: de_AT, de
	QStringList Names;
	Names << Language;
	if (Language.contains('_'))
		Names << Language.left(Language.lastIndexOf('_'));
	foreach(const QString& Name, Names) {
		QFile File(TranslationsDir + "brand_" + Name + ".txt");
		if (!File.open(QFile::ReadOnly))
			continue;
		foreach(const QString& Line, QString::fromUtf8(File.readAll()).split('\n')) {
			QString Entry = Line.trimmed();
			int Eq = Entry.indexOf('=');
			if (Entry.startsWith('#') || Eq <= 0)
				continue;
			SBrandWord Word;
			Word.From = Entry.left(Eq).trimmed();
			Word.To = Entry.mid(Eq + 1).trimmed();
			Word.bPrefix = Word.From.endsWith('*');
			if (Word.bPrefix)
				Word.From.chop(1);
			if (!Word.From.isEmpty())
				g_Words.append(Word);
		}
		// the longer first: "Sandboxen" before "Sandbox"
		std::stable_sort(g_Words.begin(), g_Words.end(), [](const SBrandWord& L, const SBrandWord& R) { return L.From.length() > R.From.length(); });
		break;
	}
}

///////////////////////////////////////////////////////////////////////////////
// Between the texts and the screen

// Asked first of all translators, and the only one Qt knows of: it asks the
// loaded translations itself, takes what they say or the text as written, and
// puts the build's words in.
class CBrandTranslator : public QTranslator
{
public:
	CBrandTranslator(QObject* pParent) : QTranslator(pParent) {}
	bool isEmpty() const override { return false; }
	QString translate(const char* context, const char* sourceText, const char* disambiguation, int n) const override
	{
		QString Text;
		// the one loaded last is asked first, as Qt does
		for (int i = m_Translations.size() - 1; i >= 0 && Text.isEmpty(); i--)
			Text = m_Translations.at(i)->translate(context, sourceText, disambiguation, n);
		bool bTranslated = !Text.isEmpty();
		if (!Brand().bReplace)
			return Text;
		if (!bTranslated) {
			if (!sourceText)
				return QString();
			Text = QString::fromUtf8(sourceText);
		}
		QString New = BrandText(Text, bTranslated);
		// nothing to say: Qt takes the text as written (and puts a count in where there is one)
		return (!bTranslated && New == Text) ? QString() : New;
	}

	QList<QTranslator*> m_Translations;
};

// Titles are often given as they are, not as texts to translate.
class CBrandTitles : public QObject
{
public:
	CBrandTitles(QObject* pParent) : QObject(pParent) {}
	bool eventFilter(QObject* pObject, QEvent* pEvent) override
	{
		if (pEvent->type() == QEvent::WindowTitleChange || pEvent->type() == QEvent::Show) {
			QWidget* pWidget = qobject_cast<QWidget*>(pObject);
			if (pWidget && pWidget->isWindow()) {
				QString Title = pWidget->windowTitle();
				QString New = BrandText(Title);
				if (New != Title)
					pWidget->setWindowTitle(New);
			}
		}
		return false;
	}
};

static CBrandTranslator* g_pTranslator = NULL;

void BrandInstall(QApplication* pApp)
{
	if (g_pTranslator)
		return;
	g_pTranslator = new CBrandTranslator(pApp);
	pApp->installTranslator(g_pTranslator);
	if (Brand().bReplace)
		pApp->installEventFilter(new CBrandTitles(pApp));
}

void BrandAddTranslation(QTranslator* pTranslator)
{
	if (!g_pTranslator) {
		qApp->installTranslator(pTranslator);	// no brand put in: as it always was
		return;
	}
	g_pTranslator->m_Translations.removeAll(pTranslator);
	g_pTranslator->m_Translations.append(pTranslator);
	// the texts on the screen are asked for again
	QEvent Event(QEvent::LanguageChange);
	QCoreApplication::sendEvent(qApp, &Event);
}

void BrandRemoveTranslation(QTranslator* pTranslator)
{
	if (!g_pTranslator) {
		qApp->removeTranslator(pTranslator);
		return;
	}
	g_pTranslator->m_Translations.removeAll(pTranslator);
}

///////////////////////////////////////////////////////////////////////////////
// The picture

QString BrandAppIcon()
{
	// boxes for Wine have a picture of their own
	if (SBIE_BRAND == 1 && QFile::exists(":/SandMan-Wine.png"))
		return ":/SandMan-Wine.png";
	return ":/SandMan.png";
}

// One per wizard: looks at the picture's place whenever the wizard changes its size or its page.
class CSideLogoFitter : public QObject
{
public:
	CSideLogoFitter(QWizard* pWizard) : QObject(pWizard), m_pWizard(pWizard), m_bPending(false)
	{
		pWizard->installEventFilter(this);
		QObject::connect(pWizard, &QWizard::currentIdChanged, this, [this](int) { Later(); });
	}

	bool eventFilter(QObject* pObject, QEvent* pEvent) override
	{
		if (pObject == m_pWizard && (pEvent->type() == QEvent::Resize || pEvent->type() == QEvent::Show || pEvent->type() == QEvent::LayoutRequest))
			Later();
		return false;
	}

private:
	void Later()
	{
		if (m_bPending)
			return;
		m_bPending = true;
		QTimer::singleShot(0, this, [this]() { m_bPending = false; Fit(); });
	}

	void Fit()
	{
		QWizardPage* pPage = m_pWizard->currentPage();
		if (!pPage)
			return;
		// the picture as the page was given it: kept, to start from each time
		QPixmap Logo = pPage->property("wb_side_logo").value<QPixmap>();
		if (Logo.isNull()) {
			Logo = pPage->pixmap(QWizard::WatermarkPixmap);
			if (Logo.isNull())
				return;
			pPage->setProperty("wb_side_logo", Logo);
		}
		// the place Qt shows it in, which is as high as the wizard's page area
		QLabel* pPlace = NULL;
		foreach(QLabel* pLabel, m_pWizard->findChildren<QLabel*>()) {
			// Qt's own label for it: the one that shows this very picture
			if (pLabel->isVisible() && !pLabel->pixmap().isNull() && pLabel->pixmap().cacheKey() == pPage->pixmap(QWizard::WatermarkPixmap).cacheKey()) {
				pPlace = pLabel;
				break;
			}
		}
		if (!pPlace)
			return;
		qreal Ratio = Logo.devicePixelRatio();
		int Height = pPlace->height();
		int Have = qRound(pPage->pixmap(QWizard::WatermarkPixmap).height() / Ratio);
		int Own = qRound(Logo.height() / Ratio);
		int Wanted = qMax(Height, Own);
		if (Wanted == Have)
			return;
		if (Wanted <= Own) {
			pPage->setPixmap(QWizard::WatermarkPixmap, Logo);
			return;
		}
		// the picture, and under it its lowest line again and again
		QImage Image(Logo.width(), qRound(Wanted * Ratio), QImage::Format_ARGB32_Premultiplied);
		Image.fill(Qt::transparent);
		QPainter Painter(&Image);
		Painter.drawPixmap(0, 0, Logo);
		QImage Line = Logo.toImage().copy(0, Logo.height() - 1, Logo.width(), 1);
		Painter.drawImage(QRect(0, Logo.height(), Logo.width(), Image.height() - Logo.height()), Line);
		Painter.end();
		QPixmap Fitted = QPixmap::fromImage(Image);
		Fitted.setDevicePixelRatio(Ratio);
		pPage->setPixmap(QWizard::WatermarkPixmap, Fitted);
	}

	QWizard*	m_pWizard;
	bool		m_bPending;
};

void BrandFitSideLogo(QWizard* pWizard)
{
	new CSideLogoFitter(pWizard);
}

QString BrandAsset(const QString& Name)
{
	if (SBIE_BRAND == 1 && QFile::exists(":/Assets/" + Name + "-Wine.png"))
		return ":/Assets/" + Name + "-Wine.png";
	return ":/Assets/" + Name + ".png";
}

QPixmap BrandSideLogo(bool bDark)
{
	if (SBIE_BRAND == 1) {
		QPixmap Own(bDark ? ":/SideLogoDM-Wine.png" : ":/SideLogo-Wine.png");
		if (!Own.isNull())
			return Own;
	}
	QPixmap Logo(bDark ? ":/SideLogoDM.png" : ":/SideLogo.png");
	if (!Brand().bReplace || Logo.isNull())
		return Logo;
	// A build without a picture of its own: the lower part of Sandboxie's is its name and
	// motto - covered with the colour around them, and this build's name written there.
	QImage Image = Logo.toImage().convertToFormat(QImage::Format_ARGB32);
	int Top = Image.height() * 282 / 348;
	QColor Back = Image.pixelColor(2, Image.height() - 3);
	QPainter Painter(&Image);
	Painter.setCompositionMode(QPainter::CompositionMode_Source);
	Painter.fillRect(0, Top, Image.width(), Image.height() - Top, Back);
	Painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
	Painter.setRenderHint(QPainter::Antialiasing);
	Painter.setRenderHint(QPainter::TextAntialiasing);
	QFont Font = QApplication::font();
	Font.setBold(true);
	Font.setItalic(true);
	// as wide as the picture lets it be
	QString Name = Brand().Name;
	for (int Size = 30; Size >= 8; Size--) {
		Font.setPixelSize(Size);
		if (QFontMetrics(Font).horizontalAdvance(Name) <= Image.width() - 12)
			break;
	}
	Painter.setFont(Font);
	Painter.setPen(bDark ? QColor(0xF2, 0xC0, 0x4A) : QColor(0x8B, 0x1A, 0x2B));
	Painter.drawText(QRect(0, Top, Image.width(), Image.height() - Top), Qt::AlignCenter, Name);
	Painter.end();
	return QPixmap::fromImage(Image);
}
