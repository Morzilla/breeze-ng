#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Morzilla
"""The graphical installer of the NG desktop: Dolphin NG, Breeze NG, NeoLine.

A small wizard on top of install-desktop.sh (which does the work): pick the parts, pick a look, watch it build.
It draws itself (Fusion + its own colours), because the theme it installs is not there yet.
Start it with install-gui.sh, which finds a Python with Qt bindings and falls back to the text installer.
"""
import glob
import os
import re
import shutil
import subprocess
import sys
import urllib.request

try:
    from PyQt6.QtCore import QPointF, QProcess, QProcessEnvironment, QRectF, QSize, Qt, QTimer, QUrl, pyqtSignal as Signal
    from PyQt6.QtGui import QColor, QDesktopServices, QFont, QLinearGradient, QPainter, QPainterPath, QPen, QPixmap, QRadialGradient, QTextCursor
    from PyQt6.QtWidgets import (QApplication, QCheckBox, QComboBox, QDialog, QFrame, QGridLayout, QHBoxLayout, QLabel, QMessageBox, QPlainTextEdit, QProgressBar, QScrollArea,
                                 QPushButton, QSpinBox, QStackedWidget, QVBoxLayout, QWidget)
except ImportError:
    from PySide6.QtCore import QPointF, QProcess, QProcessEnvironment, QRectF, QSize, Qt, QTimer, QUrl, Signal
    from PySide6.QtGui import QColor, QDesktopServices, QFont, QLinearGradient, QPainter, QPainterPath, QPen, QPixmap, QRadialGradient, QTextCursor
    from PySide6.QtWidgets import (QApplication, QCheckBox, QComboBox, QDialog, QFrame, QGridLayout, QHBoxLayout, QLabel, QMessageBox, QPlainTextEdit, QProgressBar, QScrollArea,
                                   QPushButton, QSpinBox, QStackedWidget, QVBoxLayout, QWidget)

HERE = os.path.dirname(os.path.abspath(__file__))
# --setup: from the package desktop-ng. Everything is installed already; only the page of the look shows, and its
# button switches the desktop (install-desktop.sh --setup)
SETUP = "--setup" in sys.argv
RAW = "https://raw.githubusercontent.com/Morzilla/breeze-ng/ng/ng/"


def po_texts(path):
    """The translated texts of a .po file, by their context (the key in TEXT) and English text. Read as it is, without
    gettext's compiler: the installer runs from its own few files, on a system that may have nothing yet."""
    texts, entry, field = {}, {}, None
    unescape = {"n": "\n", "t": "\t", '"': '"', "\\": "\\"}

    def marks(one):  # what the program fills in, and the tags with their links: a translation has the same ones
        return sorted(re.findall(r"%[sd]|<[^>]*>", one))

    def keep():
        if entry.get("msgid") and entry.get("msgstr") and not entry.get("fuzzy") and marks(entry["msgid"]) == marks(entry["msgstr"]):
            texts[entry.get("msgctxt", ""), entry["msgid"]] = entry["msgstr"]

    with open(path, encoding="utf-8") as lines:
        for line in lines:
            line = line.strip()
            if not line:
                keep()
                entry, field = {}, None
                continue
            if line.startswith("#,") and "fuzzy" in line:
                entry["fuzzy"] = True
            part = re.match(r'(?:(msgctxt|msgid|msgstr)\s+)?"(.*)"$', line)
            if part:
                field = part[1] or field
                if field:
                    entry[field] = entry.get(field, "") + re.sub(r"\\(.)", lambda m: unescape.get(m[1], m[1]), part[2])
    keep()
    return texts


def language():
    """Whether the texts are the Italian ones, and the catalogue of another language (ng/translations/installer): the
    first of the desktop's languages that is here. English and Italian are in the code."""
    env = os.environ
    locale = env.get("LC_ALL") or env.get("LC_MESSAGES") or env.get("LANG") or ""
    asked = [one for one in env.get("LANGUAGE", "").split(":") if one] if locale.split(".")[0] not in ("", "C", "POSIX") else []
    for one in asked + [locale]:
        one = one.split(".")[0].split("@")[0]
        if one.lower().startswith("it"):
            return True, {}
        if one.lower().startswith("en") or one in ("", "C", "POSIX"):
            break
        for name in (one, one.split("_")[0]):
            path = os.path.join(HERE, "translations", "installer", name + ".po")
            if re.fullmatch(r"[A-Za-z_]+", name) and os.path.isfile(path):
                try:
                    texts = po_texts(path)
                except (OSError, UnicodeDecodeError):
                    texts = {}
                if texts:
                    return False, texts
    return False, {}


IT, CATALOGUE = language()

# The texts, in English and in Italian (a text, or a tuple of texts where a page has several of a kind). The other
# languages: ng/translations/README.md

TEXT = {
    "title": ("NG desktop installer", "Installazione del desktop NG"),
    "welcome": ("Welcome", "Benvenuto"),
    "welcome_text": (
        "A different desktop for KDE Plasma 6: a file manager built around your work, a style and icons to go with it.",
        "Un desktop diverso per KDE Plasma 6: un file manager pensato per il tuo lavoro, con lo stile e le icone che lo accompagnano."),
    "gallery": ((("gallery-1-cards-light.jpg", "Dolphin NG, Aurora Glass light: your files as cards"),
                 ("gallery-2-cards-dark.jpg", "Dolphin NG, Aurora Glass dark"),
                 ("gallery-3-recent-light.jpg", "Recent Files: what happened to your files, and with which application"),
                 ("gallery-4-recent-dark.jpg", "Recent Files, dark: things done in one go open on their files")),
                (("gallery-1-cards-light.jpg", "Dolphin NG, Aurora Glass chiaro: i tuoi file come card"),
                 ("gallery-2-cards-dark.jpg", "Dolphin NG, Aurora Glass scuro"),
                 ("gallery-3-recent-light.jpg", "File Recenti: cosa è successo ai tuoi file, e con quale applicazione"),
                 ("gallery-4-recent-dark.jpg", "File Recenti, scuro: le operazioni di gruppo si aprono sui loro file"))),
    "welcome_points": (
        (("In your home folder", "Nothing of your distribution is replaced: its Dolphin and its Breeze stay as they are."),
         ("You choose the parts", "File manager, style, icons, Open/Save window, settings, system monitor: each one on its own."),
         ("One click to go back", "Uninstall removes everything and puts Breeze back.")),
        (("Nella tua home", "Niente della distribuzione viene sostituito: il suo Dolphin e il suo Breeze restano come sono."),
         ("Scegli tu le parti", "File manager, stile, icone, finestra Apri/Salva, impostazioni, monitor di sistema: ognuna per conto suo."),
         ("Un clic per tornare indietro", "Disinstalla toglie tutto e rimette Breeze."))),
    "notice": (
        "Dolphin NG and Breeze NG are GPL forks of KDE software, not affiliated with KDE. NeoLine and this installer are MIT. "
        "No warranty of any kind. Building needs development packages: installing them asks for your password once.",
        "Dolphin NG e Breeze NG sono fork GPL di software KDE, non affiliati a KDE. NeoLine e questo installer sono MIT. "
        "Nessuna garanzia. Per compilare servono i pacchetti di sviluppo: installarli chiede la password una volta."),
    "setup_apply": ("Apply", "Applica"),
    "icons_hint_setup": ("Every theme is installed: click the one to use.", "Tutti i temi sono installati: clicca quello da usare."),
    "setup_done": ("The desktop is switched", "Il desktop è stato cambiato"),
    "setup_done_text": ("Applications already open take the new look when started again. The window title bars and the Qt Quick applications take it from the next login.",
                        "Le applicazioni già aperte prendono il nuovo aspetto quando le riapri. Le barre del titolo e le applicazioni Qt Quick lo prendono dal prossimo login."),
    "parts": ("What to install", "Cosa installare"),
    "dolphin": ("Dolphin NG", "Dolphin NG"),
    "dolphin_d": ("The file manager: cards, quick actions, previews", "Il file manager: card, azioni rapide, anteprime"),
    "breeze": ("Breeze NG", "Breeze NG"),
    "breeze_d": ("The style of the controls and of the windows", "Lo stile dei controlli e delle finestre"),
    "icons": ("NeoLine icons", "Icone NeoLine"),
    "icons_d": ("Icon themes: NeoLine in three variants, and the five Aurora themes", "Temi di icone: NeoLine in tre varianti e i cinque temi Aurora"),
    "dialog": ("Dialog NG", "Dialog NG"),
    "dialog_d": ("The Open/Save window of every application", "La finestra Apri/Salva di ogni applicazione"),
    "recent": ("Recent Files", "File Recenti"),
    "recent_d": ("What happened to your files, and with which application", "Cosa è successo ai tuoi file, e con quale applicazione"),
    "kwin": ("KWin NG", "KWin NG"),
    "kwin_d": ("Three effects: a starting program shows its window's shape at once, title bars continue the window, a light runs round the window in front",
               "Tre effetti: chi si avvia mostra subito la forma della finestra, le barre del titolo la continuano, una luce gira attorno alla finestra attiva"),
    "kwin_no": ("Wayland sessions only: not available in this one", "Solo nelle sessioni Wayland: non disponibile in questa"),
    "settings": ("Settings NG", "Impostazioni NG"),
    "too_old": ("Needs %s or later: this system has %s", "Richiede %s o successivo: questo sistema ha %s"),
    "settings_d": ("System Settings reorganised: nine categories, a home page and redrawn pages",
                   "Le Impostazioni di sistema riorganizzate: nove categorie, una home e pagine ridisegnate"),
    "monitor": ("System Monitor NG", "Monitor di sistema NG"),
    # (its helper for the system's own processes runs as root: not safe in a home folder, left out by the installer)
    "monitor_d": ("What is using the computer, app by app; close it or slow it down (not the system's own processes)",
                  "Cosa sta usando il computer, app per app; lo chiudi o lo rallenti (non i processi di sistema)"),
    "menu": ("Menu NG", "Menu NG"),
    "menu_d": ("An application menu for the panel: pinned programs, last files, plain groups, one search",
               "Un menu delle applicazioni per il pannello: programmi fissati, ultimi file, gruppi chiari, una sola ricerca"),
    "notify": ("Notify NG", "Notify NG"),
    "notify_d": ("A bell for the panel: notifications, jobs and their history in a column at the side",
                 "Una campanella per il pannello: notifiche, operazioni e la loro cronologia in una colonna a lato"),
    "qt": ("Corrected Qt", "Qt corretta"),
    "dev": ("Developer options", "Opzioni per sviluppatori"),
    "tag_dev": ("DEV", "DEV"),
    "tag_installed": ("installed", "installata"),
    "qt_d": ("Not needed for the normal look: it is for developers and for trying the rare cases, and takes a quarter of an hour or more and 3 GB.",
             "Non serve per l'aspetto normale: è per sviluppatori e per provare i casi rari, e richiede un quarto d'ora o più e 3 GB."),
    "qt_have": ("Installed on this computer: it stays as it is. Once Breeze NG is up to date, the normal look does not need it. Uninstall, on the first page, removes it.",
                "Installata su questo computer: resta com'è. Con Breeze NG aggiornato, per l'aspetto normale non serve. Disinstalla, nella prima pagina, la rimuove."),
    "qt_off": ("Installed on this computer, but switched off. It does this by itself after a login that did not stay up. Tick it to switch it on again; Uninstall, on the first page, removes it.",
               "Installata su questo computer, ma spenta. Lo fa da sola dopo un accesso non riuscito. Spuntala per riaccenderla; Disinstalla, nella prima pagina, la rimuove."),
    "qt_stale": ("Installed on this computer, but for another version of Qt: your distribution's is used. Tick it to build it again; Uninstall, on the first page, removes it.",
                 "Installata su questo computer, ma per un'altra versione di Qt: si usa quella della distribuzione. Spuntala per ricompilarla; Disinstalla, nella prima pagina, la rimuove."),
    "qt_unknown": ("Installed on this computer, but its state could not be read. Tick it to put it right; Uninstall, on the first page, removes it.",
                   "Installata su questo computer, ma non è stato possibile leggerne lo stato. Spuntala per rimetterla a posto; Disinstalla, nella prima pagina, la rimuove."),
    "qt_have_no": ("Installed on this computer. Uninstall, on the first page, removes it.",
                   "Installata su questo computer. Disinstalla, nella prima pagina, la rimuove."),
    "qt_running": ("The running desktop still uses it, until the next login.", "Il desktop in esecuzione la usa ancora, fino al prossimo accesso."),
    "qt_no": ("The corrections are made for Qt 6.10 to 6.12: this system has %s", "Le correzioni sono fatte per Qt da 6.10 a 6.12: questo sistema ha %s"),
    "qt_no_image": ("Not available on an image-based system", "Non disponibile su un sistema a immagine"),
    "qt_n": ("You do not need it for the normal look: Breeze NG looks right with your distribution's Qt. It is for developers, and for trying the rare cases that "
             "stay grey: see-through controls over a Qt Quick page, pages that fade, programs that paint under the page themselves (video), and Vulkan when it is set by hand.\n\n"
             "This part builds Qt's drawing library and its Wayland part again, from your distribution's own source package (from Qt's own release where that cannot be had): it takes a quarter of an hour or more, "
             "and 3 GB of disk while it works. The result stays in your home folder; the system's Qt is not touched.\n\n"
             "After every update of Qt the system's own is used again, until you tick this part here once more. If a login does not stay up with "
             "it, it switches itself off. It is new, tried on a few machines.\n\n"
             "A program that brings a Qt 6 of its own (some downloaded from their maker's site, some in Python) may not start while this is on. "
             "Start it with: env -u LD_LIBRARY_PATH program",
             "Per l'aspetto normale non serve: Breeze NG viene bene con la Qt della tua distribuzione. È per sviluppatori, e per provare i rari casi che "
             "restano grigi: controlli trasparenti sopra una pagina Qt Quick, pagine in dissolvenza, programmi che disegnano da sé sotto la pagina (video), e Vulkan attivato a mano.\n\n"
             "Questa parte ricompila la libreria di disegno di Qt e la sua parte per Wayland, dal pacchetto sorgente della tua distribuzione (dalla versione pubblicata da Qt dove non è disponibile): ci vuole un quarto d'ora o più, "
             "e 3 GB di disco mentre lavora. Il risultato resta nella tua home; la Qt di sistema non viene toccata.\n\n"
             "Dopo ogni aggiornamento di Qt si torna a usare quella di sistema, finché non spunti di nuovo questa parte qui. Se un accesso non resta in piedi, "
             "si spegne da sola. È nuova, provata su poche macchine.\n\n"
             "Un programma che si porta dietro una sua Qt 6 (alcuni scaricati dal sito di chi li fa, alcuni in Python) può non avviarsi mentre questa è attiva. "
             "Avvialo con: env -u LD_LIBRARY_PATH programma"),
    "fsevents": ("In real time", "In tempo reale"),
    "fsevents_d": ("Sees what changes anywhere in the home, also with every program closed", "Vede cosa cambia in tutta la home, anche a programmi chiusi"),
    "fsevents_no_kernel": ("Not available here: this kernel does not offer what it needs (fanotify, Linux 5.13 or later)",
                           "Non disponibile qui: questo kernel non offre ciò che serve (fanotify, Linux 5.13 o successivo)"),
    "fsevents_no_fs": ("Not available here: the home folder is on %s, which cannot be watched as a whole",
                       "Non disponibile qui: la home è su %s, che non si può osservare per intero"),
    "tag_unavailable": ("not available", "non disponibile"),
    "fsevents_needs": ("Needs Recent Files", "Richiede i File Recenti"),
    "fsevents_title": ("In real time: what you are switching on", "In tempo reale: cosa stai accendendo"),
    "fsevents_facts": (
        (("✓", "It adds lines such as <b>\"Modified with GIMP\"</b> and <b>\"Downloaded with Firefox\"</b> to Recent Files, anywhere in the home folder."),
         ("✓", "It sees the <b>names</b> of the files that change. <b>Never what is in them.</b> Its journal lasts 14 days and each user gets only their own."),
         ("!", "It is a service that runs all the time, as administrator, and is installed outside the home folder: <b>your password is asked a second time</b>."),
         ("!", "It is new, tried on a few machines. Without it Recent Files works all the same, from the dates of the files.")),
        (("✓", "Aggiunge ai File Recenti righe come <b>\"Modificato con GIMP\"</b> e <b>\"Scaricato con Firefox\"</b>, a qualsiasi profondità della home."),
         ("✓", "Vede i <b>nomi</b> dei file che cambiano. <b>Mai il contenuto.</b> Il diario dura 14 giorni e ogni utente riceve solo il suo."),
         ("!", "È un servizio che gira sempre, come amministratore, e si installa fuori dalla home: <b>la password viene chiesta una seconda volta</b>."),
         ("!", "È nuovo, provato su poche macchine. Senza, i File Recenti funzionano lo stesso dalle date dei file."))),
    "tag_home": ("in your home", "nella home"),
    "tag_system": ("system-wide", "di sistema"),
    "tag_new": ("new", "nuovo"),
    "tag_recommended": ("recommended", "consigliata"),
    "tag_optional": ("optional", "a scelta"),
    "tag_third": ("third party", "di terze parti"),
    "tag_size": ("550 MB", "550 MB"),
    "third_effects": ("<b>Third-party project:</b> <a style=\"color:#8ab8ee\" href=\"https://github.com/xarblu/kwin-effects-better-blur-dx\">Better Blur DX</a>. "
                      "For problems with it, ask its authors.",
                      "<b>Progetto di terze parti:</b> <a style=\"color:#8ab8ee\" href=\"https://github.com/xarblu/kwin-effects-better-blur-dx\">Better Blur DX</a>. "
                      "Per problemi, rivolgiti a chi lo fa."),
    "third_transcribe": ("<b>Third-party projects:</b> <a style=\"color:#8ab8ee\" href=\"https://github.com/ggml-org/whisper.cpp\">whisper.cpp</a> and "
                         "<a style=\"color:#8ab8ee\" href=\"https://github.com/openai/whisper\">OpenAI's Whisper model</a>. For problems with them, ask their authors.",
                         "<b>Progetti di terze parti:</b> <a style=\"color:#8ab8ee\" href=\"https://github.com/ggml-org/whisper.cpp\">whisper.cpp</a> e "
                         "<a style=\"color:#8ab8ee\" href=\"https://github.com/openai/whisper\">il modello Whisper di OpenAI</a>. Per problemi con loro, rivolgiti a chi li fa."),
    "sum_home": ("%d in your home", "%d nella home"),
    "sum_system": ("%d system-wide", "%d nel sistema"),
    "sum_pw0": ("no password asked", "la password non viene chiesta"),
    "sum_pw1": ("password asked once", "password una volta"),
    "sum_pwn": ("password asked %d times", "password %d volte"),
    "step_names": (("Welcome", "What to install", "Look", "Installation"), ("Benvenuto", "Cosa installare", "Aspetto", "Installazione")),
    "effects": ("Blur", "Blur"),
    "effects_d": ("Blur behind the see-through windows", "Sfocatura dietro le finestre trasparenti"),
    "effects_n": ("Better Blur DX, for the look of the screenshots. It is an external project, not part of this one: "
                  "it comes from a package where there is one, else it is built from its own repository, and is installed system-wide (your password is asked). "
                  "For problems with it, refer to github.com/xarblu/kwin-effects-better-blur-dx.",
                  "Better Blur DX, per l'aspetto degli screenshot. È un progetto esterno, non fa parte di questo: "
                  "arriva da un pacchetto dove c'è, altrimenti viene compilato dal suo repository, ed è installato a livello di sistema (viene chiesta la password). "
                  "Per problemi, fai riferimento a github.com/xarblu/kwin-effects-better-blur-dx."),
    "transcribe": ("Transcription", "Trascrizione"),
    "transcribe_d": ("Speech to text, offline, for Dolphin NG's \"Transcribe\"", "Dalla voce al testo, offline, per \"Trascrivi\" di Dolphin NG"),
    "transcribe_n": ("For the \"Transcribe\" action of Dolphin NG, on audio and video files. It builds whisper.cpp (MIT) and downloads "
                     "OpenAI's Whisper large-v3-turbo model (MIT) from Hugging Face: about 550 MB, 1 GB of disk. It runs only on this "
                     "computer, nothing is uploaded; it uses the processor, about as long as the recording. Transcripts can be wrong "
                     "and can contain words nobody said: check them, and do not rely on them where a mistake matters (legal, medical, "
                     "financial). Recording or transcribing other people may need their consent. Not affiliated with OpenAI or whisper.cpp.",
                     "Per l'azione \"Trascrivi\" di Dolphin NG, sui file audio e video. Compila whisper.cpp (MIT) e scarica il modello "
                     "Whisper large-v3-turbo di OpenAI (MIT) da Hugging Face: circa 550 MB, 1 GB di disco. Funziona solo su questo "
                     "computer, non viene caricato niente; usa il processore, più o meno quanto dura la registrazione. Le trascrizioni "
                     "possono essere sbagliate e contenere parole mai dette: controllale, e non usarle dove un errore conta (legale, "
                     "medico, finanziario). Registrare o trascrivere altre persone può richiedere il loro consenso. Non affiliato a OpenAI "
                     "o a whisper.cpp."),
    "n_ok": ("Install it", "Installa"),
    "n_cancel": ("Cancel", "Annulla"),
    "look": ("Choose a look", "Scegli un aspetto"),
    "look_text": ("A starting point: every detail can be changed later in the settings.", "Un punto di partenza: ogni dettaglio si cambia dopo dalle impostazioni."),
    "classic": ("Classic", "Classico"),
    "classic_d": ("Close to stock Dolphin: plain panel, columns, icons", "Vicino al Dolphin originale: pannello normale, colonne, icone"),
    "soft": ("Soft", "Soft"),
    "soft_d": ("The NG list and cards, opaque surfaces told apart by tone", "Lista e card NG, superfici opache distinte dal tono"),
    "glass": ("Glass", "Glass"),
    "glass_d": ("Everything: glass panel, translucent windows, blur", "Tutto: pannello a vetro, finestre traslucide, sfocatura"),
    "aurora": ("Aurora Glass", "Aurora Glass"),
    "aurora_d": ("Glass lit by the accent colour: soft lights, veils, pill tabs", "Vetro illuminato dal colore d'accento: luci morbide, veli, schede a pillola"),
    "iconset": ("Icons", "Icone"),
    "ic_white": ("White places, file types in colour", "Luoghi bianchi, tipi di file a colori"),
    "ic_colour": ("Everything in the colour of its kind", "Tutto nel colore della sua categoria"),
    "ic_accent_light": ("One colour, the accent, deep: for light desktops", "Un colore, l'accento, profondo: per desktop chiari"),
    "ic_accent_dark": ("One colour, the accent, light: for dark desktops", "Un colore, l'accento, chiaro: per desktop scuri"),
    "ic_yellow": ("Yellow places, file types in colour", "Luoghi gialli, tipi di file a colori"),
    "ic_filo": ("One hairline, one detail in Aurora's colours", "Un tratto sottile, un dettaglio nei colori di Aurora"),
    "ic_vetro": ("Outlines with a veil of Aurora's colours", "Contorni con un velo dei colori di Aurora"),
    "ic_gemma": ("Bodies filled in the colour of their kind", "Corpi pieni nel colore della loro categoria"),
    "ic_pieno": ("One colour, filled: details cut out", "Un colore, forme piene con i dettagli scavati"),
    "ic_velo": ("One colour, filled: details as a veil", "Un colore, forme piene con i dettagli velati"),
    "icons_hint": ("Tick the themes to install, one or more. Click a card to see a larger sample of its theme.",
                   "Spunta i temi da installare, uno o più. Clicca una scheda per vedere l'anteprima del suo tema."),
    "icons_install": ("Install", "Installa"),
    "icons_default": ("Icon theme to use:", "Tema di icone da usare:"),
    "icons_accent": ("Give Aurora Pieno and Aurora Velo a tinge of the accent colour", "Dai ad Aurora Pieno e Aurora Velo una tinta del colore d'accento"),
    "apply": ("Switch my desktop to it when done (style, decoration, colours, icons)", "Passa il mio desktop a questo aspetto al termine (stile, decorazione, colori, icone)"),
    "deps": ("Install the build dependencies", "Installa le dipendenze di compilazione"),
    "update_system": ("If they need newer packages of the system, update the whole system first",
                      "Se richiedono pacchetti più recenti del sistema, aggiorna prima tutto il sistema"),
    "update_system_tip": ("Off: nothing of your system is upgraded, and the parts that cannot be built without it say so at the end.",
                          "Spenta: niente del tuo sistema viene aggiornato, e le parti che senza non si possono compilare lo dicono alla fine."),
    "jobs": ("Parallel compile jobs:", "Processi di compilazione:"),
    "back": ("Back", "Indietro"),
    "next": ("Next", "Avanti"),
    "install": ("Install", "Installa"),
    "close": ("Close", "Chiudi"),
    "quit": ("Quit", "Esci"),
    "cancel": ("Cancel", "Annulla"),
    "working": ("Installing…", "Installazione in corso…"),
    "step_deps": ("Build dependencies", "Dipendenze di compilazione"),
    "details": ("Show details", "Mostra dettagli"),
    "done": ("All done", "Fatto"),
    "done_text": (
        "Dolphin NG is in your application menu. For Breeze NG, log out and in once so that the session finds the new plugins; "
        "then pick it in System Settings › Global Theme. Run this installer again at any time to update.",
        "Dolphin NG è nel menu delle applicazioni. Per Breeze NG esci e rientra dalla sessione una volta, così vengono trovati i nuovi plugin; "
        "poi sceglilo in Impostazioni di sistema › Tema globale. Rilancia questo installer quando vuoi per aggiornare."),
    "relogin": ("The new window title bars appear after you log out and in: KWin, which draws them, loads them only when the session starts.",
                "Le nuove barre del titolo delle finestre compaiono dopo che esci e rientri dalla sessione: KWin, che le disegna, le carica solo all'avvio della sessione."),
    # (the two parts that are widgets: they are never put in the panel by the installer)
    "place_menu": ("Menu NG is not in your panel yet: from the next login, right click on the application menu › Show Alternatives › Menu NG.",
                   "Menu NG non è ancora nel pannello: dal prossimo accesso, clic destro sul menu delle applicazioni › Mostra alternative › Menu NG."),
    "place_notify": ("Notify NG is not in your panel yet: from the next login, right click on the panel › Add or Manage Widgets › Notify NG, and drag it there. "
                     "While its bell is there it takes the place of Plasma's notifications.",
                     "Notify NG non è ancora nel pannello: dal prossimo accesso, clic destro sul pannello › Aggiungi o gestisci oggetti › Notify NG, e trascinalo lì. "
                     "Finché la sua campanella è lì, prende il posto delle notifiche di Plasma."),
    "logout": ("Log out now…", "Esci ora…"),
    "failed": ("Something went wrong", "Qualcosa è andato storto"),
    "report": ("Report the problem on GitHub", "Segnala il problema su GitHub"),
    "report_text": ("Every report helps the project grow and get better. The form opens already filled in with your versions and the end "
                    "of the log (your home folder and user name taken out): read it, add a line if you like, and send it.",
                    "Ogni segnalazione aiuta il progetto a crescere e migliorare. Il modulo si apre già compilato con le versioni e la fine "
                    "del log (senza la tua cartella home né il nome utente): rileggilo, aggiungi una riga se vuoi, e invialo."),
    "failed_text": ("The details below show where it stopped. Nothing of your system was replaced.", "I dettagli qui sotto mostrano dove si è fermato. Nulla del sistema è stato sostituito."),
    "launch_dolphin": ("Start Dolphin NG", "Avvia Dolphin NG"),
    "nothing": ("Select at least one part.", "Seleziona almeno una parte."),
    "uninstall": ("Uninstall", "Disinstalla"),
    "removed_some_text": ("The parts you chose were removed; the others are as they were. Log out and in once to finish.",
                          "Le parti scelte sono state rimosse; le altre sono rimaste com'erano. Esci e rientra una volta per completare."),
    "uninstall_pick": ("What to remove", "Cosa rimuovere"),
    "uninstall_pick_text": ("Everything that is installed is ticked. Untick what you want to keep.",
                            "È spuntato tutto ciò che è installato. Togli la spunta a ciò che vuoi tenere."),
    "uninstall_some": ("Remove the ticked parts? The others stay as they are.", "Rimuovere le parti spuntate? Le altre restano come sono."),
    "uninstall_go": ("Remove", "Rimuovi"),
    "uninstall_ask": ("Remove Dolphin NG, Breeze NG, the NeoLine icons, Dialog NG, Recent Files, KWin NG, Settings NG, System Monitor NG, Menu NG, Notify NG, the corrected Qt and their sources from your home folder, "
                      "and go back to Breeze?\n\nYour settings files are kept.",
                      "Rimuovere Dolphin NG, Breeze NG, le icone NeoLine, Dialog NG, i File Recenti, KWin NG, Impostazioni NG, Monitor di sistema NG, Menu NG, Notify NG, la Qt corretta e i loro sorgenti dalla cartella home, "
                      "e tornare a Breeze?\n\nI file delle impostazioni restano."),
    "uninstall_service": ("\n\nThe real-time service of Recent Files is installed too: it is removed from the system, with its journal of "
                          "what changed. Your password is asked for that.",
                          "\n\nÈ installato anche il servizio in tempo reale dei File Recenti: viene rimosso dal sistema, con il suo diario "
                          "delle modifiche. Per questo viene chiesta la password."),
    "removing": ("Uninstalling…", "Disinstallazione…"),
    "removed": ("Uninstalled", "Disinstallato"),
    "removed_text": ("The NG desktop was removed and the desktop is back to Breeze. Log out and in once to finish.",
                     "Il desktop NG è stato rimosso e il desktop è tornato a Breeze. Esci e rientra una volta per finire."),
    "credits": ("by Morzilla, built with Claude (Anthropic) on top of KDE software", "di Morzilla, realizzato con Claude (Anthropic) su software KDE"),
}


# The window follows the desktop: dark where the colour scheme is dark, light where it is light. Everything is
# written in its dark colours; on a light desktop each one is exchanged for its light counterpart from this table.
LIGHT = False
TO_LIGHT = {
    "#1f2125": "#f3f4f6", "#dfdfdf": "#24272c", "#9ea2a8": "#5d636b", "#7f848b": "#737981",  # ground, text, dimmer text
    "#3a3324": "#fbf1d5", "#f0d79a": "#6b5210", "#33301f": "#fbf3d9", "#e6dcc0": "#4f4526", "#e9c46a": "#8a6400",  # notices
    "#292c31": "#ffffff", "#33373d": "#dcdfe4", "#26292e": "#ffffff", "#30343a": "#dcdfe4", "#3d4249": "#cfd3d9",  # sheets, buttons
    "#4f8fd0": "#2f7fd0", "#2a3340": "#e6f0fb", "#2f5f93": "#2f6fb5", "#3a71ab": "#3a7dc6", "#3f7fc0": "#2f7fd0",  # accent
    "#363a41": "#e6e8ec", "#a9adb5": "#555b63", "#213a2c": "#dcf3e3", "#7fd6a0": "#1c7a42", "#25354a": "#dbe9f9", "#8ab8ee": "#1f66b5",  # tags
    "#33294a": "#ebe4fb", "#b9a5f2": "#6a45c0",  # the badge of the developer options
    "#c9cdd3": "#3f444b", "#8a8f97": "#6a7078", "#6f737a": "#a0a5ac", "#7fb4ea": "#1f66b5", "#3a3e45": "#cdd1d7",
    "#17181b": "#ffffff", "#2c2f34": "#d9dce1", "#b9bdc3": "#3f444b",  # the log
    "#5a6069": "#9aa0a8", "#2b2e33": "#ffffff", "#c5c9cf": "#4a5058", "#4a4e56": "#c3c7cd",  # tick boxes, arrows, dots
}


def c(colour):
    """A colour written for the dark window, as it is on the desktop's colour scheme."""
    return TO_LIGHT.get(colour.lower(), colour) if LIGHT else colour


def themed(text):
    """A text with colours in it (a style sheet, rich text), each exchanged like c() does."""
    return re.sub(r"#[0-9a-fA-F]{6}\b", lambda m: c(m.group()), text) if LIGHT else text


def t(key):
    text = TEXT[key][1 if IT else 0]
    if CATALOGUE:
        def translated(one):
            return tuple(translated(each) for each in one) if isinstance(one, tuple) else CATALOGUE.get((key, one), one)
        text = translated(text)
    return themed(text) if isinstance(text, str) else text


STYLE = """
QWidget { background: #1f2125; color: #dfdfdf; font-size: 10.5pt; }
QLabel#h1 { font-size: 19pt; font-weight: 600; }
QLabel#h2 { font-size: 13pt; font-weight: 600; }
QLabel#dim { color: #9ea2a8; }
QLabel#small { color: #7f848b; font-size: 9pt; }
QLabel#warn { background: #3a3324; color: #f0d79a; border-radius: 10px; padding: 10px 14px; }
QFrame#card { background: #292c31; border: 1px solid #33373d; border-radius: 12px; }
QFrame#card[selected="true"] { border: 2px solid #4f8fd0; background: #2a3340; }
QFrame#card QLabel, QFrame#card QCheckBox { background: transparent; }
QFrame#card QLabel#iconstrip { background: #25272b; border-radius: 9px; padding: 7px 14px; }
QLabel#iconmore { background: #25272b; border-radius: 12px; padding: 4px 14px; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: #3d4249; border-radius: 4px; min-height: 30px; margin: 0 2px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; }
QScrollBar::handle:horizontal { background: #3d4249; border-radius: 4px; min-width: 30px; margin: 2px 0; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
QFrame#tile { background: #292c31; border: 1px solid #33373d; border-radius: 14px; }
QFrame#tile[selected="true"] { border: 2px solid #4f8fd0; background: #2a3340; }
QFrame#tile QLabel, QFrame#tile QCheckBox { background: transparent; }
QFrame#tile QLabel#tag { background: #363a41; color: #a9adb5; border-radius: 8px; padding: 1px 8px; font-size: 8pt; }
QFrame#tile QLabel#tagsys { background: #3a3324; color: #e9c46a; border-radius: 8px; padding: 1px 8px; font-size: 8pt; }
QFrame#tile QLabel#tagrec { background: #213a2c; color: #7fd6a0; border-radius: 9px; padding: 2px 9px; font-size: 8pt; font-weight: 600; }
QFrame#tile QLabel#tagnew { background: #25354a; color: #8ab8ee; border-radius: 8px; padding: 1px 8px; font-size: 8pt; }
QFrame#tile QLabel#tagdev, QPushButton#dev QLabel#tagdev { background: #33294a; color: #b9a5f2; border-radius: 8px; padding: 1px 8px; font-size: 8pt; font-weight: 600; }
QPushButton#dev { background: transparent; border: 1px solid transparent; border-radius: 9px; padding: 0; }
QPushButton#dev:hover { background: #26292e; }
QPushButton#dev:focus { border: 1px solid #4f8fd0; }
QPushButton#dev QLabel { background: transparent; }
QFrame#tile QLabel#third { color: #9ea2a8; font-size: 8.5pt; }
QLabel#facts { background: #33301f; color: #e6dcc0; border-radius: 12px; padding: 12px 14px; }
QLabel#lede { font-size: 12.5pt; color: #c9cdd3; }
QFrame#point { background: #26292e; border: 1px solid #30343a; border-radius: 12px; }
QFrame#point QLabel { background: transparent; }
QLabel#pointt { font-weight: 600; }
QLabel#stepoff { background: #292c31; color: #8a8f97; border-radius: 12px; padding: 0 11px; font-size: 9pt; }
QLabel#stepon { background: #2f5f93; color: white; border-radius: 12px; padding: 0 11px; font-size: 9pt; font-weight: 600; }
QPushButton { background: #33373d; border: 0; border-radius: 9px; padding: 8px 20px; }
QPushButton:hover { background: #3d4249; }
QPushButton:disabled { color: #6f737a; background: #292c31; }
QPushButton#primary { background: #2f5f93; color: white; font-weight: 600; }
QPushButton#primary:hover { background: #3a71ab; }
QPushButton#primary:disabled { background: #292c31; color: #6f737a; }
QPushButton#link { background: transparent; color: #7fb4ea; padding: 4px 6px; }
QCheckBox { spacing: 10px; background: transparent; }
QPushButton#step { padding: 0; min-width: 30px; max-width: 30px; min-height: 30px; max-height: 30px; border-radius: 8px; font-size: 13pt; }
QSpinBox { background: #292c31; border: 1px solid #3a3e45; border-radius: 8px; padding: 5px 6px; }
QComboBox { background: #33373d; border: 0; border-radius: 8px; padding: 6px 12px; min-width: 150px; }
QComboBox::drop-down { border: 0; width: 26px; }
QComboBox::down-arrow { image: none; }
QComboBox QAbstractItemView { background: #292c31; selection-background-color: #2f5f93; }
QProgressBar { background: #292c31; border: 0; border-radius: 4px; height: 8px; }
QProgressBar::chunk { background: #4f8fd0; border-radius: 4px; }
QPlainTextEdit { background: #17181b; border: 1px solid #2c2f34; border-radius: 10px; font-family: monospace; font-size: 9pt; color: #b9bdc3; }
"""


class Preview(QWidget):
    """A small drawing of the Dolphin NG window in one of the four looks."""

    def __init__(self, look):
        super().__init__()
        self.look = look
        self.setFixedSize(156, 97)
        self.setAttribute(Qt.WidgetAttribute.WA_TranslucentBackground)

    def paintEvent(self, _):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.scale(self.width() / 190, self.height() / 118)   # drawn on a 190x118 sheet
        r = QRectF(0, 0, 190, 118).adjusted(1, 1, -1, -1)
        aurora = self.look == "aurora"
        path = QPainterPath()
        path.addRoundedRect(r, 9, 9)
        p.setClipPath(path)
        if self.look == "glass":
            g = QLinearGradient(r.topLeft(), r.bottomRight())
            g.setColorAt(0, QColor("#3b5f86"))
            g.setColorAt(1, QColor("#b56a3a"))
            p.fillRect(r, g)
            p.fillRect(r, QColor(30, 32, 36, 205))
        elif aurora:
            g = QLinearGradient(r.topLeft(), r.bottomRight())
            g.setColorAt(0, QColor("#3b5f86"))
            g.setColorAt(1, QColor("#b56a3a"))
            p.fillRect(r, g)
            p.fillRect(r, QColor(22, 24, 30, 190))
            for cx, cy, rad, col in ((0.12, 0.05, 110, QColor(79, 147, 217, 120)), (0.95, 1.0, 100, QColor(170, 110, 220, 95))):
                glow = QRadialGradient(r.left() + r.width() * cx, r.top() + r.height() * cy, rad)
                glow.setColorAt(0, col); end = QColor(col); end.setAlpha(0); glow.setColorAt(1, end)
                p.fillRect(r, glow)
        else:
            p.fillRect(r, QColor("#25272b"))
        if not aurora:
            p.fillRect(QRectF(r.left(), r.top(), r.width(), 16), QColor(0, 0, 0, 60))
        for i, c in enumerate(("#e0705b", "#6b6f76", "#6b6f76")):
            p.setBrush(QColor(c)); p.setPen(Qt.PenStyle.NoPen)
            p.drawEllipse(QRectF(r.right() - 14 - i * 12, r.top() + 4, 8, 8))
        side = QRectF(r.left() + 6, r.top() + 22, 48, r.height() - 28)
        if self.look == "glass":
            g = QLinearGradient(side.topLeft(), side.bottomLeft())
            g.setColorAt(0, QColor(190, 100, 100, 190))
            g.setColorAt(1, QColor(90, 70, 120, 190))
            p.setBrush(g); p.setPen(QPen(QColor(255, 255, 255, 60), 1))
            p.drawRoundedRect(side, 7, 7)
        elif aurora:
            p.setBrush(QColor(255, 255, 255, 20)); p.setPen(QPen(QColor(255, 255, 255, 34), 1))
            p.drawRoundedRect(side, 8, 8)
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(79, 147, 217, 150))
            p.drawRoundedRect(QRectF(side.left() + 3, side.top() + 17, side.width() - 6, 12), 5, 5)
        else:
            p.setBrush(QColor(255, 255, 255, 10 if self.look == "classic" else 16)); p.setPen(Qt.PenStyle.NoPen)
            p.drawRoundedRect(side, 0 if self.look == "classic" else 7, 0 if self.look == "classic" else 7)
        p.setPen(Qt.PenStyle.NoPen)
        for i in range(5):
            p.setBrush(QColor(255, 255, 255, 70))
            p.drawRoundedRect(QRectF(side.left() + 6, side.top() + 8 + i * 13, 30 - (i % 2) * 8, 4), 2, 2)
        x0 = side.right() + 8
        w = r.right() - 6 - x0
        if self.look == "classic":
            for i in range(7):
                p.setBrush(QColor(255, 255, 255, 14 if i % 2 else 0))
                p.drawRect(QRectF(x0, r.top() + 24 + i * 12, w, 12))
                p.setBrush(QColor("#4f93d9" if i < 2 else "#8f99a6")); p.drawRoundedRect(QRectF(x0 + 4, r.top() + 27 + i * 12, 6, 6), 1, 1)
                p.setBrush(QColor(255, 255, 255, 80)); p.drawRoundedRect(QRectF(x0 + 15, r.top() + 28 + i * 12, 40 + (i * 7) % 22, 3), 1, 1)
                p.setBrush(QColor(255, 255, 255, 40)); p.drawRoundedRect(QRectF(x0 + w - 26, r.top() + 28 + i * 12, 20, 3), 1, 1)
        else:
            colours = ("#4f93d9", "#5b7bb0", "#c0894b", "#5e9c6a", "#a66b9c", "#c9a24d")
            cw, ch = (w - 6) / 2, 26
            for i in range(6):
                cx, cy = x0 + (i % 2) * (cw + 6), r.top() + 24 + (i // 2) * (ch + 5)
                card = QRectF(cx, cy, cw, ch)
                p.setBrush(QColor(255, 255, 255, 20) if aurora else QColor(0, 0, 0, 70)); p.drawRoundedRect(card, 5, 5)
                if self.look == "glass":
                    g = QLinearGradient(card.topLeft(), card.topRight())
                    c = QColor(colours[i]); c.setAlpha(90); g.setColorAt(0, c); c2 = QColor(colours[i]); c2.setAlpha(0); g.setColorAt(0.8, c2)
                    p.setBrush(g); p.drawRoundedRect(card, 5, 5)
                else:
                    p.setBrush(QColor(colours[i])); p.drawRoundedRect(QRectF(cx + 5, cy + 7, 10, 10), 2, 2)
                tx = cx + (6 if self.look == "glass" else 20)
                p.setBrush(QColor(255, 255, 255, 90)); p.drawRoundedRect(QRectF(tx, cy + 7, cw - (tx - cx) - 10, 3), 1, 1)
                p.setBrush(QColor(255, 255, 255, 45)); p.drawRoundedRect(QRectF(tx, cy + 14, cw - (tx - cx) - 22, 3), 1, 1)
        p.setClipping(False)
        p.setBrush(Qt.BrushStyle.NoBrush); p.setPen(QPen(QColor(255, 255, 255, 40), 1)); p.drawRoundedRect(r, 9, 9)


class Check(QCheckBox):
    """A check box that draws itself: a rounded box with a tick, the same under every widget style."""

    def paintEvent(self, _):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        side = 20
        box = QRectF(1, (self.height() - side) / 2, side, side)
        on = self.isChecked()
        p.setPen(Qt.PenStyle.NoPen if on else QPen(QColor(c("#5a6069")), 1.4))
        p.setBrush(QColor(c("#3f7fc0")) if on else QColor(c("#2b2e33")))
        p.drawRoundedRect(box, 6, 6)
        if on:
            tick = QPainterPath()
            tick.moveTo(box.left() + 5, box.center().y() + 0.5)
            tick.lineTo(box.left() + 8.6, box.bottom() - 5.6)
            tick.lineTo(box.right() - 4.6, box.top() + 6)
            pen = QPen(QColor("white"), 2.1)
            pen.setCapStyle(Qt.PenCapStyle.RoundCap); pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
            p.setPen(pen); p.setBrush(Qt.BrushStyle.NoBrush); p.drawPath(tick)
        p.setPen(QColor(c("#dfdfdf")) if self.isEnabled() else QColor(c("#6f737a")))
        p.setFont(self.font())
        p.drawText(QRectF(side + 11, 0, self.width() - side - 11, self.height()), int(Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft), self.text())
        if self.hasFocus():
            p.setPen(QPen(QColor(c("#4f8fd0")), 1.2)); p.setBrush(Qt.BrushStyle.NoBrush); p.drawRoundedRect(box.adjusted(-1.5, -1.5, 1.5, 1.5), 7, 7)

    def sizeHint(self):
        fm = self.fontMetrics()
        return QSize(fm.horizontalAdvance(self.text()) + 36, max(24, fm.height() + 6))

    minimumSizeHint = sizeHint

    def hitButton(self, pos):
        return self.rect().contains(pos)


class Combo(QComboBox):
    """A combo box with a chevron drawn by hand (the style sheet cannot draw one without an image file)."""

    def paintEvent(self, e):
        super().paintEvent(e)
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        pen = QPen(QColor(c("#c5c9cf")), 1.8)
        pen.setCapStyle(Qt.PenCapStyle.RoundCap); pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
        p.setPen(pen)
        cx, cy = self.width() - 16, self.height() / 2
        path = QPainterPath(); path.moveTo(cx - 4.5, cy - 2); path.lineTo(cx, cy + 2.5); path.lineTo(cx + 4.5, cy - 2)
        p.drawPath(path)


# A small drawing for each part, made of plain shapes on a 160 x 90 sheet: what the part is, at a glance. Shapes, not
# screenshots: they stay readable at this size and do not age with the interface.
#   ("r", x, y, w, h, radius, colour[, opacity])   a rounded rectangle
#   ("c", cx, cy, r, colour)                       a disc
#   ("o", cx, cy, r, colour, width)                a ring
#   ("p", ((x, y), ...), colour, width)            a line through points
def version_of(library):
    """An installed library's version, from its file name (libPlasma.so.6.x.y); "" when it is not found."""
    for path in glob.glob("/usr/lib*/%s.so.[0-9]" % library) + glob.glob("/usr/lib/*/%s.so.[0-9]" % library):
        name = os.path.basename(os.path.realpath(path))
        if name.startswith(library + ".so."):
            return name[len(library + ".so."):]
    return ""


def older_than(have, wanted):
    try:
        return bool(have) and tuple(int(n) for n in have.split(".")[:2]) < wanted
    except ValueError:
        return False


def not_here():
    """The parts this computer cannot have, by what its versions say, and the words for it: the installer would leave
    them out (the same numbers are in install-desktop.sh, CANNOT); said here, on the tile, not only in the log."""
    no = {}
    plasma, frameworks, qt = version_of("libPlasma"), version_of("libKF6CoreAddons"), version_of("libQt6Core")

    def needs(parts, *lowest):
        for name, have, version in lowest:
            if older_than(have, version):
                for part in parts:
                    no.setdefault(part, t("too_old") % ("%s %d.%d" % ((name,) + version), have))

    needs(("kwin",), ("Plasma", plasma, (6, 8)))
    needs(("settings",), ("Plasma", plasma, (6, 8)), ("Qt", qt, (6, 11)), ("KDE Frameworks", frameworks, (6, 30)))
    needs(("menu",), ("KDE Frameworks", frameworks, (6, 33)))
    needs(("notify",), ("Plasma", plasma, (6, 8)), ("Qt", qt, (6, 10)), ("KDE Frameworks", frameworks, (6, 30)))
    # (NEED_QT and NEED_KF there: every part that is built, which is all but the icons)
    needs([part for part in (*ART, "qt") if part != "icons"], ("Qt", qt, (6, 10)), ("KDE Frameworks", frameworks, (6, 23)))
    if os.path.exists("/run/ostree-booted"):
        no["qt"] = t("qt_no_image")
    elif older_than(qt, (6, 10)) or not older_than(qt, (6, 13)):
        no["qt"] = t("qt_no") % (qt or "?")
    return no


INK = {"ground": "#232838", "S": "#323849", "L": "#56607a", "F": "#414960", "a": "#8ab8ee", "b": "#e08aa8", "c": "#a996f0", "d": "#7fd3a0", "e": "#e6b25c"}
INK_LIGHT = {"ground": "#e9edf6", "S": "#ffffff", "L": "#9aa5bd", "F": "#cdd5e4", "a": "#4a90e0", "b": "#d9608a", "c": "#8a70e0", "d": "#3fae6e", "e": "#d9982e"}


def ink(name):
    return (INK_LIGHT if LIGHT else INK)[name]

ART = {
    "dolphin": [("r", 14, 12, 132, 66, 7, "S"), ("r", 14, 12, 34, 66, 7, "F")] + [("r", 20, 22 + i * 11, 22, 5, 2.5, "L") for i in range(4)]
    + [("r", 56 + i * 29, 22, 24, 22, 4, "abc"[i]) for i in range(3)] + [("r", 56 + i * 29, 47, 24, 4, 2, "L") for i in range(3)]
    + [("r", 56 + i * 29, 56, 24, 14, 4, "F") for i in range(3)],
    "breeze": [("r", 22, 14, 116, 62, 10, "S"), ("c", 126, 24, 3.5, "b"), ("c", 115, 24, 3.5, "L"), ("r", 32, 20, 40, 7, 3.5, "F"),
               ("r", 32, 38, 26, 12, 6, "a"), ("c", 52, 44, 4.5, "S"), ("r", 66, 42, 60, 4, 2, "F"), ("r", 66, 42, 34, 4, 2, "a"), ("c", 100, 44, 5, "a"),
               ("r", 32, 58, 38, 11, 5.5, "a"), ("r", 76, 58, 38, 11, 5.5, "F")],
    "icons": [("p", ((26, 34), (26, 57), (31, 62), (58, 62), (63, 57), (63, 39), (58, 34), (45, 34), (40, 29), (31, 29), (26, 34)), "a", 3),
              ("p", ((77, 29), (93, 29), (102, 38), (102, 62), (77, 62), (77, 29)), "c", 3), ("p", ((93, 29), (93, 38), (102, 38)), "c", 3),
              ("o", 124, 46, 13, "b", 3), ("p", ((124, 39), (124, 47), (129, 50)), "b", 3)],
    "dialog": [("r", 18, 10, 124, 70, 8, "S"), ("r", 18, 10, 30, 70, 8, "F")] + [("r", 54, 18 + i * 13, 82, 10, 4, "a" if i == 1 else "F") for i in range(3)]
    + [("r", 54, 60, 50, 9, 4, "F"), ("r", 108, 60, 28, 9, 4.5, "a")],
    "recent": [("c", 34, 45, 17, "S"), ("o", 34, 45, 17, "a", 3), ("p", ((34, 35), (34, 46), (41, 50)), "a", 3), ("p", ((66, 20), (66, 72)), "L", 2),
               ("c", 66, 26, 4.5, "d"), ("r", 76, 22, 62, 8, 4, "S"), ("c", 66, 44, 4.5, "a"), ("r", 76, 40, 46, 8, 4, "S"), ("c", 66, 62, 4.5, "e"), ("r", 76, 58, 70, 8, 4, "S")],
    "kwin": [("r", 22, 12, 116, 66, 10, "S"), ("c", 32, 21, 3.5, "a"), ("r", 40, 18, 34, 6, 3, "L"), ("r", 30, 30, 26, 42, 6, "F")]
    + [("r", 62, 30 + i * 11, 68 if i else 44, 8, 4, "F") for i in range(4)],
    "settings": [("r", 22, 12, 116, 66, 10, "S"), ("r", 28, 18, 34, 54, 6, "F")]
    + [("r", 32, 23 + i * 12, 7, 7, 2, "abcd"[i]) for i in range(4)] + [("r", 42, 24 + i * 12, 16, 5, 2.5, "L") for i in range(4)]
    + [("r", 68, 18, 64, 24, 6, "F"), ("r", 68, 46, 31, 26, 6, "F"), ("r", 101, 46, 31, 26, 6, "F"), ("c", 78, 30, 4, "a")],
    "monitor": [("r", 22, 12, 116, 66, 10, "S"), ("p", ((30, 42), (42, 38), (52, 41), (62, 25), (72, 33), (84, 30), (94, 36), (106, 22), (118, 28), (130, 26)), "a", 3)]
    + [("c", 34, 53 + i * 9, 3, "bcd"[i]) for i in range(3)] + [("r", 42, 51 + i * 9, 30, 4, 2, "L") for i in range(3)]
    + [("r", 80, 51 + i * 9, 50, 4, 2, "F") for i in range(3)] + [("r", 80, 51 + i * 9, w, 4, 2, "bcd"[i]) for i, w in enumerate((38, 22, 10))],
    "menu": [("r", 14, 74, 132, 8, 4, "S"), ("r", 17, 75.5, 9, 5, 2, "a"), ("r", 17, 8, 92, 62, 8, "S"), ("r", 23, 14, 80, 8, 4, "F"), ("r", 23, 28, 20, 5, 2.5, "a")]
    + [("r", 23, 37 + i * 9, 17, 5, 2.5, "L") for i in range(3)] + [("r", 50 + i * 14, 28, 10, 10, 3, "abcd"[i]) for i in range(4)]
    + [("r", 50, 44 + i * 9, 52, 5, 2.5, "F") for i in range(3)],
    "notify": [("r", 14, 74, 132, 8, 4, "S"), ("c", 137, 78, 2.5, "a"), ("r", 88, 8, 58, 62, 8, "S"), ("r", 94, 13, 46, 13, 4, "F"), ("r", 98, 17, 24, 5, 2.5, "a"),
               ("p", ((98, 34), (98, 64)), "L", 1.5)]
    + [("c", 98, 35 + i * 14, 3, "bde"[i]) for i in range(3)] + [("r", 105, 32 + i * 14, w, 4, 2, "L") for i, w in enumerate((32, 24, 29))]
    + [("r", 105, 38 + i * 14, 20, 3, 1.5, "F") for i in range(2)]
    + [("p", ((38, 50), (42, 46), (42, 34), (46, 26), (52, 23), (58, 26), (62, 34), (62, 46), (66, 50), (38, 50)), "a", 3), ("p", ((48, 56), (52, 58), (56, 56)), "a", 3)],
    "fsevents": [("r", 16, 30, 26, 22, 5, "F"), ("r", 118, 30, 26, 22, 5, "F"), ("r", 67, 58, 26, 20, 5, "F"),
                 ("p", ((10, 44), (40, 44), (48, 26), (60, 62), (70, 38), (78, 50), (100, 50), (108, 40), (118, 50), (150, 50)), "e", 3), ("c", 136, 20, 6, "b"), ("o", 136, 20, 10, "b", 1.5)],
    "effects": [("c", 52, 40, 22, "b"), ("r", 84, 20, 42, 42, 6, "a"), ("r", 40, 34, 84, 44, 14, "S", 0.78), ("r", 52, 46, 40, 6, 3, "L"), ("r", 52, 58, 60, 6, 3, "F")],
    "transcribe": [("r", 20 + i * 8, 45 - h / 2, 4, h, 2, "c") for i, h in enumerate((8, 18, 30, 14, 24, 10, 20))]
    + [("p", ((80, 45), (90, 45)), "L", 2.5), ("p", ((86, 41), (90, 45), (86, 49)), "L", 2.5), ("r", 98, 26, 46, 38, 6, "S")]
    + [("r", 104, 33 + i * 9, w, 4, 2, "L") for i, w in enumerate((34, 26, 30))],
}


class Art(QWidget):
    """The drawing of a part, at the top of its tile; dimmed while the part is off."""

    def __init__(self, key):
        super().__init__()
        self.shapes = ART.get(key, [])
        self.on = True
        self.setFixedHeight(76)

    def set_on(self, on):
        self.on = bool(on)
        self.update()

    def paintEvent(self, _):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        # (the tile's round corners at the top; square where the text begins)
        clip = QPainterPath()
        clip.addRoundedRect(QRectF(1, 1, self.width() - 2, self.height() + 14), 13, 13)
        p.setClipPath(clip)
        p.fillRect(self.rect(), QColor(ink("ground")))
        scale = min(self.width() / 160, self.height() / 90)
        p.translate((self.width() - 160 * scale) / 2, (self.height() - 90 * scale) / 2)
        p.scale(scale, scale)
        p.setOpacity(1.0 if self.on else 0.38)
        for shape in self.shapes:
            kind = shape[0]
            if kind == "r":
                _, x, y, w, h, radius, colour, *rest = shape
                p.save()
                if rest:
                    p.setOpacity(p.opacity() * rest[0])
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(ink(colour))); p.drawRoundedRect(QRectF(x, y, w, h), radius, radius)
                p.restore()
            elif kind == "c":
                _, cx, cy, r, colour = shape
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(ink(colour))); p.drawEllipse(QPointF(cx, cy), r, r)
            else:
                pen = QPen(QColor(ink(shape[-2])), shape[-1])
                pen.setCapStyle(Qt.PenCapStyle.RoundCap); pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
                p.setPen(pen); p.setBrush(Qt.BrushStyle.NoBrush)
                if kind == "o":
                    p.drawEllipse(QPointF(shape[1], shape[2]), shape[3], shape[3])
                else:
                    path = QPainterPath()
                    points = shape[1]
                    path.moveTo(*points[0])
                    for point in points[1:]:
                        path.lineTo(*point)
                    p.drawPath(path)


class Shot(QWidget):
    """A picture that fills the room it is given: scaled to it with its proportions, sharp on a dense screen, with
    round corners and a faint edge."""

    def __init__(self, path):
        super().__init__()
        self.picture = QPixmap(path)
        self.setMinimumHeight(260)

    def paintEvent(self, _):
        if self.picture.isNull():
            return
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing); p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        scale = min(self.width() / self.picture.width(), self.height() / self.picture.height())
        w, h = self.picture.width() * scale, self.picture.height() * scale
        frame = QRectF((self.width() - w) / 2, (self.height() - h) / 2, w, h)
        # (scaled once to the pixels of the screen: drawn smaller by the painter it came out soft)
        ratio = self.devicePixelRatioF()
        scaled = self.picture.scaled(QSize(max(1, round(w * ratio)), max(1, round(h * ratio))), Qt.AspectRatioMode.IgnoreAspectRatio, Qt.TransformationMode.SmoothTransformation)
        clip = QPainterPath(); clip.addRoundedRect(frame, 14, 14)
        p.setClipPath(clip)
        p.drawPixmap(frame, scaled, QRectF(scaled.rect()))
        p.setClipping(False)
        p.setPen(QPen(QColor(0, 0, 0, 40) if LIGHT else QColor(255, 255, 255, 38), 1)); p.setBrush(Qt.BrushStyle.NoBrush)
        p.drawRoundedRect(frame.adjusted(0.5, 0.5, -0.5, -0.5), 14, 14)


class Gallery(QWidget):
    """Pictures of what gets installed, one at a time: they follow one another every few seconds, fading; a click on
    the left or right half, the arrows drawn there, the dots or the wheel move by hand. Each has a line under it."""

    def __init__(self, pictures):
        super().__init__()
        self.items = [(QPixmap(path), text) for path, text in pictures]
        self.items = [(pix, text) for pix, text in self.items if not pix.isNull()]
        self.at = 0
        self.before = None  # the picture being left, while it fades
        self.fade = 1.0
        self.hover = 0  # -1 the left half, 1 the right half
        self.scaled = {}  # (index, width, height) -> the picture at the screen's pixels
        self.setMinimumHeight(300)
        self.setMouseTracking(True)
        self.turn = QTimer(self); self.turn.setInterval(5000); self.turn.timeout.connect(lambda: self.go(1))
        self.step = QTimer(self); self.step.setInterval(16); self.step.timeout.connect(self.fading)
        if len(self.items) > 1:
            self.turn.start()

    def go(self, by, to=None):
        if len(self.items) < 2:
            return
        self.before = self.at
        self.at = to if to is not None else (self.at + by) % len(self.items)
        if self.at == self.before:
            self.before = None
            return
        self.fade = 0.0
        self.step.start()
        self.turn.start()  # (a full turn of its own for the picture just chosen)

    def fading(self):
        self.fade = min(1.0, self.fade + 0.07)
        if self.fade >= 1.0:
            self.step.stop(); self.before = None
        self.update()

    def frame(self, pix):
        room = QRectF(0, 0, self.width(), self.height() - 46)
        scale = min(room.width() / pix.width(), room.height() / pix.height())
        w, h = pix.width() * scale, pix.height() * scale
        return QRectF((room.width() - w) / 2, (room.height() - h) / 2, w, h)

    def picture(self, index, frame):
        ratio = self.devicePixelRatioF()
        size = QSize(max(1, round(frame.width() * ratio)), max(1, round(frame.height() * ratio)))
        key = (index, size.width(), size.height())
        if key not in self.scaled:
            if len(self.scaled) > 12:
                self.scaled.clear()
            self.scaled[key] = self.items[index][0].scaled(size, Qt.AspectRatioMode.IgnoreAspectRatio, Qt.TransformationMode.SmoothTransformation)
        return self.scaled[key]

    def paintEvent(self, _):
        if not self.items:
            return
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing); p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        frame = self.frame(self.items[self.at][0])
        for index, alpha in ((self.before, 1.0 - self.fade), (self.at, self.fade if self.before is not None else 1.0)):
            if index is None:
                continue
            box = self.frame(self.items[index][0])
            clip = QPainterPath(); clip.addRoundedRect(box, 14, 14)
            p.save(); p.setOpacity(alpha); p.setClipPath(clip)
            scaled = self.picture(index, box)
            p.drawPixmap(box, scaled, QRectF(scaled.rect()))
            p.restore()
        p.setPen(QPen(QColor(0, 0, 0, 40) if LIGHT else QColor(255, 255, 255, 38), 1)); p.setBrush(Qt.BrushStyle.NoBrush)
        p.drawRoundedRect(frame.adjusted(0.5, 0.5, -0.5, -0.5), 14, 14)
        # the arrow of the half the pointer is on
        if self.hover and len(self.items) > 1:
            cx = frame.left() + 30 if self.hover < 0 else frame.right() - 30
            cy = frame.center().y()
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(0, 0, 0, 120)); p.drawEllipse(QPointF(cx, cy), 19, 19)
            pen = QPen(QColor("white"), 2.4); pen.setCapStyle(Qt.PenCapStyle.RoundCap); pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
            p.setPen(pen)
            d = -1 if self.hover < 0 else 1
            arrow = QPainterPath(); arrow.moveTo(cx - 3 * d, cy - 7); arrow.lineTo(cx + 4 * d, cy); arrow.lineTo(cx - 3 * d, cy + 7)
            p.drawPath(arrow)
        # under the picture: what it shows, and where one is among them
        p.setPen(QColor(c("#c9cdd3"))); p.setFont(self.font())
        p.drawText(QRectF(0, self.height() - 44, self.width(), 22), int(Qt.AlignmentFlag.AlignCenter), self.items[self.at][1])
        n = len(self.items)
        x = self.width() / 2 - (n - 1) * 9
        for i in range(n):
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(c("#4f8fd0")) if i == self.at else QColor(c("#4a4e56")))
            p.drawEllipse(QPointF(x + i * 18, self.height() - 10), 4 if i == self.at else 3, 4 if i == self.at else 3)

    def mouseMoveEvent(self, e):
        hover = -1 if e.position().x() < self.width() / 2 else 1
        if e.position().y() > self.height() - 46:
            hover = 0
        if hover != self.hover:
            self.hover = hover; self.update()

    def leaveEvent(self, _):
        self.hover = 0; self.update()

    def mousePressEvent(self, e):
        if e.position().y() > self.height() - 22 and self.items:  # a dot
            n = len(self.items)
            first = self.width() / 2 - (n - 1) * 9
            index = round((e.position().x() - first) / 18)
            if 0 <= index < n:
                self.go(0, index)
            return
        self.go(-1 if e.position().x() < self.width() / 2 else 1)

    def wheelEvent(self, e):
        self.go(-1 if e.angleDelta().y() > 0 else 1)


class Tile(QFrame):
    """A part to install: its drawing, a box to tick with its name, a line about it, what kind of thing it is."""

    def __init__(self, key, tags, third=None):
        super().__init__()
        self.setObjectName("tile")
        self.setProperty("selected", False)
        self.key = key
        outer = QVBoxLayout(self); outer.setContentsMargins(0, 0, 0, 0); outer.setSpacing(0)
        self.art = Art(key)
        outer.addWidget(self.art)
        body = QVBoxLayout(); body.setContentsMargins(12, 9, 12, 12); body.setSpacing(3)
        self.box = Check(t(key)); f = self.box.font(); f.setBold(True); self.box.setFont(f)
        self.box.setMinimumHeight(26)
        body.addWidget(self.box)
        self.text = label(t(key + "_d"), "dim"); self.text.setContentsMargins(31, 0, 0, 0)
        # (a wrapped label asks for one line: given the room of two, or the tile cuts its second)
        self.text.setAlignment(Qt.AlignmentFlag.AlignTop | Qt.AlignmentFlag.AlignLeft)
        self.text.setMinimumHeight(2 * self.text.fontMetrics().lineSpacing() + 2)
        body.addWidget(self.text)
        row = QHBoxLayout(); row.setContentsMargins(31, 3, 0, 0); row.setSpacing(5)
        self.badge = None
        for name, kind in tags:
            if kind == "tagrec":  # ("recommended" is not a kind of thing like the others: it sits on the drawing, top right)
                self.badge = label(t(name), kind, False); self.badge.setParent(self); self.badge.adjustSize()
                continue
            row.addWidget(label(t(name), kind, False))
        row.addStretch()
        body.addLayout(row)
        if third:
            # (somebody else's project: said in so many words, with where it lives)
            note = label(t(third), "third"); note.setContentsMargins(31, 4, 0, 0)
            note.setTextFormat(Qt.TextFormat.RichText); note.setOpenExternalLinks(True)
            note.setAlignment(Qt.AlignmentFlag.AlignTop | Qt.AlignmentFlag.AlignLeft)
            note.setMinimumHeight(4 * note.fontMetrics().lineSpacing() + 2)
            body.addWidget(note)
        body.addStretch(1)
        outer.addLayout(body, 1)
        self.box.toggled.connect(self.follow)

    def resizeEvent(self, e):
        super().resizeEvent(e)
        if self.badge:
            self.badge.adjustSize()
            self.badge.move(self.width() - self.badge.width() - 10, 10); self.badge.raise_()

    def follow(self, on=None):
        on = self.box.isChecked() and self.box.isEnabled()
        self.setProperty("selected", on)
        self.style().unpolish(self); self.style().polish(self)
        self.art.set_on(on)

    def mousePressEvent(self, e):
        if self.box.isEnabled():
            self.box.toggle()


class DevHeader(QPushButton):
    """The line that opens and closes the developer options: an arrow, the name of the group, its badge."""

    def __init__(self):
        super().__init__()
        self.setObjectName("dev")
        self.setCheckable(True)
        self.setAccessibleName(t("dev"))
        self.setFixedHeight(36)
        row = QHBoxLayout(self); row.setContentsMargins(31, 0, 12, 0); row.setSpacing(8)
        for one in (label(t("dev"), "pointt", False), label(t("tag_dev"), "tagdev", False)):
            one.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
            row.addWidget(one, 0, Qt.AlignmentFlag.AlignVCenter)
        self.setMinimumWidth(row.sizeHint().width())

    def paintEvent(self, e):
        super().paintEvent(e)
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        pen = QPen(QColor(c("#c5c9cf")), 1.8)
        pen.setCapStyle(Qt.PenCapStyle.RoundCap); pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
        p.setPen(pen)
        p.translate(16, self.height() / 2)
        p.rotate(90 if self.isChecked() else 0)
        path = QPainterPath(); path.moveTo(-2.5, -4.5); path.lineTo(2, 0); path.lineTo(-2.5, 4.5)
        p.drawPath(path)


class DevRow(QFrame):
    """A developer option: a box to tick, its badge, a line about it. Plainer than a tile: nobody has to look at it."""

    def __init__(self, key, text, tags):
        super().__init__()
        self.setObjectName("tile")
        self.setProperty("selected", False)
        body = QVBoxLayout(self); body.setContentsMargins(12, 9, 12, 12); body.setSpacing(3)
        head = QHBoxLayout(); head.setSpacing(6)
        self.box = Check(t(key)); f = self.box.font(); f.setBold(True); self.box.setFont(f)
        self.box.setMinimumHeight(26)
        head.addWidget(self.box)
        for name, kind in (("tag_dev", "tagdev"),) + tags:
            head.addWidget(label(t(name), kind, False), 0, Qt.AlignmentFlag.AlignVCenter)
        head.addStretch()
        body.addLayout(head)
        self.text = label(text, "dim"); self.text.setContentsMargins(31, 0, 0, 0)
        body.addWidget(self.text)
        self.box.toggled.connect(self.follow)

    def follow(self, on=None):
        self.setProperty("selected", self.box.isChecked() and self.box.isEnabled())
        self.style().unpolish(self); self.style().polish(self)

    def mousePressEvent(self, e):
        if self.box.isEnabled():
            self.box.toggle()


class Card(QFrame):
    clicked = Signal()

    def __init__(self):
        super().__init__()
        self.setObjectName("card")
        self.setProperty("selected", False)

    def select(self, on):
        self.setProperty("selected", bool(on))
        self.style().unpolish(self); self.style().polish(self)

    def mousePressEvent(self, e):
        self.clicked.emit()


def label(text, name=None, wrap=True):
    lab = QLabel(text)
    lab.setWordWrap(wrap)
    if name:
        lab.setObjectName(name)
    return lab


# What each part leaves on the disk (the keys of install-desktop.sh --only), in the home folder unless it is a whole path:
# the launchers and the links too, which stay when a part's own folder was deleted by hand, and which --uninstall removes
ON_DISK = (
    ("dolphin", (".local/dolphin-ng",)),
    ("breeze", (".local/breeze-ng",)),
    ("icons", tuple(".local/share/icons/" + name for name in ("NeoLine", "NeoLine-White", "NeoLine-Yellow", "NeoLine-Accent-Light", "NeoLine-Accent-Dark",
                                                              "Aurora-Filo", "Aurora-Vetro", "Aurora-Gemma", "Aurora-Pieno", "Aurora-Velo"))),
    ("dialog", (".local/dialog-ng",)),
    ("recent", (".local/ng-recent",)),
    ("kwin", (".local/kwin-ng", ".local/ng-launch")),
    ("settings", (".local/settings-ng", ".local/share/applications/org.ng.settings.desktop")),
    ("monitor", (".local/system-monitor-ng",)),
    ("menu", (".local/menu-ng", ".config/plasma-workspace/env/menu-ng.sh")),
    ("notify", (".local/notify-ng", ".config/plasma-workspace/env/notify-ng.sh")),
    ("qt", (".local/qt-ng/qt-ng",)),
    ("fsevents", ("/usr/local/libexec/ng-fseventsd", "/etc/systemd/system/ng-fsevents.service")),
    ("transcribe", (".local/share/ng-transcribe", ".local/src/whisper.cpp")),
)


def left_behind(part):
    """What a part leaves that is ours only if it leads into the part's own folder (the same tests as --uninstall)."""
    home = os.path.expanduser("~")
    if part == "settings":
        # (links to a folder that may be gone: they are read, not followed)
        units = os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.join(home, ".config"), "systemd", "user")
        links = [os.path.join(units, "ng-settings-history.service")] + glob.glob(os.path.join(glob.escape(units), "*.wants", "ng-settings-history.service"))
        own = tuple(os.path.join(one, ".local/settings-ng/") for one in (home, os.path.realpath(home)))
        return os.path.islink(os.path.join(home, ".local/share/ng-settings")) or any(os.path.islink(link) and os.readlink(link).startswith(own) for link in links)
    if part == "monitor":
        try:
            with open(os.path.join(home, ".local/share/applications/org.ng.systemmonitor.desktop"), encoding="utf-8", errors="replace") as launcher:
                return ".local/system-monitor-ng/bin/ng-system-monitor" in launcher.read()
        except OSError:
            return False
    return False


def installed_parts():
    home = os.path.expanduser("~")
    return [part for part, paths in ON_DISK if any(os.path.lexists(os.path.join(home, path)) for path in paths) or left_behind(part)]


def corrected_qt():
    """The corrected Qt on this computer: "" (none), "yes" (built for the installed Qt), "off" (the same, but switched
    off, by itself or by hand), "stale" (built for another Qt) or "unknown"."""
    tool = os.path.expanduser("~/.local/qt-ng/qt-ng")
    if not os.access(tool, os.X_OK):
        return ""
    try:
        said = subprocess.run([tool, "status"], capture_output=True, text=True, timeout=5, check=True).stdout.splitlines()
    except (OSError, subprocess.SubprocessError, UnicodeDecodeError):
        return "unknown"
    if any(line.startswith("built:    for another Qt") for line in said):
        return "stale"
    if "built:    yes, for the installed Qt" in said:
        for state, starts in (("off", ("session:  off", "session:  switched off")), ("yes", ("session:  on",))):
            if any(line.startswith(starts) for line in said):
                return state
    return "unknown"


def corrected_qt_running():
    """The desktop that is running has it loaded: what is switched off meanwhile it keeps until the next login."""
    for comm in glob.glob("/proc/[0-9]*/comm"):
        try:
            with open(comm, encoding="utf-8", errors="replace") as name:
                if name.read().strip() != "plasmashell" or os.stat(comm).st_uid != os.getuid():
                    continue
            with open(os.path.join(os.path.dirname(comm), "maps"), encoding="utf-8", errors="replace") as maps:
                if "/.local/qt-ng/" in maps.read():
                    return True
        except OSError:
            pass
    return False


class Installer(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle(t("title"))
        # as large as the pages are drawn for, where the screen has the room; on a smaller one the pages scroll and
        # the buttons under them stay in reach
        room = QApplication.primaryScreen().availableGeometry().size() if "--shot" not in sys.argv else QSize(4000, 4000)
        if "--screen" in sys.argv:  # (to try a small screen: --screen 1366x768)
            room = QSize(*[int(n) for n in sys.argv[sys.argv.index("--screen") + 1].split("x")])
        room = QSize(room.width() - 20, room.height() - 60)  # (the window's frame and title bar)
        self.setMinimumSize(min(1000, room.width()), min(900, room.height()))
        self.resize(min(1040, room.width()), min(980, room.height()))
        self.look = "aurora"
        self.proc = None
        self.relogin = False
        self.queue = []
        self.steps_total = 1
        self.steps_done = 0
        root = QVBoxLayout(self)
        root.setContentsMargins(28, 24, 28, 20)
        root.setSpacing(16)

        head = QHBoxLayout()
        logo = QLabel()
        pix = QPixmap(os.path.join(HERE, "logo.png"))
        if not pix.isNull():
            logo.setPixmap(pix.scaled(QSize(52, 52), Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.SmoothTransformation))
            head.addWidget(logo)
        titles = QVBoxLayout(); titles.setSpacing(0)
        titles.addWidget(label("Dolphin NG · Breeze NG · NeoLine", "h2", False))
        titles.addWidget(label(t("credits"), "small", False))
        head.addLayout(titles); head.addStretch()
        # where one is: the four pages by name
        self.steps = []
        for name in t("step_names"):
            pill = label(name, "stepoff", False); pill.setFixedHeight(24)
            self.steps.append(pill); head.addWidget(pill)
        root.addLayout(head)

        self.pages = QStackedWidget()
        root.addWidget(self.pages, 1)
        self.pages.addWidget(self.scrolling(self.page_welcome()))
        self.pages.addWidget(self.scrolling(self.page_parts()))
        self.pages.addWidget(self.scrolling(self.page_look()))
        self.pages.addWidget(self.page_run())

        nav = QHBoxLayout()
        self.hint = label("", "small", False)
        nav.addWidget(self.hint); nav.addStretch()
        self.back = QPushButton(t("back")); self.back.clicked.connect(lambda: self.go(-1))
        self.next = QPushButton(t("next")); self.next.setObjectName("primary"); self.next.clicked.connect(lambda: self.go(1))
        self.quit = QPushButton(t("quit")); self.quit.clicked.connect(self.close)
        # on the first page, when something is installed: remove it all (install-desktop.sh --uninstall)
        self.uninstall = QPushButton(t("uninstall")); self.uninstall.clicked.connect(self.ask_uninstall)
        self.removing = False
        nav.addWidget(self.uninstall)
        nav.addWidget(self.quit); nav.addWidget(self.back); nav.addWidget(self.next)
        root.addLayout(nav)
        self.update_nav()

    # ---- pages
    def scrolling(self, page):
        """The page in an area that scrolls when the window is smaller than what the page needs."""
        area = QScrollArea(); area.setWidgetResizable(True); area.setFrameShape(QFrame.Shape.NoFrame)
        # (sideways only when a page is wider than a small screen: the four looks need 772 pixels)
        area.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAsNeeded)
        area.setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }")
        area.setWidget(page)
        return area

    def page_welcome(self):
        w = QWidget(); v = QVBoxLayout(w); v.setSpacing(14); v.setContentsMargins(0, 8, 0, 0)
        v.addWidget(label(t("welcome"), "h1"))
        v.addWidget(label(t("welcome_text"), "lede"))
        # what it installs, as large as the window allows: a few pictures that follow one another
        shots = os.path.join(HERE, "screenshots")
        pictures = [(os.path.join(shots, name), text) for name, text in t("gallery") if os.path.exists(os.path.join(shots, name))]
        if not pictures and os.path.exists(os.path.join(shots, "01-desktop.png")):
            pictures = [(os.path.join(shots, "01-desktop.png"), "")]  # (an older copy of the installer's files)
        if not LIGHT:  # (on a dark desktop the dark pictures come first)
            pictures.sort(key=lambda picture: "dark" not in os.path.basename(picture[0]))
        if pictures:
            self.gallery = Gallery(pictures)
            v.addWidget(self.gallery, 1)
        else:
            v.addStretch(1)
        # three things worth knowing before going on
        row = QHBoxLayout(); row.setSpacing(12)
        for title, text in t("welcome_points"):
            point = QFrame(); point.setObjectName("point")
            inner = QVBoxLayout(point); inner.setContentsMargins(14, 11, 14, 12); inner.setSpacing(3)
            inner.addWidget(label(title, "pointt"))
            inner.addWidget(label(text, "dim"))
            inner.addStretch(1)
            row.addWidget(point, 1)
        v.addLayout(row)
        v.addWidget(label(t("notice"), "small"))
        return w

    def page_parts(self):
        w = QWidget(); v = QVBoxLayout(w); v.setSpacing(12); v.setContentsMargins(0, 8, 0, 0)
        v.addWidget(label(t("parts"), "h1"))
        # a tile for each part, four in a row: the parts of the NG desktop first, then what comes from third parties
        # can the file change service work here? (the script knows: kernel and the home folder's filesystem)
        self.fsevents_no = ""
        try:
            check = subprocess.run(["bash", os.path.join(HERE, "install-desktop.sh"), "--check-fsevents"], capture_output=True, text=True, timeout=10)
            if check.returncode == 1:
                self.fsevents_no = check.stdout.strip()
        except Exception:
            pass
        # the launch screen is a thing of Wayland's (the compositor tells which program starts): elsewhere its tile is off
        wayland = os.environ.get("XDG_SESSION_TYPE", "") == "wayland" or bool(os.environ.get("WAYLAND_DISPLAY"))
        service_tags = (("tag_unavailable", "tagsys"),) if self.fsevents_no else (("tag_optional", "tag"), ("tag_system", "tagsys"))
        no = self.no = not_here()
        ours = lambda key: (key, (("tag_new", "tagnew"), ("tag_home", "tag")), None)
        tiles = (("dolphin", (("tag_home", "tag"),), None), ("breeze", (("tag_recommended", "tagrec"), ("tag_home", "tag")), None), ("icons", (("tag_home", "tag"),), None),
                 ("dialog", (("tag_home", "tag"),), None), ("recent", (("tag_new", "tagnew"), ("tag_home", "tag")), None),
                 ("kwin", (("tag_new", "tagnew"), ("tag_home", "tag")) if wayland else (("tag_unavailable", "tagsys"),), None),
                 ours("settings"), ours("monitor"), ours("menu"), ours("notify"),
                 ("fsevents", service_tags, None),
                 ("effects", (("tag_recommended", "tagrec"), ("tag_third", "tagsys"), ("tag_system", "tagsys")), "third_effects"),
                 ("transcribe", (("tag_third", "tagsys"), ("tag_size", "tag")), "third_transcribe"))
        grid = QGridLayout(); grid.setSpacing(12)
        self.parts = {}
        self.tiles = {}
        for n, (key, tags, third) in enumerate(tiles):
            if key in no:
                tags = (("tag_unavailable", "tagsys"),)
            tile = Tile(key, tags, third)
            tile.box.setChecked(key not in ("fsevents", "effects", "transcribe"))  # the service, the effects and the transcription are opt-in
            if key == "kwin" and not wayland:
                tile.box.setChecked(False)
                tile.box.setEnabled(False)
                tile.text.setText(t("kwin_no"))
            if key in no:
                tile.box.setChecked(False)
                tile.box.setEnabled(False)
                tile.text.setText(no[key])
            tile.follow()
            self.parts[key] = tile.box
            self.tiles[key] = tile
            if key in ("effects", "transcribe"):
                # ticking it shows what it is and what it is not, to accept or cancel
                tile.box.toggled.connect(lambda on, k=key, b=tile.box: on and self.confirm_part(k, b))
            tile.box.toggled.connect(lambda _on: self.summary())
            grid.addWidget(tile, n // 4, n % 4)
        for column in range(4):
            grid.setColumnStretch(column, 1)
        v.addLayout(grid)
        # the service is an addition to Recent Files: without them it is off; switched on, what it is and what it
        # takes is said here, before going on
        facts = t("fsevents_facts")
        rows = "".join('<tr><td style="padding-right:8px; color:%s"><b>%s</b></td><td style="padding-bottom:4px">%s</td></tr>'
                       % (c("#8ab8ee") if mark == "✓" else c("#e9c46a"), mark, text) for mark, text in facts)
        self.facts = label('<b style="color:%s">%s</b><table style="margin-top:6px">%s</table>' % (c("#e9c46a"), t("fsevents_title"), rows), "facts")
        self.facts.setTextFormat(Qt.TextFormat.RichText)
        v.addWidget(self.facts)
        self.parts["recent"].toggled.connect(lambda _on: self.depend())
        self.parts["fsevents"].toggled.connect(lambda _on: self.depend())
        row = QHBoxLayout()
        self.deps = Check(t("deps")); self.deps.setChecked(True); self.deps.toggled.connect(lambda _on: self.summary())
        row.addWidget(self.deps); row.addSpacing(24); row.addWidget(label(t("jobs"), "dim", False))
        self.jobs = QSpinBox(); self.jobs.setRange(1, 64); self.jobs.setValue(max(1, (os.cpu_count() or 4) // 2))
        self.jobs.setButtonSymbols(QSpinBox.ButtonSymbols.NoButtons); self.jobs.setAlignment(Qt.AlignmentFlag.AlignCenter); self.jobs.setFixedWidth(56)
        minus = QPushButton("−"); minus.setObjectName("step"); minus.clicked.connect(self.jobs.stepDown)
        plus = QPushButton("+"); plus.setObjectName("step"); plus.clicked.connect(self.jobs.stepUp)
        row.addWidget(minus); row.addWidget(self.jobs); row.addWidget(plus); row.addStretch(); v.addLayout(row)
        # a whole-system update is never done unasked: only with this box, which goes with the dependencies
        self.update_system = Check(t("update_system")); self.update_system.setChecked(False); self.update_system.setToolTip(t("update_system_tip"))
        self.deps.toggled.connect(self.update_system.setEnabled)
        v.addWidget(self.update_system)
        self.developer_options(v)
        v.addStretch(1)
        self.depend()
        return w

    def developer_options(self, v):
        """What the normal look does not need, at the very end of the page: closed, never ticked by itself. Open where it
        is installed (or with --dev), and there the line says so: nothing of it goes on or comes back unseen."""
        have, no = corrected_qt(), self.no.get("qt")
        text = t({"yes": "qt_have", "off": "qt_off", "stale": "qt_stale", "unknown": "qt_unknown"}.get(have, "qt_d"))
        if no:
            text = no + ((". " + t("qt_have" if have == "yes" else "qt_have_no")) if have else "")
        if have in ("off", "stale") and corrected_qt_running():
            text += " " + t("qt_running")
        tags = ((("tag_installed", "tagnew"),) if have else ()) + ((("tag_unavailable", "tagsys"),) if no else (("tag_home", "tag"),))
        row = DevRow("qt", text, tags)
        row.box.setEnabled(not no)
        row.box.toggled.connect(lambda on: on and self.confirm_part("qt", row.box))
        row.box.toggled.connect(lambda _on: self.summary())
        self.parts["qt"], self.tiles["qt"] = row.box, row
        self.dev = DevHeader()
        # (while the box is ticked it does not close: what is chosen stays in sight)
        self.dev.toggled.connect(lambda on: self.dev.setChecked(True) if not on and row.box.isChecked() else row.setVisible(on))
        v.addWidget(self.dev, 0, Qt.AlignmentFlag.AlignLeft)
        v.addWidget(row)
        self.dev.setChecked(bool(have) or "--dev" in sys.argv)
        row.setVisible(self.dev.isChecked())
        # (it is at the end of a page that scrolls: opened, it comes into sight, once it has its place)
        self.dev.clicked.connect(lambda on: on and QTimer.singleShot(50, lambda: self.pages.widget(1).ensureWidgetVisible(row)))

    def depend(self):
        """The service follows Recent Files; its notice shows while it is on."""
        recent, service = self.parts["recent"], self.parts["fsevents"]
        if (not recent.isChecked() or self.fsevents_no) and service.isChecked():
            service.setChecked(False)
        service.setEnabled(recent.isChecked() and not self.fsevents_no and "fsevents" not in self.no)
        tile = self.tiles["fsevents"]
        if self.fsevents_no:  # (this computer cannot run it: said on the tile, which stays off)
            tile.text.setText(t("fsevents_no_kernel") if self.fsevents_no == "kernel" else t("fsevents_no_fs") % self.fsevents_no.partition(":")[2])
        elif "fsevents" in self.no:
            tile.text.setText(self.no["fsevents"])
        else:
            tile.text.setText(t("fsevents_d") if recent.isChecked() else t("fsevents_needs"))
        tile.follow()
        self.facts.setVisible(service.isChecked())

    def summary(self):
        """On the parts page, beside the buttons: where what is chosen goes, and how often the password is asked."""
        if not hasattr(self, "hint") or not hasattr(self, "deps") or self.pages.currentIndex() != 1:
            return
        on = [k for k, b in self.parts.items() if b.isChecked()]
        self.next.setEnabled(bool(on))  # (with nothing chosen there is nothing to go on to)
        if not on:
            self.hint.setText(t("nothing"))
            return
        system = sum(1 for k in on if k in ("fsevents", "effects"))
        home = len(on) - system
        passwords = (1 if self.deps.isChecked() else 0) + system
        parts = ["🏠 " + t("sum_home") % home] + (["⚙ " + t("sum_system") % system] if system else [])
        parts.append("🔑 " + (t("sum_pw0") if passwords == 0 else t("sum_pw1") if passwords == 1 else t("sum_pwn") % passwords))
        self.hint.setText("    ".join(parts))

    def confirm_part(self, key, box):
        box_ = QMessageBox(self)
        box_.setWindowTitle(t(key))
        box_.setText(t(key + "_n"))
        box_.setIcon(QMessageBox.Icon.Information)
        ok = box_.addButton(t("n_ok"), QMessageBox.ButtonRole.AcceptRole)
        box_.addButton(t("n_cancel"), QMessageBox.ButtonRole.RejectRole)
        box_.exec()
        if box_.clickedButton() is not ok:
            box.blockSignals(True)
            box.setChecked(False)
            box.blockSignals(False)
            self.tiles[key].follow()  # (drawn as not chosen again: it did not hear of it)

    def page_look(self):
        w = QWidget(); v = QVBoxLayout(w); v.setSpacing(12); v.setContentsMargins(0, 8, 0, 0)
        v.addWidget(label(t("look"), "h1"))
        v.addWidget(label(t("look_text"), "dim"))
        row = QHBoxLayout(); row.setSpacing(12)
        self.looks = {}
        for key in ("classic", "soft", "glass", "aurora"):
            card = Card(); c = QVBoxLayout(card); c.setContentsMargins(14, 14, 14, 14); c.setSpacing(8)
            c.addWidget(Preview(key), 0, Qt.AlignmentFlag.AlignHCenter)
            c.addWidget(label(t(key), "h2", False))
            c.addWidget(label(t(key + "_d"), "dim"))
            c.addStretch(1)
            card.clicked.connect(lambda k=key: self.pick(k))
            self.looks[key] = card
            row.addWidget(card)
        v.addLayout(row)
        v.addWidget(label(t("iconset"), "h2", False))
        v.addWidget(label(t("icons_hint_setup" if SETUP else "icons_hint"), "dim"))
        self.iconcards = {}
        self.iconticks = {}
        self.icon_view = "NeoLine-White"  # the theme whose sample is shown
        self.icon_sel = ["NeoLine-White"]  # the themes to install, in the order they were picked
        self.icon_titles = {}
        # one row that scrolls sideways (there are eight themes, and more may come): a card for each, clicked on and off
        rail = QWidget(); r2 = QHBoxLayout(rail); r2.setSpacing(12); r2.setContentsMargins(0, 0, 0, 6)
        for name, title, key in (("NeoLine-White", "NeoLine White", "ic_white"), ("NeoLine", "NeoLine", "ic_colour"), ("NeoLine-Yellow", "NeoLine Yellow", "ic_yellow"),
                                 ("NeoLine-Accent-Light", "NeoLine Accent Light", "ic_accent_light"), ("NeoLine-Accent-Dark", "NeoLine Accent Dark", "ic_accent_dark"),
                                 ("Aurora-Filo", "Aurora Filo", "ic_filo"), ("Aurora-Vetro", "Aurora Vetro", "ic_vetro"), ("Aurora-Gemma", "Aurora Gemma", "ic_gemma"),
                                 ("Aurora-Pieno", "Aurora Pieno", "ic_pieno"), ("Aurora-Velo", "Aurora Velo", "ic_velo")):
            card = Card(); c = QVBoxLayout(card); c.setContentsMargins(14, 12, 14, 12); c.setSpacing(6)
            card.setFixedWidth(272)
            strip = QLabel(); strip.setObjectName("iconstrip")  # (on a dark plate in either theme: one variant is white)
            pix = QPixmap(os.path.join(HERE, "screenshots", "icons-%s.png" % name))
            if not pix.isNull():
                strip.setPixmap(pix.scaledToHeight(32, Qt.TransformationMode.SmoothTransformation))
                c.addWidget(strip, 0, Qt.AlignmentFlag.AlignHCenter)
            tl = label(title, None, False); f = tl.font(); f.setBold(True); tl.setFont(f); c.addWidget(tl)
            c.addWidget(label(t(key), "dim"))
            c.addStretch(1)
            # (ticked: installed. A click on the card only shows its sample: with one click doing both, looking at a
            # theme also took it in)
            tick = Check(t("icons_install"))
            tick.setChecked(name in self.icon_sel)
            tick.toggled.connect(lambda on, n=name: self.pick_icons(n, on))
            c.addWidget(tick)
            self.iconticks[name] = tick
            card.clicked.connect(lambda n=name: self.show_icons(n))
            self.iconcards[name] = card
            self.icon_titles[name] = title
            r2.addWidget(card)
        r2.addStretch(1)
        self.iconrail = QScrollArea(); self.iconrail.setWidgetResizable(True); self.iconrail.setFrameShape(QFrame.Shape.NoFrame)
        self.iconrail.setVerticalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.iconrail.setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }")
        self.iconrail.setWidget(rail)
        self.iconrail.setFixedHeight(rail.sizeHint().height() + 16)
        v.addWidget(self.iconrail)
        # more of the theme clicked last: places, file types, applications (on a dark plate in either theme, as the strips)
        self.iconmore = QLabel(); self.iconmore.setObjectName("iconmore"); self.iconmore.setAlignment(Qt.AlignmentFlag.AlignCenter)
        v.addWidget(self.iconmore)
        # which of the picked themes the desktop is switched to
        drow = QHBoxLayout(); drow.setSpacing(10)
        drow.addWidget(label(t("icons_default"), None, False))
        self.icon_default = Combo()
        self.icon_default.currentIndexChanged.connect(lambda i: setattr(self, "icons", self.icon_default.itemData(i) or self.icons))
        drow.addWidget(self.icon_default); drow.addStretch(1)
        v.addLayout(drow)
        # (on a line of its own: beside the choice above, greyed out, it was not found)
        self.icon_accent = Check(t("icons_accent"))
        v.addWidget(self.icon_accent)
        self.icons = "NeoLine-White"
        self.show_icons("NeoLine-White")
        self.apply = Check(t("apply")); v.addWidget(self.apply)
        v.addStretch(1)
        self.pick("aurora")
        return w

    def page_run(self):
        w = QWidget(); v = QVBoxLayout(w); v.setSpacing(12); v.setContentsMargins(0, 8, 0, 0)
        self.run_title = label(t("working"), "h1"); v.addWidget(self.run_title)
        self.run_step = label("", "dim"); v.addWidget(self.run_step)
        self.bar = QProgressBar(); self.bar.setTextVisible(False); self.bar.setFixedHeight(8); v.addWidget(self.bar)
        self.toggle = QPushButton(t("details")); self.toggle.setObjectName("link"); self.toggle.setCheckable(True)
        v.addWidget(self.toggle, 0, Qt.AlignmentFlag.AlignLeft)
        self.log = QPlainTextEdit(); self.log.setReadOnly(True); self.log.setMaximumBlockCount(4000); self.log.hide()
        self.toggle.toggled.connect(self.log.setVisible)
        v.addWidget(self.log, 1)
        self.filler = QWidget(); v.addWidget(self.filler, 1)
        self.toggle.toggled.connect(lambda on: self.filler.setVisible(not on))
        self.launch = QPushButton(t("launch_dolphin")); self.launch.hide(); self.launch.clicked.connect(self.start_dolphin)
        v.addWidget(self.launch, 0, Qt.AlignmentFlag.AlignLeft)
        # KWin shows a new or rebuilt decoration only after a new login: the installer says so with the line NG-RELOGIN
        self.relogin_note = label(t("relogin"), "warn"); self.relogin_note.setWordWrap(True); self.relogin_note.hide()
        v.addWidget(self.relogin_note)
        self.place_note = label("", "dim"); self.place_note.setWordWrap(True); self.place_note.hide()
        v.addWidget(self.place_note)
        self.logout = QPushButton(t("logout")); self.logout.hide(); self.logout.clicked.connect(self.ask_logout)
        v.addWidget(self.logout, 0, Qt.AlignmentFlag.AlignLeft)
        # when a part fails: an invitation and a button that opens the pre-filled GitHub issue(s)
        self.report_note = label(t("report_text"), "dim"); self.report_note.setWordWrap(True); self.report_note.hide()
        v.addWidget(self.report_note)
        self.report = QPushButton(t("report")); self.report.hide(); self.report.clicked.connect(self.open_reports)
        v.addWidget(self.report, 0, Qt.AlignmentFlag.AlignLeft)
        return w

    def setup_mode(self):
        """From the packages: the look's page alone; every icon theme is installed, a click on a card chooses it."""
        self.apply.setChecked(True); self.apply.hide()
        self.icon_sel = list(self.iconticks)
        for tick in self.iconticks.values():
            tick.hide()
        for name, card in self.iconcards.items():
            card.clicked.connect(lambda n=name: self.choose_icons(n))
        self.show_icons(self.icon_view)
        self.icon_accent.hide()  # (the packaged icons are the system's files: the tinge is in Breeze NG's settings)
        for pill in self.steps:
            pill.hide()
        self.pages.setCurrentIndex(2)
        self.update_nav()

    def choose_icons(self, name):
        self.icons = name
        self.icon_default.setCurrentIndex(max(0, self.icon_default.findData(name)))

    def pick_icons(self, name, on):
        # a tick takes the theme in or out of what is installed; one always stays
        if on and name not in self.icon_sel:
            self.icon_sel.append(name)
        elif not on and name in self.icon_sel:
            if len(self.icon_sel) > 1:
                self.icon_sel.remove(name)
            else:
                self.iconticks[name].blockSignals(True); self.iconticks[name].setChecked(True); self.iconticks[name].blockSignals(False)
        self.show_icons(self.icon_view)

    def show_icons(self, name):
        self.icon_view = name
        for n, card in self.iconcards.items():
            card.select(n == name)
        # the choice of the theme to use: the picked ones; the one chosen before stays if it is still there
        if hasattr(self, "icon_default"):
            keep = self.icons if self.icons in self.icon_sel else self.icon_sel[0]
            self.icon_default.blockSignals(True)
            self.icon_default.clear()
            for n in self.icon_sel:
                self.icon_default.addItem(self.icon_titles[n], n)
            self.icon_default.setCurrentIndex(self.icon_sel.index(keep))
            self.icon_default.blockSignals(False)
            self.icons = keep
            # (the tinge only means something with one of the one-colour themes)
            self.icon_accent.setVisible(any(n in self.icon_sel for n in ("Aurora-Pieno", "Aurora-Velo")))
        if hasattr(self, "iconmore"):
            pix = QPixmap(os.path.join(HERE, "screenshots", "icons-%s-more.png" % name))
            self.iconmore.setVisible(not pix.isNull())
            if not pix.isNull():
                self.iconmore.setPixmap(pix.scaledToHeight(80, Qt.TransformationMode.SmoothTransformation))

    # ---- navigation
    def pick(self, key):
        self.look = key
        for k, card in self.looks.items():
            card.select(k == key)

    def go(self, by):
        i = self.pages.currentIndex()
        if i == 3:
            if self.proc is not None and self.proc.state() != QProcess.ProcessState.NotRunning:
                self.queue = []
                self.proc.kill()
            self.close()
            return
        if i == 1 and by > 0 and not any(b.isChecked() for b in self.parts.values()):
            self.hint.setText(t("nothing"))
            return
        self.hint.setText("")
        self.pages.setCurrentIndex(max(0, i + by))
        self.update_nav()
        if self.pages.currentIndex() == 3:
            self.start()

    def update_nav(self):
        i = self.pages.currentIndex()
        self.back.setVisible(0 < i < 3 and not SETUP)
        self.quit.setVisible(i < 3)  # while installing, the main button itself is Cancel, then Close
        self.uninstall.setVisible(i == 0 and bool(installed_parts()))
        self.next.setText((t("setup_apply") if SETUP else t("install")) if i == 2 else t("cancel") if i == 3 else t("next"))
        for n, pill in enumerate(self.steps):
            pill.setText(("✓ " if n < i else "") + t("step_names")[n])
            pill.setObjectName("stepon" if n == i else "stepoff"); pill.style().unpolish(pill); pill.style().polish(pill)
        if i != 1:
            self.next.setEnabled(True)
        self.summary()
        if i == 3:
            self.next.setObjectName(""); self.next.style().unpolish(self.next); self.next.style().polish(self.next)

    # ---- the work
    def ask_uninstall(self):
        # which parts: every installed one ticked, to take the ticks off what is to stay (2026-12-09, asked for on the
        # store's page: "what do I do to uninstall one modification, like the launch screen?")
        parts = installed_parts()
        ask = QDialog(self)
        ask.setWindowTitle(t("uninstall"))
        v = QVBoxLayout(ask); v.setSpacing(10); v.setContentsMargins(22, 20, 22, 18)
        v.addWidget(label(t("uninstall_pick"), "h2", False))
        v.addWidget(label(t("uninstall_pick_text"), "dim"))
        ticks = {}
        for key in parts:
            tick = Check(t(key)); tick.setChecked(True)
            v.addWidget(tick)
            ticks[key] = tick
        row = QHBoxLayout(); row.addStretch(1)
        cancel = QPushButton(t("n_cancel")); cancel.clicked.connect(ask.reject)
        go = QPushButton(t("uninstall_go")); go.setObjectName("primary"); go.clicked.connect(ask.accept)
        row.addWidget(cancel); row.addWidget(go); v.addLayout(row)
        for tick in ticks.values():
            tick.toggled.connect(lambda _on: go.setEnabled(any(b.isChecked() for b in ticks.values())))
        if parts and ask.exec() != QDialog.DialogCode.Accepted:
            return
        chosen = [k for k in parts if ticks[k].isChecked()]
        everything = not parts or len(chosen) == len(parts)
        # (what is outside the home folder is named before it is removed)
        service = "fsevents" in chosen or (everything and (os.path.exists("/usr/local/libexec/ng-fseventsd") or os.path.exists("/etc/systemd/system/ng-fsevents.service")))
        question = (t("uninstall_ask") if everything else t("uninstall_some")) + (t("uninstall_service") if service else "")
        if QMessageBox.question(self, t("uninstall"), question) != QMessageBox.StandardButton.Yes:
            return
        try:
            script = self.script()
        except OSError as error:
            QMessageBox.warning(self, t("uninstall"), str(error))
            return
        self.removing = True
        self.run_title.setText(t("removing"))
        self.pages.setCurrentIndex(3)
        self.update_nav()
        self.removed_all = everything
        self.queue = [(None, ["bash", script, "--uninstall", "--yes"] + ([] if everything else ["--only", ",".join(chosen)]))]
        self.steps_total, self.steps_done = 8, 0
        self.bar.setRange(0, 0)
        self.run_next()

    def script(self):
        path = os.environ.get("NG_INSTALLER_SCRIPT") or os.path.join(HERE, "install-desktop.sh")
        if not os.path.exists(path):
            urllib.request.urlretrieve(RAW + "install-desktop.sh", path)
        return path

    def start(self):
        try:
            script = self.script()
        except OSError as error:
            self.finish(False, str(error))
            return
        if SETUP:
            look = self.look if self.look in ("glass", "aurora") else "soft"
            self.queue = [(None, ["bash", script, "--setup", "--apply", look, "--icons", self.icons, "--preset", self.look])]
            self.steps_total = 2
            self.steps_done = 0
            self.relogin = False
            self.bar.setRange(0, 0)
            self.run_next()
            return
        chosen = [k for k, b in self.parts.items() if b.isChecked()]
        args = ["bash", script, "--yes", "--no-deps", "--only", ",".join(chosen), "--jobs", str(self.jobs.value()), "--preset", self.look,
                "--icon-themes", ",".join(self.icon_sel)]
        if self.icon_accent.isChecked() and any(n in self.icon_sel for n in ("Aurora-Pieno", "Aurora-Velo")):
            args.append("--icon-accent")
        if self.apply.isChecked():
            args += ["--apply", self.look if self.look in ("glass", "aurora") else "soft", "--icons", self.icons]
        self.queue = []
        if self.deps.isChecked():
            elevate = shutil.which("pkexec")
            self.queue.append((t("step_deps"), ([elevate] if elevate else []) + ["env", "XDG_SESSION_TYPE=" + os.environ.get("XDG_SESSION_TYPE", ""), "bash", script, "--deps-only", "--only", ",".join(chosen)]
                               + (["--update-system"] if self.update_system.isChecked() else [])))
        self.queue.append((None, args))
        self.steps_total = (1 if self.deps.isChecked() else 0) + len(chosen) + 1 + (1 if self.apply.isChecked() else 0)
        self.steps_done = 0
        self.relogin = False
        self.bar.setRange(0, 0)
        self.run_next()

    def run_next(self):
        if not self.queue:
            self.finish(True)
            return
        title, args = self.queue.pop(0)
        self.in_deps = title == t("step_deps")
        if title:
            self.step(title)
        self.proc = QProcess(self)
        self.proc.setProcessChannelMode(QProcess.ProcessChannelMode.MergedChannels)
        env = QProcessEnvironment.systemEnvironment()
        env.insert("TERM", "dumb")
        self.proc.setProcessEnvironment(env)
        self.proc.readyReadStandardOutput.connect(self.read)
        self.proc.finished.connect(self.ended)
        self.proc.errorOccurred.connect(lambda _e: None)
        self.proc.start(args[0], args[1:])

    def read(self):
        text = bytes(self.proc.readAllStandardOutput()).decode(errors="replace")
        for line in text.splitlines():
            if line.startswith("==> "):
                self.step(line[4:].strip())
            elif line.strip() == "NG-RELOGIN":
                self.relogin = True
        self.log.moveCursor(QTextCursor.MoveOperation.End)
        self.log.insertPlainText(text)
        self.log.moveCursor(QTextCursor.MoveOperation.End)

    def step(self, title):
        self.steps_done += 1
        self.run_step.setText(title)
        self.bar.setRange(0, self.steps_total * 10)
        self.bar.setValue(min(self.steps_total * 10 - 4, self.steps_done * 10 - 6))

    def ended(self, code, _status):
        # (the dependency step ends with 3 when some of them could not be installed: the parts are tried all the
        # same, each one checks for what it needs and says what is missing)
        if code != 0 and not (code == 3 and getattr(self, "in_deps", False)):
            self.queue = []
            self.finish(False)
            return
        self.run_next()

    def finish(self, good, message=""):
        self.bar.setRange(0, 10); self.bar.setValue(10 if good else 0)
        self.run_title.setText((t("removed") if self.removing else t("setup_done") if SETUP else t("done")) if good else t("failed"))
        self.run_step.setText(((t("removed_text") if getattr(self, "removed_all", True) else t("removed_some_text")) if self.removing else t("setup_done_text") if SETUP else t("done_text")) if good else (message or t("failed_text")))
        self.next.setText(t("close"))
        if good and self.removing:
            self.logout.setVisible(True)
        elif good:
            self.launch.setVisible(not SETUP and self.parts["dolphin"].isChecked() and os.path.exists(os.path.expanduser("~/.local/bin/dolphin-ng")))
            # (the title bars are Breeze NG's and KWin NG's; Menu NG and Notify NG wait for a place in the panel)
            self.relogin_note.setVisible(self.relogin and (SETUP or any(self.parts[k].isChecked() for k in ("breeze", "kwin"))))
            places = [] if SETUP else [t("place_" + k) for k in ("menu", "notify") if self.parts[k].isChecked()]
            self.place_note.setText("\n\n".join(places)); self.place_note.setVisible(bool(places))
            self.logout.setVisible(self.relogin)
        else:
            self.toggle.setChecked(True)
        # the installer writes one "title<TAB>link" line per part that did not install
        self.reports = []
        try:
            with open(os.path.expanduser("~/.local/src/logs/issues.txt"), encoding="utf-8") as f:
                self.reports = [l.rstrip("\n").split("\t", 1)[1] for l in f if "\t" in l]
        except OSError:
            pass
        self.report_note.setVisible(bool(self.reports))
        self.report.setVisible(bool(self.reports))

    def open_reports(self):
        for url in self.reports:
            QDesktopServices.openUrl(QUrl(url))

    def ask_logout(self):
        # Plasma's own logout screen: it asks for confirmation and lets the user cancel
        QProcess.startDetached("dbus-send", ["--session", "--type=method_call", "--dest=org.kde.LogoutPrompt",
                                             "/LogoutPrompt", "org.kde.LogoutPrompt.promptLogout"])

    def start_dolphin(self):
        QProcess.startDetached(os.path.expanduser("~/.local/bin/dolphin-ng"), [])

    def closeEvent(self, e):
        if self.proc is not None and self.proc.state() != QProcess.ProcessState.NotRunning:
            self.queue = []
            self.proc.kill()
            self.proc.waitForFinished(2000)
        e.accept()


def main():
    app = QApplication(sys.argv)
    app.setStyle("Fusion")
    # light or dark like the desktop (--theme light|dark decides by hand)
    global LIGHT
    if "--theme" in sys.argv:
        LIGHT = sys.argv[sys.argv.index("--theme") + 1] == "light"
    else:
        try:
            scheme = app.styleHints().colorScheme()
            LIGHT = scheme == Qt.ColorScheme.Light if scheme != Qt.ColorScheme.Unknown else app.palette().window().color().lightness() > 127
        except AttributeError:  # (Qt before 6.5)
            LIGHT = app.palette().window().color().lightness() > 127
    app.setStyleSheet(themed(STYLE))
    app.setApplicationName("ng-installer")
    w = Installer()
    if SETUP:
        w.setup_mode()
    w.show()
    if "--page" in sys.argv:  # for screenshots
        w.pages.setCurrentIndex(int(sys.argv[sys.argv.index("--page") + 1])); w.update_nav()
    if "--tick" in sys.argv:  # ... with these parts ticked too (comma separated)
        for key in sys.argv[sys.argv.index("--tick") + 1].split(","):
            if key in w.parts and w.parts[key].isEnabled():
                w.parts[key].blockSignals(key in ("qt", "effects", "transcribe")); w.parts[key].setChecked(True); w.parts[key].blockSignals(False)
                w.tiles[key].follow()
        w.depend(); w.summary()
    if "--end" in sys.argv:  # ... at the end of the page
        QTimer.singleShot(200, lambda: (lambda bar: bar.setValue(bar.maximum()))(w.pages.currentWidget().verticalScrollBar()))
    if "--none" in sys.argv:  # ... or with nothing ticked
        for box in w.parts.values():
            box.setChecked(False)
        w.depend(); w.summary()
    if "--picture" in sys.argv and hasattr(w, "gallery"):  # ... on this picture of the gallery
        w.gallery.turn.stop(); w.gallery.at = int(sys.argv[sys.argv.index("--picture") + 1]) % max(1, len(w.gallery.items))
    if "--shot" in sys.argv:  # ... saved to this file, then quit (works with QT_QPA_PLATFORM=offscreen)
        target = sys.argv[sys.argv.index("--shot") + 1]
        QTimer.singleShot(400, lambda: (w.grab().save(target), app.quit()))
    sys.exit(app.exec())


if __name__ == "__main__":
    main()
