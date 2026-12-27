# Claude plugins

Plugins and skills for Claude, each in its own folder under `plugins/`.

| Plugin | What it does |
|---|---|
| [switch-homebrew](plugins/switch-homebrew) | Builds, ports, tests and packages games for Nintendo Switch homebrew |

## Install

In Claude Code:

    /plugin marketplace add hungdohuy/claude-plugins
    /plugin install switch-homebrew@hungdohuy-plugins

To get a newer version later: `/plugin marketplace update hungdohuy-plugins`, then `/plugin update switch-homebrew@hungdohuy-plugins`.

## Add another plugin

1. Make `plugins/NAME/.claude-plugin/plugin.json` with a name, a version and a description.
2. Put each skill in `plugins/NAME/skills/SKILL-NAME/SKILL.md`, with its scripts and files beside it.
3. Add the plugin to the list in `.claude-plugin/marketplace.json` and to the table above.
4. Check it with `claude plugin validate .`

Raise the `version` in `plugin.json` with every change, so installed copies are updated.

## License

[MIT](LICENSE). One exception: the public root certificates in `switch-homebrew` (`assets/online/roots.h`) come from Mozilla's list and stay under the
[Mozilla Public License 2.0](https://www.mozilla.org/MPL/2.0/).
