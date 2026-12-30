import fs from "node:fs";
import path from "node:path";

/** Schema con cui la finestra apre l'interfaccia: nessun server e nessuna porta di rete. */
export const APP_SCHEME = "rx3-app";
export const APP_ORIGIN = `${APP_SCHEME}://ui`;

const CONTENT_TYPES: Record<string, string> = {
	".css": "text/css; charset=utf-8",
	".gif": "image/gif",
	".html": "text/html; charset=utf-8",
	".ico": "image/x-icon",
	".jpg": "image/jpeg",
	".js": "text/javascript; charset=utf-8",
	".json": "application/json; charset=utf-8",
	".mjs": "text/javascript; charset=utf-8",
	".png": "image/png",
	".svg": "image/svg+xml",
	".ttf": "font/ttf",
	".txt": "text/plain; charset=utf-8",
	".wasm": "application/wasm",
	".webp": "image/webp",
	".woff": "font/woff",
	".woff2": "font/woff2",
};

type Transform = (text: string) => string;

interface Folder {
	route: string;
	root: string;
	/** file da adattare prima di mostrarli */
	transforms: Record<string, Transform>;
}

/** Le cartelle dell'app che l'interfaccia può leggere, ognuna sotto il suo indirizzo. */
export class Pages {
	private folders: Folder[] = [];

	add(route: string, root: string, transforms: Record<string, Transform> = {}) {
		this.folders.push({ route, root: path.resolve(root), transforms });
		// vince l'indirizzo più preciso
		this.folders.sort((a, b) => b.route.length - a.route.length);
	}

	/** Il file di un indirizzo, o null se non sta in una di queste cartelle. */
	find(pathname: string): { file: string; transform?: Transform } | null {
		const address = decodeURIComponent(pathname);
		const folder = this.folders.find(({ route }) => address.startsWith(route));
		if (!folder) return null;
		const name = address.slice(folder.route.length) || "index.html";
		const file = path.resolve(folder.root, name);
		if (!file.startsWith(folder.root + path.sep)) return null;
		return { file, transform: folder.transforms[name] };
	}

	async serve(request: Request): Promise<Response> {
		try {
			const found = this.find(new URL(request.url).pathname);
			if (!found) return new Response(null, { status: 404 });
			const data = await fs.promises.readFile(found.file);
			const type = CONTENT_TYPES[path.extname(found.file).toLowerCase()];
			return new Response(
				found.transform
					? found.transform(data.toString("utf8"))
					: new Uint8Array(data),
				{ headers: { "Content-Type": type ?? "application/octet-stream" } }
			);
		} catch {
			return new Response(null, { status: 404 });
		}
	}
}
