# Contributing to Big Splash Golf

Thanks for wanting to help! Bug reports, ideas and pull requests are all welcome.

## Reporting a bug or suggesting something

Open a [GitHub issue](https://github.com/socman1984-hub/BigSplashGolf/issues) or post on the
[Discord](https://discord.gg/YNsyWkCayd). For a bug, say which version you have, what you did and
what happened. For launch monitor problems, the README says which log file to send.

## Before you start on a pull request

* **Small fixes:** go ahead and open one.
* **Anything bigger** (a new feature, a new launch monitor, a change to how something looks or
  plays): ask first in an issue or on Discord. It may already be under way, or not be a fit, and
  nobody wants you to lose a weekend to that.

## What makes a pull request easy to accept

* **One thing per pull request**, without unrelated clean-up or reformatting.
* **Say what it changes, why, and how you tested it.** For launch monitors, say whether you tried
  it with a real device. Add a screenshot if it changes how something looks.
* **No binary files without asking first:** `.dll`, `.exe`, `.lib`, `.uasset`, zips and so on.
  They can't be reviewed like code.
* **Ask before adding a dependency**, and say why it's needed.
* **No telemetry.** The game doesn't send anything about its players, even anonymously.
* **No passwords, keys or personal details** in code, logs or screenshots.
* **AI tools are fine**, but read and test what they wrote. You should be able to explain it.

## Building and testing

* **Course helper and web version** (everything outside `unreal/`): with Node.js 24, run `npm ci`,
  then `npm start`. Run `npm test` before you open the pull request.
* **The Unreal game** (`unreal/`): see section 5 of [unreal/README.md](unreal/README.md). Some
  scenery packs aren't in this repository because their licenses don't allow it, so your build may
  not look quite like the released game.
* **Ball physics** exists twice, in JavaScript and C++, and the two must match. Change both, then
  run `node unreal/tests/physics/parity.mjs`.

## Licenses

By opening a pull request you agree that your contribution is under the license of the part of the
project it changes:

* `unreal/`: Mozilla Public License 2.0 (see [unreal/LICENSING.md](unreal/LICENSING.md))
* Everything else: GNU GPL v3 or later (see [LICENSE](LICENSE))

You keep the copyright on your work. Only send work you have the right to share.

If any of it comes from somewhere else (code, an SDK, a model, a sound, a picture), say where and
under which license. An SDK's terms must allow us to share it with the game.

## What happens next

This is a small project run in spare time, so a review can take a while. You may be asked for
changes, and some pull requests will be turned down even when they're well made, because everything
merged has to be looked after from then on. Merged changes reach players in the next release.
