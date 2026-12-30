import { contextBridge, ipcRenderer } from "electron";

// Expose protected methods that allow the renderer process to use
// the ipcRenderer without exposing the entire object
contextBridge.exposeInMainWorld("api", {
	send: (channel, data) => {
		// whitelist channels
		const validChannels = [
			"openStemsFolder",
			"stems:dragMissing",
			"app:setTheme",
			"app:setLanguage",
		];
		if (validChannels.includes(channel)) {
			ipcRenderer.send(channel, data);
		}
	},
	receive: (channel, func) => {
		const validChannels = [
			"library:scanProgress",
			"library:changed",
			"library:reachability",
			"playlists:changed",
			"stems:createProgress",
			"stems:createStart",
			"stems:createEnd",
			"stems:localProgress",
			"stems:scanProgress",
			"stems:importProgress",
			"stems:missingChanged",
			"stems:driveProgress",
			"stems:reachability",
			"toolkit:setupProgress",
		];
		if (validChannels.includes(channel)) {
			// Deliberately strip event as it includes `sender`
			ipcRenderer.on(channel, (event, ...args) => func(...args));
		}
	},
	invoke: (channel, ...args) => {
		const validChannels = [
			"app:getVersion",
			"library:scan",
			"library:watch",
			"library:duplicates",
			"library:moveDuplicates",
			"library:selectFolder",
			"library:getFolder",
			"library:setFolder",
			"library:removeTrack",
			"stems:getMissingFolder",
			"stems:getReachability",
			"stems:openMissingFolder",
			"library:getTracks",
			"library:extractCover",
			"library:getCover",
			"library:openInFolder",
			"library:readAudio",
			"library:saveAnalysis",
			"library:saveQuality",
			"library:setFavorite",
			"playlists:list",
			"playlists:create",
			"playlists:rename",
			"playlists:setTracks",
			"playlists:addTracks",
			"playlists:delete",
			"playlists:setCover",
			"playlists:clearCover",
			"artists:savePhoto",
			"playlists:getFolder",
			"playlists:selectFolder",
			"playlists:export",
			"playlists:exportRekordbox",
			"playlists:openFolder",
			"stems:getSettings",
			"stems:setApiKey",
			"stems:selectFolder",
			"stems:selectRx3StemsFolder",
			"stems:selectLalalImportFolder",
			"stems:importFromLalal",
			"stems:selectUsbPath",
			"stems:getPresence",
			"stems:create",
			"stems:createRole",
			"stems:getLalalLimits",
			"stems:setEngine",
			"stems:localStatus",
			"stems:localSetup",
			"stems:localSetupCancel",
			"stems:localCancel",
			"stems:scanAndPrepare",
			"stems:getFolderStats",
			"stems:exportToUsb",
			"stems:getDrive",
			"stems:useDrive",
			"stems:copyToDrive",
			"stems:cancelDriveCopy",
			"toolkit:status",
			"toolkit:setup",
			"toolkit:call",
			"toolkit:drive",
		];
		if (validChannels.includes(channel)) {
			return ipcRenderer.invoke(channel, ...args);
		}
	},
});
