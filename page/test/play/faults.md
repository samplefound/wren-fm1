# Faults found on the page, and how each was closed

A fault closes only after a retest. "Script" is `script.js`, "installer test" is `page/test/generate.py`. Both fail on the page as it was before the fix, or were written to.

| # | Found by | Fault | Fix | Retested by |
| --- | --- | --- | --- | --- |
| 1 | Use | Opening an item with no moves left the last one playing. Closing an item did too. | The drawing follows the one open item, and rests when it has no moves or none is open. | Script, S6 and S7 |
| 2 | First critic | On a phone held sideways the drawing covered the whole list. | The drawing sits beside the list there. | Script, S11 |
| 3 | First critic | "Installed" and "Restored" stayed up after they stopped being true, and the backup tick carried over to another FM-1. | Another job or another FM-1 clears them. | Installer test, leftovers |
| 4 | First critic | The button didn't fill while it wrote. | It fills. | Installer test, leftovers |
| 5 | First critic | Shape the arp and Set the tempo began with a press that can turn the arp off. | Each says when to skip that press, and shows the screen before and after it. | Script, S3, and `tools/screens/play.sh` |
| 6 | First critic | The page didn't say how to connect an OP-1 Field or a computer. | An item for each. | Read against README.md |
| 7 | First critic | Opening an item could hide its heading behind the drawing or off the top. | The page scrolls it back into sight, with the whole drawing. | Script, S5 |
| 8 | First critic | With Reduce Motion on, only the last move of each item was shown. | Every move shows, without the pulsing. | Script, S13 |
| 9 | First critic | The page didn't say the FM-1's screen stays dark during a write. | The caption and If a write stops say so. | Installer test, leftovers |
| 10 | Second critic | Two knobs on Choose the kind of chords were drawn turning right, where they were already at their last stop, so copying the drawing did nothing. | A turn to the left is drawn and listed as one. | Script, S3, against `moves.txt` |
| 11 | Second critic | After a restore the page didn't notice the FM-1 being unplugged, and "Restored" was still up for the next one. | The page watches the FM-1's port once a job has closed its link. | Installer test, leftovers |
| 12 | Second critic | Turn the arp on could end with the arp off, and two other ARP items didn't say the arp must be on to hear a change. | Each says so. | Script, S3 and S19, against `words.txt` |
| 13 | Second critic | Nothing said the drawing starts from a new install, so a chord could differ from yours. | The line under Play says it. | Script, S19 |
| 14 | Second critic | The script passed a page with a wrong control, screen, caption or missing note, since it compared the page with itself. | It now holds the page to what the firmware's code did (`moves.txt`) and to words read against the firmware (`words.txt`). | Planted faults, each of which now fails it |
| 15 | Second critic | The green square before Installed sat on a line of its own. | It sits beside the word. | Seen on the page |
| 16 | Coordinator, Frank's critics | Nothing said Wren hasn't been tried on the newer FM-1s, which have another memory chip. | The first install's warning, a line under it and the README say so, with how to tell which chip an FM-1 has. | Installer test, new user |
| 17 | Coordinator, Frank's critics | The page warned of a recovery tool and never named one. | The way back names it, with when a USB cable is enough and when it needs a board. | Installer test, new user |
| 18 | Frank's critics | Over stock, Neon showed as picked but wasn't sent, so an earlier Wren's color could come up. | It's sent. | Installer test, leftovers |
| 19 | Frank's critics | A first install cut off and finished from update mode was treated as an update, after a reload too. | The page remembers it was a first install until it's done. | Installer test, resume |
| 20 | Frank's critics | In update mode after any other write, Neon showed as picked though the page can't know the color. | None shows as picked. | Installer test, resume |
| 21 | Frank's critics | The step ticks for Back up and Install stayed on for a second FM-1. | They go with the first one. | Installer test, leftovers |
| 22 | Frank's critics | Printing from a dark scheme gave pale words on white. | It prints in Paper and goes back. The test fakes the browser's print events; nothing has been printed. | Script, S14 |
| 23 | Frank's critics | A phone's address bar coming and going could throw a reader back to the open item. | Never on this page. The script now holds it. | Script, S11 |
| 24 | Second critic | The page called M-VAVE's newer stock firmware, V16, someone's custom firmware, and sent its owner to V15 with no word that it's untried or that V16 can't come back from here. | V16 is named wherever the page speaks of the FM-1, in What you need, the first install's warning, a line of its own and the README. Nothing installs over it, and the question before V15 says what's untried. | Installer test, errors |
| 25 | Second critic | For an FM-1 that stopped taking updates, the page pointed to steps that only fit one that won't start. | It links the recovery guide's own section for that, and says it hasn't been tried with Wren. | Read against the guide |
| 26 | Second critic | The recovery tool sounded as if it needed only a cable, and M-Flasher was never linked. | It says what the tool runs on, links the illustrated guide, and links M-Flasher. | Installer test, new user |
| 27 | Second critic | Installed stayed up beside another FM-1 waiting in update mode. | It goes. | Installer test, resume |
| 28 | Frank's critic | A V15 restore over V16, or over someone else's firmware, that was cut off could be finished by installing Wren, which puts Wren over the old firmware. | Only Restore original V15 finishes it, after a reload too, and Install says so. | Installer test, resume |
| 29 | Frank's critic | "Hasn't been tried" read as if nobody had, and a V16 owner wasn't told that a full copy of the chip protects them, or where to look if presets come out garbled. | Each says so. | Installer test, errors and resume |
| 30 | Second critic | In update mode the page warned only about a stopped V15 restore, so after another tool's write stopped it said installing Wren would finish it. After a cut-off first install the question gave no warning at all. | It says to go on only if it was Wren's install or update that stopped, and to restore V15 first after anything else. The question always says it, and the one before V15 says what can't be put back. | Installer test, resume |
| 31 | Second critic | Going from other custom firmware to V15 said nothing about garbled presets, and the page promised the guide could fix them. | It says so for any firmware, and the guide has fixes to try. | Installer test, errors |
| 32 | Frank's guide, compared | A press pulsed over and over, so one push looked like many. | A button goes down and up once, a tap four times, and a turn swings once. | Script, S20 |
| 33 | Frank's guide, compared | Nothing showed how to record Wren or play the take back without Wren. | Record on a computer, Record on an OP-1 Field, Play the take without Wren, Record the arp. | Script, S22 |
| 34 | Builder | Items started where the drawing liked, not where the one above left the FM-1. The connection steps were text at the end of the list's own order. | The firmware's code plays the whole list in one sitting, and the page is held to it move by move. The connections come first, and they move. | Script, S3 and S22 |
| 35 | Builder | Shape the arp and Set the tempo pressed ARP first. Right after Turn the arp on, that press turns the arp off. | The press is gone, and the note says what to have up. | Script, S3 |
| 36 | Third critic | Nothing said that a turn is heard only at the next key, right after black keys that change a held chord at once. A newcomer turning knobs heard nothing. | Each item says when you'll hear it. | Script, words |
| 37 | Third critic | An iPad's reader was sent to the computer's USB item before recording, and the take's item left the iPad out. | Both name the iPad. | Script, words |
| 38 | Third critic | The press check passed copies where a ring pulsed four times, a knob swung three times, a ring came back, or a button went down for 1 ms. | It reads what each ring, knob and button runs, and how long a button is down. All four copies fail it. | Script, S20 |
| 39 | Third critic | This page can hold the FM-1's MIDI port, which on some computers keeps a music app from opening it. | The computer's item says to reload the page. Read from the code, not tried on Windows. | Read |
| 40 | Third critic | The drawn screen kept a key lit after it was let go, and a card came up over the last move's words. | Both change on time. | Script, S3 S22 |
| 41 | Third critic | Nothing said the FM-1 keeps one Bluetooth MIDI connection at a time, and the Field's item didn't say where its list is. | Both said. The list is under COM, from the owner's own test. | Script, words |

## Left as they are

- A V15 restore over other firmware that got no answer counts as cut off until an FM-1 that isn't in update mode connects. Install stays blocked meanwhile, and restoring V15 is the way on.
- The page can't tell which firmware an FM-1 in update mode had. After another FM-1 was connected in between, or in a new tab, it warns before Install and doesn't block it.

- Reload the page, then connect another FM-1: Back up still shows as done, since nothing tells two FM-1s apart. The box before a write is empty, so nothing is written on the strength of it.
- Cut off a first install, connect another FM-1, then finish the first: Neon isn't sent. No color shows as picked, so the page doesn't claim one.
