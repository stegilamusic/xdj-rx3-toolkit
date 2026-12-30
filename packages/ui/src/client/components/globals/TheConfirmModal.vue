<script setup lang="ts">
import { emitter } from "@/utils/emitter";
import { onMounted, onUnmounted, ref } from "vue";
import { useI18n } from "vue-i18n";

const { t } = useI18n();

/**
 * Finestra di conferma generica nello stile dell'app, usata al posto del
 * window.confirm() nativo (vedi @/utils/confirm.ts per come richiederla da
 * qualsiasi componente). Montata una sola volta in App.vue, come
 * TheQualityModal.vue: resta in ascolto dell'evento e si apre/chiude da
 * qualunque punto dell'app tramite l'event bus, senza bisogno di importarla
 * ovunque serva.
 */
interface ConfirmRequest {
	message: string;
	resolve: (value: boolean) => void;
}

const open = ref(false);
const message = ref("");
let pending: ConfirmRequest["resolve"] | null = null;

function openModal(request: ConfirmRequest) {
	// Una richiesta precedente non ancora chiusa (non dovrebbe succedere, ma
	// per sicurezza) viene considerata annullata invece di restare in sospeso
	// per sempre.
	pending?.(false);
	message.value = request.message;
	pending = request.resolve;
	open.value = true;
}

function close(result: boolean) {
	open.value = false;
	pending?.(result);
	pending = null;
}

function onKeydown(e: KeyboardEvent) {
	if (!open.value) return;
	if (e.key === "Escape") close(false);
	else if (e.key === "Enter") close(true);
}

onMounted(() => {
	emitter.on("ConfirmModal:open", openModal);
	window.addEventListener("keydown", onKeydown);
});
onUnmounted(() => {
	emitter.off("ConfirmModal:open", openModal);
	window.removeEventListener("keydown", onKeydown);
});
</script>

<template>
	<div
		v-if="open"
		class="confirm-modal"
		role="dialog"
		aria-modal="true"
		@click.self="close(false)"
	>
		<div class="confirm-modal__content">
			<p class="confirm-modal__message">{{ message }}</p>
			<div class="confirm-modal__actions">
				<button class="btn btn-flat" @click="close(false)">
					{{ t("globals.cancel") }}
				</button>
				<button class="btn btn-primary" autofocus @click="close(true)">
					{{ t("globals.confirm") }}
				</button>
			</div>
		</div>
	</div>
</template>

<style scoped>
.confirm-modal {
	position: fixed;
	z-index: 1300;
	inset: 0;
	display: flex;
	align-items: center;
	justify-content: center;
	background-color: hsla(0, 0%, 0%, 0.5);
}
.confirm-modal__content {
	width: min(90vw, 380px);
	padding: 1.25rem;
	border-radius: 8px;
	background: var(--secondary-background);
	color: var(--foreground);
	box-shadow: 0 12px 32px rgba(0, 0, 0, 0.5);
}
.confirm-modal__message {
	margin: 0 0 1.25rem;
	white-space: pre-line;
	line-height: 1.4;
	font-size: 0.9rem;
}
.confirm-modal__actions {
	display: flex;
	justify-content: flex-end;
	gap: 0.5rem;
}
</style>
