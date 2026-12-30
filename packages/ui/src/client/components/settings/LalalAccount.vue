<script setup lang="ts">
/*
 * Collegamento guidato a LALAL.AI. Una finestra integrata non funziona: il captcha
 * di LALAL.AI la rifiuta. L'utente accede quindi dal suo browser, copia la chiave
 * dal profilo e la incolla qui con un clic: viene salvata solo se LALAL.AI la
 * accetta. Gli appunti si leggono solo su quel clic.
 */
import { errorText } from "@/utils/error-text";
import { toast } from "@/utils/toasts";
import { onMounted, ref } from "vue";
import { useI18n } from "vue-i18n";

const { t } = useI18n();

const apiKey = ref("");
/** a chi appartiene la chiave, chiesto a LALAL.AI insieme ai minuti rimasti */
const account = ref<{ email: string; option: string } | null>(null);
const problem = ref("");
const checking = ref(false);

async function check() {
	account.value = null;
	problem.value = "";
	if (!apiKey.value) return;
	checking.value = true;
	try {
		account.value = await window.api?.invoke("stems:getLalalLimits");
	} catch (e) {
		problem.value = errorText(e, t("settings.stems.apiKeyInvalid"));
	} finally {
		checking.value = false;
	}
}

async function save(key: string) {
	apiKey.value = key;
	await window.api?.invoke("stems:setApiKey", key);
	await check();
}

async function paste() {
	const text = await navigator.clipboard.readText().catch(() => "");
	const key = text.trim();
	if (!key || /\s/.test(key)) {
		toast(t("settings.stems.window.clipboardEmpty"), "close");
		return;
	}
	const previous = apiKey.value;
	await save(key);
	if (account.value) {
		toast(t("settings.stems.window.connected"), "done");
		return;
	}
	// chiave rifiutata: si torna a quella di prima
	await save(previous);
	toast(t("settings.stems.apiKeyInvalid"), "close");
}

async function submit() {
	await save(apiKey.value.trim());
	toast(t("settings.stems.apiKeySaved"), "done");
}

// window.open: il processo principale apre i link nel browser predefinito
const openLalal = () => window.open("https://www.lalal.ai/", "_blank");

onMounted(async () => {
	const settings = await window.api?.invoke("stems:getSettings");
	apiKey.value = settings?.lalalApiKey || "";
	await check();
});
</script>

<template>
	<div class="lalal">
		<p v-if="checking" class="secondary-text">
			{{ t("settings.stems.apiKeyChecking") }}
		</p>
		<div v-else-if="account">
			<i18n-t keypath="settings.stems.connectedAs" tag="p">
				<template #email>
					<strong>{{ account.email }}</strong>
				</template>
			</i18n-t>
			<p v-if="account.option">{{ account.option }}</p>
		</div>
		<template v-else>
			<p v-if="problem" class="secondary-text">{{ problem }}</p>
			<p>{{ t("settings.stems.window.intro") }}</p>
			<div class="flex gap-2">
				<button class="btn btn-primary" @click="openLalal">
					{{ t("settings.stems.window.button") }}
				</button>
				<button class="btn btn-flat" @click="paste">
					{{ t("settings.stems.window.paste") }}
				</button>
			</div>
		</template>

		<details>
			<summary class="secondary-text cursor-pointer">
				{{ t("settings.stems.window.advanced") }}
			</summary>
			<form class="lalal__key" @submit.prevent="submit">
				<label for="lalal-key">{{ t("settings.stems.apiKeyLabel") }}</label>
				<div class="flex items-center">
					<input
						id="lalal-key"
						v-model="apiKey"
						autocomplete="off"
						type="password"
					/>
					<button class="btn btn-primary ml-2 whitespace-nowrap">
						{{ t("settings.stems.apiKeySubmit") }}
					</button>
				</div>
				<router-link :to="{ name: 'LalalApiKey' }">
					{{ t("settings.stems.apiKeyHelp") }}
				</router-link>
			</form>
		</details>
	</div>
</template>

<style scoped>
.lalal > * + *,
.lalal__key > * + * {
	margin-top: 0.75rem;
}
.lalal__key > label,
.lalal__key > a {
	display: block;
}
</style>
