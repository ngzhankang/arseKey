# Use Case: UC7 - Submit Prompt

**ID:** UC7
**Name:** Submit Prompt
**Description:** The player submits a text prompt for the current round.
**Actors:** Player
**Triggers:** A prompt submission round begins and the prompt input interface is shown.

**Preconditions:**
- The server is running and reachable.
- The player is in a room that is in the prompt submission phase.
- The player has not yet submitted a prompt for this round.

**Postconditions:**
- A prompt value is recorded for the player's assigned thread for this round.
- If the round timer ends while the player is still connected and in the room, the player's current input (which may be blank if nothing was entered) is auto-submitted.
- The value is only forced empty if the player is no longer in the room (see Disconnection Handling).

**Error States:**
- None.

**Main Flow:**
1. The system shows the prompt submission interface.
2. If available, the system shows the last non-blank drawing in the assigned thread.
3. The player enters a prompt.
4. The player submits the prompt before the round timer ends.
5. The server records the prompt for the correct thread.
6. The system shows a waiting message until all players have submitted or the round ends.

**Alternative Flow:**
- **(Timeout, still connected):** If the round timer ends before the player submits, and the player is still connected and in the room (at step 4), the system auto-submits the player's current input as-is (blank if nothing was entered); the server records it and continues.
- **(No longer in room):** If the round timer ends and the player is no longer in the room (at step 4), see Disconnection Handling — the server records an empty prompt.
