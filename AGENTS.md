# Repository Guidelines

## Project Structure & Module Organization
This workspace follows the default ROS 2 layout: each package lives under `src/<package_name>` with its own `CMakeLists.txt`, `package.xml`, and `include/<package_name>` plus `src/` directories. Shared launch files or params should go in `launch/` and `config/` folders inside the package that owns them. The workspace root produces `build/`, `install/`, and `log/` artefacts after a build; never edit these manually. Keep new packages narrowly scoped (e.g., `lan_chat`, `lan_bridge`) so `colcon` selectors stay meaningful. Example: `lan_chat` exposes reusable logic in `include/lan_chat/chat_node.hpp` + `src/chat_node.cpp`, while `src/chat_node_main.cpp` only wires up `main()`; tests sit under `test/`.

## Build, Test, and Development Commands
- `colcon build --packages-select <package>`: configure & build one package; omit the flag to build everything.
- `. install/setup.bash`: source the overlay so `ros2 run`/`colcon test` inherit `LD_LIBRARY_PATH` and discoverment.
- `ros2 run <package> <node> --ros-args ...`: execute a node locally, overriding params/topics as needed.
- `colcon test --packages-select <package> && colcon test-result --verbose`: run unit/integration tests (e.g., `chat_node_test`); expect to source the overlay first.

## Coding Style & Naming Conventions
Use ROS 2 C++ guidelines: 2-space indentation, braces on their own line for type/function definitions, `snake_case` variables, `UpperCamelCase` classes, and `lowercase_with_underscores` topic/service names. Mirror directory names in namespaces (e.g., `namespace lan_chat`). Place headers in `include/<package>` and keep public APIs minimal. Since this workspace is for learning (not production), sprinkle concise inline comments when design patterns or non-obvious constructs appear (e.g., note why `std::jthread` is used for RAII shutdown) so readers can connect the dots. Default to modern C++20 constructs (`std::jthread`, `std::span`, `std::chrono` literals) and avoid manual new/delete. Before committing, reformat touched C++ with `ament_uncrustify` or the package-specific formatter listed in `package.xml`. For Python nodes, enable `ament_flake8` and keep imports sorted.

## Testing Guidelines
Add tests under `src/<package>/test` or `test/` and register them via `ament_add_gtest`/`ament_add_pytest_test`. Name files `test_<feature>.cpp` or `test_<feature>.py` and keep fixtures self-contained. Aim to cover QoS behavior, parameter defaults, and ROS graph wiring for each node (see `lan_chat/test/chat_node_test.cpp` for checking parameter overrides and QoS). Prefer disabling long-running resources (e.g., pass `enable_input_thread=false` when constructing `ChatNode`) and set `ROS_LOG_DIR` to a temp path so CI sandboxes can write logs; if DDS creation is blocked, skip gracefully with `GTEST_SKIP`. Document any hardware-in-the-loop tests in the package README, and call out `ament_xmllint`’s need for internet access when running in restricted environments.

## Commit & Pull Request Guidelines
Write imperative, scoped commit subjects (`feat: add multicast relay node`). Include motivation and testing evidence in the body (commands run, logs). Pull requests should list impacted packages, linked issues, manual test steps, and screenshots or terminal captures for user-facing changes. Highlight parameter, topic, or interface changes so downstream launch files can be updated before merging.

## Security & Configuration Tips
Treat stdin/stdout data as public; avoid logging secrets. Prefer reliable QoS for WAN or security-critical topics, falling back to best-effort only when packet loss tolerance is acceptable. Store environment-specific defaults in YAML files consumed via `--params-file` rather than modifying node constructors. Use ROS 2 security enclaves (SROS2) when deploying across untrusted networks.

## Updating README.md
update the readme file when needed after change in the code while keeping the file  minimal.

## Rules
- Every time the user provides a correction, append an explicit rule to this section so that the misstep is not repeated.
- Prefer a solid open-source solution/library over writing subsystems from scratch; only custom-build when no suitable option exists or the user explicitly requests it.
- Add concise but complete source-level documentation/comments in every newly added file (headers and implementations), not only in top-level docs.

## Skills
A skill is a set of local instructions in a `SKILL.md` file. Use a listed skill whenever the user names it or the request clearly matches its description.

### Available skills
- `pr-best-practices`: Create consistent, high-quality GitHub pull requests with GitHub CLI. Use when the user asks to make/open/prepare a PR. (file: `skills/pr-best-practices/SKILL.md`)
