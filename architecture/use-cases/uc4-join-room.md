# Use Case: UC4 - Join Room

**ID:** UC4
**Name:** Join Room
**Description:** The player joins an existing room.
**Actors:** Player
**Triggers:** The player selects a room from the room list or enters a room code.

**Preconditions:**

- The server is running and reachable.
- The player is connected to the server.
- The player is not currently in another room.

**Postconditions:**

- The player is added to the room's player list.
- The player sees the room view.

**Error States:**

- The player is not added to any room.
- The player sees an appropriate error message and remains on or returns to the room list.

**Main Flow:**

1. The player selects a public room from the room list or enters a room code.
2. The client sends the join request to the server.
3. The server checks that the room exists, is not full, and is not already in progress.
4. The server adds the player to the room.
5. The server updates the room state.
6. The client shows the room view, including room information and player list.

**Alternative Flow:**

- **(Room not found):** If the server does not find a matching room (at step 3), the player sees a room not found error and stays on or returns to the room list.
- **(Room full):** If the room has reached its maximum number of players (at step 3), the player sees a room full error and stays on or returns to the room list.
- **(Game already started):** If the room is already in progress (at step 3), the player sees a game already started error and stays on or returns to the room list.

## Sequence Diagram

```mermaid
sequenceDiagram

    actor Player


    Player ->>+ Client: 
inputRoomCode(code)

    Client ->>+ Server: 
joinRoom(player, code)

    Server ->>+ RoomList: 
getRoom(code)

    RoomList -->>- Server: room

    alt room is null

        Server -->> Client: 
roomNotFoundError

        Client -->> Player: 
show(roomNotFoundError)

    end

    Server ->>+ Room: checks if 
room is full

    Room -->>- Server: whether 
room is full

    alt room is full

        Server -->> Client: 
roomFullError

        Client -->> Player: 
show(roomFullError)

    end


    Server ->>+ Room: checks if 
room is active

    Room -->>- Server: whether 
game is active


    alt room is in the mddle of 
a game

        Server -->> Client: 
roomInGameError

        Client -->> Player: 
show(roomInGameError)

    end



    Server ->> Room: 
acceptPlayer(player)

    Server -->>- Client: room

    Client -->>- Player: 
show(room)
```
