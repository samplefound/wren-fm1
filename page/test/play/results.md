# Play's test script and its results

**65 passed, 0 failed, 3 not tested.** Page built 2027-01-02 from 20067c8. The lines S1 to S23 are in `sequence.md`. "Not tested" means only a real FM-1 can show it.

| # | Line | Do this | Expect | Result |
| --- | --- | --- | --- | --- |
| 1 | S1 | Open Play for the first time | "Connect an OP-1 Field" is open and playing, and nothing else is open | pass |
| 2 | S2 | Open every item that has moves, one after another | Each closes the one before and plays from its start | pass |
| 3 | S3 | Watch every move of all 27 items | The number, the lit control, the words, the FM-1's screen and the list agree at every move | pass |
| 4 | S3 | Hold every move to what the firmware's own code was sent to draw that screen (moves.txt) | The same control, turned the same way, in the drawing's data and in the list | pass |
| 5 | S20 | Count every time a button goes down, through one round of every item | As many as it's pressed: once a press or a hold, four for a tap, and long enough to see. A ring leaves once and stays gone, a knob swings once, and nothing blinks | pass |
| 6 | S3 S22 | Watch the screen and the words as the last key of an item is let go, and as each card comes up | The screen shows no key held, as the next item starts, and the words under the drawing are the card's | pass |
| 7 | S21 | Measure every card's words and drawing on a computer's window and a phone's | They fit inside the card | pass |
| 8 | S22 | Go down the list from a new install, keeping count of the arp, HOLD and the screen: each connection, then each recording, the take, and the arp's take | The arp is on where an item needs it and off where it doesn't, every take has chords in it, and the take plays with no key held and the arp off (moves.txt holds the screens) | pass |
| 9 | S9 S20 | Leave Play midway through a press and on a card, open another item from a card, and turn a phone on one | No button stays down and no card stays up, and a turn doesn't stop it | pass |
| 10 | S3 | Look which way each turn's arrow points | Right for a turn, left for a left turn | pass |
| 11 | S3 | Look inside every white box | Something changed there | pass |
| 12 | S3 S19 | Compare every word, note and caption with the ones read against the firmware (words.txt) | No difference | pass |
| 13 | S4 | Watch each item past its last move | It starts over | pass |
| 14 | S4 | Leave one item playing for ten minutes | It still plays one move at a time, in order | pass |
| 15 | S6 | With a move playing, open each of the 5 items that have none | The move stops, and the drawing rests and stays at rest | pass |
| 16 | S6 | From one of those, open an item with moves | It plays from its start | pass |
| 17 | S7 | Close every item midway through a move | The drawing rests and stays at rest | pass |
| 18 | S7 | Close an item and open it again | It plays from its start | pass |
| 19 | S8 | Click all 32 items in a row without a pause, then one more | Only the last is open and playing | pass |
| 20 | S8 | Click one item twenty times quickly | It ends closed and at rest | pass |
| 21 | S9 | Leave Play midway for each other step, and come back | It stops, then plays the open item from its start | pass |
| 22 | S9 | Do the same with a text item open, then with nothing open | The drawing is at rest both times | pass |
| 23 | S10 | Reload midway, then arrive by link and from Welcome | Play starts as it does the first time | pass |
| 24 | S11 | Scroll all of Play at 320 x 640 | Every item can be pressed, and nothing scrolls sideways | pass |
| 25 | S5 | Open items from the top edge at 320 x 640 | The heading you pressed stays in sight | pass |
| 26 | S5 | Open every item from the top down at 320 x 640 | The whole drawing and the heading are in view each time | pass |
| 27 | S11 | Scroll all of Play at 375 x 667 | Every item can be pressed, and nothing scrolls sideways | pass |
| 28 | S5 | Open items from the top edge at 375 x 667 | The heading you pressed stays in sight | pass |
| 29 | S5 | Open every item from the top down at 375 x 667 | The whole drawing and the heading are in view each time | pass |
| 30 | S11 | Scroll all of Play at 390 x 844 | Every item can be pressed, and nothing scrolls sideways | pass |
| 31 | S5 | Open items from the top edge at 390 x 844 | The heading you pressed stays in sight | pass |
| 32 | S5 | Open every item from the top down at 390 x 844 | The whole drawing and the heading are in view each time | pass |
| 33 | S11 | Scroll all of Play at 667 x 375 | Every item can be pressed, and nothing scrolls sideways | pass |
| 34 | S5 | Open items from the top edge at 667 x 375 | The heading you pressed stays in sight | pass |
| 35 | S5 | Open every item from the top down at 667 x 375 | The whole drawing and the heading are in view each time | pass |
| 36 | S11 | Scroll all of Play at 844 x 390 | Every item can be pressed, and nothing scrolls sideways | pass |
| 37 | S5 | Open items from the top edge at 844 x 390 | The heading you pressed stays in sight | pass |
| 38 | S5 | Open every item from the top down at 844 x 390 | The whole drawing and the heading are in view each time | pass |
| 39 | S11 | Scroll all of Play at 932 x 430 | Every item can be pressed, and nothing scrolls sideways | pass |
| 40 | S5 | Open items from the top edge at 932 x 430 | The heading you pressed stays in sight | pass |
| 41 | S5 | Open every item from the top down at 932 x 430 | The whole drawing and the heading are in view each time | pass |
| 42 | S11 | Scroll all of Play at 768 x 1024 | Every item can be pressed, and nothing scrolls sideways | pass |
| 43 | S5 | Open items from the top edge at 768 x 1024 | The heading you pressed stays in sight | pass |
| 44 | S5 | Open every item from the top down at 768 x 1024 | The whole drawing and the heading are in view each time | pass |
| 45 | S11 | Scroll all of Play at 1024 x 768 | Every item can be pressed, and nothing scrolls sideways | pass |
| 46 | S5 | Open items from the top edge at 1024 x 768 | The heading you pressed stays in sight | pass |
| 47 | S5 | Open every item from the top down at 1024 x 768 | The whole drawing and the heading are in view each time | pass |
| 48 | S11 | Scroll all of Play at 1280 x 720 | Every item can be pressed, and nothing scrolls sideways | pass |
| 49 | S5 | Open items from the top edge at 1280 x 720 | The heading you pressed stays in sight | pass |
| 50 | S5 | Open every item from the top down at 1280 x 720 | The whole drawing and the heading are in view each time | pass |
| 51 | S11 | Scroll all of Play at 1600 x 1000 | Every item can be pressed, and nothing scrolls sideways | pass |
| 52 | S5 | Open items from the top edge at 1600 x 1000 | The heading you pressed stays in sight | pass |
| 53 | S5 | Open every item from the top down at 1600 x 1000 | The whole drawing and the heading are in view each time | pass |
| 54 | S11 | Turn a phone on its side and back while a move plays | It plays on, with every item reachable | pass |
| 55 | S11 | On a phone, scroll on past the open item, then shrink and grow the window as an address bar does | You stay where you were | pass |
| 56 | S12 | Tab to an item, open it with Enter and with Space, then close it | It plays, then rests, with the focus on it in plain sight | pass |
| 57 | S13 | Watch every move with Reduce Motion on | Every move is shown, and nothing pulses or swings | pass |
| 58 | S14 | Measure Play's words in Paper | Each stands out from its ground at least 4.5 to 1 | pass |
| 59 | S14 | Measure Play's words in Neon | Each stands out from its ground at least 4.5 to 1 | pass |
| 60 | S14 | Measure Play's words in Phosphor | Each stands out from its ground at least 4.5 to 1 | pass |
| 61 | S14 | Ask to print from Neon and from Phosphor, then cancel | It prints in Paper, and the colors come back | pass |
| 62 | S15 | Hold the page's clock back for five minutes, as a hidden tab does, and let it go | One move is lit at a time, in order | pass |
| 63 | S16 | Count what Play asks of the browser's MIDI while every item is opened | Nothing | pass |
| 64 | S16 | Redraw the page as a pulled cable does, midway through a move | The move plays on | pass |
| 65 | All | Watch for script errors through all of it | None | pass |
| 66 | S17 | Do every item on an FM-1, beside the page | Its screen matches the drawing after each move, and the sound does what the caption says | not tested: needs a real FM-1 |
| 67 | S18 | Follow each connection item with an OP-1 Field, an iPad and a computer | Each plays Wren's chords | not tested: needs a real FM-1 |
| 68 | S23 | Record a take in a music app and on the Field, then play it back | Four chords, as notes in the app and as sound on the tape, with Wren silent | not tested: needs a real FM-1 |
