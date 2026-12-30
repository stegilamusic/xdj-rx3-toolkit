/**
 * Testo leggibile di un errore. Gli errori che arrivano dal processo principale
 * di Electron hanno la forma "Error invoking remote method 'x:y': Error: <testo>":
 * all'utente mostriamo solo <testo>.
 */
export function errorText(e: unknown, fallback = ""): string {
	const raw =
		e instanceof Error
			? e.message
			: typeof e === "string"
				? e
				: String(e ?? "");
	const clean = raw
		.replace(/^Error invoking remote method '[^']*':\s*/i, "")
		.replace(/^(?:[A-Za-z]*Error:\s*)+/, "")
		.trim();
	return clean || fallback;
}
