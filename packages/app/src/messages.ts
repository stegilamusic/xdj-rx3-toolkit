import { app } from "electron";

/** Testi mostrati dall'app fuori dalla sua interfaccia: finestre di sistema ed errori. */
const MESSAGES = {
	en: {
		unsavedSamples: "Your sample work isn't saved yet",
		unsavedSamplesDetail: "If you close now, the latest changes may be lost.",
		closeAnyway: "Close anyway",
		cancel: "Cancel",
		libraryFolder: "Music folder",
		playlistCover: "Playlist cover",
		images: "Images",
		playlistFolder: "Playlist folder",
		stemsFolder: "Stems folder (flac/wav)",
		rx3StemsFolder: "Prepared stems folder (rx3stem)",
		lalalFolder: "LALAL.AI downloads folder",
		usbDrive: "USB drive for the XDJ-RX3",
		playlistMissing: "Playlist not found",
		noPlaylistFolder: "Choose a playlist folder first",
		trackMissing: "This track is no longer in the library",
		pythonMissing:
			"Python was not found: it is needed to prepare .rx3stem files. Install it from https://www.python.org/downloads/ and restart the app.",
		localNotReady:
			"Separation on this computer isn't ready yet: set it up from the Stems page.",
		noApiKey: "Add your LALAL.AI key in Settings first",
		noStemsFolder: "Choose a stems folder in Settings first",
		stemsUnreachable:
			"The stems folder can't be reached: {folders}. Check that the drive is on and connected.",
		noPreparedStem:
			"There is no prepared vocal stem for this track. Separate it first, then try again.",
		noMissingFolder:
			"The Missing Stems folder can't be made on this drive. Drag this item into the LALAL.AI window instead: it works on every drive.",
		driveMissing:
			"The USB drive isn't connected. Plug it in or choose another one.",
		driveFull: "Not enough space on the USB drive: {size} more needed.",
	},
	it: {
		unsavedSamples: "Il lavoro sui campioni non è ancora salvato",
		unsavedSamplesDetail:
			"Se chiudi adesso, le ultime modifiche possono andare perse.",
		closeAnyway: "Chiudi comunque",
		cancel: "Annulla",
		libraryFolder: "Cartella della musica",
		playlistCover: "Copertina della playlist",
		images: "Immagini",
		playlistFolder: "Cartella delle playlist",
		stemsFolder: "Cartella degli stems (flac/wav)",
		rx3StemsFolder: "Cartella degli stems preparati (rx3stem)",
		lalalFolder: "Cartella dei download di LALAL.AI",
		usbDrive: "Chiavetta USB per la XDJ-RX3",
		playlistMissing: "Playlist non trovata",
		noPlaylistFolder: "Scegli prima una cartella per le playlist",
		trackMissing: "Questo brano non è più nella libreria",
		pythonMissing:
			"Python non trovato: serve per preparare i file .rx3stem. Installalo da https://www.python.org/downloads/ e riavvia l'app.",
		localNotReady:
			"La separazione su questo computer non è pronta: preparala dalla pagina Stems.",
		noApiKey: "Aggiungi prima la chiave di LALAL.AI nelle Impostazioni",
		noStemsFolder: "Scegli prima una cartella degli stems nelle Impostazioni",
		stemsUnreachable:
			"La cartella degli stems non si raggiunge: {folders}. Controlla che il disco sia acceso e collegato.",
		noPreparedStem:
			"Per questo brano non c'è uno stem vocale preparato. Separalo e riprova.",
		noMissingFolder:
			"Su questo disco la cartella Missing Stems non si può creare. Trascina questa voce nella finestra di LALAL.AI: funziona su ogni disco.",
		driveMissing:
			"La chiavetta USB non è collegata. Inseriscila o scegline un'altra.",
		driveFull: "Sulla chiavetta USB manca spazio: servono altri {size}.",
	},
};

type Language = keyof typeof MESSAGES;
type MessageKey = keyof (typeof MESSAGES)["en"];

let language: Language | null = null;

/** La lingua scelta nell'interfaccia; fino ad allora vale quella del sistema. */
export function setLanguage(locale: string) {
	language = locale === "it" ? "it" : "en";
}

export function text(key: MessageKey, values: Record<string, string> = {}) {
	language ??= app.getLocale().startsWith("it") ? "it" : "en";
	return MESSAGES[language][key].replace(
		/\{(\w+)\}/g,
		(_, name: string) => values[name] ?? ""
	);
}
