# How the Play step should work

Play is step 04 on the Wren × FM-1 page: a list of items beside a drawing of the FM-1. An item with numbered moves plays on the drawing. An item that's only text has nothing to play.

This is the sequence of operation. The test script checks each line of it, and its results are in `results.md`.

## Normal

| Line | When | The page should |
| --- | --- | --- |
| S1 | Play opens for the first time | Open the first item that has moves, and play it. |
| S2 | You open an item with moves | Close the item before it, and play this one from its start. |
| S3 | A move plays | Number it, light the control it's on, say what it does under the drawing, draw a turn the way it goes, and show the FM-1's screen as it is after that move, all in the order of the list. |
| S4 | The last move is done | Wait a moment, then play the item again from its start, until it's closed. |
| S20 | A move is a press, a tap or a turn | Show it as often as the hand does it: a press or a hold goes down once, a tap four times, and a turn swings once. Nothing pulses on its own. |
| S21 | A move is away from the FM-1 | Put a card over the drawing with what to do, in the words of the list, all inside the card. |
| S22 | You go down the list from a new install to a recorded take | Start every item on the screen, and in the state, the one above it leaves. Setup comes first, recording comes after the moves, and the take plays back with no key held and the arp off, so Wren is silent. |
| S5 | You open an item, or scroll the list | Keep the whole drawing in view, with the heading you pressed in sight beside or under it. |

## Off-normal

| Line | When | The page should |
| --- | --- | --- |
| S6 | You open an item with no moves | Stop what was playing, and put the drawing at rest: nothing numbered, nothing lit, Wren's first screen. |
| S7 | You close the open item, midway or not | Do the same. |
| S8 | You click through items quickly | End with only the last one open, and only that one playing. |
| S9 | You leave Play and come back | Stop on leaving. On coming back, play the open item from its start, or rest if it has no moves. |
| S10 | You reload, or arrive by a link to Play | Start as in S1. |
| S11 | The window is a phone's, upright or on its side, or is resized | Keep every item reachable, with nothing cut off and no sideways scrolling, and leave you where you'd scrolled to. |
| S12 | You use only the keyboard | Open, close and play items just as the mouse does. |
| S13 | The device is set to reduce motion | Still show every move, without the pulsing and swinging. |
| S14 | You change the page's colors, or print | Keep every word readable. Print in Paper, then go back to your colors. |
| S15 | You switch to another tab and come back | Carry on in order, with one move lit at a time. |
| S16 | An FM-1 is connected, or its cable is pulled, while an item plays | Send the FM-1 nothing for Play, and keep playing. |
| S19 | The FM-1 isn't as a new install leaves it: another key, the arp already on, another screen up | Say where the drawing starts from, and say in the item what it needs first. |

## On the FM-1

| Line | When | The FM-1 should |
| --- | --- | --- |
| S17 | You do what an item says | Show what the drawing showed, and do what the caption says. |
| S18 | You follow the connection items | Play on an OP-1 Field and an iPad over Bluetooth, and on a computer over USB. |
| S23 | You follow the recording items | Record as notes in a music app, and as sound on the Field's tape. The take plays back without Wren. |
