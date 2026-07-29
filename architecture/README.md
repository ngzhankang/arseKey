# Architecture

Design documentation for arseKey. The narrative documents exist in two
languages; `en/` and `zh/` mirror each other file for file.

| Document | English | 中文 |
|---|---|---|
| Architecture overview | [en/README.md](en/README.md) | [zh/README.md](zh/README.md) |
| Modules and state ownership | [en/modules.md](en/modules.md) | [zh/modules.md](zh/modules.md) |
| Client ↔ server flows | [en/flows.md](en/flows.md) | [zh/flows.md](zh/flows.md) |
| Implementation review | [en/evaluation.md](en/evaluation.md) | [zh/evaluation.md](zh/evaluation.md) |
| Design memo | [en/memo.md](en/memo.md) | [zh/memo.md](zh/memo.md) |
| Game specification | [en/game_spec.md](en/game_spec.md) | — |

Language-neutral material lives outside those directories:

- [use-cases/](use-cases/) — UC1–UC11 functional specifications, one file per
  use case. Read only the ones relevant to the task at hand.
- [diagrams/domain-class.md](diagrams/domain-class.md) — the domain class
  diagram, the source of truth for entity relationships and ownership.
- [arch_rough_sketch.png](arch_rough_sketch.png) — the original hand sketch the
  architecture grew out of.
