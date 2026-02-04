---
name: pr-best-practices
description: Create consistent, high-quality GitHub pull requests with GitHub CLI. Use when the user asks to make a PR, open a pull request, or prepare a branch for review.
---

# PR Best Practices

Use this workflow whenever creating a pull request.

## 1) Validate branch and changes

- Confirm current branch is not `main`.
- Check `git status --short` and `git diff --stat` to understand scope.
- If branch does not exist yet, create from `main` using a short feature name.

## 2) Quality gates before PR

- Run the smallest relevant checks first, then full package checks if needed.
- For this ROS 2 workspace, prefer:
  - `colcon build --packages-select <impacted_package>`
  - `. install/setup.bash`
  - `colcon test --packages-select <impacted_package>`
  - `colcon test-result --verbose`
- If tests cannot run in the environment, note exactly why in the PR body.

## 3) Commit discipline

- Stage only intended files.
- Commit with imperative, scoped subject (example: `feat(lan_monitor): add topic QoS summary`).
- Keep unrelated edits out of the PR.

## 4) Push and open PR with GitHub CLI

- Push branch with upstream:
  - `git push -u origin <branch>`
- Create PR with `gh pr create` and include:
  - Clear title (`type(scope): short summary`)
  - Why change is needed
  - What changed (bullet list)
  - Testing evidence (commands + result)
  - Breaking changes / interface updates (topics, params, msgs)
  - Follow-up work (if any)

## 5) Standard PR body template

Use this structure unless the repo has its own template:

```md
## Why
- ...

## What Changed
- ...

## Impacted Packages
- ...

## Testing
- `...`
- Result: ...

## Interface Changes
- Topics:
- Parameters:
- Messages/Services:

## Notes
- ...
```

## 6) Final response to user

- Return PR URL.
- Summarize key changes in 3-5 bullets.
- Call out any risks, skipped tests, or assumptions.
