# Use Case: UC1 - Create Room

**ID:** UC1
**Name:** Create Room
**Description:** The host creates a new room with default settings.
**Actors:** Player (host)
**Triggers:** The player presses the create room button from the main menu.

**Preconditions:**
- The server is running and reachable.
- The player is connected to the server.
- The player is not currently in another room.

**Postconditions:**
- A room exists on the server with a generated room code and default configuration.
- The host is listed as a player in that room.
- The host is shown the room view in waiting status.

**Error States:**
- The room is not created.
- The host sees an error message and is returned to the main menu.

**Main Flow:**
1. The host presses the create room button.
2. The server creates a room with a generated room code, default configuration, and adds the host to it.
3. The client shows the room view, including room information, room code, and player list, in waiting status.

**Alternative Flow:**
- **(Internal error):** If the server fails to create the room (at step 2), the host sees an internal error message and is returned to the main menu.
