# Use Case: UC11 - End Game

**ID:** UC11
**Name:** End Game
**Description:** The host ends the current game, at any point, and returns the room to the waiting lobby.
**Actors:** Player (host)
**Triggers:** The host presses the end game (or return to lobby / play again) button.

**Preconditions:**
- The server is running and reachable.
- The room currently has a game in progress or is in the gallery phase.
- The requester is the current host of the room.

**Postconditions:**
- The room returns to waiting status.
- The current game's state is cleared.
- Room membership is unchanged.

**Error States:**
- None.

**Main Flow:**
1. The host presses the end game button.
2. The client sends the request to the server.
3. The server verifies that the requester is the current host.
4. The server halts the current game, discarding any in-progress round data.
5. The server sets the room status to waiting.
6. The server broadcasts the updated room state to all players.
7. All players see the lobby view.

**Alternative Flow:**
- **(Not host):** If the requester is not the current host (at step 3), the server rejects the request.
