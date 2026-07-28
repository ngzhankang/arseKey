# Use Case: UC2 - Configure Room

**ID:** UC2
**Name:** Configure Room
**Description:** The host adjusts the room's game settings, maximum players, and visibility.
**Actors:** Player (host)
**Triggers:** The host opens or edits the room configuration while the room is in waiting status (immediately after creation, or after a game has ended via UC11).

**Preconditions:**
- The server is running and reachable.
- The room is in waiting status.
- The requester is the current host of the room.

**Postconditions:**
- The room's configuration (game settings, maximum players, visibility) is updated.
- All players in the room see the updated configuration.

**Error States:**
- The configuration is not updated.
- The host sees an error message and the previous configuration remains in effect.

**Main Flow:**
1. The host opens the room configuration.
2. The host adjusts game settings, maximum players, and/or visibility.
3. The client sends the updated configuration to the server.
4. The server verifies that the requester is the current host.
5. The server validates the configuration.
6. The server updates the room's configuration.
7. The server broadcasts the updated configuration to all players in the room.

**Alternative Flow:**
- **(Invalid configuration):** If the configuration fails validation (at step 5), the server rejects the request and shows an error message to the host; the previous configuration remains in effect.
- **(Not host):** If the requester is not the current host (at step 4), the server rejects the request.
