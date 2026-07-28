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

    ...
```

## Key Concepts

- `Room` owns the players, configuration, and active game session.
- `GameSession` represents one game played within a room.
- Each `GameSession` contains one or more `Thread`s.
- A `Thread` contains a sequence of `Submission`s.
- A `Submission` is either a `Prompt` or a `Drawing`.
- `Player`s participate in a `GameSession` and create `Submission`s.
- `RoomList` manages all active rooms.
