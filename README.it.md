<p align="center"><img src="packages/app/build/icon.svg" width="112" alt=""></p>

<h1 align="center">RX3 Toolkit</h1>

<p align="center">La tua libreria musicale, gli stems e le mod per la XDJ-RX3, in una sola app.</p>

<p align="center">
<a href="https://github.com/stegilamusic/xdj-rx3-toolkit/releases/latest"><b>Scarica</b></a> &nbsp;|&nbsp;
<a href="#installazione">Installazione</a> &nbsp;|&nbsp;
<a href="#stems">Stems</a> &nbsp;|&nbsp;
<a href="#la-mod">La mod</a> &nbsp;|&nbsp;
<a href="#compilarla-da-sé">Compilarla</a> &nbsp;|&nbsp;
<a href="README.md">English</a>
</p>

<p align="center"><img src="docs/library.webp" width="100%" alt="La libreria: copertine con formato, tonalità e qualità, gli stems di ogni brano e il player in basso"></p>

RX3 Toolkit lavora con la musica **che hai già sul computer**. Non scarica brani e non fa streaming.

## Cosa fa

- **Libreria**: le indichi la cartella della musica. Brani, album, artisti, playlist e preferiti, con BPM, tonalità e un voto alla qualità audio. Trova i duplicati e sposta in una cartella a parte le copie che scegli.
- **Playlist**: le crei nell'app, poi le copi in una cartella o su un disco con un `.m3u8`, oppure esporti tutto come XML di rekordbox.
- **Stems**: separa voce e batteria sul tuo computer, gratis, o con il tuo account LALAL.AI. Il file per la console si prepara da solo.
- **Mod**: scegli i moduli, crei un banco di campioni, aggiungi il tuo logo e scrivi tutto su una chiavetta USB.

In italiano e in inglese. Legge MP3, FLAC, WAV, AIFF, M4A, OGG e Opus.

## Installazione

Prendi il file per il tuo sistema dall'**[ultima versione](https://github.com/stegilamusic/xdj-rx3-toolkit/releases/latest)**.

| Sistema                  | File                                                                   |
| ------------------------ | ---------------------------------------------------------------------- |
| **Windows** 10 o 11, x64 | `Windows-x64-Setup.exe`, o `Windows-x64-Portable.zip` senza installare |
| **macOS**                | `macOS-Apple-Silicon.dmg` o `macOS-Intel.dmg`                          |
| **Ubuntu, Debian, Mint** | `_amd64.deb`                                                           |
| **Altri Linux**, x64     | `Linux-x64.zip`                                                        |

I programmi di installazione non sono firmati, quindi la prima volta Windows e macOS chiedono conferma. Puoi controllarli con `SHA256SUMS.txt`.

La libreria funziona subito. Per stems e mod serve anche **[Python](https://www.python.org/downloads/) dalla 3.10 alla 3.14**: l'app avvisa se manca, e tiene i
pacchetti che installa in una cartella sua.

## Stems

<p align="center"><img src="docs/stems.webp" width="100%" alt="La pagina Stems, con la scelta tra questo computer e LALAL.AI"></p>

- **Questo computer**: gratis, e i brani restano da te. La prima volta scarica PyTorch, audio-separator e i modelli: circa 3,5 GB con una scheda NVIDIA, 600 MB con modelli più leggeri senza. Poi funziona anche senza internet.
- **LALAL.AI**: usa i minuti del tuo account, con la tua chiave. Con l'app LALAL.AI, trascina da questa pagina alla sua finestra i brani a cui mancano gli stems, poi importa quelli pronti.

Ogni brano mostra quali stems ha. Da lì, con un clic, il file preparato va sulla chiavetta, in `RX3_STEMS`. Per suonarli la console ha bisogno della mod.

## La mod

<p align="center"><img src="docs/modules.webp" width="100%" alt="La pagina Mod, con i moduli da scegliere"></p>

<p align="center"><img src="docs/samples.webp" width="100%" alt="La pagina Samples: otto pad colorati, ognuno con l'onda del suo suono, e le impostazioni del primo"></p>

La mod sta sulla chiavetta USB. La console parte con la mod solo se c'è quella chiavetta, e sulla console non si scrive niente: accendila senza e torna come prima.

> [!CAUTION]
> La mod non è ufficiale e può bloccare la console. Questa versione ha girato solo nell'emulatore, con il firmware 1.20. Versioni precedenti sono state provate su una XDJ-RX3 vera, e una volta il suono si è fermato mentre i deck continuavano a suonare: la causa non si conosce ancora. Provala prima a casa, a tuo rischio.

> [!IMPORTANT]
> **Il firmware e la chiave non sono inclusi.** Per preparare la chiavetta serve la chiave della console. Si prende dal pacchetto open source sul sito del
> produttore: lo fa l'app dopo che hai letto e accettato i termini, e la chiave resta sul tuo computer.

## Gli altri progetti

|                                                                     |                                                                                      |
| ------------------------------------------------------------------- | ------------------------------------------------------------------------------------ |
| **[XDJ-RX3 Emulator](https://github.com/stegilamusic/xdj-rx3-emu)** | Fa girare il firmware originale sul computer, con tutta la console disegnata intorno |
| **[XDJ-RX3 Mods](https://github.com/stegilamusic/xdj-rx3-mods)**    | La mod installata da questa app, con il codice e le guide                            |

## Compilarla da sé

Servono Node.js 24 e [pnpm](https://pnpm.io/) 11.

```sh
pnpm install
pnpm start      # compila e apre l'app
pnpm run ci     # controlli, compilazione e test
pnpm make       # pacchetti per il tuo sistema, in release/
```

| Cartella                          | Cosa contiene                                                                                                         |
| --------------------------------- | --------------------------------------------------------------------------------------------------------------------- |
| `packages/app`                    | L'app Electron: file, stems, chiavetta USB                                                                            |
| `packages/ui`                     | L'interfaccia, in Vue                                                                                                 |
| `packages/library`                | Scansione, tag, playlist, XML di rekordbox, LALAL.AI                                                                  |
| `packages/app/resources/rx3-mods` | La mod, copiata dal suo repository. [`SOURCE.json`](packages/app/resources/rx3-mods/SOURCE.json) dice da quale commit |

Non aggiungere firmware, chiavi, musica o stems a segnalazioni e pull request.

## Crediti e licenza

La mod è basata su [XDJ-RX3 Toolkit](https://github.com/Tratosca/rx3-toolkit) di Tratosca. L'interfaccia parte da
[deemix](https://github.com/bambanah/deemix) di bambanah, senza la parte che scarica. BPM e tonalità vengono da
[Essentia.js](https://github.com/MTG/essentia.js), il voto alla qualità da [Can I Mix It?](https://github.com/Tratosca/can-i-mix-it). L'elenco completo è in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

[GPL-3.0](LICENSE.txt). La mod in `packages/app/resources/rx3-mods` è sotto [MPL-2.0](packages/app/resources/rx3-mods/LICENSE).

Progetto indipendente, non affiliato ad AlphaTheta Corporation. XDJ-RX3, Pioneer DJ e rekordbox sono marchi dei rispettivi proprietari.
I brani, gli artisti e le copertine nelle immagini sono stati creati per questo progetto.
