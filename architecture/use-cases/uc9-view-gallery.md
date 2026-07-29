# Use Case: UC9 - View Gallery

**ID:** UC9
**Name:** View Gallery
**Description:** The player views the completed prompt-drawing threads after the game ends.
**Actors:** Player
**Triggers:** The game enters the gallery phase after the final round ends.

**Preconditions:**

- The server is running and reachable.
- The game in the room has completed all rounds.
- The player is still in the room.

**Postconditions:**

- The player can view the gallery of completed threads for the finished game.
- The gallery remains available until the player leaves the room or the host ends the game (UC11).

**Error States:**

- The gallery cannot be shown or is incomplete.
- The player sees an error message if gallery data cannot be loaded.

**Main Flow:**

1. The system changes the room phase to gallery after the final round completes.
2. The system loads the finished game's threads.
3. The system shows the first thread, including prompts and ASCII drawings in order.
4. The player navigates between threads using next and previous controls.
5. The player continues viewing threads until leaving the room or until the host ends the game.

**Alternative Flow:**

- **(Missing data in a thread):** If some prompts or drawings are missing from a thread (at step 2), the system shows the available items and marks missing steps appropriately.
- **(Gallery load failure):** If the gallery data cannot be loaded (at step 2), the player sees an error message.

## Sequence Diagram

```mermaid
sequenceDiagram

    participant Server

    participant GameSession

    participant Client

    actor Player


    

    Server ->>+ GameSession: 
getGallery()

    GameSession -->>- Server: 
threads


    alt gallery load failure

        Server -->> Client: 
galleryLoadError

        Client -->> Player: 
show(galleryLoadError)

    end


    Server -->> Client: threads

    Client -->> Player: 
showThread(threads[0])


    alt thread missing data

        Client -->> Player: show
available items, mark missing 
steps

    end


    loop until player leaves 
room or gallery ends

        Player ->> Client: 
next() / previous()

        Client -->> Player: 
showThread(threads[i])

    end
```
