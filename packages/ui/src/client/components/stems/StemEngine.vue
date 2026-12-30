<script setup lang="ts">
import { useStemEngine, type StemEngine } from "@/use/stem-engine";
import { computed } from "vue";
import { useI18n } from "vue-i18n";

/**
 * Scelta di chi separa gli stems. Per LALAL.AI il contenuto (minuti e account)
 * arriva dalla pagina; per questo computer c'è lo stato del motore.
 */
const { t, te, locale } = useI18n();
const {
	stemEngine,
	chooseStemEngine,
	checkLocalEngine,
	prepareLocalEngine,
	cancelLocalSetup,
} = useStemEngine();

const PYTHON_PAGE = "https://www.python.org/downloads/windows/";
const ENGINES: StemEngine[] = ["local", "lalal"];

const local = computed(() => stemEngine.local);
/** i modelli in uso, uguali a quelli di resources/rx3-bridge/local_stems.py */
const models = computed(() =>
	local.value?.light
		? { vocals: "Kim Vocal 2", drums: "Demucs" }
		: { vocals: "MelBand RoFormer", drums: "Demucs v4 ft" }
);
const device = computed(() =>
	local.value?.device === "cpu"
		? t("stemsPage.local.cpu")
		: t("stemsPage.local.gpu")
);

/** gli errori previsti hanno un nome; gli altri si mostrano come sono */
const failure = computed(() => {
	const text = `stemsPage.local.errors.${stemEngine.error}`;
	return te(text, "en") ? t(text) : stemEngine.error;
});

const percent = computed(() =>
	stemEngine.total
		? Math.min(100, (stemEngine.megabytes / stemEngine.total) * 100)
		: 0
);

const gigabytes = (megabytes: number) =>
	(megabytes / 1000).toLocaleString(locale.value, {
		minimumFractionDigits: 1,
		maximumFractionDigits: 1,
	});
</script>

<template>
	<section class="stem-engine">
		<div
			class="stem-engine__choice"
			role="radiogroup"
			:aria-label="t('stemsPage.engine.label')"
		>
			<button
				v-for="name in ENGINES"
				:key="name"
				role="radio"
				:aria-checked="stemEngine.name === name"
				:class="{ 'is-active': stemEngine.name === name }"
				@click="chooseStemEngine(name)"
			>
				<i class="material-icons" aria-hidden="true">{{
					name === "local" ? "computer" : "cloud_queue"
				}}</i>
				{{ t(`stemsPage.engine.${name}`) }}
			</button>
		</div>

		<div v-if="stemEngine.name === 'lalal'" class="stem-engine__panel">
			<slot />
		</div>

		<div
			v-else-if="stemEngine.name === 'local'"
			class="stem-engine__panel stem-engine__local"
			aria-live="polite"
		>
			<template v-if="stemEngine.error">
				<p class="stem-engine__title">{{ t("stemsPage.local.failed") }}</p>
				<p class="stem-engine__error">{{ failure }}</p>
				<button class="btn btn-primary" @click="checkLocalEngine">
					{{ t("stemsPage.local.retry") }}
				</button>
			</template>

			<p v-else-if="!local" class="stem-engine__row">
				<i class="material-icons spin" aria-hidden="true">sync</i>
				{{ t("stemsPage.local.checking") }}
			</p>

			<template v-else-if="local.state === 'python'">
				<p class="stem-engine__title">{{ t("stemsPage.local.python") }}</p>
				<p>{{ t("stemsPage.local.pythonText") }}</p>
				<div class="stem-engine__row">
					<a class="btn btn-primary" :href="PYTHON_PAGE" target="_blank">
						{{ t("modPage.python.action") }}
					</a>
					<button class="btn btn-flat" @click="checkLocalEngine">
						{{ t("modPage.checkAgain") }}
					</button>
				</div>
			</template>

			<template v-else-if="local.state === 'setup'">
				<p class="stem-engine__title">{{ t("stemsPage.local.setup") }}</p>
				<p>
					{{
						t("stemsPage.local.setupText", {
							size: gigabytes(local.megabytes ?? 0),
						})
					}}
				</p>
				<p v-if="local.light">{{ t("stemsPage.local.light") }}</p>
				<button class="btn btn-primary" @click="prepareLocalEngine">
					{{ t("stemsPage.local.setupAction") }}
				</button>
			</template>

			<template v-else-if="local.state === 'preparing'">
				<div class="stem-engine__row stem-engine__row--spread">
					<p class="stem-engine__title">
						{{ t(`stemsPage.local.stage.${stemEngine.stage}`) }}
					</p>
					<span class="stem-engine__size">{{
						t("stemsPage.local.downloaded", {
							done: gigabytes(stemEngine.megabytes),
							total: gigabytes(stemEngine.total),
						})
					}}</span>
				</div>
				<div class="stem-engine__meter">
					<div :style="{ transform: `scaleX(${percent / 100})` }"></div>
				</div>
				<div class="stem-engine__row stem-engine__row--spread">
					<p>{{ t("stemsPage.local.background") }}</p>
					<button class="btn btn-flat" @click="cancelLocalSetup">
						{{ t("stemsPage.local.cancel") }}
					</button>
				</div>
			</template>

			<template v-else>
				<p class="stem-engine__title stem-engine__row">
					<i class="material-icons stem-engine__ready" aria-hidden="true"
						>check_circle</i
					>
					{{ t("stemsPage.local.ready") }}
				</p>
				<dl class="stem-engine__facts">
					<div>
						<dt>{{ t("stemsPage.short.vocals") }}</dt>
						<dd>{{ models.vocals }}</dd>
					</div>
					<div>
						<dt>{{ t("stemsPage.short.drums") }}</dt>
						<dd>{{ models.drums }}</dd>
					</div>
					<div>
						<dt>{{ t("stemsPage.local.runsOn") }}</dt>
						<dd>{{ device }}</dd>
					</div>
				</dl>
			</template>
		</div>
	</section>
</template>

<style scoped>
.stem-engine {
	margin-bottom: 1.25rem;
}
.stem-engine__choice {
	display: inline-flex;
	gap: 2px;
	margin-bottom: 0.75rem;
	padding: 3px;
	border-radius: 9999px;
	background: var(--secondary-background);
}
.stem-engine__choice button {
	display: inline-flex;
	align-items: center;
	gap: 0.5rem;
	height: 32px;
	min-height: 0;
	margin: 0;
	padding: 0 1rem 0 0.75rem;
	border: 0;
	border-radius: 9999px;
	background: transparent;
	color: var(--muted-foreground);
	font-size: 0.875rem;
	font-weight: 700;
	transition:
		background 120ms ease,
		color 120ms ease;
}
.stem-engine__choice button:hover {
	color: var(--foreground);
}
.stem-engine__choice button.is-active {
	background: color-mix(in srgb, var(--foreground) 14%, transparent);
	color: var(--foreground);
}
.stem-engine__choice .is-active .material-icons {
	color: var(--primary-ink);
}
.stem-engine__choice .material-icons {
	font-size: 18px;
}
/* stessa altezza per tutti e due: cambiando, il resto della pagina sta fermo */
.stem-engine__panel {
	display: grid;
	max-width: 720px;
	min-height: 104px;
}
.stem-engine__local {
	display: flex;
	flex-direction: column;
	align-items: flex-start;
	justify-content: center;
	gap: 0.75rem;
	padding: 1rem 1.25rem;
	border-radius: 8px;
	background: var(--surface);
	color: var(--muted-foreground);
	font-size: 0.875rem;
}
.stem-engine__title {
	color: var(--foreground);
	font-size: 1rem;
	font-weight: 700;
}
.stem-engine__local .btn {
	display: inline-flex;
	align-items: center;
}
.stem-engine__row {
	display: flex;
	align-items: center;
	gap: 0.625rem;
}
.stem-engine__row--spread {
	align-self: stretch;
	justify-content: space-between;
}
.stem-engine__size {
	font-variant-numeric: tabular-nums;
	white-space: nowrap;
}
.stem-engine__meter {
	align-self: stretch;
	height: 4px;
	border-radius: 2px;
	background: color-mix(in srgb, var(--foreground) 12%, transparent);
	overflow: hidden;
}
.stem-engine__meter > div {
	height: 100%;
	background: var(--primary-color);
	transform-origin: left;
	transition: transform 300ms linear;
}
.stem-engine__ready {
	font-size: 20px;
	color: var(--primary-ink);
}
.stem-engine__facts {
	display: flex;
	flex-wrap: wrap;
	gap: 0.5rem 2rem;
	margin: 0;
}
.stem-engine__facts dt {
	font-size: 0.75rem;
}
.stem-engine__facts dd {
	margin: 0;
	color: var(--foreground);
	font-weight: 600;
}
.stem-engine__error {
	max-width: 100%;
	white-space: pre-wrap;
	overflow-wrap: anywhere;
	user-select: text;
}
@media (prefers-reduced-motion: reduce) {
	.stem-engine__meter > div {
		transition: none;
	}
}
</style>
