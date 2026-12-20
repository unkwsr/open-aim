# SignPath artifact configurations

Copies of the two artifact configurations of the SignPath project `open-aim`. SignPath reads its own copy
([app.signpath.io](https://app.signpath.io) > project `open-aim` > Artifact configurations), so change both together.

| Slug | File | Signs |
| --- | --- | --- |
| `app-files` | [app-files.xml](app-files.xml) | `openVaim.exe` and `aimval-engine.exe`, before they go into the setup and the quick update |
| `installer` | [installer.xml](installer.xml) | `openVaim-Setup.exe` |

Only files built here are signed. Microsoft's C++ runtime DLLs keep Microsoft's signature, and Electron's own DLLs stay as they are.
The workflow is [windows-installer.yml](../.github/workflows/windows-installer.yml); the steps are in [release-updates.md](../docs/release-updates.md).
