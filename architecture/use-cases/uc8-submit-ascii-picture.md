# Use Case: UC8 - Submit ASCII Picture

**ID:** UC8
**Name:** Submit ASCII Picture
**Description:** The player creates and submits an ASCII drawing for the current round.
**Actors:** Player
**Triggers:** A drawing round begins and the drawing input interface is shown.

**Preconditions:**
- The server is running and reachable.
- The player is in a room that is in the drawing phase.
- The player has not yet submitted a drawing for this round.

**Postconditions:**
- A drawing value is recorded for the player's assigned thread for this round.
- If the round timer ends while the player is still connected and in the room, the player's current drawing (which may be blank if nothing was drawn) is auto-submitted.
- The value is only forced blank if the player is no longer in the room (see Disconnection Handling).

**Error States:**
- None.

**Main Flow:**
1. The system shows the ASCII drawing interface.
2. If available, the system shows the last non-empty prompt assigned to the player for this round.
3. The player creates an ASCII drawing.
4. The player submits the drawing before the round timer ends.
5. The server records the drawing for the correct thread.
6. The system shows a waiting message until all players have submitted or the round ends.

**Alternative Flow:**
- **(Timeout, still connected):** If the round timer ends before the player submits, and the player is still connected and in the room (at step 4), the system auto-submits the player's current drawing as-is (blank if nothing was drawn); the server records it and continues.
- **(No longer in room):** If the round timer ends and the player is no longer in the room (at step 4), see Disconnection Handling — the server records a blank drawing.


## Sequence Diagram

```mermaid
sequenceDiagram

    actor Player

    participant Client

    participant Server

    participant GameSession

    participant Thread

    participant Room

    participant Timer


    Client ->>+ Server: 
getSubmissionTypeThisRound()

    Server ->>+ GameSession: 
getSubmissionTypeThisRound()

    GameSession -->>- Server: 
type

    Server -->>- Client: type

    Client -->> Player: 
showSubmissionInterface(type)


    Client ->>+ Server: 
getLastSubmission(player)

    Server ->>+ GameSession: 
getThreadThisRound(player)

    GameSession -->>- Server: 
thread

    Server ->>+ Thread: 
getLastSubmission()

    Thread -->>- Server: 
submission

    Server -->>- Client: 
submission


    alt submission is not empty

        Client -->> Player: 
showPreviousSubmission(submissio
n)

    end


    alt player leaves during the
round

        Server ->> Thread: 
appendSubmission(empty_submissio
n)

        Server ->> Room: 
removePlayer(player)

    end


    Server -)+ Timer: 
startTimer()

    Player ->> Client: 
inputDrawing(drawing)


    alt timeout

        Timer --)- Server: 
timeout

        Server ->>+ Client: 
forceSubmission()

        Client ->> Player: 
showTimeout()

        Client -->>- Server: 
drawing

        Server ->> Thread: 
appendSubmission(drawing)

    end


    Player ->> Client: 
submitDrawing()

    Client ->>+ Server: 
submitDrawing(player, drawing)

    Server ->> Thread: 
appendSubmission(drawing)
```
