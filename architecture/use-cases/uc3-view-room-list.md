# Use Case: UC3 - View Room List

**ID:** UC3
**Name:** View Room List
**Description:** The player views the list of public rooms that can be joined.
**Actors:** Player
**Triggers:** The player opens the room list page.

**Preconditions:**
- The server is running and reachable.
- The player is connected to the server.
- The player is not currently in another room.

**Postconditions:**
- The player sees the current list of joinable public rooms.

**Error States:**
- The room list is not shown.
- The player sees an error message.

**Main Flow:**
1. The player opens the room list page.
2. The client requests the current public room list from the server.
3. The server returns the current public rooms.
4. The client shows the available rooms.

**Alternative Flow:**
- **(Unable to load room list):** If the server cannot provide the room list (at step 3), the client shows an error message and remains on the current page.
