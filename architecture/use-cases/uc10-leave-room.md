# Use Case: UC10 - Leave Room

**ID:** UC10
**Name:** Leave Room
**Description:** A player voluntarily leaves a room they are currently in.
**Actors:** Player
**Triggers:** The player presses the leave room button.

**Preconditions:**
- The server is running and reachable.
- The player is currently a member of the room.

**Postconditions:**
- The player is no longer listed as a member of the room (see Disconnection Handling for round-submission effects).
- If the leaving player was the host and other players remain, another remaining player becomes host.
- If the leaving player was the last player in the room, the room is deleted.

**Error States:**
- None.

**Main Flow:**
1. The player presses the leave room button.
2. The client sends the leave request to the server.
3. The server removes the player from the room's player list, applying Disconnection Handling if a round is in progress.
4. The server updates room ownership if required.
5. The server broadcasts the updated room state and player list to the remaining players.
6. The leaving player exits the room view.

**Alternative Flow:**
- **(Sole player leaves):** If the player is the only member of the room (at step 3), the server deletes the room; no broadcast is sent.
- **(Host leaves, others remain):** If the leaving player is the current host and other players remain (at step 4), the server assigns a new host before broadcasting the updated room state.
