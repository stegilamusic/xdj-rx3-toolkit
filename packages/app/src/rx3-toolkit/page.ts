/** Indirizzo della pagina del toolkit. */
export const TOOLKIT_ROUTE = "/mod";

const STYLE = '<link rel="stylesheet" href="app.css">';
const FIRST_SCRIPT = '<script src="i18n.js"></script>';
const PREVIEWS = '<script src="rx3-mock.js"></script>';

/**
 * Aggiunge alla pagina del toolkit i file dell'app, senza toccare la copia
 * in resources/rx3-mods. bridge.js va prima di ogni altro script, page.js dopo
 * la pagina ma prima degli script che la collegano. preview.js disegna le
 * anteprime della console al posto di rx3-mock.js, e pads.js la pagina Samples.
 */
export function injectBridge(html: string): string {
	for (const anchor of [STYLE, FIRST_SCRIPT, PREVIEWS])
		if (html.split(anchor).length !== 2)
			throw new Error(`la pagina del toolkit è cambiata: manca ${anchor}`);
	return html
		.replace(
			STYLE,
			`${STYLE}\n<link rel="stylesheet" href="bridge/bridge.css">\n<script src="bridge/bridge.js"></script>`
		)
		.replace(
			FIRST_SCRIPT,
			`<script src="bridge/page.js"></script>\n${FIRST_SCRIPT}`
		)
		.replace(
			PREVIEWS,
			'<script src="bridge/preview.js"></script>\n<script src="bridge/pads.js"></script>'
		);
}

/** "Audio (*.wav;*.flac)", come lo scrive il toolkit → il filtro di Electron. */
export function fileFilter(type: string): {
	name: string;
	extensions: string[];
} {
	const parts = /^(.*) \((.*)\)$/.exec(type);
	return {
		name: parts?.[1] ?? type,
		extensions: (parts?.[2] ?? "*.*")
			.split(";")
			.map((pattern) => pattern.slice(2)),
	};
}
