// SPDX-License-Identifier: GPL-3.0-only
//
// Adatta la pagina del toolkit all'app. Gira prima degli script del
// toolkit, che collegano solo ciò che trovano nella pagina.

(function () {
	var LAST_DRIVE = "rx3.app.drive";
	var nav = document.querySelector("nav");

	// lingua e aspetto li decide l'app
	document.getElementById("tab-settings").remove();
	window.addEventListener("storage", function (event) {
		if (event.key === "locale") window.i18n.setLanguage(event.newValue || "en");
	});

	// Gli stems hanno già la loro pagina nell'app, che li copia sulla chiavetta:
	// qui non c'è una seconda sezione.
	document.getElementById("tab-stems").remove();
	var toStems = document.querySelector("#installation [data-go='stems']");
	toStems.removeAttribute("data-go");
	toStems.addEventListener("click", function () {
		window.parent.location.hash = "#/stems";
	});
	document
		.getElementById("job-next")
		.addEventListener("click", function (event) {
			if (event.currentTarget.dataset.destination !== "stems") return;
			event.stopImmediatePropagation();
			window.parent.location.hash = "#/stems";
		});
	var assets = document.getElementById("installation-assets");
	new MutationObserver(function () {
		var hidden = ["nav.stems", "install.stemsOutput", "stems.quality"].map(
			function (key) {
				return window.i18n.t(key);
			}
		);
		assets.querySelectorAll("dt").forEach(function (term) {
			if (hidden.indexOf(term.textContent) < 0) return;
			term.nextElementSibling.remove();
			term.remove();
		});
	}).observe(assets, { childList: true });

	// le schede stanno in riga: le frecce sono sinistra e destra
	nav.setAttribute("aria-orientation", "horizontal");
	nav.addEventListener("keydown", function (event) {
		var step = { ArrowLeft: -1, ArrowRight: 1 }[event.key];
		var tabs = Array.from(nav.querySelectorAll("button"));
		var at = tabs.indexOf(document.activeElement);
		if (!step || at < 0) return;
		event.preventDefault();
		var next = tabs[(at + step + tabs.length) % tabs.length];
		next.focus();
		next.click();
	});

	// la chiavetta si sceglie nel riquadro che la descrive, non accanto al titolo
	var drive = document.getElementById("drive-path").parentElement;
	var card = drive.parentElement;
	drive.append(
		card.querySelector("[data-t='ui.destinationHelp']"),
		document.getElementById("drive-choose")
	);

	// Un'attività si segue e si annulla nella striscia in basso: la finestra con
	// l'elenco non serve, perché ce n'è sempre una sola.
	var tasks = document.getElementById("tasks-dialog");
	tasks.showModal = function () {
		window.rx3.watchJob();
		tasks.dispatchEvent(new Event("close"));
	};
	// lo stesso testo non si ripete ("Done", "Done")
	var message = document.getElementById("job-message");
	var detail = document.getElementById("job-detail");
	new MutationObserver(function () {
		detail.hidden = detail.textContent === message.textContent;
	}).observe(message.parentElement, { childList: true, subtree: true });
	// può averla avviata la pagina Stems dell'app
	window.addEventListener("toolkitshow", async function () {
		var job = window.rx3 && (await window.rx3.ask("job_status"));
		if (job && job.state === "running") window.rx3.watchJob();
	});

	// si riapre con l'ultima chiavetta usata, se è collegata
	window.addEventListener("rx3drive", function (event) {
		localStorage.setItem(LAST_DRIVE, event.detail.path);
		// la stessa chiavetta vale per la pagina Stems
		window.parent.api.invoke("stems:useDrive", event.detail.path);
	});
	var connection = document.getElementById("connection");
	var opened = new MutationObserver(async function () {
		if (!connection.hidden) return;
		opened.disconnect();
		var last = await window.parent.api.invoke(
			"toolkit:drive",
			localStorage.getItem(LAST_DRIVE)
		);
		if (last) await window.rx3.useDrive(last);
	});
	opened.observe(connection, { attributeFilter: ["hidden"] });

	// l'app passa a un'altra pagina: gli ascolti si fermano
	window.addEventListener("toolkithide", function () {
		document.getElementById("samples-stop").click();
	});
})();
