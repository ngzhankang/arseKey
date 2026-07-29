# Domain Class Diagram

## Purpose

This document defines the project's domain model. It is the authoritative reference for the core domain entities, their attributes, relationships, and responsibilities.

When implementing features or modifying business logic:

- Read this diagram before making changes to the domain model.
- Use it to understand entity relationships and ownership.
- Keep implementations consistent with this model unless the user explicitly requests a change.

## Mermaid

```mermaid
classDiagram
    class Player {
        -id: String
        -name: String
        -currentRoomCode: String
    }

    class GameRule {
        -isMonochrome: bool
        -maxDrawingSubmitSeconds: int
        -maxPromptSubmitSeconds: int
    }

    GameRule "1" --o "1" RoomConfig
    class RoomConfig {
        -maxPlayers: int
        -isPublic: bool
        -roomName: String
    }

    Player "1" --> "0..*" Submission
    class Submission {
        <<Interface>>
        -owner: Player
    }

    Drawing ..|> Submission
    class Drawing {
        -content: DrawingContent
    }

    Prompt ..|> Submission
    class Prompt {
        -content: String
    }

    Submission "0..*" --* "1" Thread
    class Thread {
        -submissions: Submission[]
        +getLastSubmission() Submission
        +appendSubmission(submission: Submission)
    }

    class SubmissionType {
        <<Enumeration>>
        DRAWING
        PROMPT
    }

    Thread "1..*" --* "1" GameSession
    GameRule "1" --o "1" GameSession
    Player "1..*" --> "1" GameSession
    class GameSession {
        -rule: GameRule
        -round: int
        -threads: Thread[]
        -players: Player[]
        +getGallery() Thread[]
        +getThreadThisRound(player: Player) Thread
        +getSubmissionTypeThisRound() SubmissionType
        +advanceRound()
    }

    Player "1..*" --o "1" Room
    RoomConfig "1" --* "1" Room
    GameSession "0..1" --* "1" Room
    class Room {
        -config: RoomConfig
        -players: Player[]
        -host: Player
        -isWaiting: bool
        -code: String
        +activeGameSession: GameSession
        +acceptPlayer(player)
        +removePlayer(player)
        +startGame()
        +endGame()
        +appointRandomHost()
    }

    Room "0..*" --* "1" RoomList
    class RoomList {
        -rooms: Room[]
        +getRoom(code) Room
        +getPublicRoomsList() Room[]
    }
```

## Key Concepts

- `Room` owns the players, configuration, and active game session.
- `GameSession` represents one game played within a room.
- Each `GameSession` contains one or more `Thread`s.
- A `Thread` contains a sequence of `Submission`s.
- A `Submission` is either a `Prompt` or a `Drawing`.
- `Player`s participate in a `GameSession` and create `Submission`s.
- `RoomList` manages all active rooms.
