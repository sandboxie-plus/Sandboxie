; English is default language and can be translated to any
; of the languages listed in the languages section.
; The translations can be added to the CustomMessages section.
; The content of this script will be included by Sandboxie-Plus.iss,
; so please edit with care.


[Languages]

Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "arabic"; MessagesFile: "isl\Arabic.isl"
Name: "ChineseSimplified"; MessagesFile: "isl\ChineseSimplified.isl"
Name: "ChineseTraditional"; MessagesFile: "isl\ChineseTraditional.isl"
Name: "dutch"; MessagesFile: "compiler:Languages\Dutch.isl"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"
Name: "hindi"; MessagesFile: "isl\Hindi.islu"
Name: "hungarian"; MessagesFile: "compiler:Languages\Hungarian.isl"
Name: "Italian"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "Korean"; MessagesFile: "isl\Korean.isl"
Name: "polish"; MessagesFile: "compiler:Languages\Polish.isl"
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "portuguese"; MessagesFile: "compiler:Languages\Portuguese.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "swedish"; MessagesFile: "isl\Swedish.isl"
Name: "turkish"; MessagesFile: "compiler:Languages\Turkish.isl"
Name: "ukrainian"; MessagesFile: "compiler:Languages\Ukrainian.isl"
Name: "vietnamese"; MessagesFile: "isl\Vietnamese.isl"
;Name: "armenian"; MessagesFile: "compiler:Languages\Armenian.isl"
;Name: "bulgarian"; MessagesFile: "compiler:Languages\Bulgarian.isl"
;Name: "catalan"; MessagesFile: "compiler:Languages\Catalan.isl"
;Name: "corsican"; MessagesFile: "compiler:Languages\Corsican.isl"
;Name: "czech"; MessagesFile: "compiler:Languages\Czech.isl"
;Name: "danish"; MessagesFile: "compiler:Languages\Danish.isl"
;Name: "finnish"; MessagesFile: "compiler:Languages\Finnish.isl"
;Name: "hebrew"; MessagesFile: "compiler:Languages\Hebrew.isl"
;Name: "icelandic"; MessagesFile: "compiler:Languages\Icelandic.isl"
Name: "norwegian"; MessagesFile: "compiler:Languages\Norwegian.isl"
Name: "persian"; MessagesFile: "isl\Farsi.isl"
;Name: "slovak"; MessagesFile: "compiler:Languages\Slovak.isl"
;Name: "slovenian"; MessagesFile: "compiler:Languages\Slovenian.isl"
;Name: "indonesian"; MessagesFile: "compiler:Languages\Indonesian.isl"


[CustomMessages]

; English
english.AddSandboxedMenu=Add "Run Sandboxed" to context menu
english.AddSandboxedBrowser=Add desktop shortcut for starting Web browser under Sandboxie
english.SandboxieStartMenu1=Run any program sandboxed
english.SandboxieStartMenu2=Run Web browser sandboxed
english.SandboxieStartMenu3=Sandboxie Start Menu
english.SandboxedBrowser=Sandboxed Web Browser
english.CustomPageLabel1=Select Installation Type
english.CustomPageLabel2=How should be installed
english.CustomPageLabel3=Choose the installation mode
english.CustomPageInstallMode=Install {#MyAppName} on this computer
english.CustomPageUpgradeMode=Update existing {#MyAppName} installation
english.CustomPagePortableMode=Extract all files to a directory for portable use
english.RequiresWin7OrLater=Sandboxie-Plus requires Windows 7 or later.
english.ClassicFound=Sandboxie Classic installation detected, it must be uninstalled first, do you want to uninstall it now?
english.RunSandboxedMenu=Run &Sandboxed
english.UninstallTaskLabel1=Select Uninstall Type
english.UninstallTaskLabel2=How would you like to uninstall Sandboxie-Plus?
english.UninstallTaskLabel3=&Keep configuration files and sandboxes%nThis is the most recommended option if you plan to reinstall Sandboxie-Plus while keeping your configuration files and sandboxes.
english.UninstallTaskLabel4=Remove &configuration files%nSelect this option to remove the Sandboxie.ini and Sandboxie-Plus.ini configuration files while keeping the sandboxes unchanged.
english.UninstallTaskLabel5=Remove configuration files and &sandboxes%nSelect this option to remove all configuration files and sandboxes, including the Sandbox folder located in custom paths with FileRootPath.
english.RefreshBuild=Download latest Templates.ini and translations
english.InstallImDisk=Install (or Update) ImDisk 3.0 driver (for RamDisk and Encrypted Sandboxes)
english.Qt6Win10Unsupported=Qt 6 framework does not support Windows 10 versions 1507, 1511, or 1607.%nPlease update to Windows 10 1809 (build 17763) or newer.%nSee issue #5079 for details:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nDo you still want to continue with the installation?

; Czech
czech.AddSandboxedMenu=Přidat „Spustit v sandboxu“ do kontextové nabídky
czech.AddSandboxedBrowser=Přidat zástupce na plochu pro spuštění webového prohlížeče v Sandboxie
czech.SandboxieStartMenu1=Spustit libovolný program v sandboxu
czech.SandboxieStartMenu2=Spustit webový prohlížeč v sandboxu
czech.SandboxieStartMenu3=Nabídka Start Sandboxie
czech.SandboxedBrowser=Webový prohlížeč v sandboxu
czech.CustomPageLabel1=Vyberte typ instalace
czech.CustomPageLabel2=Jak se má nainstalovat
czech.CustomPageLabel3=Zvolte režim instalace
czech.CustomPageInstallMode=Nainstalovat {#MyAppName} na tento počítač
czech.CustomPageUpgradeMode=Aktualizovat stávající instalaci {#MyAppName}
czech.CustomPagePortableMode=Rozbalit všechny soubory do složky pro přenosné použití
czech.RequiresWin7OrLater=Sandboxie-Plus vyžaduje Windows 7 nebo novější.
czech.ClassicFound=Byla zjištěna instalace Sandboxie Classic; před pokračováním je nutné ji nejprve odinstalovat. Chcete ji nyní odinstalovat?
czech.RunSandboxedMenu=Spustit v &sandboxu
czech.UninstallTaskLabel1=Vyberte typ odinstalace
czech.UninstallTaskLabel2=Jak chcete odinstalovat Sandboxie-Plus?
czech.UninstallTaskLabel3=&Ponechat konfigurační soubory a sandboxy%nToto je nejvíce doporučená možnost, pokud plánujete Sandboxie-Plus přeinstalovat a zachovat své konfigurační soubory i sandboxy.
czech.UninstallTaskLabel4=Odebrat &konfigurační soubory%nZvolte tuto možnost pro odstranění konfiguračních souborů Sandboxie.ini a Sandboxie-Plus.ini při zachování sandboxů beze změny.
czech.UninstallTaskLabel5=Odebrat konfigurační soubory a &sandboxy%nZvolte tuto možnost pro odstranění všech konfiguračních souborů i sandboxů, včetně složky Sandbox umístěné ve vlastních cestách pomocí FileRootPath.
czech.RefreshBuild=Stáhnout nejnovější Templates.ini a překlady
czech.InstallImDisk=Nainstalovat (nebo aktualizovat) ovladač ImDisk 3.0 (pro RamDisk a šifrované sandboxy)
czech.Qt6Win10Unsupported=Framework Qt 6 nepodporuje verze Windows 10 1507, 1511 nebo 1607.%nAktualizujte prosím na Windows 10 1809 (build 17763) nebo novější.%nPodrobnosti viz issue #5079:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nPřesto chcete v instalaci pokračovat?

; Hindi
hindi.AddSandboxedMenu=संदर्भ मेनू में "सैंडबॉक्स में चलाएँ" जोड़ें
hindi.AddSandboxedBrowser=Sandboxie के अंतर्गत वेब ब्राउज़र शुरू करने के लिए डेस्कटॉप शॉर्टकट जोड़ें
hindi.SandboxieStartMenu1=किसी भी प्रोग्राम को सैंडबॉक्स में चलाएँ
hindi.SandboxieStartMenu2=वेब ब्राउज़र को सैंडबॉक्स में चलाएँ
hindi.SandboxieStartMenu3=Sandboxie स्टार्ट मेनू
hindi.SandboxedBrowser=सैंडबॉक्स्ड वेब ब्राउज़र
hindi.CustomPageLabel1=इंस्टॉलेशन प्रकार चुनें
hindi.CustomPageLabel2=कैसे इंस्टॉल किया जाए
hindi.CustomPageLabel3=इंस्टॉलेशन मोड चुनें
hindi.CustomPageInstallMode=इस कंप्यूटर पर {#MyAppName} इंस्टॉल करें
hindi.CustomPageUpgradeMode=मौजूदा {#MyAppName} इंस्टॉलेशन अपडेट करें
hindi.CustomPagePortableMode=पोर्टेबल उपयोग के लिए सभी फ़ाइलें किसी फ़ोल्डर में निकालें
hindi.RequiresWin7OrLater=Sandboxie-Plus के लिए Windows 7 या बाद का संस्करण आवश्यक है।
hindi.ClassicFound=Sandboxie Classic इंस्टॉलेशन मिला है; आगे बढ़ने से पहले उसे अनइंस्टॉल करना होगा। क्या आप अभी अनइंस्टॉल करना चाहते हैं?
hindi.RunSandboxedMenu=&सैंडबॉक्स में चलाएँ
hindi.UninstallTaskLabel1=अनइंस्टॉल प्रकार चुनें
hindi.UninstallTaskLabel2=आप Sandboxie-Plus को कैसे अनइंस्टॉल करना चाहते हैं?
hindi.UninstallTaskLabel3=&कॉन्फ़िगरेशन फ़ाइलें और सैंडबॉक्स रखें%nयदि आप कॉन्फ़िगरेशन फ़ाइलें और सैंडबॉक्स सुरक्षित रखते हुए Sandboxie-Plus को फिर से इंस्टॉल करना चाहते हैं, तो यह सबसे अनुशंसित विकल्प है।
hindi.UninstallTaskLabel4=&कॉन्फ़िगरेशन फ़ाइलें हटाएँ%nइस विकल्प से Sandboxie.ini और Sandboxie-Plus.ini कॉन्फ़िगरेशन फ़ाइलें हटेंगी, जबकि सैंडबॉक्स यथावत रहेंगे।
hindi.UninstallTaskLabel5=कॉन्फ़िगरेशन फ़ाइलें और &सैंडबॉक्स हटाएँ%nइस विकल्प से सभी कॉन्फ़िगरेशन फ़ाइलें और सैंडबॉक्स हट जाएंगे, जिनमें FileRootPath के साथ कस्टम पथ में स्थित Sandbox फ़ोल्डर भी शामिल है।
hindi.RefreshBuild=नवीनतम Templates.ini और अनुवाद डाउनलोड करें
hindi.InstallImDisk=ImDisk 3.0 ड्राइवर इंस्टॉल करें (या अपडेट करें) (RamDisk और एन्क्रिप्टेड सैंडबॉक्स के लिए)
hindi.Qt6Win10Unsupported=Qt 6 फ्रेमवर्क Windows 10 संस्करण 1507, 1511 या 1607 का समर्थन नहीं करता।%nकृपया Windows 10 1809 (बिल्ड 17763) या नया संस्करण इंस्टॉल करें।%nविवरण के लिए issue #5079 देखें:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nक्या आप फिर भी इंस्टॉलेशन जारी रखना चाहते हैं?

; Norwegian
norwegian.AddSandboxedMenu=Legg til «Kjør i sandkasse» i kontekstmenyen
norwegian.AddSandboxedBrowser=Legg til en skrivebordssnarvei for å starte nettleseren under Sandboxie
norwegian.SandboxieStartMenu1=Kjør ethvert program i sandkasse
norwegian.SandboxieStartMenu2=Kjør nettleseren i sandkasse
norwegian.SandboxieStartMenu3=Sandboxie-startmeny
norwegian.SandboxedBrowser=Nettleser i sandkasse
norwegian.CustomPageLabel1=Velg installasjonstype
norwegian.CustomPageLabel2=Hvordan skal den installeres
norwegian.CustomPageLabel3=Velg installasjonsmodus
norwegian.CustomPageInstallMode=Installer {#MyAppName} på denne datamaskinen
norwegian.CustomPageUpgradeMode=Oppdater eksisterende {#MyAppName}-installasjon
norwegian.CustomPagePortableMode=Pakk ut alle filer til en mappe for bærbar bruk
norwegian.RequiresWin7OrLater=Sandboxie-Plus krever Windows 7 eller nyere.
norwegian.ClassicFound=Sandboxie Classic-installasjon oppdaget, den må avinstalleres først. Vil du avinstallere den nå?
norwegian.RunSandboxedMenu=Kjør i sandkasse
norwegian.UninstallTaskLabel1=Velg avinstalleringstype
norwegian.UninstallTaskLabel2=Hvordan vil du avinstallere Sandboxie-Plus?
norwegian.UninstallTaskLabel3=&Behold konfigurasjonsfiler og sandkasser%nDette er det mest anbefalte alternativet hvis du planlegger å installere Sandboxie-Plus på nytt og beholde konfigurasjonen.
norwegian.UninstallTaskLabel4=Fjern &konfigurasjonsfiler%nVelg dette alternativet for å fjerne Sandboxie.ini og Sandboxie-Plus.ini, men beholde sandkassene uendret.
norwegian.UninstallTaskLabel5=Fjern konfigurasjonsfiler og &sandkasser%nVelg dette alternativet for å fjerne alle konfigurasjonsfiler og sandkasser, inkludert mappen Sandbox i egendefinerte stier med FileRootPath.
norwegian.RefreshBuild=Last ned nyeste Templates.ini og oversettelser
norwegian.InstallImDisk=Installer (eller oppdater) ImDisk 3.0-driveren (for RAM-disk og krypterte sandkasser)
norwegian.Qt6Win10Unsupported=Qt 6-rammeverket støtter ikke Windows 10-versjonene 1507, 1511 eller 1607.%nOppdater til Windows 10 1809 (bygg 17763) eller nyere.%nSe sak #5079 for detaljer:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nVil du likevel fortsette installasjonen?

; Chinese Simplified
ChineseSimplified.AddSandboxedMenu=添加“在沙盒中运行”右键菜单
ChineseSimplified.AddSandboxedBrowser=添加用于在 Sandboxie 下启动网页浏览器的桌面快捷方式
ChineseSimplified.SandboxieStartMenu1=在沙盒中运行程序
ChineseSimplified.SandboxieStartMenu2=在沙盒中运行网页浏览器
ChineseSimplified.SandboxieStartMenu3=Sandboxie 开始菜单
ChineseSimplified.SandboxedBrowser=在沙盒中运行网页浏览器
ChineseSimplified.CustomPageLabel1=选择安装方式
ChineseSimplified.CustomPageLabel2=应当如何安装
ChineseSimplified.CustomPageLabel3=选择安装模式
ChineseSimplified.CustomPageInstallMode=在这台计算机上安装 {#MyAppName}
ChineseSimplified.CustomPageUpgradeMode=更新当前已安装的 {#MyAppName}
ChineseSimplified.CustomPagePortableMode=提取全部文件到指定目录供便携化使用
ChineseSimplified.RequiresWin7OrLater=Sandboxie-Plus 需要 Windows 7 或更高版本。
ChineseSimplified.ClassicFound=检测到已安装 Sandboxie Classic 版本，如要继续安装必须先将其卸载，是否开始卸载？
ChineseSimplified.RunSandboxedMenu=在沙盒中运行(&X)
ChineseSimplified.UninstallTaskLabel1=选择卸载方式
ChineseSimplified.UninstallTaskLabel2=要如何卸载 Sandboxie-Plus？
ChineseSimplified.UninstallTaskLabel3=保留配置文件和所有沙盒(&K)%n如果您打算保留当前配置并重新安装 Sandboxie-Plus，请选择此项。
ChineseSimplified.UninstallTaskLabel4=移除配置文件(&C)%n选择此选项将移除 Sandboxie.ini 和 Sandboxie-Plus.ini 配置文件，但会保留您在 Sandboxie-Plus 中创建的沙盒。
ChineseSimplified.UninstallTaskLabel5=移除配置文件和所有沙盒(&S)%n选择此选项将会移除所有配置文件和沙盒，包括 FileRootPath 所定义的路径下的 Sandbox 文件夹。
ChineseSimplified.RefreshBuild=下载最新的 Templates.ini 模板和翻译
ChineseSimplified.InstallImDisk=安装（或更新）ImDisk 3.0驱动程序（用于内存盘和加密沙盒）。
ChineseSimplified.Qt6Win10Unsupported=Qt 6 框架不支持 Windows 10 版本 1507、1511 或 1607。%n请升级到 Windows 10 1809（版本 17763）或更高版本。%n详情请参阅问题 #5079：%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%n您仍想继续安装吗？

; Chinese Traditional
ChineseTraditional.AddSandboxedMenu=將「在沙箱中執行」加入右鍵選單
ChineseTraditional.AddSandboxedBrowser=在桌面建立用於在沙箱中啟動網頁瀏覽器的捷徑
ChineseTraditional.SandboxieStartMenu1=在沙箱中執行任何程式
ChineseTraditional.SandboxieStartMenu2=在沙箱中執行網頁瀏覽器
ChineseTraditional.SandboxieStartMenu3=Sandboxie 開始功能表
ChineseTraditional.SandboxedBrowser=沙箱化網頁瀏覽器
ChineseTraditional.CustomPageLabel1=選擇安裝方式
ChineseTraditional.CustomPageLabel2=應該如何安裝
ChineseTraditional.CustomPageLabel3=選擇安裝模式
ChineseTraditional.CustomPageInstallMode=在這台電腦上安裝 {#MyAppName}
ChineseTraditional.CustomPageUpgradeMode=更新目前已安裝的 {#MyAppName}
ChineseTraditional.CustomPagePortableMode=將所有檔案解壓縮至指定資料夾以供可攜式使用
ChineseTraditional.RequiresWin7OrLater=Sandboxie-Plus 需要 Windows 7 或更高版本。
ChineseTraditional.ClassicFound=偵測到已安裝 Sandboxie Classic。必須先解除安裝才能繼續，是否立即解除安裝？
ChineseTraditional.RunSandboxedMenu=在沙箱中執行(&S)
ChineseTraditional.UninstallTaskLabel1=選擇解除安裝方式
ChineseTraditional.UninstallTaskLabel2=要如何解除安裝 Sandboxie-Plus？
ChineseTraditional.UninstallTaskLabel3=保留組態檔與沙箱(&K)%n若您打算保留目前的組態與沙箱並重新安裝 Sandboxie-Plus，建議選擇此選項。
ChineseTraditional.UninstallTaskLabel4=移除組態檔(&C)%n選擇此選項會移除 Sandboxie.ini 與 Sandboxie-Plus.ini 組態檔，但保留沙箱不變。
ChineseTraditional.UninstallTaskLabel5=移除組態檔與沙箱(&S)%n選擇此選項會移除所有組態檔與沙箱，包括 FileRootPath 自訂路徑中的 Sandbox 資料夾。
ChineseTraditional.RefreshBuild=下載最新的 Templates.ini 與翻譯
ChineseTraditional.InstallImDisk=安裝（或更新）ImDisk 3.0 驅動程式（用於 RAM 磁碟與加密沙箱）
ChineseTraditional.Qt6Win10Unsupported=Qt 6 框架不支援 Windows 10 版本 1507、1511 或 1607。%n請升級到 Windows 10 1809（版本 17763）或更高版本。%n詳情請參閱問題 #5079：%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%n您仍想繼續安裝嗎？

; Dutch
dutch.AddSandboxedMenu="In sandbox uitvoeren" aan contextmenu toevoegen
dutch.AddSandboxedBrowser=Bureaubladsnelkoppeling toevoegen om webbrowser onder Sandboxie te starten
dutch.SandboxieStartMenu1=Programma gesandboxt uitvoeren
dutch.SandboxieStartMenu2=Webbrowser gesandboxt uitvoeren
dutch.SandboxieStartMenu3=Sandboxie-startmenu
dutch.SandboxedBrowser=Gesandboxte webbrowser
dutch.CustomPageLabel1=Installatietype selecteren
dutch.CustomPageLabel2=Hoe moet er geïnstalleerd worden
dutch.CustomPageLabel3=Installatiemodus kiezen
dutch.CustomPageInstallMode={#MyAppName} op deze computer installeren
dutch.CustomPageUpgradeMode=Bestaande installatie van {#MyAppName} bijwerken
dutch.CustomPagePortableMode=Alle bestanden naar een map uitpakken voor draagbaar gebruik
dutch.RequiresWin7OrLater=Sandboxie-Plus vereist Windows 7 of later.
dutch.ClassicFound=Installatie van Sandboxie Classic gedetecteerd. Het moet eerst verwijderd worden. Wilt u het nu verwijderen?
dutch.RunSandboxedMenu=In &sandbox uitvoeren
dutch.UninstallTaskLabel1=Type verwijdering selecteren
dutch.UninstallTaskLabel2=Hoe wilt u Sandboxie-Plus verwijderen?
dutch.UninstallTaskLabel3=Configuratiebestanden en sandboxen behouden%nDit is de aanbevolen optie als u Sandboxie-Plus opnieuw wilt installeren en uw configuratiebestanden en sandboxen wilt behouden.
dutch.UninstallTaskLabel4=Configuratiebestanden verwijderen%nSelecteer deze optie om de configuratiebestanden Sandboxie.ini en Sandboxie-Plus.ini wilt verwijderen en de sandboxen ongewijzigd wilt laten.
dutch.UninstallTaskLabel5=Configuratiebestanden en sandboxen verwijderen%nSelecteer deze optie om alle configuratiebestanden en sandboxen te verwijderen, inclusief de Sandbox-map die zich in aangepaste paden met FileRootPath bevindt.
dutch.RefreshBuild=Download de nieuwste Templates.ini en vertalingen
dutch.Qt6Win10Unsupported=Qt 6-framework ondersteunt Windows 10-versies 1507, 1511 of 1607 niet.%nWerk bij naar Windows 10 1809 (build 17763) of nieuwer.%nZie issue #5079 voor meer details:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nWilt u nog steeds doorgaan met de installatie?

; French
french.AddSandboxedMenu=Ajouter « Exécuter dans un bac à sable » au menu contextuel
french.AddSandboxedBrowser=Ajouter un raccourci sur le bureau pour exécuter le navigateur web dans Sandboxie
french.SandboxieStartMenu1=Exécuter un programme dans un bac à sable
french.SandboxieStartMenu2=Exécuter le navigateur web dans un bac à sable
french.SandboxieStartMenu3=Menu Démarrer de Sandboxie
french.SandboxedBrowser=Navigateur web dans un bac à sable
french.CustomPageLabel1=Sélectionner le type d'installation
french.CustomPageLabel2=Comment doit-on l'installer ?
french.CustomPageLabel3=Choisir le mode d'installation
french.CustomPageInstallMode=Installer {#MyAppName} sur cet ordinateur
french.CustomPageUpgradeMode=Mettre à jour l'installation de {#MyAppName} existante
french.CustomPagePortableMode=Extraire tous les fichiers dans un répertoire pour une utilisation portable
french.RequiresWin7OrLater=Sandboxie-Plus nécessite Windows 7 ou une version ultérieure.
french.ClassicFound=Installation de Sandboxie Classic détectée ; il doit être désinstallé d'abord, voulez-vous le désinstaller maintenant ?
french.RunSandboxedMenu=Exécuter dans un &bac à sable
french.UninstallTaskLabel1=Sélectionner le type de désinstallation
french.UninstallTaskLabel2=Comment voulez-vous désinstaller Sandboxie-Plus ?
french.UninstallTaskLabel3=&Conserver les fichiers de configuration et les bacs à sable%nCette option est la plus recommandée si vous prévoyez de réinstaller Sandboxie-Plus tout en conservant vos fichiers de configuration et vos bacs à sable.
french.UninstallTaskLabel4=Supprimer les &fichiers de configuration%nSélectionnez cette option pour supprimer les fichiers de configuration « Sandboxie.ini » et « Sandboxie-Plus.ini » tout en conservant les bacs à sable inchangés.
french.UninstallTaskLabel5=Supprimer les fichiers de configuration et les &bacs à sable%nSélectionnez cette option pour supprimer tous les fichiers de configuration et les bacs à sable, y compris le dossier « Sandbox » situé dans les chemins personnalisés avec « FileRootPath ».
french.RefreshBuild=Télécharger les dernières versions de Templates.ini et des traductions
french.InstallImDisk=Installer (ou mettre à jour) le pilote ImDisk 3.0 (pour disque de mémoire vive ou bac à sable chiffré)
french.Qt6Win10Unsupported=Le framework Qt 6 ne prend pas en charge les versions 1507, 1511 ou 1607 de Windows 10.%nVeuillez mettre à jour vers Windows 10 1809 (build 17763) ou une version ultérieure.%nVoir le problème #5079 pour plus de détails :%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nVoulez-vous toujours continuer l'installation ?

; German
german.AddSandboxedMenu=Füge "Starte Sandgeboxt" zum Kontextmenü hinzu
german.AddSandboxedBrowser=Erstelle Desktop-Verknüpfung zum Starten des Standard-Webbrowsers mit Sandboxie
german.SandboxieStartMenu1=Programm mit Sandboxie starten
german.SandboxieStartMenu2=Webbrowser mit Sandboxie starten
german.SandboxieStartMenu3=Sandboxie Startmenü
german.SandboxedBrowser=Sandgeboxter Webbrowser
german.CustomPageLabel1=Wählen Sie die Installationsart aus
german.CustomPageLabel2=Wie soll installiert werden?
german.CustomPageLabel3=Wählen Sie die Installationsmethode aus
german.CustomPageInstallMode=Installiere {#MyAppName} auf diesem Computer
german.CustomPageUpgradeMode=Aktualisiere bestehende {#MyAppName} Installation
german.CustomPagePortableMode=Extrahiere alle Dateien in einen Ordner zur portablen Verwendung
german.RequiresWin7OrLater=Sandboxie-Plus erfordert Windows 7 oder neuer.
german.ClassicFound=Sandboxie Classic Installation gefunden, welche vorher deinstalliert werden muss. Möchten Sie diese nun deinstallieren?
german.RunSandboxedMenu=Starte &Sandgeboxt
german.UninstallTaskLabel1=Wählen Sie die Deinstallationsart aus
german.UninstallTaskLabel2=Wie möchten Sie Sandboxie-Plus deinstallieren?
german.UninstallTaskLabel3=&Behalte Konfigurationsdateien und Sandboxen%nDies ist die empfohlene Option, wenn Sie vorhaben Sandboxie-Plus erneut zu installieren und dabei Ihre Konfigurationsdateien und Sandboxen behalten möchten.
german.UninstallTaskLabel4=Entferne &Konfigurationsdateien%nWählen Sie diese Option, um die Konfigurationsdateien Sandboxie.ini und Sandboxie-Plus.ini zu entfernen, während die Sandboxen unverändert bleiben.
german.UninstallTaskLabel5=Entferne Konfigurationsdateien und &Sandboxen%nWählen Sie diese Option, um alle Konfigurationsdateien und Sandboxen zu entfernen, einschließlich des Sandboxordners im, durch die Einstellung Dateisystemquelle (FileRootPath), benutzerdefinierten Pfad.
german.RefreshBuild=Neueste Templates.ini und Übersetzungen herunterladen
german.InstallImDisk=Installiere (oder Aktualisiere) ImDisk 3.0 Treiber (für Ramdisk und verschlüsselte Sandboxen)
german.Qt6Win10Unsupported=Das Qt 6-Framework unterstützt die Windows 10-Versionen 1507, 1511 oder 1607 nicht.%nBitte aktualisieren Sie auf Windows 10 1809 (Build 17763) oder neuer.%nSiehe Issue #5079 für Details:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nMöchten Sie trotzdem mit der Installation fortfahren?
; Fix issue #1333 with a space inserted before %1
german.AutoStartProgram=Starte automatisch %1

; Hungarian
hungarian.AddSandboxedMenu=Az "Izolált módú futtatás" hozzáadása a helyi menühöz
hungarian.AddSandboxedBrowser=Asztali parancsikon hozzáadása a böngésző izolált módú indításához
hungarian.SandboxieStartMenu1=Bármilyen program futtatása izolált módban
hungarian.SandboxieStartMenu2=Webböngésző futtatása izolált módban
hungarian.SandboxieStartMenu3=Sandboxie start menü
hungarian.SandboxedBrowser=Izolált böngésző
hungarian.CustomPageLabel1=Válassza ki a telepítés típusát
hungarian.CustomPageLabel2=Hogyan kell telepíteni?
hungarian.CustomPageLabel3=Válassza ki a telepítési módot
hungarian.CustomPageInstallMode=Telepítse a {#MyAppName} alkalmazást erre a számítógépre
hungarian.CustomPageUpgradeMode=Frissítse a meglévő {#MyAppName} telepítést
hungarian.CustomPagePortableMode=Csomagolja ki az összes fájlt egy könyvtárba hordozható használatra
hungarian.RequiresWin7OrLater=Sandboxie-Plus alkalmazáshoz Windows 7 vagy újabb rendszer szükséges.
hungarian.ClassicFound=A Sandboxie Classic telepítése észlelve, melyet először el kell távolítani. Eltávolítja most?
hungarian.RunSandboxedMenu=Futtatás izolált módban
hungarian.UninstallTaskLabel1=Válassza ki az eltávolítás típusát
hungarian.UninstallTaskLabel2=Hogyan távolítja el a Sandboxie-Plus-t?
hungarian.UninstallTaskLabel3=A konfigurációs fájlok és homokozók megtartása%nEz a leginkább ajánlott lehetőség, ha a Sandboxie-Plus újratelepítését tervezi, miközben megtartja konfigurációs fájljait és homokozóit.
hungarian.UninstallTaskLabel4=A konfigurációs fájlok eltávolítása%nVálassza ezt a lehetőséget a Sandboxie.ini és a Sandboxie-Plus.ini konfigurációs fájlok eltávolításához, miközben a homokozók változatlanok maradnak.
hungarian.UninstallTaskLabel5=A konfigurációs fájlok és homokozók eltávolítása%nVálassza ezt a lehetőséget az összes konfigurációs fájl és homokozó eltávolításához, beleértve a Sandbox mappát is, amely a FileRootPath egyéni elérési útjain található.
hungarian.RefreshBuild=Töltse le a legújabb Templates.ini-t és a fordításokat
hungarian.Qt6Win10Unsupported=A Qt 6 keretrendszer nem támogatja a Windows 10 1507, 1511 vagy 1607 verzióit.%nFrissítsen Windows 10 1809-re (17763-as build) vagy újabbra.%nRészletekért lásd a 5079-es problémát:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nSzeretné még mindig folytatni a telepítést?

; Italian
Italian.AddSandboxedMenu=Aggiungi l'opzione "Avvia nell'area virtuale" al menu contestuale
Italian.AddSandboxedBrowser=Aggiungi un collegamento sul desktop per l'avvio del browser Web in Sandboxie
Italian.SandboxieStartMenu1=Avvia un programma nell'area virtuale
Italian.SandboxieStartMenu2=Avvia il browser Web nell'area virtuale
Italian.SandboxieStartMenu3=Menu Start di Sandboxie
Italian.SandboxedBrowser=Browser Web nell'area virtuale
Italian.CustomPageLabel1=Seleziona tipo di installazione
Italian.CustomPageLabel2=Come dovrebbe essere installato
Italian.CustomPageLabel3=Scegli la modalità di installazione
Italian.CustomPageInstallMode=Installa {#MyAppName} su questo computer
Italian.CustomPageUpgradeMode=Aggiorna l'installazione esistente di {#MyAppName}
Italian.CustomPagePortableMode=Estrai tutti i file in una directory per uso portabile
Italian.RequiresWin7OrLater=Sandboxie-Plus richiede Windows 7 o superiore.
Italian.ClassicFound=È stata rilevata una installazione di Sandboxie Classic che potrebbe causare incompatibilità. Rimuoverla ora?
Italian.RunSandboxedMenu=Avvia nell'&area virtuale
Italian.UninstallTaskLabel1=Seleziona tipo di disinstallazione
Italian.UninstallTaskLabel2=Come vorresti disinstallare Sandboxie-Plus?
Italian.UninstallTaskLabel3=&Mantieni i file di configurazione e le aree virtuali%nSelezionare questa opzione se si prevede di reinstallare Sandboxie in un secondo momento, conservando le impostazioni e le aree virtuali.
Italian.UninstallTaskLabel4=Rimuovi i file di &configurazione%nSelezionare questa opzione per rimuovere i file di configurazione Sandboxie.ini e Sandboxie-Plus.ini, lasciando invariate le aree virtuali presenti.
Italian.UninstallTaskLabel5=Rimuovi i file di configurazione e le &aree virtuali%nSelezionare questa opzione per rimuovere tutti i file di configurazione e le aree virtuali, inclusa la cartella Sandbox nei percorsi personalizzati mediante FileRootPath.
Italian.RefreshBuild=Aggiorna Templates.ini e translations.7z
Italian.Qt6Win10Unsupported=Il framework Qt 6 non supporta le versioni di Windows 10 1507, 1511 o 1607.%nSi prega di aggiornare a Windows 10 1809 (build 17763) o versioni successive.%nPer maggiori dettagli:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nContinuare comunque con l'installazione?

; Japanese
japanese.AddSandboxedMenu=コンテキストメニューに「サンドボックス化して実行」を追加する
japanese.AddSandboxedBrowser=SandboxieでWebブラウザを起動するためのデスクトップショートカットを追加
japanese.SandboxieStartMenu1=任意のプログラムをサンドボックス化して実行
japanese.SandboxieStartMenu2=Webブラウザをサンドボックス化して実行
japanese.SandboxieStartMenu3=Sandboxie スタートメニュー
japanese.SandboxedBrowser=サンドボックス化されたWebブラウザ
japanese.CustomPageLabel1=インストールの種類を選択
japanese.CustomPageLabel2=どのようにインストールしますか
japanese.CustomPageLabel3=インストールモードを選択してください
japanese.CustomPageInstallMode=このコンピューターに{#MyAppName}をインストールする
japanese.CustomPageUpgradeMode=既存の{#MyAppName}インストールを更新する
japanese.CustomPagePortableMode=ポータブル使用のためにすべてのファイルをディレクトリに展開する
japanese.RequiresWin7OrLater=Sandboxie-Plusには、Windows 7以降が必要です。
japanese.ClassicFound=Sandboxie Classicのインストールが検出されました。先にアンインストールする必要があります。今すぐアンインストールしますか？
japanese.RunSandboxedMenu=サンドボックス内で実行(&S)
japanese.UninstallTaskLabel1=アンインストールの種類を選択
japanese.UninstallTaskLabel2=Sandboxie-Plusをどのようにアンインストールしますか？
japanese.UninstallTaskLabel3=構成ファイルとサンドボックスを保持する(&K)%nSandboxie-Plusを再インストールする際に、構成ファイルとサンドボックスを維持したい場合に最も推奨されるオプションです。
japanese.UninstallTaskLabel4=構成ファイルを削除する(&C)%nこのオプションを選択すると、サンドボックスは変更せずに、Sandboxie.iniとSandboxie-Plus.iniの構成ファイルが削除されます。
japanese.UninstallTaskLabel5=構成ファイルとサンドボックスを削除する(&S)%nこのオプションを選択すると、すべての構成ファイルとサンドボックスが削除されます。これには、FileRootPathでカスタムパスに指定されたSandboxフォルダも含まれます。
japanese.RefreshBuild=最新のTemplates.iniと翻訳をダウンロード
japanese.InstallImDisk=ImDisk 3.0ドライバーをインストール（または更新）する（RamDiskおよび暗号化サンドボックス用）
japanese.Qt6Win10Unsupported=Qt 6 フレームワークは Windows 10 のバージョン 1507、1511 または 1607をサポートしていません。%nWindows 10 1809（ビルド 17763）以降にアップデートしてください。%n問題 #5079 の詳細はこちら：%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nそれでもインストールを続行しますか？

; Korean
Korean.AddSandboxedMenu=파일 탐색기의 오른쪽 클릭 메뉴에 "샌드박스에서 실행" 추가
Korean.AddSandboxedBrowser=Sandboxie에서 웹 브라우저를 실행하는 바탕 화면 바로 가기 추가
Korean.SandboxieStartMenu1=샌드박스에서 모든 프로그램 실행
Korean.SandboxieStartMenu2=샌드박스에서 웹 브라우저 실행
Korean.SandboxieStartMenu3=Sandboxie 시작 메뉴
Korean.SandboxedBrowser=샌드박스에서 실행하는 웹 브라우저
Korean.CustomPageLabel1=설치 유형 선택
Korean.CustomPageLabel2=설치 방법
Korean.CustomPageLabel3=설치 모드 선택
Korean.CustomPageInstallMode=이 컴퓨터에 {#MyAppName} 설치
Korean.CustomPageUpgradeMode=기존 {#MyAppName} 설치 업데이트
Korean.CustomPagePortableMode=포터블 모드로 사용하도록 모든 파일을 폴더에 압축 해제
Korean.RequiresWin7OrLater=Sandboxie-Plus를 사용하려면 Windows 7 이상이 필요합니다.
Korean.ClassicFound=Sandboxie Classic이 설치되어 있습니다. 계속하려면 먼저 제거해야 합니다. 지금 제거하시겠습니까?
Korean.RunSandboxedMenu=샌드박스에서 실행(&S)
Korean.UninstallTaskLabel1=제거 유형 선택
Korean.UninstallTaskLabel2=Sandboxie-Plus를 제거하시겠습니까?
Korean.UninstallTaskLabel3=구성 파일 및 샌드박스 유지(&K)%n구성 파일과 샌드박스를 유지하면서 Sandboxie-Plus를 다시 설치하려는 경우 이 옵션을 사용하는 것이 가장 좋습니다.
Korean.UninstallTaskLabel4=구성 파일 제거(&C)%n샌드박스를 변경하지 않고 Sandboxie.ini 및 Sandboxie-Plus.ini 구성 파일을 제거하려면 이 옵션을 선택하세요.
Korean.UninstallTaskLabel5=구성 파일 및 샌드박스 제거(&S)%nFileRootPath를 사용하여 사용자 지정 경로에 있는 샌드박스 폴더를 포함하여 모든 구성 파일과 샌드박스를 제거하려면 이 옵션을 선택하세요.
Korean.RefreshBuild=최신 Templates.ini 및 번역 파일 다운로드
Korean.InstallImDisk=ImDisk 3.0 드라이버 설치 또는 업데이트(RAM 디스크 및 암호화된 샌드박스용)
Korean.Qt6Win10Unsupported=Qt 6 프레임워크는 Windows 10 버전 1507, 1511 또는 1607을 지원하지 않습니다.%nWindows 10 버전 1809(빌드 17763) 이상으로 업데이트하세요.%n자세한 내용은 이슈 #5079를 참조하세요:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%n그래도 설치를 계속하시겠습니까?

; Polish
polish.AddSandboxedMenu=Dodaj "Uruchom w piaskownicy" do menu kontekstowego
polish.AddSandboxedBrowser=Dodaj skrót pulpitu dla przeglądarki internetowej uruchamianej w Sandboxie
polish.SandboxieStartMenu1=Uruchom dowolny program w piaskownicy
polish.SandboxieStartMenu2=Uruchom przeglądarkę internetową w piaskownicy
polish.SandboxieStartMenu3=Menu start w Sandboxie
polish.SandboxedBrowser=Przeglądarka internetowa w piaskownicy
polish.CustomPageLabel1=Wybierz typ instalacji
polish.CustomPageLabel2=Jak należy instalować
polish.CustomPageLabel3=Wybierz tryb instalacji
polish.CustomPageInstallMode=Zainstaluj {#MyAppName} na tym komputerze
polish.CustomPageUpgradeMode=Aktualizacja istniejącej instalacji {#MyAppName}
polish.CustomPagePortableMode=Wypakuj wszystkie pliki do katalogu, aby użyć trybu przenośnego
polish.RequiresWin7OrLater=Sandboxie-Plus wymaga systemu Windows 7 lub nowszego.
polish.ClassicFound=Wykryto instalację Sandboxie Classic, która musi być najpierw odinstalowana, czy chcesz ją teraz odinstalować?
polish.RunSandboxedMenu=Uruchom w &Sandboxie
polish.UninstallTaskLabel1=Wybierz typ dezinstalacji
polish.UninstallTaskLabel2=W jaki sposób chcesz odinstalować Sandboxie-Plus?
polish.UninstallTaskLabel3=Zachowaj pliki &konfiguracyjne i piaskownice%nJest to najbardziej zalecana opcja, jeśli planujesz reinstalować Sandboxie-Plus, zachowując pliki konfiguracyjne i piaskownice.
polish.UninstallTaskLabel4=Usuń pliki konfigura&cyjne%nWybierz tę opcję, aby usunąć pliki konfiguracyjne Sandboxie.ini i Sandboxie-Plus.ini, zachowując piaskownice bez zmian.
polish.UninstallTaskLabel5=Usuń pliki konfiguracyjne i pia&skownice%nWybierz tę opcję, aby usunąć wszystkie pliki konfiguracyjne i piaskownice, w tym folder Sandbox znajdujący się w niestandardowych ścieżkach z FileRootPath.
polish.RefreshBuild=Pobierz najnowsze Templates.ini i tłumaczenia
polish.InstallImDisk=Zainstaluj (lub Uaktualnij) sterownik ImDisk 3.0 (dla RamDisk i zaszyfrowanych sandboxów)
polish.Qt6Win10Unsupported=Framework Qt 6 nie obsługuje wersji Windows 10 1507, 1511 lub 1607.%nZaktualizuj system do Windows 10 1809 (build 17763) lub nowszej wersji.%nZobacz problem #5079, aby uzyskać szczegóły:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nCzy nadal chcesz kontynuować instalację?

; Brazilian Portuguese
brazilianportuguese.AddSandboxedMenu=Adicionar "Executar na Caixa de Areia" no menu de contexto
brazilianportuguese.AddSandboxedBrowser=Adicionar um atalho na área de trabalho para iniciar o Navegador web sob o Sandboxie
brazilianportuguese.SandboxieStartMenu1=Executar qualquer programa em uma caixa de areia
brazilianportuguese.SandboxieStartMenu2=Executar o Navegador web em uma caixa de areia
brazilianportuguese.SandboxieStartMenu3=Menu Iniciar no Sandboxie
brazilianportuguese.SandboxedBrowser=Navegador web em uma caixa
brazilianportuguese.CustomPageLabel1=Selecione Tipo de Instalação
brazilianportuguese.CustomPageLabel2=Como deve ser instalado
brazilianportuguese.CustomPageLabel3=Escolha o modo de instalação
brazilianportuguese.CustomPageInstallMode=Instalar {#MyAppName} neste computador
brazilianportuguese.CustomPageUpgradeMode=Atualizar instalação existente do {#MyAppName}
brazilianportuguese.CustomPagePortableMode=Extrair todos os arquivos para um diretório para uso portable
brazilianportuguese.RequiresWin7OrLater=Sandboxie-Plus requer o Windows 7 ou posterior.
brazilianportuguese.ClassicFound=Instalação do Classic Sandboxie detectada, deve ser desinstalado primeiro, você quer desinstalá-lo agora?
brazilianportuguese.RunSandboxedMenu=Executar na &Caixa de Areia
brazilianportuguese.UninstallTaskLabel1=Selecionar Tipo de Desinstalar
brazilianportuguese.UninstallTaskLabel2=Como você gostaria de desinstalar Sandboxie-Plus?
brazilianportuguese.UninstallTaskLabel3=&Manter os arquivos de configuração do sandboxes%nEsta é a opção mais recomendada se você planeja reinstalar o Sandboxie-Plus enquanto mantém seus arquivos de configuração e caixas de areia.
brazilianportuguese.UninstallTaskLabel4=&Remover arquivos de configuração%nSelecione essa opção para remover os arquivos de configuração Sandboxie.ini e Sandboxie-Plus.ini mantendo as caixas de areia inalteradas.
brazilianportuguese.UninstallTaskLabel5=Remover arquivos de configuração e &caixas de areia%nSelecione essa opção para remover todos os arquivos de configuração e caixas de areia, incluindo a pasta Sandbox localizada em caminhos personalizados com FileRootPath.
brazilianportuguese.RefreshBuild=Baixar mais recentes Templates.ini e traduções
brazilianportuguese.Qt6Win10Unsupported=O framework Qt 6 não oferece suporte às versões 1507, 1511 ou 1607 do Windows 10.%nAtualize para Windows 10 1809 (build 17763) ou superior.%nConsulte o problema #5079 para obter detalhes:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nVocê ainda deseja continuar com a instalação?

; Portuguese
portuguese.AddSandboxedMenu=Adicionar "Roda na Caixa de Areia" para o menu de contexto
portuguese.AddSandboxedBrowser=Adicionar um atalho na área de trabalho para iniciar o Navegador web sob o Sandboxie
portuguese.SandboxieStartMenu1=Rodar qualquer programa em uma caixa de areia
portuguese.SandboxieStartMenu2=Rodar o Navegador web em uma caixa de areia
portuguese.SandboxieStartMenu3=Menu Iniciar no Sandboxie
portuguese.SandboxedBrowser=Navegador web em uma caixa
portuguese.CustomPageLabel1=Selecione Tipo de Instalação
portuguese.CustomPageLabel2=Como deve ser instalado
portuguese.CustomPageLabel3=Escolha o modo de instalação
portuguese.CustomPageInstallMode=Instalar {#MyAppName} neste computador
portuguese.CustomPageUpgradeMode=Atualizar instalação existente do {#MyAppName}
portuguese.CustomPagePortableMode=Extrair todos os ficheiro para um diretório para uso portable
portuguese.RequiresWin7OrLater=Sandboxie-Plus requer o Windows 7 ou posterior.
portuguese.ClassicFound=Instalação do Classic Sandboxie detectada, deve ser desinstalado primeiro, você quer desinstalá-lo agora?
portuguese.RunSandboxedMenu=Rodar na &Caixa de Areia
portuguese.UninstallTaskLabel1=Selecionar Tipo de Desinstalar
portuguese.UninstallTaskLabel2=Como você gostaria de desinstalar Sandboxie-Plus?
portuguese.UninstallTaskLabel3=&Manter os ficheiro de definição do sandboxes%nEsta é a opção mais recomendada se você planeja reinstalar o Sandboxie-Plus enquanto mantém seus ficheiro de definição e caixas de areia.
portuguese.UninstallTaskLabel4=&Remover ficheiro de definição%nSelecione essa opção para remover os ficheiro de definição Sandboxie.ini e Sandboxie-Plus.ini mantendo as caixas de areia inalteradas.
portuguese.UninstallTaskLabel5=Remover ficheiro de definição e &caixas de areia%nSelecione essa opção para remover todos os ficheiro de definição e caixas de areia, incluindo a pasta Sandbox localizada em caminhos personalizados com FileRootPath.
portuguese.RefreshBuild=Descarregar mais novos Templates.ini e traduções
portuguese.Qt6Win10Unsupported=O framework Qt 6 não suporta as versões 1507, 1511 ou 1607 do Windows 10.%nAtualize para o Windows 10 1809 (build 17763) ou superior.%nConsulte o problema #5079 para obter detalhes:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nVocê ainda deseja continuar com a instalação?

; Russian
russian.AddSandboxedMenu=Добавить "Запустить в песочнице" в контекстное меню
russian.AddSandboxedBrowser=Добавить ярлык на рабочий стол для запуска браузера в Sandboxie
russian.SandboxieStartMenu1=Запустить программу в песочнице
russian.SandboxieStartMenu2=Запустить веб браузер в песочнице
russian.SandboxieStartMenu3=Начальное меню Sandboxie
russian.SandboxedBrowser=Браузер в песочнице
russian.CustomPageLabel1=Выберите тип установки
russian.CustomPageLabel2=Как следует установить
russian.CustomPageLabel3=Выберите режим установки
russian.CustomPageInstallMode=Установить {#MyAppName} на этом компьютере
russian.CustomPageUpgradeMode=Обновить существующую установку {#MyAppName}
russian.CustomPagePortableMode=Извлечь все файлы в каталог для портативного использования
russian.RequiresWin7OrLater=Sandboxie-Plus требует Windows 7 или новее.
russian.ClassicFound=Обнаружена установка Sandboxie Classic, перед установкой ее необходимо удалить. Удалить сейчас?
russian.RunSandboxedMenu=Запустить в песочнице (&S)
russian.UninstallTaskLabel1=Выберите тип удаления
russian.UninstallTaskLabel2=Как вы хотите удалить Sandboxie-Plus?
russian.UninstallTaskLabel3=Сохранять файлы конфигурации и песочницы (&K)%nЭто наиболее рекомендуемый вариант, если вы планируете переустановить Sandboxie-Plus, сохранив файлы конфигурации и песочницы.
russian.UninstallTaskLabel4=Удалить файлы конфигурации (&C)%nВыберите этот параметр, чтобы удалить файлы конфигурации Sandboxie.ini и Sandboxie-Plus.ini, оставив файлы песочницы без изменений.
russian.UninstallTaskLabel5=Удалить файлы конфигурации и песочницы (&S)%nВыберите этот параметр, чтобы удалить все файлы конфигурации и песочницы, включая папку Sandbox, расположение которой задано в FileRootPath.
russian.InstallImDisk=Установить (или обновить) драйвер ImDisk 3.0 (для RamDisk и зашифрованных песочниц)
russian.RefreshBuild=Скачать последние Templates.ini и переводы
russian.Qt6Win10Unsupported=Фреймворк Qt 6 не поддерживает версии Windows 10 1507, 1511 или 1607.%nПожалуйста, обновитесь до Windows 10 1809 (сборка 17763) или новее.%nСмотрите проблему #5079 для деталей:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nВы по-прежнему хотите продолжить установку?

; Spanish
spanish.AddSandboxedMenu=Agregar "Ejecutar Aislado en una Sandbox" al menú contextual
spanish.AddSandboxedBrowser=Agregar Acceso Directo al Escritorio para iniciar el Navegador Web supervisado por Sandboxie
spanish.SandboxieStartMenu1=Ejecutar un programa aislado en la sandbox
spanish.SandboxieStartMenu2=Ejecutar Navegador Web aislado en una sandbox
spanish.SandboxieStartMenu3=Menú de Inicio de Sandboxie
spanish.SandboxedBrowser=Navegador Web Aislado en una Sandbox
spanish.CustomPageLabel1=Seleccione el tipo de instalación
spanish.CustomPageLabel2=¿Cómo se debe instalar?
spanish.CustomPageLabel3=Elija el modo de instalación
spanish.CustomPageInstallMode=Instalar {#MyAppName} en esta computadora
spanish.CustomPageUpgradeMode=Actualizar la instalación existente de {#MyAppName}
spanish.CustomPagePortableMode=Extraiga todos los archivos a un directorio para uso portátil
spanish.RequiresWin7OrLater=Sandboxie-Plus requiere Windows 7 o posterior.
spanish.ClassicFound=Se detectó la instalación de Sandboxie Classic, primero debe desinstalarse. ¿Quieres desinstalarlo ahora?
spanish.RunSandboxedMenu=&Ejecutar Aislado en una Sandbox
spanish.UninstallTaskLabel1=Seleccione el tipo de desinstalación
spanish.UninstallTaskLabel2=¿Cómo le gustaría desinstalar Sandboxie-Plus?
spanish.UninstallTaskLabel3=&Mantenga los archivos de configuración y las sandboxes%nEsta es la opción más recomendada si planea reinstalar Sandboxie-Plus mientras mantiene sus archivos de configuración y las sandboxes.
spanish.UninstallTaskLabel4=Eliminar archivos de &configuración%nSeleccione esta opción para eliminar los archivos de configuración Sandboxie.ini y Sandboxie-Plus.ini manteniendo las sandboxes sin cambios.
spanish.UninstallTaskLabel5=Eliminar archivos de configuración y las &sandboxes%nSeleccione esta opción para eliminar todos los archivos de configuración y las sandboxes, incluida la carpeta Sandbox ubicada en rutas personalizadas mediante FileRootPath.
spanish.RefreshBuild=Descargar la última versión de Templates.ini y traducciones
spanish.Qt6Win10Unsupported=El framework Qt 6 no es compatible con las versiones 1507, 1511 o 1607 de Windows 10.%nActualice a Windows 10 1809 (compilación 17763) o superior.%nConsulte el problema #5079 para obtener más detalles:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%n¿Todavía desea continuar con la instalación?

; Swedish
swedish.AddSandboxedMenu=Lägg till Kör sandlådad, till snabbmenyn
swedish.AddSandboxedBrowser=Lägg till skrivbordsgenväg för att starta webbläsaren under Sandboxie
swedish.SandboxieStartMenu1=Kör valfritt program sandlådat
swedish.SandboxieStartMenu2=Kör webbläsaren sandlådad
swedish.SandboxieStartMenu3=Sandboxie startmeny
swedish.SandboxedBrowser=Sandlådad webbläsare
swedish.CustomPageLabel1=Välj installationstyp
swedish.CustomPageLabel2=Hur ska installeringen ske
swedish.CustomPageLabel3=Välj installationsläget
swedish.CustomPageInstallMode=Installera {#MyAppName} på denna dator
swedish.CustomPageUpgradeMode=Uppdatera existerande {#MyAppName} installation
swedish.CustomPagePortableMode=Extrahera alla filer till en katalog för portabel användning
swedish.RequiresWin7OrLater=Sandboxie-Plus kräver Windows 7 eller senare.
swedish.ClassicFound=Upptäckt en installation av Sandboxie Classic, den behöver avinstalleras först. Vill du avinstallera den nu?
swedish.RunSandboxedMenu=Kör &sandlådad
swedish.UninstallTaskLabel1=Välj avinstallationstyp
swedish.UninstallTaskLabel2=Hur vill du avinstallera Sandboxie-Plus?
swedish.UninstallTaskLabel3=&Behåll konfigureringsfiler och sandlådor%nDetta är det rekommenderade alternativet om du tänker installera om Sandboxie-Plus, men vill behålla dina konfigurationsfiler och sandlådor.
swedish.UninstallTaskLabel4=Ta bort &konfigurationsfilerna%nVälj detta alternativ för att ta bort Sandboxie.ini och Sandboxie-Plus.ini:s konfigurationsfiler men behålla sandlådorna oförändrade.
swedish.UninstallTaskLabel5=Ta bort konfigurationsfiler och &sandlådor%nVälj detta alternativ för att ta bort alla konfigurationsfiler och sandlådor, även sandlådemappen lokaliserad i anpassade sökvägar med filrootsökvägen.
swedish.RefreshBuild=Nedladda senaste Mallar.ini och översättningar
swedish.InstallImDisk=Installera (eller uppdatera) ImDisk 3.0-drivrutinen (för RamDisk och krypterade sandlådor)
swedish.Qt6Win10Unsupported=Qt 6-ramverket stöder inte Windows 10 versionerna 1507, 1511 eller 1607.%nUppdatera till Windows 10 1809 (build 17763) eller senare.%nSe ärende #5079 för detaljer:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nVill du fortfarande fortsätta med installationen?

; Turkish
turkish.AddSandboxedMenu=Bağlam menüsüne "Korumalı Alanda Çalıştır" seçeneği ekle
turkish.AddSandboxedBrowser=Sandboxie altında Web tarayıcısını başlatmak için masaüstü kısayolu ekle
turkish.SandboxieStartMenu1=Korumalı alanda herhangi bir program çalıştır
turkish.SandboxieStartMenu2=Korumalı alanda Web tarayıcısını çalıştır
turkish.SandboxieStartMenu3=Sandboxie Başlangıç Menüsü
turkish.SandboxedBrowser=Korumalı Web Tarayıcısı
turkish.CustomPageLabel1=Kurulum Türünü Seçin
turkish.CustomPageLabel2=Nasıl kurulacağını seçin
turkish.CustomPageLabel3=Yükleme modunu seçin
turkish.CustomPageInstallMode={#MyAppName} uygulamasını bu bilgisayara kur
turkish.CustomPageUpgradeMode=Mevcut {#MyAppName} kurulumunu güncelle
turkish.CustomPagePortableMode=Taşınabilir kullanım için tüm dosyaları bir dizine çıkar
turkish.RequiresWin7OrLater=Sandboxie-Plus, Windows 7 veya sonraki bir sürümünü gerektirir.
turkish.ClassicFound=Sandboxie Classic kurulumu algılandı, önce kaldırılması gerekiyor, şimdi kaldırmak istiyor musunuz?
turkish.RunSandboxedMenu=&Korumalı Alanda Çalıştır
turkish.UninstallTaskLabel1=Kaldırma Türünü Seçin
turkish.UninstallTaskLabel2=Sandboxie-Plus'ı nasıl kaldırmak istersiniz?
turkish.UninstallTaskLabel3=Yapılandırma dosyalarını ve korumalı alanları &sakla%nYapılandırma dosyalarınızı ve korumalı alanlarınızı saklarken Sandboxie-Plus'ı yeniden yüklemeyi planlıyorsanız, bu en çok önerilen seçenektir.
turkish.UninstallTaskLabel4=&Yapılandırma dosyalarını kaldır%nSandboxie.ini ve Sandboxie-Plus.ini yapılandırma dosyalarını, korumalı alanları değiştirmeden kaldırmak için bunu seçin.
turkish.UninstallTaskLabel5=Yapılandırma dosyalarını ve &korumalı alanları kaldır%nFileRootPath ile özel yollarda bulunan Sandbox klasörü dahil tüm yapılandırma dosyalarını ve korumalı alanları kaldırmak için bunu seçin.
turkish.RefreshBuild=En son Templates.ini ve çeviriler indirilsin
turkish.InstallImDisk=ImDisk 3.0 sürücüsü yüklensin (veya güncellensin) (RamDisk ve Şifrelenmiş Korumalı Alanlar için)
turkish.Qt6Win10Unsupported=Qt 6 çerçevesi, Windows 10 sürümleri 1507, 1511 veya 1607 sürümlerini desteklememektedir.%nLütfen Windows 10 1809 (yapı 17763) veya üstüne güncelleyin.%nAyrıntılar için sorun #5079'a bakın:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nYine de kuruluma devam etmek istiyor musunuz?

; Ukrainian
ukrainian.AddSandboxedMenu=Додати "Виконати в пісочниці" в контекстне меню
ukrainian.AddSandboxedBrowser=Додати ярлик на робочий стіл для запуску браузера в Sandboxie
ukrainian.SandboxieStartMenu1=Запустити програму у пісочниці
ukrainian.SandboxieStartMenu2=Запустити веб-браузер у пісочниці
ukrainian.SandboxieStartMenu3=Початкове меню Sandboxie
ukrainian.SandboxedBrowser=Браузер у пісочниці
ukrainian.CustomPageLabel1=Оберіть тип встановки
ukrainian.CustomPageLabel2=Як потрібно встановити
ukrainian.CustomPageLabel3=Оберіть режим встановки
ukrainian.CustomPageInstallMode=Встановити {#MyAppName} на цьому пристрої
ukrainian.CustomPageUpgradeMode=Оновити існуючу встановку {#MyAppName}
ukrainian.CustomPagePortableMode=Витягти всі файли у каталог для портативного режиму
ukrainian.RequiresWin7OrLater=Для Sandboxie-Plus потрібно Windows 7 або новіше.
ukrainian.ClassicFound=Виявлена версія Sandboxie Classic, на початку встановлення її потрібно видалити. Видалити зараз?
ukrainian.RunSandboxedMenu=Виконати в пісочниці (&S)
ukrainian.UninstallTaskLabel1=Оберіть тип видалення
ukrainian.UninstallTaskLabel2=Як ви хочете видалити Sandboxie-Plus?
ukrainian.UninstallTaskLabel3=Зберігти файли конфігурації та пісочниць (&K)%nЦе найбільш рекомендований варіант, якщо ви плануєте перевстановити Sandboxie-Plus, зберігши файли конфігурації та пісочниць.
ukrainian.UninstallTaskLabel4=Видалити файли конфігурації (&C)%nОберіть цей параметр, щоб видалити файли конфігурації Sandboxie.ini та Sandboxie-Plus.ini, залишивши файли пісочниць без змін.
ukrainian.UninstallTaskLabel5=Видалити файли конфігурації та пісочниць (&S)%nОберіть цей параметр, щоб видалити всі файли конфігурації та пісочниць, включаючи папку Sandbox, яка має місцерозташування в FileRootPath.
ukrainian.InstallImDisk=Встановити (або оновити) драйвер ImDisk 3.0 (для RamDisk та зашифрованих пісочниць)
ukrainian.RefreshBuild=Завантажити останні Templates.ini та переклади
ukrainian.Qt6Win10Unsupported=Фреймворк Qt 6 не підтримує версії Windows 10 1507, 1511 або 1607.%nОновіть до Windows 10 1809 (збірка 17763) або новіше.%nДив. проблему #5079 для деталей:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nВи все ще хочете продовжити встановлення?

; Vietnamese
vietnamese.AddSandboxedMenu=Thêm "Chạy trong Sandbox" vào menu ngữ cảnh
vietnamese.AddSandboxedBrowser=Thêm shortcut trên màn hình để khởi động trình duyệt Web trong Sandboxie
vietnamese.SandboxieStartMenu1=Chạy chương trình bất kỳ trong sandbox
vietnamese.SandboxieStartMenu2=Chạy trình duyệt web trong Sandbox
vietnamese.SandboxieStartMenu3=Sandboxie Start Menu
vietnamese.SandboxedBrowser=Trình duyệt web trong Sandbox
vietnamese.CustomPageLabel1=Chọn loại cài đặt
vietnamese.CustomPageLabel2=Cài đặt như thế nào
vietnamese.CustomPageLabel3=Chọn chế độ cài đặt
vietnamese.CustomPageInstallMode=Cài đặt {#MyAppName} trên máy tính này
vietnamese.CustomPageUpgradeMode=Cập nhật cài đặt hiện có của {#MyAppName}
vietnamese.CustomPagePortableMode=Giải nén tất cả các tệp vào một thư mục để sử dụng di động
vietnamese.RequiresWin7OrLater=Sandboxie-Plus yêu cầu Windows 7 trở lên.
vietnamese.ClassicFound=Đã phát hiện cài đặt Sandboxie Classic, nó phải được gỡ cài đặt trước, bạn có muốn gỡ cài đặt nó ngay bây giờ không?
vietnamese.RunSandboxedMenu=Chạy trong &Sandbox
vietnamese.UninstallTaskLabel1=Chọn loại gỡ cài đặt
vietnamese.UninstallTaskLabel2=Bạn muốn gỡ cài đặt Sandboxie-Plus như thế nào?
vietnamese.UninstallTaskLabel3=&Giữ các tệp cấu hình và Sandbox%nĐây là tùy chọn được đề xuất nhiều nhất nếu bạn định cài đặt lại Sandboxie-Plus trong khi vẫn giữ các tệp cấu hình và các Sandbox của mình.
vietnamese.UninstallTaskLabel4=Xoá &tập tin cấu hình%nChọn tùy chọn này để xóa các tệp cấu hình Sandboxie.ini và Sandboxie-Plus.ini trong khi vẫn giữ nguyên các Sandbox.
vietnamese.UninstallTaskLabel5=Xóa các tệp cấu hình và các &Sandbox%nChọn tùy chọn này để xóa tất cả các tệp cấu hình và Sandbox, bao gồm cả thư mục Sandbox nằm trong đường dẫn tùy chỉnh với FileRootPath.
vietnamese.RefreshBuild=Tải xuống Templates.ini mới nhất và các bản dịch
vietnamese.Qt6Win10Unsupported=Khung Qt 6 không hỗ trợ các phiên bản Windows 10 1507, 1511 hoặc 1607.%nVui lòng cập nhật lên Windows 10 1809 (bản dựng 17763) hoặc mới hơn.%nXem vấn đề #5079 để biết chi tiết:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nBạn vẫn muốn tiếp tục cài đặt không?

; Indonesian
;indonesian.AddSandboxedMenu=Tambahkan "Jalankan di Sandbox" ke menu konteks
;indonesian.AddSandboxedBrowser=Tambahkan pintasan desktop untuk memulai browser Web di bawah Sandboxie
;indonesian.SandboxieStartMenu1=Jalankan program apa pun di dalam sandbox
;indonesian.SandboxieStartMenu2=Jalankan browser Web di dalam sandbox
;indonesian.SandboxieStartMenu3=Menu Mulai Sandboxie
;indonesian.SandboxedBrowser=Browser Web di dalam Sandbox
;indonesian.CustomPageLabel1=Pilih Tipe Instalasi
;indonesian.CustomPageLabel2=Metode instalasi yang diinginkan
;indonesian.CustomPageLabel3=Pilih mode instalasi
;indonesian.CustomPageInstallMode=Instal {#MyAppName} di komputer ini
;indonesian.CustomPageUpgradeMode=Perbarui instalasi {#MyAppName} yang sudah ada
;indonesian.CustomPagePortableMode=Ekstrak semua file ke direktori untuk penggunaan portabel
;indonesian.RequiresWin7OrLater=Sandboxie-Plus memerlukan Windows 7 atau versi yang lebih baru.
;indonesian.ClassicFound=Instalasi Sandboxie Classic terdeteksi, program tersebut harus dihapus (uninstal) terlebih dahulu. Apakah Anda ingin menghapusnya sekarang?
;indonesian.RunSandboxedMenu=Jalankan di &Sandbox
;indonesian.UninstallTaskLabel1=Pilih Tipe Uninstal
;indonesian.UninstallTaskLabel2=Bagaimana Anda ingin menghapus Sandboxie-Plus?
;indonesian.UninstallTaskLabel3=&Simpan file konfigurasi dan sandbox%nIni adalah opsi yang paling direkomendasikan jika Anda berencana untuk menginstal ulang Sandboxie-Plus dengan tetap mempertahankan file konfigurasi dan sandbox Anda.
;indonesian.UninstallTaskLabel4=Hapus file &konfigurasi%nPilih opsi ini untuk menghapus file konfigurasi Sandboxie.ini dan Sandboxie-Plus.ini tanpa mengubah sandbox yang ada.
;indonesian.UninstallTaskLabel5=Hapus file konfigurasi dan &sandbox%nPilih opsi ini untuk menghapus semua file konfigurasi dan sandbox, termasuk folder Sandbox yang terletak di jalur khusus dengan FileRootPath.
;indonesian.RefreshBuild=Unduh Templates.ini dan terjemahan terbaru
;indonesian.InstallImDisk=Instal (atau Perbarui) driver ImDisk 3.0 (untuk RamDisk dan Sandbox Terenkripsi)
;indonesian.Qt6Win10Unsupported=Framework Qt 6 tidak mendukung Windows 10 versi 1507, 1511, atau 1607.%nSilakan perbarui ke Windows 10 1809 (build 17763) atau yang lebih baru.%nLihat isu #5079 untuk detail ;selengkapnya:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nApakah Anda tetap ingin melanjutkan instalasi?
; Persian
persian.AddSandboxedMenu=افزودن «اجرا در سندباکس» به منوی کلیک راست
persian.AddSandboxedBrowser=افزودن میان‌بر دسکتاپ برای اجرای مرورگر وب با Sandboxie
persian.SandboxieStartMenu1=اجرای هر برنامه‌ای در سندباکس
persian.SandboxieStartMenu2=اجرای مرورگر وب در سندباکس
persian.SandboxieStartMenu3=منوی استارت Sandboxie
persian.SandboxedBrowser=مرورگر وب سندباکس‌شده
persian.CustomPageLabel1=انتخاب نوع نصب
persian.CustomPageLabel2=نصب چگونه انجام شود
persian.CustomPageLabel3=حالت نصب را انتخاب کنید
persian.CustomPageInstallMode=نصب {#MyAppName} روی این کامپیوتر
persian.CustomPageUpgradeMode=به‌روزرسانی نصب موجود {#MyAppName}
persian.CustomPagePortableMode=استخراج همه‌ی فایل‌ها در یک پوشه برای استفاده‌ی پرتابل
persian.RequiresWin7OrLater=Sandboxie-Plus به ویندوز ۷ یا بالاتر نیاز دارد.
persian.ClassicFound=نصب Sandboxie Classic شناسایی شد؛ باید ابتدا حذف شود. آیا اکنون می‌خواهید آن را حذف کنید؟
persian.RunSandboxedMenu=اجرا در &سندباکس
persian.UninstallTaskLabel1=انتخاب نوع حذف
persian.UninstallTaskLabel2=چگونه می‌خواهید Sandboxie-Plus را حذف کنید؟
persian.UninstallTaskLabel3=&نگه‌داشتن فایل‌های پیکربندی و جعبه‌ها%nاین توصیه‌شده‌ترین گزینه است اگر قصد دارید Sandboxie-Plus را دوباره نصب کنید و فایل‌های پیکربندی و جعبه‌هایتان را حفظ کنید.
persian.UninstallTaskLabel4=حذف فایل‌های &پیکربندی%nاین گزینه را انتخاب کنید تا فایل‌های پیکربندی Sandboxie.ini و Sandboxie-Plus.ini حذف شوند، در حالی که جعبه‌ها بدون تغییر باقی می‌مانند.
persian.UninstallTaskLabel5=حذف فایل‌های پیکربندی و &جعبه‌ها%nاین گزینه را انتخاب کنید تا همه‌ی فایل‌های پیکربندی و جعبه‌ها حذف شوند، از جمله پوشه‌ی Sandbox که در مسیرهای سفارشی با FileRootPath قرار دارد.
persian.RefreshBuild=دانلود جدیدترین Templates.ini و ترجمه‌ها
persian.InstallImDisk=نصب (یا به‌روزرسانی) درایور ImDisk 3.0 (برای RamDisk و جعبه‌های رمزنگاری‌شده)
persian.Qt6Win10Unsupported=فریم‌ورک Qt 6 از نسخه‌های ۱۵۰۷، ۱۵۱۱ یا ۱۶۰۷ ویندوز ۱۰ پشتیبانی نمی‌کند.%nلطفاً به ویندوز ۱۰ نسخه‌ی ۱۸۰۹ (بیلد ۱۷۷۶۳) یا بالاتر به‌روزرسانی کنید.%nبرای جزئیات به issue شماره‌ی ۵۰۷۹ مراجعه کنید:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nآیا همچنان می‌خواهید نصب را ادامه دهید؟


; Arabic
arabic.AddSandboxedMenu=إضافة "تشغيل في بيئة معزولة" إلى قائمة السياق
arabic.AddSandboxedBrowser=إضافة اختصار على سطح المكتب لبدء تشغيل متصفح الويب تحت Sandboxie
arabic.SandboxieStartMenu1=تشغيل أي برنامج في بيئة معزولة
arabic.SandboxieStartMenu2=تشغيل متصفح الويب في بيئة معزولة
arabic.SandboxieStartMenu3=قائمة بدء تشغيل Sandboxie
arabic.SandboxedBrowser=متصفح ويب في بيئة معزولة
arabic.CustomPageLabel1=تحديد نوع التثبيت
arabic.CustomPageLabel2=كيفية التثبيت
arabic.CustomPageLabel3=اختر وضع التثبيت
arabic.CustomPageInstallMode=تثبيت {#MyAppName} على هذا الكمبيوتر
arabic.CustomPageUpgradeMode=تحديث تثبيت {#MyAppName} الحالي
arabic.CustomPagePortableMode=استخراج جميع الملفات إلى مجلد للاستخدام المحمول
arabic.RequiresWin7OrLater=يتطلب Sandboxie-Plus نظام Windows 7 أو أحدث.
arabic.ClassicFound=تم اكتشاف تثبيت Sandboxie Classic، يجب إلغاء تثبيته أولاً، هل تريد إلغاء تثبيته الآن؟
arabic.RunSandboxedMenu=تشغيل في بيئة &معزولة
arabic.UninstallTaskLabel1=تحديد نوع إلغاء التثبيت
arabic.UninstallTaskLabel2=كيف ترغب في إلغاء تثبيت Sandboxie-Plus؟
arabic.UninstallTaskLabel3=&الاحتفاظ بملفات الإعدادات وبيئات العزل%nهذا هو الخيار الأكثر توصية به إذا كنت تخطط لإعادة تثبيت Sandboxie-Plus مع الاحتفاظ بملفات الإعدادات وبيئات العزل الخاصة بك.
arabic.UninstallTaskLabel4=إزالة ملفات الإ&عدادات%nحدد هذا الخيار لإزالة ملفات الإعدادات Sandboxie.ini و Sandboxie-Plus.ini مع الحفاظ على بيئات العزل دون تغيير.
arabic.UninstallTaskLabel5=إزالة ملفات الإعدادات و&بيئات العزل%nحدد هذا الخيار لإزالة جميع ملفات الإعدادات وبيئات العزل، بما في ذلك مجلد Sandbox الموجود في المسارات المخصصة باستخدام FileRootPath.
arabic.RefreshBuild=تنزيل أحدث ملفات Templates.ini والترجمات
arabic.InstallImDisk=تثبيت (أو تحديث) برنامج تشغيل ImDisk 3.0 (لأقراص RAM وبيئات العزل المشفرة)
arabic.Qt6Win10Unsupported=إطار عمل Qt 6 لا يدعم إصدارات Windows 10: 1507 أو 1511 أو 1607.%nيرجى التحديث إلى Windows 10 1809 (الإصدار 17763) أو أحدث.%nراجع المشكلة #5079 للتفاصيل:%nhttps://github.com/sandboxie-plus/Sandboxie/issues/5079%nهل لا تزال ترغب في متابعة التثبيت؟
;

