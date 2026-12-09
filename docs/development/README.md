---
title: Development
nav_order: 2
has_children: true
---

# Development Docs

This section contains technical information for building, testing, and understanding CrossInk.
It is written for software developers who may be new to embedded development.

- [Getting Started](./getting-started.md)
- [Architecture Overview](./architecture.md)
- [Testing and Debugging](./testing-debugging.md)
- [Icon Libraries](./icons.md)
- [Pokémon Module Mechanics](./pokemon-mechanics.md)
- Vạn Quyển (cultivation game): [design](./vanquyen-design.md), [plan](./vanquyen-plan.md),
  [art](./vanquyen-art.md), [art prompts](./vanquyen-art-prompts.md)
- [Build & Flash to X3](./pokemon-x3-build-and-flash.md)
- [Game Ideas for Lua Apps](./game-ideas.md)
- [Reader Speed Ideas](./reader-speed-ideas.md)
- [Flash Size Plan](./flash-size-plan.md)
- [Ideas from unidex](./ideas-from-unidex.md)
- [Metalio E-INK4 Plus (port notes)](./metalio-e-ink4-plus.md)
- [Font Development and Conversion](./font-development.md)
- [Dictionary Development Guide](../dictionary-development.md)
- [File formats](../file-formats.md)
- [Web server endpoints](../webserver-endpoints.md)
- [Plugin Development Guide](./plugin-development.md)
- [EEGO A4 Hardware and Validation](./eego-a4-hardware.md)
- [Picco Hardware and Validation](./picco-hardware.md) (upstream; this fork builds no EEGO or Picco env)
- [Project plan](../../PLAN.md), [UI audit (December 2026)](./ui-audit-2026-12.md),
  [Flash and RAM plan](./memory-optimization-plan.md), [Backlog from inkdesk and the vendor](./inkdesk-backlog.md),
  [Desk mode plan](./desk-mode-plan.md)

If you are new, start with [Getting Started](./getting-started.md).

## Release downloads in this fork

This fork has none of upstream's **Compile Release** / **Prepare language download assets** workflows. A `v*.*.*`
tag push runs `.github/workflows/release.yml`, which builds the firmwares and publishes the release; the language
bundle, SD card assets and apps ZIPs are attached as described in
[the release checklist](../release-checklist.md). SD-card fonts have their own release repo, published by
`release-fonts.yml` (run by hand); the site by `pages.yml`.
