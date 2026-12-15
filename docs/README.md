# Documentation

File Manager's development branch is [`test`](https://github.com/WolffsRoom/FileManager/tree/test). These guides describe that work; the default branch still contains an earlier implementation.

| Start here | What you will find |
| --- | --- |
| [User guide](user-guide.md) | Installation, file operations, media, themes and useful paths. |
| [Project status](status.md) | Published source versus newer test builds, known limitations and validation. |
| [Building](building.md) | VitaSDK/Docker setup, build options, outputs and tests. |
| [Architecture](architecture.md) | Repository map, app/service boundaries and reuse by other projects. |
| [Credits](credits.md) | Foundations, dependencies, references and acknowledgments. |
| [Contributing](../CONTRIBUTING.md) | Bug reports, test results, translations and code contributions. |

## Background installation

The [integration guide](https://github.com/WolffsRoom/FileManager/blob/test/docs/integracao-instalacao-livearea.md) explains the published local install queue, self-update receipts, ownership and recovery. It is written in Portuguese and identifies unfinished download integrations separately.

The companion [LiveAreaPlus repository](https://github.com/WolffsRoom/LiveAreaPlus) documents the evolving shared service. Use matching producer/service revisions; do not combine assumptions from different snapshots.

## Development notes

Existing dated files in `docs/` record individual fixes, investigations and hardware-test plans. They remain in place so older links work. They are historical evidence, not a replacement for the current [status page](status.md), and may describe superseded experiments.

The `docs/superpowers/` directory contains internal design and implementation plans. A plan or proposed capability is not proof that the feature is shipped or validated.
