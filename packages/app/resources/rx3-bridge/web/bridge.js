// SPDX-License-Identifier: GPL-3.0-only
//
// La pagina del toolkit cerca il suo Python in window.pywebview.api: qui le
// richieste passano dalla finestra di RX3 Toolkit, che contiene la
// pagina e le manda al processo Python (packages/app/src/rx3-toolkit).

(function () {
	var host = window.parent;

	// tema e lingua sono quelli dell'app
	localStorage.setItem("rx3.theme", "dark");
	localStorage.setItem("rx3.language", localStorage.getItem("locale") || "en");

	async function call(method, args) {
		// gli argomenti devono essere oggetti della finestra che li spedisce
		var plain = host.JSON.parse(JSON.stringify(args));
		try {
			return await host.api.invoke("toolkit:call", method, plain);
		} catch (error) {
			// di un errore di Python interessa l'ultima riga
			throw new Error(String(error.message).trim().split("\n").pop());
		}
	}

	window.pywebview = {
		api: new Proxy(
			{},
			{
				get: function (_, method) {
					return function () {
						return call(method, Array.from(arguments));
					};
				},
			}
		),
	};

	document.addEventListener("DOMContentLoaded", function () {
		window.dispatchEvent(new Event("pywebviewready"));
	});
})();
