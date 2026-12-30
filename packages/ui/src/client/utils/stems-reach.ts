// Cartelle Stems e rx3stems non raggiungibili (es. su un disco di rete spento):
// vedi packages/app/src/main.ts. Le viste mostrano un avviso, le icone degli
// stems restano come sono e le separazioni LALAL.AI non partono.
import { reactive } from "vue";
import { toast } from "@/utils/toasts";
import i18n from "@/plugins/i18n";
import { notifyStemChanged } from "@/utils/stem-refresh";

export const stemsReach = reactive({ unreachable: [] as string[] });

function apply(unreachable: string[]) {
	const was = stemsReach.unreachable.length > 0;
	stemsReach.unreachable = unreachable;
	if (unreachable.length && !was)
		toast(
			i18n.global.t("stemsPage.unreachable.toast"),
			"cloud_off",
			true,
			"stems-reach"
		);
	if (!unreachable.length && was) {
		toast(
			i18n.global.t("stemsPage.unreachable.back"),
			"cloud_done",
			true,
			"stems-reach"
		);
		// icone di nuovo aggiornate
		notifyStemChanged();
	}
}

let started = false;

/** Chiamata una volta all'avvio dell'app. */
export async function startStemsReachability() {
	const api = window.api;
	if (started || !api?.invoke) return;
	started = true;
	api.receive("stems:reachability", (data: { unreachable: string[] }) =>
		apply(data?.unreachable || [])
	);
	const result = await api.invoke("stems:getReachability").catch(() => null);
	if (result) apply(result.unreachable || []);
}

/** Avvisa e restituisce false se le cartelle degli stems non si raggiungono. */
export function stemsFoldersReady(): boolean {
	if (!stemsReach.unreachable.length) return true;
	toast(
		i18n.global.t("stemsPage.unreachable.blocked"),
		"cloud_off",
		true,
		"stems-reach"
	);
	return false;
}
