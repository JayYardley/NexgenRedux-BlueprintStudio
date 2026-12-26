# Contributing

## Set up

```sh
git clone --recursive https://github.com/JayYardley/NexgenRedux-BlueprintStudio
```

## Check your change

1. **Quick checks** (seconds, no compiler): `python3 engine/tools/blueprint/check.py`
2. **Native tests** (no window needed):

   ```sh
   cmake -S engine -B build-tests -DNX_HEADLESS_TESTS=ON -DCMAKE_BUILD_TYPE=Release
   cmake --build build-tests --parallel
   ctest --test-dir build-tests --output-on-failure
   ```

3. **The editor itself:** `./build-studio.sh --run`, or `"Build Studio.bat" --run` on Windows. Try what you changed.

## Where things live

| Folder | Holds |
| :--- | :--- |
| `engine/app/` | The editor's windows, menus and viewports |
| `engine/tools/blueprint/` | Graph documents, compiler, importer, node catalogue and tools |
| `engine/tests/` | Native tests |
| everything else in `engine/` | The Nexgen Redux engine, merged from upstream. Change it only when Studio needs it. |

## Adding a node

1. Add a row to the list in `engine/tools/blueprint/native_document.cpp`.
2. Update the expected node count in `engine/tests/test_blueprint_document.cpp`.
3. Add a test that compiles the node in the real script engine (`engine/tests/test_blueprint.cpp`).
4. Describe it in the matching guide in `engine/tools/blueprint/docs/guides/`.

## Rules of thumb

- Use the engine's own feature before writing a second one. See [Development rules](engine/tools/blueprint/DEVELOPMENT.md).
- Edit the root README through `docs/blueprint-studio/README.md`; see its [ownership note](docs/blueprint-studio/README_POLICY.md).
- Say what you tested and what you didn't.
