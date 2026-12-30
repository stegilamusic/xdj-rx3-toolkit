<!-- SPDX-License-Identifier: MPL-2.0 -->
# 📝 Session logging

Writes down what happened, onto the stick, so a bug report has something in it.

Off by default. Tick it when something went wrong and you want to know why — or when you are about to open an issue.

It produces `RX3_RUNTIME/session.txt` at the root of the stick. Read it from your computer; the last line of a good run is:

```text
=== complete ===
```

| Line | What it means |
| --- | --- |
| `=== complete ===` | The run finished. This is what you want to see. |
| `OK: rbp active` | The player was restarted and came back. |
| `nothing to apply: ...` | Everything you picked was already running. Not an error. |
| `STOP: ...` | Something was not as expected, so **nothing was touched**. |
| `FAILED: ...` | Something went wrong partway, and the previous state was put back. |

`RX3_RUNTIME/mod.txt` sits next to it and follows the player while it plays. If the sound goes away, three lines written every five seconds tell where:

| Line | What it means |
| --- | --- |
| `loudest since x1000 = ...` | The loudest the deck above it got, with 1000 as full scale. 0 is a deck that made no sound. |
| `deck 1 stems: INST 100 VOCAL 000 DRUMS 100` | The stems that are on, in percent, written when they change. |
| `output x1000: master ..., headphones ..., booth ...` | What the player hands to each of its outputs. Decks loud and `master 0` means the sound stops in the mixer. All of them loud and a silent room means it stops after the player's software. `late` counts the blocks that came too late, `impossible` and `repaired` the values that are not sound. |
| `output: the sound card is not playing` | The output itself has stopped. The line under it is the system's own state for it. |

The previous run is kept alongside as `session-previous.txt`, because the usual way to check whether a fix worked is to insert the stick again — which would otherwise overwrite the very log you wanted to read.

> [!WARNING]
> **Eject the drive from the RX3. Do not just pull it out.**
> While this module is on, the player keeps that log file open for as long as it is playing. Yanking a FAT stick mid-write is how you lose a folder — and the folder you lose might be your music. This is the entire reason the module is off by default.

Leave it off for normal use and you never have to think about any of that.

---

On `STOP:` or `FAILED:`, delete `autoexec.bin` from the stick before using the player again.
