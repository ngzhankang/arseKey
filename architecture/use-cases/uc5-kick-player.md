# Use Case: UC5 - Kick Player

**ID:** UC5
**Name:** Kick Player
**Description:** The host removes a player from the room.
**Actors:** Player (host)
**Triggers:** The host selects a non-host player in the room and chooses the kick option.

**Preconditions:**
- The server is running and reachable.
- The requester is the current host of the room.
- The target player is in the same room.

**Postconditions:**
- The selected player is removed from the room (see Disconnection Handling for round-submission effects).
- The remaining players see the updated room state.

**Error States:**
- The selected player is not removed from the room.
- The room state remains unchanged.

**Main Flow:**
1. The host selects a non-host player in the room.
2. The host chooses the kick option.
3. The client sends the kick request to the server.
4. The server verifies that the requester is the current host and that the target player is still in the room.
5. The server removes the target player, applying Disconnection Handling if a round is in progress.
6. The server notifies the removed player and closes that player's room view.
7. The server broadcasts the updated room state and player list to the remaining players.

**Alternative Flow:**
- **(Target no longer in room):** If the target player has already left or been removed (at step 4), the server rejects the request, refreshes the player list, and shows a message to the host.
- **(Not host):** If the requester is not the current host (at step 4), the server rejects the request.

## Sequence Diagram

```mermaid
sequenceDiagram

    actor Host

    participant Client

    participant Server

    participant Room

    participant GameSession

    participant Thread

    actor Target


    Host ->> Client: 
selectPlayer(target), 
chooseKick()

    Client ->>+ Server: 
kickPlayer(host, target)

    Server ->>+ Room: verify if 
player is host

    Room -->>- Server: 
hostStatus


    alt requester is not host

        Server -->> Client: 
notHostError

        Client -->> Host: 
show(notHostError)

    end


    Server ->>+ Room: find 
player in room

    Room -->>- Server: 
presenceStatus


    alt target no longer in room

        Server -->> Client: 
targetNotFoundError

        Client -->> Host: 
show(targetNotFoundError), 
refresh player list

    end


    alt round in progress

        Server ->>+ GameSession:
getThreadThisRound(target)

        GameSession -->>- 
Server: thread

        Server ->> Thread: 
appendSubmission(empty_submissio
n)

        Note right of Server: 
Disconnection Handling

    end


    Server ->> Room: 
removePlayer(target)

    Server -->> Target: 
notifyKicked(target)

    Server -->>- Client: 
updatedRoomState

    Client -->> Host: show 
updated player list
```
