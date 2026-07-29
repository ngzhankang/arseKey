# Use Case: UC6 - Start Game

**ID:** UC6
**Name:** Start Game
**Description:** The host starts the game in a room.
**Actors:** Player (host)
**Triggers:** The host presses the start game button in the room.

**Preconditions:**
- The server is running and reachable.
- The requester is the current host of the room.
- The room has at least the minimum required number of players.
- The room is in waiting status.

**Postconditions:**
- The room enters the first prompt submission round.
- All players see the prompt submission interface.

**Error States:**
- The game does not start.
- The host sees an appropriate error message.

**Main Flow:**
1. The host presses the start game button.
2. The client sends the start request to the server.
3. The server verifies that the requester is the current host.
4. The server verifies that the room has enough players and is in waiting status.
5. The server initializes the game state for the room, including round counter, thread assignment, and timers.
6. The server changes the room phase to the first prompt submission round.
7. The server notifies all players.
8. All players see the prompt submission interface.

**Alternative Flow:**
- **(Not enough players):** If the room does not have enough players to start (at step 4), the server rejects the request and shows an error message to the host.
- **(Game already in progress):** If the room is not in waiting status (at step 4), the server rejects the request and shows an error message to the host.
- **(Not host):** If the requester is not the current host (at step 3), the server rejects the request.
