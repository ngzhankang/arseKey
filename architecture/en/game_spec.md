ASCII "Draw and guess" game feature set

Basic constrains: Terminal UI(or stylish, in principle), minimalist, flat and clear in graphical design. Implement in C.

# Multiplayer basis:
- Centralized server + clinet model
- Game rooms can be created, 4-16 player size?
- Player may create public or private rooms

# Account and Profile:
- Account reg and player profile database
- May allow use of different info for account(Pure name, email, GPG key?)
- Configurable POW mining to prevent account reg dos attack

# Core features of the game:
- TUI Ascii art canvas
Canvas with common tools for drawing.
Refers:
https://www.asciiart.eu/ascii-draw-studio/app
- User profile keeping
- (possible) Social features, like player profile pages, friends, records

- Multiplayer room
Like most similire games. Mutiple rules, can be configured when the room is created.

# Game design ideas:
- different gamerules(On drawing itself):
eg Canvas size(From 60*200 large canvas to 4*4 or even single line), Color rules(From full color to monochrome, or palette based), character sets(From Full ASCII or even full UNICODE, to a small subset only, like "<>\|-_,.:" "0Oo" "123" only) , time limit,
- Different gamerules(On multiplayer game design):
- User can upload custom ruleset and prompt set to customize gameplay
-

# Libs:
- TUI display and interaction lib
- TUI layout lib
- 
- Ascii canvas lib
- 

# Dev pirority
- P0:
TUI infra
Canvas(basic)
Game room(for a basic playthrough)
reg and login(very basic)

- P1:
User profile(basic)
Basic canvas useability tools
proper reg
auth
a bit more game modes

- P2:
Actual deployable on cloud server

# Build Target
- Main Server
- Auth Server
- Clinet





                           ┌───────────────┐
                           │ Input Backend │
                           └───────┬───────┘
                                   │ InputFrame
                                   ▼
┌──────────────────────────────────────────────────────────────┐
│                         Client Shell                         │
│                                                              │
│  F1-F9 Router                                                │
│                                                              │
│  [F1] [F2] [F3] [F4] [F5] [F6] [F7] [F8] [F9]             │
│                    persistent page slots                     │
│                                                              │
│  Overlay Stack     Global Status      Shell Commands         │
└──────────────┬──────────────────────────────┬────────────────┘
               │                              │
       ┌───────▼─────────┐            ┌───────▼──────────┐
       │ Offline Domain  │            │  Online Domain   │
       │                 │            │                  │
       │ Documents       │            │ Server Browser   │
       │ Local Canvas    │            │ Lobby            │
       │ Local Persona   │            │ Game Room        │
       │ Prompt Sets     │            │ Online Account   │
       └───────┬─────────┘            └───────┬──────────┘
               │                              │
       ┌───────▼─────────┐            ┌───────▼──────────┐
       │ Local Storage   │            │ Network Session  │
       │ SQLite / Files  │            │ TLS / Protocol   │
       └─────────────────┘            └──────────────────┘

┌──────────────────────────────────────────────────────────────┐
│                         Page Surfaces                        │
│                                                              │
│ Active F-page + optional PTY plane + overlays                │
└──────────────────────────────┬───────────────────────────────┘
                               ▼
┌──────────────────────────────────────────────────────────────┐
│                          Compositor                          │
└──────────────────────────────┬───────────────────────────────┘
                               ▼
┌──────────────────────────────────────────────────────────────┐
│                    Terminal / Window Backend                 │
└──────────────────────────────────────────────────────────────┘