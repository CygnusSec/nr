<!--
Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)

SPDX-License-Identifier: GPL-2.0-only
-->

# AGENTS.md

Guidance for AI agents working on 5G-LENA, the nr module of ns-3. It adds to the
`AGENTS.md` of ns-3 and to [doc/development-guidelines.md](doc/development-guidelines.md),
and takes precedence over the former where they differ.

## Before committing

Do all of the following, in this order, and commit only when each one passes. A step that
cannot be done is reported to the user, not skipped silently.

1. **Build and test.** Build with tests enabled and run the test suites of the code
   that changed, at every commit of the series and not only at its tip.
2. **A fix comes with its test.** A commit that fixes a bug adds, in the same commit, a
   test that reproduces the setup in which the bug appeared. Check that the test fails
   without the fix. A test suite stops at its first failing case, so check one fix at a
   time.
3. **Formatting.** From the ns-3 root, run
   `python3 utils/check-style-clang-format.py --fix contrib/nr/<files>` on every text file
   of the commit, then again without `--fix` to confirm it is clean. Do not call
   `clang-format` directly.
4. **Notes and documentation.** A change of interface or of behaviour has its entry in
   `CHANGES.md`, a new feature or a bug fix its entry in `RELEASE_NOTES.md`, and a
   feature its documentation in `doc/source`, all in the commit that makes the change.
5. **Commit messages.** Follow "Commit message format" in
   [doc/development-guidelines.md](doc/development-guidelines.md) and run
   `tools/check-commit-message/check-commit-message.py`, which checks the commits that are
   not in the upstream `master`. The prefix is the one the script expects for the files
   of the commit. A paragraph of the body is a single line. The message states every
   change of interface, convention or modelling assumption of the commit.
6. **Triage.** Review the commits against
   [tools/mr-triage/review-rules.md](tools/mr-triage/review-rules.md), the rules the
   `mr-triage` CI job applies to a merge request: one topic per merge request, no text
   that refers to earlier code, readable constructs, messages that match the code, short
   notes. Do the review yourself, with those rules and the range of commits; do not send
   it to the model server of the CI job. Fix what it finds in the commit that introduced
   it.

## Splitting into merge requests

When the triage says the commits cover several topics, propose the split to the user:
each merge request with its title, its commits and the order to merge them in. Do not
create branches, push, or open merge requests until the user confirms the split.
