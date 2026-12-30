// Gli stems pronti sulla chiavetta della console: quanti dei brani esportati da
// rekordbox li hanno già, e la copia degli altri (packages/app/src/drive-stems.ts).
// La copia continua anche se intanto si cambia pagina.
import { reactive } from "vue";

export interface StemDrive {
	name: string;
	connected: boolean;
	/** brani esportati sulla chiavetta */
	tracks: number;
	/** quanti hanno già gli stems */
	done: number;
	/** pronti nell'app, da copiare */
	ready: number;
	bytes?: number;
}

export const stemDrive = reactive({
	loaded: false,
	/** null finché non se ne sceglie una */
	drive: null as StemDrive | null,
	copying: null as { current: number; total: number } | null,
});

let listening = false;

export async function loadStemDrive() {
	const api = window.api;
	if (!api?.invoke || stemDrive.copying) return;
	if (!listening) {
		listening = true;
		api.receive(
			"stems:driveProgress",
			(progress: { current: number; total: number }) => {
				if (stemDrive.copying) stemDrive.copying = progress;
			}
		);
	}
	stemDrive.drive = await api.invoke("stems:getDrive").catch(() => null);
	stemDrive.loaded = true;
}

export async function chooseStemDrive() {
	if (await window.api?.invoke("stems:selectUsbPath")) await loadStemDrive();
}

/** Restituisce quanti stems ha copiato. */
export async function copyToStemDrive(): Promise<number> {
	stemDrive.copying = { current: 1, total: stemDrive.drive?.ready ?? 1 };
	try {
		return (await window.api!.invoke("stems:copyToDrive")).copied;
	} finally {
		stemDrive.copying = null;
		await loadStemDrive();
	}
}

export function cancelStemDriveCopy() {
	return window.api?.invoke("stems:cancelDriveCopy");
}
